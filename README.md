# caelestia-dots · Arch

My Arch Linux + Hyprland desktop, built on a customised [Caelestia](https://github.com/caelestia-dots/shell) shell.

> This is the **`dots-arch`** branch: the Linux setup I use every day. The [`main`](../../tree/main) branch is the
> same desktop plus a native **Windows 11** port of the shell.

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
- **Daily Tracker**: a check-in that asks every evening what you did, learned, missed and fucked up, and keeps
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

The panels are pictured and measured in [`description.md`](description.md). The pictures were taken before the Daily
Tracker card was added, so the dashboard clock is taller in them than it is now. (Notifications and calendar events in the
screenshots are made up, and personal names and counts are pixelated.)

## Install

Needs Arch Linux (or an Arch-based distro) and an AUR helper such as `yay`. These are my real configs, so back up
your own first: the steps below overwrite files in `~/.config` and `~/.local`.

1. **Get the files**
   ```bash
   git clone -b dots-arch https://github.com/s-ajay-2010/caelestia-dots ~/caelestia-dots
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
- **Reviews:** the review sites' addresses in `.local/bin/ysws-reviews` are placeholders (`ari.example`, ...). Put in the
  real ones for the sites you review on, sign in to them in Brave, and turn the Reviews card on in Settings → Plugins.
- **Daily Tracker:** asks every evening what you did, learned, missed and fucked up, and nags the next day until you
  write it. It needs `gtk4`, `libadwaita` and `python-gobject`
  (all in `packages/native.txt`). Turn it on with `systemctl --user enable --now daily-tracker`, or open it once with `daily-tracker`.
  A dashboard card above the clock shows your streak or the day you still have to write; click it to open.
  Entries stay in `~/.local/share/daily-tracker`, which this repo ignores.
- Every custom shell feature can be switched off in **Settings → Plugins** (`.config/caelestia/plugins.json`).

## Keys worth knowing

Hover does most things, but these help (all in `.config/hypr/variables.lua`):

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
| `reference/PORTING.md`, `reference/windows/` | Plans and draft configs for a Windows port. The port itself is on [`main`](../../tree/main) |
| `reference/screenshots/` | Pictures of the panels |
| `reference/fonts/` | Material Symbols Rounded (Apache-2.0) and Rubik (OFL) |
| `reference/caelestia-shell-2.7.0/`, `caelestia-lib-0.1.0/`, `m3shapes/` | Upstream C++ sources (GPL-3.0, GPL-3.0, Apache-2.0) |
| `session/preview-tools/` | Scripts that render panels in an isolated copy of the shell and export `reference/` data |

## Not included

- Credentials: Google Calendar client and sign-in, WakaTime key, logins, signing keys.
- Daily Tracker entries.
- `kairosd`, a focus timer that `.config/systemd/user/kairosd.service` starts. Skip that file if you don't have it.
- App data (browser, chat apps) and wallpapers. `reference/prototype` expects a wallpaper at `wallpapers/snep-1.jpg`.

## Credits and license

The shell is [Caelestia](https://github.com/caelestia-dots/shell) by soramane and contributors; this repo is my
customised copy of it. Licensed **GPL-3.0** (see `LICENSE`), like Caelestia. Bundled fonts and third-party code keep
their own licenses (the `LICENSE*` files next to them).
