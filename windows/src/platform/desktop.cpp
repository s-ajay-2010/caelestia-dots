#include "desktop.hpp"
#include "winutil.hpp"
#include "power.hpp"

#include <qcoreapplication.h>
#include <qjsonarray.h>
#include <qjsondocument.h>
#include <qloggingcategory.h>
#include <qrect.h>
#include <qregularexpression.h>
#include <qset.h>
#include <qwebsocket.h>

#include <windows.h>
#include <dwmapi.h>

#include <algorithm>

namespace caelestia::win {

using Qt::StringLiterals::operator""_s;

namespace {

Q_LOGGING_CATEGORY(lcDesktop, "caelestia.win.desktop", QtInfoMsg)

const QStringList k_special = { u"special"_s, u"sysmon"_s, u"music"_s, u"communication"_s, u"todo"_s };

QString addressOf(HWND window) {
    return QString::number(reinterpret_cast<quintptr>(window), 16);
}

HWND windowOf(const QString& address) {
    return reinterpret_cast<HWND>(address.toULongLong(nullptr, 16));
}

constexpr int k_workspaces = 30; // Three groups of ten, as many as the GlazeWM config has

bool isSpecial(const QString& name) {
    return k_special.contains(name);
}

QString workspaceAddress(const QString& name) {
    return isSpecial(name) ? u"special:"_s + name : name;
}

QRect frameOf(HWND window) {
    RECT rect{};
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &rect, sizeof(rect))))
        GetWindowRect(window, &rect);
    return { rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top };
}

QString processName(DWORD pid) {
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process)
        return {};
    wchar_t path[1024];
    DWORD size = std::size(path);
    const bool ok = QueryFullProcessImageNameW(process, 0, path, &size);
    CloseHandle(process);
    if (!ok)
        return {};
    auto name = QString::fromWCharArray(path, static_cast<int>(size)).section(u'\\', -1);
    if (name.endsWith(u".exe", Qt::CaseInsensitive))
        name.chop(4);
    return name;
}

QVariantMap clientFor(HWND window) {
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    wchar_t buffer[512];
    const auto title = QString::fromWCharArray(buffer, GetWindowTextW(window, buffer, std::size(buffer)));
    const auto cls = QString::fromWCharArray(buffer, GetClassNameW(window, buffer, std::size(buffer)));
    const auto frame = frameOf(window);
    const auto process = processName(pid);
    return {
        { u"address"_s, u"0x"_s + addressOf(window) },
        { u"title"_s, title },
        { u"initialTitle"_s, title },
        { u"class"_s, process.isEmpty() ? cls : process },
        { u"initialClass"_s, cls },
        { u"pid"_s, static_cast<qlonglong>(pid) },
        { u"at"_s, QVariantList{ frame.x(), frame.y() } },
        { u"size"_s, QVariantList{ frame.width(), frame.height() } },
        { u"mapped"_s, true },
        { u"hidden"_s, false },
        { u"floating"_s, false },
        { u"fullscreen"_s, 0 },
        { u"xwayland"_s, false },
        { u"tags"_s, QVariantList{} },
        { u"pinned"_s, (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0 },
    };
}

bool isAppWindow(HWND window) {
    if (!IsWindowVisible(window) || GetWindowTextLengthW(window) == 0)
        return false;
    const auto style = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if ((style & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)) || (GetWindow(window, GW_OWNER) && !(style & WS_EX_APPWINDOW)))
        return false;
    DWORD cloaked = 0;
    DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    if (cloaked)
        return false;
    wchar_t cls[64];
    GetClassNameW(window, cls, std::size(cls));
    return wcscmp(cls, L"Progman") != 0 && wcscmp(cls, L"Windows.UI.Core.CoreWindow") != 0;
}

QList<HWND> topLevelWindows() {
    QList<HWND> windows;
    EnumWindows(
        [](HWND window, LPARAM param) -> BOOL {
            reinterpret_cast<QList<HWND>*>(param)->append(window);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&windows));
    return windows;
}

struct Screen {
    QString name;
    QRect rect;
    HMONITOR handle;
};

