#include "window.hpp"

#include <qcoreapplication.h>
#include <qtimer.h>
#include <qevent.h>
#include <qhash.h>
#include <qqmlengine.h>

#include <windows.h>
#include <dwmapi.h>

#include "input.hpp"
#include "winutil.hpp"
#include "reserve.hpp"

using caelestia::win::MouseHook;
using caelestia::win::ScreenReserve;

namespace {

QList<PanelWindow*> s_panels;

HWND handleOf(const QWindow* window) {
    return window->handle() ? reinterpret_cast<HWND>(window->winId()) : nullptr;
}

void setExStyle(HWND window, LONG_PTR add, LONG_PTR remove) {
    const auto style = GetWindowLongPtrW(window, GWL_EXSTYLE);
    const auto next = (style | add) & ~remove;
    if (next != style)
        SetWindowLongPtrW(window, GWL_EXSTYLE, next);
}

/// Windows sorts a window behind the first one without the topmost mark. A single normal window that got in front of the
/// panels, which other programs can bring about, takes all that follow with it. So look at each change of the focus.
void keepPanelsAbove() {
    static bool s_queued = false;
    static const auto check = [] {
        s_queued = false;
        QHash<HWND, const PanelWindow*> panels;
        for (const auto* const panel : std::as_const(s_panels)) {
            const auto* const window = panel->window();
            if (panel->layer() >= PanelWindow::Top && window && window->isVisible())
                panels[handleOf(window)] = panel;
        }
        QList<HWND> covered;
        bool normal = false;
        int seen = 0;
        for (auto* it = GetTopWindow(nullptr); it && seen < panels.size(); it = GetWindow(it, GW_HWNDNEXT)) {
            if (panels.contains(it)) {
                ++seen;
                covered.prepend(it);
            } else if (!(GetWindowLongPtrW(it, GWL_EXSTYLE) & WS_EX_TOPMOST)) {
                normal = normal || seen < panels.size();
            }
        }
        if (!normal)
            return;
        // From the lowest to the highest, which keeps their order
        for (auto* const window : std::as_const(covered))
            SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    };
    static const auto hook = SetWinEventHook(
        EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
        [](HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) {
            check();
            // Again once the program that took the focus is done with its windows
            if (!std::exchange(s_queued, true))
                QTimer::singleShot(50, qApp, check);
        },
        0, 0, WINEVENT_OUTOFCONTEXT);
    Q_UNUSED(hook)
}

} // namespace

void QtWindow::closeEvent(QCloseEvent* event) {
    // Same as Quickshell: closing hides the window and tells QML
    event->setAccepted(m_owner->closeRequested());
    if (event->isAccepted()) {
        m_owner->setVisible(false);
        emit m_owner->closed();
    }
}

bool QtWindow::nativeEvent(const QByteArray& type, void* message, qintptr* result) {
    const auto* const msg = static_cast<MSG*>(message);
    if (msg->message == WM_MOUSEACTIVATE) {
        const auto* const panel = qobject_cast<PanelWindow*>(m_owner);
        if (panel && !panel->focusable()) {
            *result = MA_NOACTIVATE;
            return true;
        }
    }
    if (qobject_cast<FloatingWindow*>(m_owner)) {
        // Resizes and snaps like any window, but the title bar is not shown
        if (msg->message == WM_NCCALCSIZE && msg->wParam) {
            if (IsZoomed(msg->hwnd)) {
                MONITORINFO info{ .cbSize = sizeof(info) };
                GetMonitorInfoW(MonitorFromWindow(msg->hwnd, MONITOR_DEFAULTTONEAREST), &info);
                reinterpret_cast<NCCALCSIZE_PARAMS*>(msg->lParam)->rgrc[0] = info.rcWork;
            }
            *result = 0;
            return true;
        }
        if (msg->message == WM_NCHITTEST) {
            constexpr int k_edge = 6;
            constexpr int k_caption = 14; // The free strip above the content
            RECT r;
            GetWindowRect(msg->hwnd, &r);
            const int x = static_cast<short>(LOWORD(msg->lParam));
            const int y = static_cast<short>(HIWORD(msg->lParam));
            const int column = x < r.left + k_edge ? 0 : x >= r.right - k_edge ? 2 : 1;
            const int row = y < r.top + k_edge ? 0 : y >= r.bottom - k_edge ? 2 : 1;
            constexpr int k_hits[3][3] = { { HTTOPLEFT, HTTOP, HTTOPRIGHT }, { HTLEFT, HTCLIENT, HTRIGHT },
                { HTBOTTOMLEFT, HTBOTTOM, HTBOTTOMRIGHT } };
            *result = IsZoomed(msg->hwnd) ? HTCLIENT : k_hits[row][column];
            if (*result == HTCLIENT && y < r.top + k_caption)
                *result = HTCAPTION;
            return true;
        }
    }
    return QQuickWindow::nativeEvent(type, message, result);
}

