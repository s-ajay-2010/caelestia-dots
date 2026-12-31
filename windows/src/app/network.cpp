#include "builtins.hpp"

#include <qcoreapplication.h>
#include <qelapsedtimer.h>
#include <qloggingcategory.h>
#include <qmutex.h>
#include <qset.h>
#include <qthread.h>
#include <qtimer.h>
#include <qwaitcondition.h>

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <wlanapi.h>

#include <winrt/Windows.Devices.Radios.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Networking.Connectivity.h>

Q_LOGGING_CATEGORY(lcNetwork, "caelestia.network", QtInfoMsg)

namespace caelestia::win {

using Qt::StringLiterals::operator""_s;
using winrt::Windows::Devices::Radios::Radio;
using winrt::Windows::Devices::Radios::RadioKind;
using winrt::Windows::Devices::Radios::RadioState;

namespace {

// The exact words Nmcli.qml looks for to ask for a password
constexpr auto k_needPassword = "Error: Secrets were required, but not provided.";

struct Interface {
    QString name;
    GUID guid{};
    ULONG index = 0;
    bool wifi = false;
    bool up = false;
    bool plugged = false;
    QString mac;
    QStringList addresses; // with prefix length
    QStringList gateways;
    QStringList dns;
};

QString addressText(const SOCKET_ADDRESS& address) {
    wchar_t buffer[64];
    DWORD size = std::size(buffer);
    if (WSAAddressToStringW(address.lpSockaddr, static_cast<DWORD>(address.iSockaddrLength), nullptr, buffer, &size) != 0)
        return {};
    return QString::fromWCharArray(buffer);
}

QList<Interface> interfaces() {
    // Winsock is needed for the address texts, and counts its users itself
    static const bool s_winsock = [] {
        WSADATA data;
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    Q_UNUSED(s_winsock)

    ULONG size = 32768;
    QByteArray buffer;
    ULONG result = ERROR_BUFFER_OVERFLOW;
    for (int i = 0; i < 4 && result == ERROR_BUFFER_OVERFLOW; ++i) {
        buffer.resize(static_cast<qsizetype>(size));
        result = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST,
            nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()), &size);
    }
    QList<Interface> out;
    if (result != ERROR_SUCCESS)
        return out;
    for (auto* it = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()); it; it = it->Next) {
        if (it->IfType != IF_TYPE_IEEE80211 && it->IfType != IF_TYPE_ETHERNET_CSMACD)
            continue;
        Interface item;
        item.name = QString::fromWCharArray(it->FriendlyName).replace(u':', u'_');
        // Hosted networks and Wi-Fi Direct are listed next to the real card
        if (it->IfType == IF_TYPE_IEEE80211 && QString::fromWCharArray(it->Description).contains(u"Virtual"_s))
            continue;
        ConvertInterfaceLuidToGuid(&it->Luid, &item.guid);
        item.index = it->IfIndex;
        item.wifi = it->IfType == IF_TYPE_IEEE80211;
        item.up = it->OperStatus == IfOperStatusUp;
        item.plugged = item.up || it->OperStatus == IfOperStatusDormant;
        item.mac = QString::fromLatin1(
            QByteArray(reinterpret_cast<const char*>(it->PhysicalAddress), static_cast<qsizetype>(it->PhysicalAddressLength))
                .toHex(':')
                .toUpper());
        for (auto* address = it->FirstUnicastAddress; address; address = address->Next)
            item.addresses << u"%1/%2"_s.arg(addressText(address->Address)).arg(address->OnLinkPrefixLength);
        for (auto* address = it->FirstGatewayAddress; address; address = address->Next)
            item.gateways << addressText(address->Address);
        for (auto* address = it->FirstDnsServerAddress; address; address = address->Next)
            item.dns << addressText(address->Address);
        out << item;
    }
    return out;
}

std::optional<Interface> findInterface(const QString& name) {
    for (const auto& item : interfaces()) {
        if (item.name == name || (item.wifi && name == u"wifi"))
            return item;
    }
    return {};
}

