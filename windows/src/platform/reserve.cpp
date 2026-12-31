#include "reserve.hpp"

#include <atomic>

#include <qcoreapplication.h>
#include <qdir.h>
#include <qfile.h>
#include <qjsonarray.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qloggingcategory.h>
#include <qprocess.h>
#include <qthread.h>

#include <windows.h>
#include <servprov.h>
#include <shellapi.h>
#include <tlhelp32.h>

#include "power.hpp"
#include "winutil.hpp"

Q_LOGGING_CATEGORY(lcReserve, "caelestia.reserve", QtInfoMsg)

namespace caelestia::win {

using Qt::StringLiterals::operator""_s;

namespace {

constexpr UINT k_callback = WM_APP + 1;
std::atomic_bool s_asking = false;

UINT edgeOf(Qt::Edge edge) {
    switch (edge) {
    case Qt::LeftEdge:
        return ABE_LEFT;
    case Qt::RightEdge:
        return ABE_RIGHT;
    case Qt::BottomEdge:
        return ABE_BOTTOM;
    default:
        return ABE_TOP;
    }
}

LONG sideOf(const RECT& rect, Qt::Edge edge) {
    switch (edge) {
    case Qt::LeftEdge:
        return rect.left;
    case Qt::RightEdge:
        return rect.right;
    case Qt::BottomEdge:
        return rect.bottom;
    default:
        return rect.top;
    }
}

QString stateFile() {
    return qEnvironmentVariable("XDG_STATE_HOME", QDir::homePath() + u"/.local/state"_s) +
           u"/caelestia/taskbar-state"_s;
}

bool isOurs(HWND window) {
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    return process == GetCurrentProcessId();
}

/// Explorer's. The tray icons come through a window of ours with the same class.
HWND taskbar() {
    HWND window = nullptr;
    while ((window = FindWindowExW(nullptr, window, L"Shell_TrayWnd", nullptr)) && isOurs(window)) {}
    return window;
}

/// shell32 talks to the first taskbar in z-order, so ours steps back meanwhile.
UINT_PTR appBar(DWORD message, APPBARDATA* data) {
    HWND ours = nullptr;
    while ((ours = FindWindowExW(nullptr, ours, L"Shell_TrayWnd", nullptr)) && !isOurs(ours)) {}
    constexpr UINT k_flags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;
    s_asking = true;
    // Again, should the tray's thread just have decided to bring it to the front
    for (int i = 0; ours && i < 3 && (i == 0 || FindWindowW(L"Shell_TrayWnd", nullptr) == ours); ++i)
        SetWindowPos(ours, HWND_BOTTOM, 0, 0, 0, 0, k_flags);
    const auto result = SHAppBarMessage(message, data);
    s_asking = false;
    if (ours)
        SetWindowPos(ours, HWND_TOPMOST, 0, 0, 0, 0, k_flags);
    return result;
}

/// Explorer shows its taskbars whenever it likes, so they also become see-through.
void setTaskbarOpaque(HWND bar, bool opaque) {
    const auto style = GetWindowLongPtrW(bar, GWL_EXSTYLE);
    if (!(style & WS_EX_LAYERED)) {
        if (opaque)
            return;
        SetWindowLongPtrW(bar, GWL_EXSTYLE, style | WS_EX_LAYERED);
    }
    SetLayeredWindowAttributes(bar, 0, opaque ? 255 : 0, LWA_ALPHA);
}

template <typename F> void eachTaskbar(F&& f) {
    if (auto* const main = taskbar())
        f(main);
    HWND other = nullptr;
    while ((other = FindWindowExW(nullptr, other, L"Shell_SecondaryTrayWnd", nullptr)))
        f(other);
}

/// Lives on the thread for everything that asks Explorer, which can take seconds to answer. The interface would
/// stand still all that time.
QObject* explorer() {
    static auto* const s_context = [] {
        auto* const thread = new QThread;
        auto* const context = new QObject;
        context->moveToThread(thread);
        thread->start();
        return context;
    }();
    return s_context;
}

template <typename F> void onExplorer(F&& f) {
    QMetaObject::invokeMethod(explorer(), std::forward<F>(f), Qt::QueuedConnection);
}

/// Waits until that thread has done everything so far. It may need our windows for that, so they keep answering.
void finishExplorer() {
    auto* const done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    onExplorer([done] { SetEvent(done); });
    const auto end = GetTickCount64() + 8000;
    for (auto now = GetTickCount64(); now < end; now = GetTickCount64()) {
        const auto result = MsgWaitForMultipleObjects(1, &done, FALSE, static_cast<DWORD>(end - now), QS_SENDMESSAGE);
        if (result == WAIT_OBJECT_0)
            CloseHandle(done);
        if (result != WAIT_OBJECT_0 + 1)
            break;
        MSG msg;
        PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
    }
}

} // namespace

ScreenReserve* ScreenReserve::instance() {
    static auto* const s_instance = new ScreenReserve;
    return s_instance;
}

ScreenReserve::ScreenReserve() {
    m_timer.setSingleShot(true);
    m_timer.setInterval(60); // The bar's zone is animated, tiling again for every step would flicker
    connect(&m_timer, &QTimer::timeout, this, &ScreenReserve::apply);
    m_check.setSingleShot(true);
    m_check.setInterval(700); // Windows changes the work area a little later
    connect(&m_check, &QTimer::timeout, this, &ScreenReserve::check);
    connect(qApp, &QCoreApplication::aboutToQuit, qApp, [this] {
        onExplorer([this] {
            m_timer.stop();
            m_check.stop();
            for (auto& bar : m_bars)
                remove(bar);
            m_bars.clear();
        });
        finishExplorer();
    });
    connect(SessionEvents::instance(), &SessionEvents::taskbarCreated, this, [this] {
        // Explorer forgot every app bar
        for (auto& bar : m_bars) {
            remove(bar);
            bar.applied = -1;
        }
        m_tries = 0;
        m_timer.start();
    });
    moveToThread(explorer()->thread());
}

LRESULT CALLBACK ScreenReserve::barProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == k_callback && wParam == ABN_POSCHANGED)
        instance()->barsChanged();
    return DefWindowProcW(window, message, wParam, lParam);
}