QList<Screen> screens() {
    QList<Screen> list;
    EnumDisplayMonitors(
        nullptr, nullptr,
        [](HMONITOR monitor, HDC, LPRECT, LPARAM param) -> BOOL {
            MONITORINFOEXW info{};
            info.cbSize = sizeof(info);
            GetMonitorInfoW(monitor, &info);
            const auto& r = info.rcMonitor;
            // "\\\\.\\DISPLAY1" without the prefix, since the name is also used as a folder
            reinterpret_cast<QList<Screen>*>(param)->append({ connectorName(QString::fromWCharArray(info.szDevice)),
                QRect(r.left, r.top, r.right - r.left, r.bottom - r.top), monitor });
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&list));
    return list;
}

void collectWindows(const QJsonObject& container, QList<QJsonObject>& out) {
    if (container.value(u"type").toString() == u"window") {
        out << container;
        return;
    }
    const auto children = container.value(u"children").toArray();
    for (const auto& child : children)
        collectWindows(child.toObject(), out);
}

QString layoutName(HKL layout) {
    wchar_t locale[LOCALE_NAME_MAX_LENGTH];
    wchar_t name[128];
    if (!LCIDToLocaleName(MAKELCID(LOWORD(layout), SORT_DEFAULT), locale, std::size(locale), 0) ||
        !GetLocaleInfoEx(locale, LOCALE_SENGLISHDISPLAYNAME, name, std::size(name)))
        return u"Unknown"_s;
    return QString::fromWCharArray(name);
}

} // namespace

Desktop* Desktop::instance() {
    static auto* const s_instance = new Desktop;
    return s_instance;
}

Desktop::Desktop()
    : QObject(qApp)
    , m_socket(new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this)) {
    m_reconnect.setSingleShot(true);
    connect(&m_reconnect, &QTimer::timeout, this, &Desktop::connectTiler);
    // While GlazeWM starts it can accept a connection and then not answer for 20 s
    m_connecting.setSingleShot(true);
    m_connecting.setInterval(3000);
    connect(&m_connecting, &QTimer::timeout, this, [this] {
        if (m_connected)
            return;
        m_socket->abort();
        m_reconnect.start(100);
    });

    m_pendingEnd.setSingleShot(true);
    m_pendingEnd.setInterval(600);
    connect(&m_pendingEnd, &QTimer::timeout, this, [this] { m_pending.clear(); });
    m_refresh.setSingleShot(true);
    m_refresh.setInterval(8); // One query for a burst of events
    connect(&m_refresh, &QTimer::timeout, this, [this] {
        if (m_connected)
            m_socket->sendTextMessage(u"query monitors"_s);
        else
            loadDesktop();
    });

    // Titles and focus have no push source without GlazeWM
    m_fallback.setInterval(500);
    connect(&m_fallback, &QTimer::timeout, this, [this] {
        if (!m_connected)
            loadDesktop();
    });
    m_fallback.start();

    connect(m_socket, &QWebSocket::connected, this, [this] {
        qCInfo(lcDesktop) << "Connected to GlazeWM";
        m_connected = true;
        m_fallback.stop();
        m_socket->sendTextMessage(u"sub --events all"_s);
        m_socket->sendTextMessage(u"query monitors"_s);
        emit tilerChanged();
    });
    connect(m_socket, &QWebSocket::disconnected, this, [this] {
        if (m_connected) {
            qCWarning(lcDesktop) << "GlazeWM went away, listing windows without it";
            m_connected = false;
            m_fallback.start();
            loadDesktop();
            emit tilerChanged();
        }
        m_reconnect.start(500);
    });
    connect(m_socket, &QWebSocket::errorOccurred, this, [this] {
        if (!m_connected)
            m_reconnect.start(500);
    });
    connect(m_socket, &QWebSocket::textMessageReceived, this, &Desktop::handleMessage);

    loadDesktop();
    connectTiler();
}

void Desktop::connectTiler() {
    if (m_connected)
        return;
    m_connecting.start();
    if (m_socket->state() == QAbstractSocket::UnconnectedState)
        m_socket->open(QUrl(u"ws://127.0.0.1:6123"_s));
}

void Desktop::refresh() {
    if (!m_refresh.isActive())
        m_refresh.start();
}

