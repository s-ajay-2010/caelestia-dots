#include "workspaceslide.hpp"

#include <qcoreapplication.h>
#include <qimage.h>
#include <qloggingcategory.h>
#include <qsemaphore.h>
#include <qthread.h>

#include <windows.h>
#include <d3d11.h>
#include <dcomp.h>
#include <dwmapi.h>
#include <wrl/client.h>

#include <array>
#include <cmath>
#include <memory>
#include <optional>

#include "blur.hpp"

namespace caelestia::win {

Q_LOGGING_CATEGORY(lcSlide, "caelestia.slide", QtInfoMsg)

using Microsoft::WRL::ComPtr;

namespace {

constexpr UINT k_start = WM_APP;
constexpr UINT k_blur = WM_APP + 1;
constexpr UINT k_beginSwipe = WM_APP + 2;
constexpr UINT k_endSwipe = WM_APP + 3;
constexpr UINT k_rearrange = WM_APP + 4;
constexpr auto k_class = L"CaelestiaSlide";
constexpr double k_fallbackEnd = 1500; // ms, should GlazeWM not answer
/// ms for the copies to give way to the windows. Some look different in a copy, such as those with acrylic
constexpr double k_fade = 120;
/// The group of the window that goes along
const auto k_moved = QStringLiteral("moved");
/// The group of all windows on the monitor while they change their places
const auto k_windows = QStringLiteral("windows");
constexpr double k_unchanged = 400; // ms after which GlazeWM will not move anything any more

/// A live copy of a window as a visual, which unlike DwmRegisterThumbnail can be clipped and moved with others.
/// Windows' own task view uses it, but it has no name and no documentation.
using CreateThumbnailVisual = HRESULT(WINAPI*)(
    HWND destination, HWND source, DWORD flags, DWM_THUMBNAIL_PROPERTIES* properties, void* device, void** visual, HTHUMBNAIL* id);
constexpr WORD k_createThumbnailVisual = 147;
constexpr DWORD k_enable3d = 0x4000000;

double now() {
    static const auto s_frequency = [] {
        LARGE_INTEGER value;
        QueryPerformanceFrequency(&value);
        return static_cast<double>(value.QuadPart);
    }();
    LARGE_INTEGER value;
    QueryPerformanceCounter(&value);
    return static_cast<double>(value.QuadPart) * 1000 / s_frequency;
}

/// Durations and curves of ~/.config/hypr/hyprland/animations.lua
struct Curve {
    double duration;
    double x1, y1, x2, y2;

    [[nodiscard]] double at(double ms) const {
        const double x = ms / duration;
        if (x <= 0)
            return 0;
        if (x >= 1)
            return 1;
        const auto bezier = [](double a, double b, double t) {
            return 3 * (1 - t) * (1 - t) * t * a + 3 * (1 - t) * t * t * b + t * t * t;
        };
        double low = 0;
        double high = 1;
        for (int i = 0; i < 30; ++i) {
            const double t = (low + high) / 2;
            (bezier(x1, x2, t) < x ? low : high) = t;
        }
        return bezier(y1, y2, low);
    }
};
constexpr Curve k_slide{ 500, 0.2, 0, 0, 1 };     // workspaces, "standard"
constexpr Curve k_move{ 600, 0.2, 0, 0, 1 };      // windowsMove, "standard"
constexpr Curve k_special{ 400, 0.05, 0.7, 0.1, 1 }; // specialWorkspace, "specialWorkSwitch"
constexpr Curve k_release{ 350, 0.1, 0.6, 0.2, 1 };  // Goes on where the fingers let go, instead of starting anew
constexpr double k_specialShift = 0.15;           // slidefadevert 15%

/// workspace_swipe_cancel_ratio and workspace_swipe_min_speed_to_force of gestures.lua, the latter in workspaces/s
constexpr double k_cancelRatio = 0.15;
constexpr double k_forceSpeed = 1.3;

struct SwipeEnd {
    double way;
    double speed;
};

struct Value {
    double from = 0;
    double to = 0;
    double begin = 0;
    const Curve* curve = &k_slide;

    [[nodiscard]] double at(double time) const { return from + (to - from) * curve->at(time - begin); }
    void go(double target, double time, const Curve& with) {
        from = at(time);
        to = target;
        begin = time;
        curve = &with;
    }
    [[nodiscard]] bool done(double time) const { return from == to || time - begin >= curve->duration; }
};

DWM_THUMBNAIL_PROPERTIES thumbnailProperties(const RECT& source, BYTE opacity) {
    DWM_THUMBNAIL_PROPERTIES properties{};
    properties.dwFlags = DWM_TNP_SOURCECLIENTAREAONLY | DWM_TNP_VISIBLE | DWM_TNP_RECTDESTINATION | DWM_TNP_RECTSOURCE |
                         DWM_TNP_OPACITY | k_enable3d;
    properties.opacity = opacity;
    properties.fVisible = TRUE;
    properties.rcDestination = { 0, 0, source.right - source.left, source.bottom - source.top };
    properties.rcSource = source;
    return properties;
}

struct Copy {
    HWND window = nullptr;
    RECT outer{}; // With the invisible borders
    RECT frame{}; // What one sees
    BYTE opacity = 255;
    ComPtr<IDCompositionVisual2> box;
    ComPtr<IDCompositionRectangleClip> clip;
    ComPtr<IDCompositionVisual2> still; // Goes against the slide, for the blur in it
    ComPtr<IDCompositionVisual2> blur;
    ComPtr<IDCompositionVisual2> zoom;
    ComPtr<IDCompositionVisual2> picture;
    HTHUMBNAIL thumbnail = nullptr;
    // Only while windows change their places
    Value left;
    Value top;
    Value width;
    Value height;