/// The interface as the driver reports it.
std::optional<MIB_IF_ROW2> row(const QString& name) {
    const auto item = findInterface(name);
    if (!item)
        return {};
    MIB_IF_ROW2 out{};
    out.InterfaceIndex = item->index;
    return GetIfEntry2(&out) == NO_ERROR ? std::optional(out) : std::nullopt;
}

struct Wlan {
    Wlan() {
        DWORD version = 0;
        if (WlanOpenHandle(2, nullptr, &version, &handle) != ERROR_SUCCESS)
            handle = nullptr;
        WLAN_INTERFACE_INFO_LIST* list = nullptr;
        if (handle && WlanEnumInterfaces(handle, nullptr, &list) == ERROR_SUCCESS) {
            if (list->dwNumberOfItems > 0) {
                guid = list->InterfaceInfo[0].InterfaceGuid;
                state = list->InterfaceInfo[0].isState;
                valid = true;
            }
            WlanFreeMemory(list);
        }
    }
    ~Wlan() {
        if (handle)
            WlanCloseHandle(handle, nullptr);
    }
    Q_DISABLE_COPY_MOVE(Wlan)

    HANDLE handle = nullptr;
    GUID guid{};
    WLAN_INTERFACE_STATE state = wlan_interface_state_disconnected;
    bool valid = false;
};

QString ssidText(const DOT11_SSID& ssid) {
    return QString::fromUtf8(reinterpret_cast<const char*>(ssid.ucSSID), static_cast<qsizetype>(ssid.uSSIDLength));
}

struct Profile {
    QString name;
    QString xml;
};

QString profileXml(const Wlan& wlan, const QString& name) {
    LPWSTR xml = nullptr;
    DWORD flags = 0;
    if (WlanGetProfile(wlan.handle, &wlan.guid, reinterpret_cast<LPCWSTR>(name.utf16()), nullptr, &xml, &flags,
            nullptr) != ERROR_SUCCESS)
        return {};
    const auto out = QString::fromWCharArray(xml);
    WlanFreeMemory(xml);
    return out;
}

QStringList profiles(const Wlan& wlan) {
    QStringList out;
    WLAN_PROFILE_INFO_LIST* list = nullptr;
    if (wlan.valid && WlanGetProfileList(wlan.handle, &wlan.guid, nullptr, &list) == ERROR_SUCCESS) {
        for (DWORD i = 0; i < list->dwNumberOfItems; ++i)
            out << QString::fromWCharArray(list->ProfileInfo[i].strProfileName);
        WlanFreeMemory(list);
    }
    return out;
}

QString xmlValue(const QString& xml, const QString& tag) {
    const auto start = xml.indexOf(u'<' + tag + u'>');
    if (start < 0)
        return {};
    const auto from = start + tag.size() + 2;
    return xml.sliced(from, std::max<qsizetype>(xml.indexOf(u"</" + tag + u'>', from) - from, 0));
}

struct Network {
    QString ssid;
    QString bssid;
    QString security;
    int strength = 0;
    int frequency = 0;
    bool active = false;
    DOT11_AUTH_ALGORITHM auth = DOT11_AUTH_ALGO_80211_OPEN;
    DOT11_CIPHER_ALGORITHM cipher = DOT11_CIPHER_ALGO_NONE;
};

QString securityText(DOT11_AUTH_ALGORITHM auth) {
    switch (static_cast<int>(auth)) {
    case DOT11_AUTH_ALGO_80211_OPEN:
    case 10: // OWE
        return {};
    case DOT11_AUTH_ALGO_WPA:
        return u"WPA1 802.1X"_s;
    case DOT11_AUTH_ALGO_WPA_PSK:
        return u"WPA1"_s;
    case DOT11_AUTH_ALGO_RSNA:
        return u"WPA2 802.1X"_s;
    case 8: // WPA3 enterprise
    case 11:
        return u"WPA3 802.1X"_s;
    case 9: // WPA3 SAE
        return u"WPA3"_s;
    default:
        return u"WPA2"_s;
    }
}