void Desktop::handleMessage(const QString& text) {
    const auto message = QJsonDocument::fromJson(text.toUtf8()).object();
    const auto data = message.value(u"data").toObject();

    if (message.value(u"messageType").toString() == u"event_subscription") {
        if (data.value(u"eventType").toString() == u"user_config_changed")
            emit rawEvent(u"configreloaded"_s, {});
        refresh();
        return;
    }

    if (!message.value(u"success").toBool(true)) {
        qCWarning(lcDesktop) << "GlazeWM rejected" << message.value(u"clientMessage").toString() << "-"
                             << message.value(u"error").toString();
        return;
    }
    if (message.value(u"clientMessage").toString() == u"query monitors")
        loadTree(data.value(u"monitors").toArray());
}

void Desktop::loadTree(const QJsonArray& monitors) {
    QList<QVariantMap> outClients;
    QList<QVariantMap> outWorkspaces;
    QList<QVariantMap> outMonitors;
    QString active;
    const auto allScreens = screens();

    for (const auto& value : monitors) {
        const auto monitor = value.toObject();
        auto name = connectorName(monitor.value(u"deviceName").toString());
        const auto handle = static_cast<quintptr>(monitor.value(u"handle").toInteger());
        for (const auto& screen : allScreens) {
            if (reinterpret_cast<quintptr>(screen.handle) == handle)
                name = screen.name;
        }

        QString shownNormal;
        QString shownSpecial;
        const auto monitorId = outMonitors.size();
        const auto workspaces = monitor.value(u"children").toArray();
        for (const auto& wsValue : workspaces) {
            const auto ws = wsValue.toObject();
            const auto wsName = ws.value(u"name").toString();
            const auto address = workspaceAddress(wsName);
            if (ws.value(u"isDisplayed").toBool())
                (isSpecial(wsName) ? shownSpecial : shownNormal) = address;

            QList<QJsonObject> windows;
            collectWindows(ws, windows);
            bool fullscreen = false;
            for (const auto& window : std::as_const(windows)) {
                const auto hwnd = reinterpret_cast<HWND>(static_cast<quintptr>(window.value(u"handle").toInteger()));
                const auto state = window.value(u"state").toObject();
                const auto stateType = state.value(u"type").toString();
                auto client = clientFor(hwnd);
                client[u"glazeId"_s] = window.value(u"id").toString();
                client[u"floating"_s] = stateType == u"floating";
                client[u"hidden"_s] = stateType == u"minimized";
                client[u"mapped"_s] = true;
                client[u"monitor"_s] = monitorId;
                client[u"workspace"_s] = QVariantMap{ { u"address"_s, address }, { u"name"_s, address } };
                if (stateType == u"fullscreen") {
                    client[u"fullscreen"_s] = state.value(u"maximized").toBool() ? 1 : 2;
                    fullscreen = true;
                }
                if (window.value(u"hasFocus").toBool())
                    active = addressOf(hwnd);
                outClients << client;
            }

            outWorkspaces << QVariantMap{
                { u"address"_s, address },
                { u"id"_s, wsName.toInt() },
                { u"name"_s, address },
                { u"type"_s, isSpecial(wsName) ? u"special"_s : u"normal"_s },
                { u"monitor"_s, name },
                { u"windows"_s, windows.size() },
                { u"hasfullscreen"_s, fullscreen },
            };
        }

        if (!shownNormal.isEmpty())
            m_lastNormal[name] = shownNormal;
        else
            shownNormal = m_lastNormal.value(name, u"1"_s);

        // A workspace that is hidden and empty no longer exists for GlazeWM, but the
        // one below an open special has to stay visible in the bar
        if (std::ranges::none_of(outWorkspaces, [&](const QVariantMap& ws) {
                return ws.value(u"address"_s) == shownNormal;
            })) {
            outWorkspaces << QVariantMap{
                { u"address"_s, shownNormal },
                { u"id"_s, shownNormal.toInt() },
                { u"name"_s, shownNormal },
                { u"type"_s, u"normal"_s },
                { u"monitor"_s, name },
                { u"windows"_s, 0 },
                { u"hasfullscreen"_s, false },
            };
        }

        outMonitors << QVariantMap{
            { u"id"_s, monitorId },
            { u"name"_s, name },
            { u"description"_s, monitor.value(u"hardwareId").toString() },
            { u"x"_s, monitor.value(u"x").toInt() },
            { u"y"_s, monitor.value(u"y").toInt() },
            { u"width"_s, monitor.value(u"width").toInt() },
            { u"height"_s, monitor.value(u"height").toInt() },
            { u"scale"_s, 1.0 },
            { u"focused"_s, monitor.value(u"hasFocus").toBool() },
            { u"activeWorkspace"_s, QVariantMap{ { u"address"_s, shownNormal }, { u"name"_s, shownNormal } } },
            { u"specialWorkspace"_s, QVariantMap{ { u"address"_s, shownSpecial }, { u"name"_s, shownSpecial } } },
        };
    }

    apply(std::move(outClients), std::move(outWorkspaces), std::move(outMonitors), active);
}