QsWindow::QsWindow(QObject* parent)
    : Reloadable(parent)
    , m_window(new QtWindow(this))
    , m_content(new QQuickItem) {
    auto format = QSurfaceFormat::defaultFormat();
    format.setAlphaBufferSize(8);
    m_window->setFormat(format);
    m_window->setColor(m_color);
    m_content->setParentItem(m_window->contentItem());
    m_content->setParent(this);
    QQmlEngine::setObjectOwnership(m_content, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(m_window, QQmlEngine::CppOwnership);

    connect(m_window, &QWindow::widthChanged, this, [this](int width) {
        m_content->setWidth(width);
        emit widthChanged();
        updateInput();
    });
    connect(m_window, &QWindow::heightChanged, this, [this](int height) {
        m_content->setHeight(height);
        emit heightChanged();
        updateInput();
    });
    connect(m_window, &QWindow::visibleChanged, this, &QsWindow::backingWindowVisibleChanged);
    connect(m_window, &QWindow::screenChanged, this, &QsWindow::devicePixelRatioChanged);
}

QsWindow::~QsWindow() {
    m_content->setParentItem(nullptr);
    m_window->hide();
    m_window->deleteLater();
}

QQuickWindow* QsWindow::window() const {
    return m_window;
}

QsWindowAttached* QsWindow::qmlAttachedProperties(QObject* object) {
    return new QsWindowAttached(object);
}

QsWindow* QsWindow::forItem(const QQuickItem* item) {
    const auto* const window = item ? qobject_cast<QtWindow*>(item->window()) : nullptr;
    return window ? window->owner() : nullptr;
}

void QsWindow::onReload(QObject*) {
    if (!m_screen && !QuickshellScreenInfo::all().isEmpty())
        setScreen(QuickshellScreenInfo::all().first());
    m_ready = true;
    // The children first, so the window comes up with its content in place
    Reloadable::reloadChildrenRecursive(this, nullptr);
    emit windowConnected();
    if (m_visible)
        setVisible(true);
}

void QsWindow::setVisible(bool visible) {
    const bool changed = visible != m_visible;
    m_visible = visible;
    if (m_ready && visible != m_window->isVisible()) {
        if (visible) {
            place();
            m_window->show();
            onShown();
            updateInput();
        } else {
            m_window->hide();
            updateInput();
        }
    }
    if (changed)
        emit visibleChanged();
}

bool QsWindow::backingWindowVisible() const {
    return m_window->isVisible();
}

void QsWindow::setImplicitWidth(int width) {
    if (width == m_implicit.width())
        return;
    m_implicit.setWidth(width);
    emit implicitWidthChanged();
    if (m_ready)
        place();
}

void QsWindow::setImplicitHeight(int height) {
    if (height == m_implicit.height())
        return;
    m_implicit.setHeight(height);
    emit implicitHeightChanged();
    if (m_ready)
        place();
}

int QsWindow::width() const {
    return m_window->isVisible() ? m_window->width() : std::max(m_window->width(), m_implicit.width());
}

int QsWindow::height() const {
    return m_window->isVisible() ? m_window->height() : std::max(m_window->height(), m_implicit.height());
}

qreal QsWindow::devicePixelRatio() const {
    return m_window->devicePixelRatio();
}

void QsWindow::setScreen(QuickshellScreenInfo* screen) {
    if (screen == m_screen)
        return;
    if (m_screen)
        disconnect(m_screen, nullptr, this, nullptr);
    m_screen = screen;
    if (screen) {
        if (screen->screen())
            m_window->setScreen(screen->screen());
        connect(screen, &QuickshellScreenInfo::geometryChanged, this, [this] {
            if (m_ready)
                place();
        });
    }
    emit screenChanged();
    if (m_ready)
        place();
}

void QsWindow::setColor(const QColor& color) {
    if (color == m_color)
        return;
    m_color = color;
    m_window->setColor(color);
    emit colorChanged();
}

void QsWindow::setMask(PendingRegion* mask) {
    if (mask == m_mask)
        return;
    if (m_mask)
        disconnect(m_mask, nullptr, this, nullptr);
    m_mask = mask;
    if (mask) {
        connect(mask, &PendingRegion::changed, this, [this] { updateInput(); });
        connect(mask, &QObject::destroyed, this, [this] { updateInput(); });
    }
    emit maskChanged();
    updateInput();
}

void QsWindow::setSurfaceFormat(QsSurfaceFormat format) {
    if (format == m_format)
        return;
    m_format = format;
    emit surfaceFormatChanged();
}

void QsWindow::setUpdatesEnabled(bool enabled) {
    if (enabled == m_updates)
        return;
    m_updates = enabled;
    emit updatesEnabledChanged();
}

QRegion QsWindow::inputRegion() const {
    const QRect all(QPoint(), m_window->size());
    if (!m_window->isVisible())
        return {};
    return m_mask ? m_mask->applyTo(all) : QRegion(all);
}

QQmlListProperty<QObject> QsWindow::data() {
    using List = QQmlListProperty<QObject>;
    const auto inner = [](List* list) {
        return static_cast<QsWindow*>(list->object)->m_content->property("data").value<List>();
    };
    static const auto k_inner = inner;
    return List(
        this, nullptr,
        [](List* list, QObject* object) {
            auto target = k_inner(list);
            target.append(&target, object);
        },
        [](List* list) {
            auto target = k_inner(list);
            return target.count(&target);
        },
        [](List* list, qsizetype index) {
            auto target = k_inner(list);
            return target.at(&target, index);
        },
        [](List* list) {
            auto target = k_inner(list);
            target.clear(&target);
        });
}

QPointF QsWindow::itemPosition(QQuickItem* item) const {
    return item ? item->mapToItem(m_content, QPointF()) : QPointF();
}

QRectF QsWindow::itemRect(QQuickItem* item) const {
    return item ? item->mapRectToItem(m_content, item->boundingRect()) : QRectF();
}

QPointF QsWindow::mapFromItem(QQuickItem* item, qreal x, qreal y) const {
    return item ? item->mapToItem(m_content, QPointF(x, y)) : QPointF();
}

QsWindowAttached::QsWindowAttached(QObject* parent)
    : QObject(parent)
    , m_item(qobject_cast<QQuickItem*>(parent)) {
    if (m_item)
        connect(m_item, &QQuickItem::windowChanged, this, &QsWindowAttached::update);
    update();
}

void QsWindowAttached::update() {
    auto* window = QsWindow::forItem(m_item);
    // Non-visual objects take the window of the closest item above them
    for (auto* object = parent(); !window && !m_item && object; object = object->parent()) {
        window = qobject_cast<QsWindow*>(object);
        if (const auto* const item = qobject_cast<QQuickItem*>(object); item && !window)
            window = QsWindow::forItem(item);
    }
    if (window == m_window)
        return;
    m_window = window;
    emit windowChanged();
}

namespace {

/// The move that brought the pointer into a panel went to the window below. If it was the last one, nothing tells the
/// panel, and Windows itself only looks again when the pointer moves. So it goes one pixel aside and back. A MouseArea
/// takes the first move it gets as entering only.
void nudgePointer() {
    constexpr int k_wait = 20; // ms, so that Windows does not make one move of them
    POINT start{};
    if (!GetCursorPos(&start))
        return;
    const auto isAt = [](const POINT& pos) {
        POINT now{};
        return GetCursorPos(&now) && now.x == pos.x && now.y == pos.y;
    };
    QTimer::singleShot(k_wait, qApp, [=] {
        const POINT aside{ start.x % 2 ? start.x - 1 : start.x + 1, start.y };
        if (!isAt(start) || !SetCursorPos(aside.x, aside.y))
            return;
        QTimer::singleShot(k_wait, qApp, [=] {
            if (isAt(aside))
                SetCursorPos(start.x, start.y);
        });
    });
}

} // namespace

PanelWindow::PanelWindow(QObject* parent)
    : QsWindow(parent) {
    s_panels << this;
    keepPanelsAbove();
    connect(MouseHook::instance(), &MouseHook::hoverChanged, this, [this](const QWindow* window, bool inside) {
        if (window != m_window || !m_window->handle())
            return;
        auto* const handle = handleOf(m_window);
        setExStyle(handle, inside ? 0 : WS_EX_TRANSPARENT, inside ? WS_EX_TRANSPARENT : 0);
        if (inside)
            nudgePointer();
    });
}

PanelWindow::~PanelWindow() {
    s_panels.removeOne(this);
    MouseHook::instance()->remove(m_window);
    ScreenReserve::instance()->clear(this);
}

bool PanelWindow::reservesOnly() const {
    // A 1x1 window with an empty mask only exists to claim space
    return implicitWidth() <= 1 && implicitHeight() <= 1 && mask() && mask()->empty();
}

void PanelWindow::setVisible(bool visible) {
    if (reservesOnly()) {
        reserve();
        return;
    }
    QsWindow::setVisible(visible);
}

void PanelWindow::reserve() {
    if (!ready())
        return;
    auto* const reserves = ScreenReserve::instance();
    if (m_exclusion == ExclusionMode::Ignore || !screen() || m_zone <= 0) {
        reserves->clear(this);
        return;
    }
    const bool horizontal = m_anchors.left != m_anchors.right;
    const bool vertical = m_anchors.top != m_anchors.bottom;
    if (horizontal == vertical)
        return;
    const auto edge = horizontal ? (m_anchors.left ? Qt::LeftEdge : Qt::RightEdge)
                                 : (m_anchors.top ? Qt::TopEdge : Qt::BottomEdge);
    reserves->set(this, screen()->geometry(), edge, m_zone);
}

void PanelWindow::place() {
    if (reservesOnly()) {
        reserve();
        return;
    }
    if (!screen())
        return;
    Qt::WindowFlags flags = Qt::FramelessWindowHint | Qt::Tool | Qt::NoDropShadowWindowHint;
    if (m_layer >= Top)
        flags |= Qt::WindowStaysOnTopHint;
    else
        flags |= Qt::WindowStaysOnBottomHint;
    if (m_focus == NoFocus && !m_window->isVisible())
        flags |= Qt::WindowDoesNotAcceptFocus;
    if (!m_window->isVisible())
        m_window->setFlags(flags);

    const auto area = screen()->geometry().adjusted(m_margins.left, m_margins.top, -m_margins.right, -m_margins.bottom);
    const bool fillX = m_anchors.left && m_anchors.right;
    const bool fillY = m_anchors.top && m_anchors.bottom;
    const QSize size(fillX ? area.width() : std::max(1, implicitWidth()),
        fillY ? area.height() : std::max(1, implicitHeight()));
    const int x = m_anchors.left    ? area.left()
                  : m_anchors.right ? area.right() + 1 - size.width()
                                    : area.left() + (area.width() - size.width()) / 2;
    const int y = m_anchors.top      ? area.top()
                  : m_anchors.bottom ? area.bottom() + 1 - size.height()
                                     : area.top() + (area.height() - size.height()) / 2;
    m_window->setGeometry(QRect(QPoint(x, y), size));
    reserve();
}

void PanelWindow::onShown() {
    auto* const window = handleOf(m_window);
    setExStyle(window, WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_TRANSPARENT, WS_EX_APPWINDOW);
    // No rounded corners, border or open animation from DWM
    const DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_DONOTROUND;
    DwmSetWindowAttribute(window, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof(corner));
    const BOOL on = TRUE;
    DwmSetWindowAttribute(window, DWMWA_TRANSITIONS_FORCEDISABLED, &on, sizeof(on));
    DwmSetWindowAttribute(window, DWMWA_EXCLUDED_FROM_PEEK, &on, sizeof(on));
    applyLayer();
    applyFocus();
}

void PanelWindow::applyLayer() {
    auto* const window = handleOf(m_window);
    if (!window)
        return;
    SetWindowPos(window, m_layer >= Top ? HWND_TOPMOST : HWND_BOTTOM, 0, 0, 0, 0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void PanelWindow::applyFocus() {
    auto* const window = handleOf(m_window);
    if (!window || !m_window->isVisible())
        return;
    if (m_focus == NoFocus) {
        setExStyle(window, WS_EX_NOACTIVATE, 0);
        // Give the keyboard back to whoever had it
        auto* const previous = reinterpret_cast<HWND>(m_previous);
        if (GetForegroundWindow() == window && previous && IsWindow(previous))
            SetForegroundWindow(previous);
        m_previous = 0;
        return;
    }
    if (!m_previous) {
        auto* const current = GetForegroundWindow();
        if (current != window)
            m_previous = reinterpret_cast<quintptr>(current);
    }
    m_window->setFlag(Qt::WindowDoesNotAcceptFocus, false);
    setExStyle(window, 0, WS_EX_NOACTIVATE);
    caelestia::win::takeForeground(reinterpret_cast<quintptr>(window));
    m_window->requestActivate();
}

void PanelWindow::updateInput() {
    if (!m_window->isVisible()) {
        MouseHook::instance()->remove(m_window);
        return;
    }
    MouseHook::instance()->set(m_window, inputRegion().translated(m_window->position()));
}

void PanelWindow::setAnchors(Anchors anchors) {
    if (anchors == m_anchors)
        return;
    m_anchors = anchors;
    emit anchorsChanged();
    if (ready())
        place();
}

void PanelWindow::setMargins(Margins margins) {
    m_margins = margins;
    emit marginsChanged();
    if (ready())
        place();
}

void PanelWindow::setExclusiveZone(int zone) {
    if (m_exclusion == ExclusionMode::Auto)
        setExclusionMode(ExclusionMode::Normal);
    if (zone == m_zone)
        return;
    m_zone = zone;
    emit exclusiveZoneChanged();
    reserve();
}

void PanelWindow::setExclusionMode(ExclusionMode::Enum mode) {
    if (mode == m_exclusion)
        return;
    m_exclusion = mode;
    emit exclusionModeChanged();
    reserve();
}

void PanelWindow::setLayer(Layer layer) {
    if (layer == m_layer)
        return;
    m_layer = layer;
    emit layerChanged();
    applyLayer();
}

void PanelWindow::setKeyboardFocus(Focus focus) {
    if (focus == m_focus)
        return;
    m_focus = focus;
    emit keyboardFocusChanged();
    applyFocus();
}

void PanelWindow::setNamespace(const QString& name) {
    if (name == m_namespace)
        return;
    m_namespace = name;
    emit namespaceChanged();
}

FloatingWindow::FloatingWindow(QObject* parent)
    : QsWindow(parent) {
    m_window->setTitle(QStringLiteral("Caelestia"));
    m_window->setFlags(Qt::Window | Qt::FramelessWindowHint);
    connect(m_window, &QWindow::windowStateChanged, this, [this] {
        emit stateChanged();
        emit minimizedChanged();
        emit maximizedChanged();
        emit fullscreenChanged();
    });
}

void FloatingWindow::place() {
    if (m_placed)
        return;
    const QSize size(implicitWidth() > 0 ? implicitWidth() : 640, implicitHeight() > 0 ? implicitHeight() : 480);
    m_window->resize(size.expandedTo(m_window->minimumSize()).boundedTo(m_window->maximumSize()));
    if (screen()) {
        const auto area = caelestia::win::workArea(screen()->geometry());
        m_window->setPosition(area.center() - QRect(QPoint(), m_window->size()).center());
    }
}

void FloatingWindow::onShown() {
    m_placed = true;
    const auto surface = color();
    const BOOL dark = surface.alpha() == 0 || surface.lightnessF() < 0.5;
    auto* const handle = handleOf(m_window);
    DwmSetWindowAttribute(handle, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    const auto corners = DWMWCP_ROUND;
    DwmSetWindowAttribute(handle, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
    SetWindowLongPtrW(handle, GWL_STYLE,
        GetWindowLongPtrW(handle, GWL_STYLE) | WS_CAPTION | WS_THICKFRAME | WS_MAXIMIZEBOX | WS_MINIMIZEBOX);
    SetWindowPos(handle, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED | SWP_NOACTIVATE);
    caelestia::win::takeForeground(m_window->winId());
    m_window->requestActivate();
}

void FloatingWindow::setTitle(const QString& title) {
    if (title == m_window->title())
        return;
    m_window->setTitle(title);
    emit titleChanged();
}

void FloatingWindow::setMinimumSize(QSize size) {
    m_window->setMinimumSize(size);
    emit minimumSizeChanged();
}

void FloatingWindow::setMaximumSize(QSize size) {
    m_window->setMaximumSize(size);
    emit maximumSizeChanged();
}

void FloatingWindow::setParentWindow(QObject* window) {
    if (window == m_parent)
        return;
    m_parent = window;
    const auto* const owner = qobject_cast<QsWindow*>(window);
    m_window->setTransientParent(owner ? owner->window() : nullptr);
    emit parentWindowChanged();
}

void FloatingWindow::setState(Qt::WindowState state, bool on) {
    auto states = m_window->windowStates();
    states.setFlag(state, on);
    m_window->setWindowStates(states);
}
