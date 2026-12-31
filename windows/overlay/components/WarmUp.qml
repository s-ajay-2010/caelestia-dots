import QtQuick

// Keeps the contents of a closed panel ready, so that it opens without waiting for them. Building them takes several
// frames on Windows, and the opening animation is running by then. They are made anew after every use, as they would
// be without this, a bit at a time and out of sight. They are also drawn once, for the fonts and shaders.
Timer {
    id: root

    required property Loader content
    required property bool shown
    required property int order
    property bool ready
    property bool drawing
    property bool drawn

    interval: 300
    onTriggered: {
        if (drawing) {
            drawing = false;
            drawn = true;
        } else {
            ready = true;
            Qt.callLater(draw);
        }
    }
    onShownChanged: {
        stop();
        drawing = false;
        if (!shown) {
            ready = false;
            drawn = false;
            interval = 300;
            start();
        }
    }
    Component.onCompleted: {
        interval = 4000 + order * 900;
        start();
    }

    function draw(): void {
        if (!ready || shown || drawing || drawn || content.status !== Loader.Ready)
            return;
        drawing = true;
        interval = 120;
        start();
    }

    property Connections loaded: Connections {
        function onStatusChanged(): void {
            Qt.callLater(root.draw);
        }

        target: root.content
    }
}
