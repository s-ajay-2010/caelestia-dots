import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import Caelestia.Scheme
import qs.components
import qs.components.filedialog
import qs.modules.dashboard.dash
import qs.services

GridLayout {
    id: root

    required property ScreenState screenState
    required property FileDialog facePicker

    // Hackatime comes after the built-in tabs that are switched on; Reviews follows it
    readonly property int tabIndex: [Config.dashboard.showDashboard, Config.dashboard.showMedia, Config.dashboard.showPerformance, Config.dashboard.showWeather].filter(Boolean).length

    rowSpacing: Tokens.spacing.medium
    columnSpacing: Tokens.spacing.medium

    Rect {
        Layout.column: 2
        Layout.columnSpan: 3
        Layout.preferredWidth: Tokens.sizes.dashboard.userWidth
        Layout.fillHeight: true

        radius: Tokens.rounding.extraLarge

        Loader {
            anchors.fill: parent
            sourceComponent: Tweaks.cfg.reviewsCard ? reviewsCard : userCard
        }

        Component {
            id: reviewsCard

            Item {
                ReviewsMini {
                    onClicked: {
                        if (Tweaks.cfg.reviewsTab)
                            root.screenState.dashboardTab = root.tabIndex + (Tweaks.cfg.hackatimeTab ? 1 : 0);
                    }
                }
            }
        }

        Component {
            id: userCard

            Item {
                User {
                    screenState: root.screenState
                    facePicker: root.facePicker
                }
            }
        }
    }

    Rect {
        Layout.row: 0
        Layout.columnSpan: 2
        Layout.preferredWidth: Tokens.sizes.dashboard.weatherWidth
        Layout.preferredHeight: topLeft.implicitHeight

        radius: Tokens.rounding.extraLarge * 1.5

        Loader {
            id: topLeft

            anchors.fill: parent
            sourceComponent: Tweaks.cfg.hackatimeCard ? hackatimeCard : weatherCard
        }

        Component {
            id: hackatimeCard

            Item {
                implicitHeight: hackatime.implicitHeight

                HackatimeMini {
                    id: hackatime

                    onClicked: {
                        if (Tweaks.cfg.hackatimeTab)
                            root.screenState.dashboardTab = root.tabIndex;
                    }
                }
            }
        }

        Component {
            id: weatherCard

            Item {
                implicitHeight: weather.implicitHeight

                SmallWeather {
                    id: weather
                }
            }
        }
    }

    ColumnLayout {
        Layout.row: 1
        Layout.fillWidth: false
        Layout.preferredWidth: dateTime.implicitWidth
        Layout.fillHeight: true

        spacing: Tokens.spacing.medium

        Rect {
            visible: Tweaks.cfg.trackerCard
            Layout.fillWidth: true
            Layout.preferredHeight: 92

            radius: Tokens.rounding.large

            Loader {
                anchors.fill: parent
                active: Tweaks.cfg.trackerCard
                sourceComponent: Item {
                    TrackerMini {
                        onClicked: {
                            DailyTracker.open();
                            root.screenState.dashboard = false;
                        }
                    }
                }
            }
        }

        Rect {
            Layout.fillWidth: true
            Layout.fillHeight: true

            radius: Tokens.rounding.large

            DateTime {
                id: dateTime

                fontScale: Tweaks.cfg.trackerCard ? 0.8 : 1
            }
        }
    }

    Rect {
        Layout.row: 1
        Layout.column: 1
        Layout.columnSpan: Tweaks.cfg.wideCalendar ? 4 : 3
        Layout.fillWidth: true
        Layout.preferredHeight: calendar.implicitHeight

        radius: Tokens.rounding.extraLarge

        Calendar {
            id: calendar

            screenState: root.screenState
        }
    }

    Rect {
        visible: !Tweaks.cfg.wideCalendar
        Layout.row: 1
        Layout.column: 4
        Layout.preferredWidth: resources.implicitWidth
        Layout.fillHeight: true

        radius: Tokens.rounding.large

        Loader {
            id: resources

            anchors.fill: parent
            active: !Tweaks.cfg.wideCalendar
            sourceComponent: Item {
                implicitWidth: bars.implicitWidth

                Resources {
                    id: bars
                }
            }
        }
    }

    Rect {
        Layout.row: 0
        Layout.column: 5
        Layout.rowSpan: 2
        Layout.preferredWidth: media.implicitWidth
        Layout.fillHeight: true

        radius: Tokens.rounding.extraLarge * 2

        Media {
            id: media
        }
    }

    component Rect: StyledRect {
        color: Colours.tPalette.surfaceContainer
    }
}
