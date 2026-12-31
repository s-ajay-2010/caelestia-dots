import QtQuick
import QtQuick.Window
import Quickshell
import Caelestia.Config
import Caelestia.Scheme

/// The blurred wallpaper below a window, in the place where it is on the screen
Item {
    id: root

    required property ShellScreen screen
    property alias color: tint.color

    anchors.fill: parent
    clip: true

    Image {
        x: (root.screen?.x ?? 0) - (root.Window.window?.x ?? 0)
        y: (root.screen?.y ?? 0) - (root.Window.window?.y ?? 0)
        width: root.screen?.width ?? 0
        height: root.screen?.height ?? 0
        visible: Tokens.transparency.enabled && Tokens.transparency.blurEnabled
        source: width > 1 && Wallpapers.current ? `image://blur/${width}x${height}/${encodeURI(Wallpapers.current).replace(/[?#]/g, encodeURIComponent)}` : ""
        retainWhileLoading: true
    }

    Rectangle {
        id: tint

        anchors.fill: parent
    }
}