    [[nodiscard]] std::array<Value*, 4> values() { return { &left, &top, &width, &height }; }
};

struct Group {
    QString name;
    QList<Copy> copies;
    ComPtr<IDCompositionVisual2> visual;
    ComPtr<IDCompositionEffectGroup> effect;
    Value x;
    Value y;
    Value opacity{ .from = 1, .to = 1 };
    bool leaving = false;
};

BYTE opacityOf(HWND window) {
    COLORREF key = 0;
    BYTE alpha = 255;
    DWORD flags = 0;
    if (!(GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_LAYERED) ||
        !GetLayeredWindowAttributes(window, &key, &alpha, &flags) || !(flags & LWA_ALPHA))
        return 255;
    return alpha;
}

bool isCloaked(HWND window) {
    DWORD cloaked = 0;
    DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    return cloaked != 0;
}

/// Bottom to top
QList<HWND> stacked(const QList<quintptr>& windows) {
    struct Search {
        const QList<quintptr>& wanted;
        QList<HWND> found;
    } search{ windows, {} };
    EnumWindows(
        [](HWND window, LPARAM param) -> BOOL {
            auto* const search = reinterpret_cast<Search*>(param);
            if (search->wanted.contains(reinterpret_cast<quintptr>(window)) && !IsIconic(window) && IsWindowVisible(window))
                search->found.prepend(window);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&search));
    return search.found;
}

/// All that can be seen on a monitor besides the shell, bottom to top
QList<HWND> windowsOn(const QRect& monitor) {
    struct Search {
        RECT monitor;
        QList<HWND> found;
    } search{ { monitor.left(), monitor.top(), monitor.right() + 1, monitor.bottom() + 1 }, {} };
    EnumWindows(
        [](HWND window, LPARAM param) -> BOOL {
            auto* const search = reinterpret_cast<Search*>(param);
            RECT rect{};
            RECT part{};
            if (!IsWindowVisible(window) || IsIconic(window) || !GetWindowRect(window, &rect) ||
                !IntersectRect(&part, &rect, &search->monitor))
                return TRUE;
            // Overlays that let clicks through, and those with a colour for "nothing", would look different in a copy
            const auto style = GetWindowLongPtrW(window, GWL_EXSTYLE);
            COLORREF key = 0;
            BYTE alpha = 255;
            DWORD flags = 0;
            if ((style & WS_EX_TRANSPARENT) ||
                ((style & WS_EX_LAYERED) && GetLayeredWindowAttributes(window, &key, &alpha, &flags) &&
                    ((flags & LWA_COLORKEY) || ((flags & LWA_ALPHA) && alpha == 0))))
                return TRUE;
            DWORD process = 0;
            GetWindowThreadProcessId(window, &process);
            if (process == GetCurrentProcessId() && !(GetWindowLongPtrW(window, GWL_STYLE) & WS_THICKFRAME))
                return TRUE;
            wchar_t name[32]{};
            GetClassNameW(window, name, std::size(name));
            for (const auto* const other : { L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd" }) {
                if (wcscmp(name, other) == 0)
                    return TRUE;
            }
            if (!isCloaked(window))
                search->found.prepend(window);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&search));
    return search.found;
}

/// Everything here belongs to its own thread, so a busy interface can't make a slide stutter.
class Worker {
public:
    explicit Worker(const std::atomic<double>& way)
        : m_way(way) {}

    void run(const std::function<void(bool)>& ready) {
        const bool ok = create();
        MSG msg;
        PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);
        ready(ok);
        if (!ok)
            return;
        while (true) {
            if (m_active) {
                while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                    if (msg.message == WM_QUIT)
                        return;
                    handle(msg);
                }
                step();
                watch();
                DwmFlush(); // Until the next frame
            } else {
                if (GetMessageW(&msg, nullptr, 0, 0) <= 0)
                    return;
                handle(msg);
            }
        }
    }

