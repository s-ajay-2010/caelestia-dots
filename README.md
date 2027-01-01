# caelestia-dots · Windows 11

A native **Windows 11** port of my customised [Caelestia](https://github.com/caelestia-dots/shell) shell: the same
frame, panels, animations and shortcuts as my Linux desktop.

> This is the **`main`** branch: the Windows version only. The original desktop, for Arch Linux + Hyprland, is on
> [`dots-arch`](../../tree/dots-arch).

![The dashboard growing out of the frame, with the weather tab open](reference/screenshots/05-weather.jpg)

## What it is

The whole screen sits inside one dark, blurred **frame**: a 60 px bar on the left and a thin border on the other sides.
Every panel (dashboard, launcher, notifications, volume, power menu, quick settings) slides out of that frame and melts
into it like liquid, then settles with a little wobble. Colours come from the wallpaper (Material 3 Expressive), and
almost everything opens on hover: push the mouse to the top edge for the dashboard, the bottom-right corner for quick
settings, or hover a bar icon for its popout.

It is not a lookalike. It builds the shell's original QML and C++ sources with Qt 6 into a normal Windows program, and
replaces only the parts that need Linux. It takes the place of the taskbar while it runs, and
[GlazeWM](https://github.com/glzr-io/glazewm) does the tiling.

**On top of Caelestia 2.7.0 it has:**

- **Hackatime**: a dashboard card and a full tab with today's coding time, a daily goal ring and time per project.
- **Reviews**: a card and a tab with how many Hack Club YSWS projects are waiting for review on each site, read by a
  small browser extension.
- **Google Calendar**: dots on days with events, and a day view where you can add and remove events and tasks.
- **Settings pages**: **Updates** (through winget) and **Plugins** (a switch for every custom feature).

**Made for Windows:** workspaces and windows that slide, three- and four-finger touchpad swipes, tray menus as
popouts, and blur behind see-through windows.

| | | |
|---|---|---|
| ![Launcher](reference/screenshots/08-launcher.jpg) | ![Media tab with lyrics](reference/screenshots/27-media-loaded.jpg) | ![Settings](reference/screenshots/12-settings.jpg) |
| Launcher | Media tab with synced lyrics | Settings |
| ![Sidebar](reference/screenshots/25-sidebar.jpg) | ![Calendar day view](reference/screenshots/32-calendar-day-view.jpg) | ![Quick settings](reference/screenshots/10-utilities.jpg) |
| Notifications and quick settings | Calendar day view | Quick settings |
| ![Hackatime tab](reference/screenshots/06-hackatime.jpg) | ![Screenshot editor](reference/screenshots/19-screenshot-editor.jpg) | ![Toasts](reference/screenshots/33-toasts.jpg) |
| Hackatime tab | Screenshot editor | Toasts |

*These pictures were taken on Linux. The port draws the same QML, but small things differ, such as the logo in the bar.
Notifications and calendar events are made up, and personal names and counts are pixelated.*

## Install

There is no prebuilt download yet, so you build it from source with MSYS2.

1. **Install the tools:** [MSYS2](https://www.msys2.org), and from winget: GlazeWM (3.10 or newer), PowerShell 7,
   Starship and JetBrainsMono Nerd Font.
2. **Build** in the MSYS2 UCRT64 shell, with GCC, CMake, Ninja, Python, Qt 6.12, FFmpeg, libqalculate and aubio
   installed (see [`windows/README.md`](windows/README.md#build)):
   ```bash
   git clone https://github.com/s-ajay-2010/caelestia-dots
   cd caelestia-dots/windows
   ./build.sh && tools/deploy.sh
   ```
   No wallpapers are included, so `deploy.sh` says that it cannot find `../wallpapers/*`. That is harmless. To install
   your own along with the shell, put them in a `wallpapers` folder next to `windows` first.
3. **Install** from PowerShell, in the same `windows` folder:
   ```powershell
   powershell -ExecutionPolicy Bypass -File dist\setup\install.ps1
   ```
   It sets up the shell, GlazeWM, Windows Terminal and the prompt, and starts the shell at sign-in.

**To undo it**, run `~\.local\share\caelestia\app\setup\restore.ps1` the same way. Every file the installer replaced is
kept in `~\.local\share\caelestia\backup` and put back.

### Optional features

- **Hackatime:** put your API key in `~\.wakatime.cfg` (`api_key = ...`), as the WakaTime/Hackatime setup does.
- **Reviews:** the sites' addresses in `windows/extension/` are placeholders (`ari.example`, ...). Put in the real ones
  for the sites you review on, then load `~\.local\share\caelestia\app\extension` as an unpacked extension in Brave.
- **Google Calendar:** needs an OAuth client of your own, then `caelestia.exe gcal auth`.

[`windows/README.md`](windows/README.md) has the steps. Each feature can be switched off in **Settings → Plugins**.

## Keys worth knowing

All shortcuts and swipes are in `~\.config\caelestia\keybinds.json`.

| Keys | Does |
|---|---|
| `Win` (tap) | Launcher |
| `Win+Enter` | Terminal |
| `Win+Q` | Close window |
| `Win+1…0` / `Win+Shift+1…0` | Go to a workspace / move the window there |
| `Win+F` / `Win+T` | Fullscreen / toggle floating |
| `Win+,` | Change the split direction |
| `Win+Shift+S` | Screenshot: pick a region, then edit |
| `Ctrl+Alt+End` | Power menu |
| `Win+L` | Lock (Windows' own lock screen) |

## Different from the Linux version

- Windows' own lock screen is used, and the power menu is on `Ctrl+Alt+End` because Windows keeps `Ctrl+Alt+Del`.
- GlazeWM has no window tabs, and you choose the split direction yourself.
- Daily Tracker is a Linux app, so it is left out.

The full list, with the reasons, is in [`windows/README.md`](windows/README.md#different-from-linux).

## What's in the repo

| Path | What it is |
|---|---|
| `windows/` | The port: the Windows code, browser extension, installer and tests |
| `.config/quickshell/caelestia/` | The shell's QML, the same files as on `dots-arch`. The build copies them and applies the patches in `windows/tools/` |
| `.config/caelestia/`, `.config/starship.toml` | Default settings and the prompt that the installer sets up |
| `.local/state/caelestia/` | The starting colour palette |
| `.local/bin/ysws-reviews` | The Linux review counter. Only the browser extension's test uses it, to compare the counts |
| `reference/caelestia-shell-2.7.0/`, `caelestia-lib-0.1.0/`, `m3shapes/` | Upstream C++ sources that the build compiles (GPL-3.0, GPL-3.0, Apache-2.0) |
| `reference/fonts/` | Material Symbols Rounded (Apache-2.0) and Rubik (OFL), built into the shell |
| `reference/screenshots/` | The pictures on this page |

The detailed description of the design, with the measurements of every panel, is on
[`dots-arch`](../../blob/dots-arch/description.md).

## Not included

Credentials (Google Calendar client and sign-in, WakaTime key) and wallpapers.

## Credits and license

The shell is [Caelestia](https://github.com/caelestia-dots/shell) by soramane and contributors; this is my customised
copy of it, ported to Windows. Licensed **GPL-3.0** (see `LICENSE`), like Caelestia. Bundled fonts and third-party code
keep their own licenses (the `LICENSE*` files next to them).