HWND ScreenReserve::createBar() {
    static const auto s_class = [] {
        WNDCLASSW cls{};
        cls.lpfnWndProc = barProc;
        cls.hInstance = GetModuleHandleW(nullptr);
        cls.lpszClassName = L"CaelestiaReserve";
        return RegisterClassW(&cls);
    }();
    return CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, MAKEINTATOM(s_class), L"", WS_POPUP, 0, 0, 1, 1,
        nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
}

void ScreenReserve::set(const void* owner, const QRect& screen, Qt::Edge edge, int size) {
    if (besideShell())
        return;
    onExplorer([this, owner, screen, edge, size] {
        auto& bar = m_bars[owner];
        if (bar.screen != screen || bar.edge != edge)
            bar.applied = -1;
        bar.screen = screen;
        bar.edge = edge;
        bar.size = size;
        if (bar.applied != size) {
            m_tries = 0;
            m_timer.start();
        }
    });
}

void ScreenReserve::clear(const void* owner) {
    onExplorer([this, owner] {
        const auto it = m_bars.find(owner);
        if (it == m_bars.end())
            return;
        remove(*it);
        m_bars.erase(it);
    });
}

void ScreenReserve::remove(Bar& bar) {
    if (!bar.window)
        return;
    APPBARDATA data{};
    data.cbSize = sizeof(data);
    data.hWnd = reinterpret_cast<HWND>(bar.window);
    appBar(ABM_REMOVE, &data);
    DestroyWindow(data.hWnd);
    bar.window = 0;
}

