#include "bluetooth.hpp"

#include <qdesktopservices.h>
#include <qhostinfo.h>
#include <qloggingcategory.h>
#include <qurl.h>

#include <initguid.h>
#include <windows.h>
#include <devicetopology.h>
#include <ks.h>
#include <ksproxy.h>
#include <mmdeviceapi.h>
#include <propsys.h>
#include <functiondiscoverykeys_devpkey.h>

#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Devices.Radios.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>

#include "winrtthread.hpp"

Q_LOGGING_CATEGORY(lcBluetooth, "caelestia.bluetooth", QtInfoMsg)

namespace qs::bluetooth {

using Qt::StringLiterals::operator""_s;
using service::onMainThread;
using service::onWinrtThread;
using service::owned;
using namespace winrt::Windows::Devices::Enumeration;
using winrt::Windows::Devices::Radios::Radio;
using winrt::Windows::Devices::Radios::RadioKind;
using winrt::Windows::Devices::Radios::RadioState;

namespace {

Bluetooth* s_instance = nullptr;
// Only used on the WinRT thread
Radio s_radio{ nullptr };
DeviceWatcher s_watcher{ nullptr };

constexpr GUID k_btAudio = { 0x7fa06c40, 0xb8f6, 0x4c7e, { 0x85, 0x56, 0xe8, 0xc3, 0x3a, 0x12, 0xe5, 0x4d } };
constexpr ULONG k_reconnect = 0;
constexpr ULONG k_disconnect = 1;

QString toQString(const winrt::hstring& text) {
    return QString::fromWCharArray(text.data(), static_cast<qsizetype>(text.size()));
}

template <typename T> std::optional<T> deviceProperty(const DeviceInformation& device, const wchar_t* name) {
    const auto value = device.Properties().TryLookup(name);
    if (!value)
        return {};
    const auto typed = value.try_as<winrt::Windows::Foundation::IReference<T>>();
    return typed ? std::optional<T>(typed.Value()) : std::nullopt;
}

QString guidText(const winrt::guid& guid) {
    return toQString(winrt::to_hstring(guid)).toLower();
}

/// Icon names as BlueZ has them, from the class of device.
QString iconFor(quint32 classOfDevice, const QString& name) {
    const auto major = (classOfDevice >> 8U) & 0x1FU;
    const auto minor = (classOfDevice >> 2U) & 0x3FU;
    switch (major) {
    case 1:
        return u"computer"_s;
    case 2:
        return u"phone"_s;
    case 4:
        return minor == 5 || minor == 8 || minor == 7 ? u"audio-card"_s : minor == 1 || minor == 2 ? u"audio-headset"_s
                                                                                                   : u"audio-headphones"_s;
    case 5:
        if (minor & 0x10U)
            return u"input-keyboard"_s;
        if (minor & 0x20U)
            return u"input-mouse"_s;
        return u"input-gaming"_s;
    case 7:
        return u"watch"_s;
    default:
        // Low energy devices have no class
        for (const auto& [word, icon] : { std::pair(u"mouse"_s, u"input-mouse"_s), std::pair(u"keyboard"_s, u"input-keyboard"_s),
                 std::pair(u"buds"_s, u"audio-headphones"_s), std::pair(u"controller"_s, u"input-gaming"_s) }) {
            if (name.contains(word, Qt::CaseInsensitive))
                return icon;
        }
        return u"bluetooth"_s;
    }
}

/// Only audio devices can be connected by hand. Their driver takes this request
/// through the audio endpoint, which is what Windows' own settings do as well.
int requestAudio(const QString& container, bool connect) {
    winrt::com_ptr<IMMDeviceEnumerator> enumerator;
    winrt::check_hresult(CoCreateInstance(
        __uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), enumerator.put_void()));
    winrt::com_ptr<IMMDeviceCollection> endpoints;
    winrt::check_hresult(
        enumerator->EnumAudioEndpoints(eAll, DEVICE_STATE_ACTIVE | DEVICE_STATE_UNPLUGGED, endpoints.put()));
    UINT count = 0;
    endpoints->GetCount(&count);
    int sent = 0;
    for (UINT i = 0; i < count; ++i) {
        winrt::com_ptr<IMMDevice> endpoint;
        winrt::com_ptr<IPropertyStore> store;
        if (FAILED(endpoints->Item(i, endpoint.put())) || FAILED(endpoint->OpenPropertyStore(STGM_READ, store.put())))
            continue;
        PROPVARIANT value;
        PropVariantInit(&value);
        const bool same = SUCCEEDED(store->GetValue(PKEY_Device_ContainerId, &value)) && value.vt == VT_CLSID &&
                          guidText(winrt::guid(*value.puuid)) == container;
        PropVariantClear(&value);
        if (!same)
            continue;

        winrt::com_ptr<IDeviceTopology> topology;
        winrt::com_ptr<IConnector> connector;
        LPWSTR adapter = nullptr;
        if (FAILED(endpoint->Activate(__uuidof(IDeviceTopology), CLSCTX_ALL, nullptr, topology.put_void())) ||
            FAILED(topology->GetConnector(0, connector.put())) || FAILED(connector->GetDeviceIdConnectedTo(&adapter)))
            continue;
        winrt::com_ptr<IMMDevice> filter;
        winrt::com_ptr<IKsControl> control;
        if (SUCCEEDED(enumerator->GetDevice(adapter, filter.put())) &&
            SUCCEEDED(filter->Activate(__uuidof(IKsControl), CLSCTX_ALL, nullptr, control.put_void()))) {
            KSPROPERTY request{};
            request.Set = k_btAudio;
            request.Id = connect ? k_reconnect : k_disconnect;
            request.Flags = KSPROPERTY_TYPE_GET;
            ULONG returned = 0;
            if (SUCCEEDED(control->KsProperty(&request, sizeof(request), nullptr, 0, &returned)))
                ++sent;
        }
        CoTaskMemFree(adapter);
    }
    return sent;
}

void openBluetoothSettings() {
    QDesktopServices::openUrl(QUrl(u"ms-settings:bluetooth"_s));
}

} // namespace