QList<Network> scanResults(const Wlan& wlan) {
    QList<Network> out;
    WLAN_AVAILABLE_NETWORK_LIST* list = nullptr;
    const auto result = WlanGetAvailableNetworkList(wlan.handle, &wlan.guid, 0, nullptr, &list);
    if (result != ERROR_SUCCESS) {
        static bool s_told = false;
        if (result == ERROR_ACCESS_DENIED && !std::exchange(s_told, true))
            qCWarning(lcNetwork) << "Windows only lists Wi-Fi networks when location access is on for desktop apps "
                                    "(Settings > Privacy & security > Location)";
        return out;
    }
    for (DWORD i = 0; i < list->dwNumberOfItems; ++i) {
        const auto& item = list->Network[i];
        Network network;
        network.ssid = ssidText(item.dot11Ssid);
        network.strength = static_cast<int>(item.wlanSignalQuality);
        network.active = item.dwFlags & WLAN_AVAILABLE_NETWORK_CONNECTED;
        network.auth = item.dot11DefaultAuthAlgorithm;
        network.cipher = item.dot11DefaultCipherAlgorithm;
        network.security = securityText(network.auth);
        if (network.ssid.isEmpty())
            continue;

        // The strongest access point of this network, for its band
        auto ssid = item.dot11Ssid;
        WLAN_BSS_LIST* stations = nullptr;
        if (WlanGetNetworkBssList(wlan.handle, &wlan.guid, &ssid, item.dot11BssType, item.bSecurityEnabled, nullptr,
                &stations) == ERROR_SUCCESS) {
            LONG best = -1000;
            for (DWORD j = 0; j < stations->dwNumberOfItems; ++j) {
                const auto& station = stations->wlanBssEntries[j];
                if (station.lRssi <= best)
                    continue;
                best = station.lRssi;
                network.frequency = static_cast<int>(station.ulChCenterFrequency / 1000);
                network.bssid = QString::fromLatin1(
                    QByteArray(reinterpret_cast<const char*>(station.dot11Bssid), 6).toHex(':').toUpper());
            }
            WlanFreeMemory(stations);
        }
        // Known networks are listed twice, with and without their profile
        const auto twin = std::ranges::find_if(out, [&](const auto& other) { return other.ssid == network.ssid; });
        if (twin == out.end())
            out << network;
        else if (network.active)
            *twin = network;
    }
    WlanFreeMemory(list);
    return out;
}

/// Empty when not connected. Asking for this needs no location access up to 23H2.
QString activeProfile(const Wlan& wlan) {
    DWORD size = 0;
    WLAN_CONNECTION_ATTRIBUTES* data = nullptr;
    if (!wlan.valid || WlanQueryInterface(wlan.handle, &wlan.guid, wlan_intf_opcode_current_connection, nullptr,
                           &size, reinterpret_cast<PVOID*>(&data), nullptr) != ERROR_SUCCESS)
        return {};
    const auto out = data->isState == wlan_interface_state_connected || data->isState == wlan_interface_state_associating ||
                             data->isState == wlan_interface_state_authenticating
                         ? QString::fromWCharArray(data->strProfileName)
                         : QString();
    WlanFreeMemory(data);
    return out;
}

/// What Windows tells about the connection without location access.
Network currentNetwork() {
    using namespace winrt::Windows::Networking::Connectivity;
    Network out;
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    try {
        for (const auto& profile : NetworkInformation::GetConnectionProfiles()) {
            if (!profile.IsWlanConnectionProfile() ||
                profile.GetNetworkConnectivityLevel() == NetworkConnectivityLevel::None)
                continue;
            out.ssid = QString::fromStdWString(std::wstring(profile.ProfileName()));
            if (const auto bars = profile.GetSignalBars())
                out.strength = bars.Value() * 20;
            const auto type = profile.NetworkSecuritySettings().NetworkAuthenticationType();
            out.security = type == NetworkAuthenticationType::Open80211 ? QString()
                           : type == NetworkAuthenticationType::Wpa3Sae ? u"WPA3"_s
                                                                        : u"WPA2"_s;
            out.active = true;
            break;
        }
    } catch (const winrt::hresult_error& error) {
        qCDebug(lcNetwork) << "No connection details:" << QString::fromStdWString(std::wstring(error.message()));
    }
    return out;
}

Radio wifiRadio() {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    for (const auto& radio : Radio::GetRadiosAsync().get()) {
        if (radio.Kind() == RadioKind::WiFi)
            return radio;
    }
    return nullptr;
}

