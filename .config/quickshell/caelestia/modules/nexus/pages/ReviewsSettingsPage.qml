pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import Caelestia.I18n
import Caelestia.Scheme
import qs.components
import qs.modules.nexus.common
import qs.services

// Per-YSWS settings for the Reviews tab/card: show on the dashboard, notify on new ships, and
// how often to poll each program's site for it. Reached from Plugins → Reviews card.
PageBase {
    id: root

    title: Tr.tr("Reviews")
    isSubPage: true

    ColumnLayout {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        width: root.cappedWidth
        spacing: Tokens.spacing.extraSmall / 2

        SectionHeader {
            first: true
            text: Tr.tr("YSWS")
        }

        StyledText {
            Layout.fillWidth: true
            Layout.leftMargin: Tokens.padding.small
            Layout.bottomMargin: Tokens.spacing.extraSmall
            text: Tr.tr("Which review queues show up, and when to notify you about them")
            wrapMode: Text.WordWrap
            font: Tokens.font.body.small
            color: Colours.palette.onSurfaceVariant
        }

        StyledText {
            visible: YswsReviews.rows.length === 0
            Layout.fillWidth: true
            Layout.leftMargin: Tokens.padding.small
            text: Tr.tr("Nothing scraped yet — open the Reviews tab or card once to load the list")
            wrapMode: Text.WordWrap
            font: Tokens.font.body.small
            color: Colours.palette.onSurfaceVariant
        }

        Repeater {
            model: YswsReviews.rows

            // One small group per YSWS: show on the Reviews tab/card, notify on new ships, and
            // (while notifications are on) how often to poll that program's site for this one.
            ColumnLayout {
                id: entry

                required property var modelData
                required property int index
                readonly property bool notifyOn: YswsReviews.notifyEnabled(modelData.key)

                Layout.fillWidth: true
                Layout.topMargin: index === 0 ? 0 : Tokens.spacing.small
                spacing: Tokens.spacing.extraSmall / 2

                ToggleRow {
                    first: true
                    text: entry.modelData.program === entry.modelData.site ? entry.modelData.site : `${entry.modelData.site} · ${entry.modelData.program}`
                    subtext: entry.modelData.pending < 0 ? (entry.modelData.error ?? "") : (entry.modelData.stages ?? []).map(s => `${s.name} ${s.count}`).join(" · ")
                    checked: YswsReviews.isShown(entry.modelData.key)
                    onToggled: YswsReviews.setShown(entry.modelData.key, checked)
                }

                ToggleRow {
                    last: !entry.notifyOn
                    text: Tr.tr("Notify on new ships")
                    subtext: Tr.tr("Desktop notification when its pending count goes up")
                    checked: entry.notifyOn
                    onToggled: YswsReviews.setNotifyEnabled(entry.modelData.key, checked)
                }

                StepperRow {
                    visible: entry.notifyOn
                    last: true
                    label: Tr.tr("Check every")
                    subtext: Tr.tr("Minutes between polls of %1 for this program").arg(entry.modelData.site)
                    value: YswsReviews.pollMinutesFor(entry.modelData.key)
                    from: YswsReviews.minPollMinutes
                    to: YswsReviews.maxPollMinutes
                    stepSize: 1
                    onMoved: v => YswsReviews.setPollMinutes(entry.modelData.key, v)
                }
            }
        }
    }
}
