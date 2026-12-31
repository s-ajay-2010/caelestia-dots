pragma Singleton

import QtQuick
import Quickshell
import Quickshell.Services.Notifications
import Caelestia.Config

Singleton {
    id: root

    readonly property var weatherIcons: ({
            "0": "clear_day",
            "1": "clear_day",
            "2": "partly_cloudy_day",
            "3": "cloud",
            "45": "foggy",
            "48": "foggy",
            "51": "rainy",
            "53": "rainy",
            "55": "rainy",
            "56": "rainy",
            "57": "rainy",
            "61": "rainy",
            "63": "rainy",
            "65": "rainy",
            "66": "rainy",
            "67": "rainy",
            "71": "cloudy_snowing",
            "73": "cloudy_snowing",
            "75": "snowing_heavy",
            "77": "cloudy_snowing",
            "80": "rainy",
            "81": "rainy",
            "82": "rainy",
            "85": "cloudy_snowing",
            "86": "snowing_heavy",
            "95": "thunderstorm",
            "96": "thunderstorm",
            "99": "thunderstorm"
        })

    readonly property var categoryIcons: ({
            WebBrowser: "web",
            Printing: "print",
            Security: "security",
            Network: "chat",
            Archiving: "archive",
            Compression: "archive",
            Development: "code",
            IDE: "code",
            TextEditor: "edit_note",
            Audio: "music_note",
            Music: "music_note",
            Player: "music_note",
            Recorder: "mic",
            Game: "sports_esports",
            FileTools: "files",
            FileManager: "files",
            Filesystem: "files",
            FileTransfer: "files",
            Settings: "settings",
            DesktopSettings: "settings",
            HardwareSettings: "settings",
            TerminalEmulator: "terminal",
            ConsoleOnly: "terminal",
            Utility: "build",
            Monitor: "monitor_heart",
            Midi: "graphic_eq",
            Mixer: "graphic_eq",
            AudioVideoEditing: "video_settings",
            AudioVideo: "music_video",
            Video: "videocam",
            Building: "construction",
            Graphics: "photo_library",
            "2DGraphics": "photo_library",
            RasterGraphics: "photo_library",
            TV: "tv",
            System: "host",
            Office: "content_paste"
        })

    // qmlformat off
    readonly property list<string> networkIcons: [
        "signal_wifi_0_bar",
        "network_wifi_1_bar",
        "network_wifi_2_bar",
        "network_wifi_3_bar",
        "network_wifi"
    ]

    readonly property var bluetoothIconRules: [
        [["headset", "headphones"], "headphones"],
        [["audio"], "speaker"],
        [["phone"], "smartphone"],
        [["mouse"], "mouse"],
        [["keyboard"], "keyboard"]
    ]

    readonly property var notifIconRules: [
        [["reboot"], "restart_alt"],
        [["recording"], "screen_record"],
        [["battery"], "power"],
        [["screenshot"], "screenshot_monitor"],
        [["welcome"], "waving_hand"],
        [["time", "a break"], "schedule"],
        [["installed"], "download"],
        [["update"], "update"],
        [["unable to"], "deployed_code_alert"],
        [["profile"], "person"],
        [["file"], "folder_copy"]
    ]
    // qmlformat on

    /**
     * Checks if a name matches an icon rule. See the IconRule type in the config module.
     */
    function matchIconRule(name: string, iconRule: var): bool {
        if (!iconRule.icon)
            return false;

        if (iconRule.regex) {
            const re = new RegExp(iconRule.regex, iconRule.flags ?? "");
            if (re.test(name))
                return true;
        } else if (iconRule.name === name) {
            return true;
        }

        return false;
    }

    function matchIconRuleList(name: string, rules: var): string {
        if (!rules)
            return "";

        for (const iconRule of rules.values)
            if (matchIconRule(name, iconRule))
                return iconRule.icon;

        return "";
    }

    function getAppIcon(name: string, fallback: string): string {
        const icon = DesktopEntries.heuristicLookup(name)?.icon;
        if (fallback !== "undefined")
            return Quickshell.iconPath(icon, fallback);
        return Quickshell.iconPath(icon);
    }

    function getAppCategoryIcon(name: string, fallback: string): string {
        const match = matchIconRuleList(name, GlobalConfig.bar.workspaces.windowIcons);
        if (match)
            return match;

        const categories = DesktopEntries.heuristicLookup(name)?.categories;
        if (categories)
            for (const [key, value] of Object.entries(categoryIcons))
                if (categories.includes(key))
                    return value;

        return fallback;
    }

    /**
     * Accepts a list of tables containing matching rules (strings) and their corresponding results.
     * If any of the strings are found in the text, returns the result associated with them. Otherwise returns the fallback.
     */
    function matchIcon(text: string, rules: var, fallback: string): string {
        for (const [needles, result] of rules)
            if (needles.some(n => text.includes(n)))
                return result;

        return fallback;
    }

    function getNetworkIcon(strength: int, isSecure = false): string {
        const level = Math.max(0, Math.min(4, Math.floor(strength / 20)));
        const icon = networkIcons[level];

        return isSecure && level > 0 ? `${icon}_locked` : icon;
    }

    function getBluetoothIcon(icon: string): string {
        return matchIcon(icon, bluetoothIconRules, "bluetooth");
    }

    function getWeatherIcon(code: string): string {
        return weatherIcons[code] ?? "air";
    }

    /**
     * Resolves a notification's app icon to an image source. Handles file paths/URLs as well as theme icon names,
     * falling back to the icon of the sending app's desktop entry. Returns an empty string if nothing is found.
     */
    function getNotifAppIcon(appIcon: string, desktopEntry: string, appName: string): string {
        if (appIcon.startsWith("file://") || appIcon.startsWith("image://"))
            return appIcon;
        if (appIcon.startsWith("/"))
            return `file://${appIcon}`;

        const themed = appIcon ? Quickshell.iconPath(appIcon, true) : "";
        if (themed)
            return themed;

        // Desktop entries load asynchronously, so depend on the list to re-evaluate once they are available
        const apps = DesktopEntries.applications.values;

        for (const name of [desktopEntry, appName]) {
            if (!name)
                continue;
            const entry = DesktopEntries.heuristicLookup(name) ?? apps.find(a => a.name.toLowerCase() === name.toLowerCase());
            const icon = entry?.icon;
            if (!icon)
                continue;
            const path = icon.startsWith("/") ? `file://${icon}` : Quickshell.iconPath(icon, true);
            if (path)
                return path;
        }

        return "";
    }

    // How much of a notification's circle each app logo should take up, by image source
    property var logoFits: ({})

    /**
     * Whether an image source is an app's own logo, as opposed to a generic theme icon (e.g. "battery").
     */
    function isAppLogo(source: string): bool {
        if (source.startsWith("file://"))
            return true;
        const prefix = "image://icon/";
        if (!source.startsWith(prefix))
            return false;
        const name = source.slice(prefix.length);
        return DesktopEntries.applications.values.some(a => a.icon === name);
    }

    /**
     * Works out how large a logo should be drawn in a circle from its pixels (RGBA, size x size) and stores it in logoFits.
     */
    function setLogoFit(source: string, pixels: var, size: int): void {
        const mid = (size - 1) / 2;
        let left = size, right = -1, top = size, bottom = -1, outer = 0;
        for (let y = 0; y < size; y++) {
            for (let x = 0; x < size; x++) {
                if (pixels[(y * size + x) * 4 + 3] < 128)
                    continue;
                left = Math.min(left, x);
                right = Math.max(right, x);
                top = Math.min(top, y);
                bottom = Math.max(bottom, y);
                outer = Math.max(outer, Math.hypot(x - mid, y - mid));
            }
        }

        let fit = 0.6;
        if (right >= 0) {
            // Largest centred circle that stays within the logo's bounds
            const inner = Math.min(mid - left, right - mid, mid - top, bottom - mid);
            let total = 0, solid = 0;
            for (let y = 0; y < size; y++) {
                for (let x = 0; x < size; x++) {
                    if (Math.hypot(x - mid, y - mid) > inner)
                        continue;
                    total++;
                    if (pixels[(y * size + x) * 4 + 3] >= 200)
                        solid++;
                }
            }

            if (inner > size / 4 && solid / total > 0.97)
                fit = size / 2 / inner * 1.04; // Slight overscan to hide antialiased edges
            else
                fit = Math.max(0.6, Math.min(1, size / 2 / (outer + 1) * 0.88));
        }

        logoFits = Object.assign({}, logoFits, {
            [source]: fit
        });
    }

    function getNotifIcon(summary: string, urgency: int): string {
        const fallback = urgency === NotificationUrgency.Critical ? "priority_high" : "chat";
        return matchIcon(summary.toLowerCase(), notifIconRules, fallback);
    }

    function getVolumeIcon(volume: real, isMuted: bool): string {
        if (isMuted)
            return "no_sound";
        if (volume >= 0.5)
            return "volume_up";
        if (volume > 0)
            return "volume_down";
        return "volume_mute";
    }

    function getMicVolumeIcon(volume: real, isMuted: bool): string {
        return !isMuted && volume > 0 ? "mic" : "mic_off";
    }

    function getTrayIcon(id: string, icon: string): string {
        for (const sub of GlobalConfig.bar.tray.iconSubs.values)
            if (sub.id === id)
                return sub.image ? Qt.resolvedUrl(sub.image) : Quickshell.iconPath(sub.icon);

        if (icon.includes("?path=")) {
            const [name, path] = icon.split("?path=");
            const file = name.slice(name.lastIndexOf("/") + 1);
            const themed = Quickshell.iconPath(file, true);
            icon = themed ? themed : Qt.resolvedUrl(`${path}/${file}`);
        }
        return icon;
    }

    function getBatteryIcon(percentage: real, charging = false): string {
        if (percentage === 1)
            return charging ? "battery_charging_full" : "battery_full";
        let level = Math.floor(percentage * 7);
        if (charging && (level === 4 || level === 1))
            level--;
        return charging ? `battery_charging_${(level + 3) * 10}` : `battery_${level}_bar`;
    }
}