QString escape(QString text) {
    return text.replace(u'\\', u"\\\\"_s).replace(u':', u"\\:"_s);
}

QByteArray deviceStatus(bool terse) {
    const Wlan wlan;
    QString out = terse ? QString() : u"DEVICE  TYPE  STATE  CONNECTION\n"_s;
    for (const auto& item : interfaces()) {
        QString state;
        QString connection;
        if (item.wifi) {
            connection = activeProfile(wlan);
            state = item.up ? u"connected"_s
                    : wlan.state == wlan_interface_state_associating || wlan.state == wlan_interface_state_discovering ||
                            wlan.state == wlan_interface_state_authenticating
                        ? u"connecting"_s
                    : wlan.state == wlan_interface_state_not_ready ? u"unavailable"_s
                                                                   : u"disconnected"_s;
            if (item.up && connection.isEmpty())
                connection = currentNetwork().ssid;
            if (item.up && connection.isEmpty())
                connection = item.name;
        } else {
            state = item.up ? u"connected"_s : u"unavailable"_s;
            connection = item.up ? item.name : QString();
        }
        out += terse ? u"%1:%2:%3:%4\n"_s.arg(item.name, item.wifi ? u"wifi"_s : u"ethernet"_s, state, connection)
                     : u"%1  %2  %3  %4\n"_s.arg(item.name, item.wifi ? u"wifi"_s : u"ethernet"_s, state, connection);
    }
    return out.toUtf8();
}

Result fail(const QString& message, int code = 10) {
    return { .output = {}, .code = code, .error = (u"Error: "_s + message + u'\n').toUtf8() };
}

QString xmlEscape(const QString& text) {
    return text.toHtmlEscaped();
}

QString makeProfile(const QString& ssid, const QString& password, DOT11_AUTH_ALGORITHM auth, bool hidden) {
    const auto open = password.isEmpty();
    const auto type = open ? u"open"_s : static_cast<int>(auth) == 9 ? u"WPA3SAE"_s : u"WPA2PSK"_s;
    auto security = u"<authEncryption><authentication>%1</authentication><encryption>%2</encryption>"
                    "<useOneX>false</useOneX></authEncryption>"_s.arg(type, open ? u"none"_s : u"AES"_s);
    if (!open)
        security += u"<sharedKey><keyType>passPhrase</keyType><protected>false</protected><keyMaterial>%1</keyMaterial></sharedKey>"_s
                        .arg(xmlEscape(password));
    return u"<?xml version=\"1.0\"?><WLANProfile xmlns=\"http://www.microsoft.com/networking/WLAN/profile/v1\">"
           "<name>%1</name><SSIDConfig><SSID><name>%1</name></SSID><nonBroadcast>%2</nonBroadcast></SSIDConfig>"
           "<connectionType>ESS</connectionType><connectionMode>auto</connectionMode><MSM><security>%3</security></MSM>"
           "</WLANProfile>"_s.arg(xmlEscape(ssid), hidden ? u"true"_s : u"false"_s, security);
}

bool saveProfile(const Wlan& wlan, const QString& xml, QString* problem) {
    DWORD reason = 0;
    // For this user only, which is what works without admin rights
    const auto result = WlanSetProfile(wlan.handle, &wlan.guid, WLAN_PROFILE_USER,
        reinterpret_cast<LPCWSTR>(xml.utf16()), nullptr, TRUE, nullptr, &reason);
    if (result == ERROR_SUCCESS)
        return true;
    wchar_t text[256] = {};
    WlanReasonCodeToString(reason, std::size(text), text, nullptr);
    *problem = reason ? QString::fromWCharArray(text) : u"error %1"_s.arg(result);
    return false;
}

struct Attempt {
    QMutex mutex;
    QWaitCondition changed;
    bool done = false;
    DWORD reason = 0;
};

