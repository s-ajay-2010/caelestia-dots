#pragma once

#include <qcolor.h>
#include <qpointer.h>
#include <qqmlintegration.h>
#include <qqmllist.h>
#include <qquickitem.h>
#include <qquickwindow.h>
#include <qsize.h>

#include "region.hpp"
#include "reload.hpp"
#include "screen.hpp"
#include "types.hpp"

class QsWindowAttached;
class QtWindow;

class QsSurfaceFormat {
    Q_GADGET
    QML_VALUE_TYPE(surfaceFormat)
    QML_STRUCTURED_VALUE
    Q_PROPERTY(bool opaque MEMBER opaque)

public:
    bool opaque = false;
    bool operator==(const QsSurfaceFormat&) const = default;
};

/// Base of the shell's windows, with the interface of Quickshell's QsWindow.
class QsWindow : public Reloadable {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("uncreatable base class")
    QML_ATTACHED(QsWindowAttached)
    Q_CLASSINFO("DefaultProperty", "data")

    Q_PROPERTY(QQuickItem* contentItem READ contentItem CONSTANT)
    Q_PROPERTY(bool visible READ visible WRITE setVisible NOTIFY visibleChanged)
    Q_PROPERTY(bool backingWindowVisible READ backingWindowVisible NOTIFY backingWindowVisibleChanged)
    Q_PROPERTY(int implicitWidth READ implicitWidth WRITE setImplicitWidth NOTIFY implicitWidthChanged)
    Q_PROPERTY(int implicitHeight READ implicitHeight WRITE setImplicitHeight NOTIFY implicitHeightChanged)
    Q_PROPERTY(int width READ width NOTIFY widthChanged)
    Q_PROPERTY(int height READ height NOTIFY heightChanged)
    Q_PROPERTY(qreal devicePixelRatio READ devicePixelRatio NOTIFY devicePixelRatioChanged)
    Q_PROPERTY(QuickshellScreenInfo* screen READ screen WRITE setScreen NOTIFY screenChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(PendingRegion* mask READ mask WRITE setMask NOTIFY maskChanged)
    Q_PROPERTY(QsSurfaceFormat surfaceFormat READ surfaceFormat WRITE setSurfaceFormat NOTIFY surfaceFormatChanged)
    Q_PROPERTY(bool updatesEnabled READ updatesEnabled WRITE setUpdatesEnabled NOTIFY updatesEnabledChanged)
    Q_PROPERTY(QQmlListProperty<QObject> data READ data)

public:
    explicit QsWindow(QObject* parent = nullptr);
    ~QsWindow() override;

    static QsWindowAttached* qmlAttachedProperties(QObject* object);
    static QsWindow* forItem(const QQuickItem* item);

    [[nodiscard]] QQuickWindow* window() const;
    [[nodiscard]] QQuickItem* contentItem() const { return m_content; }
    [[nodiscard]] bool visible() const { return m_visible; }
    virtual void setVisible(bool visible);
    [[nodiscard]] bool backingWindowVisible() const;
    [[nodiscard]] int implicitWidth() const { return m_implicit.width(); }
    void setImplicitWidth(int width);
    [[nodiscard]] int implicitHeight() const { return m_implicit.height(); }
    void setImplicitHeight(int height);
    [[nodiscard]] int width() const;
    [[nodiscard]] int height() const;
    [[nodiscard]] qreal devicePixelRatio() const;
    [[nodiscard]] QuickshellScreenInfo* screen() const { return m_screen; }
    void setScreen(QuickshellScreenInfo* screen);
    [[nodiscard]] QColor color() const { return m_color; }
    void setColor(const QColor& color);
    [[nodiscard]] PendingRegion* mask() const { return m_mask; }
    void setMask(PendingRegion* mask);
    [[nodiscard]] QsSurfaceFormat surfaceFormat() const { return m_format; }
    void setSurfaceFormat(QsSurfaceFormat format);
    [[nodiscard]] bool updatesEnabled() const { return m_updates; }
    void setUpdatesEnabled(bool enabled);
    QQmlListProperty<QObject> data();

    /// Whether the window takes the mouse at this point, given in its own coordinates.
    [[nodiscard]] QRegion inputRegion() const;

    Q_INVOKABLE [[nodiscard]] QPointF itemPosition(QQuickItem* item) const;
    Q_INVOKABLE [[nodiscard]] QRectF itemRect(QQuickItem* item) const;
    Q_INVOKABLE [[nodiscard]] QPointF mapFromItem(QQuickItem* item, qreal x, qreal y) const;

signals:
    void closed();
    void resourcesLost();
    void windowConnected();
    void visibleChanged();
    void backingWindowVisibleChanged();
    void implicitWidthChanged();
    void implicitHeightChanged();
    void widthChanged();
    void heightChanged();
    void devicePixelRatioChanged();
    void screenChanged();
    void colorChanged();
    void maskChanged();
    void surfaceFormatChanged();
    void updatesEnabledChanged();

protected:
    void onReload(QObject* oldInstance) override;
    /// Sets flags, size and position. Called before the window is first shown and when any of them changes.
    virtual void place() = 0;
    virtual void onShown() {}
    virtual void updateInput() {}
    virtual bool closeRequested() { return true; }
    [[nodiscard]] bool ready() const { return m_ready; }

    friend class QtWindow;
    QtWindow* m_window;

private:
    QQuickItem* m_content;
    QPointer<QuickshellScreenInfo> m_screen;
    QPointer<PendingRegion> m_mask;
    QSize m_implicit{ 0, 0 };
    QColor m_color = Qt::white;
    QsSurfaceFormat m_format;
    bool m_visible = true;
    bool m_updates = true;
    bool m_ready = false;
};

/// The backing window. Keeps a way back to the QML object and forwards close requests.
class QtWindow : public QQuickWindow {
    Q_OBJECT

public:
    explicit QtWindow(QsWindow* owner)
        : m_owner(owner) {}
    [[nodiscard]] QsWindow* owner() const { return m_owner; }

protected:
    void closeEvent(QCloseEvent* event) override;
    bool nativeEvent(const QByteArray& type, void* message, qintptr* result) override;

private:
    QsWindow* m_owner;
};

class QsWindowAttached : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QObject* window READ window NOTIFY windowChanged)
    Q_PROPERTY(QQuickItem* contentItem READ contentItem NOTIFY windowChanged)

