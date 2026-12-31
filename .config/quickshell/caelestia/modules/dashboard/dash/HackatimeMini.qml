import QtQuick
import Caelestia.Config
import Caelestia.Scheme
import qs.components
import qs.components.controls
import qs.services

// Compact Hackatime summary for the Dashboard tab: goal ring + time coded today.
Item {
    id: root

    signal clicked

    anchors.centerIn: parent

    implicitWidth: ring.implicitWidth + info.implicitWidth + info.anchors.leftMargin
    implicitHeight: Math.max(ring.implicitHeight, info.implicitHeight) + Tokens.padding.largeIncreased * 2

    Item {
        id: ring

        anchors.verticalCenter: parent.verticalCenter
        anchors.left: parent.left
        implicitWidth: 64
        implicitHeight: 64

        CircularProgress {
            anchors.fill: parent
            implicitSize: 64
            strokeWidth: Tokens.padding.small
            value: Hackatime.progress
            fgColour: Colours.palette.secondary
        }

        MaterialIcon {
            anchors.centerIn: parent
            text: Hackatime.progress >= 1 ? "task_alt" : "timer"
            color: Colours.palette.secondary
            fontStyle: Tokens.font.icon.large
        }
    }

    Column {
        id: info

        anchors.verticalCenter: parent.verticalCenter
        anchors.left: ring.right
        anchors.leftMargin: Tokens.spacing.largeIncreased
        spacing: Tokens.spacing.extraSmall

        StyledText {
            anchors.horizontalCenter: parent.horizontalCenter
            text: Hackatime.loaded ? Hackatime.fmt(Hackatime.totalSeconds) : "--"
            color: Colours.palette.primary
            font: Tokens.font.headline.builders.medium.width(110).weight(Font.DemiBold).build()
        }

        StyledText {
            anchors.horizontalCenter: parent.horizontalCenter
            text: Hackatime.error ? "Hackatime offline" : `${Math.round(Hackatime.progress * 100)}% of ${Hackatime.goalHours}h`
            font: Tokens.font.body.small
            color: Colours.palette.onSurfaceVariant
        }
    }

    MouseArea {
        anchors.fill: parent
        anchors.margins: -Tokens.padding.large
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
