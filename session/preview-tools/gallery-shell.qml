import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Wayland
import Caelestia
import Caelestia.Config
import Caelestia.Scheme
import qs.components
import qs.components.controls
import qs.components.filedialog
import qs.services
import qs.modules.drawers
import qs.modules.nexus
import qs.modules.lock as L

ShellRoot {
    id: root
    settings.watchFiles: false
    FontLoader { source: Quickshell.shellPath("assets/google-sans-flex/GoogleSansFlex-VariableFont_GRAD,ROND,opsz,slnt,wdth,wght.ttf") }
    readonly property var scr: Quickshell.screens.find(s => s.name === "PREV")
    property int page: -1
    property var subs: []
    property bool picker
    property bool lockOn
    L.Pam { id: pamStub }
    PanelWindow {
        id: bg
        screen: root.scr
        anchors { top: true; bottom: true; left: true; right: true }
        exclusionMode: ExclusionMode.Ignore
        WlrLayershell.layer: WlrLayer.Bottom
        WlrLayershell.namespace: "side-preview-bg"
        contentItem.Config.screen: screen.name
        contentItem.Tokens.screen: screen.name
        Image { anchors.fill: parent; fillMode: Image.PreserveAspectCrop; source: "file://$PREVIEW/wall.jpg" }
        Loader {
            id: nxL
            anchors.centerIn: parent
            active: root.page >= 0
            sourceComponent: Rectangle {
                color: Colours.palette.surface; radius: 15; clip: true
                implicitWidth: nx.implicitWidth; implicitHeight: nx.implicitHeight
                Nexus {
                    id: nx
                    anchors.fill: parent
                    nState.screen: root.scr
                    nState.isWindow: true
                    Component.onCompleted: { nState.currentPageIdx = root.page; subT.start(); }
                    Timer { id: subT; interval: 900; onTriggered: root.subs.forEach(s => nx.nState.openSubPage(s)) }
                }
            }
        }
        Loader {
            id: pickL
            anchors.centerIn: parent
            active: root.picker
            sourceComponent: StyledRect { color: Colours.palette.secondaryContainer; radius: 28; implicitWidth: cp.implicitWidth + 16; implicitHeight: cp.implicitHeight + 16
                ColourPicker { id: cp; anchors.centerIn: parent; colour: "#7fb3e6" } }
        }
    }
    PanelWindow {
        id: lockWin
        visible: root.lockOn
        screen: root.scr
        anchors { top: true; bottom: true; left: true; right: true }
        exclusionMode: ExclusionMode.Ignore
        color: "transparent"
        contentItem.Config.screen: screen.name
        contentItem.Tokens.screen: screen.name
        Loader {
            id: lockL
            anchors.centerIn: parent
            active: root.lockOn
            width: 1344; height: 756
            sourceComponent: Item { L.Content { anchors.centerIn: parent; width: 1344 - Tokens.padding.extraLargeIncreased; height: 756 - Tokens.padding.extraLargeIncreased
                lock: QtObject { readonly property var screen: lockWin.screen; readonly property var pam: pamStub; property bool unlocking: false } } }
        }
    }
    LazyLoader { active: true; Drawers {} }
    FileDialog { id: fd; title: "Select a file"; initialDir: "$PREVIEW/home/Documents".split("/") }
    IpcHandler {
        target: "prev"
        function tab(i: int): void { ShellState.forScreen(root.scr).dashboardTab = i }
        function expand(n: string): void { const w = it => { if (it.expanded === false && it.toString().startsWith("NotifGroupCard")) it.expanded = true; Array.from(it.children).forEach(w); }; w(ShellState.componentsFor(root.scr).panels[n]); }
        function sample(): void {
            Hackatime.totalSeconds = 9900; Hackatime.error = ""; Hackatime.loaded = true;
            Hackatime.projects = [["example-app", 4500], ["dotfiles", 2700], ["website", 1800], ["notes", 900]].map(p => ({ name: p[0], total_seconds: p[1], percent: p[1] / 99, text: "" }));
            YswsReviews.rows = [["Site A", "Program one", 12], ["Site A", "Program two", 5], ["Site B", "Site B", 3], ["Site C", "Program three", 0]].map(r => ({ key: r[0] + "/" + r[1], site: r[0], program: r[1], pending: r[2], url: "https://example.com", error: "" }));
        }
        function lock(on: bool): void { root.lockOn = on }
        function dump(n: string): string {
            const c = ShellState.componentsFor(root.scr), p = c.panels;
            const m = { bar: c.bar, nexus: nxL.item, lock: lockL.item, picker: pickL.item, files: fd.item?.contentItem ?? null };
            const it = m[n] ?? p[n];
            return it ? Dump.dump(it) : "none";
        }
        function drawer(n: string, on: bool): void { ShellState.forScreen(root.scr)[n] = on }
        function text(t: string): void { Preview.launcherText = t }
        function day(on: bool): void { Preview.dayOpen = on }
        function nexus(p: int, subs: string): void { root.page = -1; root.subs = subs ? subs.split(",").map(Number) : []; root.page = p }
        function picker(on: bool): void { root.picker = on }
        function pop(n: string, y: int): void { const p = ShellState.componentsFor(root.scr).panels.popouts; p.currentName = n; p.currentCenter = y; p.hasCurrent = n !== "" }
        function toasts(): void {
            Toaster.toast("Charger plugged in", "Battery is charging", "power", Toast.Info);
            Toaster.toast("VPN connected", "Connected to Example", "vpn_key", Toast.Success);
            Toaster.toast("Low battery", "You might want to plug in a charger", "battery_android_frame_2", Toast.Warning);
            Toaster.toast("VPN error", "Example: could not connect", "error", Toast.Error);
        }
        function files(on: bool): void { on ? fd.open() : fd.close() }
    }
}
