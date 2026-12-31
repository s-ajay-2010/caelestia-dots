import QtQuick
import QtQuick.Effects
import Quickshell
import Quickshell.Wayland
import Caelestia.Config
import Caelestia.Scheme
import qs.components
import qs.services
import qs.modules.lock

ShellRoot {
    id: root
    settings.watchFiles: false
    FontLoader { source: Quickshell.shellPath("assets/google-sans-flex/GoogleSansFlex-VariableFont_GRAD,ROND,opsz,slnt,wdth,wght.ttf") }
    Component.onCompleted: { Notifs; Weather.reload(); }
    Pam { id: pamStub }
    Timer { interval: 220; repeat: true; running: gate.done && pamStub.buffer.length < 9; onTriggered: pamStub.buffer += "x" }
    Timer { id: gate; property bool done; interval: 7000; running: true; onTriggered: done = true }
    PanelWindow {
        id: win
        screen: Quickshell.screens.find(s => s.name === "eDP-1")
        anchors { top: true; bottom: true; left: true; right: true }
        exclusionMode: ExclusionMode.Ignore
        WlrLayershell.layer: WlrLayer.Overlay
        WlrLayershell.namespace: "lock-preview"
        WlrLayershell.keyboardFocus: WlrKeyboardFocus.None
        color: "black"
        contentItem.Config.screen: screen.name
        contentItem.Tokens.screen: screen.name
        Image {
            anchors.fill: parent
            source: "file://$PREVIEW/good/01-desktop.png"
            layer.enabled: true
            layer.effect: MultiEffect { autoPaddingEnabled: false; blurEnabled: true; blur: 1; blurMax: 64; blurMultiplier: 1 }
        }
        Item {
            id: box
            readonly property real h: win.screen.height * Tokens.sizes.lock.heightMult
            readonly property real w: h * Tokens.sizes.lock.ratio
            anchors.centerIn: parent
            width: w; height: h
            StyledRect {
                anchors.fill: parent
                color: Colours.palette.surface
                radius: Tokens.rounding.extraLarge * 1.5
                opacity: Tokens.transparency.enabled ? Tokens.transparency.base : 1
                layer.enabled: true
                layer.effect: MultiEffect { shadowEnabled: true; blurMax: 15; shadowColor: Qt.alpha("black", 0.7) }
            }
            Content {
                anchors.centerIn: parent
                width: box.w - Tokens.padding.extraLargeIncreased
                height: box.h - Tokens.padding.extraLargeIncreased
                lock: QtObject { readonly property var screen: win.screen; readonly property var pam: pamStub; property bool unlocking: false }
            }
        }
    }
}