void WINAPI connectionEvent(PWLAN_NOTIFICATION_DATA data, PVOID context) {
    if (data->NotificationSource != WLAN_NOTIFICATION_SOURCE_ACM)
        return;
    if (data->NotificationCode != wlan_notification_acm_connection_complete &&
        data->NotificationCode != wlan_notification_acm_connection_attempt_fail)
        return;
    auto* const attempt = static_cast<Attempt*>(context);
    const QMutexLocker lock(&attempt->mutex);
    attempt->reason = static_cast<const WLAN_CONNECTION_NOTIFICATION_DATA*>(data->pData)->wlanReasonCode;
    // A failed try is followed by "complete" with the same reason, so either one will do
    attempt->done = true;
    attempt->changed.wakeAll();
}

Result connectProfile(const Wlan& wlan, const QString& name) {
    Attempt attempt;
    WlanRegisterNotification(wlan.handle, WLAN_NOTIFICATION_SOURCE_ACM, TRUE, connectionEvent, &attempt, nullptr, nullptr);
    WLAN_CONNECTION_PARAMETERS parameters{};
    parameters.wlanConnectionMode = wlan_connection_mode_profile;
    parameters.strProfile = reinterpret_cast<LPCWSTR>(name.utf16());
    parameters.dot11BssType = dot11_BSS_type_infrastructure;
    const auto result = WlanConnect(wlan.handle, &wlan.guid, &parameters, nullptr);
    if (result == ERROR_SUCCESS) {
        const QMutexLocker lock(&attempt.mutex);
        if (!attempt.done)
            attempt.changed.wait(&attempt.mutex, 20000);
    }
    // Waits for a running callback, so `attempt` is safe to leave
    WlanRegisterNotification(wlan.handle, WLAN_NOTIFICATION_SOURCE_NONE, TRUE, nullptr, nullptr, nullptr, nullptr);

    if (result != ERROR_SUCCESS)
        return fail(u"Connection activation failed: %1"_s.arg(result), 4);
    if (!attempt.done)
        return fail(u"Timeout expired (20 seconds)"_s, 3);
    if (attempt.reason == WLAN_REASON_CODE_SUCCESS)
        return { .output = (u"Connection activated: "_s + name + u'\n').toUtf8() };
    // Everything in the security range is about the key
    if (attempt.reason >= WLAN_REASON_CODE_MSMSEC_BASE && attempt.reason <= WLAN_REASON_CODE_MSMSEC_MAX)
        return { .output = {}, .code = 4, .error = QByteArray(k_needPassword) + '\n' };
    wchar_t text[256] = {};
    WlanReasonCodeToString(attempt.reason, std::size(text), text, nullptr);
    return fail(u"Connection activation failed: "_s + QString::fromWCharArray(text), 4);
}

Result connectWifi(const QString& ssid, const QString& password) {
    const Wlan wlan;
    if (!wlan.valid)
        return fail(u"No Wi-Fi device found."_s);
    const bool known = profiles(wlan).contains(ssid);
    if (password.isEmpty() && known)
        return connectProfile(wlan, ssid);

    auto auth = DOT11_AUTH_ALGO_RSNA_PSK;
    for (const auto& network : scanResults(wlan)) {
        if (network.ssid == ssid)
            auth = network.auth;
    }
    if (password.isEmpty() && !securityText(auth).isEmpty())
        return { .output = {}, .code = 4, .error = QByteArray(k_needPassword) + '\n' };
    QString problem;
    if (!saveProfile(wlan, makeProfile(ssid, password, auth, false), &problem))
        return fail(problem);
    auto result = connectProfile(wlan, ssid);
    if (result.code != 0 && !known) // Do not keep a wrong password
        WlanDeleteProfile(wlan.handle, &wlan.guid, reinterpret_cast<LPCWSTR>(ssid.utf16()), nullptr);
    return result;
}

Result disconnectWifi() {
    const Wlan wlan;
    if (!wlan.valid || WlanDisconnect(wlan.handle, &wlan.guid, nullptr) != ERROR_SUCCESS)
        return fail(u"Could not disconnect."_s);
    return {};
}

Result showDevice(const QString& name) {
    const auto item = findInterface(name);
    if (!item)
        return fail(u"Device '%1' not found."_s.arg(name));
    auto out = u"GENERAL.DEVICE: %1\nGENERAL.HWADDR: %2\n"_s.arg(item->name, item->mac);
    for (qsizetype i = 0; i < item->addresses.size(); ++i)
        out += u"IP4.ADDRESS[%1]: %2\n"_s.arg(i + 1).arg(item->addresses[i]);
    out += u"IP4.GATEWAY: %1\n"_s.arg(item->gateways.value(0, u"--"_s));
    for (qsizetype i = 0; i < item->dns.size(); ++i)
        out += u"IP4.DNS[%1]: %2\n"_s.arg(i + 1).arg(item->dns[i]);
    return { .output = out.toUtf8() };
}

