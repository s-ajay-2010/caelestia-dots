pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Quickshell
import Caelestia.Config
import Caelestia.Scheme
import qs.components
import qs.services

// Compact Reviews summary for the Dashboard tab: total waiting + a scrollable list of visible YSWSes.
Item {
    id: root

    signal clicked

    anchors.fill: parent
    clip: true

    Component.onCompleted: if (YswsReviews.rows.length === 0)
        YswsReviews.refresh()

    RowLayout {
        anchors.fill: parent
        anchors.margins: Tokens.padding.large
        anchors.leftMargin: Tokens.padding.extraLarge
        spacing: Tokens.spacing.large

        Column {
            Layout.alignment: Qt.AlignVCenter
            spacing: 0

            StyledText {
                text: YswsReviews.total
                font: Tokens.font.headline.builders.medium.width(110).weight(Font.DemiBold).build()
                color: Colours.palette.primary
            }

            StyledText {
                text: "reviews waiting"
                font: Tokens.font.body.small
                color: Colours.palette.onSurfaceVariant
            }
        }

        // Every visible YSWS, busiest first; scroll with the mouse wheel
        ListView {
            id: list

            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            interactive: false
            spacing: 2
            boundsBehavior: Flickable.StopAtBounds

            model: YswsReviews.visibleRows

            delegate: StyledRect {
                id: line

                required property var modelData
                readonly property bool errored: !!modelData.error || modelData.pending < 0
                readonly property bool expired: modelData.error === "not signed in"
                // Two sites can have a program of the same name
                readonly property bool sameName: YswsReviews.visibleRows.some(r => r.program === modelData.program && r.site !== modelData.site)

                width: ListView.view.width
                implicitHeight: row.implicitHeight + (errored ? 4 : 0)
                radius: Tokens.rounding.small
                // Same frosted look as the expired cards on the Reviews tab
                color: errored ? Qt.alpha(Colours.palette.onSurface, 0.04) : "transparent"
                border.width: errored ? 1 : 0
                border.color: Qt.alpha(Colours.palette.onSurface, 0.08)

                RowLayout {
                    id: row

                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: line.errored ? 6 : 0
                    anchors.rightMargin: line.errored ? 6 : 0
                    spacing: Tokens.spacing.small

                    MaterialIcon {
                        visible: line.errored
                        text: line.expired ? "lock_clock" : "error"
                        fontStyle: Tokens.font.icon.small
                        color: line.expired ? Colours.palette.primary : Colours.palette.error
                    }

                    StyledText {
                        Layout.fillWidth: true
                        text: line.sameName ? `${line.modelData.program} · ${line.modelData.site}` : line.modelData.program
                        elide: Text.ElideRight
                        font: Tokens.font.body.small
                        color: Colours.palette.onSurfaceVariant
                    }

                    StyledText {
                        text: line.errored ? (line.expired ? "Sign in" : "Error") : line.modelData.pending === 0 ? "✓" : line.modelData.pending
                        font: line.errored ? Tokens.font.label.small : Tokens.font.body.builders.small.weight(Font.DemiBold).build()
                        color: line.errored ? (line.expired ? Colours.palette.primary : Colours.palette.error) : line.modelData.pending === 0 ? Colours.palette.tertiary : Colours.palette.secondary
                    }
                }
            }

            // Fade hint at the bottom while there's more to scroll
            StyledRect {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 14
                visible: !list.atYEnd
                gradient: Gradient {
                    GradientStop { position: 0; color: "transparent" }
                    GradientStop { position: 1; color: Colours.tPalette.surfaceContainer }
                }
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: mouse => {
            // An expired/errored row opens that site to sign in; anywhere else opens the Reviews tab
            const p = mapToItem(list.contentItem, mouse.x, mouse.y);
            const item = list.itemAt(p.x, p.y);
            if (item && item.errored) {
                Quickshell.execDetached(["sh", "-c", "PATH=\"$HOME/.local/bin:$PATH\" brave-open \"$1\"", "sh", item.modelData.url]);
                Quickshell.execDetached(["caelestia", "shell", "ipc", "drawers", "toggle", "dashboard"]);
            } else {
                root.clicked();
            }
        }
        onWheel: wheel => {
            const max = Math.max(0, list.contentHeight - list.height);
            list.contentY = Math.max(0, Math.min(max, list.contentY - wheel.angleDelta.y / 2));
        }
    }
}
