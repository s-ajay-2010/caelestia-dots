#include "windowblur.hpp"

#include <qcoreapplication.h>
#include <qhash.h>
#include <qimage.h>
#include <qsemaphore.h>
#include <qset.h>
#include <qthread.h>

#include <windows.h>
#include <dwmapi.h>

#include "blur.hpp"
#include "desktop.hpp"

namespace caelestia::win {

using Qt::StringLiterals::operator""_s;

namespace {

constexpr UINT k_settings = WM_APP;
constexpr auto k_class = L"CaelestiaBlur";
// A new window fades in. Its backdrop would be there at once and flash
constexpr ULONGLONG k_fadeIn = 180;

struct Screen {
    RECT rect{};
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
};

struct Backdrop {
    HWND window = nullptr;
    RECT rect{};
    bool shown = false;
};

/// Everything here belongs to the one thread that runs it, so that a busy interface can't make it lag behind.
class Worker {
public:
    explicit Worker(std::function<std::pair<bool, QString>()> settings)
        : m_settings(std::move(settings)) {}

    void run(const std::function<void()>& ready) {
        s_worker = this;
        WNDCLASSW type{};
        type.lpfnWndProc = proc;
        type.hInstance = GetModuleHandleW(nullptr);
        type.lpszClassName = k_class;
        RegisterClassW(&type);

        MSG msg;
        PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE); // Makes the message queue
        ready();

        const std::pair<DWORD, DWORD> ranges[] = {
            { EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND },
            { EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZEEND },
            { EVENT_OBJECT_DESTROY, EVENT_OBJECT_REORDER },
            { EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE },
            { EVENT_OBJECT_CLOAKED, EVENT_OBJECT_UNCLOAKED },
        };
        QList<HWINEVENTHOOK> hooks;
        for (const auto& [first, last] : ranges)
            hooks << SetWinEventHook(first, last, nullptr, event, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
        // The opacity of a window changes without an event
        const auto slow = SetTimer(nullptr, 0, 1000, nullptr);

        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (!msg.hwnd && msg.message == k_settings) {
                load();
            } else if (!msg.hwnd && msg.message == WM_TIMER) {
                if (msg.wParam == m_soon) {
                    KillTimer(nullptr, m_soon);
                    m_soon = 0;
                }
                sync();
            } else {
                DispatchMessageW(&msg);
            }
        }

        KillTimer(nullptr, slow);
        for (auto* const hook : std::as_const(hooks))
            UnhookWinEvent(hook);
        for (const auto& backdrop : std::as_const(m_backdrops))
            DestroyWindow(backdrop.window);
        clearScreens();
        s_worker = nullptr;
    }

private:
    static LRESULT CALLBACK proc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        switch (message) {
        case WM_ERASEBKGND:
            return 1;
        case WM_NCHITTEST:
            return HTTRANSPARENT;
        case WM_PAINT: {
            PAINTSTRUCT paint;
            auto* const dc = BeginPaint(window, &paint);
            RECT at{};
            GetWindowRect(window, &at);
            for (const auto& screen : std::as_const(s_worker->m_screens)) {
                RECT part{};
                if (IntersectRect(&part, &at, &screen.rect)) {
                    BitBlt(dc, part.left - at.left, part.top - at.top, part.right - part.left, part.bottom - part.top,
                        screen.dc, part.left - screen.rect.left, part.top - screen.rect.top, SRCCOPY);
                }
            }
            EndPaint(window, &paint);
            return 0;
        }
        default:
            return DefWindowProcW(window, message, wParam, lParam);
        }
    }

