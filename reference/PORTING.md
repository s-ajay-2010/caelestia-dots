# Porting map: which code moves to Windows, and what replaces the rest

Use this with [`description.md`](../description.md) if you port the QML shell to Qt on Windows. If you build with another framework, work from `description.md`, the [exact layouts](layout/README.md), [`tokens.json`](tokens.json), [`material-shapes.json`](material-shapes.json) and the [prototype](prototype/index.html). Read the QML when you need a detail that those leave open, such as a hover or error state.

Nothing here has been compiled on Windows. The split comes from reading the imports and includes of every file.

## 1. The three code bases

| Folder | What it is | Needed for |
|---|---|---|
| `.config/quickshell/caelestia/` | The UI: 310 QML files | Layout and behaviour of every panel |
| `reference/caelestia-shell-2.7.0/` | C++ behind the `Caelestia.*` imports | Tokens, blobs, settings, widgets, services |
| `reference/caelestia-lib-0.1.0/` | Shared C++ library that the plugin links to | Colour scheme generation, wallpaper analysis, app theming (packaging code and the default wallpaper removed) |
| `reference/m3shapes/` | The `M3Shapes` import | Material shapes and morphing |

The first three are GPL-3.0, `m3shapes` is Apache-2.0. A port that you distribute must be GPL-3.0 as well.

`caelestia-lib` also uses `m3colours`, a C++ port of Google's Material Color Utilities, which is not included. Any official build of those utilities gives the same colours for `SchemeContent`.

## 2. QML files

"No platform import" means the file imports nothing from `Quickshell`, `Caelestia.Services`, `.Multimedia`, `.Models` or `.State`. These files still need the tokens, config and colours, and many also use the singletons in `services/`, which you replace once.

| Folder | Files | No platform import |
|---|---|---|
| `components/` | 69 | 50 |
| `modules/nexus/` (settings) | 70 | 49 |
| `modules/bar/` | 32 | 9 |
| `modules/dashboard/` | 29 | 9 |
| `modules/lock/` | 17 | 8 |
| `modules/launcher/` | 14 | 5 |
| `modules/overlays/`, `utilities/` | 20 | 9 |
| `modules/drawers/`, `notifications/`, `osd/`, `session/`, `sidebar/`, `windowinfo/`, `background/` | 25 | 7 |
| `services/`, `utils/` | 26 | 1 |

`Quickshell` itself accounts for most of the rest, and mostly through a few small types (section 4). Write those replacements first; most of the files then need no edits.

## 3. C++ modules

