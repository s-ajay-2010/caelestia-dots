#pragma once

#include <qobject.h>

namespace caelestia::win {

/// Marks "TaskbarCreated" from our own tray, which means nothing for app bars.
constexpr quintptr k_ownTaskbar = 0xCAE1;

/// Sleep, resume and lock notifications from Windows.
class SessionEvents : public QObject {
    Q_OBJECT

public:
    static SessionEvents* instance();

signals:
    void aboutToSleep();
    void resumed();
    void locked();
    void unlocked();
    /// Battery level, charger, display or power plan changed
    void powerChanged();
    /// Monitors, work area or theme changed
    void displayChanged();
    /// Explorer restarted, so the taskbar is back
    void taskbarCreated();

private:
    SessionEvents();
};

/// Turned off for test runs, which must never lock, blank, sleep or stop the PC.
void setPowerActions(bool allowed);
[[nodiscard]] bool powerActionAllowed(const char* what);

void logOff();
void lock();
void suspend(bool hibernate);
[[nodiscard]] bool canHibernate();
void shutDown(bool restart);

} // namespace caelestia::win