void ScreenReserve::apply() {
    for (auto& bar : m_bars) {
        if (bar.applied == bar.size)
            continue;
        APPBARDATA data{};
        data.cbSize = sizeof(data);
        data.uCallbackMessage = k_callback;
        if (!bar.window) {
            bar.window = reinterpret_cast<quintptr>(createBar());
            data.hWnd = reinterpret_cast<HWND>(bar.window);
            appBar(ABM_NEW, &data);
        }
        data.hWnd = reinterpret_cast<HWND>(bar.window);
        data.uEdge = edgeOf(bar.edge);
        const auto& s = bar.screen;
        data.rc = { s.left(), s.top(), s.right() + 1, s.bottom() + 1 };
        appBar(ABM_QUERYPOS, &data);
        switch (bar.edge) {
        case Qt::LeftEdge:
            data.rc.right = data.rc.left + bar.size;
            break;
        case Qt::RightEdge:
            data.rc.left = data.rc.right - bar.size;
            break;
        case Qt::BottomEdge:
            data.rc.top = data.rc.bottom - bar.size;
            break;
        default:
            data.rc.bottom = data.rc.top + bar.size;
            break;
        }
        appBar(ABM_SETPOS, &data);
        MoveWindow(data.hWnd, data.rc.left, data.rc.top, data.rc.right - data.rc.left, data.rc.bottom - data.rc.top,
            FALSE);
        bar.applied = bar.size;
    }
    m_check.start();
}

void ScreenReserve::check() {
    bool wrong = false;
    for (auto& bar : m_bars) {
        const RECT screen{ bar.screen.left(), bar.screen.top(), bar.screen.right() + 1, bar.screen.bottom() + 1 };
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        // A screen that has just changed gets new bars anyway
        if (bar.applied != bar.size || !GetMonitorInfoW(MonitorFromRect(&screen, MONITOR_DEFAULTTONEAREST), &info) ||
            !EqualRect(&info.rcMonitor, &screen))
            continue;
        const auto& work = info.rcWork;
        const int free = bar.edge == Qt::LeftEdge     ? work.left - screen.left
                         : bar.edge == Qt::RightEdge  ? screen.right - work.right
                         : bar.edge == Qt::BottomEdge ? screen.bottom - work.bottom
                                                      : work.top - screen.top;
        if (free < bar.size) {
            qCInfo(lcReserve) << "Explorer missed" << bar.edge << "of" << bar.screen;
            remove(bar);
            bar.applied = -1;
            wrong = true;
            continue;
        }
        if (free == bar.size)
            continue;
        // Something else had the edge when the bar came, usually the taskbar on its way out. Bars do not move up on
        // their own once that is gone
        APPBARDATA data{};
        data.cbSize = sizeof(data);
        data.hWnd = reinterpret_cast<HWND>(bar.window);
        data.uEdge = edgeOf(bar.edge);
        data.rc = screen;
        RECT now{};
        if (!GetWindowRect(data.hWnd, &now) || !appBar(ABM_QUERYPOS, &data))
            continue;
        const auto to = sideOf(data.rc, bar.edge);
        const auto side = sideOf(now, bar.edge);
        if (bar.edge == Qt::LeftEdge || bar.edge == Qt::TopEdge ? to >= side : to <= side)
            continue;
        qCInfo(lcReserve) << "Moving" << bar.edge << "of" << bar.screen << "from" << side << "to" << to;
        bar.applied = -1;
        wrong = true;
    }
    if (!wrong)
        m_tries = 0;
    else if (++m_tries <= 5)
        m_timer.start();
}

bool asksExplorer() {
    return s_asking;
}

