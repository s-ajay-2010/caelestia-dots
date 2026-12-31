#pragma once

#include <qobject.h>
#include <qpointer.h>
#include <qqmlintegration.h>

namespace qs::wayland {

/// Idle once there has been no input for `timeout` seconds.
class IdleMonitor : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(qreal timeout READ timeout WRITE setTimeout NOTIFY timeoutChanged)
    Q_PROPERTY(bool respectInhibitors READ respectInhibitors WRITE setRespectInhibitors NOTIFY respectInhibitorsChanged)
    Q_PROPERTY(bool isIdle READ isIdle NOTIFY isIdleChanged)

public:
    explicit IdleMonitor(QObject* parent = nullptr);

    [[nodiscard]] bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    [[nodiscard]] qreal timeout() const { return m_timeout; }
    void setTimeout(qreal timeout);
    [[nodiscard]] bool respectInhibitors() const { return m_respect; }
    void setRespectInhibitors(bool respect);
    [[nodiscard]] bool isIdle() const { return m_idle; }

signals:
    void enabledChanged();
    void timeoutChanged();
    void respectInhibitorsChanged();
    void isIdleChanged();

private:
    void check();
    bool m_enabled = true;
    bool m_respect = true;
    bool m_idle = false;
    quint32 m_since = 0;
    qreal m_timeout = 0;
};

/// Keeps the screen on and the PC awake.
class IdleInhibitor : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(QObject* window READ window WRITE setWindow NOTIFY windowChanged)

public:
    using QObject::QObject;
    ~IdleInhibitor() override;

    [[nodiscard]] bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    [[nodiscard]] QObject* window() const { return m_window; }
    void setWindow(QObject* window);

signals:
    void enabledChanged();
    void windowChanged();

private:
    bool m_enabled = false;
    QPointer<QObject> m_window;
};

/// The lock screen is Windows' own, so this only passes the state along.
class WlSessionLock : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool locked READ locked WRITE setLocked NOTIFY lockStateChanged)
    Q_PROPERTY(bool secure READ locked NOTIFY secureStateChanged)

public:
    explicit WlSessionLock(QObject* parent = nullptr);

    [[nodiscard]] bool locked() const { return m_locked; }
    void setLocked(bool locked);

signals:
    void lockStateChanged();
    void secureStateChanged();

private:
    void apply(bool locked);
    bool m_locked = false;
};

} // namespace qs::wayland
