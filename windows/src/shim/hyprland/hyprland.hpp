#pragma once

#include <qobject.h>
#include <qpointer.h>
#include <qqmlengine.h>
#include <qqmlintegration.h>
#include <qvariant.h>

#include "model.hpp"
#include "reload.hpp"
#include "screen.hpp"
#include "toplevel.hpp"

namespace qs::hyprland {

class HyprlandMonitor;
class HyprlandToplevel;

class HyprlandWorkspace : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("HyprlandWorkspaces must be retrieved from the HyprlandIpc object.")
    Q_PROPERTY(QString address MEMBER address CONSTANT)
    Q_PROPERTY(int id MEMBER id NOTIFY changed)
    Q_PROPERTY(QString name MEMBER name NOTIFY changed)
    Q_PROPERTY(bool active MEMBER active NOTIFY changed)
    Q_PROPERTY(bool focused MEMBER focused NOTIFY changed)
    Q_PROPERTY(bool hasFullscreen MEMBER hasFullscreen NOTIFY changed)
    Q_PROPERTY(QVariantMap lastIpcObject MEMBER ipc NOTIFY changed)
    Q_PROPERTY(qs::hyprland::HyprlandMonitor* monitor MEMBER monitor NOTIFY changed)
    Q_PROPERTY(UntypedObjectModel* toplevels READ toplevelModel CONSTANT)

public:
    using QObject::QObject;
    [[nodiscard]] UntypedObjectModel* toplevelModel() { return &toplevels; }
    Q_INVOKABLE void activate();

    QString address;
    int id = -1;
    QString name;
    bool active = false;
    bool focused = false;
    bool hasFullscreen = false;
    QVariantMap ipc;
    HyprlandMonitor* monitor = nullptr;
    ObjectModel<HyprlandToplevel> toplevels{ this };

signals:
    void changed();
};

class HyprlandMonitor : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("HyprlandMonitors must be retrieved from the HyprlandIpc object.")
    Q_PROPERTY(int id MEMBER id NOTIFY changed)
    Q_PROPERTY(QString name MEMBER name CONSTANT)
    Q_PROPERTY(QString description MEMBER description NOTIFY changed)
    Q_PROPERTY(int x MEMBER x NOTIFY changed)
    Q_PROPERTY(int y MEMBER y NOTIFY changed)
    Q_PROPERTY(int width MEMBER width NOTIFY changed)
    Q_PROPERTY(int height MEMBER height NOTIFY changed)
    Q_PROPERTY(qreal scale MEMBER scale NOTIFY changed)
    Q_PROPERTY(bool focused MEMBER focused NOTIFY changed)
    Q_PROPERTY(QVariantMap lastIpcObject MEMBER ipc NOTIFY changed)
    Q_PROPERTY(qs::hyprland::HyprlandWorkspace* activeWorkspace MEMBER activeWorkspace NOTIFY changed)

public:
    using QObject::QObject;

    int id = -1;
    QString name;
    QString description;
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    qreal scale = 1;
    bool focused = false;
    QVariantMap ipc;
    HyprlandWorkspace* activeWorkspace = nullptr;

signals:
    void changed();
};

class HyprlandToplevel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("HyprlandToplevels must be retrieved from the HyprlandIpc object.")
    Q_PROPERTY(QString address MEMBER address CONSTANT)
    Q_PROPERTY(QString title MEMBER title NOTIFY changed)
    Q_PROPERTY(bool activated MEMBER activated NOTIFY changed)
    Q_PROPERTY(bool urgent MEMBER urgent NOTIFY changed)
    Q_PROPERTY(QVariantMap lastIpcObject MEMBER ipc NOTIFY changed)
    Q_PROPERTY(qs::wayland::Toplevel* wayland READ wayland CONSTANT)
    Q_PROPERTY(qs::hyprland::HyprlandWorkspace* workspace MEMBER workspace NOTIFY changed)
    Q_PROPERTY(qs::hyprland::HyprlandMonitor* monitor MEMBER monitor NOTIFY changed)

public:
    HyprlandToplevel(const QString& address, QObject* parent);
    [[nodiscard]] qs::wayland::Toplevel* wayland() const { return m_wayland; }

    QString address;
    QString title;
    bool activated = false;
    bool urgent = false;
    QVariantMap ipc;
    HyprlandWorkspace* workspace = nullptr;
    HyprlandMonitor* monitor = nullptr;

signals:
    void changed();

