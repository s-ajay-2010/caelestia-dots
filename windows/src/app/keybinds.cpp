#include "keybinds.hpp"

#include <qclipboard.h>
#include <qcolor.h>
#include <qcoreapplication.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qfilesystemwatcher.h>
#include <qguiapplication.h>
#include <qjsonarray.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qloggingcategory.h>
#include <qprocess.h>
#include <qscreen.h>
#include <qtimer.h>
#include <qmutex.h>

#include <windows.h>
#include <dwmapi.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include "commands.hpp"
#include "desktop.hpp"
#include "desktopentry.hpp"
#include "hyprland.hpp"
#include "input.hpp"
#include "touchpad.hpp"
#include "winutil.hpp"
#include "workspaceslide.hpp"

Q_LOGGING_CATEGORY(lcKeys, "caelestia.keybinds", QtInfoMsg)

namespace caelestia::win {

using Qt::StringLiterals::operator""_s;
using qs::hyprland::GlobalShortcut;
using Microsoft::WRL::ComPtr;

namespace {

void windowAction(const QString& what) {
    auto* const desktop = Desktop::instance();
    if (desktop->activeAddress().isEmpty())
        return;
    const auto window = u"window = \"address:0x%1\""_s.arg(desktop->activeAddress());
    if (what == u"pip") {
        const auto* const screen = QGuiApplication::primaryScreen();
        const auto area = workArea(screen->geometry());
        const int width = area.width() / 4;
        const int height = width * 9 / 16;
        desktop->command(u"set-floating --shown-on-top --width %1px --height %2px --x-pos %3 --y-pos %4"_s.arg(width)
                             .arg(height)
                             .arg(area.right() - width - 20)
                             .arg(area.bottom() - height - 20));
    } else {
        desktop->dispatch(u"hl.dsp.window.%1({ %2 })"_s.arg(what, window));
    }
}

ComPtr<IAudioEndpointVolume> defaultVolume(bool microphone) {
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioEndpointVolume> volume;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices))) &&
        SUCCEEDED(devices->GetDefaultAudioEndpoint(microphone ? eCapture : eRender, eConsole, &device)))
        device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, &volume);
    return volume;
}

void changeVolume(const QString& change) {
    const auto volume = defaultVolume(change == u"mic");
    if (!volume)
        return;
    BOOL muted = FALSE;
    float level = 0;
    volume->GetMute(&muted);
    volume->GetMasterVolumeLevelScalar(&level);
    if (change == u"mute" || change == u"mic") {
        volume->SetMute(!muted, nullptr);
        return;
    }
    volume->SetMute(FALSE, nullptr);
    volume->SetMasterVolumeLevelScalar(std::clamp(level + change.toFloat() / 100, 0.0F, 1.0F), nullptr);
}

/// Win + left button moves the window below the pointer, Win + right button resizes it.
///
/// GlazeWM takes part when it sees Windows' own events for the start and end of a move: a tiled window comes
/// loose, the others close the gap, and it goes back in next to the window it is dropped on.
/// It only hears of a move once the animation for that is ready.
class WindowDrag : public QObject {
public:
    explicit WindowDrag(QObject* parent)
        : QObject(parent) {
        auto* const hook = MouseHook::instance();
        connect(hook, &MouseHook::dragStarted, this, &WindowDrag::start);
        connect(hook, &MouseHook::dragMoved, this, &WindowDrag::move);
        connect(hook, &MouseHook::dragEnded, this, [this] { end(); });
    }

private:
    void start(QPoint pos, bool resize) {
        auto* const window = windowAt({ pos.x(), pos.y() });
        if (!window || IsZoomed(window))
            return;
        m_window = window;
        m_state = State::Pressed;
        m_ending = false;
        m_resize = resize;
        m_from = pos;
        GetWindowRect(window, &m_rect);
        // Resizes from the corner nearest to the pointer
        m_left = pos.x() < (m_rect.left + m_rect.right) / 2;
        m_top = pos.y() < (m_rect.top + m_rect.bottom) / 2;
        takeForeground(reinterpret_cast<quintptr>(window));
    }

    void begin() {
        if (!m_window || m_state != State::Preparing)
            return;
        NotifyWinEvent(EVENT_SYSTEM_MOVESIZESTART, m_window, OBJID_WINDOW, CHILDID_SELF);
        m_state = State::Moving;
        move(m_last);
        if (m_ending)
            end();
    }

