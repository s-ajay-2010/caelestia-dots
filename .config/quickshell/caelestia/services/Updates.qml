pragma Singleton

import QtQuick
import Quickshell
import Quickshell.Io

// System package updates for the settings Updates page.
// All the work is done by ~/.local/bin/caelestia-updates, which outlives the shell so an
// update can restart it; state lands in ~/.cache/caelestia-updates/state.json.
Singleton {
    id: root

    readonly property string script: `${Quickshell.env("HOME")}/.local/bin/caelestia-updates`

    property string phase: "idle" // idle | checking | updating | restarting
    property var current: []
    property string message
    property real progress: -1
    property var updates: []
    property var restarts: []
    property int checkedAt
    property string error
    property string result
    property bool reboot

    readonly property bool busy: phase !== "idle"
    readonly property real totalSize: updates.reduce((s, u) => s + u.size, 0)

    function check(): void {
        Quickshell.execDetached([script, "check"]);
    }

    // Refresh if stale, or if the last run died without finishing. A no-op while one is running
    function checkIfNeeded(): void {
        if (busy || Date.now() / 1000 - checkedAt > 600)
            check();
    }

    function update(name: string): void {
        if (busy)
            return;
        phase = "updating";
        current = name ? [name] : updates.map(u => u.name);
        message = "";
        progress = -1;
        // Own systemd unit, so restarting the shell can't kill a running update
        Quickshell.execDetached(["systemd-run", "--user", "--collect", "--quiet", "--unit=caelestia-updates", script, "update", name || "--all"]);
    }

    function restart(kind: string, id: string): void {
        if (busy)
            return;
        phase = "restarting";
        current = [id];
        Quickshell.execDetached(["systemd-run", "--user", "--collect", "--quiet", "--unit=caelestia-updates-restart", script, "restart", kind, id]);
    }

    function openTerminal(): void {
        Quickshell.execDetached([script, "terminal"]);
    }

    function rebootNow(): void {
        Quickshell.execDetached(["systemctl", "reboot"]);
    }

    function formatSize(bytes: real): string {
        if (bytes >= 1024 * 1024 * 1024)
            return `${(bytes / 1024 / 1024 / 1024).toFixed(1)} GiB`;
        if (bytes >= 1024 * 1024)
            return `${(bytes / 1024 / 1024).toFixed(1)} MiB`;
        return `${Math.max(1, Math.round(bytes / 1024))} KiB`;
    }

    function load(text: string): void {
        let s;
        try {
            s = JSON.parse(text);
        } catch (e) {
            return; // Caught mid-write; the next change event has the full file
        }
        // Only replace the lists when they change, so rows aren't rebuilt on every progress line
        if (JSON.stringify(s.updates) !== JSON.stringify(updates))
            updates = s.updates;
        if (JSON.stringify(s.restarts) !== JSON.stringify(restarts))
            restarts = s.restarts;
        current = s.current;
        message = s.message;
        progress = s.progress;
        checkedAt = s.checkedAt;
        error = s.error;
        result = s.result;
        reboot = s.reboot;
        phase = s.phase;
    }

    FileView {
        path: `${Quickshell.env("HOME")}/.cache/caelestia-updates/state.json`
        watchChanges: true
        printErrors: false
        onFileChanged: reload()
        onLoaded: root.load(text())
    }
}