    static void CALLBACK event(HWINEVENTHOOK, DWORD event, HWND window, LONG object, LONG child, DWORD, DWORD) {
        if (event == EVENT_OBJECT_REORDER) {
            if (window == GetDesktopWindow())
                s_worker->soon();
            return;
        }
        if (object != OBJID_WINDOW || child != CHILDID_SELF || !window)
            return;
        const auto known = s_worker->m_backdrops.contains(window);
        if (event == EVENT_OBJECT_LOCATIONCHANGE) {
            if (known)
                s_worker->place(window);
            // At once, as GlazeWM may end it before the timer does
            if (GetAncestor(window, GA_ROOT) == window && isArranged(window) && !s_worker->m_snapped.contains(window)) {
                s_worker->m_snapped.insert(window, 0);
                s_worker->soon(60);
            }
            return;
        }
        // Gone at once, or the backdrop would stay for a moment without its window
        if (known && (event == EVENT_OBJECT_HIDE || event == EVENT_OBJECT_DESTROY || event == EVENT_OBJECT_CLOAKED))
            s_worker->hide(window);
        if (event == EVENT_OBJECT_DESTROY)
            s_worker->m_seen.remove(window);
        if (known || GetAncestor(window, GA_ROOT) == window)
            s_worker->soon();
    }

    void soon(UINT delay = 8) {
        if (!m_soon)
            m_soon = SetTimer(nullptr, 0, delay, nullptr);
    }

    static QList<RECT> monitors() {
        QList<RECT> rects;
        EnumDisplayMonitors(
            nullptr, nullptr,
            [](HMONITOR, HDC, LPRECT rect, LPARAM list) -> BOOL {
                *reinterpret_cast<QList<RECT>*>(list) << *rect;
                return TRUE;
            },
            reinterpret_cast<LPARAM>(&rects));
        return rects;
    }

    void clearScreens() {
        for (const auto& screen : std::as_const(m_screens)) {
            DeleteDC(screen.dc);
            DeleteObject(screen.bitmap);
        }
        m_screens.clear();
    }

