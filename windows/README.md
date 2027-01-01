# Caelestia on Windows 11

The shell of this repository as a native Windows program: the same QML and C++ sources, built with Qt 6 and GCC (MSYS2, UCRT64). The original files are never changed. `tools/stage.py` copies them and applies the edits in `tools/*_patches.py`, and `src/shim` replaces the Quickshell modules they import.

## Install

```powershell
powershell -ExecutionPolicy Bypass -File dist\setup\install.ps1
```

It copies the program to `~\.local\share\caelestia\app`, adds the settings, sets up GlazeWM, Windows Terminal and the PowerShell 7 prompt, and starts the shell at sign-in. Files it replaces are kept in `~\.local\share\caelestia\backup`. To undo everything:

```powershell
powershell -ExecutionPolicy Bypass -File $HOME\.local\share\caelestia\app\setup\restore.ps1
```

Needs GlazeWM 3.10, and for the terminal Starship, PowerShell 7 and JetBrainsMono Nerd Font (all in winget).

### Reviews and tab switching

An extension in Brave (or any Chromium browser) counts the reviews that are waiting, with the browser's own sign-ins, and switches to a tab that is already open when you click a card. Load it once:

1. Open `brave://extensions` and turn on **Developer mode**.
2. Click **Load unpacked** and choose `C:\Users\<you>\.local\share\caelestia\app\extension`.

For Terra, have its page open once with the extension loaded, as its sign-in is not a cookie. While the browser is closed, the dashboard shows the last counts and says from when they are.

### Google Calendar

