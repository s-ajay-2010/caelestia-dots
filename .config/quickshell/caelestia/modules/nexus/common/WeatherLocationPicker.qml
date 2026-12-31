pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia
import Caelestia.Config
import Caelestia.I18n
import Caelestia.Scheme
import qs.components
import qs.components.controls
import qs.services
import qs.modules.nexus.common

// Current weather location, with a city search to change it. Searches open-meteo, the same
// service the weather comes from.
ColumnLayout {
    id: root

    readonly property bool automatic: !GlobalConfig.services.weatherLocation
    property var results: []
    property string status
    property int searchId

    function search(): void {
        const query = input.text.trim();
        const id = ++searchId;
        if (query.length < 2) {
            results = [];
            status = "";
            return;
        }
        status = Tr.tr("Searching…");
        const lang = Tr.locale.name.split("_")[0] || "en";
        Requests.get(`https://geocoding-api.open-meteo.com/v1/search?name=${encodeURIComponent(query)}&count=6&language=${lang}&format=json`, text => {
            if (id !== searchId)
                return; // The text has changed since
            try {
                results = JSON.parse(text).results ?? [];
                status = results.length ? "" : Tr.tr("No places found");
            } catch (e) {
                results = [];
                status = Tr.tr("Search failed");
            }
        }, () => {
            if (id !== searchId)
                return;
            results = [];
            status = Tr.tr("Couldn't search. Check your connection");
        });
    }

    function choose(place: var): void {
        const coords = `${place.latitude},${place.longitude}`;
        Weather.cacheCity(coords, place.name); // Show the name that was picked, not a nearby one
        GlobalConfig.services.weatherLocation = coords;
        input.clear();
    }

    function useAutomatic(): void {
        Weather.loc = ""; // Otherwise it's considered fresh and isn't looked up again
        GlobalConfig.services.weatherLocation = "";
    }

    Layout.fillWidth: true
    spacing: Tokens.spacing.extraSmall / 2

    Component.onCompleted: Weather.reload()

    Timer {
        id: debounce

        interval: 350
        onTriggered: root.search()
    }

    ConnectedRect {
        Layout.fillWidth: true
        first: true
        implicitHeight: current.implicitHeight + Tokens.padding.medium * 2

        RowLayout {
            id: current

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: Tokens.padding.largeIncreased
            anchors.rightMargin: Tokens.padding.largeIncreased
            spacing: Tokens.spacing.medium

            MaterialIcon {
                text: Weather.icon
                color: Colours.palette.primary
                fontStyle: Tokens.font.icon.large
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0

                StyledText {
                    Layout.fillWidth: true
                    text: Weather.city || Tr.tr("Finding your location…")
                    elide: Text.ElideRight
                }

                StyledText {
                    Layout.fillWidth: true
                    text: [Weather.cc ? `${Weather.temp}, ${Weather.description}` : "", root.automatic ? Tr.tr("Detected from your connection") : Tr.tr("Chosen by you")].filter(Boolean).join("  ·  ")
                    color: Colours.palette.outline
                    font: Tokens.font.label.small
                    elide: Text.ElideRight
                }
            }

            TextButton {
                visible: !root.automatic
                type: TextButton.Tonal
                text: Tr.tr("Use automatic")
                onClicked: root.useAutomatic()
            }
        }
    }

    ConnectedRect {
        Layout.fillWidth: true
        last: root.results.length === 0
        implicitHeight: field.implicitHeight + Tokens.padding.large * 2

        ColumnLayout {
            id: field

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: Tokens.padding.largeIncreased
            anchors.rightMargin: Tokens.padding.largeIncreased
            spacing: Tokens.spacing.small

            StyledTextField {
                id: input

                Layout.fillWidth: true
                verticalPadding: Tokens.padding.medium
                leadingIcon: "search"
                placeholderText: Tr.tr("Search for a city")
                onTextChanged: debounce.restart()
                onAccepted: {
                    if (root.results.length)
                        root.choose(root.results[0]);
                }
            }

            StyledText {
                Layout.fillWidth: true
                visible: root.status
                text: root.status
                color: Colours.palette.outline
                font: Tokens.font.label.small
            }
        }
    }

    Repeater {
        model: root.results

        RowButton {
            required property var modelData
            required property int index

            last: index === root.results.length - 1
            icon: "location_on"
            text: modelData.name
            subtext: [modelData.admin1, modelData.country].filter((v, i, a) => v && v !== modelData.name && a.indexOf(v) === i).join(", ")
            onClicked: root.choose(modelData)
        }
    }
}