void Desktop::loadDesktop() {
    QList<QVariantMap> outClients;
    QList<QVariantMap> outWorkspaces;
    QList<QVariantMap> outMonitors;

    const auto foreground = GetForegroundWindow();
    const auto focusedMonitor = MonitorFromWindow(foreground, MONITOR_DEFAULTTOPRIMARY);
    const auto allScreens = screens();
    QString active;

    for (const auto& screen : allScreens) {
        const auto index = outMonitors.size();
        // Unique per monitor, and "1" on the first
        const auto address = QString::number(index + 1);
        int count = 0;
        bool fullscreen = false;
        const auto windows = topLevelWindows();
        for (auto* const window : windows) {
            if (!isAppWindow(window) || MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST) != screen.handle)
                continue;
            DWORD pid = 0;
            GetWindowThreadProcessId(window, &pid);
            if (pid == GetCurrentProcessId() && (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOPMOST))
                continue;
            auto client = clientFor(window);
            const bool covers = frameOf(window).contains(screen.rect);
            client[u"floating"_s] = true;
            client[u"hidden"_s] = IsIconic(window) != 0;
            client[u"monitor"_s] = index;
            client[u"fullscreen"_s] = covers && !IsZoomed(window) ? 2 : IsZoomed(window) ? 1 : 0;
            client[u"workspace"_s] = QVariantMap{ { u"address"_s, address }, { u"name"_s, address } };
            fullscreen = fullscreen || covers;
            ++count;
            if (window == foreground)
                active = addressOf(window);
            outClients << client;
        }
        outWorkspaces << QVariantMap{
            { u"address"_s, address },
            { u"id"_s, index + 1 },
            { u"name"_s, address },
            { u"type"_s, u"normal"_s },
            { u"monitor"_s, screen.name },
            { u"windows"_s, count },
            { u"hasfullscreen"_s, fullscreen },
        };
        outMonitors << QVariantMap{
            { u"id"_s, index },
            { u"name"_s, screen.name },
            { u"x"_s, screen.rect.x() },
            { u"y"_s, screen.rect.y() },
            { u"width"_s, screen.rect.width() },
            { u"height"_s, screen.rect.height() },
            { u"scale"_s, 1.0 },
            { u"focused"_s, screen.handle == focusedMonitor },
            { u"activeWorkspace"_s, QVariantMap{ { u"address"_s, address }, { u"name"_s, address } } },
            { u"specialWorkspace"_s, QVariantMap{ { u"address"_s, QString() }, { u"name"_s, QString() } } },
        };
    }

    apply(std::move(outClients), std::move(outWorkspaces), std::move(outMonitors), active);
}

void Desktop::apply(
    QList<QVariantMap> clients, QList<QVariantMap> workspaces, QList<QVariantMap> monitors, QString active) {
    if (clients == m_clients && workspaces == m_workspaces && monitors == m_monitors && active == m_active)
        return;

    const auto addresses = [](const QList<QVariantMap>& list) {
        QSet<QString> set;
        for (const auto& item : list)
            set << item.value(u"address"_s).toString();
        return set;
    };
    const auto before = addresses(m_clients);
    const auto after = addresses(clients);
    const auto shown = [](const QList<QVariantMap>& list, const QString& key) {
        QStringList out;
        for (const auto& monitor : list)
            out << monitor.value(key).toMap().value(u"address"_s).toString();
        return out;
    };
    const bool workspaceChanged = shown(m_monitors, u"activeWorkspace"_s) != shown(monitors, u"activeWorkspace"_s);
    const bool specialChanged = shown(m_monitors, u"specialWorkspace"_s) != shown(monitors, u"specialWorkspace"_s);
    const bool activeChanged = active != m_active;

    m_clients = std::move(clients);
    m_workspaces = std::move(workspaces);
    m_monitors = std::move(monitors);
    m_active = std::move(active);
    if (specialChanged || workspaceChanged) {
        for (const auto& monitor : std::as_const(m_monitors)) {
            const auto special = monitor.value(u"specialWorkspace"_s).toMap().value(u"address"_s).toString();
            if (m_pending == (special.isEmpty() ? monitor.value(u"activeWorkspace"_s).toMap().value(u"address"_s).toString() : special))
                m_pending.clear();
        }
    }
    emit changed();

    for (const auto& address : after - before)
        emit rawEvent(u"openwindow"_s, address.sliced(2));
    for (const auto& address : before - after)
        emit rawEvent(u"closewindow"_s, address.sliced(2));
    if (workspaceChanged)
        emit rawEvent(u"workspace"_s, shown(m_monitors, u"activeWorkspace"_s).value(0));
    if (specialChanged)
        emit rawEvent(u"activespecial"_s, shown(m_monitors, u"specialWorkspace"_s).value(0));
    if (activeChanged) {
        emit rawEvent(u"activewindow"_s, m_active);
        emit rawEvent(u"activewindowv2"_s, m_active);
        emit devicesChanged(); // Windows can keep a keyboard layout per window
    }
}