    static QRect monitorOf(HMONITOR monitor) {
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        GetMonitorInfoW(monitor, &info);
        const auto& rect = info.rcMonitor;
        return { rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top };
    }

    /// The topmost program window there. WindowFromPoint would return the shell's own overlay, which covers the
    /// whole screen and only lets clicks through.
    static HWND windowAt(POINT pos) {
        struct Search {
            POINT pos;
            HWND found = nullptr;
        } search{ pos };
        EnumWindows(
            [](HWND window, LPARAM param) -> BOOL {
                auto& search = *reinterpret_cast<Search*>(param);
                RECT rect{};
                DWORD cloaked = 0;
                if (!IsWindowVisible(window) || IsIconic(window) || !IsWindowEnabled(window) ||
                    (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TRANSPARENT) ||
                    FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &rect, sizeof(rect))) ||
                    !PtInRect(&rect, search.pos))
                    return TRUE;
                DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
                DWORD process = 0;
                GetWindowThreadProcessId(window, &process);
                // Of the shell only its real windows, such as the settings
                if (cloaked || (process == GetCurrentProcessId() && !(GetWindowLongPtrW(window, GWL_STYLE) & WS_THICKFRAME)))
                    return TRUE;
                wchar_t name[32]{};
                GetClassNameW(window, name, 32);
                const bool desktop = !wcscmp(name, L"WorkerW") || !wcscmp(name, L"Progman");
                search.found = desktop ? nullptr : window;
                return FALSE;
            },
            reinterpret_cast<LPARAM>(&search));
        return search.found;
    }

    void end() {
        if (!m_window)
            return;
        if (m_state == State::Preparing) {
            m_ending = true;
            return;
        }
        auto* const window = std::exchange(m_window, nullptr);
        if (m_state == State::Pressed)
            return;
        const auto go = [window, tiled = m_tiled] {
            if (tiled)
                Desktop::leaveTop(window);
            // The last step has to be done first. This waits for it, though not for a program that hangs
            DWORD_PTR result = 0;
            SendMessageTimeoutW(window, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 200, &result);
            NotifyWinEvent(EVENT_SYSTEM_MOVESIZEEND, window, OBJID_WINDOW, CHILDID_SELF);
        };
        if (m_tiled)
            Desktop::instance()->rearrange(
                { .monitor = monitorOf(MonitorFromPoint({ m_last.x(), m_last.y() }, MONITOR_DEFAULTTONEAREST)), .go = go });
        else
            go();
    }

    void move(QPoint pos) {
        if (!m_window)
            return;
        m_last = pos;
        if (m_state == State::Pressed && (pos - m_from).manhattanLength() >= k_threshold) {
            m_state = State::Preparing;
            m_tiled = Desktop::instance()->isTiled(reinterpret_cast<quintptr>(m_window));
            if (m_tiled && !m_resize)
                Desktop::instance()->rearrange({ .monitor = monitorOf(MonitorFromWindow(m_window, MONITOR_DEFAULTTONEAREST)),
                    .held = reinterpret_cast<quintptr>(m_window),
                    .go = [this] { begin(); } });
            else
                begin();
            return;
        }
        if (m_state != State::Moving)
            return;
        auto rect = m_rect;
        const auto by = pos - m_from;
        if (m_resize) {
            (m_left ? rect.left : rect.right) += by.x();
            (m_top ? rect.top : rect.bottom) += by.y();
        } else {
            OffsetRect(&rect, by.x(), by.y());
        }
        if (rect.right - rect.left < 120 || rect.bottom - rect.top < 80)
            return;
        SetWindowPos(m_window, nullptr, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top,
            SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
    }

    static constexpr int k_threshold = 5; // px. A click alone leaves the window where it is
    enum class State { Pressed, Preparing, Moving };

    HWND m_window = nullptr;
    State m_state = State::Pressed;
    bool m_ending = false; // Let go while preparing
    bool m_tiled = false;
    RECT m_rect{};
    QPoint m_from;
    QPoint m_last;
    bool m_resize = false;
    bool m_left = false;
    bool m_top = false;
};