Result showConnection(const QString& name, const QStringList& fields) {
    const Wlan wlan;
    const auto xml = wlan.valid ? profileXml(wlan, name) : QString();
    const auto device = findInterface(name);
    if (xml.isEmpty() && !device)
        return fail(name + u" - no such connection profile."_s);

    QString out;
    for (const auto& field : fields) {
        QString value;
        if (field == u"802-11-wireless.ssid") {
            // The first <name> is that of the profile, the one inside <SSID> is the network
            value = xmlValue(xmlValue(xml, u"SSID"_s), u"name"_s);
        } else if (field == u"802-11-wireless-security.key-mgmt") {
            const auto auth = xmlValue(xml, u"authentication"_s);
            value = auth == u"open"                      ? QString()
                    : auth == u"WPA3SAE"                 ? u"sae"_s
                    : auth == u"OWE"                     ? u"owe"_s
                    : auth.endsWith(u"PSK")              ? u"wpa-psk"_s
                                                         : u"wpa-eap"_s;
        } else if (field == u"connection.autoconnect") {
            value = xmlValue(xml, u"connectionMode"_s) == u"manual" ? u"no"_s : u"yes"_s;
        } else if (field == u"ipv4.method" || field == u"ipv4.ignore-auto-dns") {
            IP_ADAPTER_INFO info[32];
            ULONG size = sizeof(info);
            bool dhcp = true;
            if (device && GetAdaptersInfo(info, &size) == ERROR_SUCCESS) {
                for (const auto* it = info; it; it = it->Next) {
                    if (it->Index == device->index)
                        dhcp = it->DhcpEnabled;
                }
            }
            value = field == u"ipv4.method" ? (dhcp ? u"auto"_s : u"manual"_s) : (dhcp ? u"no"_s : u"yes"_s);
        } else if (device && field == u"ipv4.addresses") {
            value = device->addresses.value(0);
        } else if (device && field == u"ipv4.gateway") {
            value = device->gateways.value(0);
        } else if (device && field == u"ipv4.dns") {
            value = device->dns.join(u',');
        }
        out += field + u':' + value + u'\n';
    }
    return { .output = out.toUtf8() };
}

Result addConnection(const QStringList& args) {
    const auto value = [&](const QString& key) {
        const auto i = args.indexOf(key);
        return i < 0 ? QString() : args.value(i + 1);
    };
    const Wlan wlan;
    if (!wlan.valid)
        return fail(u"No Wi-Fi device found."_s);
    const auto ssid = value(u"ssid"_s);
    auto auth = DOT11_AUTH_ALGO_RSNA_PSK;
    for (const auto& network : scanResults(wlan)) {
        if (network.ssid == ssid)
            auth = network.auth;
    }
    QString problem;
    if (!saveProfile(wlan,
            makeProfile(ssid, value(u"802-11-wireless-security.psk"_s), auth, value(u"802-11-wireless.hidden"_s) == u"yes"),
            &problem))
        return fail(problem);
    return { .output = (u"Connection '%1' successfully added.\n"_s.arg(ssid)).toUtf8() };
}

Result modifyConnection(const QStringList& args) {
    const auto name = args.value(0);
    const auto i = args.indexOf(u"connection.autoconnect"_s);
    if (i < 0)
        return fail(u"Changing addresses needs administrator rights. Use Windows' network settings."_s);
    const Wlan wlan;
    auto xml = profileXml(wlan, name);
    if (xml.isEmpty())
        return fail(name + u" - no such connection profile."_s);
    const auto mode = args.value(i + 1) == u"no" ? u"manual"_s : u"auto"_s;
    xml.replace(u"<connectionMode>%1</connectionMode>"_s.arg(xmlValue(xml, u"connectionMode"_s)),
        u"<connectionMode>%1</connectionMode>"_s.arg(mode));
    QString problem;
    return saveProfile(wlan, xml, &problem) ? Result{} : fail(problem);
}