namespace {

QTimer* s_hideTimer = nullptr; // Only while the taskbar is hidden by this process. Belongs to the thread above

void hideNow() {
    APPBARDATA data{};
    data.cbSize = sizeof(data);
    data.hWnd = taskbar();
    if (!data.hWnd)
        return;
    const auto state = appBar(ABM_GETSTATE, &data);
    QFile file(stateFile());
    if (!file.exists()) {
        QDir().mkpath(QFileInfo(file).absolutePath());
        if (file.open(QIODevice::WriteOnly))
            file.write(QByteArray::number(static_cast<qulonglong>(state)));
        file.close();
    }
    // Without auto-hide the taskbar would keep its share of the work area
    if (!(state & ABS_AUTOHIDE)) {
        data.lParam = static_cast<LPARAM>(state | ABS_AUTOHIDE);
        appBar(ABM_SETSTATE, &data);
    }
    static constexpr auto hide = [] {
        eachTaskbar([](HWND bar) {
            setTaskbarOpaque(bar, false);
            if (IsWindowVisible(bar))
                ShowWindow(bar, SW_HIDE);
        });
    };
    hide();
    // Explorer shows it again with the Start menu, search and notifications
    if (!s_hideTimer) {
        s_hideTimer = new QTimer(explorer());
        QObject::connect(s_hideTimer, &QTimer::timeout, s_hideTimer, hide);
        s_hideTimer->start(1000);
        DWORD explorer = 0;
        GetWindowThreadProcessId(data.hWnd, &explorer);
        SetWinEventHook(
            EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, nullptr,
            [](HWINEVENTHOOK, DWORD, HWND window, LONG object, LONG, DWORD, DWORD) {
                wchar_t name[32]{};
                if (object == OBJID_WINDOW && s_hideTimer->isActive() && GetClassNameW(window, name, 32) &&
                    (!wcscmp(name, L"Shell_TrayWnd") || !wcscmp(name, L"Shell_SecondaryTrayWnd"))) {
                    // Explorer can insist for half a second. Nobody sees the taskbar, so there is no need to answer
                    // each time
                    static bool s_waiting = false;
                    if (!std::exchange(s_waiting, true))
                        QTimer::singleShot(200, s_hideTimer, [] {
                            s_waiting = false;
                            if (s_hideTimer->isActive())
                                hide();
                        });
                }
            },
            explorer, 0, WINEVENT_OUTOFCONTEXT);
    }
}

void restoreNow() {
    if (s_hideTimer)
        s_hideTimer->stop();
    QFile file(stateFile());
    if (!file.open(QIODevice::ReadOnly))
        return;
    APPBARDATA data{};
    data.cbSize = sizeof(data);
    data.hWnd = taskbar();
    data.lParam = static_cast<LPARAM>(file.readAll().toLongLong());
    file.close();
    appBar(ABM_SETSTATE, &data);
    eachTaskbar([](HWND bar) {
        setTaskbarOpaque(bar, true);
        ShowWindow(bar, SW_SHOWNOACTIVATE);
    });
    file.remove();
}

} // namespace

void hideTaskbar() {
    onExplorer(hideNow);
}

void restoreTaskbar() {
    onExplorer(restoreNow);
    finishExplorer();
}

namespace {

QString tilerMark() {
    return qEnvironmentVariable("XDG_STATE_HOME") + u"/caelestia/tiler-started"_s;
}

QString tilerDir() {
    return qEnvironmentVariable("ProgramFiles") + u"/glzr.io/GlazeWM"_s;
}

/// Its command line tool has the same file name, but lives in a folder of its own.
bool isTilerTool(DWORD id) {
    auto* const process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
    if (!process)
        return false;
    wchar_t path[MAX_PATH * 2];
    DWORD size = std::size(path);
    const bool known = QueryFullProcessImageNameW(process, 0, path, &size);
    CloseHandle(process);
    return known && QString::fromWCharArray(path, size).endsWith(u"\\cli\\glazewm.exe"_s, Qt::CaseInsensitive);
}

bool tilerRuns() {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    bool found = false;
    for (BOOL ok = Process32FirstW(snapshot, &entry); ok && !found; ok = Process32NextW(snapshot, &entry))
        // One with a single thread never got going: if the shell dies while Windows starts GlazeWM, that stays suspended
        // for good, and only an administrator can end it
        found = _wcsicmp(entry.szExeFile, L"glazewm.exe") == 0 && entry.cntThreads > 1 &&
            !isTilerTool(entry.th32ProcessID);
    CloseHandle(snapshot);
    return found;
}

} // namespace

