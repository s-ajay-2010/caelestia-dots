import QtQuick
import Caelestia.Config
import Caelestia.Scheme
import qs.components
import qs.services

// Compact Daily Tracker card for the Dashboard tab: the day that still needs writing,
// or the streak once it's written. Click to open the check-in.
Item {
    id: root

    signal clicked

    readonly property color accent: DailyTracker.overdue ? Colours.palette.error : Colours.palette.primary

    anchors.fill: parent

    // The card only exists while the dashboard is open, so this is all the polling there is
    Component.onCompleted: DailyTracker.refresh()

    Timer {
        interval: 15000
        running: true
        repeat: true
        onTriggered: DailyTracker.refresh()
    }

    Column {
        anchors.centerIn: parent
        spacing: Tokens.spacing.extraSmall

        MaterialIcon {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: !DailyTracker.written
            text: DailyTracker.overdue ? "edit_calendar" : "edit_note"
            color: root.accent
            fontStyle: Tokens.font.icon.extraLarge
        }

        StyledText {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: DailyTracker.written
            text: DailyTracker.streak
            color: root.accent
            font: Tokens.font.headline.builders.medium.width(110).weight(Font.DemiBold).build()
        }

        StyledText {
            anchors.horizontalCenter: parent.horizontalCenter
            text: {
                if (!DailyTracker.loaded)
                    return "Tracker";
                if (DailyTracker.written)
                    return "day streak";
                return `Write ${DailyTracker.weekday}`;
            }
            color: DailyTracker.overdue ? root.accent : Colours.palette.onSurfaceVariant
            font: Tokens.font.body.small
        }
    }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
