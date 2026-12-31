pragma Singleton

import QtQuick
import Quickshell
import Quickshell.Io
import Caelestia.I18n

// Regional options caelestia's own config has no setting for, plus the formatting that uses them.
// Set on Settings → Language & region, saved in ~/.config/caelestia/region.json.
Singleton {
    id: root

    readonly property alias cfg: adapter

    // 0 = Sunday, same as JS
    readonly property int firstDayOfWeek: adapter.firstDayOfWeek >= 0 ? adapter.firstDayOfWeek : Tr.locale.firstDayOfWeek % 7

    // Day and month in the chosen order; `stock` is what the caller used before there was a choice
    function formatDate(date: date, stock: string, dayFirst: string, monthFirst: string): string {
        const order = adapter.dateOrder;
        return Tr.formatDateTime(date, order === "dmy" ? dayFirst : order === "mdy" ? monthFirst : stock);
    }

    function formatTime(date: date): string {
        return Tr.formatDateTime(date, Units.twelveHourClock ? "h:mm A" : "hh:mm");
    }

    // For "HH:MM" strings, e.g. calendar events
    function formatHm(hm: string): string {
        const m = /^(\d{1,2}):(\d{2})$/.exec(hm ?? "");
        return m ? formatTime(new Date(2000, 0, 1, Number(m[1]), Number(m[2]))) : (hm ?? "");
    }

    function formatHour(hour: int): string {
        return Tr.formatDateTime(new Date(2000, 0, 1, hour), Units.twelveHourClock ? "h A" : "hh:00");
    }

    function formatWind(kmh: real): string {
        switch (adapter.windUnit) {
        case "mph":
            return Tr.tr("%1 mph").arg(Math.round(kmh / 1.609344 * 10) / 10);
        case "ms":
            return Tr.tr("%1 m/s").arg(Math.round(kmh / 3.6 * 10) / 10);
        case "kn":
            return Tr.tr("%1 kn").arg(Math.round(kmh / 1.852 * 10) / 10);
        default:
            return Tr.tr("%1 km/h").arg(kmh);
        }
    }

    FileView {
        path: `${Quickshell.env("HOME")}/.config/caelestia/region.json`
        blockLoading: true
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

            property int firstDayOfWeek: -1 // -1 = from the language
            property string dateOrder: "" // "", dmy or mdy
            property string windUnit: "kmh" // kmh, mph, ms or kn
        }
    }
}