/// Prints a line whenever something about the network changes.
class MonitorJob : public Job {
public:
    MonitorJob() {
        m_timer.setSingleShot(true);
        m_timer.setInterval(400);
        connect(&m_timer, &QTimer::timeout, this, [this] { emit output("changed\n"); });
    }
    ~MonitorJob() override {
        if (m_interfaces)
            CancelMibChangeNotify2(m_interfaces);
        if (m_wlan)
            WlanCloseHandle(m_wlan, nullptr);
    }
    void start() override {
        NotifyIpInterfaceChange(
            AF_INET,
            [](PVOID context, PMIB_IPINTERFACE_ROW, MIB_NOTIFICATION_TYPE) { static_cast<MonitorJob*>(context)->changed(); },
            this, FALSE, &m_interfaces);
        DWORD version = 0;
        if (WlanOpenHandle(2, nullptr, &version, &m_wlan) == ERROR_SUCCESS) {
            WlanRegisterNotification(
                m_wlan, WLAN_NOTIFICATION_SOURCE_ACM, TRUE,
                [](PWLAN_NOTIFICATION_DATA data, PVOID context) {
                    // Windows scans on its own all the time
                    if (data->NotificationCode != wlan_notification_acm_scan_complete &&
                        data->NotificationCode != wlan_notification_acm_scan_list_refresh)
                        static_cast<MonitorJob*>(context)->changed();
                },
                this, nullptr, nullptr);
        }
    }

private:
    void changed() {
        QMetaObject::invokeMethod(this, [this] { m_timer.start(); }, Qt::QueuedConnection);
    }
    QTimer m_timer;
    HANDLE m_interfaces = nullptr;
    HANDLE m_wlan = nullptr;
};