| Module | On Windows |
|---|---|
| `Blobs`, `Shaders`, `m3shapes` | Plain Qt Quick and GLSL. Build as they are |
| `Components`, `Settings`, `State`, `I18n` | Plain Qt. `Components/screencapture` needs a new backend (`Windows.Graphics.Capture`) |
| `Config` | Plain Qt, plus `config` and `utils/filewatcher` from `caelestia-lib`. Change the paths to `%APPDATA%` |
| `Scheme` | Plain Qt, plus `scheme`, `media`, `theme` and `wallpaper` from `caelestia-lib` |
| `Models` | `filtermodel` and `filesystemmodel` build as they are. Rewrite `appdb` for the Start Menu, and the input side of `notifdata` |
| `Multimedia` | Plain Qt, plus `media` from `caelestia-lib`, which uses FFmpeg for video wallpapers |
| `Services` | Rewrite `cpu`, `memory`, `gpu`, `storage`, `networkusage`, `sensorslib`, `audiocollector`, `sessionmanager`, `hypr*`, `recorder`. `cavaprovider` (cava's `cavacore`) and `beattracker` (aubio) are portable once `audiocollector` delivers samples from WASAPI loopback. `lyrics*`, `service*`, `tickingservice` stay |
| `caelestia-lib` | Keep `scheme`, `media`, `config`, `ipc`. In `theme` keep Discord; the other targets are Linux programs. Replace `screenshot`, `record` and `utils/hypr` |

## 4. Quickshell types

Numbers show how often each is used, so you can see what matters.

| Quickshell | Uses | Replacement in Qt on Windows |
|---|---|---|
| `Singleton` | 33 | `pragma Singleton` with a `QtObject` root |
| `ScriptModel` | 32 | A list model you write in C++: set a JS array, it diffs against the old one and emits insert, move and remove. Without it list animations break |
| `Variants` | 14 | `Instantiator` over `Qt.application.screens` |
| `Scope` | 13 | `QtObject` with a default list property |
| `QsWindow`, `PanelWindow` | 12 | `Window` with the extended styles in `description.md` 19.2 |
| `FloatingWindow` | 3 | Normal `Window` (settings, file dialog) |
| `FileView`, `JsonAdapter` | 13 | Small C++ type: read, write atomically, watch with `QFileSystemWatcher` |
| `Process`, `Quickshell.execDetached` | 8 + 18 | `QProcess`, `QProcess::startDetached` |
| `IconImage`, `Quickshell.iconPath` | 8 + 9 | `Image` with a provider that calls `IShellItemImageFactory`; Papirus as fallback |
| `Region` | 7 | The click-through mask (`description.md` 19.2) |
| `ScreencopyView` | 4 | DWM thumbnail (live) or `Windows.Graphics.Capture` |
| `PersistentProperties` | 4 | Plain properties (it only survives live reloads) |
| `WlSessionLock`, `PamContext` | 3 + 1 | None. Idle screen that calls `LockWorkStation()` |
| `TransformWatcher` | 3 | Recalculate `mapToItem` when the items move |
| `LazyLoader` | 3 | `Loader { asynchronous: true }` |
| `HyprlandFocusGrab` | 2 | Close when the window loses focus, or on a mouse hook click outside |
| `GlobalShortcut` | 1 | `RegisterHotKey`, or the low-level keyboard hook for `Win` keys |
| `IpcHandler` | 1 | `QLocalServer` (a named pipe). `caelestia-lib/src/ipc` already does this |
| `IdleMonitor`, `IdleInhibitor` | 2 | `GetLastInputInfo`, `SetThreadExecutionState` |
| `NotificationServer` | 1 | `UserNotificationListener` |
| `QsMenuOpener`, `SystemTray` | 4 | See "Tray" below |
| `ClippingWrapperRectangle`, `WrapperMouseArea` | 3 | `components/ClipRect.qml`, `MouseArea` |
| `ElapsedTimer`, `SystemClock` | 3 | `QElapsedTimer`, `Timer` |
| `Quickshell.env`, `shellPath`, `clipboardText`, `screens` | 16 | `qEnvironmentVariable`, `QCoreApplication::applicationDirPath`, `QClipboard`, `QGuiApplication::screens` |

**Tray.** Windows has no public API for reading other programs' tray icons. Either host `Shell_TrayWnd` yourself (what replacement shells do, and only when Explorer's taskbar is not running) or leave the tray out. Build everything else first.

## 5. Service singletons

Replace each file in `services/` with one of the same name and the same properties. The panels do not need to change.

| File | Now | On Windows |
|---|---|---|
| `Hypr.qml` | Hyprland IPC | GlazeWM IPC: WebSocket on port 6123, with commands, queries and events |
| `Audio.qml` | PipeWire | Core Audio |
| `Brightness.qml` | brightnessctl, ddcutil | WMI for the laptop panel, DDC/CI for monitors |
| `Players.qml` | MPRIS | `GlobalSystemMediaTransportControlsSessionManager` |
| `Nmcli.qml`, `VPN.qml` | nmcli | WLAN API, `rasdial` |
| `Notifs.qml` | D-Bus server | `UserNotificationListener` |
| `Weather.qml` | HTTP | unchanged |
| `Hackatime.qml` | HTTP, key from `~/.wakatime.cfg` | unchanged, file in `%USERPROFILE%` |
| `Gcal.qml`, `YswsReviews.qml` | scripts in `.local/bin` | port the Python scripts; keyring and browser-cookie parts differ |
| `Updates.qml`, `Uninstaller.qml` | pacman, AUR | `winget`, or leave out |
| `Time`, `Screens`, `ShellState`, `Tweaks`, `RegionPrefs`, `InternalIpc` | Qt and config | nearly unchanged |

What the panels read from `Hypr.qml`: `monitorFor`, `specialWorkspaceFor`, `extras`, `capsLock`, `numLock`, `activeToplevel`, `toggleSpecial`, `workspaces`, `workspaceByAddress`, `toplevelsForWs`, `focusWorkspace`, `dispatch`, `hasFullscreenWindow`, `hasFullscreenWindowOnWs`, `kbLayout`.

## 6. Order that shows results early

1. Build `m3shapes`, `Settings`, `Config`, `Blobs`, `Components` on Windows with a test window.
2. Write the `Quickshell` stand-ins from section 4: `Singleton`, `ScriptModel`, `Variants`, `Scope`, the window type, `FileView`, `Process`.
3. Load `modules/drawers/` with empty panels. Compare with the prototype.
4. Add panels one at a time with stub services that return fixed values. `session/preview-tools/` does this on Linux and shows which properties each panel expects.
5. Replace the stubs with real services.
