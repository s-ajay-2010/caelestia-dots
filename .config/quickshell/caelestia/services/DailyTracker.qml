pragma Singleton

import QtQuick
import Quickshell
import Quickshell.Io

// Whether the daily check-in is written, for the Dashboard card. The app itself
// (~/.local/bin/daily-tracker) owns the entries and the rules; this only asks it.
Singleton {
    id: root

    readonly property string bin: `${Quickshell.env("HOME")}/.local/bin/daily-tracker`

    property bool loaded: false
    property bool written: false
    property bool overdue: false
    property int streak: 0
    property string weekday: ""

    function refresh(): void {
        if (!fetcher.running)
            fetcher.running = true;
    }

    function open(): void {
        Quickshell.execDetached([bin]);
    }

    Process {
        id: fetcher

        command: [root.bin, "status", "--json"]

        stdout: StdioCollector {
            onStreamFinished: {
                try {
                    const s = JSON.parse(text);
                    root.written = s.written;
                    root.overdue = s.overdue;
                    root.streak = s.streak;
                    root.weekday = s.weekday;
                    root.loaded = true;
                } catch (e) {
                    root.loaded = false;
                }
            }
        }
    }
}
