import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Widgets
import Caelestia.Config
import Caelestia.I18n
import Caelestia.Scheme
import qs.components
import qs.components.controls
import qs.services
import qs.utils
import qs.modules.nexus.common

PageBase {
    id: root

    readonly property DesktopEntry app: nState.selectedApp
    readonly property bool favouriteByRegex: app && matchedByRegex(GlobalConfig.launcher.favouriteApps, app.id)
    readonly property bool hiddenByRegex: app && matchedByRegex(GlobalConfig.launcher.hiddenApps, app.id)

    function isRegexEntry(s: string): bool {
        return /^\^.*\$$/.test(s);
    }

    function matchedByRegex(filterList: list<string>, id: string): bool {
        return filterList.some(f => isRegexEntry(f) && new RegExp(f).test(id));
    }

    onAppChanged: {
        // Auto close when app lost
        if (!app)
            nState.closeSubPage();
        else
            inspect();
    }

    readonly property bool canUninstall: Tweaks.cfg.uninstallApps
    readonly property var plan: app && Uninstaller.appId === app.id ? Uninstaller.plan : null
    property bool confirming

    function inspect(): void {
        confirming = false;
        if (canUninstall && app)
            Uninstaller.inspect(app.id);
    }

    onCanUninstallChanged: inspect()
    Component.onCompleted: inspect()

    title: Tr.tr("App info")
    isSubPage: true

    ColumnLayout {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        width: root.cappedWidth
        spacing: Tokens.spacing.extraSmall / 2

        // Header
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Tokens.padding.small
            Layout.bottomMargin: Tokens.spacing.large
            spacing: Tokens.spacing.large

            IconImage {
                asynchronous: true
                implicitSize: Math.round(Tokens.font.icon.large.pointSize * 3)
                source: Quickshell.iconPath(root.app?.icon, "image-missing")
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Tokens.spacing.extraSmall / 2

                StyledText {
                    Layout.fillWidth: true
                    text: root.app?.name ?? ""
                    font: Tokens.font.title.medium
                    wrapMode: Text.WordWrap
                }

                StyledText {
                    Layout.fillWidth: true
                    visible: text
                    text: (root.app?.comment || root.app?.genericName) ?? ""
                    color: Colours.palette.outline
                    font: Tokens.font.body.small
                    wrapMode: Text.WordWrap
                }
            }
        }

        // Launcher
        SectionHeader {
            first: true
            text: Tr.tr("Launcher")
        }

        ToggleRow {
            first: true
            text: Tr.tr("Favourite")
            subtext: root.favouriteByRegex ? Tr.tr("Matched by a regex in favouriteApps — edit the config file to change") : Tr.tr("Pin to the top of the launcher")
            enabled: !root.favouriteByRegex
            checked: root.app && Strings.testRegexList(GlobalConfig.launcher.favouriteApps, root.app.id)
            onToggled: {
                const apps = GlobalConfig.launcher.favouriteApps;
                GlobalConfig.launcher.favouriteApps = checked ? [...apps, root.app.id] : apps.filter(a => a !== root.app.id);
            }
        }

        ToggleRow {
            last: true
            text: Tr.tr("Hidden")
            subtext: root.hiddenByRegex ? Tr.tr("Matched by a regex in hiddenApps — edit the config file to change") : Tr.tr("Hide from the launcher")
            enabled: !root.hiddenByRegex
            checked: root.app && Strings.testRegexList(GlobalConfig.launcher.hiddenApps, root.app.id)
            onToggled: {
                const apps = GlobalConfig.launcher.hiddenApps;
                GlobalConfig.launcher.hiddenApps = checked ? [...apps, root.app.id] : apps.filter(a => a !== root.app.id);
            }
        }

        // Details
        SectionHeader {
            text: Tr.tr("Details")
        }

        WrapInfoRow {
            id: appId

            first: true
            label: Tr.tr("App ID")
            value: root.app?.id ?? ""
            labelComp.Layout.preferredWidth: Math.max(labelComp.implicitWidth, command.labelComp.implicitWidth)
        }

        WrapInfoRow {
            id: command

            last: true
            label: Tr.tr("Command")
            value: (root.app?.command ?? []).join(" ")
            labelComp.Layout.preferredWidth: Math.max(labelComp.implicitWidth, appId.labelComp.implicitWidth)
        }

        // Uninstall
        SectionHeader {
            visible: root.canUninstall
            text: Tr.tr("Uninstall")
        }

        ConnectedRect {
            visible: root.canUninstall
            Layout.fillWidth: true
            first: true
            last: true
            implicitHeight: uninstallRow.implicitHeight + Tokens.padding.medium * 2

            RowLayout {
                id: uninstallRow

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: Tokens.padding.largeIncreased
                anchors.rightMargin: Tokens.padding.largeIncreased
                spacing: Tokens.spacing.medium

                MaterialIcon {
                    text: root.plan?.blocked ? "lock" : "delete"
                    color: root.confirming ? Colours.palette.error : Colours.palette.onSurfaceVariant
                    fontStyle: Tokens.font.icon.medium
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0

                    StyledText {
                        Layout.fillWidth: true
                        text: {
                            if (Uninstaller.removing)
                                return Tr.tr("Uninstalling…");
                            if (root.confirming)
                                return Tr.tr("Uninstall %1?").arg(root.app?.name ?? "");
                            return root.plan?.package || Tr.tr("Can't be uninstalled here");
                        }
                        visible: root.plan
                        wrapMode: Text.Wrap
                    }

                    StyledText {
                        Layout.fillWidth: true
                        text: {
                            const p = root.plan;
                            if (!p)
                                return Tr.tr("Checking what would be removed…");
                            if (p.blocked)
                                return p.blocked;
                            const extra = p.removes.slice(1);
                            const lines = [];
                            if (extra.length)
                                lines.push(Tr.tr("Also removes %1 no longer needed: %2").arg(extra.length === 1 ? Tr.tr("1 package") : Tr.tr("%1 packages").arg(extra.length)).arg(root.confirming || extra.length <= 4 ? extra.join(", ") : extra.slice(0, 4).join(", ") + "…"));
                            if (p.apps.length)
                                lines.push(Tr.tr("These apps go with it: %1").arg(p.apps.join(", ")));
                            if (p.size)
                                lines.push(Tr.tr("Frees %1").arg(Updates.formatSize(p.size)));
                            if (root.confirming)
                                lines.push(Tr.tr("Your files and settings for it in your home folder are kept"));
                            return lines.join("\n");
                        }
                        visible: text
                        color: Colours.palette.outline
                        font: Tokens.font.label.small
                        wrapMode: Text.Wrap
                    }

                    StyledText {
                        Layout.fillWidth: true
                        visible: text && !Uninstaller.removing
                        text: Uninstaller.appId === root.app?.id ? Uninstaller.error : ""
                        color: Colours.palette.error
                        font: Tokens.font.label.small
                        wrapMode: Text.Wrap
                    }
                }

                TextButton {
                    visible: root.confirming && !Uninstaller.removing
                    type: TextButton.Tonal
                    text: Tr.tr("Cancel")
                    onClicked: root.confirming = false
                }

                TextButton {
                    visible: root.plan && !root.plan.blocked
                    type: root.confirming ? TextButton.Filled : TextButton.Tonal
                    inactiveColour: root.confirming ? Colours.palette.error : Colours.palette.secondaryContainer
                    inactiveOnColour: root.confirming ? Colours.palette.onError : Colours.palette.onSecondaryContainer
                    text: Tr.tr("Uninstall")
                    disabled: Uninstaller.removing || Updates.busy
                    onClicked: {
                        if (root.confirming)
                            Uninstaller.uninstall();
                        root.confirming = !root.confirming;
                    }
                }
            }
        }
    }

    component WrapInfoRow: ConnectedRect {
        id: row

        property alias label: label.text
        property alias value: value.text
        readonly property alias labelComp: label

        Layout.fillWidth: true
        implicitHeight: rowLayout.implicitHeight + rowLayout.anchors.margins * 2

        RowLayout {
            id: rowLayout

            anchors.fill: parent
            anchors.margins: Tokens.padding.medium
            anchors.leftMargin: Tokens.padding.largeIncreased
            anchors.rightMargin: Tokens.padding.largeIncreased
            spacing: Tokens.spacing.medium

            StyledText {
                id: label

                Layout.alignment: Qt.AlignTop
                font: Tokens.font.body.small
            }

            Item {
                Layout.fillWidth: true
            }

            StyledText {
                id: value

                Layout.fillWidth: true
                Layout.maximumWidth: implicitWidth + 1 // Whyyyyyyyyy
                color: Colours.palette.onSurfaceVariant
                font: Tokens.font.body.small
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
            }
        }
    }
}