void copyColour(QPoint pos) {
    HDC screen = GetDC(nullptr);
    const auto pixel = GetPixel(screen, pos.x(), pos.y());
    ReleaseDC(nullptr, screen);
    const auto name = QColor(GetRValue(pixel), GetGValue(pixel), GetBValue(pixel)).name();
    QGuiApplication::clipboard()->setText(name);
    runDetached({ u"notify-send"_s, u"-a"_s, u"Caelestia"_s, u"-u"_s, u"low"_s, u"Colour copied"_s, name });
}

ULONGLONG s_lastTap = 0;

/// An action is "kind argument":
///   shell <name>         one of the shell's own shortcuts, e.g. launcher
///   wm <command>         a GlazeWM command
///   special <name>       shows or hides a special workspace. Without a name, the open one or "special"
///   ws <where>           shows a workspace: 3, +1, or group 2
///   move <where>         takes the active window there
///   window <what>        close, pin or pip
///   volume <change>      10, -10, mute or mic
///   send <keys>          presses other keys, e.g. win+v
///   pick                 copies the colour of the next pixel clicked
///   app <name>           starts an installed app, by the name in the launcher
///   run <command line>   starts a program
void act(const QStringList& actions, bool pressed) {
    for (const auto& action : actions) {
        const auto kind = action.section(u' ', 0, 0);
        const auto argument = action.section(u' ', 1);
        if (kind == u"shell") {
            if (!GlobalShortcut::trigger(u"caelestia:"_s + argument, pressed) && pressed)
                qCWarning(lcKeys) << "The shell has no shortcut named" << argument;
        } else if (!pressed) {
            continue;
        } else if (kind == u"wm") {
            Desktop::instance()->command(argument);
        } else if (kind == u"special") {
            Desktop::instance()->dispatch(u"hl.dsp.workspace.toggle_special(\"%1\")"_s.arg(
                argument.isEmpty() ? Desktop::instance()->openSpecial() : argument));
        } else if (kind == u"ws" || kind == u"move") {
            Desktop::instance()->goTo(argument, kind == u"move");
        } else if (kind == u"window") {
            windowAction(argument);
        } else if (kind == u"volume") {
            changeVolume(argument);
        } else if (kind == u"send") {
            sendKeys(argument);
        } else if (kind == u"pick") {
            MouseHook::instance()->pick();
        } else if (kind == u"app") {
            if (auto* const app = DesktopEntries::heuristicLookup(argument))
                app->execute();
            else
                runDetached({ u"notify-send"_s, u"-a"_s, u"Caelestia"_s, argument + u" is not installed"_s,
                    u"Change the shortcut in ~/.config/caelestia/keybinds.json"_s });
        } else if (kind == u"run") {
            runDetached(QProcess::splitCommand(argument));
        }
    }
}

/// Swipes on the touchpad. "do": "workspaces" lets the workspaces follow the fingers, anything else is an action that
/// comes once they have gone far enough.
class Gestures {
public:
    struct Gesture {
        int fingers = 0;
        QString direction; // horizontal, left, right, up or down
        QStringList actions;
        double distance = 0; // mm
    };

    static Gestures& instance() {
        static auto* const s_instance = new Gestures;
        return *s_instance;
    }

    void set(const QList<Gesture>& gestures) {
        const QMutexLocker lock(&m_mutex);
        m_gestures = gestures;
    }

    void start(WorkspaceSlide* slide) {
        m_slide = slide;
        Touchpad::listen({
            .began = [this](int fingers, bool horizontal) { return begin(fingers, horizontal); },
            .moved = [this](double way) { move(way); },
            .ended = [this](double speed) { end(speed); },
        });
    }

private:
    static constexpr double k_workspace = 45; // mm for a whole workspace, about workspace_swipe_distance = 700
    static constexpr double k_distance = 10;
    static constexpr double k_flick = 120; // mm/s. A fast swipe may be shorter

    // All of these on the touchpad's thread

