pragma Singleton

import QtQuick
import Quickshell
import Quickshell.Io

// Shared YSWS review data for the dashboard Reviews tab and its settings page.
// Data: ~/.cache/ysws-reviews.json, written by ~/.local/bin/ysws-reviews.
// Prefs: ~/.config/caelestia/ysws.json — visibility, and per-program notifications:
//   hidden: ["Site/Program", ...]              not shown on the Reviews tab
//   notify: {"Site/Program": true}              desktop notification when its count goes up
//   pollMinutes: {"Site/Program": 5}             how often that program's site is polled for it
//   lastSeen / lastPoll: internal bookkeeping, not shown in settings
Singleton {
    id: root

    property var rows: []
    property bool loading: false
    property date lastUpdate: new Date()

    readonly property alias hidden: prefs.hidden
    readonly property var visibleRows: rows.filter(r => !prefs.hidden.includes(r.key))
    readonly property int total: visibleRows.reduce((s, r) => s + (r.error ? 0 : Math.max(0, r.pending)), 0) // stale numbers from expired sessions are not counted

    readonly property int defaultPollMinutes: 5
    readonly property int minPollMinutes: 1
    readonly property int maxPollMinutes: 120

    function refresh(): void {
        loading = true;
        // Detached so the scrape survives the dashboard closing; results land in the cache file
        Quickshell.execDetached(["sh", "-c", "PATH=\"$HOME/.local/bin:$PATH\" ysws-reviews >/dev/null 2>&1"]);
    }

    function isShown(key: string): bool {
        return !prefs.hidden.includes(key);
    }

    function setShown(key: string, shown: bool): void {
        const h = prefs.hidden.filter(k => k !== key);
        if (!shown)
            h.push(key);
        prefs.hidden = h;
    }

    function notifyEnabled(key: string): bool {
        return prefs.notify[key] === true;
    }

    function setNotifyEnabled(key: string, on: bool): void {
        const n = Object.assign({}, prefs.notify);
        if (on)
            n[key] = true;
        else
            delete n[key];
        prefs.notify = n;

        if (on) {
            // Starting point so turning it on doesn't fire for a count that was already waiting
            const row = rows.find(r => r.key === key);
            const seen = Object.assign({}, prefs.lastSeen);
            seen[key] = row && !row.error ? row.pending : 0;
            prefs.lastSeen = seen;

            const lp = Object.assign({}, prefs.lastPoll);
            lp[key] = 0; // poll this program's site on the next check
            prefs.lastPoll = lp;
        }
    }

    function pollMinutesFor(key: string): int {
        return prefs.pollMinutes[key] ?? defaultPollMinutes;
    }

    function setPollMinutes(key: string, minutes: int): void {
        const m = Object.assign({}, prefs.pollMinutes);
        m[key] = Math.max(minPollMinutes, Math.min(maxPollMinutes, minutes));
        prefs.pollMinutes = m;
    }

    // Poll each notify-enabled program's site once its own interval is due. Several programs can
    // share one site (e.g. Ari); polling it once covers all of them, each on whichever of their
    // intervals is soonest, without the scraper re-fetching everything on the dashboard's own cadence.
    function checkNotifyPolls(): void {
        const now = Date.now();
        const dueSites = new Set();
        for (const r of rows) {
            if (!notifyEnabled(r.key))
                continue;
            const due = (prefs.lastPoll[r.key] ?? 0) + pollMinutesFor(r.key) * 60000;
            if (now >= due)
                dueSites.add(r.site);
        }
        if (dueSites.size === 0)
            return;

        const lp = Object.assign({}, prefs.lastPoll);
        for (const r of rows) {
            if (dueSites.has(r.site) && notifyEnabled(r.key))
                lp[r.key] = now;
        }
        prefs.lastPoll = lp;

        for (const site of dueSites)
            Quickshell.execDetached(["sh", "-c", "PATH=\"$HOME/.local/bin:$PATH\" ysws-reviews site \"$1\" >/dev/null 2>&1", "sh", site]);
    }

    // Compares freshly loaded rows against what we last saw for notify-enabled programs, and
    // sends a desktop notification for each one whose count went up (a new ship, in most cases).
    function checkForNewItems(newRows: var): void {
        const seen = Object.assign({}, prefs.lastSeen);
        let changed = false;
        for (const r of newRows) {
            if (!notifyEnabled(r.key) || r.error)
                continue;
            const prev = seen[r.key];
            if (prev !== undefined && r.pending > prev) {
                const label = r.program === r.site ? r.site : `${r.site} · ${r.program}`;
                Quickshell.execDetached(["notify-send", "-a", "Caelestia", "-i", "dialog-information", "-u", "normal",
                    `${label}: new ship waiting`, `${prev} → ${r.pending} pending review`]);
            }
            if (prev !== r.pending) {
                seen[r.key] = r.pending;
                changed = true;
            }
        }
        if (changed)
            prefs.lastSeen = seen;
    }

    function load(text: string): void {
        try {
            const r = JSON.parse(text);
            checkForNewItems(r);
            r.sort((a, b) => b.pending - a.pending);
            rows = r;
            lastUpdate = new Date();
            loading = false;
        } catch (e) {}
    }

    Timer {
        // Checks which notify-enabled sites are due for their own poll; cheap no-op most ticks
        interval: 15000
        running: true
        repeat: true
        onTriggered: root.checkNotifyPolls()
    }

    FileView {
        path: `${Quickshell.env("HOME")}/.cache/ysws-reviews.json`
        watchChanges: true
        onFileChanged: reload()
        onLoaded: root.load(text())
    }

    FileView {
        path: `${Quickshell.env("HOME")}/.config/caelestia/ysws.json`
        watchChanges: true
        onFileChanged: reload()
        onAdapterUpdated: writeAdapter()
        onLoadFailed: err => {
            if (err === FileViewError.FileNotFound)
                writeAdapter();
        }

        JsonAdapter {
            id: prefs

            property list<string> hidden: []
            property var notify: ({})
            property var pollMinutes: ({})
            property var lastSeen: ({})
            property var lastPoll: ({})
        }
    }
}
