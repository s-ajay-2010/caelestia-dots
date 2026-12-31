pragma Singleton

import QtQuick
import Quickshell
import Quickshell.Io

// On/off switches for everything added on top of stock caelestia, shown on the settings
// Plugins page. Switching one off brings back the stock behaviour.
// Saved in ~/.config/caelestia/plugins.json.
//
// To add one: a property in the adapter, an entry in `sections`, and a check on Tweaks.cfg.<key>.
Singleton {
    id: root

    readonly property alias cfg: adapter

    readonly property bool reviews: cfg.reviewsTab || cfg.reviewsCard

    readonly property var sections: [
        {
            title: "Dashboard tabs",
            items: [
                {
                    key: "hackatimeTab",
                    name: "Hackatime tab",
                    desc: "Coding time today, projects and daily goal"
                },
                {
                    key: "reviewsTab",
                    name: "Reviews tab",
                    desc: "YSWS review queues"
                }
            ]
        },
        {
            title: "Dashboard cards",
            items: [
                {
                    key: "hackatimeCard",
                    name: "Hackatime card",
                    desc: "Off shows the weather card instead"
                },
                {
                    key: "reviewsCard",
                    name: "Reviews card",
                    desc: "Off shows your profile card instead"
                },
                {
                    key: "trackerCard",
                    name: "Daily Tracker card",
                    desc: "Streak, or the day you still have to write, above the clock"
                },
                {
                    key: "wideCalendar",
                    name: "Wide calendar",
                    desc: "Off shows the CPU, memory and storage bars beside it"
                }
            ]
        },
        {
            title: "Calendar",
            items: [
                {
                    key: "calendarDots",
                    name: "Event dots",
                    desc: "Mark days that have Google Calendar events or tasks"
                },
                {
                    key: "calendarDayView",
                    name: "Day view",
                    desc: "Click a day to see, add and remove events and tasks"
                }
            ]
        },
        {
            title: "Panels and settings",
            items: [
                {
                    key: "singleRightPanel",
                    name: "One right-edge panel at a time",
                    desc: "Hide volume and brightness while the power menu is open"
                },
                {
                    key: "reloadButton",
                    name: "Restart shell button",
                    desc: "Extra button in the quick toggles"
                },
                {
                    key: "updatesPage",
                    name: "Updates page",
                    desc: "Package updates in settings"
                },
                {
                    key: "uninstallApps",
                    name: "Uninstall apps",
                    desc: "Uninstall button on each app's page in Apps"
                }
            ]
        }
    ]

    function set(key: string, on: bool): void {
        adapter[key] = on;
    }

    FileView {
        path: `${Quickshell.env("HOME")}/.config/caelestia/plugins.json`
        blockLoading: true // Known before the first frame, so nothing flashes in and out
        watchChanges: true
        onFileChanged: reload()
        printErrors: false
        // Once per burst of changes: finishing a write re-applies what it wrote, so an older
        // write would undo a newer change
        onAdapterUpdated: Qt.callLater(writeAdapter)
        onLoadFailed: err => {
            if (err === FileViewError.FileNotFound)
                writeAdapter();
        }

        JsonAdapter {
            id: adapter

            property bool hackatimeTab: true
            property bool reviewsTab: true
            property bool hackatimeCard: true
            property bool reviewsCard: true
            property bool trackerCard: true
            property bool wideCalendar: true
            property bool calendarDots: true
            property bool calendarDayView: true
            property bool singleRightPanel: true
            property bool reloadButton: true
            property bool updatesPage: true
            property bool uninstallApps: true
        }
    }
}