    bool begin(int fingers, bool horizontal) {
        if (!KeyboardHook::instance()->enabled())
            return false;
        const QMutexLocker lock(&m_mutex);
        m_open.clear();
        m_workspaces = false;
        m_distance = 0;
        for (const auto& gesture : std::as_const(m_gestures)) {
            const bool sideways = gesture.direction == u"horizontal" || gesture.direction == u"left" || gesture.direction == u"right";
            if (gesture.fingers != fingers || sideways != horizontal)
                continue;
            if (gesture.direction == u"horizontal" && gesture.actions.contains(u"workspaces"_s))
                m_workspaces = true;
            else
                m_open << gesture;
        }
        if (m_workspaces) {
            if (m_slide)
                m_slide->swipe(0);
            QMetaObject::invokeMethod(qApp, [this] {
                const auto strip = Desktop::instance()->strip();
                m_follows = m_slide && m_slide->available() && !strip.places.isEmpty();
                if (m_follows)
                    m_slide->beginSwipe(strip);
            }, Qt::QueuedConnection);
        }
        return m_workspaces || !m_open.isEmpty();
    }

    void move(double way) {
        m_distance = way;
        // Fingers to the left bring what is on the right
        if (m_workspaces && m_slide)
            m_slide->swipe(-way / k_workspace);
        fire(0);
    }

    void end(double speed) {
        fire(speed);
        m_open.clear();
        if (!m_workspaces)
            return;
        QMetaObject::invokeMethod(qApp, [this, way = -m_distance / k_workspace, speed = -speed / k_workspace] {
            if (m_follows) {
                m_slide->endSwipe(way, speed);
            } else if (const int by = std::clamp(WorkspaceSlide::landing(way, speed), -1, 1)) {
                Desktop::instance()->goTo(by > 0 ? u"+1"_s : u"-1"_s, false);
            }
        }, Qt::QueuedConnection);
    }

    void fire(double speed) {
        for (const auto& gesture : std::as_const(m_open)) {
            const double sign = gesture.direction == u"left" || gesture.direction == u"up" ? -1 : 1;
            const double wanted = gesture.distance > 0 ? gesture.distance : k_distance;
            const bool flick = gesture.distance <= 0 && speed * sign > k_flick && m_distance * sign > 2;
            if (m_distance * sign < wanted && !flick)
                continue;
            QMetaObject::invokeMethod(qApp, [actions = gesture.actions] {
                act(actions, true);
                act(actions, false);
            }, Qt::QueuedConnection);
            m_open.clear(); // Once per swipe
            return;
        }
    }

    QMutex m_mutex;
    QList<Gesture> m_gestures;
    QList<Gesture> m_open; // Of this swipe
    WorkspaceSlide* m_slide = nullptr;
    double m_distance = 0;
    bool m_workspaces = false;
    bool m_follows = false; // Main thread
};

QString configPath() {
    return qEnvironmentVariable("XDG_CONFIG_HOME") + u"/caelestia/keybinds.json"_s;
}

void loadGestures(const QJsonDocument& document) {
    QList<Gestures::Gesture> gestures;
    const auto entries = document.object().value(u"gestures"_s).toArray();
    for (const auto& entry : entries) {
        const auto actions = entry[u"do"_s];
        gestures << Gestures::Gesture{
            .fingers = entry[u"fingers"_s].toInt(),
            .direction = entry[u"swipe"_s].toString(),
            .actions = actions.isArray() ? actions.toVariant().toStringList() : QStringList{ actions.toString() },
            .distance = entry[u"distance"_s].toDouble(),
        };
    }
    Gestures::instance().set(gestures);
}

void load() {
    QFile file(configPath());
    if (!file.exists())
        file.setFileName(shareDir() + u"/keybinds.json"_s);
    if (!file.open(QFile::ReadOnly)) {
        qCWarning(lcKeys) << "No keybinds found";
        return;
    }
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError) {
        // Keeps the ones from before
        qCWarning(lcKeys) << file.fileName() << error.errorString() << "at" << error.offset;
        return;
    }
    QList<KeyboardHook::Binding> bindings;
    const auto entries = document.object().value(u"keybinds"_s).toArray();
    for (const auto& entry : entries) {
        const auto object = entry.toObject();
        const auto actions = object.value(u"do"_s);
        const auto keys = object.value(u"keys"_s);
        for (const auto& key : keys.isArray() ? keys.toArray() : QJsonArray{ keys }) {
            auto binding = KeyboardHook::parse(key.toString());
            if (binding.key == 0) {
                qCWarning(lcKeys) << "Unknown keys" << key.toString();
                continue;
            }
            binding.actions = actions.isArray() ? actions.toVariant().toStringList() : QStringList{ actions.toString() };
            binding.repeat = object.value(u"repeat"_s).toBool();
            bindings << binding;
        }
    }
    qCInfo(lcKeys) << bindings.size() << "keybinds from" << file.fileName();
    KeyboardHook::instance()->setBindings(bindings);

    // Files from before there were swipes get the usual ones
    QFile defaults(shareDir() + u"/keybinds.json"_s);
    if (!document.object().contains(u"gestures"_s) && defaults.open(QFile::ReadOnly))
        loadGestures(QJsonDocument::fromJson(defaults.readAll()));
    else
        loadGestures(document);
}

