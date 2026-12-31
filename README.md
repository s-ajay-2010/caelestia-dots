# dotfiles

Arch Linux + Hyprland + a customised [Caelestia](https://github.com/caelestia-dots) shell.

This `dots-arch` branch is the Linux setup. The `main` branch adds a native Windows 11 port of the shell.

**Read [`description.md`](description.md)** for the specification of the look and behaviour, written so that an AI agent can rebuild it on Windows.

| Path | What it is |
|---|---|
| `.config/quickshell/caelestia/` | The full shell QML (2.7.0 plus custom tabs, cards and settings pages) |
| `.config/caelestia/` | Shell settings and feature toggles |
| `.config/hypr/` | Hyprland (Lua) config |
| `.config/*` | Terminal, prompt, GTK/Qt, btop, Discord, Spotify and editor theming |
| `.local/bin/` | Helper scripts the shell calls |
| `.local/state/caelestia/scheme.json` | The active colour palette |
| `home/` | Files that live directly in `~` |
| `packages/` | Explicitly installed packages (`native.txt`, `aur.txt`) and GNOME interface settings |
| `reference/PORTING.md` | For a Qt port: which code moves to Windows unchanged, and what replaces the rest |
| `reference/layout/` | Exact position, size, font and colour of every element in every panel |
| `reference/fonts/` | Material Symbols Rounded (Apache-2.0) and Rubik (OFL) |
| `reference/tokens.json`, `material-shapes.json` | Colours, sizes, curves and shape outlines as plain data |
| `reference/prototype/index.html` | The frame and main panels rebuilt in one web page; open it in a browser |
| `reference/windows/` | GlazeWM and Windows Terminal configs |
| `reference/screenshots/` | Every panel |
| `reference/caelestia-shell-2.7.0/`, `caelestia-lib-0.1.0/`, `m3shapes/` | Upstream C++ sources (GPL-3.0, GPL-3.0, Apache-2.0) |
| `session/preview-tools/` | Scripts that render panels in an isolated copy of the shell and export `reference/` data |

## Left out on purpose

- Credentials: Google Calendar OAuth client and token, WakaTime key, `gh` login, signing keys
- Browser, Slack, Notion, Claude and other app data
- Wallpapers (the screenshots show a snow leopard photo; `reference/prototype` and `windows/tools/run-test.sh` expect one at `wallpapers/snep-1.jpg`)
- Personal data: screenshots use made-up notifications and events, and personal names and counts are pixelated

After restoring, the calendar needs `~/.config/caelestia/gcal/client_secret.json` and a new `gcal` sign-in, and Hackatime needs `~/.wakatime.cfg`.

## YSWS reviews
The Reviews tab and `.local/bin/ysws-reviews` read Hack Club YSWS
review queues. The review sites' addresses are placeholders (`ari.example`, `terra.example`, ...): put in the real ones
for the sites you review on before using them.

## License
GPL-3.0 (see `LICENSE`), because this repo contains a modified copy of the GPL-3.0 Caelestia shell. Bundled third-party
code and fonts keep their own licenses (the `LICENSE*` files next to them).
