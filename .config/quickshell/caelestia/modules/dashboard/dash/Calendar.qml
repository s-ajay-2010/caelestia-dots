pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import M3Shapes
import Caelestia.Config
import Caelestia.I18n
import Caelestia.Scheme
import qs.components
import qs.components.controls
import qs.components.effects
import qs.services

CustomMouseArea {
    id: root

    required property ScreenState screenState

    property date currentDate: screenState.dashboardDate
    readonly property int currMonth: currentDate.getMonth()
    readonly property int currYear: currentDate.getFullYear()
    readonly property int nonAnimCurrMonth: screenState.dashboardDate.getMonth()
    readonly property int nonAnimCurrYear: screenState.dashboardDate.getFullYear()

    readonly property int animDirection: screenState.dashboardDate > currentDate ? -1 : 1
    property real animTranslate
    property real animOpacity: 1

    // Qt's month grid always starts weeks on the locale's day, so dates are worked out here instead
    readonly property int weekShift: (RegionPrefs.firstDayOfWeek - Tr.locale.firstDayOfWeek % 7 + 7) % 7
    readonly property string todayKey: Qt.formatDate(Time.date, "yyyy-MM-dd")

    function gridDate(index: int): date {
        // Like Qt, always show at least one day of the previous month
        const lead = (new Date(currYear, currMonth, 1).getDay() - RegionPrefs.firstDayOfWeek + 7) % 7 || 7;
        return new Date(currYear, currMonth, 1 - lead + index);
    }

    // Day view: click a date → month fades out, day view grows from that cell
    property bool dayOpen: false
    readonly property bool dayViewEnabled: Tweaks.cfg.calendarDayView

    onDayViewEnabledChanged: if (!dayViewEnabled)
        dayOpen = false

    property date openDate: new Date()
    property real originX: width / 2
    property real originY: height / 2
    property real morph: dayOpen ? 1 : 0

    Behavior on morph {
        Anim {
            type: Anim.DefaultSpatial
        }
    }

    function openDay(date: date, cell: Item): void {
        const p = cell.mapToItem(root, cell.width / 2, cell.height / 2);
        originX = p.x;
        originY = p.y;
        openDate = date;
        dayOpen = true;
    }

    function onWheel(event: WheelEvent): void {
        if (dayOpen)
            return; // the day view scrolls its own timeline
        if (event.angleDelta.y > 0)
            screenState.dashboardDate = new Date(nonAnimCurrYear, nonAnimCurrMonth - 1, 1);
        else if (event.angleDelta.y < 0)
            screenState.dashboardDate = new Date(nonAnimCurrYear, nonAnimCurrMonth + 1, 1);
    }

    anchors.left: parent.left
    anchors.right: parent.right
    implicitHeight: inner.implicitHeight + inner.anchors.margins * 2

    acceptedButtons: Qt.MiddleButton
    onClicked: root.screenState.dashboardDate = new Date()

    Anim {
        id: trOutAnim

        running: false
        target: root
        property: "animTranslate"
        to: root.Tokens.padding.extraLarge * root.animDirection
        type: Anim.FastSpatial
    }

    Behavior on currentDate {
        SequentialAnimation {
            ParallelAnimation {
                ScriptAction {
                    script: Qt.callLater(() => trOutAnim.start())
                }
                Anim {
                    target: root
                    property: "animOpacity"
                    to: 0
                    type: Anim.FastEffects
                }
            }
            ScriptAction {
                script: {
                    trOutAnim.complete();
                    root.animTranslate = root.Tokens.padding.extraLarge * -root.animDirection;
                }
            }
            PropertyAction {}
            ParallelAnimation {
                Anim {
                    target: root
                    property: "animTranslate"
                    to: 0
                    type: Anim.DefaultSpatial
                }
                Anim {
                    target: root
                    property: "animOpacity"
                    to: 1
                    type: Anim.DefaultEffects
                }
            }
        }
    }

    ColumnLayout {
        id: inner

        visible: root.morph < 1
        opacity: 1 - root.morph
        scale: 1 - root.morph * 0.06
        anchors.fill: parent
        anchors.margins: Tokens.padding.large
        spacing: Tokens.spacing.extraSmall

        RowLayout {
            id: monthNavigationRow

            Layout.fillWidth: true
            spacing: Tokens.spacing.extraSmall

            IconButton {
                isRound: true
                icon: "chevron_left"
                type: IconButton.Text
                font: Tokens.font.icon.builders.small.weight(Font.Bold).build()
                padding: Tokens.padding.small
                onClicked: root.screenState.dashboardDate = new Date(root.nonAnimCurrYear, root.nonAnimCurrMonth - 1, 1)
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                implicitWidth: monthYearDisplay.implicitWidth + Tokens.padding.large * 2
                implicitHeight: monthYearDisplay.implicitHeight + Tokens.padding.extraSmall * 2

                StateLayer {
                    color: Colours.palette.primary
                    radius: pressed ? Tokens.rounding.small : height / 2
                    disabled: {
                        const now = new Date();
                        return root.nonAnimCurrMonth === now.getMonth() && root.nonAnimCurrYear === now.getFullYear();
                    }
                    onClicked: root.screenState.dashboardDate = new Date()

                    Behavior on radius {
                        Anim {
                            type: Anim.DefaultEffects
                        }
                    }
                }

                StyledText {
                    id: monthYearDisplay

                    opacity: root.animOpacity
                    transform: Translate {
                        x: root.animTranslate
                    }

                    anchors.centerIn: parent
                    text: grid.title
                    color: Colours.palette.primary
                    font: Tokens.font.title.builders.small.capitalisation(Font.Capitalize).build()
                }
            }

            IconButton {
                isRound: true
                icon: "chevron_right"
                type: IconButton.Text
                font: Tokens.font.icon.builders.small.weight(Font.Bold).build()
                padding: Tokens.padding.small
                onClicked: root.screenState.dashboardDate = new Date(root.nonAnimCurrYear, root.nonAnimCurrMonth + 1, 1)
            }
        }

        DayOfWeekRow {
            id: daysRow

            Layout.fillWidth: true
            locale: grid.locale

            delegate: StyledText {
                required property var model
                readonly property int day: (model.day + root.weekShift) % 7

                horizontalAlignment: Text.AlignHCenter
                text: Tr.locale.standaloneDayName(day, Locale.ShortFormat)
                font: Tokens.font.body.builders.small.weight(Font.Medium).build()
                color: (model.day === 0 || model.day === 6) ? Colours.palette.tertiary : Colours.palette.onSurface
            }
        }

        Item {
            Layout.fillWidth: true
            implicitHeight: grid.implicitHeight

            opacity: root.animOpacity
            transform: Translate {
                x: root.animTranslate
            }

            MonthGrid {
                id: grid

                month: root.currMonth
                year: root.currYear

                anchors.fill: parent

                spacing: 3
                locale: Tr.locale

                delegate: Item {
                    id: dayItem

                    required property int index
                    readonly property date date: root.gridDate(index)
                    readonly property bool today: Qt.formatDate(date, "yyyy-MM-dd") === root.todayKey
                    readonly property bool inMonth: date.getMonth() === grid.month

                    implicitWidth: implicitHeight
                    implicitHeight: text.implicitHeight + Tokens.padding.small

                    StyledText {
                        id: text

                        anchors.centerIn: parent

                        horizontalAlignment: Text.AlignHCenter
                        text: grid.locale.toString(dayItem.date.getDate())
                        color: {
                            const dayOfWeek = dayItem.date.getDay();
                            if (dayOfWeek === 0 || dayOfWeek === 6)
                                return Colours.palette.tertiary;

                            return Colours.palette.onSurfaceVariant;
                        }
                        opacity: dayItem.today || dayItem.inMonth ? 1 : 0.4
                        font: Tokens.font.body.small
                    }

                    // Something on Google Calendar / Tasks this day
                    StyledRect {
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: text.bottom
                        anchors.topMargin: -1
                        visible: Tweaks.cfg.calendarDots && Gcal.hasItems(dayItem.date)
                        implicitWidth: 4
                        implicitHeight: 4
                        radius: 2
                        color: dayItem.today ? Colours.palette.onPrimary : Colours.palette.secondary
                        opacity: dayItem.inMonth ? 1 : 0.4
                        z: 2
                    }

                    MouseArea {
                        anchors.fill: parent
                        enabled: Tweaks.cfg.calendarDayView
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.openDay(dayItem.date, dayItem)
                    }
                }
            }

            MaterialShape {
                id: todayIndicator

                readonly property Item todayItem: grid.contentItem.children.find(c => c.today) ?? null
                property Item today

                onTodayItemChanged: {
                    if (todayItem)
                        today = todayItem;
                }

                x: today ? today.x + (today.width - implicitWidth) / 2 : 0
                y: today ? today.y - Tokens.padding.extraSmall - 1 : 0

                implicitSize: today ? Math.max(today.implicitWidth, today.implicitHeight) + Tokens.padding.extraSmall * 2 : 0
                shape: MaterialShape.Sunny

                clip: true
                color: Colours.palette.primary

                opacity: todayItem ? 1 : 0

                Colouriser {
                    x: -todayIndicator.x
                    y: -todayIndicator.y

                    implicitWidth: grid.width
                    implicitHeight: grid.height

                    source: grid
                    sourceColor: Colours.palette.onSurface
                    colorizationColor: Colours.palette.onPrimary
                }
            }
        }
    }

    Loader {
        anchors.fill: parent
        active: root.morph > 0
        visible: active
        opacity: root.morph
        transform: Scale {
            origin.x: root.originX
            origin.y: root.originY
            xScale: 0.25 + 0.75 * root.morph
            yScale: 0.25 + 0.75 * root.morph
        }

        sourceComponent: DayView {
            date: root.openDate
            screenState: root.screenState
            onBack: root.dayOpen = false
        }
    }
}
