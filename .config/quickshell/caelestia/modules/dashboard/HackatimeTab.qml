pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Quickshell
import Caelestia.Config
import Caelestia.Scheme
import qs.components
import qs.components.controls
import qs.services

Item {
    id: root

    readonly property real totalSeconds: Hackatime.totalSeconds
    readonly property var projects: Hackatime.projects
    readonly property string error: Hackatime.error
    readonly property bool loaded: Hackatime.loaded
    readonly property date lastUpdate: Hackatime.lastUpdate

    readonly property real goalSeconds: Hackatime.goalSeconds
    readonly property real progress: Hackatime.progress
    readonly property real maxProject: projects.length > 0 ? projects[0].total_seconds : 1

    function fmt(sec: real): string {
        return Hackatime.fmt(sec);
    }

    function setGoal(h: int): void {
        Hackatime.setGoal(h);
    }

    implicitWidth: 840
    implicitHeight: layout.implicitHeight

    Component.onCompleted: Hackatime.refresh()

    ColumnLayout {
        id: layout

        anchors.left: parent.left
        anchors.right: parent.right
        spacing: Tokens.spacing.medium

        // Header
        RowLayout {
            Layout.leftMargin: Tokens.padding.large
            Layout.rightMargin: Tokens.padding.large
            Layout.fillWidth: true

            Column {
                spacing: Tokens.spacing.extraSmall

                StyledText {
                    text: "Hackatime"
                    font: Tokens.font.body.builders.large.size(28).weight(Font.DemiBold).build()
                    color: Colours.palette.onSurface
                }

                StyledText {
                    text: root.error || `today · ${RegionPrefs.formatTime(root.lastUpdate)}`
                    font: Tokens.font.body.small
                    color: root.error ? Colours.palette.error : Colours.palette.onSurfaceVariant
                }
            }

            Item {
                Layout.fillWidth: true
            }

            Item {
                implicitWidth: 96
                implicitHeight: 96

                CircularProgress {
                    anchors.fill: parent
                    implicitSize: 96
                    strokeWidth: Tokens.padding.small
                    value: root.progress
                    fgColour: Colours.palette.primary
                }

                StyledText {
                    anchors.centerIn: parent
                    text: `${Math.round(root.progress * 100)}%`
                    font: Tokens.font.body.builders.large.size(20).weight(Font.Medium).build()
                    color: Colours.palette.onSurface
                }
            }
        }

        // Main card
        StyledRect {
            Layout.fillWidth: true
            implicitHeight: card.implicitHeight + Tokens.padding.large * 2
            radius: Tokens.rounding.large
            color: Colours.tPalette.surfaceContainer

            ColumnLayout {
                id: card

                anchors.fill: parent
                anchors.margins: Tokens.padding.large
                spacing: Tokens.spacing.medium

                RowLayout {
                    Layout.fillWidth: true

                    Column {
                        StyledText {
                            text: root.loaded ? root.fmt(root.totalSeconds) : "--"
                            font: Tokens.font.body.builders.large.size(48).weight(Font.Medium).build()
                            color: Colours.palette.onSurface
                        }
                        StyledText {
                            text: "coded today"
                            font: Tokens.font.body.small
                            color: Colours.palette.onSurfaceVariant
                        }
                    }

                    Item {
                        Layout.fillWidth: true
                    }

                    Stat {
                        value: root.totalSeconds >= root.goalSeconds ? "done!" : root.fmt(root.goalSeconds - root.totalSeconds)
                        label: root.totalSeconds >= root.goalSeconds ? "goal reached" : "left today"
                    }

                    Stat {
                        Layout.leftMargin: Tokens.spacing.large
                        value: root.projects.length > 0 ? root.projects[0].name : "--"
                        label: "top project"
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Tokens.spacing.medium

                    StyledText {
                        text: "daily goal"
                        font: Tokens.font.body.small
                        color: Colours.palette.onSurfaceVariant
                    }

                    Pill {
                        text: "−"
                        onClicked: root.setGoal(Hackatime.goalHours - 1)
                    }

                    StyledText {
                        text: `${Hackatime.goalHours}h`
                        font: Tokens.font.body.builders.medium.weight(Font.DemiBold).build()
                        color: Colours.palette.onSurface
                    }

                    Pill {
                        text: "+"
                        onClicked: root.setGoal(Hackatime.goalHours + 1)
                    }

                    Item {
                        Layout.fillWidth: true
                    }

                    Repeater {
                        model: [2, 4, 6, 8]

                        Pill {
                            required property int modelData

                            text: `${modelData}h`
                            active: Hackatime.goalHours === modelData
                            onClicked: root.setGoal(modelData)
                        }
                    }
                }
            }
        }

        // Projects
        Repeater {
            model: root.projects.slice(0, 5)

            StyledRect {
                id: proj

                required property var modelData

                Layout.fillWidth: true
                implicitHeight: 40
                radius: Tokens.rounding.medium
                color: projArea.containsMouse ? Colours.tPalette.surfaceContainerHigh : Colours.tPalette.surfaceContainer

                MouseArea {
                    id: projArea

                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        // Switch to an open tab for this project (Dashboard Tab Focus extension) or open one
                        const url = "https://hackatime.hackclub.com/my/projects/" + encodeURIComponent(proj.modelData.name);
                        Quickshell.execDetached(["sh", "-c", "PATH=\"$HOME/.local/bin:$PATH\" brave-open \"$1\"", "sh", url]);
                        Quickshell.execDetached(["caelestia", "shell", "ipc", "drawers", "toggle", "dashboard"]);
                    }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Tokens.padding.large
                    anchors.rightMargin: Tokens.padding.large
                    spacing: Tokens.spacing.large

                    StyledText {
                        Layout.preferredWidth: 180
                        text: proj.modelData.name
                        elide: Text.ElideRight
                        font: Tokens.font.body.small
                        color: Colours.palette.onSurface
                    }

                    Item {
                        Layout.fillWidth: true
                        implicitHeight: 6

                        StyledRect {
                            anchors.fill: parent
                            radius: Tokens.rounding.full
                            color: Colours.palette.secondaryContainer
                        }

                        StyledRect {
                            height: parent.height
                            width: parent.width * Math.max(0.02, proj.modelData.total_seconds / root.maxProject)
                            radius: Tokens.rounding.full
                            color: Colours.palette.primary
                        }
                    }

                    StyledText {
                        Layout.preferredWidth: 50
                        horizontalAlignment: Text.AlignRight
                        text: `${(proj.modelData.total_seconds / 3600).toFixed(1)}h`
                        font: Tokens.font.body.small
                        color: Colours.palette.onSurfaceVariant
                    }
                }
            }
        }
    }

    component Stat: Column {
        property string value
        property string label

        StyledText {
            text: parent.value
            font: Tokens.font.body.builders.medium.weight(Font.DemiBold).build()
            color: Colours.palette.onSurface
        }
        StyledText {
            text: parent.label
            font: Tokens.font.body.small
            color: Colours.palette.onSurfaceVariant
        }
    }

    component Pill: StyledRect {
        id: pill

        property string text
        property bool active: false

        signal clicked

        implicitWidth: Math.max(36, pillText.implicitWidth + Tokens.padding.medium * 2)
        implicitHeight: 32
        radius: Tokens.rounding.full
        color: active ? Colours.palette.secondaryContainer : "transparent"

        StyledText {
            id: pillText

            anchors.centerIn: parent
            text: pill.text
            font: Tokens.font.body.small
            color: Colours.palette.onSurface
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: pill.clicked()
        }
    }
}
