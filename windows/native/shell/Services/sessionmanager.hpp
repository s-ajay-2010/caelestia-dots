#pragma once

#include <qobject.h>
#include <qqmlintegration.h>
#include <qstring.h>
#include <qstringlist.h>

namespace caelestia::shell::services {

// Windows version: same interface as upstream's logind one
class SessionManager : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool locked READ locked WRITE setLocked NOTIFY lockedChanged)

public:
    explicit SessionManager(QObject* parent = nullptr);

    [[nodiscard]] bool locked() const;
    void setLocked(bool locked);

    Q_INVOKABLE void logout();
    Q_INVOKABLE void suspend();
    Q_INVOKABLE void suspendThenHibernate();
    Q_INVOKABLE void hibernate();
    Q_INVOKABLE void poweroff();
    Q_INVOKABLE void reboot();

    Q_INVOKABLE bool exec(const QStringList& command);

signals:
    void lockedChanged();
    void aboutToSleep();
    void resumed();
    void lockRequested();
    void unlockRequested();

private:
    bool m_locked = false;
};

} // namespace caelestia::shell::services
