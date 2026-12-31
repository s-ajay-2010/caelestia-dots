import QtQuick
import Quickshell

// Dummy: draws states only, cannot authenticate
Scope {
    enum PamState { None, Error, MaxTries, Failed }
    property int state: Pam.None
    property string buffer
    property string lockMessage
    property string passwordErrorMessage
    readonly property var passwd: QtObject { property bool active: false; function start(): void {} }
    readonly property var fprint: QtObject { property bool active: false; property bool available: false; property bool canAttempt: false; property int tries: 0; property int maxTries: 3; property int state: Pam.None; property string message; property string errorMessage }
    readonly property var face: QtObject { property bool active: false; property bool available: false; property bool canAttempt: false; property int tries: 0; property int maxTries: 3; property int state: Pam.None; property string message; property string errorMessage }
    signal flashMsg
    function handleKey(event: var): void {}
}
