"""Changes to the shell's QML that Windows needs. Everything else in .config is used as it is."""


def apply(tree):
    # Paths start with a drive letter, not a slash
    tree.patch("utils/Icons.qml",
        ('if (appIcon.startsWith("/"))\n            return `file://${appIcon}`;',
         'if (/^[A-Za-z]:\\//.test(appIcon))\n            return `file:///${appIcon}`;'),
        ('icon.startsWith("/") ? `file://${icon}`', '/^[A-Za-z]:\\//.test(icon) ? `file:///${icon}`'))
    tree.patch("utils/SysInfo.qml",
        ('"file://" + Paths.absolutePath(GlobalConfig.general.logo)',
         '"file:///" + Paths.absolutePath(GlobalConfig.general.logo)'),
        ('Quickshell.iconPath(fd("LOGO"), true)', 'Qt.resolvedUrl("../assets/windows.svg")'))

    # Changes from the keyboard or Windows' own slider
    tree.patch("services/Brightness.qml",
        ("        readonly property Timer timer: Timer {",
         """        readonly property Process watchProc: Process {
            running: !monitor.isDdc
            command: ["brightnessctl", "watch"]
            stdout: SplitParser {
                onRead: data => monitor.brightness = parseInt(data) / 100
            }
        }

        readonly property Timer timer: Timer {"""))

    # Panels have their contents ready before they open
    for order, panel in enumerate(["dashboard", "launcher", "session", "utilities", "sidebar"]):
        first = "        asynchronous: true\n" if panel == "utilities" else ""
        tree.patch(f"modules/{panel}/Wrapper.qml",
            ("    visible: offsetScale < 1\n", "    visible: offsetScale < 1 || warmUp.drawing\n"),
            ("    opacity: 1 - offsetScale\n", f"""    opacity: warmUp.drawing ? Math.max(1 - offsetScale, 0.01) : 1 - offsetScale

    WarmUp {{
        id: warmUp

        content: content
        shown: root.shouldBeActive || root.offsetScale < 1
        order: {order}
    }}
"""),
            (first + "        active: root.shouldBeActive || root.visible\n",
             "        asynchronous: !root.shouldBeActive\n        active: root.shouldBeActive || root.visible || warmUp.ready\n"))
    # What they do when they load has to wait until they open
    tree.patch("modules/launcher/Content.qml",
        ("        Component.onCompleted: forceActiveFocus()\n", """        Component.onCompleted: {
            if (root.screenState.launcher)
                forceActiveFocus();
        }
"""),
        ("""                if (!root.screenState.launcher)
                    search.text = "";
""", """                if (!root.screenState.launcher)
                    search.text = "";
                else
                    Qt.callLater(() => search.forceActiveFocus());
"""))
    tree.patch("modules/session/Content.qml",
        ("        Component.onCompleted: forceActiveFocus()\n", """        Component.onCompleted: {
            if (root.screenState.session)
                forceActiveFocus();
        }
"""),
        ("        Connections {\n            function onLauncherChanged(): void {\n", """        Connections {
            function onSessionChanged(): void {
                if (root.screenState.session)
                    Qt.callLater(() => logout.forceActiveFocus());
            }

            function onLauncherChanged(): void {
"""),
        ("                if (!root.screenState.launcher)\n", "                if (!root.screenState.launcher && root.screenState.session)\n"))
    tree.patch("modules/dashboard/dash/SmallWeather.qml",
        ("    Component.onCompleted: Weather.reload()\n", "    onVisibleChanged: {\n        if (visible)\n            Weather.reload();\n    }\n"))
    tree.patch("modules/sidebar/NotifDock.qml",
        ("    Component.onCompleted: Notifs.store.closePopups()\n",
         "    readonly property bool open: screenState.sidebar\n\n    onOpenChanged: {\n        if (open)\n            Notifs.store.closePopups();\n    }\n"
         "    Component.onCompleted: {\n        if (open)\n            Notifs.store.closePopups();\n    }\n"))

    # The review counts come from an extension in the browser, which can be closed. The last ones stay then
    tree.patch("services/YswsReviews.qml",
        ("    property bool loading: false\n",
         "    property bool loading: false\n    readonly property bool offline: rows.some(r => r.offline)\n"),
        ("            lastUpdate = new Date();\n",
         "            lastUpdate = new Date(Math.max(0, ...r.map(row => row.time ?? 0)) || Date.now());\n"))
    tree.patch("modules/dashboard/Content.qml",
        ("ReviewsTab {}", "ReviewsTab {\n                    open: root.screenState.dashboard\n                }"))
    tree.patch("modules/dashboard/ReviewsTab.qml",
        ("    Component.onCompleted: YswsReviews.refresh()\n", """    property bool open
    readonly property bool reading: visible && open

    onReadingChanged: {
        if (reading)
            YswsReviews.refresh();
    }
"""),
        ("running: root.visible\n", "running: root.reading\n"),
        ("`YSWS queues · ${RegionPrefs.formatTime(YswsReviews.lastUpdate)}`",
         "`${YswsReviews.offline ? \"Browser not connected · counts from\" : \"YSWS queues ·\"} ${RegionPrefs.formatTime(YswsReviews.lastUpdate)}`"),
        ("\"No data\"", "\"Open the browser with the Caelestia extension to load your queues\""))
    tree.patch("modules/dashboard/dash/ReviewsMini.qml",
        ("text: YswsReviews.total\n", "text: YswsReviews.rows.length > 0 ? YswsReviews.total : \"–\"\n"))

    # Daily Tracker is a GTK app for Linux, so its card and its switch stay away
    tree.patch("modules/dashboard/Dash.qml", ("Tweaks.cfg.trackerCard", "false"))
    tree.patch("services/Tweaks.qml",
        ("""                {
                    key: "trackerCard",
                    name: "Daily Tracker card",
                    desc: "Streak, or the day you still have to write, above the clock"
                },
""", ""))

    # Nothing on Windows blurs behind a shape, so the frame brings its own blurred wallpaper
    tree.patch("modules/drawers/ContentWindow.qml",
        ("""    Item {
        anchors.fill: parent
        opacity: root.surfaceColour.a
        layer.enabled: true
""", """    MultiEffect {
        anchors.fill: parent
        visible: Tokens.transparency.enabled && Tokens.transparency.blurEnabled && backdrop.status === Image.Ready
        source: backdrop
        maskEnabled: true
        maskSource: blobLayer
        maskThresholdMin: 0.5
        maskSpreadAtMin: 1
    }

    Image {
        id: backdrop

        anchors.fill: parent
        source: root.width > 1 && Wallpapers.current ? `image://blur/${root.width}x${root.height}/${encodeURI(Wallpapers.current).replace(/[?#]/g, encodeURIComponent)}` : ""
        visible: false
        layer.enabled: true
        retainWhileLoading: true
    }

    ShaderEffectSource {
        id: blobLayer

        anchors.fill: parent
        sourceItem: blobs
        visible: false
    }

    Item {
        anchors.fill: parent
        opacity: root.surfaceColour.a
        layer.enabled: true
"""))
    tree.patch("modules/nexus/WindowFactory.qml",
        ("            color: Colours.tPalette.surface\n", "            color: \"transparent\"\n"),
        ("""            Behavior on color {
                CAnim {}
            }
""", ""),
        ("            Nexus {\n", """            WindowBackdrop {
                screen: win.screen
                color: Colours.tPalette.surface

                Behavior on color {
                    CAnim {}
                }
            }

            Nexus {
"""))
    tree.patch("components/filedialog/FileDialog.qml",
        ("        color: Colours.tPalette.surface\n", """        color: "transparent"

        WindowBackdrop {
            screen: parent.QsWindow.window.screen
            color: Colours.tPalette.surface
        }

"""))
    # Hyprland blurs behind all windows. Here the shell does it, see src/app/windowblur.hpp
    tree.patch("daemons/BlurController.qml",
        ("import Caelestia.Config\n", "import Caelestia.Config\nimport Caelestia.Scheme\nimport Caelestia.State\n"),
        ("    property bool cooldownPending\n", """    property bool cooldownPending

    Binding {
        target: windowBlur
        property: "enabled"
        value: Tokens.transparency.enabled && Tokens.transparency.blurEnabled && !RuntimeState.gameMode
    }

    Binding {
        target: windowBlur
        property: "wallpaper"
        value: Wallpapers.current ?? ""
    }

"""))
