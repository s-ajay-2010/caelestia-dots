pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import Quickshell
import Caelestia.Config
import Caelestia.Scheme
import qs.components
import qs.components.controls
import qs.services

// Pending YSWS reviews, one card per program, split into stages.
// Data and visibility come from the YswsReviews service; choose programs in Settings → Dashboard.
Item {
    id: root

    implicitWidth: 840
    implicitHeight: layout.implicitHeight

    Component.onCompleted: YswsReviews.refresh()

    Timer {
        interval: 300000
        running: root.visible
        repeat: true
        onTriggered: YswsReviews.refresh()
    }

    ColumnLayout {
        id: layout

        anchors.left: parent.left
        anchors.right: parent.right
        spacing: Tokens.spacing.medium

        RowLayout {
            Layout.leftMargin: Tokens.padding.large
            Layout.rightMargin: Tokens.padding.large
            Layout.fillWidth: true

            Column {
                spacing: Tokens.spacing.extraSmall

                StyledText {
                    text: "Reviews"
                    font: Tokens.font.body.builders.large.size(28).weight(Font.DemiBold).build()
                    color: Colours.palette.onSurface
                }

                StyledText {
                    text: YswsReviews.loading ? "refreshing…" : `YSWS queues · ${RegionPrefs.formatTime(YswsReviews.lastUpdate)}`
                    font: Tokens.font.body.small
                    color: Colours.palette.onSurfaceVariant
                }
            }

            Item {
                Layout.fillWidth: true
            }

            Column {
                StyledText {
                    anchors.right: parent.right
                    text: YswsReviews.total
                    font: Tokens.font.body.builders.large.size(48).weight(Font.Medium).build()
                    color: Colours.palette.primary
                }
                StyledText {
                    anchors.right: parent.right
                    text: "waiting in total"
                    font: Tokens.font.body.small
                    color: Colours.palette.onSurfaceVariant
                }
            }

            StyledRect {
                Layout.leftMargin: Tokens.spacing.large
                implicitWidth: 40
                implicitHeight: 40
                radius: Tokens.rounding.full
                color: refreshArea.containsMouse ? Colours.tPalette.surfaceContainerHigh : "transparent"

                MaterialIcon {
                    anchors.centerIn: parent
                    text: "refresh"
                    color: Colours.palette.onSurfaceVariant
                }

                MouseArea {
                    id: refreshArea

                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: YswsReviews.refresh()
                }
            }
        }

        StyledText {
            visible: YswsReviews.visibleRows.length === 0
            Layout.leftMargin: Tokens.padding.large
            text: YswsReviews.rows.length === 0 ? (YswsReviews.loading ? "Loading review queues…" : "No data") : "All YSWSes are hidden — turn some on in Settings → Dashboard"
            color: Colours.palette.onSurfaceVariant
        }

        // Cards scroll once there are more than fit
        Flickable {
            id: cardScroll

            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(grid.implicitHeight, 460)
            contentHeight: grid.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            flickableDirection: Flickable.VerticalFlick

        GridLayout {
            id: grid

            width: cardScroll.width
            columns: 3
            rowSpacing: Tokens.spacing.medium
            columnSpacing: Tokens.spacing.medium

            Repeater {
                model: YswsReviews.visibleRows

                StyledRect {
                    id: card

                    required property var modelData
                    readonly property bool errored: !!modelData.error
                    readonly property bool expired: modelData.error === "not signed in"
                    // Errored with last-known numbers: show them blurred behind the prompt
                    readonly property bool stale: errored && modelData.stale === true
                    readonly property bool failed: errored && !stale
                    readonly property bool clear: modelData.pending === 0
                    readonly property color accent: failed ? Colours.palette.error : clear ? Colours.palette.tertiary : modelData.pending >= 50 ? Colours.palette.primary : Colours.palette.secondary
                    // Hide the program line when it just repeats the site (Terra, Shipmas, cont.d)
                    readonly property string subtitle: modelData.program === modelData.site ? "" : modelData.program

                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredWidth: 1
                    implicitHeight: cardCol.implicitHeight + Tokens.padding.large * 2
                    radius: Tokens.rounding.extraLarge
                    color: cardArea.containsMouse ? Colours.tPalette.surfaceContainerHigh : Colours.tPalette.surfaceContainer

                    MouseArea {
                        id: cardArea

                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            // Switch to an open tab (Dashboard Tab Focus extension) or open one, then close the dashboard
                            Quickshell.execDetached(["sh", "-c", "PATH=\"$HOME/.local/bin:$PATH\" brave-open \"$1\"", "sh", card.modelData.url]);
                            Quickshell.execDetached(["caelestia", "shell", "ipc", "drawers", "toggle", "dashboard"]);
                        }
                    }

                    ColumnLayout {
                        id: cardCol

                        anchors.fill: parent
                        anchors.margins: Tokens.padding.large
                        spacing: Tokens.spacing.medium
                        visible: !card.errored

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Tokens.spacing.medium

                            StyledRect {
                                implicitWidth: 40
                                implicitHeight: 40
                                radius: Tokens.rounding.full
                                color: Qt.alpha(card.accent, 0.15)

                                MaterialIcon {
                                    anchors.centerIn: parent
                                    text: card.failed ? "error" : card.clear ? "task_alt" : "rate_review"
                                    color: card.accent
                                    fontStyle: Tokens.font.icon.medium
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0

                                StyledText {
                                    Layout.fillWidth: true
                                    text: card.modelData.site
                                    elide: Text.ElideRight
                                    font: Tokens.font.title.medium
                                    color: card.accent
                                }

                                StyledText {
                                    Layout.fillWidth: true
                                    visible: card.subtitle !== ""
                                    text: card.subtitle
                                    elide: Text.ElideRight
                                    font: Tokens.font.body.small
                                    color: Colours.palette.onSurfaceVariant
                                }
                            }

                            StyledText {
                                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                text: card.failed ? "!" : card.modelData.pending
                                font: Tokens.font.body.builders.large.size(32).weight(Font.Medium).build()
                                color: Colours.palette.onSurface
                            }
                        }

                        StyledText {
                            visible: false
                            Layout.fillWidth: true
                            text: card.modelData.error ?? ""
                            elide: Text.ElideRight
                            font: Tokens.font.body.small
                            color: Colours.palette.error
                        }

                        // Stage breakdown: T1 / T2, 1st pass / Pool, New / Updates…
                        Flow {
                            Layout.fillWidth: true
                            visible: !card.failed
                            spacing: Tokens.spacing.small

                            Repeater {
                                model: card.modelData.stages ?? []

                                StyledRect {
                                    id: chip

                                    required property var modelData
                                    readonly property bool info: modelData.info === true
                                    readonly property bool active: !info && modelData.count > 0

                                    implicitWidth: chipRow.implicitWidth + Tokens.padding.medium * 2
                                    implicitHeight: 26
                                    radius: Tokens.rounding.full
                                    color: active ? Qt.alpha(card.accent, 0.18) : "transparent"
                                    border.width: active ? 0 : 1
                                    border.color: Qt.alpha(Colours.palette.outline, 0.4)

                                    Row {
                                        id: chipRow

                                        anchors.centerIn: parent
                                        spacing: Tokens.spacing.small

                                        StyledText {
                                            text: chip.modelData.name
                                            font: Tokens.font.body.small
                                            color: chip.info ? Colours.palette.outline : Colours.palette.onSurfaceVariant
                                        }

                                        StyledText {
                                            text: chip.modelData.count
                                            font: Tokens.font.body.builders.small.weight(Font.DemiBold).build()
                                            color: chip.active ? card.accent : chip.info ? Colours.palette.outline : Colours.palette.onSurfaceVariant
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Frosted pane in the same surface colour as the other cards: faint tint + thin edge
                    StyledRect {
                        anchors.fill: parent
                        visible: card.errored
                        radius: card.radius
                        color: Qt.alpha(Colours.palette.onSurface, 0.04)
                        border.width: 1
                        border.color: Qt.alpha(Colours.palette.onSurface, 0.08)
                    }

                    // Session expired / error prompt on top of the glass
                    ColumnLayout {
                        anchors.centerIn: parent
                        width: parent.width - Tokens.padding.large * 2
                        visible: card.errored
                        spacing: Tokens.spacing.small

                        RowLayout {
                            Layout.alignment: Qt.AlignHCenter
                            spacing: Tokens.spacing.small

                            MaterialIcon {
                                text: card.expired ? "lock_clock" : "error"
                                color: card.expired ? Colours.palette.primary : Colours.palette.error
                                fontStyle: Tokens.font.icon.medium
                            }

                            StyledText {
                                text: card.expired ? `${card.modelData.site} session expired` : `Couldn't load ${card.modelData.site}`
                                font: Tokens.font.body.builders.medium.weight(Font.DemiBold).build()
                                color: Colours.palette.onSurface
                            }
                        }

                        StyledRect {
                            Layout.alignment: Qt.AlignHCenter
                            implicitWidth: signRow.implicitWidth + Tokens.padding.large * 2
                            implicitHeight: 30
                            radius: Tokens.rounding.full
                            color: cardArea.containsMouse ? Colours.palette.primary : Colours.palette.primaryContainer

                            Row {
                                id: signRow

                                anchors.centerIn: parent
                                spacing: Tokens.spacing.small

                                MaterialIcon {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: card.expired ? "login" : "open_in_new"
                                    fontStyle: Tokens.font.icon.small
                                    color: cardArea.containsMouse ? Colours.palette.onPrimary : Colours.palette.onPrimaryContainer
                                }

                                StyledText {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: card.expired ? "Sign in again" : "Open site"
                                    font: Tokens.font.label.small
                                    color: cardArea.containsMouse ? Colours.palette.onPrimary : Colours.palette.onPrimaryContainer
                                }
                            }
                        }
                    }
                }
            }
        }
        }
    }
}
