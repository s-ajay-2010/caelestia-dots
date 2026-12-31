# Exact layout of every panel

Each file lists the visible elements of one panel, measured in the running shell (1920×1080, 100% scale). Use them for positions, sizes, corner radii, fonts and colours. Use `description.md` for behaviour, states and motion.

```
- StyledRect 32,174 54×54 r27 secondaryContainer
  - MaterialIcon 43,182 32×39 "screen_record" icon 32px w400 onSecondaryContainer ink 32×39
- StyledText 98,179 125×24 "Screen recorder" GSF 19px w400 onSurface ink 122×24
```

| Part | Meaning |
|---|---|
| `32,174 54×54` | Left, top, width, height in px, from the top left of the panel. Indented items use the same origin, not their parent's |
| `r27`, `r[12 12 28 12]` | Corner radius; four values go clockwise from top left |
| `secondaryContainer`, `t.surfaceContainer`, `onSurface 10%` | Colour token (`t.` = translucent), from `tokens.json` |
| `shape Pentagon` | Outline from `material-shapes.json`, stretched to the box |
| `GSF 19px w400` | Google Sans Flex, pixel size, weight. `icon` is Material Symbols Rounded and the text is the icon name |
| `ink 122×24` | Size of the text itself. The height is the line height, or several lines of it |
| `centred`, `right`, `elided` | Text alignment in its box; cut off with an ellipsis |
| `wdth`, `FILL`, `spacing` | Font axes and letter spacing, only where they differ from the defaults |
| `rot`, `opacity` | Rotation around the centre (the box is given unrotated); opacity |
| `scale 0.25` | Drawn at that scale. `x,y` is then the scaled corner, but the size is unscaled |

**Order is paint order:** later lines are drawn on top. One exception: text and icons on the lock screen's resource shapes and on the calendar's "today" shape are drawn above the shape even if listed before it.

**Not in the files:** the panel's own background and rounded joints (description.md 4), curves drawn by code (`WavyLine`, `CircularProgress`, `WavyTopRect`, visualiser bars: only their box is given), image contents, hover states.

## Files

| Panel | Files | Top left on screen |
|---|---|---|
| Bar | `bar` | 0,0 |
| Dashboard | `dashboard-main`, `-media-empty`, `-performance`, `-weather`, `-hackatime`, `-reviews`, `-day` (calendar day view) | centred, 9 from the top |
| Launcher | `launcher-apps`, `-commands`, `-schemes`, `-wallpapers`, `-calculator` | centred at the bottom |
| Volume/brightness, power menu | `osd`, `session` | right edge, centred |
| Notifications | `notifications` (collapsed), `notifications-expanded` (with a group), `notifications-expanded-single` (one normal, one critical) | 1480,10 |
| Sidebar, quick settings, toasts | `sidebar`, `utilities`, `toasts` | right edge |
| Bar popouts | `popout-battery`, `-bluetooth`, `-network`, `-audio`, `-kblayout`, `-lockstatus` | beside the bar |
| Lock screen card | `lock` | 288,162 |
| Settings | `settings-wallpaper`, `-plugins`, `-panels`, `-dashboard`, `-taskbar`, `-services`, `-language` | window |
| File dialog, colour picker | `file-dialog`, `colour-picker` | window |

Content is sample data. Names of networks and devices, and the city, were replaced.

To see a file as a picture, run this from the repo root and open the result in a browser: `python3 session/preview-tools/render-layout.py reference/layout/utilities.txt 1480 571 out.html`
