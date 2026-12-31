pragma Singleton

import QtQuick
import Quickshell
import Quickshell.Io

// Google Calendar events + Google Tasks for the dashboard calendar.
// Data: ~/.cache/gcal.json, written by ~/.local/bin/gcal (OAuth token kept outside the shell).
Singleton {
    id: root

    property var days: ({})
    property string error: ""
    property string updated: ""
    property bool syncing: false

    function key(date: date): string {
        return Qt.formatDate(date, "yyyy-MM-dd");
    }

    function itemsFor(date: date): var {
        return days[key(date)] ?? [];
    }

    function hasItems(date: date): bool {
        return (days[key(date)] ?? []).length > 0;
    }

    function run(args: var): void {
        syncing = true;
        Quickshell.execDetached(["sh", "-c", "PATH=\"$HOME/.local/bin:$PATH\" gcal \"$@\" >/dev/null 2>&1", "sh"].concat(args));
    }

    function sync(): void {
        run(["sync"]);
    }

    // start/end are "HH:MM" strings; empty start = all-day
    function addEvent(date: date, title: string, start: string, end: string): void {
        run(start ? ["add-event", key(date), title, start, end || ""] : ["add-event", key(date), title]);
    }

    function addTask(date: date, title: string): void {
        run(["add-task", key(date), title]);
    }

    // Removes the item from view straight away, then deletes it on Google and resyncs
    function remove(item: var): void {
        // Multi-day events sit on several days, so drop it from all of them
        const d = {};
        for (const k of Object.keys(days))
            d[k] = days[k].filter(i => i.id !== item.id);
        days = d;
        if (item.kind === "task")
            run(["delete-task", item.listId, item.id]);
        else
            run(["delete-event", item.calId, item.id]);
    }

    Component.onCompleted: sync()

    Timer {
        interval: 300000
        running: true
        repeat: true
        onTriggered: root.sync()
    }

    FileView {
        path: `${Quickshell.env("HOME")}/.cache/gcal.json`
        watchChanges: true
        onFileChanged: reload()
        onLoaded: {
            try {
                const d = JSON.parse(text());
                root.days = d.days ?? {};
                root.error = d.error ?? "";
                root.updated = d.updated ?? "";
            } catch (e) {}
            root.syncing = false;
        }
    }
}