Result scan(bool wait) {
    const Wlan wlan;
    if (!wlan.valid || WlanScan(wlan.handle, &wlan.guid, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
        return fail(u"Scanning not allowed."_s);
    if (wait) // Drivers have four seconds to finish
        QThread::sleep(4);
    return {};
}

Result listNetworks(bool details) {
    const Wlan wlan;
    if (!wlan.valid)
        return fail(u"No Wi-Fi device found."_s);
    QString out;
    auto networks = scanResults(wlan);
    if (std::ranges::none_of(networks, &Network::active)) {
        // Still show what we are connected to when the list is not allowed
        if (const auto name = activeProfile(wlan); !name.isEmpty() && wlan.state == wlan_interface_state_connected) {
            Network network;
            network.active = true;
            network.ssid = name;
            network.strength = 100;
            network.security = u"WPA2"_s;
            networks << network;
        } else if (const auto current = currentNetwork(); !current.ssid.isEmpty()) {
            networks << current;
        }
    }
    for (const auto& item : std::as_const(networks)) {
        out += details ? u"%1:%2:%3 MHz:%4:%5:%6\n"_s.arg(item.active ? u"yes"_s : u"no"_s)
                             .arg(item.strength)
                             .arg(item.frequency)
                             .arg(escape(item.ssid), escape(item.bssid), item.security)
                       : u"%1:%2:%3\n"_s.arg(escape(item.ssid)).arg(item.strength).arg(item.security);
    }
    return { .output = out.toUtf8() };
}

Result radio(const QString& target) {
    try {
        const auto radio = wifiRadio();
        if (!radio)
            return { .output = "missing\n" };
        if (target.isEmpty())
            return { .output = radio.State() == RadioState::On ? "enabled\n" : "disabled\n" };
        radio.SetStateAsync(target == u"on" ? RadioState::On : RadioState::Off).get();
        return {};
    } catch (const winrt::hresult_error& error) {
        return fail(QString::fromStdWString(std::wstring(error.message())));
    }
}

Job* nmcli(const QStringList& argv) {
    // Options come first, then the object and what to do with it
    QStringList fields;
    qsizetype i = 1;
    bool terse = false;
    for (; i < argv.size() && argv[i].startsWith(u'-'); ++i) {
        if (argv[i] == u"-t") {
            terse = true;
        } else if (argv[i] == u"-f" || argv[i] == u"-g") {
            terse |= argv[i] == u"-g";
            fields = argv.value(++i).split(u',');
        }
    }
    const auto args = argv.sliced(std::min(i, argv.size()));
    const auto object = args.value(0);
    const auto verb = args.value(1);
    const auto name = args.value(2);

    if (object == u"monitor")
        return new MonitorJob;
    if (object == u"radio")
        return work([target = name] { return radio(target); });
    if (object.startsWith(u'd')) {
        if (verb.startsWith(u'w')) {
            if (name == u"connect") {
                const auto at = args.indexOf(u"password"_s, 4);
                return work([ssid = args.value(3), password = at < 0 ? QString() : args.value(at + 1)] {
                    return connectWifi(ssid, password);
                });
            }
            if (name == u"rescan")
                return work([] { return scan(false); });
            if (args.contains(u"--rescan"_s))
                return work([] { return scan(true); });
            return work([details = fields.contains(u"BSSID"_s)] { return listNetworks(details); });
        }
        if (verb == u"status")
            return work([terse] { return Result{ .output = deviceStatus(terse) }; });
        if (verb == u"show")
            return work([name] { return showDevice(name); });
        if (verb == u"disconnect") {
            return work([name] {
                const auto item = findInterface(name);
                return item && !item->wifi ? fail(u"Turning a wired connection off needs administrator rights."_s)
                                           : disconnectWifi();
            });
        }
        if (verb == u"connect") {
            return work([name] {
                const Wlan wlan;
                const auto item = findInterface(name);
                const auto known = profiles(wlan);
                return item && item->wifi && !known.isEmpty() ? connectProfile(wlan, known.first()) : Result{};
            });
        }
    }
    if (object.startsWith(u'c')) {
        if (verb == u"show" && name.isEmpty()) {
            return work([] {
                QString out;
                const Wlan wlan;
                for (const auto& profile : profiles(wlan))
                    out += escape(profile) + u":802-11-wireless\n"_s;
                for (const auto& item : interfaces()) {
                    if (!item.wifi && item.up)
                        out += item.name + u":802-3-ethernet\n"_s;
                }
                return Result{ .output = out.toUtf8() };
            });
        }
        if (verb == u"show")
            return work([name, fields] { return showConnection(name, fields); });
        if (verb == u"up") {
            return work([name] {
                const Wlan wlan;
                return profiles(wlan).contains(name) ? connectProfile(wlan, name) : Result{};
            });
        }
        if (verb == u"down") {
            return work([name] {
                const auto item = findInterface(name);
                return item && !item->wifi ? fail(u"Turning a wired connection off needs administrator rights."_s)
                                           : disconnectWifi();
            });
        }
        if (verb == u"delete") {
            return work([name] {
                const Wlan wlan;
                const auto result =
                    WlanDeleteProfile(wlan.handle, &wlan.guid, reinterpret_cast<LPCWSTR>(name.utf16()), nullptr);
                return result == ERROR_SUCCESS ? Result{} : fail(u"Could not delete '%1' (%2)."_s.arg(name).arg(result));
            });
        }
        if (verb == u"add")
            return work([args] { return addConnection(args.sliced(2)); });
        if (verb == u"modify")
            return work([args] { return modifyConnection(args.sliced(2)); });
    }
    return reply("Error: not supported on Windows\n", 2);
}

} // namespace

QByteArray interfaceValue(const QString& name, const QString& file) {
    const auto item = row(name);
    if (!item)
        return {};
    if (file == u"speed")
        return QByteArray::number(item->OperStatus == IfOperStatusUp ? qint64(item->ReceiveLinkSpeed / 1000000) : -1);
    if (file == u"statistics/rx_bytes")
        return QByteArray::number(static_cast<quint64>(item->InOctets));
    if (file == u"statistics/tx_bytes")
        return QByteArray::number(static_cast<quint64>(item->OutOctets));
    return {};
}

bool isPhysicalInterface(const QString& name) {
    const auto item = row(name);
    return item && item->InterfaceAndOperStatusFlags.HardwareInterface;
}

void registerNetwork() {
    registerCommand(u"nmcli"_s, nmcli);
}

} // namespace caelestia::win