void startTiler() {
    if (tilerRuns())
        return;
    const auto program = QDir::toNativeSeparators(tilerDir() + u"/glazewm.exe"_s);
    if (!QFile::exists(program))
        return;
    // Its manifest asks for UI access, which CreateProcess refuses to give
    const auto result = ShellExecuteW(nullptr, L"open", reinterpret_cast<LPCWSTR>(program.utf16()), L"start", nullptr, SW_HIDE);
    QFile mark(tilerMark());
    if (reinterpret_cast<INT_PTR>(result) > 32 && mark.open(QIODevice::WriteOnly))
        mark.close();
}

namespace {

QByteArray askTiler(const QStringList& arguments) {
    QProcess process;
    process.setCreateProcessArgumentsModifier(
        [](QProcess::CreateProcessArguments* create) { create->flags |= CREATE_NO_WINDOW; });
    process.start(tilerDir() + u"/cli/glazewm.exe"_s, arguments);
    process.waitForFinished(5000);
    return process.readAllStandardOutput();
}

/// Shows windows that GlazeWM hid. It does so through Explorer's own interface for virtual desktops,
/// which has no header. The methods are called by their place in the table.
void uncloak(const QList<HWND>& windows) {
    static constexpr GUID k_shell{ 0xC2F03A33, 0x21F5, 0x47FA, { 0xB4, 0xBB, 0x15, 0x63, 0x62, 0xA2, 0xF2, 0x39 } };
    static constexpr GUID k_views{ 0x1841C6D7, 0x4F9D, 0x42C0, { 0xAF, 0x41, 0x87, 0x47, 0x53, 0x8F, 0x10, 0xE5 } };
    using GetViewForHwnd = HRESULT(STDMETHODCALLTYPE*)(IUnknown*, HWND, IUnknown**);
    using SetCloak = HRESULT(STDMETHODCALLTYPE*)(IUnknown*, UINT, int);
    const auto method = [](IUnknown* object, int index) { return (*reinterpret_cast<void***>(object))[index]; };

    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    IServiceProvider* shell = nullptr;
    IUnknown* views = nullptr;
    if (SUCCEEDED(CoCreateInstance(k_shell, nullptr, CLSCTX_LOCAL_SERVER, __uuidof(IServiceProvider),
            reinterpret_cast<void**>(&shell))) &&
        SUCCEEDED(shell->QueryService(k_views, k_views, reinterpret_cast<void**>(&views)))) {
        for (auto* const window : windows) {
            IUnknown* view = nullptr;
            if (!IsWindow(window) || FAILED(reinterpret_cast<GetViewForHwnd>(method(views, 6))(views, window, &view)) || !view)
                continue;
            reinterpret_cast<SetCloak>(method(view, 12))(view, 1, 0);
            view->Release();
        }
    }
    if (views)
        views->Release();
    if (shell)
        shell->Release();
    if (com)
        CoUninitialize();
}

} // namespace

void stopTiler() {
    if (!QFile::remove(tilerMark()) || !tilerRuns())
        return;
    QList<HWND> hidden;
    const auto windows = QJsonDocument::fromJson(askTiler({ u"query"_s, u"windows"_s }))[u"data"][u"windows"].toArray();
    for (const auto& window : windows) {
        if (window[u"displayState"].toString() != u"shown")
            hidden << reinterpret_cast<HWND>(static_cast<quintptr>(window[u"handle"].toInteger()));
    }
    askTiler({ u"command"_s, u"wm-exit"_s });
    for (int i = 0; i < 30 && tilerRuns(); ++i)
        QThread::msleep(100);
    // GlazeWM leaves the windows of the other workspaces hidden, and without it nothing could show them
    uncloak(hidden);
}

} // namespace caelestia::win