    ~Worker() {
        stop();
        if (m_window)
            DestroyWindow(m_window);
        if (m_pause)
            CloseHandle(m_pause);
    }

private:
    bool create() {
        m_createVisual = reinterpret_cast<CreateThumbnailVisual>(
            reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"dwmapi.dll"), MAKEINTRESOURCEA(k_createThumbnailVisual))));
        ComPtr<IDXGIDevice> dxgi;
        if (!m_createVisual ||
            FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr,
                0, D3D11_SDK_VERSION, &m_d3d, nullptr, &m_context)) ||
            FAILED(m_d3d.As(&dxgi)) || FAILED(DCompositionCreateDevice3(dxgi.Get(), IID_PPV_ARGS(&m_device))))
            return false;
        m_pause = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        WNDCLASSW type{};
        type.lpfnWndProc = DefWindowProcW;
        type.hInstance = GetModuleHandleW(nullptr);
        type.lpszClassName = k_class;
        RegisterClassW(&type);
        m_window = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST |
                                       WS_EX_LAYERED | WS_EX_TRANSPARENT,
            k_class, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, type.hInstance, nullptr);
        if (!m_window)
            return false;
        SetLayeredWindowAttributes(m_window, 0, 255, LWA_ALPHA);
        const BOOL on = TRUE;
        DwmSetWindowAttribute(m_window, DWMWA_TRANSITIONS_FORCEDISABLED, &on, sizeof(on));
        const auto corners = DWMWCP_DONOTROUND;
        DwmSetWindowAttribute(m_window, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
        return SUCCEEDED(m_device->CreateTargetForHwnd(m_window, TRUE, &m_target)) &&
               SUCCEEDED(m_device->CreateVisual(&m_root)) && SUCCEEDED(m_target->SetRoot(m_root.Get()));
    }

    void handle(const MSG& msg) {
        if (msg.hwnd) {
            DispatchMessageW(&msg);
        } else if (msg.message == k_blur) {
            const std::unique_ptr<QString> wallpaper(reinterpret_cast<QString*>(msg.lParam));
            m_wallpaper = *wallpaper;
            m_blurs.clear();
            m_blurSizes.clear();
            if (!m_wallpaper.isEmpty()) {
                EnumDisplayMonitors(
                    nullptr, nullptr,
                    [](HMONITOR, HDC, LPRECT rect, LPARAM self) -> BOOL {
                        reinterpret_cast<Worker*>(self)->blurFor({ rect->right - rect->left, rect->bottom - rect->top });
                        return TRUE;
                    },
                    reinterpret_cast<LPARAM>(this));
            }
        } else if (msg.message == k_start) {
            const std::unique_ptr<WorkspaceSwitch> request(reinterpret_cast<WorkspaceSwitch*>(msg.lParam));
            start(*request);
        } else if (msg.message == k_rearrange) {
            const std::unique_ptr<Rearrangement> request(reinterpret_cast<Rearrangement*>(msg.lParam));
            rearrange(*request);
        } else if (msg.message == k_beginSwipe) {
            const std::unique_ptr<WorkspaceStrip> strip(reinterpret_cast<WorkspaceStrip*>(msg.lParam));
            beginSwipe(*strip);
        } else if (msg.message == k_endSwipe) {
            const std::unique_ptr<SwipeEnd> end(reinterpret_cast<SwipeEnd*>(msg.lParam));
            endSwipe(*end);
        }
    }

    IDCompositionSurface* blurFor(const QSize& size) {
        if (m_wallpaper.isEmpty())
            return nullptr;
        if (const auto i = m_blurSizes.indexOf(size); i >= 0)
            return m_blurs[i].Get();
        const auto image = blurredWallpaper(m_wallpaper, size)
                               .scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                               .convertToFormat(QImage::Format_RGB32);
        ComPtr<IDCompositionSurface> surface;
        if (!image.isNull() && SUCCEEDED(m_device->CreateSurface(static_cast<UINT>(size.width()), static_cast<UINT>(size.height()),
                                   DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_IGNORE, &surface))) {
            ComPtr<ID3D11Texture2D> texture;
            POINT offset{};
            if (SUCCEEDED(surface->BeginDraw(nullptr, IID_PPV_ARGS(&texture), &offset))) {
                const D3D11_BOX box{ static_cast<UINT>(offset.x), static_cast<UINT>(offset.y), 0,
                    static_cast<UINT>(offset.x + size.width()), static_cast<UINT>(offset.y + size.height()), 1 };
                m_context->UpdateSubresource(
                    texture.Get(), 0, &box, image.constBits(), static_cast<UINT>(image.bytesPerLine()), 0);
                surface->EndDraw();
            }
        }
        m_blurSizes << size;
        m_blurs << surface;
        return surface.Get();
    }

    template <typename Request> static void go(const Request& request) {
        QMetaObject::invokeMethod(qApp, request.go, Qt::QueuedConnection);
    }

    /// A swipe can begin while the last one still slides, and then goes on from there.
    void beginSwipe(const WorkspaceStrip& strip) {
        const double time = now();
        const auto* const here = find(strip.places[strip.current].name);
        const bool goesOn = m_active && m_monitor == strip.monitor && m_fadeStart == 0 && here && !find(k_moved) &&
                            std::ranges::all_of(m_groups, [&](const Group& group) {
                                return group.y.at(time) == 0 && group.opacity.at(time) == 1;
                            });
        m_strip = strip;
        m_swipeFrom = goesOn ? -here->x.at(time) / m_monitor.width() : 0;
        m_swiping = true;
        if (goesOn) {
            place(m_swipeFrom);
            m_device->Commit();
            return;
        }
        stop();
        m_swiping = true;
        m_monitor = strip.monitor;
        if (addBackground()) {
            place(0);
            m_device->Commit();
            show();
        }
    }

    [[nodiscard]] double position(double way) const {
        return std::clamp(m_swipeFrom + way, static_cast<double>(-m_strip.current),
            static_cast<double>(m_strip.places.size() - 1 - m_strip.current));
    }

    Group* groupAt(int index) {
        const auto& place = m_strip.places[index];
        auto* const known = find(place.name);
        return known ? known : add(place.name, place.windows);
    }

    /// Puts the workspaces side by side, with the one at this place on the screen.
    void place(double position) {
        m_position = position;
        const double middle = m_strip.current + position;
        groupAt(static_cast<int>(std::floor(middle)));
        groupAt(static_cast<int>(std::ceil(middle)));
        for (auto& group : m_groups) {
            const auto at = offset(group, middle);
            group.x = { .from = at, .to = at };
            group.leaving = false;
            animate(group, now(), true);
        }
    }

    [[nodiscard]] double offset(const Group& group, double middle) const {
        const auto index = std::ranges::find(m_strip.places, group.name, &WorkspaceStrip::Place::name) - m_strip.places.begin();
        return (static_cast<double>(index) - middle) * m_monitor.width();
    }

    void endSwipe(const SwipeEnd& end) {
        if (!std::exchange(m_swiping, false))
            return; // Something else has switched meanwhile
        const auto last = static_cast<int>(m_strip.places.size()) - 1;
        const int target = std::clamp(m_strip.current + WorkspaceSlide::landing(end.way, end.speed, m_swipeFrom), 0, last);
        if (m_active) {
            place(position(end.way));
            const auto* const to = groupAt(target);
            const double time = now();
            for (auto& group : m_groups) {
                group.leaving = &group != to;
                group.x = { .from = offset(group, m_strip.current + m_position), .to = offset(group, m_strip.current + m_position) };
                group.x.go(offset(group, target), time, k_release);
                animate(group, time, false);
            }
            m_device->Commit();
            m_startedAt = time;
            m_shownAt = 0;
        }
        if (target != m_strip.current)
            QMetaObject::invokeMethod(
                qApp, [go = m_strip.go, name = m_strip.places[target].name] { go(name); }, Qt::QueuedConnection);
    }

    void show() {
        SetWindowPos(m_window, lowestPanel(), m_monitor.x(), m_monitor.y(), m_monitor.width(), m_monitor.height(),
            SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOOWNERZORDER);
        m_active = true;
    }

    void start(const WorkspaceSwitch& request) {
        const double time = now();
        m_swiping = false;
        auto* const taken = reinterpret_cast<HWND>(request.moved);
        const auto* const before = find(k_moved);
        const bool sameTaken = before && !before->copies.isEmpty() && before->copies.first().window == taken;
        if (m_active && (m_monitor != request.monitor || m_fadeStart > 0 || m_rearranging || (before && !sameTaken)))
            stop();
        const bool fresh = !m_active;
        if (fresh) {
            m_monitor = request.monitor;
            if (!addBackground()) {
                go(request);
                return;
            }
        }
        const auto& curve = request.special ? k_special : k_slide;

        const auto without = [&](QList<quintptr> windows) {
            windows.removeAll(request.moved);
            return windows;
        };
        // Pointers only last until the next add
        if (!find(request.from))
            add(request.from, without(request.leaving));
        // One that is on its way out can come back from where it is
        const bool returns = find(request.to);
        if (!returns)
            add(request.to, without(request.entering));
        // It stays where it is while the workspaces change below it
        if (request.moved && !find(k_moved))
            add(k_moved, { request.moved });
        auto* const from = find(request.from);
        auto* const to = find(request.to);

        for (auto& group : m_groups)
            group.leaving = &group != to && group.name != k_moved;
        if (request.special) {
            const double shift = m_monitor.height() * k_specialShift;
            auto* const special = request.opens ? to : from;
            auto* const normal = request.opens ? from : to;
            if (request.opens && !returns) {
                special->y = { .from = shift, .to = shift };
                special->opacity = { .from = 0, .to = 0 };
            } else if (!returns) {
                normal->opacity = { .from = 0, .to = 0 };
            }
            special->y.go(request.opens ? 0 : shift, time, curve);
            special->opacity.go(request.opens ? 1 : 0, time, curve);
            normal->opacity.go(request.opens ? 0 : 1, time, curve);
            normal->x.go(0, time, curve);
        } else {
            const double width = m_monitor.width();
            if (!returns)
                to->x = { .from = request.direction * width, .to = request.direction * width };
            to->x.go(0, time, curve);
            to->opacity.go(1, time, curve);
            to->y.go(0, time, curve);
            for (auto& group : m_groups) {
                if (group.leaving)
                    group.x.go(-request.direction * width, time, curve);
            }
        }

        m_shownAt = 0;
        if (fresh) {
            for (const auto& group : std::as_const(m_groups))
                animate(group, time, true);
            m_device->Commit();
            show();
            // GlazeWM may only start once this can be seen, and the slide too
            DwmFlush();
            DwmFlush();
            const double shown = now();
            for (auto& group : m_groups) {
                for (auto* const value : { &group.x, &group.y, &group.opacity }) {
                    if (value->begin == time)
                        value->begin = shown;
                }
            }
        }
        m_startedAt = now();
        for (const auto& group : std::as_const(m_groups))
            animate(group, m_startedAt, false);
        m_device->Commit();
        go(request);
    }

    /// Whatever GlazeWM moves from now on glides there. It may begin while the last time still goes on.
    void rearrange(const Rearrangement& request) {
        if (m_active && !m_rearranging) { // A workspace is on its way in, and follows by itself
            go(request);
            return;
        }
        if (m_active && (m_monitor != request.monitor || m_fadeStart > 0))
            stop();
        m_held = reinterpret_cast<HWND>(request.held);
        m_changed = false;
        if (!m_active) {
            m_monitor = request.monitor;
            if (!addBackground()) {
                go(request);
                return;
            }
            QList<quintptr> windows;
            for (auto* const window : windowsOn(m_monitor))
                windows << reinterpret_cast<quintptr>(window);
            auto* const group = add(k_windows, windows);
            for (auto& copy : group->copies)
                aim(copy, 0);
            raise(*group, m_held);
            m_device->Commit();
            show();
            m_rearranging = true;
            // GlazeWM may only start once this can be seen
            DwmFlush();
            DwmFlush();
        } else if (m_held) {
            raise(*find(k_windows), m_held);
        }
        m_startedAt = now();
        go(request);
    }

    /// Sends a copy to where its window is. At time 0 it is there at once.
    void aim(Copy& copy, double time) {
        const std::array<double, 4> to{ static_cast<double>(copy.frame.left - m_monitor.left()),
            static_cast<double>(copy.frame.top - m_monitor.top()), static_cast<double>(copy.frame.right - copy.frame.left),
            static_cast<double>(copy.frame.bottom - copy.frame.top) };
        const auto values = copy.values();
        for (size_t i = 0; i < to.size(); ++i) {
            if (time == 0)
                *values[i] = { .from = to[i], .to = to[i] };
            else if (values[i]->to != to[i])
                values[i]->go(to[i], time, k_move);
        }
    }

    static void raise(Group& group, HWND window) {
        const auto it = std::ranges::find(group.copies, window, &Copy::window);
        if (it == group.copies.end() || it == group.copies.end() - 1)
            return;
        std::rotate(it, it + 1, group.copies.end());
        const auto& box = group.copies.last().box;
        group.visual->RemoveVisual(box.Get());
        group.visual->AddVisual(box.Get(), FALSE, nullptr);
    }

    /// One frame. The size changes too, and the held window follows the pointer, so the compositor can't do this alone.
    void glide(double time) {
        auto& group = *find(k_windows);
        const auto windows = windowsOn(m_monitor);
        stayInFront(windows);
        if (m_held && !IsWindow(m_held))
            m_held = nullptr;
        for (auto it = group.copies.begin(); it != group.copies.end();) {
            if (windows.contains(it->window)) {
                ++it;
                continue;
            }
            group.visual->RemoveVisual(it->box.Get());
            DwmUnregisterThumbnail(it->thumbnail);
            it = group.copies.erase(it);
        }
        for (auto* const window : windows) {
            if (!std::ranges::contains(group.copies, window, &Copy::window) && addCopy(group, window)) {
                aim(group.copies.last(), 0);
                raise(group, m_held);
            }
        }
        for (auto& copy : group.copies) {
            if (update(copy)) {
                aim(copy, copy.window == m_held ? 0 : time);
                m_changed = m_changed || copy.window != m_held;
            }
            const double left = copy.left.at(time);
            const double top = copy.top.at(time);
            const double width = copy.width.at(time);
            const double height = copy.height.at(time);
            copy.box->SetOffsetX(static_cast<float>(left));
            copy.box->SetOffsetY(static_cast<float>(top));
            copy.clip->SetRight(static_cast<float>(width));
            copy.clip->SetBottom(static_cast<float>(height));
            // The window already has its new size. Like in Hyprland, too much is cut off and too little stretched
            D2D_MATRIX_3X2_F scale{};
            scale._11 = static_cast<float>(std::max(1.0, width / std::max(1.0, copy.width.to)));
            scale._22 = static_cast<float>(std::max(1.0, height / std::max(1.0, copy.height.to)));
            copy.zoom->SetTransform(scale);
            if (copy.blur) {
                copy.blur->SetOffsetX(static_cast<float>(-left));
                copy.blur->SetOffsetY(static_cast<float>(-top));
            }
        }
        m_device->Commit();
    }

    /// While GlazeWM works, looks a few times per frame. Otherwise the real window can be seen in its new place, or a
    /// copy with only a part of its content.
    void watch() {
        if (!m_rearranging || m_held || !m_pause || now() - m_startedAt > k_unchanged)
            return;
        for (int i = 0; i < 3; ++i) {
            LARGE_INTEGER due;
            due.QuadPart = -25000; // 2.5 ms
            if (!SetWaitableTimer(m_pause, &due, 0, nullptr, nullptr, FALSE))
                return;
            WaitForSingleObject(m_pause, 20);
            glide(now());
        }
    }

    /// GlazeWM puts floating windows in front of everything, also of this and the shell.
    void stayInFront(const QList<HWND>& windows) const {
        struct Search {
            const QList<HWND>& windows;
            HWND cover;
            RECT monitor;
            QList<HWND> panels;
            bool behindPanels = true; // So far no other window came before one of the panels
            bool covered = false;
            bool other = false;
        } search{ windows, m_window, { m_monitor.left(), m_monitor.top(), m_monitor.right() + 1, m_monitor.bottom() + 1 }, {} };
        EnumWindows(
            [](HWND window, LPARAM param) -> BOOL {
                auto* const search = reinterpret_cast<Search*>(param);
                if (window == search->cover) {
                    search->covered = search->other;
                    return TRUE;
                }
                if (search->windows.contains(window)) {
                    search->other = true;
                    return TRUE;
                }
                DWORD process = 0;
                GetWindowThreadProcessId(window, &process);
                RECT rect{};
                RECT part{};
                if (process == GetCurrentProcessId() && IsWindowVisible(window) &&
                    (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOPMOST) && isPanel(window) &&
                    GetWindowRect(window, &rect) && IntersectRect(&part, &rect, &search->monitor)) {
                    search->panels.prepend(window);
                    search->behindPanels = search->behindPanels && !search->other;
                }
                return TRUE;
            },
            reinterpret_cast<LPARAM>(&search));
        if (!search.covered)
            return;
        if (!search.behindPanels) {
            // These belong to the main thread. If that is busy, the next frame sees whether it has done it
            DWORD_PTR result = 0;
            const bool free = SendMessageTimeoutW(search.panels.first(), WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 5, &result);
            for (auto* const panel : std::as_const(search.panels))
                SetWindowPos(panel, HWND_TOPMOST, 0, 0, 0, 0,
                    SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | (free ? 0 : SWP_ASYNCWINDOWPOS));
            if (!free)
                return;
        }
        SetWindowPos(m_window, search.panels.isEmpty() ? HWND_TOPMOST : search.panels.first(), 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    }

    /// The backdrops of windows above can be topmost too
    static bool isPanel(HWND window) {
        wchar_t name[32]{};
        GetClassNameW(window, name, std::size(name));
        return wcsncmp(name, L"Qt", 2) == 0;
    }

    /// The shell's own windows stay above. All of them are topmost.
    [[nodiscard]] HWND lowestPanel() const {
        struct Search {
            RECT monitor;
            HWND found;
        } search{ { m_monitor.left(), m_monitor.top(), m_monitor.right() + 1, m_monitor.bottom() + 1 }, HWND_TOPMOST };
        EnumWindows(
            [](HWND window, LPARAM param) -> BOOL {
                auto* const search = reinterpret_cast<Search*>(param);
                DWORD process = 0;
                GetWindowThreadProcessId(window, &process);
                RECT rect{};
                RECT part{};
                if (process == GetCurrentProcessId() && IsWindowVisible(window) &&
                    (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOPMOST) && isPanel(window) &&
                    GetWindowRect(window, &rect) && IntersectRect(&part, &rect, &search->monitor))
                    search->found = window;
                return TRUE;
            },
            reinterpret_cast<LPARAM>(&search));
        return search.found;
    }

    /// The shell's wallpaper with everything on it, or else that of Windows.
    [[nodiscard]] HWND background() const {
        struct Search {
            RECT monitor;
            HWND found;
        } search{ { m_monitor.left(), m_monitor.top(), m_monitor.right() + 1, m_monitor.bottom() + 1 }, nullptr };
        EnumWindows(
            [](HWND window, LPARAM param) -> BOOL {
                auto* const search = reinterpret_cast<Search*>(param);
                DWORD process = 0;
                GetWindowThreadProcessId(window, &process);
                RECT rect{};
                wchar_t name[32]{};
                GetClassNameW(window, name, std::size(name));
                if (process == GetCurrentProcessId() && IsWindowVisible(window) && wcsncmp(name, L"Qt", 2) == 0 &&
                    !(GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOPMOST) && GetWindowRect(window, &rect) &&
                    EqualRect(&rect, &search->monitor))
                    search->found = window;
                return TRUE;
            },
            reinterpret_cast<LPARAM>(&search));
        return search.found ? search.found : FindWindowW(L"Progman", nullptr);
    }

    bool addBackground() {
        auto* const window = background();
        RECT rect{};
        if (!window || !GetWindowRect(window, &rect))
            return false;
        const RECT source{ m_monitor.left() - rect.left, m_monitor.top() - rect.top, m_monitor.right() + 1 - rect.left,
            m_monitor.bottom() + 1 - rect.top };
        auto properties = thumbnailProperties(source, 255);
        if (FAILED(m_createVisual(m_window, window, 2, &properties, m_device.Get(),
                reinterpret_cast<void**>(m_background.ReleaseAndGetAddressOf()), &m_backgroundThumbnail)))
            return false;
        m_root->AddVisual(m_background.Get(), FALSE, nullptr);
        return true;
    }

    Group* find(const QString& name) {
        const auto it = std::ranges::find(m_groups, name, &Group::name);
        return it == m_groups.end() ? nullptr : &*it;
    }

    Group* add(const QString& name, const QList<quintptr>& windows) {
        Group group{ .name = name };
        m_device->CreateVisual(&group.visual);
        ComPtr<IDCompositionDevice> effects;
        if (SUCCEEDED(m_device.As(&effects)) && SUCCEEDED(effects->CreateEffectGroup(&group.effect)))
            group.visual->SetEffect(group.effect.Get());
        for (auto* const window : stacked(windows))
            addCopy(group, window);
        m_root->AddVisual(group.visual.Get(), FALSE, nullptr);
        m_groups << group;
        return &m_groups.last();
    }

    bool addCopy(Group& group, HWND window) {
        Copy copy{ .window = window, .opacity = opacityOf(window) };
        measure(copy);
        const RECT source{ 0, 0, copy.outer.right - copy.outer.left, copy.outer.bottom - copy.outer.top };
        auto properties = thumbnailProperties(source, copy.opacity);
        if (IsRectEmpty(&copy.frame) ||
            FAILED(m_createVisual(m_window, window, 2, &properties, m_device.Get(),
                reinterpret_cast<void**>(copy.picture.GetAddressOf()), &copy.thumbnail)))
            return false;
        m_device->CreateVisual(&copy.box);
        m_device->CreateRectangleClip(&copy.clip);
        copy.box->SetClip(copy.clip.Get());
        if (auto* const surface = copy.opacity < 255 ? blurFor(m_monitor.size()) : nullptr) {
            m_device->CreateVisual(&copy.blur);
            copy.blur->SetContent(surface);
            m_device->CreateVisual(&copy.still);
            copy.still->AddVisual(copy.blur.Get(), FALSE, nullptr);
            copy.box->AddVisual(copy.still.Get(), FALSE, nullptr);
        }
        m_device->CreateVisual(&copy.zoom);
        copy.zoom->AddVisual(copy.picture.Get(), FALSE, nullptr);
        copy.box->AddVisual(copy.zoom.Get(), FALSE, nullptr);
        shape(copy);
        group.visual->AddVisual(copy.box.Get(), FALSE, nullptr);
        group.copies << copy;
        return true;
    }

    static void measure(Copy& copy) {
        GetWindowRect(copy.window, &copy.outer);
        if (FAILED(DwmGetWindowAttribute(copy.window, DWMWA_EXTENDED_FRAME_BOUNDS, &copy.frame, sizeof(copy.frame))))
            copy.frame = copy.outer;
    }

    void shape(const Copy& copy) const {
        copy.clip->SetLeft(0.F);
        copy.clip->SetTop(0.F);
        copy.clip->SetRight(static_cast<float>(copy.frame.right - copy.frame.left));
        copy.clip->SetBottom(static_cast<float>(copy.frame.bottom - copy.frame.top));
        // Full screen windows have square corners
        const RECT all{ m_monitor.left(), m_monitor.top(), m_monitor.right() + 1, m_monitor.bottom() + 1 };
        const float radius = EqualRect(&copy.frame, &all) ? 0.F : 8.F * static_cast<float>(GetDpiForWindow(copy.window)) / 96;
        copy.clip->SetTopLeftRadiusX(radius);
        copy.clip->SetTopLeftRadiusY(radius);
        copy.clip->SetTopRightRadiusX(radius);
        copy.clip->SetTopRightRadiusY(radius);
        copy.clip->SetBottomLeftRadiusX(radius);
        copy.clip->SetBottomLeftRadiusY(radius);
        copy.clip->SetBottomRightRadiusX(radius);
        copy.clip->SetBottomRightRadiusY(radius);
        copy.picture->SetOffsetX(static_cast<float>(copy.outer.left - copy.frame.left));
        copy.picture->SetOffsetY(static_cast<float>(copy.outer.top - copy.frame.top));
        const auto left = static_cast<float>(copy.frame.left - m_monitor.left());
        const auto top = static_cast<float>(copy.frame.top - m_monitor.top());
        copy.box->SetOffsetX(left);
        copy.box->SetOffsetY(top);
        if (copy.blur) {
            copy.blur->SetOffsetX(-left);
            copy.blur->SetOffsetY(-top);
        }
    }

    /// The compositor plays the animations by itself, so no frame depends on this thread.
    template <typename Set> void play(const Value& value, double time, bool hold, double factor, const Set& set) {
        ComPtr<IDCompositionAnimation> animation;
        if (hold || value.done(time) || FAILED(m_device->CreateAnimation(&animation))) {
            set(static_cast<float>(factor * value.at(time)));
            return;
        }
        // The curve in pieces, each with the right ends and slopes
        constexpr int k_pieces = 32;
        const double left = value.begin + value.curve->duration - time;
        const double step = left / k_pieces;
        const auto slope = [&](double at) { return (value.at(at + 0.5) - value.at(at - 0.5)) * 1000; }; // Per second
        for (int i = 0; i < k_pieces; ++i) {
            const double t = time + i * step;
            const double length = step / 1000;
            const double a = value.at(t);
            const double b = value.at(t + step);
            const double from = slope(t) * length;
            const double to = slope(t + step) * length;
            animation->AddCubic(i * length, static_cast<float>(factor * a), static_cast<float>(factor * from / length),
                static_cast<float>(factor * (3 * (b - a) - 2 * from - to) / (length * length)),
                static_cast<float>(factor * (2 * (a - b) + from + to) / (length * length * length)));
        }
        animation->End(left / 1000, static_cast<float>(factor * value.to));
        set(animation.Get());
    }

    void animate(const Group& group, double time, bool hold) {
        play(group.x, time, hold, 1, [&](auto value) { group.visual->SetOffsetX(value); });
        play(group.y, time, hold, 1, [&](auto value) { group.visual->SetOffsetY(value); });
        if (group.effect)
            play(group.opacity, time, hold, 1, [&](auto value) { group.effect->SetOpacity(value); });
        for (const auto& copy : group.copies) {
            // The blurred wallpaper stays where it is on the screen
            if (copy.still) {
                play(group.x, time, hold, -1, [&](auto value) { copy.still->SetOffsetX(value); });
                play(group.y, time, hold, -1, [&](auto value) { copy.still->SetOffsetY(value); });
            }
        }
    }

    /// Whether the window has another place or size than before
    bool update(Copy& copy) {
        if (!IsWindow(copy.window))
            return false;
        const RECT outer = copy.outer;
        const RECT frame = copy.frame;
        measure(copy);
        if (EqualRect(&outer, &copy.outer) && EqualRect(&frame, &copy.frame))
            return false;
        const RECT source{ 0, 0, copy.outer.right - copy.outer.left, copy.outer.bottom - copy.outer.top };
        const auto properties = thumbnailProperties(source, copy.opacity);
        DwmUpdateThumbnailProperties(copy.thumbnail, &properties);
        shape(copy);
        return true;
    }

    /// GlazeWM may still tile the windows of the new workspace differently.
    void follow() {
        bool changed = false;
        for (auto& group : m_groups) {
            if (group.leaving)
                continue;
            for (auto& copy : group.copies)
                changed = update(copy) || changed;
        }
        if (changed)
            m_device->Commit();
    }

    void step() {
        const double time = now();
        if (m_swiping) {
            if (const double at = position(m_way); at != m_position) {
                place(at);
                m_device->Commit();
            }
            return;
        }
        if (m_rearranging) {
            glide(time);
            const bool moving = std::ranges::any_of(find(k_windows)->copies, [&](Copy& copy) {
                return std::ranges::any_of(copy.values(), [&](const Value* value) { return !value->done(time); });
            });
            // While a window is held it stays, as the backdrop of the real one would lag behind
            if (m_fadeStart == 0 && !m_held && !moving && time - m_startedAt > (m_changed ? k_move.duration : k_unchanged))
                m_fadeStart = time;
            fade(time);
            return;
        }
        follow();

        bool moving = false;
        bool shown = true;
        for (const auto& group : std::as_const(m_groups)) {
            moving = moving || !group.x.done(time) || !group.y.done(time) || !group.opacity.done(time);
            if (group.leaving)
                continue;
            for (const auto& copy : group.copies)
                shown = shown && (!IsWindow(copy.window) || !isCloaked(copy.window));
        }
        if (!shown)
            m_shownAt = 0;
        else if (m_shownAt == 0)
            m_shownAt = time;
        if (m_fadeStart > 0) {
            fade(time);
        } else if ((!moving && shown && time - m_shownAt > 80) || time - m_startedAt > k_fallbackEnd) {
            m_fadeStart = time;
        }
    }

    /// The blur behind the real windows follows a moment after them
    void fade(double time) {
        if (m_fadeStart == 0)
            return;
        const double left = 1 - (time - m_fadeStart) / k_fade;
        if (left <= 0)
            stop();
        else
            SetLayeredWindowAttributes(m_window, 0, static_cast<BYTE>(std::lround(left * 255)), LWA_ALPHA);
    }

    void stop() {
        if (!m_active && m_groups.isEmpty())
            return;
        ShowWindow(m_window, SW_HIDE);
        m_root->RemoveAllVisuals();
        for (auto& group : m_groups) {
            for (const auto& copy : std::as_const(group.copies))
                DwmUnregisterThumbnail(copy.thumbnail);
        }
        m_groups.clear();
        if (m_backgroundThumbnail)
            DwmUnregisterThumbnail(std::exchange(m_backgroundThumbnail, nullptr));
        m_background.Reset();
        m_fadeStart = 0;
        m_device->Commit();
        SetLayeredWindowAttributes(m_window, 0, 255, LWA_ALPHA);
        m_active = false;
        m_swiping = false;
        m_rearranging = false;
        m_held = nullptr;
    }

    const std::atomic<double>& m_way;
    WorkspaceStrip m_strip;
    double m_swipeFrom = 0; // Not 0 when it began in the middle of a slide
    double m_position = 0;
    bool m_swiping = false;

    CreateThumbnailVisual m_createVisual = nullptr;
    ComPtr<ID3D11Device> m_d3d;
    ComPtr<ID3D11DeviceContext> m_context;
    ComPtr<IDCompositionDesktopDevice> m_device;
    ComPtr<IDCompositionTarget> m_target;
    ComPtr<IDCompositionVisual2> m_root;
    ComPtr<IDCompositionVisual2> m_background;
    HTHUMBNAIL m_backgroundThumbnail = nullptr;
    HWND m_window = nullptr;
    HANDLE m_pause = nullptr;

    QString m_wallpaper;
    QList<QSize> m_blurSizes;
    QList<ComPtr<IDCompositionSurface>> m_blurs;

    QRect m_monitor;
    QList<Group> m_groups;
    bool m_active = false;
    bool m_rearranging = false;
    bool m_changed = false; // GlazeWM has moved something
    HWND m_held = nullptr;
    double m_startedAt = 0;
    double m_shownAt = 0;
    double m_fadeStart = 0;
};

} // namespace

