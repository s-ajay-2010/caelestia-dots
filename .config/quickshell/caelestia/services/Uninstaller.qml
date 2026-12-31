pragma Singleton

import QtQuick
import Quickshell
import Quickshell.Io

// Uninstalling apps from their settings page. ~/.local/bin/caelestia-uninstall decides what
// would go and does the removing; this keeps the state for one app at a time.
Singleton {
    id: root

    readonly property string script: `${Quickshell.env("HOME")}/.local/bin/caelestia-uninstall`

    property string appId
    property var plan: null // null while it's being worked out
    property bool removing
    property string error

    function inspect(id: string): void {
        if (removing)
            return;
        appId = id;
        plan = null;
        error = "";
        planner.running = false;
        planner.command = [script, "plan", id];
        planner.running = true;
    }

    function uninstall(): void {
        if (removing || !plan || plan.blocked)
            return;
        removing = true;
        error = "";
        // Own systemd unit, so a shell restart can't interrupt pacman halfway
        remover.command = ["systemd-run", "--user", "--collect", "--quiet", "--wait", "--pipe", "--unit=caelestia-uninstall", script, "remove", appId, plan.removes.join(",")];
        remover.running = true;
    }

    Process {
        id: planner

        stdout: StdioCollector {
            onStreamFinished: {
                try {
                    root.plan = JSON.parse(text);
                } catch (e) {} // Replaced by a newer request
            }
        }
    }

    Process {
        id: remover

        stdout: StdioCollector {
            id: output
        }
        onExited: {
            root.removing = false;
            let ok = false;
            try {
                const r = JSON.parse(output.text);
                ok = r.ok;
                root.error = r.error;
            } catch (e) {
                root.error = "Couldn't uninstall it";
            }
            if (ok)
                Updates.check(); // The removed package may have been on the updates list
        }
    }
}
