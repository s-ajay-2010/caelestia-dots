pragma Singleton

import QtQuick
import Quickshell
import Quickshell.Io

// Today's Hackatime stats, shared by the Hackatime tab and the Dashboard widget.
// The API key is read from ~/.wakatime.cfg inside the shell command, never stored in QML.
Singleton {
    id: root

    property real totalSeconds: 0
    property var projects: []
    property string error: ""
    property bool loaded: false
    property date lastUpdate: new Date()

    readonly property alias goalHours: store.goalHours
    readonly property real goalSeconds: store.goalHours * 3600
    readonly property real progress: goalSeconds > 0 ? Math.min(1, totalSeconds / goalSeconds) : 0

    function fmt(sec: real): string {
        const h = Math.floor(sec / 3600);
        const m = Math.floor((sec % 3600) / 60);
        return h > 0 ? `${h}h ${m}m` : `${m}m`;
    }

    function setGoal(h: int): void {
        store.goalHours = Math.max(1, Math.min(16, h));
    }

    function refresh(): void {
        if (!fetcher.running)
            fetcher.running = true;
    }

    Component.onCompleted: refresh()

    // Refresh every 2 minutes in the background
    Timer {
        interval: 120000
        running: Tweaks.cfg.hackatimeTab || Tweaks.cfg.hackatimeCard
        repeat: true
        onTriggered: root.refresh()
    }

    // Goal persisted between sessions
    FileView {
        path: `${Quickshell.env("HOME")}/.local/state/caelestia/hackatime.json`
        onAdapterUpdated: writeAdapter()
        onLoadFailed: err => {
            if (err === FileViewError.FileNotFound)
                writeAdapter();
        }

        JsonAdapter {
            id: store

            property int goalHours: 8
        }
    }

    Process {
        id: fetcher

        command: ["sh", "-c", "K=$(sed -n 's/^api_key *= *//p' \"$HOME/.wakatime.cfg\" | head -n1); D=$(date +%F); " + "curl -sf --max-time 15 -H \"Authorization: Bearer $K\" " + "\"https://hackatime.hackclub.com/api/hackatime/v1/users/current/summaries?start=$D&end=$D\""]

        stdout: StdioCollector {
            onStreamFinished: {
                try {
                    const day = JSON.parse(text).data[0];
                    root.totalSeconds = day.grand_total.total_seconds;
                    root.projects = (day.projects || []).slice().sort((a, b) => b.total_seconds - a.total_seconds);
                    root.error = "";
                    root.loaded = true;
                    root.lastUpdate = new Date();
                } catch (e) {
                    root.error = "Couldn't load Hackatime stats";
                }
            }
        }
    }
}