    void load() {
        const auto [enabled, wallpaper] = m_settings();
        m_enabled = enabled && !wallpaper.isEmpty();
        if (m_enabled && (wallpaper != m_wallpaper || m_screens.isEmpty())) {
            clearScreens();
            m_wallpaper = wallpaper;
            for (const auto& rect : monitors()) {
                const QSize size(rect.right - rect.left, rect.bottom - rect.top);
                const auto image = blurredWallpaper(wallpaper, size)
                                       .scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                                       .convertToFormat(QImage::Format_RGB32);
                if (image.isNull())
                    continue;
                BITMAPINFO info{};
                info.bmiHeader = { sizeof(BITMAPINFOHEADER), size.width(), -size.height(), 1, 32, BI_RGB, 0, 0, 0, 0, 0 };
                void* bits = nullptr;
                Screen screen{ .rect = rect, .dc = CreateCompatibleDC(nullptr) };
                screen.bitmap = CreateDIBSection(screen.dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
                if (!screen.bitmap) {
                    DeleteDC(screen.dc);
                    continue;
                }
                memcpy(bits, image.constBits(), static_cast<size_t>(image.sizeInBytes()));
                SelectObject(screen.dc, screen.bitmap);
                m_screens << screen;
            }
            m_enabled = !m_screens.isEmpty();
            for (const auto& backdrop : std::as_const(m_backdrops))
                InvalidateRect(backdrop.window, nullptr, FALSE);
        }
        sync();
    }

    static bool wants(HWND window) {
        if (!IsWindowVisible(window) || IsIconic(window))
            return false;
        const auto style = GetWindowLongPtrW(window, GWL_EXSTYLE);
        if (!(style & WS_EX_LAYERED) || (style & (WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT)))
            return false;
        COLORREF key = 0;
        BYTE alpha = 255;
        DWORD flags = 0;
        if (!GetLayeredWindowAttributes(window, &key, &alpha, &flags) || !(flags & LWA_ALPHA) || alpha == 0 || alpha == 255)
            return false;
        DWORD cloaked = 0;
        DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
        if (cloaked)
            return false;
        DWORD process = 0;
        GetWindowThreadProcessId(window, &process);
        return process != GetCurrentProcessId();
    }

    static bool isArranged(HWND window) {
        static const auto ask =
            reinterpret_cast<BOOL(WINAPI*)(HWND)>(GetProcAddress(GetModuleHandleW(L"user32"), "IsWindowArranged"));
        return ask && ask(window);
    }

    /// Windows draws windows that it takes for snapped with square corners, wherever they are by now. A drag by the title
    /// bar or a double click on the upper edge is enough for that.
    void unsnap() {
        EnumWindows(
            [](HWND window, LPARAM) -> BOOL {
                if (IsWindowVisible(window) && !IsIconic(window) && isArranged(window) && !s_worker->m_snapped.contains(window))
                    s_worker->m_snapped.insert(window, 0);
                return TRUE;
            },
            0);
        if (m_snapped.isEmpty())
            return;
        // Not while someone still holds the window
        if ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) || (GetAsyncKeyState(VK_RBUTTON) & 0x8000)) {
            soon(60);
            return;
        }
        bool back = false;
        for (auto it = m_snapped.begin(); it != m_snapped.end();) {
            if (IsWindow(it.key()) && isArranged(it.key())) {
                if (it.value()++ < 3) { // Some programs may refuse
                    leaveSnap(it.key());
                    soon(60);
                }
                ++it;
                continue;
            }
            redrawCorners(it.key());
            it = m_snapped.erase(it);
            back = true;
        }
        // GlazeWM does not notice a double click on the edge, which makes the window as high as the screen
        if (back)
            QMetaObject::invokeMethod(qApp, [] { Desktop::instance()->command(u"wm-redraw"_s); }, Qt::QueuedConnection);
    }

    /// Only going back to its normal place ends it, so that becomes the present one.
    static void leaveSnap(HWND window) {
        RECT rect{};
        WINDOWPLACEMENT placement{};
        placement.length = sizeof(placement);
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        if (!GetWindowRect(window, &rect) || !GetWindowPlacement(window, &placement) ||
            !GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info))
            return;
        // It counts from the work area
        placement.rcNormalPosition = rect;
        OffsetRect(&placement.rcNormalPosition, info.rcMonitor.left - info.rcWork.left, info.rcMonitor.top - info.rcWork.top);
        placement.showCmd = SW_SHOWNOACTIVATE;
        placement.flags = WPF_ASYNCWINDOWPLACEMENT;
        SetWindowPlacement(window, &placement);
    }

    /// The corners of a window that is not snapped any more stay square until it moves. A pixel there and back is enough,
    /// and nobody sees it. Setting the corners again is not.
    static void redrawCorners(HWND window) {
        RECT rect{};
        if (!GetWindowRect(window, &rect))
            return;
        for (const int by : { 1, 0 })
            SetWindowPos(window, nullptr, rect.left + by, rect.top, 0, 0,
                SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_ASYNCWINDOWPOS);
    }

    void sync() {
        unsnap();
        if (m_enabled) {
            const auto now = monitors();
            const bool same = std::ranges::equal(now, m_screens, [](const RECT& a, const Screen& b) { return EqualRect(&a, &b.rect); });
            if (!same) {
                clearScreens();
                PostThreadMessageW(GetCurrentThreadId(), k_settings, 0, 0);
                return;
            }
        }
        QList<HWND> windows;
        if (m_enabled) {
            EnumWindows(
                [](HWND window, LPARAM list) -> BOOL {
                    if (wants(window))
                        *reinterpret_cast<QList<HWND>*>(list) << window;
                    return TRUE;
                },
                reinterpret_cast<LPARAM>(&windows));
        }
        const auto now = GetTickCount64();
        for (auto* const window : std::as_const(windows)) {
            if (!m_seen.contains(window))
                m_seen.insert(window, m_started ? now : 0);
            if (now - m_seen.value(window) < k_fadeIn) {
                soon(60);
                continue;
            }
            place(window);
        }
        m_started = true;
        for (auto it = m_backdrops.begin(); it != m_backdrops.end();) {
            if (windows.contains(it.key())) {
                ++it;
                continue;
            }
            DestroyWindow(it->window);
            it = m_backdrops.erase(it);
        }
    }

    void hide(HWND window) {
        auto& backdrop = m_backdrops[window];
        ShowWindow(backdrop.window, SW_HIDE);
        backdrop.shown = false;
    }

    void place(HWND window) {
        RECT rect{};
        if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &rect, sizeof(rect))) || IsRectEmpty(&rect))
            return;
        auto& backdrop = m_backdrops[window];
        if (!backdrop.window) {
            backdrop.window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT, k_class, L"",
                WS_POPUP | WS_DISABLED, 0, 0, 0, 0, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
            const BOOL off = TRUE;
            DwmSetWindowAttribute(backdrop.window, DWMWA_TRANSITIONS_FORCEDISABLED, &off, sizeof(off));
            const COLORREF none = 0xFFFFFFFE; // DWMWA_COLOR_NONE
            DwmSetWindowAttribute(backdrop.window, DWMWA_BORDER_COLOR, &none, sizeof(none));
        }
        const bool below = GetWindow(window, GW_HWNDNEXT) == backdrop.window;
        const bool same = EqualRect(&rect, &backdrop.rect);
        if (below && same && backdrop.shown)
            return;
        if (!same) {
            // Full screen windows have square corners
            const bool full = std::ranges::any_of(m_screens, [&](const Screen& screen) { return EqualRect(&screen.rect, &rect); });
            const auto corners = full ? DWMWCP_DONOTROUND : DWMWCP_ROUND;
            DwmSetWindowAttribute(backdrop.window, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
        }
        SetWindowPos(backdrop.window, below ? nullptr : window, rect.left, rect.top, rect.right - rect.left,
            rect.bottom - rect.top,
            SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOCOPYBITS | SWP_SHOWWINDOW | (below ? SWP_NOZORDER : 0));
        backdrop.rect = rect;
        backdrop.shown = true;
        // The picture stays with the screen while the window moves over it
        InvalidateRect(backdrop.window, nullptr, FALSE);
        UpdateWindow(backdrop.window);
    }

    static inline Worker* s_worker = nullptr;
    std::function<std::pair<bool, QString>()> m_settings;
    bool m_enabled = false;
    bool m_started = false;
    QString m_wallpaper;
    QList<Screen> m_screens;
    QHash<HWND, Backdrop> m_backdrops;
    QHash<HWND, ULONGLONG> m_seen;
    QHash<HWND, int> m_snapped; // And how often they were asked to leave that
    UINT_PTR m_soon = 0;
};

} // namespace