public:
    explicit QsWindowAttached(QObject* parent);

    [[nodiscard]] QObject* window() const { return m_window; }
    [[nodiscard]] QQuickItem* contentItem() const { return m_window ? m_window->contentItem() : nullptr; }

signals:
    void windowChanged();

private:
    void update();
    QQuickItem* m_item;
    QPointer<QsWindow> m_window;
};

class Anchors {
    Q_GADGET
    QML_VALUE_TYPE(panelAnchors)
    QML_STRUCTURED_VALUE
    Q_PROPERTY(bool left MEMBER left)
    Q_PROPERTY(bool right MEMBER right)
    Q_PROPERTY(bool top MEMBER top)
    Q_PROPERTY(bool bottom MEMBER bottom)

public:
    bool left = false;
    bool right = false;
    bool top = false;
    bool bottom = false;
    bool operator==(const Anchors&) const = default;
};

namespace ExclusionMode {
Q_NAMESPACE
QML_ELEMENT
enum Enum : quint8 { Normal = 0, Ignore = 1, Auto = 2 };
Q_ENUM_NS(Enum)
} // namespace ExclusionMode

/// A window fixed to the edges of a screen. What Wayland's layer shell does with layers,
/// input regions and keyboard focus is done with window styles here.
class PanelWindow : public QsWindow {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(Anchors anchors READ anchors WRITE setAnchors NOTIFY anchorsChanged)
    Q_PROPERTY(Margins margins READ margins WRITE setMargins NOTIFY marginsChanged)
    Q_PROPERTY(int exclusiveZone READ exclusiveZone WRITE setExclusiveZone NOTIFY exclusiveZoneChanged)
    Q_PROPERTY(ExclusionMode::Enum exclusionMode READ exclusionMode WRITE setExclusionMode NOTIFY exclusionModeChanged)
    Q_PROPERTY(bool aboveWindows READ aboveWindows WRITE setAboveWindows NOTIFY layerChanged)
    Q_PROPERTY(bool focusable READ focusable WRITE setFocusable NOTIFY keyboardFocusChanged)

public:
    enum Layer : quint8 { Background, Bottom, Top, Overlay };
    enum Focus : quint8 { NoFocus, Exclusive, OnDemand };

    explicit PanelWindow(QObject* parent = nullptr);
    ~PanelWindow() override;