QList<QVariantMap> Desktop::stackedClients() const {
    QHash<QString, QVariantMap> byAddress;
    for (const auto& client : m_clients)
        byAddress.insert(client.value(u"address"_s).toString(), client);
    QList<QVariantMap> out;
    const auto windows = topLevelWindows();
    for (auto it = windows.crbegin(); it != windows.crend(); ++it) {
        if (const auto found = byAddress.constFind(u"0x"_s + addressOf(*it)); found != byAddress.cend())
            out << *found;
    }
    return out;
}

QString Desktop::idFor(const QString& address) const {
    for (const auto& client : m_clients) {
        if (client.value(u"address"_s).toString() == u"0x"_s + address)
            return client.value(u"glazeId"_s).toString();
    }
    return {};
}

void Desktop::command(const QString& command) {
    if (!m_connected) {
        qCDebug(lcDesktop) << "No GlazeWM to run" << command;
        return;
    }
    static const QRegularExpression k_moves(
        u"^(move --direction|resize|size|position|(toggle|set)-(floating|tiling|fullscreen))\\b"_s);
    const bool moves = k_moves.match(command).hasMatch();
    // Later ones wait too, to keep their order
    if (!moves && m_commands.isEmpty()) {
        m_socket->sendTextMessage(u"command "_s + command);
        return;
    }
    m_commands << command;
    const auto monitor = std::ranges::find_if(m_monitors, [](const QVariantMap& it) { return it.value(u"focused"_s).toBool(); });
    if (!moves)
        return;
    static const QRegularExpression k_tiles(u"^(toggle-(floating|tiling)|set-tiling)\\b"_s);
    auto* const active = windowOf(m_active);
    const bool lands = k_tiles.match(command).hasMatch() && active && (GetWindowLongPtrW(active, GWL_EXSTYLE) & WS_EX_TOPMOST);
    const auto go = [this, active, lands] {
        if (lands)
            leaveTop(active);
        for (const auto& waiting : std::exchange(m_commands, {}))
            m_socket->sendTextMessage(u"command "_s + waiting);
    };
    if (monitor == m_monitors.end())
        go();
    else
        rearrange({ .monitor = { monitor->value(u"x"_s).toInt(), monitor->value(u"y"_s).toInt(),
                        monitor->value(u"width"_s).toInt(), monitor->value(u"height"_s).toInt() },
            .go = go });
}

void Desktop::rearrange(const Rearrangement& request) {
    if (m_rearranging)
        m_rearranging(request);
    else
        request.go();
    // GlazeWM does not tell that a window floats now, or no longer does
    QTimer::singleShot(150, this, &Desktop::refresh);
}

void Desktop::leaveTop(void* window) {
    SetWindowPos(static_cast<HWND>(window), HWND_NOTOPMOST, 0, 0, 0, 0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_ASYNCWINDOWPOS);
    // Waits until it is done, though not for a program that hangs
    DWORD_PTR result = 0;
    SendMessageTimeoutW(static_cast<HWND>(window), WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 200, &result);
}

bool Desktop::isTiled(quintptr window) const {
    const auto address = u"0x"_s + addressOf(reinterpret_cast<HWND>(window));
    return m_connected && std::ranges::any_of(m_clients, [&](const QVariantMap& it) {
        return it.value(u"address"_s).toString() == address && !it.value(u"floating"_s).toBool() &&
               !it.value(u"hidden"_s).toBool() && it.value(u"fullscreen"_s).toInt() == 0;
    });
}