void BluetoothDevice::apply(const DeviceInfo& info) {
    container = info.container;
    update_deviceName(info.name);
    update_icon(info.icon);
    update_paired(info.paired);
    update_batteryAvailable(info.battery >= 0 && info.connected);
    update_battery(std::max(info.battery, 0.0));
    if (info.connected)
        update_state(BluetoothDeviceState::Connected);
    else if (state() == BluetoothDeviceState::Connected || state() == BluetoothDeviceState::Disconnecting)
        update_state(BluetoothDeviceState::Disconnected);
}

void BluetoothDevice::connect() {
    changeConnection(true);
}

void BluetoothDevice::disconnect() {
    changeConnection(false);
}

void BluetoothDevice::changeConnection(bool connect) {
    const auto before = state();
    update_state(connect ? BluetoothDeviceState::Connecting : BluetoothDeviceState::Disconnecting);
    onWinrtThread("Connecting a Bluetooth device", [this, container = container, connect] {
        int sent = 0;
        try {
            sent = requestAudio(container, connect);
        } catch (const winrt::hresult_error& error) {
            qCWarning(lcBluetooth) << toQString(error.message());
        }
        onMainThread(this, [this, sent, connect] {
            // Keyboards, mice and the like connect by themselves when they are used
            if (sent == 0 && !connect)
                openBluetoothSettings();
        });
    });
    // No answer comes back if the device is off or away
    QTimer::singleShot(12000, this, [this, before] {
        if (state() == BluetoothDeviceState::Connecting || state() == BluetoothDeviceState::Disconnecting)
            update_state(before);
        Bluetooth::instance()->refresh();
    });
}

void BluetoothDevice::pair() {
    if (pairing())
        return;
    update_pairing(true);
    onWinrtThread("Pairing", [this, id = id] {
        bool ok = false;
        try {
            const auto device = DeviceInformation::CreateFromIdAsync(winrt::hstring(id.toStdWString())).get();
            const auto custom = device.Pairing().Custom();
            // Devices that show a code to compare need the user to look at it, which Windows' settings do
            custom.PairingRequested([](auto&&, const DevicePairingRequestedEventArgs& args) {
                if (args.PairingKind() == DevicePairingKinds::ConfirmOnly)
                    args.Accept();
            });
            const auto result = custom.PairAsync(DevicePairingKinds::ConfirmOnly).get();
            ok = result.Status() == DevicePairingResultStatus::Paired ||
                 result.Status() == DevicePairingResultStatus::AlreadyPaired;
        } catch (const winrt::hresult_error& error) {
            qCWarning(lcBluetooth) << "Pairing failed:" << toQString(error.message());
        }
        onMainThread(this, [this, ok] {
            update_pairing(false);
            if (!ok)
                openBluetoothSettings();
            Bluetooth::instance()->refresh();
        });
    });
}

