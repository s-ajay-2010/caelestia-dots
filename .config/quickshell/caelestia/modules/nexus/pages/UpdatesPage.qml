pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import Caelestia.I18n
import Caelestia.Scheme
import qs.components
import qs.components.controls
import qs.services
import qs.modules.nexus.common

PageBase {
    id: root

    property bool confirmReboot
    property string query

    // Every word has to match somewhere, so "aur desktop" narrows down to AUR desktop apps
    readonly property var shown: {
        const words = query.toLowerCase().split(/\s+/).filter(Boolean);
        if (!words.length)
            return Updates.updates;
        // Names starting with the search first, then other name matches, then descriptions
        const rank = u => u.name.startsWith(words[0]) ? 0 : u.name.includes(words[0]) ? 1 : 2;
        return Updates.updates.filter(u => {
            const text = `${u.name} ${u.desc} ${u.repo}`.toLowerCase();
            return words.every(w => text.includes(w));
        }).sort((a, b) => rank(a) - rank(b) || a.name.localeCompare(b.name));
    }

    title: Tr.tr("Updates")

    Component.onCompleted: Updates.checkIfNeeded()

    ColumnLayout {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        width: root.cappedWidth
        spacing: Tokens.spacing.extraSmall / 2

        // Status and main actions
        ConnectedRect {
            Layout.fillWidth: true
            first: true
            last: true
            implicitHeight: hero.implicitHeight + Tokens.padding.large * 2

            ColumnLayout {
                id: hero

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.margins: Tokens.padding.largeIncreased
                spacing: Tokens.spacing.medium

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Tokens.spacing.medium

                    MaterialIcon {
                        text: Updates.error ? "error" : Updates.busy ? "sync" : Updates.updates.length ? "deployed_code_update" : "check_circle"
                        color: Updates.error ? Colours.palette.error : Colours.palette.primary
                        fontStyle: Tokens.font.icon.large
                        fill: 1
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0

                        StyledText {
                            Layout.fillWidth: true
                            text: {
                                if (Updates.phase === "checking")
                                    return Tr.tr("Checking for updates…");
                                if (Updates.phase === "updating")
                                    return Updates.current.length === 1 ? Tr.tr("Updating %1").arg(Updates.current[0]) : Tr.tr("Updating %1 packages").arg(Updates.current.length);
                                if (Updates.phase === "restarting")
                                    return Tr.tr("Restarting…");
                                const n = Updates.updates.length;
                                return n === 0 ? Tr.tr("Everything is up to date") : n === 1 ? Tr.tr("1 update available") : Tr.tr("%1 updates available").arg(n);
                            }
                            font: Tokens.font.title.medium
                            elide: Text.ElideRight
                        }

                        StyledText {
                            Layout.fillWidth: true
                            visible: text
                            text: {
                                if (Updates.busy)
                                    return Updates.message;
                                const parts = [];
                                if (Updates.result)
                                    parts.push(Updates.result);
                                if (Updates.totalSize > 0)
                                    parts.push(Tr.tr("%1 to download").arg(Updates.formatSize(Updates.totalSize)));
                                if (Updates.checkedAt)
                                    parts.push(Tr.tr("Checked at %1").arg(RegionPrefs.formatTime(new Date(Updates.checkedAt * 1000))));
                                return parts.join(" · ");
                            }
                            color: Colours.palette.outline
                            font: Tokens.font.label.small
                            elide: Text.ElideRight
                        }
                    }

                    IconButton {
                        icon: "refresh"
                        type: IconButton.Tonal
                        isRound: true
                        disabled: Updates.busy
                        onClicked: Updates.check()
                    }

                    IconTextButton {
                        visible: Updates.updates.length > 0
                        icon: "download"
                        text: Tr.tr("Update all")
                        disabled: Updates.busy
                        onClicked: Updates.update("")
                    }
                }

                StyledProgressBar {
                    Layout.fillWidth: true
                    visible: Updates.busy
                    indeterminate: Updates.busy && Updates.progress < 0
                    value: Math.max(0, Updates.progress)
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: Updates.error && !Updates.busy
                    spacing: Tokens.spacing.medium

                    StyledText {
                        Layout.fillWidth: true
                        text: Updates.error
                        color: Colours.palette.error
                        wrapMode: Text.Wrap
                    }

                    TextButton {
                        visible: Updates.updates.length > 0
                        type: TextButton.Tonal
                        text: Tr.tr("Update in terminal")
                        onClicked: Updates.openTerminal()
                    }
                }
            }
        }

        // Things still running the old version
        SectionHeader {
            visible: Updates.reboot || Updates.restarts.length > 0
            text: Tr.tr("Restart to finish updating")
        }

        ActionRow {
            visible: Updates.reboot
            first: true
            last: Updates.restarts.length === 0
            icon: "restart_alt"
            label: Tr.tr("System")
            subtext: root.confirmReboot ? Tr.tr("This closes everything that's open") : Tr.tr("Core system packages were updated")
            action: root.confirmReboot ? Tr.tr("Reboot now") : Tr.tr("Reboot")
            onTriggered: {
                if (root.confirmReboot)
                    Updates.rebootNow();
                root.confirmReboot = !root.confirmReboot;
            }
        }

        Repeater {
            model: Updates.restarts

            ActionRow {
                required property var modelData
                required property int index

                first: index === 0 && !Updates.reboot
                last: index === Updates.restarts.length - 1
                icon: modelData.kind === "app" ? "apps" : "settings_applications"
                label: modelData.name
                subtext: modelData.manual ? Tr.tr("Close and reopen it yourself, so nothing running in it is lost") : modelData.kind === "app" ? Tr.tr("Still running the old version") : Tr.tr("Background service")
                action: modelData.manual ? "" : Tr.tr("Restart")
                active: Updates.phase === "restarting" && Updates.current.includes(modelData.id)
                onTriggered: Updates.restart(modelData.kind, modelData.id)
            }
        }

        // Pending packages
        SectionHeader {
            visible: Updates.updates.length > 0
            text: root.query.trim() ? Tr.tr("Packages (%1 of %2)").arg(root.shown.length).arg(Updates.updates.length) : Tr.tr("Packages")
        }

        SearchBar {
            id: search

            Layout.fillWidth: true
            Layout.bottomMargin: Tokens.spacing.small
            visible: Updates.updates.length > 0
            topPadding: Tokens.padding.medium
            bottomPadding: Tokens.padding.medium
            placeholderText: Tr.tr("Search updates")
            onTextChanged: root.query = text
            Keys.onEscapePressed: clear()
        }

        StyledText {
            Layout.fillWidth: true
            Layout.topMargin: Tokens.spacing.medium
            Layout.bottomMargin: Tokens.spacing.medium
            visible: Updates.updates.length > 0 && root.shown.length === 0
            horizontalAlignment: Text.AlignHCenter
            text: Tr.tr("No updates match your search")
            color: Colours.palette.outline
        }

        Repeater {
            model: root.shown

            ActionRow {
                required property var modelData
                required property int index

                first: index === 0
                last: index === root.shown.length - 1
                icon: modelData.aur ? "deployed_code_account" : "deployed_code"
                label: modelData.name
                subtext: `${modelData.old} → ${modelData.new}  ·  ${modelData.aur ? "AUR" : modelData.repo}${modelData.size ? "  ·  " + Updates.formatSize(modelData.size) : ""}`
                detail: modelData.desc
                action: Tr.tr("Update")
                active: Updates.phase === "updating" && Updates.current.includes(modelData.name)
                onTriggered: Updates.update(modelData.name)
            }
        }

        StyledText {
            Layout.fillWidth: true
            Layout.topMargin: Tokens.spacing.small
            Layout.leftMargin: Tokens.padding.small
            visible: Updates.updates.some(u => !u.aur)
            text: Tr.tr("If a package is waiting on a dependency, Update all can fail. Update the others one by one, then use Update all once the dependency catches up.")
            color: Colours.palette.outline
            font: Tokens.font.label.small
            wrapMode: Text.Wrap
        }
    }

    component ActionRow: ConnectedRect {
        id: row

        property string icon
        property string label
        property string subtext
        property string detail
        property string action
        property bool active

        signal triggered

        Layout.fillWidth: true
        implicitHeight: rowLayout.implicitHeight + Tokens.padding.medium * 2

        RowLayout {
            id: rowLayout

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: Tokens.padding.largeIncreased
            anchors.rightMargin: Tokens.padding.largeIncreased
            spacing: Tokens.spacing.medium

            MaterialIcon {
                text: row.icon
                color: Colours.palette.onSurfaceVariant
                fontStyle: Tokens.font.icon.medium
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0

                StyledText {
                    Layout.fillWidth: true
                    text: row.label
                    elide: Text.ElideRight
                }

                StyledText {
                    Layout.fillWidth: true
                    visible: text
                    text: row.detail
                    color: Colours.palette.onSurfaceVariant
                    font: Tokens.font.label.small
                    elide: Text.ElideRight
                }

                StyledText {
                    Layout.fillWidth: true
                    visible: text
                    text: row.subtext
                    color: Colours.palette.outline
                    font: Tokens.font.label.small
                    elide: Text.ElideRight
                }
            }

            CircularIndicator {
                visible: row.active
                running: row.active
                implicitSize: Tokens.font.icon.medium.pointSize * 1.6
            }

            TextButton {
                visible: row.action && !row.active
                type: TextButton.Tonal
                text: row.action
                disabled: Updates.busy
                onClicked: row.triggered()
            }
        }
    }
}
