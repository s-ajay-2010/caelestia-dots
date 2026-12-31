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

// One day from Google Calendar: all-day items + tasks on top, then a scrollable hour timeline.
// Empty days show a blurred timeline with a "nothing planned" note and a big + button.
Item {
    id: root

    required property date date
    required property ScreenState screenState

    signal back

    readonly property var items: Gcal.itemsFor(date)
    readonly property var allDay: items.filter(i => i.allDay)
    readonly property var timed: items.filter(i => !i.allDay)
    readonly property bool empty: items.length === 0
    readonly property bool isToday: Gcal.key(date) === Gcal.key(new Date())
    readonly property int hourHeight: 34
    property bool adding: false
    property bool addTask: false

    function openAdd(): void {
        adding = true;
        screenState.dashboardTyping = true;
        titleField.text = "";
        startField.text = "";
        endField.text = "";
        Qt.callLater(() => titleField.forceActiveFocus());
    }

    function closeAdd(): void {
        adding = false;
        screenState.dashboardTyping = false;
    }

    function submit(): void {
        const title = titleField.text.trim();
        if (!title)
            return;
        if (root.addTask)
            Gcal.addTask(root.date, title);
        else
            Gcal.addEvent(root.date, title, startField.text.trim(), endField.text.trim());
        closeAdd();
    }

    // Start the timeline at the current hour (today) or the first event
    function scrollToStart(): void {
        const first = timed.length > 0 ? timed[0].startMin : (isToday ? new Date().getHours() * 60 : 8 * 60);
        timeline.contentY = Math.max(0, Math.min(timeline.contentHeight - timeline.height, first / 60 * hourHeight - hourHeight / 2));
    }

    onDateChanged: Qt.callLater(scrollToStart)
    Component.onCompleted: Qt.callLater(scrollToStart)
    Component.onDestruction: screenState.dashboardTyping = false

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Tokens.padding.large
        spacing: Tokens.spacing.small
        visible: opacity > 0
        opacity: root.adding ? 0 : 1

        Behavior on opacity {
            Anim {}
        }

        // Header: back · date · sync state · +
        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing.small

            IconButton {
                isRound: true
                icon: "arrow_back"
                type: IconButton.Text
                padding: Tokens.padding.small
                onClicked: {
                    root.closeAdd();
                    root.back();
                }
            }

            Column {
                Layout.fillWidth: true

                StyledText {
                    text: RegionPrefs.formatDate(root.date, "dddd, MMMM d", "dddd, d MMMM", "dddd, MMMM d")
                    color: Colours.palette.primary
                    font: Tokens.font.title.small
                }

                StyledText {
                    text: Gcal.error ? Gcal.error : Gcal.syncing ? "syncing…" : root.empty ? "Free day" : `${root.items.length} item${root.items.length === 1 ? "" : "s"}`
                    color: Gcal.error ? Colours.palette.error : Colours.palette.onSurfaceVariant
                    font: Tokens.font.body.small
                    elide: Text.ElideRight
                    width: parent.width
                }
            }

            IconButton {
                visible: !root.empty
                isRound: true
                icon: "add"
                type: IconButton.Tonal
                padding: Tokens.padding.small
                onClicked: root.openAdd()
            }
        }

        // All-day events and tasks
        Flow {
            Layout.fillWidth: true
            visible: root.allDay.length > 0
            spacing: Tokens.spacing.small

            Repeater {
                model: root.allDay

                StyledRect {
                    id: pill

                    required property var modelData
                    readonly property bool task: modelData.kind === "task"

                    implicitWidth: Math.min(pillRow.implicitWidth + Tokens.padding.medium * 2, root.width - Tokens.padding.large * 2)
                    implicitHeight: 26
                    radius: Tokens.rounding.full
                    color: task ? Colours.tPalette.surfaceContainerHigh : Qt.alpha(modelData.color || Colours.palette.primary, 0.25)

                    MouseArea {
                        id: pillArea

                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: pill.modelData.link ? Qt.PointingHandCursor : Qt.ArrowCursor
                        onClicked: if (pill.modelData.link)
                            Quickshell.execDetached(["sh", "-c", "PATH=\"$HOME/.local/bin:$PATH\" brave-open \"$1\"", "sh", pill.modelData.link])
                    }

                    Row {
                        id: pillRow

                        anchors.centerIn: parent
                        spacing: Tokens.spacing.small

                        MaterialIcon {
                            anchors.verticalCenter: parent.verticalCenter
                            text: pill.task ? (pill.modelData.done ? "check_circle" : "radio_button_unchecked") : "event"
                            color: pill.task ? Colours.palette.tertiary : Colours.palette.onSurface
                            fontStyle: Tokens.font.icon.small
                        }

                        StyledText {
                            anchors.verticalCenter: parent.verticalCenter
                            text: pill.modelData.title
                            font: Tokens.font.body.small
                            opacity: pill.modelData.done === true ? 0.5 : 1
                            color: Colours.palette.onSurface
                            elide: Text.ElideRight
                            width: Math.min(implicitWidth, root.width - 120)
                        }

                        DeleteButton {
                            anchors.verticalCenter: parent.verticalCenter
                            item: pill.modelData
                            show: pillArea.containsMouse
                        }
                    }
                }
            }
        }

        // Hour timeline
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            Flickable {
                id: timeline

                anchors.fill: parent
                clip: true
                contentHeight: 24 * root.hourHeight
                boundsBehavior: Flickable.StopAtBounds
                interactive: !root.empty
                layer.enabled: root.empty
                layer.effect: MultiEffect {
                    blurEnabled: true
                    blur: 0.8
                    blurMax: 32
                    opacity: 0.5
                }

                Item {
                    width: timeline.width
                    height: timeline.contentHeight

                    // Hour lines + labels (faint, so events stand out)
                    Repeater {
                        model: 24

                        Item {
                            required property int index

                            y: index * root.hourHeight
                            width: parent.width
                            height: root.hourHeight

                            StyledText {
                                id: hourLabel

                                width: 40
                                text: RegionPrefs.formatHour(parent.index)
                                font: Tokens.font.label.small
                                color: Colours.palette.outline
                                opacity: 0.7
                            }

                            StyledRect {
                                anchors.left: hourLabel.right
                                anchors.right: parent.right
                                anchors.verticalCenter: hourLabel.verticalCenter
                                height: 1
                                color: Qt.alpha(Colours.palette.outlineVariant, 0.35)
                            }
                        }
                    }

                    // Timed events: tinted card with an accent bar, time on top, title below
                    Repeater {
                        model: root.timed

                        StyledRect {
                            id: ev

                            required property var modelData
                            required property int index

                            readonly property int mins: modelData.endMin - modelData.startMin
                            readonly property string duration: mins >= 60 ? `${Math.floor(mins / 60)}h${mins % 60 ? ` ${mins % 60}m` : ""}` : `${mins}m`
                            // Hide calendar names that are just an email address (your primary calendar)
                            readonly property string calName: modelData.calendar.includes("@") ? "" : modelData.calendar
                            readonly property bool tall: height > 44

                            x: 46 + (index % 2) * 4
                            y: modelData.startMin / 60 * root.hourHeight + 8 + 1
                            width: parent.width - x - 2
                            height: Math.max(26, mins / 60 * root.hourHeight - 3)
                            radius: Tokens.rounding.medium
                            color: evArea.containsMouse ? Qt.alpha(Colours.palette.primary, 0.28) : Qt.alpha(Colours.palette.primary, 0.16)
                            clip: true

                            Behavior on color {
                                CAnim {}
                            }

                            // Accent bar
                            StyledRect {
                                anchors.left: parent.left
                                anchors.top: parent.top
                                anchors.bottom: parent.bottom
                                anchors.margins: 4
                                width: 3
                                radius: 2
                                color: Colours.palette.primary
                            }

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 14
                                anchors.rightMargin: Tokens.padding.medium
                                anchors.topMargin: ev.tall ? 6 : 0
                                anchors.bottomMargin: ev.tall ? 6 : 0
                                spacing: 1

                                // Short events: one line "title · 12:55"
                                RowLayout {
                                    Layout.fillWidth: true
                                    Layout.alignment: ev.tall ? Qt.AlignTop : Qt.AlignVCenter
                                    visible: !ev.tall
                                    spacing: Tokens.spacing.small

                                    StyledText {
                                        Layout.fillWidth: true
                                        text: ev.modelData.title
                                        elide: Text.ElideRight
                                        font: Tokens.font.body.builders.small.weight(Font.DemiBold).build()
                                        color: Colours.palette.onSurface
                                    }

                                    StyledText {
                                        text: RegionPrefs.formatHm(ev.modelData.start)
                                        font: Tokens.font.label.small
                                        color: Colours.palette.primary
                                    }
                                }

                                // Taller events: time range, title, then calendar + duration
                                StyledText {
                                    visible: ev.tall
                                    text: `${RegionPrefs.formatHm(ev.modelData.start)} – ${RegionPrefs.formatHm(ev.modelData.end)}`
                                    font: Tokens.font.label.small
                                    color: Colours.palette.primary
                                }

                                StyledText {
                                    visible: ev.tall
                                    Layout.fillWidth: true
                                    text: ev.modelData.title
                                    elide: Text.ElideRight
                                    wrapMode: Text.WordWrap
                                    maximumLineCount: ev.height > 80 ? 2 : 1
                                    font: Tokens.font.body.builders.medium.weight(Font.DemiBold).build()
                                    color: Colours.palette.onSurface
                                }

                                StyledText {
                                    visible: ev.tall && ev.height > 62
                                    Layout.fillWidth: true
                                    text: ev.calName ? `${ev.duration} · ${ev.calName}` : ev.duration
                                    elide: Text.ElideRight
                                    font: Tokens.font.label.small
                                    color: Colours.palette.onSurfaceVariant
                                }

                                Item {
                                    visible: ev.tall
                                    Layout.fillHeight: true
                                }
                            }

                            MouseArea {
                                id: evArea

                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: Quickshell.execDetached(["sh", "-c", "PATH=\"$HOME/.local/bin:$PATH\" brave-open \"$1\"", "sh", ev.modelData.link])
                            }

                            DeleteButton {
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: ev.tall ? 4 : 2
                                item: ev.modelData
                                show: evArea.containsMouse
                            }
                        }
                    }

                    // Now line
                    StyledRect {
                        visible: root.isToday
                        readonly property int mins: Time.date.getHours() * 60 + Time.date.getMinutes()
                        x: 40
                        y: mins / 60 * root.hourHeight + 8
                        width: parent.width - 40
                        height: 2
                        color: Colours.palette.error
                    }
                }
            }

            // Empty day: note + big plus on top of the blurred timeline
            ColumnLayout {
                anchors.centerIn: parent
                visible: root.empty && !root.adding
                spacing: Tokens.spacing.medium

                IconButton {
                    Layout.alignment: Qt.AlignHCenter
                    isRound: true
                    icon: "add"
                    type: IconButton.Filled
                    padding: Tokens.padding.large
                    font: Tokens.font.icon.large
                    onClicked: root.openAdd()
                }

                StyledText {
                    Layout.alignment: Qt.AlignHCenter
                    text: "You don't have anything planned for this day"
                    font: Tokens.font.body.medium
                    color: Colours.palette.onSurface
                }
            }
        }
    }

    // Add form (event or task) — replaces the day content while open
    Item {
        anchors.fill: parent
        anchors.margins: Tokens.padding.large
        visible: opacity > 0
        opacity: root.adding ? 1 : 0

        Behavior on opacity {
            Anim {}
        }

        // Swallow clicks so nothing underneath reacts
        MouseArea {
            anchors.fill: parent
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: Tokens.spacing.medium

            RowLayout {
                Layout.fillWidth: true
                spacing: Tokens.spacing.small

                IconButton {
                    isRound: true
                    icon: "close"
                    type: IconButton.Text
                    padding: Tokens.padding.small
                    onClicked: root.closeAdd()
                }

                StyledText {
                    Layout.fillWidth: true
                    text: `New ${root.addTask ? "task" : "event"} · ${RegionPrefs.formatDate(root.date, "ddd, MMM d", "ddd, d MMM", "ddd, MMM d")}`
                    elide: Text.ElideRight
                    font: Tokens.font.title.small
                    color: Colours.palette.primary
                }

                // Event / Task segmented choice
                Row {
                    spacing: 2

                    Repeater {
                        model: [
                            { label: "Event", icon: "event", task: false },
                            { label: "Task", icon: "task_alt", task: true }
                        ]

                        StyledRect {
                            id: seg

                            required property var modelData
                            required property int index
                            readonly property bool on: root.addTask === modelData.task

                            implicitWidth: segRow.implicitWidth + Tokens.padding.medium * 2
                            implicitHeight: 30
                            topLeftRadius: index === 0 ? 15 : 4
                            bottomLeftRadius: index === 0 ? 15 : 4
                            topRightRadius: index === 1 ? 15 : 4
                            bottomRightRadius: index === 1 ? 15 : 4
                            color: on ? Colours.palette.secondaryContainer : Colours.tPalette.surfaceContainerHigh

                            Row {
                                id: segRow

                                anchors.centerIn: parent
                                spacing: 4

                                MaterialIcon {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: seg.modelData.icon
                                    fontStyle: Tokens.font.icon.small
                                    color: seg.on ? Colours.palette.onSecondaryContainer : Colours.palette.onSurfaceVariant
                                }

                                StyledText {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: seg.modelData.label
                                    font: Tokens.font.label.small
                                    color: seg.on ? Colours.palette.onSecondaryContainer : Colours.palette.onSurfaceVariant
                                }
                            }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.addTask = seg.modelData.task
                            }
                        }
                    }
                }
            }

            StyledTextField {
                id: titleField

                Layout.fillWidth: true
                placeholderText: "Title"
                onAccepted: root.submit()
                Keys.onEscapePressed: root.closeAdd()
            }

            RowLayout {
                Layout.fillWidth: true
                visible: !root.addTask
                spacing: Tokens.spacing.medium

                StyledTextField {
                    id: startField

                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    placeholderText: "Start  09:00"
                    leadingIcon: "schedule"
                    validate: /^([01]?\d|2[0-3]):[0-5]\d$/
                    isError: !valid
                    onAccepted: root.submit()
                    Keys.onEscapePressed: root.closeAdd()
                }

                StyledTextField {
                    id: endField

                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    enabled: startField.text !== ""
                    opacity: enabled ? 1 : 0.5
                    placeholderText: "End  10:00"
                    validate: /^([01]?\d|2[0-3]):[0-5]\d$/
                    isError: !valid
                    onAccepted: root.submit()
                    Keys.onEscapePressed: root.closeAdd()
                }
            }

            StyledText {
                Layout.fillWidth: true
                text: root.addTask ? "Added to Google Tasks, due this day" : "Blank times = all-day · no end = 1 hour"
                wrapMode: Text.WordWrap
                font: Tokens.font.body.small
                color: Colours.palette.onSurfaceVariant
            }

            Item {
                Layout.fillHeight: true
            }

            RowLayout {
                Layout.alignment: Qt.AlignRight
                spacing: Tokens.spacing.small

                TextButton {
                    text: "Cancel"
                    type: TextButton.Text
                    onClicked: root.closeAdd()
                }

                TextButton {
                    text: "Add"
                    disabled: titleField.text.trim() === "" || !startField.valid || !endField.valid
                    onClicked: root.submit()
                }
            }
        }
    }

    // Trash button: first click asks "Delete?", second click (within 3s) deletes from Google
    component DeleteButton: StyledRect {
        id: del

        property var item
        property bool show
        property bool armed

        visible: (item?.canEdit ?? false) && (show || armed || delArea.containsMouse)
        implicitWidth: armed ? delRow.implicitWidth + Tokens.padding.medium * 2 : 22
        implicitHeight: 22
        radius: Tokens.rounding.full
        color: armed ? Colours.palette.error : delArea.containsMouse ? Qt.alpha(Colours.palette.error, 0.2) : Qt.alpha(Colours.palette.surface, 0.6)

        Behavior on implicitWidth {
            Anim {}
        }

        Row {
            id: delRow

            anchors.centerIn: parent
            spacing: 2

            MaterialIcon {
                anchors.verticalCenter: parent.verticalCenter
                text: "delete"
                fontStyle: Tokens.font.icon.small
                color: del.armed ? Colours.palette.onError : Colours.palette.error
            }

            StyledText {
                anchors.verticalCenter: parent.verticalCenter
                visible: del.armed
                text: del.item?.recurring ? "This one?" : "Delete?"
                font: Tokens.font.label.small
                color: Colours.palette.onError
            }
        }

        Timer {
            running: del.armed
            interval: 3000
            onTriggered: del.armed = false
        }

        MouseArea {
            id: delArea

            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: {
                if (del.armed)
                    Gcal.remove(del.item);
                else
                    del.armed = true;
            }
        }
    }
}