1. In the [Google Cloud console](https://console.cloud.google.com), create an OAuth client of the type "Desktop app", with the Google Calendar API and the Google Tasks API enabled. One made for Linux works as well.
2. Save it as `~\.config\caelestia\gcal\client_secret.json`.
3. Sign in:

```powershell
& $HOME\.local\share\caelestia\app\bin\caelestia.exe gcal auth
```

The sign-in is kept in `~\.local\state\caelestia\gcal-token.dat`, encrypted for your Windows user.

## Build

In MSYS2 UCRT64 with GCC, CMake, Ninja, Python, Qt 6.12, FFmpeg, libqalculate and aubio:

| Command | Does |
|---|---|
| `./build.sh` | builds to `build/bin` |
| `tools/deploy.sh` | collects the program with its libraries in `dist/` |
| `tools/test-dist.sh` | checks that `dist/` runs on its own |
| `tools/update-installed.sh` | puts the last build into the installed copy |
| `tools/try.sh 'step' …` | runs a preview that leaves the taskbar and power alone, and tests it. It can run next to the installed shell |
| `python -I tools/test-browser.py` | tests the browser extension in a hidden Brave with a new profile, against copies of the review sites |
| `python -I tools/test-gcal.py` | tests the calendar against a stand-in for Google |

## Settings

| File | Holds |
|---|---|
| `~\.config\caelestia\shell.json` | the shell's settings, as on Linux |
| `~\.config\caelestia\keybinds.json` | every keyboard and mouse shortcut, and the swipes on the touchpad |
| `~\.glzr\glazewm\config.yaml` | gaps, opacity and window rules |

The shell starts and ends GlazeWM. If the shell stops for any reason, `caelestia.exe watch` brings back the taskbar and every hidden window.

## Different from Linux

- **Lock and power:** `Win+L` is Windows' own lock screen. `Ctrl+Alt+Del` cannot be used, so the power menu is on `Ctrl+Alt+End`.
- **Idle:** the lock, screen-off and sleep timers are off (`general.idle.timeouts`). Windows' power settings apply.
- **Blur:** the shell puts a blurred piece of the wallpaper behind every see-through window (`src/app/windowblur.cpp`), like Hyprland with x-ray on.
- **Tiling:** GlazeWM has no tabs, and the split direction is manual (`Win+,`). `Win`+drag lifts a tiled window and drops it next to another one, `Win`+right-drag resizes, `Win+T` switches between floating and tiled.
- **Workspace slide:** GlazeWM hides one workspace before it shows the next, which leaves a few frames of bare wallpaper. `src/app/workspaceslide.cpp` covers the monitor meanwhile and slides live copies of the windows, with the curves of `animations.lua`. It uses an undocumented call of `dwmapi.dll`; without it, workspaces switch as GlazeWM does it. A window taken along stays where it is. `tools/switches.sh` records it.
- **Moving windows:** when GlazeWM tiles windows differently, they jump, and some draw nothing for a few frames. For everything the shell starts itself (`Win`+drag, `Win+Shift`+arrows, `Win+T`, `Win+F`, resizing), `workspaceslide.cpp` therefore covers the monitor first and lets live copies glide to the new places (`windowsMove`). When a window opens or closes, the shell only hears of it afterwards, so the others still jump. `tools/rearrange.sh` records it. The terminal has `useAcrylic` off, because acrylic vanishes for a moment at each change; the blur behind it comes from the shell anyway.
- **Swipes:** as in `gestures.lua`, three fingers sideways move through the workspaces, which follow the fingers; four fingers up and down open and close the special workspace; three fingers down puts the computer to sleep. The list is `gestures` in `keybinds.json`; without one, the defaults apply. `src/platform/touchpad.cpp` reads the fingers from raw input. Windows' own three- and four-finger swipes are off while the shell runs, and `caelestia watch` puts the settings back even after a crash. Changing the registry is not enough: Explorer only reads these settings again when its touchpad service is told, as the Settings app does it, so `touchpad.cpp` calls that undocumented service. Two fingers and taps stay with Windows. `tools/swipes.sh` plays swipes without a touchpad and records them.
- **Tray menus:** Windows apps draw their own menu and tell nobody what is in it. When the pointer rests on an icon, `src/shim/services/traymenu.cpp` opens the real menu invisibly, reads it, closes it, and shows the entries in the popout; a click opens it again and presses the same entry. The focus is away for about a quarter of a second, and keys typed meanwhile wait. Submenus go one level deep. An app whose menu cannot be read three times in a row gets a right click instead. GlazeWM's icon is left out: it runs with higher rights, so its menu could not be closed again. `ninja -C build tray-test` builds a tool that reads one menu without the shell.
- **Start menu:** `Win` opens the launcher. If Windows opens Start all the same (it may, while an administrator's window is in front), the shell closes it and opens the launcher, after about 0.3 s. `tools/start.ps1` provokes this. To keep Start shut, the shell presses an unassigned key before `Win` is let go, but not when Windows itself got the shortcut (`Win+Shift+V`, `Win+.`): its clipboard and emoji panels would close at that key.
- **Screen edges:** invisible app bars keep windows off the bar and the frame. Windows sends such requests to the first `Shell_TrayWnd` it finds, and the shell has one of its own for the tray icons, so that one has to stay behind Explorer's meanwhile (`asksExplorer()`). `reserve.cpp` checks afterwards that every edge was taken, and asks again if not.
- **Smoothness:** anything that asks Explorer (screen reservation, tray, taskbar) runs on a thread of its own, because it can take seconds to answer. Slow counters go through `src/platform/latest.hpp`. `overlay/components/WarmUp.qml` keeps the contents of closed panels loaded, and makes them anew after each use, so that opening one does not wait for them. What a panel does on opening must therefore not sit in `Component.onCompleted`, and a `ServiceRef` only counts while it can be seen. Never call `SendInput` from inside an input hook: it deadlocks. `tools/smooth.sh` measures the frames that reach the screen.
- **Wi-Fi:** Windows lists networks only when location access is on for desktop apps.
- **Reviews:** on Linux a script reads Brave's cookies. On Windows, Brave encrypts them so that other programs cannot, so `extension/sites.js` asks the sites from inside the browser instead. Brave starts `caelestia.exe` for the extension (`src/cli/browserhost.cpp`), which takes requests from the shell on a pipe and passes them on. It can only count reviews and open pages; sign-ins never leave the browser. When a site changes its pages, `sites.js` and `.local/bin/ysws-reviews` both need the fix; raise `version` in `manifest.json`, and the extension loads itself again.
- **Calendar:** `src/cli/gcal.cpp` does what the `gcal` script does on the `dots-arch` branch.
- **Hackatime** needs `~\.wakatime.cfg`.
- **Daily Tracker** is a GTK app for Linux. `tools/qml_patches.py` takes its card and its switch out, so the clock keeps its full size.
