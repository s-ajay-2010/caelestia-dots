pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import Caelestia.I18n
import qs.services
import qs.modules.nexus.common

PageBase {
    id: root

    title: Tr.tr("Plugins")

    ColumnLayout {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        width: root.cappedWidth
        spacing: Tokens.spacing.extraSmall / 2

        Repeater {
            model: Tweaks.sections

            ColumnLayout {
                id: section

                required property var modelData
                required property int index

                Layout.fillWidth: true
                spacing: Tokens.spacing.extraSmall / 2

                SectionHeader {
                    first: section.index === 0
                    text: section.modelData.title
                }

                Repeater {
                    model: section.modelData.items

                    // Most items are just a toggle; "Reviews card" also gets a link to its own
                    // settings page (which YSWS show up, and notifications for new ships).
                    ColumnLayout {
                        id: item

                        required property var modelData
                        required property int index
                        readonly property bool isReviews: modelData.key === "reviewsCard"
                        readonly property bool isLast: index === section.modelData.items.length - 1

                        Layout.fillWidth: true
                        spacing: Tokens.spacing.extraSmall / 2

                        ToggleRow {
                            first: item.index === 0
                            last: item.isLast && !item.isReviews
                            text: item.modelData.name
                            subtext: item.modelData.desc
                            checked: Tweaks.cfg[item.modelData.key]
                            onToggled: Tweaks.set(item.modelData.key, checked)
                        }

                        NavRow {
                            visible: item.isReviews
                            last: item.isLast
                            icon: "rate_review"
                            text: Tr.tr("Reviews settings")
                            subtext: Tr.tr("Choose which YSWS show up, and set up notifications")
                            onClicked: root.nState.openSubPage(1)
                        }
                    }
                }
            }
        }
    }
}