WorkspaceSlide::WorkspaceSlide(QObject* parent)
    : QObject(parent) {
    QSemaphore ready;
    bool works = false;
    m_thread = QThread::create([&] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        {
            Worker worker(m_way);
            worker.run([&](bool ok) {
                works = ok;
                m_threadId = GetCurrentThreadId();
                ready.release();
            });
        }
        CoUninitialize();
    });
    m_thread->start(QThread::HighestPriority);
    ready.acquire();
    if (!works) {
        qCWarning(lcSlide) << "Workspaces switch without a slide, as this Windows lacks what it needs";
        m_threadId = 0;
    }
}

WorkspaceSlide::~WorkspaceSlide() {
    if (m_threadId)
        PostThreadMessageW(m_threadId, WM_QUIT, 0, 0);
    m_thread->wait(2000);
    delete m_thread;
}

void WorkspaceSlide::start(const WorkspaceSwitch& request) {
    auto message = std::make_unique<WorkspaceSwitch>(request);
    if (m_threadId && PostThreadMessageW(m_threadId, k_start, 0, reinterpret_cast<LPARAM>(message.get())))
        static_cast<void>(message.release());
    else
        request.go();
}

void WorkspaceSlide::rearrange(const Rearrangement& request) {
    auto message = std::make_unique<Rearrangement>(request);
    if (m_threadId && PostThreadMessageW(m_threadId, k_rearrange, 0, reinterpret_cast<LPARAM>(message.get())))
        static_cast<void>(message.release());
    else
        request.go();
}