WindowBlur::WindowBlur(bool active, QObject* parent)
    : QObject(parent) {
    if (!active)
        return;
    QSemaphore ready;
    m_thread = QThread::create([this, &ready] {
        Worker worker([this] {
            const QMutexLocker lock(&m_mutex);
            return std::pair(m_enabled, m_wallpaper);
        });
        worker.run([this, &ready] {
            m_threadId = GetCurrentThreadId();
            ready.release();
        });
    });
    m_thread->start(QThread::HighPriority);
    ready.acquire();
}

WindowBlur::~WindowBlur() {
    if (!m_thread)
        return;
    PostThreadMessageW(m_threadId, WM_QUIT, 0, 0);
    m_thread->wait(2000);
    delete m_thread;
}

bool WindowBlur::enabled() const {
    const QMutexLocker lock(&m_mutex);
    return m_enabled;
}

QString WindowBlur::wallpaper() const {
    const QMutexLocker lock(&m_mutex);
    return m_wallpaper;
}

void WindowBlur::setEnabled(bool enabled) {
    {
        const QMutexLocker lock(&m_mutex);
        if (std::exchange(m_enabled, enabled) == enabled)
            return;
    }
    notify();
}

void WindowBlur::setWallpaper(const QString& path) {
    {
        const QMutexLocker lock(&m_mutex);
        if (m_wallpaper == path)
            return;
        m_wallpaper = path;
    }
    notify();
}

void WindowBlur::notify() {
    if (m_threadId)
        PostThreadMessageW(m_threadId, k_settings, 0, 0);
    emit changed();
}

} // namespace caelestia::win