void BluetoothDevice::forget() {
    onWinrtThread("Removing a Bluetooth device", [id = id] {
        const auto device = DeviceInformation::CreateFromIdAsync(winrt::hstring(id.toStdWString())).get();
        device.Pairing().UnpairAsync().get();
        onMainThread(s_instance, [] { s_instance->refresh(); });
    });
}

BluetoothAdapter::BluetoothAdapter(QObject* parent)
    : QObject(parent) {
    m_stopDiscovery.setSingleShot(true);
    m_stopDiscovery.setInterval(60000);
    connect(&m_stopDiscovery, &QTimer::timeout, this, [this] { setDiscovering(false); });
}

UntypedObjectModel* BluetoothAdapter::devices() {
    return Bluetooth::instance()->devices();
}

void BluetoothAdapter::openSettings(bool) {
    openBluetoothSettings();
}

void BluetoothAdapter::setEnabled(bool enabled) {
    if (enabled == this->enabled())
        return;
    update_state(enabled ? BluetoothAdapterState::Enabling : BluetoothAdapterState::Disabling);
    onWinrtThread("Switching Bluetooth", [enabled] {
        if (s_radio)
            s_radio.SetStateAsync(enabled ? RadioState::On : RadioState::Off).get();
        onMainThread(s_instance, [] { s_instance->refresh(); });
    });
}

void BluetoothAdapter::setDiscovering(bool discovering) {
    if (discovering == m_discovering)
        return;
    m_discovering = discovering;
    emit discoveringChanged();
    if (discovering)
        m_stopDiscovery.start();
    else
        m_stopDiscovery.stop();

    onWinrtThread("Looking for Bluetooth devices", [discovering] {
        if (s_watcher) {
            s_watcher.Stop();
            s_watcher = nullptr;
        }
        if (!discovering)
            return;
        // Both kinds of Bluetooth, only devices that are not paired yet
        s_watcher = DeviceInformation::CreateWatcher(
            L"(System.Devices.Aep.ProtocolId:=\"{e0cbf06c-cd8b-4647-bb8a-263b43f0f974}\" OR "
            L"System.Devices.Aep.ProtocolId:=\"{bb7bb05e-5972-42b5-94fc-76eaa7084d49}\") AND "
            L"System.Devices.Aep.IsPaired:=System.StructuredQueryType.Boolean#False",
            nullptr, DeviceInformationKind::AssociationEndpoint);
        const auto changed = [](auto&&, auto&&) { onMainThread(s_instance, [] { s_instance->refresh(); }); };
        s_watcher.Added(changed);
        s_watcher.Removed(changed);
        s_watcher.Updated([](auto&&, auto&&) {});
        s_watcher.Start();
    });
}

Bluetooth::Bluetooth(QObject* parent)
    : QObject(parent) {
    s_instance = this;
    m_refresh.setSingleShot(true);
    m_refresh.setInterval(300);
    connect(&m_refresh, &QTimer::timeout, this, &Bluetooth::readDevices);
    connect(&m_poll, &QTimer::timeout, this, &Bluetooth::readDevices);
    m_poll.start(5000);
    readRadio();
}

Bluetooth* Bluetooth::instance() {
    return s_instance;
}

void Bluetooth::refresh() {
    if (!m_refresh.isActive())
        m_refresh.start();
}

void Bluetooth::readRadio() {
    onWinrtThread("Reading the Bluetooth adapter", [this] {
        for (const auto& radio : Radio::GetRadiosAsync().get()) {
            if (radio.Kind() == RadioKind::Bluetooth)
                s_radio = radio;
        }
        if (!s_radio)
            return;
        s_radio.StateChanged([this](auto&&, auto&&) { onMainThread(this, [this] { refresh(); }); });
        onMainThread(this, [this] {
            auto* const adapter = owned(new BluetoothAdapter(this));
            adapter->update_name(QHostInfo::localHostName());
            m_adapters.insertObject(adapter);
            update_defaultAdapter(adapter);
            readDevices();
        });
    });
}