void Desktop::goTo(const QString& target, bool moveWindow) {
    const int current = std::max(focusedWorkspace().toInt(), 1);
    int wanted = target.section(u' ', -1).toInt();
    if (target.startsWith(u"group "))
        wanted = (wanted - 1) * 10 + (current - 1) % 10 + 1;
    else if (target.startsWith(u'+') || target.startsWith(u'-'))
        wanted += current;
    else
        wanted += (current - 1) / 10 * 10;
    wanted = std::clamp(wanted, 1, k_workspaces);
    if (moveWindow && wanted != current)
        switchTo(QString::number(wanted), true);
    else
        showWorkspace(QString::number(wanted));
}

QString Desktop::focusedWorkspace() const {
    if (!m_pending.isEmpty() && !m_pending.startsWith(u"special:"))
        return m_pending;
    for (const auto& monitor : m_monitors) {
        if (monitor.value(u"focused"_s).toBool())
            return monitor.value(u"activeWorkspace"_s).toMap().value(u"address"_s).toString();
    }
    return {};
}

void Desktop::reveal(quintptr window) {
    const auto address = u"0x"_s + addressOf(reinterpret_cast<HWND>(window));
    for (const auto& client : std::as_const(m_clients)) {
        if (client.value(u"address"_s).toString() != address)
            continue;
        const auto workspace = client.value(u"workspace"_s).toMap().value(u"address"_s).toString();
        const bool shown = std::ranges::any_of(m_monitors, [&](const QVariantMap& monitor) {
            const auto special = monitor.value(u"specialWorkspace"_s).toMap().value(u"address"_s).toString();
            return workspace == (special.isEmpty() ? monitor.value(u"activeWorkspace"_s).toMap().value(u"address"_s).toString() : special);
        });
        if (!shown)
            switchTo(workspace.startsWith(u"special:") ? workspace.sliced(8) : workspace);
        return;
    }
}

void Desktop::switchTo(const QString& name, bool takeWindow) {
    const auto to = workspaceAddress(name);
    const auto active = takeWindow ? m_active : QString();
    const auto go = [this, name, active] {
        if (!active.isEmpty())
            command(u"--id %1 move --workspace %2"_s.arg(idFor(active), name));
        command(u"focus --workspace "_s + name);
    };
    const auto addressIn = [](const QVariantMap& map, const QString& key) {
        return map.value(key).toMap().value(u"address"_s).toString();
    };

    // The monitor it is on, or the one with the focus if it does not exist yet
    QString monitorName;
    for (const auto& workspace : std::as_const(m_workspaces)) {
        if (workspace.value(u"address"_s).toString() == to)
            monitorName = workspace.value(u"monitor"_s).toString();
    }
    const QVariantMap* monitor = nullptr;
    for (const auto& candidate : std::as_const(m_monitors)) {
        if (monitorName.isEmpty() ? candidate.value(u"focused"_s).toBool() : candidate.value(u"name"_s) == monitorName)
            monitor = &candidate;
    }
    if (!monitor || !m_connected || !m_animation) {
        go();
        return;
    }
    const auto special = addressIn(*monitor, u"specialWorkspace"_s);
    auto from = special.isEmpty() ? addressIn(*monitor, u"activeWorkspace"_s) : special;
    // During a quick series of switches GlazeWM's answer is still on its way
    if (!m_pending.isEmpty())
        from = m_pending;
    m_pending = to;
    m_pendingEnd.start();
    if (from == to) {
        go();
        return;
    }

    WorkspaceSwitch request{
        .monitor = { monitor->value(u"x"_s).toInt(), monitor->value(u"y"_s).toInt(), monitor->value(u"width"_s).toInt(),
            monitor->value(u"height"_s).toInt() },
        .from = from,
        .to = to,
        .direction = to.toInt() < from.toInt() ? -1 : 1,
        .special = to.startsWith(u"special:") || from.startsWith(u"special:"),
        .opens = to.startsWith(u"special:"),
        .go = go,
    };
    for (const auto& client : std::as_const(m_clients)) {
        if (client.value(u"hidden"_s).toBool())
            continue;
        const auto window = client.value(u"address"_s).toString().toULongLong(nullptr, 16);
        const auto workspace = addressIn(client, u"workspace"_s);
        if (workspace == from)
            request.leaving << window;
        else if (workspace == to)
            request.entering << window;
    }
    if (!active.isEmpty()) {
        request.moved = active.toULongLong(nullptr, 16);
        request.entering << request.moved;
    }
    m_animation(request);
}