int WorkspaceSlide::landing(double way, double speed, double from) {
    const double at = from + way;
    if (std::abs(way) < 1e-6)
        return static_cast<int>(std::lround(at));
    const int direction = way > 0 ? 1 : -1;
    const auto towards = [&](double value) { return direction * static_cast<int>(std::ceil(direction * value - 1e-9)); };
    const auto back = [&](double value) { return direction * static_cast<int>(std::floor(direction * value + 1e-9)); };
    if (std::abs(speed) > k_forceSpeed)
        return speed * direction > 0 ? towards(at) : back(at);
    return towards(at - direction * k_cancelRatio);
}

void WorkspaceSlide::beginSwipe(const WorkspaceStrip& strip) {
    auto message = std::make_unique<WorkspaceStrip>(strip);
    if (m_threadId && PostThreadMessageW(m_threadId, k_beginSwipe, 0, reinterpret_cast<LPARAM>(message.get())))
        static_cast<void>(message.release());
}

void WorkspaceSlide::endSwipe(double way, double speed) {
    auto message = std::make_unique<SwipeEnd>(way, speed);
    if (m_threadId && PostThreadMessageW(m_threadId, k_endSwipe, 0, reinterpret_cast<LPARAM>(message.get())))
        static_cast<void>(message.release());
}

void WorkspaceSlide::setBlur(const QString& wallpaper) {
    auto message = std::make_unique<QString>(wallpaper);
    if (m_threadId && PostThreadMessageW(m_threadId, k_blur, 0, reinterpret_cast<LPARAM>(message.get())))
        static_cast<void>(message.release());
}

} // namespace caelestia::win