void Bluetooth::readDevices() {
    if (!defaultAdapter() || std::exchange(m_busy, true))
        return;
    onWinrtThread("Reading Bluetooth devices", [this, discovering = defaultAdapter()->discovering()] {
        const auto done = qScopeGuard([this] { onMainThread(this, [this] { m_busy = false; }); });
        const auto state = s_radio.State();
        onMainThread(this, [this, state] {
            defaultAdapter()->update_state(state == RadioState::On        ? BluetoothAdapterState::Enabled
                                           : state == RadioState::Disabled ? BluetoothAdapterState::Blocked
                                                                          : BluetoothAdapterState::Disabled);
        });

        const winrt::param::iterable<winrt::hstring> wanted{ L"System.Devices.Aep.IsConnected",
            L"System.Devices.Aep.IsPaired", L"System.Devices.Aep.ContainerId", L"System.Devices.Aep.DeviceAddress",
            L"System.Devices.Aep.Bluetooth.Cod.Major", L"System.Devices.Aep.Bluetooth.Cod.Minor" };
        QList<DeviceInfo> out;
        const auto add = [&](const DeviceInformation& device) {
            DeviceInfo info;
            info.id = toQString(device.Id());
            info.name = toQString(device.Name());
            const auto address = device.Properties().TryLookup(L"System.Devices.Aep.DeviceAddress");
            info.address = address ? toQString(winrt::unbox_value_or<winrt::hstring>(address, L"")).toUpper()
                                   : info.id.section(u'-', -1).toUpper();
            // Phones and headsets often show up once for each kind of Bluetooth
            for (auto& other : out) {
                if (other.address == info.address || (!info.name.isEmpty() && other.name == info.name && other.paired)) {
                    other.connected |= deviceProperty<bool>(device, L"System.Devices.Aep.IsConnected").value_or(false);
                    return;
                }
            }
            info.connected = deviceProperty<bool>(device, L"System.Devices.Aep.IsConnected").value_or(false);
            info.paired = deviceProperty<bool>(device, L"System.Devices.Aep.IsPaired").value_or(device.Pairing().IsPaired());
            if (const auto container = deviceProperty<winrt::guid>(device, L"System.Devices.Aep.ContainerId"))
                info.container = guidText(*container);
            const auto major = deviceProperty<uint16_t>(device, L"System.Devices.Aep.Bluetooth.Cod.Major").value_or(0);
            const auto minor = deviceProperty<uint16_t>(device, L"System.Devices.Aep.Bluetooth.Cod.Minor").value_or(0);
            info.icon = iconFor((quint32(major) << 8U) | (quint32(minor) << 2U), info.name);
            out << info;
        };
        using winrt::Windows::Devices::Bluetooth::BluetoothDevice;
        using winrt::Windows::Devices::Bluetooth::BluetoothLEDevice;
        const auto query = [&](const winrt::hstring& selector) {
            for (const auto& device :
                DeviceInformation::FindAllAsync(selector, wanted, DeviceInformationKind::AssociationEndpoint).get())
                add(device);
        };
        query(BluetoothDevice::GetDeviceSelectorFromPairingState(true));
        query(BluetoothLEDevice::GetDeviceSelectorFromPairingState(true));
        // The search for new ones keeps the system's list of these up to date
        if (discovering && state == RadioState::On) {
            query(BluetoothDevice::GetDeviceSelectorFromPairingState(false));
            query(BluetoothLEDevice::GetDeviceSelectorFromPairingState(false));
        }

        constexpr auto k_battery = L"{104EA319-6EE2-4701-BD47-8DDBF425BBE5} 2";
        for (auto& info : out) {
            if (!info.connected || info.container.isEmpty())
                continue;
            const auto selector = u"System.Devices.ContainerId:=\"%1\""_s.arg(info.container);
            for (const auto& part : DeviceInformation::FindAllAsync(winrt::hstring(selector.toStdWString()),
                     winrt::param::iterable<winrt::hstring>{ winrt::hstring(k_battery) }, DeviceInformationKind::Device)
                                        .get()) {
                if (const auto level = deviceProperty<uint8_t>(part, k_battery))
                    info.battery = *level / 100.0;
            }
        }
        onMainThread(this, [this, out] { apply(out); });
    });
}

void Bluetooth::apply(const QList<DeviceInfo>& devices) {
    const auto old = m_devices.valueList();
    QList<BluetoothDevice*> next;
    for (const auto& info : devices) {
        const auto it = std::ranges::find_if(old, [&](auto* device) { return device->id == info.id; });
        auto* const device = it != old.end() ? *it : owned(new BluetoothDevice(this));
        device->id = info.id;
        device->address = info.address;
        device->apply(info);
        next << device;
    }
    m_devices.diffUpdate(next);
    for (auto* const device : old) {
        if (!next.contains(device))
            device->deleteLater();
    }
}

} // namespace qs::bluetooth