QString Desktop::openSpecial() const {
    if (!m_pending.isEmpty())
        return m_pending.startsWith(u"special:") ? m_pending.sliced(8) : QString();
    for (const auto& monitor : m_monitors) {
        if (monitor.value(u"focused"_s).toBool())
            return monitor.value(u"specialWorkspace"_s).toMap().value(u"address"_s).toString().section(u':', 1);
    }
    return {};
}

WorkspaceStrip Desktop::strip() {
    WorkspaceStrip strip;
    const int current = focusedWorkspace().toInt();
    const auto monitor = std::ranges::find_if(m_monitors, [](const QVariantMap& it) { return it.value(u"focused"_s).toBool(); });
    if (!m_connected || monitor == m_monitors.end() || current < 1 || !openSpecial().isEmpty())
        return strip;
    strip.monitor = { monitor->value(u"x"_s).toInt(), monitor->value(u"y"_s).toInt(), monitor->value(u"width"_s).toInt(),
        monitor->value(u"height"_s).toInt() };
    for (int i = 1; i <= k_workspaces; ++i) {
        const auto name = QString::number(i);
        // Like Hyprland, passes over those on other monitors, and goes on to ones that do not exist yet
        if (i != current && std::ranges::any_of(m_workspaces, [&](const QVariantMap& it) {
                return it.value(u"address"_s) == name && it.value(u"monitor"_s) != monitor->value(u"name"_s);
            }))
            continue;
        if (i == current)
            strip.current = static_cast<int>(strip.places.size());
        WorkspaceStrip::Place place{ .name = name, .windows = {} };
        for (const auto& client : std::as_const(m_clients)) {
            if (!client.value(u"hidden"_s).toBool() && client.value(u"workspace"_s).toMap().value(u"address"_s) == name)
                place.windows << client.value(u"address"_s).toString().toULongLong(nullptr, 16);
        }
        strip.places << place;
    }
    strip.go = [this](const QString& name) {
        m_pending = name;
        m_pendingEnd.start();
        command(u"focus --workspace "_s + name);
    };
    return strip;
}

void Desktop::showWorkspace(const QString& target) {
    static const QRegularExpression k_relative(u"^[rem]?([+-]\\d+)$"_s);
    if (const auto match = k_relative.match(target); match.hasMatch()) {
        goTo(match.captured(1), false);
        return;
    }
    const auto name = target.startsWith(u"special:") ? target.sliced(8) : target;
    if (!m_pending.isEmpty()) {
        if (m_pending != workspaceAddress(name))
            switchTo(name);
        return;
    }
    for (const auto& monitor : std::as_const(m_monitors)) {
        // Focusing what already has focus would jump back (toggle_workspace_on_refocus)
        const auto key = isSpecial(name) ? u"specialWorkspace"_s : u"activeWorkspace"_s;
        const bool covered = !isSpecial(name) &&
                             !monitor.value(u"specialWorkspace"_s).toMap().value(u"address"_s).toString().isEmpty();
        if (monitor.value(u"focused"_s).toBool() && !covered &&
            monitor.value(key).toMap().value(u"address"_s).toString() == workspaceAddress(name))
            return;
    }
    switchTo(name);
}

void Desktop::toggleSpecial(const QString& requested) {
    const auto name = requested.isEmpty() ? u"special"_s : requested;
    for (const auto& monitor : std::as_const(m_monitors)) {
        if (!monitor.value(u"focused"_s).toBool())
            continue;
        const auto open = monitor.value(u"specialWorkspace"_s).toMap().value(u"address"_s).toString();
        if (open == workspaceAddress(name)) {
            switchTo(monitor.value(u"activeWorkspace"_s).toMap().value(u"address"_s).toString());
            return;
        }
    }
    switchTo(name);
}