    [[nodiscard]] Anchors anchors() const { return m_anchors; }
    void setAnchors(Anchors anchors);
    [[nodiscard]] Margins margins() const { return m_margins; }
    void setMargins(Margins margins);
    [[nodiscard]] int exclusiveZone() const { return m_zone; }
    void setExclusiveZone(int zone);
    [[nodiscard]] ExclusionMode::Enum exclusionMode() const { return m_exclusion; }
    void setExclusionMode(ExclusionMode::Enum mode);
    [[nodiscard]] bool aboveWindows() const { return m_layer >= Top; }
    void setAboveWindows(bool above) { setLayer(above ? Top : Bottom); }
    [[nodiscard]] bool focusable() const { return m_focus != NoFocus; }
    void setFocusable(bool focusable) { setKeyboardFocus(focusable ? OnDemand : NoFocus); }

    [[nodiscard]] Layer layer() const { return m_layer; }
    void setLayer(Layer layer);
    [[nodiscard]] Focus keyboardFocus() const { return m_focus; }
    void setKeyboardFocus(Focus focus);
    [[nodiscard]] QString nameSpace() const { return m_namespace; }
    void setNamespace(const QString& name);

    void setVisible(bool visible) override;

signals:
    void anchorsChanged();
    void marginsChanged();
    void exclusiveZoneChanged();
    void exclusionModeChanged();
    void layerChanged();
    void keyboardFocusChanged();
    void namespaceChanged();

protected:
    void place() override;
    void onShown() override;
    void updateInput() override;

private:
    [[nodiscard]] bool reservesOnly() const;
    void applyLayer();
    void applyFocus();
    void reserve();

    Anchors m_anchors;
    Margins m_margins;
    int m_zone = 0;
    ExclusionMode::Enum m_exclusion = ExclusionMode::Auto;
    Layer m_layer = Top;
    Focus m_focus = NoFocus;
    QString m_namespace = QStringLiteral("quickshell");
    quintptr m_previous = 0;
};

class FloatingWindow : public QsWindow {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY titleChanged)
    Q_PROPERTY(QSize minimumSize READ minimumSize WRITE setMinimumSize NOTIFY minimumSizeChanged)
    Q_PROPERTY(QSize maximumSize READ maximumSize WRITE setMaximumSize NOTIFY maximumSizeChanged)
    Q_PROPERTY(bool minimized READ minimized WRITE setMinimized NOTIFY stateChanged)
    Q_PROPERTY(bool maximized READ maximized WRITE setMaximized NOTIFY stateChanged)
    Q_PROPERTY(bool fullscreen READ fullscreen WRITE setFullscreen NOTIFY stateChanged)
    Q_PROPERTY(QObject* parentWindow READ parentWindow WRITE setParentWindow NOTIFY parentWindowChanged)

public:
    explicit FloatingWindow(QObject* parent = nullptr);

    [[nodiscard]] QString title() const { return m_window->title(); }
    void setTitle(const QString& title);
    [[nodiscard]] QSize minimumSize() const { return m_window->minimumSize(); }
    void setMinimumSize(QSize size);
    [[nodiscard]] QSize maximumSize() const { return m_window->maximumSize(); }
    void setMaximumSize(QSize size);
    [[nodiscard]] bool minimized() const { return m_window->windowStates() & Qt::WindowMinimized; }
    void setMinimized(bool on) { setState(Qt::WindowMinimized, on); }
    [[nodiscard]] bool maximized() const { return m_window->windowStates() & Qt::WindowMaximized; }
    void setMaximized(bool on) { setState(Qt::WindowMaximized, on); }
    [[nodiscard]] bool fullscreen() const { return m_window->windowStates() & Qt::WindowFullScreen; }
    void setFullscreen(bool on) { setState(Qt::WindowFullScreen, on); }
    [[nodiscard]] QObject* parentWindow() const { return m_parent; }
    void setParentWindow(QObject* window);

    Q_INVOKABLE bool startSystemMove() const { return m_window->startSystemMove(); }
    Q_INVOKABLE bool startSystemResize(Qt::Edges edges) const { return m_window->startSystemResize(edges); }

signals:
    void titleChanged();
    void minimumSizeChanged();
    void maximumSizeChanged();
    void stateChanged();
    void minimizedChanged();
    void maximizedChanged();
    void fullscreenChanged();
    void parentWindowChanged();

protected:
    void place() override;
    void onShown() override;

private:
    void setState(Qt::WindowState state, bool on);
    QPointer<QObject> m_parent;
    bool m_placed = false;
};
