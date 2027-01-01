# caelestia-dots

My desktop, built on a customised [Caelestia](https://github.com/caelestia-dots/shell) shell: on **Arch Linux +
Hyprland**, and as a native **Windows 11** port of the same shell, so both of my boots look and work the same.

| Branch | What's in it |
|---|---|
| **`main`** (this one) | The Arch setup plus the Windows 11 port in [`windows/`](windows/) |
| [`dots-arch`](../../tree/dots-arch) | Only the Arch + Hyprland setup |

![The dashboard growing out of the frame, with the weather tab open](reference/screenshots/05-weather.jpg)

## What it is

The whole screen sits inside one dark, blurred **frame**: a 60 px bar on the left and a thin border on the other sides.
Every panel (dashboard, launcher, notifications, volume, power menu, quick settings) slides out of that frame and melts
into it like liquid, then settles with a little wobble. Colours come from the wallpaper (Material 3 Expressive), and
almost everything opens on hover: push the mouse to the top edge for the dashboard, the bottom-right corner for quick
settings, or hover a bar icon for its popout.

The base is Caelestia shell 2.7.0. On top of it I added:

- **Hackatime**: a dashboard card and a full tab with today's coding time, a daily goal ring and time per project.
- **Reviews**: a card and a tab with how many Hack Club YSWS projects are waiting for review on each site, split by
  stage, with notifications when a queue changes.
- **Google Calendar**: dots on days with events, and a day view (click a date) where you can add and remove events and tasks.
- **Daily Tracker** *(Arch only)*: a check-in that asks every evening what you did, learned, missed and fucked up, and keeps
  coming back the next day until you write it. A card above the dashboard clock shows your streak, or the day you still
  have to write.
- **Settings pages**: system **Updates** (with "Update all"), **Plugins** (a switch for every custom feature), weather
  city search, and uninstalling apps from the app page.
- Smaller tweaks: the volume OSD hides while the power menu is open, and the theme reaches the terminal, GTK/Qt apps,
  btop, Discord, Spotify and editors.

| | | |
|---|---|---|
| ![Launcher](reference/screenshots/08-launcher.jpg) | ![Media tab with lyrics](reference/screenshots/27-media-loaded.jpg) | ![Lock screen](reference/screenshots/22-lock.jpg) |
| Launcher | Media tab with synced lyrics | Lock screen |
| ![Sidebar](reference/screenshots/25-sidebar.jpg) | ![Calendar day view](reference/screenshots/32-calendar-day-view.jpg) | ![Settings](reference/screenshots/12-settings.jpg) |
| Notifications and quick settings | Calendar day view | Settings |
| ![Hackatime tab](reference/screenshots/06-hackatime.jpg) | ![Screenshot editor](reference/screenshots/19-screenshot-editor.jpg) | ![Toasts](reference/screenshots/33-toasts.jpg) |
| Hackatime tab | Screenshot editor | Toasts |

The panels are pictured and measured in [`description.md`](description.md). The screenshots are from Arch; the Windows
port runs the same QML, so it looks the same. They were taken before the Daily Tracker card was added, so the dashboard
clock is taller in them than it is now. (Notifications and calendar events in the screenshots are made up, and
personal names and counts are pixelated.)

### The Windows 11 port

[`windows/`](windows/) runs the same shell as a native Windows program: the original QML and C++ sources, built with
Qt 6, with small replacements for the Linux-only parts. GlazeWM does the tiling. It brings over the frame and every
panel, the workspace slide, touchpad swipes, tray menus, blur behind windows and the Windows logo in the bar, and the
Reviews and Calendar features work there too (reviews through a small browser extension). Daily Tracker is a Linux app,
so its card is left out there. How it differs from Linux is
listed in [`windows/README.md`](windows/README.md#different-from-linux).

## Install on Arch

Needs Arch Linux (or an Arch-based distro) and an AUR helper such as `yay`. These are my real configs, so back up
your own first: the steps below overwrite files in `~/.config` and `~/.local`.

1. **Get the files**
   ```bash
   git clone https://github.com/s-ajay-2010/caelestia-dots ~/caelestia-dots
   cd ~/caelestia-dots
   ```
2. **Install packages.** `packages/native.txt` and `packages/aur.txt` are my whole system, so skim them and delete
   apps you don't want. The essentials are `hyprland`, `caelestia-shell`, `caelestia-cli` and `uwsm`.
   ```bash
   sudo pacman -S --needed - < packages/native.txt
   yay -S --needed - < packages/aur.txt
   ```
3. **Back up and copy the configs**
   ```bash
   tar czf ~/config-backup.tgz -C ~ .config .local
   cp -rT .config ~/.config
   cp -rT .local ~/.local
   ```
4. **Log in.** Log out, pick **Hyprland (uwsm)** in your display manager, and log in. The shell starts by itself
   (`caelestia shell start -d`). A wallpaper isn't included: set one from the launcher (`>wallpaper`) or in Settings.

### Optional features
- **Hackatime:** put your API key in `~/.wakatime.cfg` (`api_key = ...`), as the WakaTime/Hackatime setup does.
- **Google Calendar:** create an OAuth client of type "Desktop app" in the Google Cloud console with the Calendar and
  Tasks APIs enabled, save it as `~/.config/caelestia/gcal/client_secret.json`, then run `gcal auth`.
- **Reviews:** the review sites' addresses in `.local/bin/ysws-reviews` (and `windows/extension/` on Windows) are placeholders (`ari.example`, ...). Put in the
  real ones for the sites you review on, sign in to them in Brave, and turn the Reviews card on in Settings → Plugins.
- **Daily Tracker** (Arch only): asks every evening what you did, learned, missed and fucked up, and nags the next day until you
  write it. It needs `gtk4`, `libadwaita` and `python-gobject`
  (all in `packages/native.txt`). Turn it on with `systemctl --user enable --now daily-tracker`, or open it once with `daily-tracker`.
  A dashboard card above the clock shows your streak or the day you still have to write; click it to open.
  Entries stay in `~/.local/share/daily-tracker`, which this repo ignores.
- Every custom shell feature can be switched off in **Settings → Plugins** (`.config/caelestia/plugins.json`).

## Install on Windows 11

There is no prebuilt download yet, so the shell is built from source with MSYS2.

1. **Install the tools:** [MSYS2](https://www.msys2.org), and from winget: GlazeWM (3.10 or newer), PowerShell 7,
   Starship and JetBrainsMono Nerd Font.
2. **Build** in the MSYS2 UCRT64 shell, with GCC, CMake, Ninja, Python, Qt 6.12, FFmpeg, libqalculate and aubio
   installed (see [`windows/README.md`](windows/README.md#build)):
   ```bash
   git clone https://github.com/s-ajay-2010/caelestia-dots
   cd caelestia-dots/windows
   ./build.sh && tools/deploy.sh
   ```
3. **Install** from PowerShell, in the same `windows` folder:
   ```powershell
   powershell -ExecutionPolicy Bypass -File dist\setup\install.ps1
   ```
   It sets up the shell, GlazeWM, Windows Terminal and the prompt, starts the shell at sign-in, and keeps a backup of
   every file it replaces. `~\.local\share\caelestia\app\setup\restore.ps1` undoes all of it.
4. **Optional:** load `~\.local\share\caelestia\app\extension` as an unpacked extension in Brave for review counts, and
   run `caelestia.exe gcal auth` for Google Calendar. Details are in [`windows/README.md`](windows/README.md).

## Keys worth knowing

Hover does most things, but these help on Arch (all in `.config/hypr/variables.lua`). On Windows they live in
`~\.config\caelestia\keybinds.json`; the lock screen is Windows' own (`Win+L`) and the power menu is `Ctrl+Alt+End`.

| Keys | Does |
|---|---|
| `Super` (tap) | Launcher |
| `Super+Enter` | Terminal |
| `Super+Q` | Close window |
| `Super+1…9` / `Super+Shift+1…9` | Go to a workspace / move the window there |
| `Super+F` / `Super+T` | Fullscreen / toggle floating |
| `Super+Shift+S` | Screenshot: freeze the screen and pick a region |
| `Super+L` | Lock |
| `Ctrl+Alt+Delete` | Power menu |

## What's in the repo

| Path | What it is |
|---|---|
| `.config/quickshell/caelestia/` | The full shell QML (2.7.0 plus custom tabs, cards and settings pages) |
| `.config/caelestia/` | Shell settings and feature toggles |
| `.config/hypr/` | Hyprland (Lua) config |
| `.config/*` | Terminal, prompt, GTK/Qt, btop, Discord, Spotify and editor theming |
| `.local/bin/` | Helper scripts the shell calls (`gcal`, `ysws-reviews`, `caelestia-updates`, ...) and the `daily-tracker` command |
| `.local/lib/daily-tracker/` | The Daily Tracker app (its service is in `.config/systemd/user/`) |
| `.local/state/caelestia/scheme.json` | The active colour palette |
| `home/` | Files that live directly in `~`: Bash startup files and two boot scripts. The install steps don't copy them |
| `packages/` | Explicitly installed packages (`native.txt`, `aur.txt`) and GNOME interface settings |
| `description.md` | The look and behaviour of every panel, precisely enough to rebuild it elsewhere |
| `reference/layout/` | Exact position, size, font and colour of every element in nearly every panel (measured before the Daily Tracker card) |
| `reference/tokens.json`, `material-shapes.json` | Colours, sizes, curves and shape outlines as plain data |
| `reference/prototype/index.html` | The frame and main panels rebuilt in one web page; open it in a browser |
| `reference/PORTING.md`, `reference/windows/` | Plans and draft configs from before the Windows port existed. The real port and its configs are in `windows/` |
| `reference/screenshots/` | Pictures of the panels |
| `reference/fonts/` | Material Symbols Rounded (Apache-2.0) and Rubik (OFL) |
| `reference/caelestia-shell-2.7.0/`, `caelestia-lib-0.1.0/`, `m3shapes/` | Upstream C++ sources (GPL-3.0, GPL-3.0, Apache-2.0) |
| `session/preview-tools/` | Scripts that render panels in an isolated copy of the shell and export `reference/` data |
| `windows/` | The Windows 11 port: native shell, browser extension, installer and tests |

## Not included

- Credentials: Google Calendar client and sign-in, WakaTime key, logins, signing keys.
- Daily Tracker entries.
- `kairosd`, a focus timer that `.config/systemd/user/kairosd.service` starts. Skip that file if you don't have it.
- App data (browser, chat apps) and wallpapers. `reference/prototype` expects a wallpaper at `wallpapers/snep-1.jpg`.

## Credits and license

The shell is [Caelestia](https://github.com/caelestia-dots/shell) by soramane and contributors; this repo is my
customised copy of it. Licensed **GPL-3.0** (see `LICENSE`), like Caelestia. Bundled fonts and third-party code keep
their own licenses (the `LICENSE*` files next to them).
