import QtQuick
import Quickshell
import Quickshell.Wayland
import Caelestia.Services
import qs.components.misc
import qs.services

// The lock screen is Windows' own. No other program may replace it, and one that asked for
// the password itself would only look like a lock.
Scope {
    WlSessionLock {
        id: lock

        onSecureChanged: SessionManager.locked = secure
    }

    Connections {
        function onLockRequested(): void {
            lock.locked = true;
        }

        target: SessionManager
    }

    CustomShortcut {
        name: "lock"
        description: "Lock the current session"
        onPressed: SessionManager.lockRequested()
    }

    InternalIpc.Handler {
        function lock(): void {
            SessionManager.lockRequested();
        }

        function isLocked(): bool {
            return SessionManager.locked;
        }

        target: "lock"
    }
}
