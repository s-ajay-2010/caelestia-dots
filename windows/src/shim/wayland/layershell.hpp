#pragma once

#include <qqmlintegration.h>

#include "window.hpp"

namespace qs::wayland {

namespace WlrLayer {
Q_NAMESPACE
QML_ELEMENT
enum Enum : quint8 { Background = 0, Bottom = 1, Top = 2, Overlay = 3 };
Q_ENUM_NS(Enum)
} // namespace WlrLayer

namespace WlrKeyboardFocus {
Q_NAMESPACE
QML_ELEMENT
enum Enum : quint8 { None = 0, Exclusive = 1, OnDemand = 2 };
Q_ENUM_NS(Enum)
} // namespace WlrKeyboardFocus

/// Attached to a PanelWindow. The window does the work, this has the Wayland names for it.
class WlrLayershell : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Only available as an attached object of PanelWindow")
    QML_ATTACHED(WlrLayershell)
    Q_PROPERTY(qs::wayland::WlrLayer::Enum layer READ layer WRITE setLayer NOTIFY layerChanged)
    Q_PROPERTY(QString namespace READ ns WRITE setNs NOTIFY namespaceChanged)
    Q_PROPERTY(qs::wayland::WlrKeyboardFocus::Enum keyboardFocus READ keyboardFocus WRITE setKeyboardFocus NOTIFY
            keyboardFocusChanged)
    Q_PROPERTY(ExclusionMode::Enum exclusionMode READ exclusionMode WRITE setExclusionMode NOTIFY exclusionModeChanged)
    Q_PROPERTY(int exclusiveZone READ exclusiveZone WRITE setExclusiveZone NOTIFY exclusiveZoneChanged)

public:
    explicit WlrLayershell(PanelWindow* window)
        : QObject(window)
        , m_window(window) {
        connect(window, &PanelWindow::layerChanged, this, &WlrLayershell::layerChanged);
        connect(window, &PanelWindow::namespaceChanged, this, &WlrLayershell::namespaceChanged);
        connect(window, &PanelWindow::keyboardFocusChanged, this, &WlrLayershell::keyboardFocusChanged);
        connect(window, &PanelWindow::exclusionModeChanged, this, &WlrLayershell::exclusionModeChanged);
        connect(window, &PanelWindow::exclusiveZoneChanged, this, &WlrLayershell::exclusiveZoneChanged);
    }

    static WlrLayershell* qmlAttachedProperties(QObject* object) {
        auto* const window = qobject_cast<PanelWindow*>(object);
        return window ? new WlrLayershell(window) : nullptr;
    }

    [[nodiscard]] WlrLayer::Enum layer() const { return static_cast<WlrLayer::Enum>(m_window->layer()); }
    void setLayer(WlrLayer::Enum layer) { m_window->setLayer(static_cast<PanelWindow::Layer>(layer)); }
    [[nodiscard]] QString ns() const { return m_window->nameSpace(); }
    void setNs(const QString& name) { m_window->setNamespace(name); }
    [[nodiscard]] WlrKeyboardFocus::Enum keyboardFocus() const {
        return static_cast<WlrKeyboardFocus::Enum>(m_window->keyboardFocus());
    }
    void setKeyboardFocus(WlrKeyboardFocus::Enum focus) {
        m_window->setKeyboardFocus(static_cast<PanelWindow::Focus>(focus));
    }
    [[nodiscard]] ExclusionMode::Enum exclusionMode() const { return m_window->exclusionMode(); }
    void setExclusionMode(ExclusionMode::Enum mode) { m_window->setExclusionMode(mode); }
    [[nodiscard]] int exclusiveZone() const { return m_window->exclusiveZone(); }
    void setExclusiveZone(int zone) { m_window->setExclusiveZone(zone); }

signals:
    void layerChanged();
    void namespaceChanged();
    void keyboardFocusChanged();
    void exclusionModeChanged();
    void exclusiveZoneChanged();

private:
    PanelWindow* m_window;
};

} // namespace qs::wayland