void Desktop::dispatch(const QString& request) {
    static const QRegularExpression k_call(u"^hl\\.dsp\\.([a-z_.]+)\\((.*)\\)$"_s);
    static const QRegularExpression k_field(u"(\\w+)\\s*=\\s*(?:\"([^\"]*)\"|(\\w+))"_s);

    const auto call = k_call.match(request.trimmed());
    if (!call.hasMatch()) {
        qCWarning(lcDesktop) << "Unknown dispatch" << request;
        return;
    }
    const auto name = call.captured(1);
    const auto args = call.captured(2).trimmed();
    QHash<QString, QString> fields;
    for (auto it = k_field.globalMatch(args); it.hasNext();) {
        const auto match = it.next();
        fields.insert(match.captured(1), match.captured(2).isEmpty() ? match.captured(3) : match.captured(2));
    }

    if (name == u"focus" && fields.contains(u"workspace"_s)) {
        showWorkspace(fields.value(u"workspace"_s));
        return;
    }
    if (name == u"workspace.toggle_special") {
        toggleSpecial(QString(args).remove(u'"'));
        return;
    }
    if (name == u"dpms") {
        const bool off = fields.value(u"action"_s) == u"disable";
        if (!powerActionAllowed("turn the screen on or off"))
            return;
        PostMessageW(HWND_BROADCAST, WM_SYSCOMMAND, SC_MONITORPOWER, off ? 2 : -1);
        if (!off)
            mouse_event(MOUSEEVENTF_MOVE, 0, 1, 0, 0);
        return;
    }

    auto address = fields.value(u"window"_s);
    address.remove(u"address:0x"_s);
    auto* const window = windowOf(address);
    if (!name.startsWith(u"window.") || !IsWindow(window)) {
        qCWarning(lcDesktop) << "Unknown dispatch" << request;
        return;
    }
    const auto id = idFor(address);
    if (name == u"window.kill" || name == u"window.close") {
        PostMessageW(window, WM_CLOSE, 0, 0);
    } else if (name == u"window.pin") {
        const bool pinned = GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOPMOST;
        SetWindowPos(window, pinned ? HWND_NOTOPMOST : HWND_TOPMOST, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
        refresh();
    } else if (!id.isEmpty() && name == u"window.float") {
        command(u"--id %1 toggle-floating --centered"_s.arg(id));
    } else if (!id.isEmpty() && name == u"window.move") {
        auto target = fields.value(u"workspace"_s);
        if (target.startsWith(u"special:"))
            target = target.sliced(8);
        command(u"--id %1 move --workspace %2"_s.arg(id, target));
        if (fields.value(u"follow"_s) == u"true")
            command(u"focus --workspace "_s + target);
    }
}

QByteArray Desktop::keyboardLayouts() {
    HKL list[16];
    const int count = GetKeyboardLayoutList(std::size(list), list);
    QString out = u"! layout\n"_s;
    for (int i = 0; i < count; ++i) {
        wchar_t country[16];
        GetLocaleInfoW(MAKELCID(LOWORD(list[i]), SORT_DEFAULT), LOCALE_SISO3166CTRYNAME, country, std::size(country));
        out += u"  %1  %2\n"_s.arg(QString::fromWCharArray(country).toLower(), layoutName(list[i]));
    }
    return (out + u'\n').toUtf8();
}

QJsonObject Desktop::devices() const {
    const auto thread = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
    auto* layout = GetKeyboardLayout(thread);
    if (!layout)
        layout = GetKeyboardLayout(0);

    HKL list[16];
    const int count = GetKeyboardLayoutList(std::size(list), list);
    QStringList codes;
    const auto code = [](HKL hkl) {
        wchar_t name[16];
        GetLocaleInfoW(MAKELCID(LOWORD(hkl), SORT_DEFAULT), LOCALE_SISO3166CTRYNAME, name, std::size(name));
        return QString::fromWCharArray(name).toLower();
    };
    for (int i = 0; i < count; ++i)
        codes << code(list[i]);

    return { { u"keyboards"_s,
        QJsonArray{ QJsonObject{
            { u"address"_s, u"0x1"_s },
            { u"name"_s, u"keyboard"_s },
            { u"layout"_s, codes.join(u',') },
            { u"active_keymap"_s, layoutName(layout) },
            { u"capsLock"_s, (GetKeyState(VK_CAPITAL) & 1) != 0 },
            { u"numLock"_s, (GetKeyState(VK_NUMLOCK) & 1) != 0 },
            { u"main"_s, true },
        } } } };
}

} // namespace caelestia::win