private:
    qs::wayland::Toplevel* m_wayland;
};

class HyprlandEvent : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("HyprlandIpcEvents cannot be created.")
    Q_PROPERTY(QString name MEMBER name CONSTANT)
    Q_PROPERTY(QString data MEMBER data CONSTANT)

public:
    using QObject::QObject;
    Q_INVOKABLE [[nodiscard]] QStringList parse(int count) const;
    QString name;
    QString data;
};

/// The Hyprland singleton, fed from win::Desktop.
class Hyprland : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(UntypedObjectModel* toplevels READ toplevels CONSTANT)
    Q_PROPERTY(UntypedObjectModel* workspaces READ workspaces CONSTANT)
    Q_PROPERTY(UntypedObjectModel* monitors READ monitors CONSTANT)
    Q_PROPERTY(qs::hyprland::HyprlandToplevel* activeToplevel MEMBER m_activeToplevel NOTIFY activeToplevelChanged)
    Q_PROPERTY(qs::hyprland::HyprlandWorkspace* focusedWorkspace MEMBER m_focusedWorkspace NOTIFY focusedWorkspaceChanged)
    Q_PROPERTY(qs::hyprland::HyprlandMonitor* focusedMonitor MEMBER m_focusedMonitor NOTIFY focusedMonitorChanged)

public:
    explicit Hyprland(QObject* parent = nullptr);

    [[nodiscard]] UntypedObjectModel* toplevels() { return &m_toplevels; }
    [[nodiscard]] UntypedObjectModel* workspaces() { return &m_workspaces; }
    [[nodiscard]] UntypedObjectModel* monitors() { return &m_monitors; }

    Q_INVOKABLE void dispatch(const QString& request);
    Q_INVOKABLE [[nodiscard]] qs::hyprland::HyprlandMonitor* monitorFor(QuickshellScreenInfo* screen) const;
    // Everything arrives by itself, so there is nothing to ask for
    Q_INVOKABLE void refreshMonitors() {}
    Q_INVOKABLE void refreshWorkspaces() {}
    Q_INVOKABLE void refreshToplevels() {}

signals:
    void activeToplevelChanged();
    void focusedWorkspaceChanged();
    void focusedMonitorChanged();
    void rawEvent(qs::hyprland::HyprlandEvent* event);

private:
    void sync();

    ObjectModel<HyprlandToplevel> m_toplevels{ this };
    ObjectModel<HyprlandWorkspace> m_workspaces{ this };
    ObjectModel<HyprlandMonitor> m_monitors{ this };
    HyprlandToplevel* m_activeToplevel = nullptr;
    HyprlandWorkspace* m_focusedWorkspace = nullptr;
    HyprlandMonitor* m_focusedMonitor = nullptr;
};

/// Reports a click outside of the given windows.
class HyprlandFocusGrab : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(QList<QObject*> windows READ windows WRITE setWindows NOTIFY windowsChanged)

public:
    explicit HyprlandFocusGrab(QObject* parent = nullptr);

    [[nodiscard]] bool active() const { return m_active; }
    void setActive(bool active);
    [[nodiscard]] QList<QObject*> windows() const { return m_windows; }
    void setWindows(const QList<QObject*>& windows);

signals:
    void activeChanged();
    void windowsChanged();
    void cleared();

private:
    bool m_active = false;
    QList<QObject*> m_windows;
};

class GlobalShortcut : public PostReloadHook {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool pressed READ isPressed NOTIFY pressedChanged)
    Q_PROPERTY(QString appid MEMBER m_appid NOTIFY changed)
    Q_PROPERTY(QString name MEMBER m_name NOTIFY changed)
    Q_PROPERTY(QString description MEMBER m_description NOTIFY changed)
    Q_PROPERTY(QString triggerDescription MEMBER m_trigger NOTIFY changed)

public:
    explicit GlobalShortcut(QObject* parent = nullptr);
    ~GlobalShortcut() override;
    void onPostReload() override {}

    [[nodiscard]] bool isPressed() const { return m_pressed; }
    /// Fires every shortcut with this "appid:name".
    static bool trigger(const QString& id, bool pressed);

signals:
    void pressed();
    void released();
    void pressedChanged();
    void changed();

private:
    bool m_pressed = false;
    QString m_appid = QStringLiteral("quickshell");
    QString m_name;
    QString m_description;
    QString m_trigger;
};

} // namespace qs::hyprland