void openLauncher() {
    s_lastTap = GetTickCount64();
    act({ u"shell launcher"_s }, true);
    act({ u"shell launcher"_s }, false);
}

bool isStart(HWND window) {
    const auto name = QFileInfo(processPath(reinterpret_cast<quintptr>(window))).completeBaseName();
    return name == u"StartMenuExperienceHost" || name == u"SearchHost";
}

/// Windows' search has the same process as the search box in Start, so this looks for Start itself.
bool startIsOpen() {
    for (HWND window = nullptr; (window = FindWindowExW(nullptr, window, L"Windows.UI.Core.CoreWindow", nullptr));) {
        DWORD cloaked = 0;
        if (IsWindowVisible(window) &&
            SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked == 0 &&
            QFileInfo(processPath(reinterpret_cast<quintptr>(window))).completeBaseName() == u"StartMenuExperienceHost")
            return true;
    }
    return false;
}

/// Closes Start and opens the launcher. Start keeps the focus when another window asks for it, but Esc closes it.
void replaceStart() {
    static QTimer* s_timer = nullptr;
    static int s_tries = 0;
    static bool s_closing = false;
    if (!s_timer) {
        s_timer = new QTimer(qApp);
        s_timer->setInterval(30);
        QObject::connect(s_timer, &QTimer::timeout, qApp, [] {
            // It can get the focus before it can be seen or takes keys
            const bool open = isStart(GetForegroundWindow()) && startIsOpen();
            if (open && s_tries % 4 == 0) {
                sendKeys(u"escape"_s);
                s_closing = true;
            }
            if (!open && s_closing) {
                s_timer->stop();
                if (GetTickCount64() - s_lastTap >= 1500)
                    openLauncher();
            }
            if (++s_tries > 30)
                s_timer->stop();
        });
    }
    if (s_timer->isActive())
        return;
    s_tries = 0;
    s_closing = false;
    s_timer->start();
}

} // namespace

void startKeybinds(WorkspaceSlide* slide) {
    Gestures::instance().start(slide);
    auto* const hook = KeyboardHook::instance();
    QObject::connect(hook, &KeyboardHook::triggered, qApp, [](const QStringList& actions) { act(actions, true); });
    QObject::connect(hook, &KeyboardHook::released, qApp, [](const QStringList& actions) { act(actions, false); });
    QObject::connect(hook, &KeyboardHook::superTapped, qApp, openLauncher);
    // Windows opens Start all the same when it does not wait for the hook, or while the program in front runs as
    // administrator, which hides its keys from the shell. The launcher then takes its place
    SetWinEventHook(
        EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
        [](HWINEVENTHOOK, DWORD, HWND window, LONG, LONG, DWORD, DWORD) {
            if (isStart(window))
                replaceStart();
        },
        0, 0, WINEVENT_OUTOFCONTEXT);

    new WindowDrag(qApp);
    QObject::connect(MouseHook::instance(), &MouseHook::picked, qApp, copyColour);

    auto* const watcher = new QFileSystemWatcher(qApp);
    auto* const delay = new QTimer(watcher);
    delay->setSingleShot(true);
    delay->setInterval(200);
    const auto watch = [watcher] {
        // Editors replace the file, which ends the watch on it
        watcher->addPath(QFileInfo(configPath()).path());
        if (QFile::exists(configPath()))
            watcher->addPath(configPath());
    };
    QObject::connect(watcher, &QFileSystemWatcher::fileChanged, delay, qOverload<>(&QTimer::start));
    QObject::connect(delay, &QTimer::timeout, watcher, [watch] {
        load();
        watch();
    });
    watch();
    load();
}

} // namespace caelestia::win
