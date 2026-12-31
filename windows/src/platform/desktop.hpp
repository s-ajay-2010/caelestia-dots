#pragma once

#include <qjsonobject.h>
#include <qlist.h>
#include <qobject.h>
#include <qpoint.h>
#include <qrect.h>
#include <qtimer.h>
#include <qvariant.h>

#include <functional>

class QWebSocket;

namespace caelestia::win {

/// One workspace replacing another on a monitor
struct WorkspaceSwitch {
    QRect monitor;
    QString from;
    QString to;
    QList<quintptr> leaving;
    QList<quintptr> entering;
    quintptr moved = 0;  // This window goes along, and is in both lists
    int direction = 1;   // 1 when the new one comes from the right
    bool special = false; // One of the two is a special workspace
    bool opens = false;  // The new one is
    std::function<void()> go; // Has GlazeWM do it
};

/// The tiler is about to move or resize windows on a monitor
struct Rearrangement {
    QRect monitor;
    quintptr held = 0; // This window hangs on the pointer
    std::function<void()> go; // Has GlazeWM do it
};

/// The workspaces of a monitor side by side, for a swipe through them
struct WorkspaceStrip {
    struct Place {
        QString name;
        QList<quintptr> windows;
    };
    QRect monitor;
    QList<Place> places; // Empty when there is nothing to swipe through
    int current = 0;
    std::function<void(const QString&)> go; // Has GlazeWM show that one
};

/// Windows, workspaces and monitors in the shape Hyprland reports them, so the
/// shell's own logic can stay as it is. Fed by GlazeWM over its WebSocket. Without
/// GlazeWM it lists the desktop's windows on a single workspace.
///
/// GlazeWM has no special workspaces. The named ones in k_special are reported as
/// Hyprland specials that sit over the numbered workspace shown before them.
class Desktop : public QObject {
    Q_OBJECT

public:
    static Desktop* instance();

    [[nodiscard]] const QList<QVariantMap>& clients() const { return m_clients; }
    [[nodiscard]] const QList<QVariantMap>& workspaces() const { return m_workspaces; }
    [[nodiscard]] const QList<QVariantMap>& monitors() const { return m_monitors; }
    /// Lowercase hex handle without 0x, empty when nothing has focus
    [[nodiscard]] QString activeAddress() const { return m_active; }
    [[nodiscard]] bool hasTiler() const { return m_connected; }
    [[nodiscard]] QJsonObject devices() const;
    /// Installed keyboard layouts, in the form of xkb's base.lst.
    [[nodiscard]] static QByteArray keyboardLayouts();

    /// Accepts Hyprland's Lua dispatchers ("hl.dsp.focus({ workspace = "2" })").
    void dispatch(const QString& request);
    /// Shows a workspace, or takes the active window there. "3" is the third of the current
    /// group of ten, "+1" the next one, "group 2" the same place in the second group.
    void goTo(const QString& target, bool moveWindow);
    /// Raw GlazeWM command, e.g. "focus --workspace 3". Those that move windows about are animated.
    void command(const QString& command);
    /// Clients ordered bottom to top.
    [[nodiscard]] QList<QVariantMap> stackedClients() const;

    /// Shows the workspace of a window that is on a hidden one.
    void reveal(quintptr window);
    /// The focused monitor's. Empty while it shows a special workspace.
    [[nodiscard]] WorkspaceStrip strip();
    [[nodiscard]] bool isTiled(quintptr window) const;
    /// Before a floating window is tiled. GlazeWM keeps it above all others until then, and puts its new neighbours
    /// right behind it, so that they would stay above the shell.
    static void leaveTop(void* window);
    /// Name of the special workspace on the focused monitor
    [[nodiscard]] QString openSpecial() const;
    /// Plays an animation when a workspace changes. It has to call go.
    void setAnimation(std::function<void(const WorkspaceSwitch&)> play) { m_animation = std::move(play); }

    /// Plays an animation when windows get another place. It has to call go.
    void setRearranging(std::function<void(const Rearrangement&)> play) { m_rearranging = std::move(play); }
    void rearrange(const Rearrangement& request);

    void refresh();

signals:
    void changed();
    void rawEvent(const QString& name, const QString& data);
    void devicesChanged();
    void tilerChanged();

private:
    explicit Desktop();

    void connectTiler();
    void handleMessage(const QString& text);
    void loadTree(const QJsonArray& monitors);
    void loadDesktop();
    void apply(QList<QVariantMap> clients, QList<QVariantMap> workspaces, QList<QVariantMap> monitors, QString active);
    [[nodiscard]] QString idFor(const QString& address) const;
    void showWorkspace(const QString& target);
    void toggleSpecial(const QString& name);
    void switchTo(const QString& name, bool takeWindow = false);
    [[nodiscard]] QString focusedWorkspace() const;

    QWebSocket* m_socket;
    QTimer m_reconnect;
    QTimer m_connecting;
    QTimer m_refresh;
    QTimer m_fallback;
    bool m_connected = false;

    QList<QVariantMap> m_clients;
    QList<QVariantMap> m_workspaces;
    QList<QVariantMap> m_monitors;
    QString m_active;
    std::function<void(const WorkspaceSwitch&)> m_animation;
    std::function<void(const Rearrangement&)> m_rearranging;
    QStringList m_commands; // Wait until their animation is ready
    QString m_pending; // Address of the workspace that is about to be shown
    QTimer m_pendingEnd;
    QHash<QString, QString> m_lastNormal; // monitor name -> numbered workspace shown last
};

} // namespace caelestia::win
