import QtQuick
import qs.components

Flickable {
    id: root

    property bool doneFakeFlick

    maximumFlickVelocity: 3000

    // Our change: Hyprland scales touchpad scrolling down (touchpadScrollFactor) and Qt scrolls by the raw
    // pixel delta, so touchpad scrolling in the shell was much slower than the mouse wheel. Boost it here only.
    property real touchpadScrollMultiplier: 3

    WheelHandler {
        target: null
        acceptedDevices: PointerDevice.TouchPad
        onWheel: event => {
            const f = root.touchpadScrollMultiplier;
            const dy = event.pixelDelta.y !== 0 ? event.pixelDelta.y : event.angleDelta.y / 8;
            const dx = event.pixelDelta.x !== 0 ? event.pixelDelta.x : event.angleDelta.x / 8;
            root.cancelFlick();
            if (dy !== 0 && root.contentHeight > root.height)
                root.contentY = Math.max(root.originY, Math.min(root.originY + root.contentHeight - root.height, root.contentY - dy * f));
            if (dx !== 0 && root.contentWidth > root.width)
                root.contentX = Math.max(root.originX, Math.min(root.originX + root.contentWidth - root.width, root.contentX - dx * f));
        }
    }

    rebound: Transition {
        onRunningChanged: {
            if (!running && !root.doneFakeFlick) {
                root.doneFakeFlick = true;
                root.flick(1, 1);
                root.flick(-1, -1);
                Qt.callLater(() => root.cancelFlick());
            }
        }

        Anim {
            properties: "x,y"
        }
    }

    Timer {
        running: root.doneFakeFlick
        interval: 10
        onTriggered: root.doneFakeFlick = false
    }
}
