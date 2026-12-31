# Caelestia desktop: full UI/UX specification

This document describes one specific desktop precisely enough for an AI agent to rebuild its look, motion and behaviour on **Windows 10/11**. The original is Arch Linux + Hyprland 0.57 + a customised Caelestia shell 2.7.0 (Quickshell / Qt 6.12 QML).

**How to use it**

- Sections 1–4 define the visual language. Build these as reusable tokens and components first.
- Sections 5–15 define each surface: geometry, content, colours, states, interactions.
- Sections 16–18 cover the tiling window manager, keybinds and app theming.
- Section 19 maps everything to Windows and gives a build order. Section 20 is the acceptance checklist.
- Numbers are the **values in effect on the live machine**, not upstream defaults, unless marked *(default, off here)*. Values marked ≈ are derived from layout maths.
- Real screenshots are in `reference/screenshots/` and shown in the matching sections. **Compare against them as you build.** Every panel has at least one image.
- When something is ambiguous, the source in this repo wins. Paths are given throughout; QML paths are relative to `.config/quickshell/caelestia/`, and C++ paths to `reference/caelestia-shell-2.7.0/`.

**Files made for the port**, so you do not have to extract things yourself:

| File | Use it for |
|---|---|
| `reference/layout/` | **Exact position, size, radius, font and colour of every element in every panel.** Open the matching file whenever you build a panel; this document covers what the numbers cannot |
| `reference/tokens.json` | Every colour, radius, spacing, font, curve, duration and panel size |
| `reference/material-shapes.json` | The Material shapes as SVG paths and radii |
| `reference/prototype/index.html` | A working web version of the frame, joints, jelly motion and main panels, written from this document. On the dashboard, frame, panel and card colours match the real screen to within 1/255. Its numbers are sample data |
| `reference/windows/` | GlazeWM and Windows Terminal configs |
| `reference/PORTING.md` | Only for a Qt port: what to keep, what to replace |

**Units.** All distances are logical pixels at 100% scale on a 1920×1080 screen. **Font and icon sizes are in points**, as Qt uses them: `px = round(pt × 96 / 72)` (12 pt = 16 px, 14 pt = 19 px). Forgetting this makes everything 25% too small; skipping the rounding makes text slightly too narrow.

---

## 1. The concept in one page

1. **The screen has a frame.** A single dark, translucent, blurred surface runs around the whole monitor: 60 px wide on the left (this is the bar) and 10 px on the top, right and bottom. The hole in the middle has 25 px rounded corners. Wallpaper and windows show through the hole.
2. **Everything grows out of the frame.** Panels (dashboard, launcher, notifications, volume, power menu, sidebar, quick settings, bar popouts) are not floating cards. They are the *same material* as the frame, slide out from behind an edge, and fuse with it through smooth concave fillets, like liquid. This is the signature effect. If it is missing, the result does not look like Caelestia.
3. **Panels are jelly.** While moving they stretch along their direction of travel and squash across it, then settle with a slight wobble.
4. **Material 3 Expressive.** Tonal palette generated from the wallpaper, large radii, pill buttons, morphing shapes (cookies, suns, gems, clovers), wavy progress bars, and springy overshoot on movement.
5. **Hover-first.** Push the mouse to the top edge for the dashboard, the right edge for volume and brightness, the bottom-right corner for quick settings. Hover a bar icon for its popout. No clicks needed.
6. **Quiet and dark.** Near-black neutral surfaces with a faint warm-violet tint, soft lavender primary, dusty pink tertiary. No window borders. No title bars. Text is off-white, never pure white.

![Empty desktop: bar, frame and wallpaper](reference/screenshots/01-desktop.jpg)

```
 60px bar            10px frame
┌────┬──────────────────────────────────────────────┐
│ ▲  │            ╲ dashboard ╱  (slides from top)   │ notifications (top-right)
│ ●  ├──────╮                          ╭────────────┤
│ ■  │      ╰──────────────────────────╯            │
│ ·  │                                              │
│    │  popouts      tiled windows             OSD  │ ← volume/brightness (right, centred)
│ T  │  grow from    (20px gap if only one)    power│ ← session menu (right, centred)
│ i  │  the bar                                     │
│ t  │                                              │
│ l  │           ╱ launcher ╲           ╱ quick     │ utilities (bottom-right)
│ ⏻  │          (slides from bottom)      settings  │
└────┴──────────────────────────────────────────────┘
```

---

## 2. Colour

### 2.1 Active palette (used by the shell)

Source: `.local/state/caelestia/scheme.json`. Scheme `dynamic`, flavour `content`, mode `dark`, generated from `wallpapers/snep-1.jpg` (a resting snow leopard in cool greys and violet-browns).

| Role | Hex | Typical use |
|---|---|---|
| `primary` | `#d0c0e2` | main accent: active items, clock dots, filled buttons |
| `onPrimary` | `#362b46` | – |
| `primaryContainer` | `#9b8dad` | – |
| `onPrimaryContainer` | `#312741` | – |
| `inversePrimary` | `#655976` | – |
| `secondary` | `#ccc3d2` | status icons, OSD fill, scrollbars |
| `onSecondary` | `#332e3a` | – |
| `secondaryContainer` | `#4a4451` | tonal buttons, tracks, selected rows |
| `onSecondaryContainer` | `#bbb2c1` | – |
| `tertiary` | `#e9bacb` | bar clock and logo, weekends |
| `onTertiary` | `#462734` | – |
| `tertiaryContainer` | `#b28797` | – |
| `onTertiaryContainer` | `#41222f` | – |
| `error` | `#ffb4ab` | power button, critical states |
| `onError` | `#690005` | – |
| `errorContainer` | `#93000a` | – |
| `onErrorContainer` | `#ffdad6` | – |
| `success` | `#b5ccba` | – |
| `onSuccess` | `#213528` | – |
| `successContainer` | `#374b3e` | – |
| `onSuccessContainer` | `#d1e9d6` | – |
| `surface` | `#141315` | frame and panels |
| `surfaceBright` | `#3a383b` | – |
| `surfaceContainerLowest` | `#0f0e10` | – |
| `surfaceContainerLow` | `#1c1b1d` | – |
| `surfaceContainer` | `#211f21` | cards |
| `surfaceContainerHigh` | `#2b292c` | – |
| `surfaceContainerHighest` | `#363436` | off toggles, switch tracks |
| `onSurface` | `#e6e1e4` | primary text |
| `onSurfaceVariant` | `#cbc4cd` | secondary text, inactive icons |
| `outline` | `#948f97` | tertiary text |
| `outlineVariant` | `#49454c` | separators |
| `inverseSurface` | `#e6e1e4` | OSD handle |
| `inverseOnSurface` | `#323032` | – |

Standard Material 3 pairing applies: text on `X` is `onX`.

**Important discrepancy.** The apps (terminal, GTK, btop, Hyprland borders, Spotify, Discord) still carry a palette from an older generator run, with slightly bluer accents: primary `#cac1eb`, onPrimary `#322c4d`, secondary `#c9c4d6`, tertiary `#ecb8d1`, onSurface `#e6e1e5`, surfaceContainer `#201f22`, outline `#938f98`. The two are almost indistinguishable side by side. On Windows, use the shell palette above everywhere for consistency.

### 2.2 Transparency model (essential)

Transparency is **on**: `base = 0.85`, `layers = 0.4`, blur on. There are two palettes in code:

- `palette.*`: the opaque colours above. Used for accents, text, icons, filled buttons.
- `tPalette.*`: translucent versions. Used for backgrounds.

Rules (`Scheme/colours.cpp`):

- **Layer 0** (`surface`, `background`, `surfaceDim`, `surfaceBright`, `inverseSurface`): same RGB, alpha **0.85**. This is the frame and every panel body.
- **Layer 1+** (`surfaceContainer*`, `outline*`, and so on): alpha **0.40**, with RGB brightened so it still reads on top of the panel:

```
lum(c)  = sqrt(0.299 r² + 0.587 g² + 0.114 b²)         // r,g,b in 0..1
offset  = 0.3 × (1 − 0.85) × (1 + wallpaperLum × 2.5)  // dark mode; wallpaperLum ≈ 0.313 here → ≈ 0.080
rgb'    = clamp(rgb × (lum + offset) / lum)
result  = rgba(rgb', 0.40)
```

`wallpaperLum` is the mean of `lum` over all wallpaper pixels. Ready-to-use results for this wallpaper (≈, ±2 per channel):

| Token | CSS value |
|---|---|
| `t.surface` (frame, panels) | `rgba(20,19,21,0.85)` over blur |
| `t.surfaceContainerLowest` | `rgba(36,34,39,0.40)` |
| `t.surfaceContainerLow` | `rgba(49,47,51,0.40)` |
| `t.surfaceContainer` (cards) | `rgba(54,51,54,0.40)` |
| `t.surfaceContainerHigh` | `rgba(64,61,65,0.40)` |
| `t.surfaceContainerHighest` | `rgba(75,72,75,0.40)` |
| `t.outlineVariant` | `rgba(94,89,98,0.40)` |

The visual result: panel = dark glass; card on a panel = slightly lighter glass with no border and no shadow.

### 2.3 Blur

The compositor blurs whatever is behind the shell and behind translucent windows: dual-Kawase, size 8, 2 passes, brightness 0.96, contrast 0.89, vibrancy 0.17, noise 0.012 (soft, roughly a 20–30 px Gaussian). **X-ray is on**, so blur samples the *wallpaper*, not the windows in between. On Windows this is good news: pre-blur the wallpaper once and draw it under the tint.

### 2.4 Shadow

- Frame and panels together cast one shadow, inward onto the wallpaper and windows, with no offset. **Draw it as black with `alpha = 0.25 × e^(−d/3)`**, where `d` is the distance in px from the edge: about 25% at the edge, 5% at 5 px, gone by 10 px. This is measured from the real screen. The code asks for 70% black with a 15 px blur, but Qt's effect spreads that out so far that copying those numbers into CSS or Direct2D looks much too heavy.
- Elevation levels for menus, toasts, dialogs and slider handles: `dp = [0,1,3,6,8,12][level]`; colour black 70%; blur `(5·dp)^0.7`; spread `−0.3·dp + (0.1·dp)²`; y-offset `dp/2`.
- Cards inside panels have **no** shadow.

### 2.5 Dynamic theming

Changing the wallpaper regenerates the palette with Material Color Utilities (variant `content`) and cross-fades every colour over 300 ms. Implement it with `material-color-utilities` (`SchemeContent`, dark, contrast 0) seeded by the wallpaper's top-scored colour. `success*`, the Catppuccin-style names (`mauve`, `peach`, ...) and `term0–15` are Caelestia extras harmonised towards the primary; hard-code them if needed.

---

## 3. Shape, spacing, type, motion

All values in sections 2 and 3, and the fixed sizes of every panel, are also in `reference/tokens.json`. Load that file instead of retyping the tables.

### 3.1 Tokens

| Token | Radius | Spacing / padding |
|---|---|---|
| extraSmall | 4 | 4 |
| small | 8 | 8 |
| medium | 12 | 12 |
| large | 16 | 16 |
| largeIncreased | 20 | 20 |
| extraLarge | 28 | 28 |
| extraLargeIncreased | 32 | 32 |
| extraExtraLarge | 48 | 48 |
| full | pill (height / 2) | – |

Common usage: panel body radius 28; panel padding 16; cards radius 16–28; gaps between cards 12; buttons are pills.
Padding on the side that touches the frame is reduced by the frame thickness: `16 − 10 = 6`. This keeps the *visual* inset at 16 everywhere.

### 3.2 Typography

| Role | Family | Large / Medium / Small (pt) | Weight |
|---|---|---|---|
| Headline | Google Sans Flex | 32 / 28 / 24 | 500 |
| Title | Google Sans Flex | 22 / 16 / 14 | 500 |
| Body | Google Sans Flex | 16 / 14 / 12 | 400 |
| Label | Google Sans Flex | 14 / 12 / 11 | 500, 500, 400 |
| Mono | CaskaydiaCove NF | 16 / 14 / 12 | 400 |
| Clock | Rubik | per use | 600 |
| Icon | Material Symbols Rounded | XL 36 / L 24 / M 18 / S 15 | 400 |

- **Default text is body small: 12 pt = 16 px**, colour `onSurface`.
- **Line heights matter**, because they set the height of nearly every row and card. Set them explicitly; browser and DirectWrite defaults differ by 1–3 px:

| Font | px size → line height |
|---|---|
| Google Sans Flex | 13→17, 15→19, 16→21, 17→22, 19→24, 20→26, 21→27, 29→37, 32→41, 37→47, 43→54, 64→81 |
| Material Symbols | 19→23, 20→24, 24→29, 32→39, 37→45, 41→50, 48→58 |
| Rubik | 24→29, 33→40, 37→44 |
| CaskaydiaCove | 16→19, 19→23 |

- Google Sans Flex is a variable font, included at `assets/google-sans-flex/`. Always set axis `ROND = 25` (slightly rounded terminals) and `opsz` = point size. Some numerals also set `wdth`: 110 for big stat numbers, 90 or 50 for condensed percentages, 30 for the lock clock.
- Icons: Material Symbols Rounded *variable*. Default axes `FILL 0`, `GRAD −25` in dark mode, `opsz` = point size (at least 20). **`FILL` animates 0 → 1 when an item becomes selected** (200 ms). Icons on buttons that cannot be selected are always filled.
- When a text or icon value changes, it fades out (150 ms), swaps, then fades in (200 ms).

### 3.3 Motion

Two families. **Spatial** animations (position, size, scale, radius of large things) overshoot. **Effects** animations (opacity, colour, small radii) never do.

| Name | Duration | cubic-bezier | Use |
|---|---|---|---|
| FastSpatial | 350 ms | `0.42, 1.67, 0.21, 0.90` | switches, small pops |
| **DefaultSpatial** | **500 ms** | `0.38, 1.21, 0.22, 1.00` | **the default for everything that moves**, including panels |
| SlowSpatial | 650 ms | `0.39, 1.29, 0.35, 0.98` | detaching popouts |
| FastEffects | 150 ms | `0.31, 0.94, 0.34, 1.00` | fade out |
| DefaultEffects | 200 ms | `0.34, 0.80, 0.34, 1.00` | fade in, hover |
| SlowEffects | 300 ms | `0.34, 0.88, 0.34, 1.00` | colour changes, scrim |
| Standard | 400 ms | `0.2, 0, 0, 1` | general |
| StandardAccel / Decel | 200–600 ms | `0.3,0,1,1` / `0,0,0,1` | exit / enter |
| Emphasized | 400 ms | two segments: `0.05,0, 0.133,0.06 → (0.1667,0.4)`, then `0.2083,0.82, 0.25,1 → (1,1)` | bar collapse, dismiss |
| EmphasizedAccel / Decel | – | `0.3,0,0.8,0.15` / `0.05,0.7,0.1,1` | window animations |

Standard size steps: small 200, normal 400, large 600, extraLarge 1000 ms. CSS `cubic-bezier()` accepts y > 1, so the spatial curves work directly in a web UI.

### 3.4 Material shapes

Many elements use Material 3 Expressive shapes and **morph** between them (500 ms, DefaultSpatial). Names used: Circle, Square, Slanted, Arch, Fan, Arrow, SemiCircle, Oval, Pill, Triangle, Diamond, ClamShell, Pentagon, Gem, Sunny, VerySunny, Cookie4/6/7/9/12Sided, Clover4Leaf, SoftBurst, Ghostish.

![All 35 shapes with their names](reference/screenshots/material-shapes.png)

**Shape data for any framework:** `reference/material-shapes.json` has every shape as an exact SVG path in a 1 × 1 box, plus 120 `radii` (distance from the centre, every 3° clockwise from 12 o'clock). To morph, interpolate the two `radii` lists and draw the result as a closed curve. Checked against the original code: all 24 shapes the shell uses match to within 0.4% of their size at rest. Halfway through a morph the outline differs by 0.8% on average and 9% at worst, which passes unnoticed in a 500 ms animation. (Boom, SoftBoom, Flower, Puffy, PuffyDiamond and the Pixel shapes need their `path`, but the shell does not use them.) In Qt, use the original library instead.

Geometry comes from AndroidX `MaterialShapes`; the Qt port is [soramanew/m3shapes](https://github.com/soramanew/m3shapes) (plain Qt, portable, copied to `reference/m3shapes/`). Morphing means interpolating matched rounded polygons, not cross-fading.

---

## 4. The blob frame (signature effect)

Source: `modules/drawers/{ContentWindow,PanelBlobs,Panels,Interactions}.qml`, `Blobs/shaders/blob.frag`, `Blobs/blobrect.cpp`.

### 4.1 Structure

One full-screen, click-through, always-on-top overlay per monitor renders, back to front:

1. A black scrim, opacity 0 → 0.5 (300 ms) while the power menu or a detached popout is open.
2. The **blob layer**: one signed-distance-field shader draws the frame *and* all panel backgrounds in a single colour, `rgba(20,19,21,0.85)`, with the shadow from 2.4 applied to the whole layer.
3. Panel contents and bar contents.

### 4.2 Geometry

- Frame = screen rect minus an inner rounded rect. Inner insets: left **60**, top/right/bottom **10**. Inner corner radius **25**.
- Panels = rounded rects, radius **28**, except corners near a joint (next section).
- Union with a **circular smooth-min**, radius `k = 20`:

```glsl
float smin(float a, float b, float k) {           // true circular fillet
    return max(k, min(a, b)) - length(max(vec2(k) - vec2(a, b), vec2(0.0)));
}
```

- Alpha = `1 − smoothstep(−fw, fw, sdf)` with `fw = fwidth(sdf)` for clean anti-aliasing.
- Result: where a panel meets the frame there is a concave fillet of about 20 px on each side. While a closed panel sits behind the edge, nothing bulges (the shader sinks the border; copy that code).
- Exception: sidebar and utilities do not blend with each other once the sidebar is open. They sit flush, and their touching corners go to radius 0.

**Corner fill (easy to miss, needed for clean joints).** The shader alone leaves a dent where a rounded panel corner meets the frame. Before drawing, the CPU squares every panel corner that is close to an edge (`Blobs/blobshape.cpp`, `applyCornerFill`):

```
k = 20;  S(x) = smoothstep(0, k, x)                  // 0 at x ≤ 0, 1 at x ≥ k
sdBox(p, box) = signed distance to a plain box: negative inside, positive outside

for each of the 4 corners of a panel:
    f = S(−sdBox(corner, frameInnerRect))             // 0 on or behind the frame, 1 when ≥ 20 px clear of it
    for each other panel that may blend with this one:
        d = sdBox(corner, otherPanel)
        f = min(f, max(S(d), S(−d)))                  // 0 on the neighbour's edge, 1 when 20 px away from it
    radius = max(28 × f, 2)
```

So a panel resting on the frame has near-square corners there, and the smooth-min makes the visible fillet. Its free corners keep 28. The value changes continuously while the panel slides.

`reference/prototype/index.html` implements all of 4.1 to 4.4 in one page of WebGL2: open it in a browser, press `1` to `4` to toggle panels, and add `?nofill` to see the fault that corner fill removes.

Port the shader as-is. It is plain GLSL and converts to HLSL/WGSL/WebGL2 easily. Up to 16 rects per frame.

### 4.3 Jelly deformation

Each panel tracks its own on-screen velocity and applies a 2×2 matrix to both its background and its content:

```
speed = |v| px/s;  ignore if < 5
stretch  = 1 + min(speed × deform/10000, 0.35)     // along the direction of motion
compress = 1 / stretch                             // across it
target   = R(θ) · diag(stretch, compress) · R(θ)ᵀ
spring to target: stiffness 200, damping 16, starting from identity
```

`deform` per panel: dashboard 0.10, launcher 0.10, session 0.20, sidebar 0.03, OSD 0.25, utilities 0.15 (0.10 with sidebar), popouts 0.15, notifications 0.15.

### 4.4 Panel open and close

Every panel has `offsetScale` (1 = closed, 0 = open), animated with DefaultSpatial (500 ms, overshoot):

- edge margin = `−(panelSize + 5) × offsetScale`
- content opacity = `1 − offsetScale`
- Content is created on open and destroyed once closed.

### 4.5 Triggers

| Panel | Hover | Drag | Other |
|---|---|---|---|
| Dashboard | top edge (10 px), within the panel's width ±25 px | down > 50 px | – |
| Launcher | *(off)* | up > 50 px from bottom centre | tap `Super`, click bar logo |
| OSD | right edge, within the OSD's height ±25 px | – | any volume/brightness change |
| Utilities | bottom-right, within its width | – | – |
| Session | – | left > 30 px from right edge | bar power button, `Ctrl+Alt+Del` |
| Sidebar | *(off)* | left > 80 px from right edge | `Super+Shift+Q` |
| Bar popouts | hover a bar item | – | – |

- Hover-opened panels close as soon as the pointer leaves the panel area. Shortcut-opened panels stay until the pointer enters and leaves, or they are toggled.
- Launcher, session and sidebar take focus; clicking outside or `Esc` closes them.
- OSD and session are mutually exclusive (custom tweak `singleRightPanel`): the OSD hides while the power menu is open.
- Stacking from the right edge inward: sidebar, then session, then OSD. Each pushes the next to the left.

### 4.6 Fullscreen

When a window goes fullscreen, the frame thickness, radius and shadow animate to 0 over 500 ms and the bar disappears. Only notifications and the OSD can still appear.

---

## 5. Bar (left, vertical, 60 px)

*Exact layout: `bar.txt` in `reference/layout/`.*

Source: `modules/bar/`. Screenshot: `reference/screenshots/bar-left-strip.png`.

Content column is **40 px** wide, centred, with 10 px either side. Top and bottom padding 16, gap between items 12. The bar has no background of its own; it *is* the frame. Top to bottom:

1. **Logo**: distro icon, 19 px, tinted `tertiary`. Click toggles the launcher. (On Windows use any monochrome logo; `components/Logo.qml` has the Caelestia mark as SVG paths.)
2. **Workspaces** (5.1)
3. flexible space
4. **Active window title** (5.2)
5. flexible space
6. **Tray**: icons 24 px in original colours, gap 8, no background. Left click activates; hover opens the menu as a popout. New icons scale in from 0.
7. **Clock**: `calendar_month` icon, then hour, minute and `am`/`pm` stacked and tightly spaced, all `tertiary`, about 13 pt. 12-hour, zero-padded (`08` / `17` / `pm`). Glyph width is tuned so the digit rows line up. No date, no seconds.
8. **Status icons**: pill, 40 px wide, `t.surfaceContainer`, vertical padding 12, icons 15 pt in `secondary`, gap 6. In order: Caps/Num lock (only while on; scales in from 0.5), network, Bluetooth, one icon per connected Bluetooth device (pulses while connecting), battery (filled; `error` colour at ≤ 20% on battery).
9. **Power**: `power_settings_new`, bold, `error` colour. Click opens the session menu.

**Scroll on the bar:** over workspaces = previous/next workspace; elsewhere in the top half = volume ±10%; bottom half = brightness ±10%.

### 5.1 Workspace switcher

- Pill container 40 px wide, `t.surfaceContainer`, padding 4, 4 px gap between cells. Shows **5** at a time; workspace 6 shows the group 6–10, and so on. Per monitor.
- Each cell: a 32 px slot holding a shape, and below it up to 5 icons (one per window, 15 pt, `onSurfaceVariant`) chosen by **app category**, not app logo.

| State | Shape | Scale of 32 px | Colour |
|---|---|---|---|
| Empty | Circle | 1/4 | `outlineVariant`, layered |
| Has windows | Square (rounded) | 1/3 | `onSurface` |
| Focused | **random** Material shape on every focus | 2/3 | `onPrimary` on the indicator |

- **Active indicator:** a `primary` pill behind the focused cell, covering its shape and window icons, which recolour to `onPrimary` exactly where the pill overlaps them (masked, so it is correct mid-animation).
- **Trail:** the pill's leading edge takes 500 ms and its trailing edge 750 ms, so it stretches between workspaces and catches up.
- Click a cell to switch. Click the focused one to toggle the special workspace.
- **Special workspace open:** the normal list scales to 0.8, fades to 0.5 and blurs; the list of special workspaces scales in over it (0.5 → 1) with a `tertiary` indicator. Icons: special `star`, communication `forum`, music `music_cast`, todo `checklist`, sysmon `monitor_heart`.

App-category icons: browser `web`, code/IDE `code`, text editor `edit_note`, chat/network `chat`, files `files`, terminal `terminal`, music `music_note`, video `videocam`, game `sports_esports`, graphics `photo_library`, settings `settings`, monitor `monitor_heart`, office `content_paste`, utility `build`. Fallback `terminal`. Full table: `utils/Icons.qml`.

### 5.2 Active window title

Category icon, then the title **rotated 90° clockwise** (reads top to bottom), body small, letter-spacing 1.4 px, `primary`. Elided to the free height. Titles cross-fade on change unless they differ by ≤ 2 characters (stops flicker from counters and spinners). With no window: icon `desktop_windows`, text "Desktop".

### 5.3 Popouts

*Exact layout: `popout-*.txt` in `reference/layout/`.*

| Active window | Wi-Fi |
|---|---|
| ![Active window popout (preview pixelated)](reference/screenshots/15-active-window-popout.jpg) | ![Wi-Fi popout (network names replaced)](reference/screenshots/17-wifi-popout.jpg) |

| Bluetooth | Battery |
|---|---|
| ![Bluetooth popout](reference/screenshots/16-bluetooth-popout.jpg) | ![Battery popout fused with the bar and the bottom frame](reference/screenshots/11-battery-popout.jpg) |

Hovering a bar item makes a blob bulge out of the bar beside it, vertically centred on that item and clamped to the screen. Padding 16, radius 28. The background extends 20% behind the bar so the join is seamless. A popout near the bottom, like the battery one, also fuses with the bottom frame. Moving to another item **morphs** the same blob to the new position and size (500 ms) while contents cross-fade.

| Popout | Width | Content |
|---|---|---|
| Active window | ≤ 400 | app icon, title (body medium), class (`onSurfaceVariant`), chevron button, then a **live window preview** up to 400×400, radius 12. The chevron detaches it into the window info panel (5.4). |
| Network | 320 | "Wireless" (medium weight), on/off switch, "N networks available", up to 8 networks (signal icon, lock, SSID, round link/unlink button; the active one is `primary`), then a full-width "Rescan networks" pill in `primaryContainer`. |
| Bluetooth | ≈ 330 | "Bluetooth" (medium weight), "Enabled" and "Discovering" switches (off = grey with a cross), "2 devices available (1 connected)", then one row per device: type icon, name, battery icon if connected, round link/unlink button (`primary` circle when connected), `delete` icon to forget it. Full-width "Open settings" pill in `primaryContainer`. |
| Battery | 250 | "Remaining: N%", time estimate, then a pill with 3 power profiles (`energy_savings_leaf`, `balance`, `rocket_launch`). A `primary` circle slides to the selected one. |
| Tray menu | 300 | app menu; rows are pills with hover state, separators 1 px `outlineVariant`, submenus slide in with a "Back" pill. |
| Lock status | – | Two lines: "Caps lock enabled" or "disabled", and the same for Num lock. |

**More popouts**

- **Wi-Fi password** (400 wide; replaces the Wi-Fi list when a secured network is chosen): card with a large `lock` icon, "Enter password", "Network: name", a password box (radius 16, 4 px `primary` border when focused, `error` when wrong) whose characters pop in as rounded squares, then "Cancel" and "Connect". It shows "Connecting..." or "Connection failed. Please check your password and try again.", and returns to the list on success.
- **Audio** (320 wide): radio lists "Output device" and "Input device", a volume slider with "Volume (60%)", and "Open settings". Reached from the volume or mic status icons, which are **off** here.
- **Keyboard layout** (320 wide): list of layouts, a divider, and the active one in `primary` with a `keyboard` icon. Its status icon is also **off** here.

![Keyboard layout popout](reference/screenshots/34-keyboard-layout-popout.jpg)

### 5.4 Window info panel

![Window info panel for the active window (app contents pixelated)](reference/screenshots/14-window-info.jpg)

Source: `modules/windowinfo/`. Opened with the chevron in the active-window popout. The popout **detaches from the bar**: the same blob glides to the middle of the screen while growing (650 ms, SlowSpatial) and becomes a free-floating panel that no longer touches the frame. The screen behind dims to 50% black. `Esc` or a click outside closes it.

Panel: 70% of the screen height (756 px), width follows the content (≈ 1710 px here), radius 28, padding 16, `t.surface`. Two columns, gap 12:

- **Left, preview:** a *live* view of the window at its own aspect ratio, radius 12. Below it, centred in 12 pt: `<title> on monitor <name> at <x>, <y>`. With no window: `web_asset_off` icon, "No active client", "Try switching to a window".
- **Right, about 470 px**, two cards (`t.surfaceContainer`, radius 16, gap 12):
  1. **Details** (fills the height). Centred title (16 pt, weight 500) and class (16 pt, `tertiary`), then a 1 px `secondary` line inset 32 px. Below, one row per property: icon, gap 12, text at 14 pt, row gap 8. Text is always `onSurface`; the icons vary in colour.
  2. **Actions.** "Move to workspace" with a `primary` chevron button (radius 12) that expands a 5 × 2 grid of workspace buttons (`tertiaryContainer`; the current one is grey and disabled). Under it, equal-width buttons with radius 12: **Float** (reads "Tile" when floating, and a **Pin** button appears beside it) in `secondaryContainer`, and **Kill** in `errorContainer` (`#93000a`).

| Row | Icon | Icon colour |
|---|---|---|
| Address | `location_on` | `primary` |
| Position | `location_searching` | `onSurface` |
| Size | `resize` | `tertiary` |
| Workspace | `workspaces` | `secondary` |
| Monitor | `desktop_windows` | `onSurface` |
| Initial title | `page_header` | `tertiary` |
| Initial class | `category` | `onSurface` |
| Process id | `account_tree` | `primary` |
| Floating | `picture_in_picture_center` | `secondary` |
| Xwayland | `gradient` | `onSurface` |
| Pinned | `keep` | `secondary` |
| Fullscreen state | `fullscreen` | `tertiary` |

On Windows: use the window handle for Address, executable name for class, and "Elevated: yes/no" in place of Xwayland.

---

## 6. Dashboard (top centre)

*Exact layout: `dashboard-*.txt` in `reference/layout/`.*

Source: `modules/dashboard/`. Opens on hover at the top edge. Panel padding 16 (6 at the very top). ≈ 871 px wide on the first tab; **width and height animate** when the tab changes.

### 6.1 Tab bar

Six equal-width tabs, icon (18 pt) above label: `dashboard` Dashboard, `queue_music` Media, `speed` Performance, `cloud` Weather, `timer` Hackatime, `rate_review` Reviews. Active = `primary` with filled icon; inactive = `onSurfaceVariant`. Below: a 3 px `primary` indicator with rounded top corners and the width of the tab's content, sliding at 500 ms, on a 1 px `outlineVariant` line. Scroll over the tabs or drag the page to switch.

### 6.2 Dashboard tab

![Dashboard tab](reference/screenshots/02-dashboard.jpg)

With a (paused) song loaded and the daily coding goal reached:

![Dashboard tab with cover art and a completed goal](reference/screenshots/26-dashboard-media.jpg)

Grid, 12 px gaps, all cards `t.surfaceContainer`:

```
┌─ Hackatime 275 ──────┬─ Reviews 340 ────────────┬─ Media 200 ─┐
│ ◔ ring   1h 24m      │  12          Site A   7  │  (cover)    │
│          40% of 1h   │  reviews     Site B   5  │  arc        │
├─ Clock 110 ─┬────────┴──────────────────────────┤  title      │
│     08      │   ‹        December 2026       ›  │  album      │
│    •••      │  Sun Mon Tue Wed Thu Fri Sat      │  artist     │
│     17      │   ...  today = sun-shaped blob    │  ⏮  ▶  ⏭   │
│    •••  42  │                                   │  bongo cat  │
│     PM      │                                   │             │
└─────────────┴───────────────────────────────────┴─────────────┘
```

- **Hackatime card** *(custom)*: radius 42, vertical padding 20. 64 px progress ring (stroke 8, `secondary` on `secondaryContainer`) with `timer` in the middle (`task_alt` once the goal is met). Right: coding time today in headline medium, weight 600, width 110, `primary`; below, "N% of Gh". Click opens its tab.
- **Reviews card** *(custom)*: radius 28. Left: big total (`primary`) over "reviews waiting". Right: compact list, name left and count right (`secondary`; `✓` in `tertiary` when 0). Error rows get a faint outline and "Sign in". Fades out at the bottom if longer.
- **Daily Tracker card** *(custom)*: 110 wide, 92 tall, radius 16, above the clock. When the day is blank: `edit_note` icon (`primary`) over "Write Thu". When yesterday was missed: `edit_calendar` and text both in `error`. Once written: the streak in headline medium (`primary`) over "day streak". Click opens the check-in and closes the dashboard.
- **Clock card**: 110 wide, radius 16. Rubik 28 pt weight 600: hour, `•••`, minute, `•••`, seconds, then AM/PM at 18 pt. Numbers `secondary`; dots and AM/PM `primary`. Lines overlap slightly (−40% of the font size). Everything is 80% of that size while the Daily Tracker card is above it.
- **Calendar card**: radius 28, padding 16. Header: round chevron buttons with month and year in title small, `primary` (click = today). The week starts on **Sunday** (follows the locale). Day names weight 500; weekend `tertiary`. Dates 12 pt `onSurfaceVariant`, weekend `tertiary`, other months at 40%. **Today** sits on a `primary` **Sunny** shape with the number in `onPrimary`. A 4 px `secondary` dot marks days with events *(custom)*. Scroll changes month: content slides 28 px and fades.
- **Day view** *(custom)*: clicking a date zooms the card open from that cell (scale 0.25 → 1 with fade; the month view fades and shrinks to 0.94). Header: back arrow, long date (`primary`), item count or "Free day", round `add` button. All-day items are 26 px pills. The timeline is 34 px per hour with faint hour lines and labels; events are blocks with radius 12, `primary` at 16% (28% on hover), and a 3 px `primary` bar on the left; a 2 px `error` line marks now. An empty day blurs the timeline and shows a big `add` button with "You don't have anything planned for this day". The add form has an Event/Task segmented toggle, title, start and end. Hovering an item shows a small delete button; clicking it opens the event in the browser.

  ![Calendar day view with sample events](reference/screenshots/32-calendar-day-view.jpg)

- **Media card**: 200 wide, radius 56 (very round). Cover art masked to a **Cookie12Sided** shape that **rotates once every 23.5 s** anticlockwise while playing. Over its top half, a 180° **wavy** progress arc (stroke 6, 8 waves, `primary`) whose wave travels while playing and goes flat when paused. Then title (title small, `primary`), album (`outline`), artist (`secondary`), centred and elided. Buttons: tonal round previous/next, wide filled play/pause. At the bottom the **bongo cat** GIF (`assets/bongocat.gif`), playing at `bpm / 300` speed from live beat detection.

**Toggles.** `.config/caelestia/plugins.json` switches each custom piece. With `hackatimeCard` off, a weather card shows (large icon, temperature, description). With `reviewsCard` off, a profile card shows (picture in a Pill shape, logo in a Gem, uptime in a ClamShell, and a "Hyprland..." thought bubble). With `trackerCard` off, the clock takes the whole column. With `wideCalendar` off, three vertical rings show CPU, RAM and disk.

### 6.3 Media tab (1000 × 320)

Song loaded, paused (lyrics replaced with sample text):

![Media tab with a song loaded](reference/screenshots/27-media-loaded.jpg)

Nothing playing:

![Media tab with nothing playing](reference/screenshots/03-media.jpg)

- Behind everything: 14 random Material shapes, 36–124 px, drifting at 4–18 px/s and slowly rotating while music plays. Colours: the container colours at 16% opacity (tertiary at 4%).
- Left (300): 200 px cover in a rotating **Cookie9Sided**, surrounded by a **radial visualiser** of 60 round-capped bars (`primary`, ≈ 4 px thick) that follow the rotating shape's outline. In silence each bar shrinks to a dot, leaving a dotted outline.
- Middle: title (22 pt), artist, album (`secondary`); **wavy seek bar** with elapsed and total time; row of shuffle, previous, wide play/pause, next, repeat. Paused: the progress line is flat and the play button is a full `primary` pill. Playing: the line ripples and the button tightens to radius 12 with a `pause` icon.
- Right (300): `lyrics` icon and "Lyrics" (16 pt), with a `more_vert` button on the right for backend, song match and time offset. Below, the synced lyrics at 14 pt, 8 px apart, wrapping: lines are `outline` (`onSurface` on hover); the **current line is `primary` with a soft `primary` glow** and scrolls to the middle over 600 ms. The list fades out at the top and bottom. Click a line to jump there. At the bottom, a tonal split button shows the player ("Cider") and opens a list of the others. While loading: a morphing shape and "Loading lyrics..."; if none: `sentiment_sad` and "No lyrics found".
- Nothing playing: ClamShell shape with `queue_music`, "Nothing playing", "Play something for it to show up here!".

### 6.4 Performance tab

![Performance tab](reference/screenshots/04-performance.jpg)

- Row 1: **CPU** and **GPU** hero cards (400 wide, radius 28). Top left: ring with icon, label in the accent colour, device name. Bottom left: thermometer and temperature with a progress bar. Bottom right: a 100 px shape that **changes with load**: Cookie4Sided < 40%, Sunny < 80%, SoftBurst ≥ 80%, with the percentage inside in condensed type. Accents: CPU `primary`, GPU `secondary`. With no supported GPU detected, as on this machine, the CPU card fills the whole row.
- Row 2: **Storage** (radius 48, 270° gauge, `secondary`, disk selector), **Network** (390×220, radius 28, scrolling dual sparkline with 15–20% fill; download `tertiary`, upload `secondary`; download, upload and total rows), **Memory** (radius 12, 270° gauge, `tertiary`).
- Right: **Battery tank** (150 wide, full height, radius 16): fills from the bottom with `secondary`; text recolours exactly at the fill line; time left and big percentage at the bottom.

### 6.5 Weather tab (840 wide)

![Weather tab (city name replaced)](reference/screenshots/05-weather.jpg)

City (28 pt, 600) and long date; sunrise and sunset on the right. Hero card (radius 56): 108 pt icon in `secondary`, 56 pt temperature in `primary`, description. Three 60 px cards: humidity, feels like, wind. Then 7 equal forecast cards (day, date, icon, `min / max`). Data: Open-Meteo.

### 6.6 Hackatime and Reviews tabs *(custom, 840 wide)*

![Hackatime tab](reference/screenshots/06-hackatime.jpg)

![Reviews tab](reference/screenshots/07-reviews.jpg)

- **Hackatime:** title 28 pt with "today · 8:17 PM", 96 px percentage ring on the right. Main card: 48 pt time, "coded today", stats (left today, top project), daily goal stepper and 2/4/6/8 h pills. Below, up to 5 project rows (40 px, radius 12) with name, 6 px bar and hours.
- **Reviews:** title, last update, 48 pt total, refresh button. 3-column grid of radius-28 cards: 40 px tinted icon circle, site name in the accent colour, 32 pt count, and stage chips (26 px pills). Accent: ≥ 50 `primary`, 1–49 `secondary`, 0 `tertiary`, failed `error`.

---

## 7. Launcher (bottom centre)

*Exact layout: `launcher-*.txt` in `reference/layout/`.*

![Launcher](reference/screenshots/08-launcher.jpg)

Source: `modules/launcher/`. **632 px wide** (600 + 2×16). Search bar at the **bottom**, results grow **upward**. Height follows the results with the spring curve.

- **Search bar:** pill, `t.surfaceContainer`, ≈ 48 px high, `search` icon left, clear button right, placeholder `Type ">" for commands`.
- **Results:** at most **4** rows (57 px high, gap 8). Icon ≈ 33 px, name (14 pt), description (12 pt, `outline`). A filled `primary` heart marks favourites.
- **Selection:** `onSurface` at 8%, radius 16, slides between rows (500 ms). First row preselected. Search is fuzzy.
- **Keys:** ↑/↓, `Ctrl+J/K`, `Ctrl+N/P`, `Tab`/`Shift+Tab`, `Enter`, `Esc`.
- **No results:** `manage_search` icon, "No results", "Try searching for something else".

Commands, with `>` prefix. Same row layout, with a Material icon instead of an app icon:

| Command | Icon | Action |
|---|---|---|
| Calculator (`>calc `) | `calculate` | live result as you type; Enter copies |
| Scheme (`>scheme `) | `palette` | list with a two-tone colour dot, check on the current |
| Wallpaper (`>wallpaper `) | `image` | carousel, see below |
| Random | `casino` | random wallpaper |
| Light / Dark | `light_mode` / `dark_mode` | switch mode |
| Shutdown / Reboot / Logout | `power_settings_new` / `cached` / `exit_to_app` | runs immediately |
| Lock / Sleep / Settings | `lock` / `bedtime` / `settings` | – |

| Commands (`>`) | Schemes (`>scheme `) |
|---|---|
| ![Launcher commands](reference/screenshots/28-launcher-commands.jpg) | ![Colour scheme picker](reference/screenshots/29-launcher-schemes.jpg) |

**Calculator:** a single row with the `function` icon, the formatted expression and result, and a `tertiary` button that widens on hover to show "Open in calculator".

![Calculator result](reference/screenshots/30-launcher-calculator.jpg)

**Scheme list:** each row has a round swatch, left half `surface` and right half `primary` of that scheme, with the flavour as title and the scheme as subtitle.

**Mode switch:** the list fades and shrinks to 0.9 (200 ms), swaps, and grows back.

**Wallpaper carousel:**

![Wallpaper carousel](reference/screenshots/31-launcher-wallpapers.jpg)

The panel widens and shows an odd number of 280×157 thumbnails (up to 9), radius 16, file name below. The centre one is at 100% with a shadow, the others at 80%. Moving through it **live-previews** the wallpaper and the whole colour scheme; `Esc` reverts, `Enter` keeps.

---

## 8. OSD (right edge, centred)

*Exact layout: `osd.txt` in `reference/layout/`.*

![Volume and brightness sliders](reference/screenshots/09-osd.jpg)

Source: `modules/osd/`. ≈ 52 × 344. Two vertical sliders, **30 × 150**, gap 12: volume, then brightness. (Microphone slider is off.)

- Track: pill, layered `surfaceContainer`. Fill from the bottom: `secondary`. Handle: 30 px circle, `inverseSurface` (light), with the icon in `inverseOnSurface` and a small shadow.
- While changing, the icon shrinks out and becomes the **number** (0–100), then returns 500 ms after the last change.
- Icons: `volume_up` / `volume_down` / `volume_mute` / `no_sound`; `brightness_1` … `brightness_7` by level.
- Opens on any change or on hover, hides 2 s after the last change. Scroll adjusts by 10%.

## 9. Session menu (right edge, centred)

*Exact layout: `session.txt` in `reference/layout/`.*

![Power menu with Log out focused and the screen dimmed](reference/screenshots/13-power-menu.jpg)

Source: `modules/session/`. ≈ 102 wide. Column of **80 × 80** buttons, gap 16: `logout`, `power_settings_new`, **the kurukuru GIF** (`assets/kurukuru.gif`, 80 px, 0.7× speed), `downloading` (hibernate), `cached` (reboot). The rest of the screen dims to 50% black.

- Default: `t.surfaceContainer`, radius 20. Focused: `secondaryContainer`, radius **28**. Pressed: radius 12. Radius animates. Icon ≈ 31 pt.
- Opens with logout focused. Arrows move, `Enter` runs, `Esc` closes. No confirmation dialog.

---

## 10. Notifications

Source: `modules/notifications/`, `components/widgets/notifs/`.

| Collapsed: single, critical, group | First one expanded |
|---|---|
| ![Three collapsed notification cards](reference/screenshots/20-notifications.jpg) | ![An expanded notification with actions](reference/screenshots/21-notification-expanded.jpg) |

**Popups** grow from the top-right corner as part of the frame: 430 wide, cards 408, gap 12. The blob's height follows the content. Exact layout: `reference/layout/notifications*.txt`.

- **Heights:** collapsed single card 69. Collapsed group: 24 padding + 25 header + 20 per line + 4 between lines (two messages = 93). Expanded: 24 padding + 25 header + 4 + 21 title + 4 + body (21 per line) + 12 + 38 buttons (three body lines = 191).

- **Grouped by app.** Card: radius 16, padding 12, `t.surfaceContainer`; critical = `secondaryContainer`.
- **Avatar** 42 px circle: the notification image with a 20 px app badge, or the app logo (fitted so it fills the circle well), or a symbol guessed from the title (`screenshot_monitor`, `update`, `download`, `screen_record`, ...). Critical without an image uses a SoftBurst shape in `primary`. Progress is a 2 px `primary` ring.
- **Collapsed, single:** title (`onSurface`) with relative time (`outline`) and `expand_more` on the first line, one elided line of body (`onSurfaceVariant`) below. The app name is hidden.
- **Collapsed, group:** the first line is the app name (`onSurfaceVariant`), time and a **count pill** (`2 ⌄`, 25 high, `t.surfaceContainerHigh`). Below it, one line per message (up to 3): title in `onSurface`, then the start of the body in `onSurfaceVariant`, on the same line.
- **Critical:** the whole card turns `secondaryContainer`, the avatar becomes a `primary` SoftBurst. Title `onSecondaryContainer`, body and time `secondary` (so the title is dimmer than the body), count pill `primary` with `onPrimary`, buttons `secondary` with `onSecondary`. An expanded critical *group* goes back to the normal card colour.
- **Symbol from the title** (lower case, first match wins): reboot `restart_alt`, recording `screen_record`, battery `power`, screenshot `screenshot_monitor`, welcome `waving_hand`, "time" or "a break" `schedule`, installed `download`, update `update`, "unable to" `deployed_code_alert`, profile `person`, file `folder_copy`. Otherwise `chat`, or `priority_high` when critical. Avatar colours: `secondaryContainer` with `onSecondaryContainer`.
- **Time:** `now`, `5m`, `2h`, `3d`.
- **Expanded:** the app name fades in on the first line and the title slides down to make room; the chevron rotates 180°. Then the full Markdown body (bold is only slightly heavier than normal text) and a row of pill buttons (38 high, `t.surfaceContainerHighest`, text `onSurfaceVariant`) 4 px apart: a round close button, the app's actions sharing the width, and a round copy button (turns into `inventory` for 3 s). Neighbouring cards are pushed down and the whole blob grows (500 ms).
- **Gestures:** drag sideways to dismiss (> 30% of the width, or a flick > 1000 px/s); drag down or right-click to expand; middle-click to dismiss. Hovering pauses the timer.
- Timeout 5 s (2 s in fullscreen). New cards slide in from the right; dismissed ones leave the way they were swiped, and the rest spring up.

### 10.1 Sidebar

*Exact layout: `sidebar.txt` in `reference/layout/`.*

| With notifications | Empty |
|---|---|
| ![Sidebar with sample notifications, quick settings docked below](reference/screenshots/25-sidebar.jpg) | ![Empty sidebar](reference/screenshots/24-sidebar-empty.jpg) |

*Rendered from the real QML in a preview window with sample notifications.*

Source: `modules/sidebar/`. Opens with `Super+Shift+Q` or by dragging left from the right edge. The sidebar and the quick settings panel (section 11) slide in together and form **one full-height slab, 430 px wide**. The frame's inner edge simply moves in from 10 px to 440 px, keeping its 25 px rounded corners, so there is no separate panel outline. The two parts meet flush, with no fillet between them.

- **Top part:** one card (`t.surfaceContainerLow`, radius 16, inner padding 12) that takes all the height left above quick settings. Title: "N notifications" or "Notifications", label large (14 pt), `outline`.
- **List:** the same grouped cards as the popups, 8 px apart, newest group first. Expanded groups stay open while the sidebar is closed and reopened. Low-urgency cards use dimmer text; critical ones keep the `secondaryContainer` fill. In an expanded group with several messages, each message becomes its own nested card (radius 12) with its avatar on the left and its own buttons.
- **Clear button:** floats over the bottom-right corner of the list, 12 px in. 56 px, `primary`, radius 16, `clear_all` icon, elevation 3 (4 on hover). It dismisses the notifications one after another in a quick cascade, each sliding out sideways, then shrinks away.
- **Empty:** the dino image and "All up to date!" (24 pt), both in `outlineVariant`, centred, fading in over 1 s.
- **Divider:** a 1 px `outlineVariant` line, 16 px above and below, separates the list from the quick settings cards.
- Opening the sidebar closes any popups. Clicking outside closes it.

### 10.2 Toasts

*Exact layout: `toasts.txt` in `reference/layout/`.*

**Toasts** (system events such as charging, device changes, Caps Lock): bottom right, 406 wide, up to 4 stacked. Icon tile, title, message. Info = `surface`; success, warning and error use their own container colours. 1 px border at 30%, elevation 3. They pop in from scale 0 and shrink to 0.7 on exit. Click to dismiss.

![Info, success, warning and error toasts](reference/screenshots/33-toasts.jpg)

| Type | Background | Icon tile | Text |
|---|---|---|---|
| Info | `surface` | `surfaceContainerHigh` | `onSurface` |
| Success | `successContainer` | `success` | `onSuccessContainer` |
| Warning | `secondary` | `secondaryContainer` | `onSecondary` |
| Error | `errorContainer` | `error` | `onErrorContainer` |

What triggers one (all on, except "Now playing"):

- **Power:** "Charger plugged in" / "unplugged". Battery at 20% "Low battery", 10% "Did you see the previous message?", 5% "Critical battery level: PLUG THE CHARGER RIGHT NOW!!" (error). At 3%: "Hibernating in 5 seconds", and it does.
- **Audio:** output or input device changed ("Now using: ...").
- **Keys:** Caps Lock, Num Lock, keyboard layout.
- **Modes:** Do not disturb, game mode, VPN connected, disconnected or failed, settings reloaded.

They are hidden while a window is fullscreen.

---

## 11. Utilities / quick settings (bottom right)

![Quick settings](reference/screenshots/10-utilities.jpg)

Source: `modules/utilities/`. 430 wide, three cards (408 wide, radius 16, `t.surfaceContainer`, padding 16, gap 12). Exact layout: `reference/layout/utilities.txt`. It also docks below the sidebar when that is open.

1. **Keep awake:** round `coffee` icon (55 px circle, 32 px icon, `secondaryContainer`), title (19 px) and status (16 px, `onSurfaceVariant`: "Normal power management" or "Preventing sleep mode"), switch. When on, the circle turns `secondary` with an `onSecondary` icon, an "Active since 08:17 pm" `primary` chip slides in and the card grows from 87 to 130 px.
2. **Screen recorder:** round `screen_record` icon, status ("Ready"), split button (Fullscreen / Region / with sound; 40 high, inner corners 6), and an expandable recordings list. The title is cut to "Screen reco…" while the wide button is shown. While recording: pulsing red `REC` pill, elapsed time, pause and stop.
3. **Quick toggles:** the heading "Quick toggles", then one row of 46 px high pill buttons, 8 px apart, sharing the width: `wifi`, `bluetooth`, `mic`, `settings`, `gamepad` (game mode), `notifications_off` (DND), `restart_alt` *(custom: restart shell)*. On = `primary` with a filled `onPrimary` icon and **radius 12**; off = `t.surfaceContainerHighest` pill with an outlined `onSurfaceVariant` icon. `settings` and `restart_alt` are plain buttons: never "on", always filled. A `vpn` toggle also exists but stays hidden until a VPN is set up. Pressing one widens it by 24 px while its neighbours give way.

**Recordings list** (inside the recorder card): a `list` icon, "Recordings" and an `unfold_more` button that grows the list from 72 to 240 px high (about 2 rows, then 7). Each row (34 high): "Recording at 12/29/26 12:11 am", then play, open folder and a red `delete_forever`. Deleting asks first: the whole panel dims 50% black, following its fused outline, and a dialog pops in ("Delete recording?", Cancel / Delete). Empty: `scan_delete`, "No recordings found".

Game mode turns off animations, blur, shadows, gaps and rounding.

---

## 12. Settings window ("Nexus")

*Exact layout: `settings-*.txt` in `reference/layout/`.*

![Settings window](reference/screenshots/12-settings.jpg)

Source: `modules/nexus/`. Opens as a normal, resizable window: 70% of the screen height, 16:9 (≈ 1344 × 756), minimum 800 × 500, background `t.surface`.

- **Left third:** search bar, then the page list. Items are grouped; within a group they sit 4 px apart as **connected rows** (outer corners 28, inner corners 4), with 12 px between groups. Each has a round icon tile, title and small description. The current page is `secondaryContainer` with radius 32 on all corners and a `primary` icon tile.
- **Right:** the content sits in a rounded inset made with the same blob technique (radius 16, 12 px border). Page title 22 pt. Switching pages fades and slides 28 px in the direction of travel.
- **Rows** (`common/*.qml`): connected rectangles 2 px apart, `t.surfaceContainer`, first/last radius 28, others 4. Kinds: toggle, slider, stepper, select (split button), navigation (chevron), info. Label 12 pt, subtext 11 pt `outline`.
- **Pages:** Wallpaper & style, Network, Connected devices, Audio, Updates *(custom)*, Plugins *(custom: switches for every custom feature)*, Panels, Apps, Services, Language & region, About (animated logo).
- **Sub-pages** slide in 96 px from the right with a fade (back: from the left) and get a round back button.
- *Custom:* there is no fade at the top and bottom of scroll areas, and touchpad scrolling is 3× faster.

### 12.1 Pages

| Plugins | Taskbar |
|---|---|
| ![Plugins page](reference/screenshots/35-settings-plugins.jpg) | ![Taskbar page](reference/screenshots/36-settings-taskbar.jpg) |

| Status icons | Services |
|---|---|
| ![Status icon list editor](reference/screenshots/37-settings-status-icons.jpg) | ![Services page](reference/screenshots/38-settings-services.jpg) |

![Wallpaper page](reference/screenshots/39-settings-wallpapers.jpg)

*In these images the window background is opaque; on the real desktop it is 85% with blur.*

| Page | Contents |
|---|---|
| Wallpaper & style | wallpaper preview; buttons to **Wallpapers** (Browse, Random, a large featured image, then a grid of 4 per row, grouped by folder) and Colours ("Page under construction"); switches for wallpaper, transparency, blur, dark theme |
| Network | Wi-Fi switch, 5 strongest networks, show all (filter chips: Saved, Secured, 5 GHz, 2.4 GHz), saved networks, add network, Ethernet, VPN list with ping. Detail pages: signal, security, IP, gateway, MAC, auto-connect, DHCP or manual IP, Forget and Disconnect |
| Connected devices | Bluetooth switch, saved devices, pair new device, discoverable, pairable. Detail: connect, forget, trusted, blocked, wake, battery, address |
| Audio | output and input sliders with mute, device lists (the active one has a `primary` icon circle and a check), per-app volumes |
| Updates *(custom)* | status card ("12 updates available · 340 MB to download"), refresh, **Update all**, progress bar; "Restart to finish updating" list; searchable package list, each with old → new version and its own Update button |
| Plugins *(custom)* | one switch per custom feature, plus "Reviews settings" (which queues show, notifications, check interval) |
| Panels | a sub-page each for Dashboard, Taskbar, Launcher, Sidebar, Utilities and OSD: enabled, show on hover, drag distance, and which parts appear |
| Apps | default terminal, audio, player and file manager; favourites; all apps. App page: favourite, hidden, ID, command, and *(custom)* **Uninstall**, which first lists what will be removed |
| Services | notification and toast settings, refresh intervals, lyrics source, default player, volume and brightness steps, visualiser bars, GPU type |
| Language & region | UI language, weather city search *(custom)*, temperature, wind *(custom)*, data units, 12/24-hour clock, seconds, date order *(custom)*, first day of week *(custom)* |
| About | animated logo (spins two turns into place while unblurring, then the stars pop in), system and version info |

**Controls seen here**

- **Stepper:** three joined parts, `−`, number, `+`; outer ends round, inner corners 4. Holding a button repeats, faster and faster (400 ms down to 50 ms). The number can be typed.
- **List editor** (status icons): rows with a `drag_indicator` handle, name, switch and red bin. While dragged, a row lifts (elevation 3), turns `primaryContainer` with radius 16, follows the pointer with rubber-band resistance at the edges, and leaves a faint `primary` slot behind. Disabled rows are at 50%.
- **"Add entry"** is a row that **grows into a dialog**: the row's own background detaches, glides to the centre and expands (radius 32, elevation 4). It holds a selectable list (chosen = `tertiaryContainer` with a check) with Cancel and Add.
- **Grid popup button:** a small rounded button whose popup buds out of it as a blob.

### 12.2 File dialog

*Exact layout: `file-dialog.txt` in `reference/layout/`.*

![File dialog with sample files](reference/screenshots/41-file-dialog.jpg)

Source: `components/filedialog/`. Used for profile pictures, wallpapers and saving. A window of 1500 × 800 (minimum 850 × 480), built like the settings window: the frame around the file area is a blob border (radius 20).

- **Left, 230 px:** "Files", then Home, Desktop, Documents, Downloads, Music, Pictures, Videos. Current = `secondaryContainer` pill with a filled icon.
- **Top:** back, up, a path bar where each folder is a pill (the current one is `primaryContainer`), and a `visibility` toggle for hidden files (`Ctrl+H`).
- **Grid:** 140 px cells, large icons or thumbnails, names wrapped. Selected = `primaryContainer`, radius 20. Hidden files at 50%. Changing folder cross-fades.
- **Bottom:** a pill with "No selected file" or `"name" | size | type`, then Select (or Save) and Cancel.
- **Typing** anywhere raises a search box out of the bottom border as a blob; when saving it is always open as "Save as". Arrow keys move, `Enter` opens or accepts, `Esc` deselects, then cancels.
- **Empty folder:** `folder_open` on a Ghostish shape, "This folder is empty". Clicking it repeatedly makes it increasingly annoyed, and after 16 clicks it closes the dialog ("You win. I'm out.").

---

## 13. Lock screen

![Lock screen, idle](reference/screenshots/22-lock.jpg)

![Lock screen while typing, with notifications](reference/screenshots/23-lock-typing.jpg)

*These two images were rendered from the real QML in a preview window with sample data. The layout is exact; the entrance animation is not shown.*

Source: `modules/lock/`. The current screen, bar included, blurs heavily behind a centred card (a Gaussian of about 36 px sigma, with the edges extended outward so that they do not darken): 70% of the screen height, 16:9 (1344 × 756), radius 42, `surface` at 85%. Its shadow is a little tighter than the frame's: about 17% black at the edge, 6% at 3 px, gone by 6 px. Inner padding 16. Exact layout: `reference/layout/lock.txt`.

**Entrance:** a small rounded square with a `lock` icon scales up while spinning (350 ms), then expands into the full card as the icon fades and the content scales in from 0. Unlocking plays the reverse.

Three columns: about 391 px, 450 px and 391 px, 40 px apart. Cards are `t.surfaceContainer`, 12 px apart. Radii are uneven on purpose: 48 for weather, 12 for the fetch card, 28 for media and resources.

**Left**

- **Weather** (radius 48), centred: description, then the temperature (48 pt, weight 600, `primary`) beside its icon (`secondary`), "Feels like", "High • Low".
- **Fetch** (radius 12), in mono: a `primary` tile with `>`, then `caelestiafetch.sh`. Below, the distro logo in `primary` next to `WM`, `USER`, `UP` and `BATT` lines. At the bottom, a row of 28 px rounded swatches with the terminal colours, as many as fit (7 here).
- **Media** (radius 28): title (`primary`), artist, then previous and next (46 px circles) around a wider 86 × 46 play pill. Idle: "Nothing playing", "Try playing some music!", and all three buttons disabled. While playing, the cover fills the card behind a 70% `surface` tint.

**Centre.** The items are packed 20 px apart and the whole stack is **centred vertically**; it does not spread over the height. Extra space: 16 above the clock, 36 above and 21 below the picture.

- **Clock:** very condensed (`wdth` 30). Hours are huge (≈ 168 pt, `primary`). Minutes sit at the top right (≈ 91 pt, `secondary`) with an **AM/PM tile** below them, so together they match the height of the hours.
- **Date** in capitals: `WEDNESDAY • 30 DEC`, 16 pt, weight 600.
- **Profile picture** in a large **ClamShell** shape (≈ 315 px wide). With no picture set, as here, it shows a `person` icon.
- **Password pill** (≈ 44 px high): state icon left, "Enter your password" (`outline`), round arrow button right. On the first key the pill **widens** to 360 px and the button **morphs from a circle to a `primary` Arrow shape**. Each character pops in as a **random Material shape** (21 px) and, 180 ms later, shrinks into a 14 px dot. Clicking the left icon reveals the text.
- **Message line** below: errors in `error`, flashing twice, or key-lock notes such as "Num lock is ON.".

**Right**

- **Resources** (radius 28): CPU in a Pentagon (`primaryContainer`), RAM in a Slanted square (`onTertiary` with `tertiary` text), disk in a Gem (`secondaryContainer`). Each **fills like liquid** to its percentage, with a wavy surface. The liquid is `secondary` at 30% (CPU), `tertiary` at 30% (RAM) and `secondary` at 40% (disk), with 4 waves of 3 px amplitude. The numbers are 43 px, weight 500, `wdth` 50. The CPU temperature sits in a 52 px circle overlapping the pentagon at the upper right, and becomes a red SoftBurst above 90 °C.
- **Notifications** (radius 12, bottom-right corner 28): "3 notifications" (or "Notifications") in mono, then the grouped cards from section 10, always collapsed, without the chevron and one step lighter (`t.surfaceContainerHigh`). When empty: the dino image and "No notifications", both in `outlineVariant`.

Idle: lock at 3 min, screen off at 5 min, sleep at 10 min. Playing audio prevents all of them.

---

## 14. Screenshot capture and editor

Source: `modules/overlays/`, `components/annotation/`. The overlay covers **every monitor**, above everything, and takes the keyboard. The screen is frozen at the moment of capture and fades in over 300 ms. In this setup every screenshot opens the editor and sends no notification.

### 14.1 Selecting

![Selecting a region](reference/screenshots/18-screenshot-select.jpg)

- Everything dims with 40% black. The pointer is a crosshair.
- **Toolbar:** a blob grows down from the **top edge**, centred, ≈ 54 px high. Unlike the rest of the shell it is *opaque* `secondaryContainer` (`#4a4451`), with bottom radius 48 and wide concave fillets (`k = 32`) into the screen edge, and a soft shadow (black 40%). It slides out of the way while you drag.
- Contents: `screenshot_region` icon, "Drag to select a region", then three buttons: `my_location` (crosshair guide lines, off by default), `select_window_2` (window snapping, on by default), `close`.
- **Toolbar buttons** are wide pills (≈ 62 × 46, 4 px apart). Normal = `primaryContainer`; active = `primary` with **radius 12**.
- **Window snapping:** windows get a 1 px `primary` outline that follows their real corner radius and is hidden where other windows cover them. The one under the pointer fills with `primary` at 20%; a click selects it. Dragging selects freely.
- **Selection:** stays at full brightness with a 1 px `primary` border and a `W x H` tag in `primary` at its bottom-right corner. The tag moves outside when the selection is small.
- Right-click clears the selection. `Esc` cancels.

### 14.2 Editing

![Annotation editor with the pencil selected](reference/screenshots/19-screenshot-editor.jpg)

As soon as a region is chosen, the toolbar widens (500 ms) into the editor. The selection gains **handles**: round dots on the corners and short pills on the sides, all `primary`. `Ctrl`+drag moves the region.

Toolbar, left to right, with 1 px dividers between groups:

| Tool | Icon | Keys |
|---|---|---|
| Move / select | `drag_pan` | V, S |
| Pencil *(default)* | `edit` | 1, P, D |
| Highlighter | `ink_highlighter` | 2, H |
| Line | `diagonal_line` | 3, L |
| Arrow | `line_end_arrow` | 4, A |
| Rectangle | `rectangle` | 5, R |
| Ellipse | `circle` | 6, E, C, O |
| Text | `insert_text` | 7, T |
| Counter (1, 2, 3...) | `counter_1` | 8, N |
| Blur | `blur_on` | 9, B |
| Pixelate | `grain` | 0, X |
| Undo / Redo | `undo` / `redo` | Ctrl+Z / Ctrl+Shift+Z, Ctrl+Y |
| Close | `close` | Esc |
| **Copy** / **Save** | `content_copy` / `check` | filled `primary` pills with text |

**Options bar:** a second, narrower blob hangs below the toolbar and fuses with it. It slides back up for the Move tool, which has no options. Its content cross-fades per tool:

- **Pencil, highlighter, line, arrow:** colour swatches, then `line_weight` with a stepped slider from 1 to 10.
- **Rectangle:** the same, plus a fill toggle and a corner-radius slider (0–20). **Ellipse:** the same, plus the fill toggle.
- **Text and counter:** text colour, background colour, size slider (8–96). Text adds a background toggle and radius.
- **Blur and pixelate:** one strength slider with `wand_shine`.

**Swatches:** 16 px dots in `primary`, `secondary`, `tertiary`, `error` (default) and a custom colour marked `more_horiz`. The selected one morphs into a **VerySunny** shape with a matching 2 px `primary` outline around it. The custom one makes the options bar detach, glide to the middle of the screen and grow into an OKLCH colour picker.

**Selected annotations** get a dashed 2 px `primary` outline, radius 12, and support `Delete`, `Ctrl+C`, `Ctrl+V` and `Ctrl+D` (duplicate). Double-click text to edit it. If the selection covers the toolbar, the toolbar moves to the bottom edge.

`Print` captures the whole screen and opens the same tools in a normal window titled "Annotate".

### 14.3 Colour picker

*Exact layout: `colour-picker.txt` in `reference/layout/`.*

![Colour picker](reference/screenshots/40-colour-picker.jpg)

Source: `components/controls/ColourPicker.qml`. A 400 px wheel: a 16 px hue ring around a triangle (white at the top, black at the bottom, full colour at the right), in **OKLCH**, so equal steps look equal. Round handles with a 3 px outline grow while dragged. On the right: a large swatch in the chosen colour with its hex code and copy button, then RGB, HSL and OKLCH pills, each with a copy button, and up to 8 recent colours.

## 15. Wallpaper

Fill and crop, per monitor. Changes cross-fade over 600 ms. The desktop clock and the background visualiser exist but are off. No desktop icons.

---

## 16. Shared component behaviour

- **State layer** (every clickable thing): overlay in the content colour at 8% on hover (200 ms). On press, a ripple at 10% grows from the pointer (600 ms) and fades (300 ms). Cursor becomes a hand.
- **Buttons:** pill → radius 8 while pressed → radius 12 when toggled on. Kinds: filled (`primary`), tonal (`secondaryContainer`), text. Disabled = `onSurface` at 10%, text at 38%. In a button row, the pressed one widens 24 px and squeezes its neighbours.
- **Switch:** 51 × 30 pill; `primary` when on. The handle stretches 1.2× while pressed, and the icon inside **morphs between a cross and a tick**.
- **Slider:** thick track split by a gap around a 4 px vertical handle; filled part `primary`, rest `secondaryContainer`, inner ends nearly square, a 4 px dot at the far end. The handle grows while pressed.
- **Split button:** left half (action) and round right half (menu) with a 2 px gap; the chevron rotates 180° and the right half becomes a full circle when open.
- **Menu:** `surfaceContainerLow`, radius 16, elevation 2, unfolds vertically (scale-y 0.1 → 1). The selected item is `tertiaryContainer` with radius 12.
- **Loading:** a `primary` shape cycling SoftBurst → Cookie9 → Pentagon → Pill → Sunny → Cookie4 → Oval, one every 650 ms with a spring, spinning throughout.
- **Scrollbar:** 4 px, `secondary`, only visible while scrolling or hovered.
- **Progress bars:** the filled part and the rest are separated by a 4 px gap, with a small dot at the far end. Indeterminate: two segments chase each other along the track (straight) or a growing and shrinking arc that spins (circular).
- **Radio button:** 20 px ring with an 8 px dot, `primary` when chosen.
- **Text cursor:** 1.5 px, `primary`, glides to its new position in 150 ms and fades as it blinks every 500 ms.
- **Text field:** outlined, radius 8, label floats into the border; 2 px `primary` when focused.

---

## 17. Window management

Hyprland, **dwindle** (binary-split) tiling. `.config/hypr/hyprland-gui.lua` loads last and overrides `variables.lua`; these are the results.

| Property | Value |
|---|---|
| Space reserved by the frame | 60 left, 10 top/right/bottom |
| Gap, only one window | **20** px to the frame on every side |
| Gap, several windows | **5** px to the frame, **4** px between windows (2 each) |
| Corner radius | **15** px |
| Border | **none** |
| Opacity | **0.90** for all windows, focused or not, with blur behind. Exceptions (opaque): image viewers and editors, video editors, 3D apps, Discord, games |
| Shadow | 15 px, very faint (`inversePrimary` at 6%) |
| Title bars | none |
| Focus | follows mouse |
| Resize | drag any window edge |
| Monitors | 1080p 100 Hz (left), 1080p 60 Hz laptop (right) |

**Animations.** Open: 500 ms EmphasizedDecel (grow in). Close: 300 ms EmphasizedAccel. Move/resize: 600 ms Standard. Workspace switch: 500 ms Standard **horizontal slide** with a 20 px gap between workspaces. Special workspace: 400 ms EmphasizedDecel, vertical slide of 15% with fade. Fades: 600 ms.

**Floating, centred:** file dialogs and volume control 60×70%, system settings 70×80%, small tools 50×60%, properties and rename dialogs. **Picture-in-picture:** quarter of the screen height, pinned bottom-right with a 3% margin.

**Special workspaces** are overlays that drop over the current workspace: `special` (scratch), `sysmon` (btop), `music` (Cider/Spotify), `communication` (Discord/WhatsApp), `todo` (Todoist). Matching apps always open there; toggling launches the app if it is not running.

**Touchpad:** natural scrolling; 3-finger horizontal swipe switches workspace; 4-finger up/down opens and closes the special workspace; 3-finger down sleeps the machine.

### Keybinds

| Keys | Action |
|---|---|
| tap `Super` | launcher |
| `Super+1…0` / `Super+Shift+1…0` | go to / move window to workspace |
| `Super+Alt+1…0` / `+Shift` | go to / move to workspace *group* (tens) |
| `Super+scroll`, `Super+PgUp/PgDn`, `Ctrl+Super+←/→` | previous / next workspace |
| `Super+arrows` / `Super+Shift+arrows` | focus / move window |
| `Super+-` `=` (`+Shift` for height) | resize 10% |
| `Super+LMB` / `RMB` (or `Super+Z` / `X`) | drag / resize |
| `Super+Q` / `T` / `F` / `Shift+F` / `P` | close / float / fullscreen / maximise / pin |
| `Ctrl+Super+\` / `Super+Alt+\` | centre / picture-in-picture |
| `Alt+Tab` | cycle windows |
| `Super+,` / `U` / `Shift+,` | group (tabs) / ungroup / lock group |
| `Ctrl+Super+S`, `Super+Tab`, `M`, `D`, `R` | special, system monitor, music, chat, todo |
| `Super+Return` `B` `V` `E` `N` `S` `C` `A` | terminal, browser, VS Code, files, Notion, Slack, Claude, Amp |
| `Ctrl+Alt+V` | volume mixer |
| `Super+K` / `Super+Shift+Q` | show all panels / sidebar |
| `Ctrl+Alt+Del` / `Super+L` / `Super+Shift+L` | power menu / lock / sleep |
| `Ctrl+Alt+C` | clear notifications |
| `Print`, `Super+Shift+S` | screenshot screen / region, opens the editor |
| `Ctrl+Alt+R`, `Super+Alt+R`, `Super+Shift+Alt+R` | record screen, with sound, region |
| `Super+Shift+C` / `V` / `Super+.` | colour picker / clipboard history / emoji |
| `Ctrl+Super+Space`, `Super+Space` | play-pause, stop |
| `Super+Shift+M` | mute |
| `Super+Alt+S`, `Ctrl+Super+Shift+↑` / `Ctrl+Super+Shift+↓` | move window into / out of the special workspace |
| `Super+Shift+scroll`, `Super+Shift+PgUp/PgDn`, `Ctrl+Super+Shift+←/→` | move window to previous / next workspace |
| `Ctrl+Super+scroll` | jump 10 workspaces (one group) |
| `Super+Alt+arrows` | resize 10% (same as `-` and `=`) |
| `Ctrl+Super+Alt+\` | resize to 55 × 70% of the screen and centre |
| `Shift+Alt+Tab` | cycle windows backwards |
| `Ctrl+Alt+Tab` (`+Shift` = backwards) | cycle tabs in a window group |
| `Super+Shift+Alt+S` | same as `Super+Shift+S` |
| `Super+Alt+V` | delete entries from the clipboard history |
| `Ctrl+Shift+Alt+V` | type out the newest clipboard entry (for apps that block paste) |
| `Super+Alt+L` | start the shell if it died, then lock |
| `Ctrl+Super+Shift+R` | stop the shell |
| `Super+Alt+F12` | send a test notification |
| `Ctrl+Super+Alt+R` | restart the shell |

**Hardware keys** (all work on the lock screen): volume up/down ±10% (also unmutes, capped at 100%), mute, mic mute, brightness ±10%, play/pause, next, previous, stop. Volume and brightness keys show the OSD.

**Behaviour details**

- Resize, workspace-step and window-cycle keys repeat while held (250 ms delay, 35 per second).
- The launcher opens on *release* of `Super`, and only if no other key was pressed in between.
- `Super+K` toggles launcher, dashboard, OSD and quick settings together.
- Shell panels do not open over a fullscreen window.
- Workspaces come in groups of 10. `Super+3` goes to the 3rd workspace *of the current group*, so from workspace 14 it goes to 13.

`Super+←/→` is bound **twice** in the source, to window focus *and* to previous/next track, so both fire. Treat this as an accident: keep focus, and use media keys for tracks.

---

### Command line

The same actions are available from the `caelestia` CLI, which is useful as a list of what a port should expose: `shell start|restart|stop|log|ipc`, `toggle <special workspace>`, `scheme list|get|set|random`, `wallpaper get|set|random`, `screenshot [region]`, `record start|stop|toggle|pause|resume`, `clipboard pick|delete`, `emoji pick`. IPC targets: `drawers`, `nexus`, `lock`, `notifs`, `toaster`, `mpris`, `brightness`, `audio`, `gameMode`, `idleInhibitor`, `wallpaper`, `hypr`.

---

## 18. Apps

- **Terminal** (foot): JetBrains Mono Nerd Font 12 pt, padding 25, background at 78% with blur, beam cursor 1.5 px, 10 000 lines, no title bar. Shell: fish.
- **Prompt** (starship, `.config/starship.toml`): minimal and symbol-based. Left: `◄ duration`, then `◎` (bright yellow; `○` purple on error). **Right-aligned:** directory (italic blue, `⌂`, 2 levels), git branch and status glyphs, language versions, battery, time. Starship runs on Windows and reads the same file, but its right-aligned prompt (`right_format`) is not supported in PowerShell. Use Nushell, fish in WSL, or Cmd with Clink; otherwise move those modules into `format`.
- **On open:** fastfetch with colour blocks. `ls` is `eza --icons --group-directories-first -1`; `cd` is zoxide.
- **btop:** theme in `.config/btop/themes`, transparent, rounded, braille graphs.
- **Toolkits:** GTK `adw-gtk3-dark` recoloured with the palette; Qt style Darkly; icons **Papirus-Dark**; UI font Adwaita Sans 11. Cursor size 24 (configured as `bibata-cursors`, but that theme is not installed, so the default shows).
- **Discord:** Midnight theme with palette colours (`.config/vesktop/themes`). **Spotify:** Spicetify `color.ini`. **Editors:** palette themes for Zed and Neovim in `.config/`.
- **Clipboard and emoji picker** (fuzzel): centred box, JetBrains Mono 17 pt, 15 rows, radius 10, 2 px `primary` border at 47%, background at 87%.

Terminal colours, as a **Windows Terminal** scheme:

```json
{
  "name": "Caelestia",
  "background": "#141315", "foreground": "#E6E1E5",
  "cursorColor": "#C9C4D6", "selectionBackground": "#C9C4D6",
  "black": "#353434",  "brightBlack": "#AC9FA9",
  "red": "#BB6BFF",    "brightRed": "#CC8EFF",
  "green": "#FFBAC2",  "brightGreen": "#FFD2D5",
  "yellow": "#FFDCF2", "brightYellow": "#FFF0F6",
  "blue": "#9EA8D8",   "brightBlue": "#B8C0DD",
  "purple": "#BC9CE7", "brightPurple": "#D0B3F1",
  "cyan": "#9DCEFF",   "brightCyan": "#BAE0FF",
  "white": "#E8D3DE",  "brightWhite": "#FFFFFF"
}
```

Profile defaults: `"font": {"face": "JetBrainsMono Nerd Font", "size": 12}`, `"opacity": 78`, `"useAcrylic": true`, `"padding": "25"`, `"cursorShape": "bar"`. The unusual mapping (green is pink, red is violet) is intentional: it follows the wallpaper.

---

## 19. Building it on Windows

This section is design guidance and has **not been tested on a Windows machine**. Check tool options against their current documentation.

### 19.1 Recommended stack

| Part | Recommendation | Why |
|---|---|---|
| Shell | **Qt 6 (≥ 6.11) QML + C++** app | The QML in this repo becomes most of the UI, and the blob shader, m3shapes and curves carry over |
| Tiling | **GlazeWM** (3.10 or newer) | Opacity on *all* windows, separate gaps for a single window, hidden title bars, focus follows mouse, WebSocket IPC for the bar |
| Terminal | Windows Terminal + PowerShell 7 or fish in WSL | Same colours, 78% opacity |

**Ready-made configs:** `reference/windows/glazewm-config.yaml` holds the gaps, opacity, corners, rules and keybinds of section 17, and `reference/windows/terminal-settings.json` the terminal. GlazeWM's own parser accepts the first; neither has been used on Windows yet.

What GlazeWM does differently:

- **Split direction** is manual (`Win+,` in the config), while Hyprland splits the longer side by itself. To get that back, let the shell send `set-tiling-direction` over IPC on each focus change: horizontal if the focused window is wider than tall, otherwise vertical.
- **No window animations.** Open, close, move and workspace slides (17) are lost. Workspaces switch instantly; the bar's trailing pill still shows the change.
- **No tabs or mouse binds.** The shell's keyboard and mouse hook can add `Win+drag` and `Win+scroll`.

**komorebi** splits automatically and has some animations, but its transparency applies only to *unfocused* windows, so the 90% look on the focused window is lost. Its licence also covers personal use only.

**Quickshell does not run on Windows.** Keep the QML components and replace the `Quickshell.*` imports with your own module of the same API. The C++ behind the `Caelestia.*` imports is in `reference/`, and most of it is plain Qt. **`reference/PORTING.md` lists every import, which files need no change, and what replaces the rest.** The shell is GPL-3.0, so a distributed port must be too.

A web stack (Tauri/WebView2, or Zebar) also works: WebGL2 for the blob layer, CSS for the rest. Start from `reference/prototype/index.html`, which already has the frame, bar, dashboard, launcher, OSD and session menu with sample data. Expect higher memory use and more work on click-through. Ready-made bars such as YASB cannot do the fused frame.

### 19.2 Windows techniques

- **Overlay:** one borderless window per monitor with per-pixel alpha, `WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST`. Click-through depends on how you draw:
  - *Layered window* (`WS_EX_LAYERED` with `UpdateLayeredWindow`): Windows passes the mouse through wherever alpha is 0. But the shadow is not alpha 0, and the whole window is uploaded on every frame, which is slow at full screen.
  - *GPU swap chain* (Qt Quick, WebView2, DirectComposition): there is no per-pixel hit-testing. Limit the window with `SetWindowRgn` to the frame and open panels, or toggle `WS_EX_TRANSPARENT` from a low-level mouse hook. Prefer the toggle: a region also cuts off drawing, so it has to include the shadow.
  - Returning `HTTRANSPARENT` from `WM_NCHITTEST` is not enough: it only passes clicks to windows of the same thread.

   Drop `NOACTIVATE` while the launcher, session menu or a text field needs the keyboard.
- **Reserved space:** register app bars (`SHAppBarMessage`) of 60 px left and 10 px on the other sides, and the GlazeWM config expects this, because it adds its gaps to the remaining work area. Hide the taskbar.
- **Blur:** DWM acrylic fills whole rectangles and cannot follow the blob outline. Render a **pre-blurred copy of the wallpaper** inside the blob shader, then the 85% tint. Thanks to x-ray blur (2.3) this matches the original.
- **Windows' own look:** `DWMWA_BORDER_COLOR = DWMWA_COLOR_NONE`; `DWMWA_WINDOW_CORNER_PREFERENCE = DWMWCP_ROUND` gives 8 px, and 15 px is not available without clipping, so accept 8. Both need Windows 11; on Windows 10 windows keep square corners and a thin border. Opacity 0.90 through `SetLayeredWindowAttributes` (alpha 230) or the window manager's transparency option; skip games, video and GPU-heavy apps.
- **`Super` tap:** needs a low-level keyboard hook that fires on key-up only if nothing else was pressed, and suppresses the Start menu. The same hook must also stop Start from opening after ordinary shortcuts: GlazeWM swallows the second key, so Windows sees a lone `Win` press. Sending an unassigned key such as `0xE8` while `Win` is down prevents it.
- **Reserved keys:** `Win+L` always locks Windows and `Ctrl+Alt+Del` cannot be captured. Map the power menu to `Ctrl+Alt+End` or similar. Many other `Win+` keys need the hook to override the system.
- **Lock screen:** the secure lock screen cannot be replaced. Build section 13 as an optional idle screen that calls `LockWorkStation()`; never collect the Windows password in it.
- **Special workspaces:** GlazeWM has none. The config uses five extra named workspaces, and pressing the key again goes back. That replaces the screen instead of dropping over it.

### 19.3 Data sources

| Feature | Linux source | Windows equivalent |
|---|---|---|
| Media, seek, cover | MPRIS | `GlobalSystemMediaTransportControlsSessionManager` |
| Volume, devices | PipeWire | Core Audio (`IAudioEndpointVolume`, `IMMDeviceEnumerator`) |
| Visualiser, beat | cava, aubio | WASAPI loopback + FFT: 60 bars, 50 Hz–10 kHz, noise reduction 0.85 |
| Brightness | brightnessctl, ddcutil | WMI `WmiMonitorBrightnessMethods`; DDC/CI via Dxva2 |
| Notifications | D-Bus server | `UserNotificationListener` (needs package identity and user consent) |
| Wi-Fi / Bluetooth | NetworkManager, BlueZ | `Windows.Devices.WiFi` or WLAN API / `Windows.Devices.Bluetooth` |
| Battery, power mode | UPower | `Windows.System.Power`, power mode API |
| CPU, GPU, temperatures | procfs, sensors | PDH counters, LibreHardwareMonitor |
| Workspaces, titles | Hyprland IPC | GlazeWM IPC (WebSocket, port 6123) + `SetWinEventHook` |
| Window preview | screencopy | DWM thumbnails |
| Screenshot, record | grim, recorder | `Windows.Graphics.Capture` |
| Apps for the launcher | .desktop files | Start Menu `.lnk` files + AppsFolder |
| Weather | Open-Meteo | the same |
| Calendar, Hackatime, Reviews | `.local/bin/gcal`, `ysws-reviews`, REST | port the Python scripts; replace the keyring and browser-cookie parts |

### 19.4 Fonts to install

| Font | Where |
|---|---|
| Google Sans Flex | in this repo: `.config/quickshell/caelestia/assets/google-sans-flex/` |
| Material Symbols Rounded, **variable** version | in this repo: `reference/fonts/` |
| Rubik, variable | in this repo: `reference/fonts/` |
| CaskaydiaCove and JetBrainsMono Nerd Font | [nerdfonts.com](https://www.nerdfonts.com/font-downloads) |

The static Material Symbols files cannot animate `FILL`. In a web UI load the font from the file with `@font-face` and `url()`: browsers ignore `FILL` on fonts loaded with `local()`. Use [Papirus](https://github.com/PapirusDevelopmentTeam/papirus-icon-theme) where an app has no icon.

### 19.5 Build order

1. Tokens and palette from `reference/tokens.json`, both transparency formulas, fonts, animation curves.
2. Overlay window with the blob frame, blurred wallpaper and shadow. **Get this right before anything else**, and compare it with the prototype.
3. One dummy panel with open/close, corner fill, fillets and jelly deformation.
4. Bar: clock, status pill, power, then workspaces with the trailing indicator.
5. Tiling, gaps, opacity, keybinds.
6. OSD, launcher, session menu.
7. Bar popouts with morphing.
8. Dashboard: first tab, then Media, Performance, Weather.
9. Notifications, sidebar, utilities, toasts.
10. Wallpaper switching with live theming; settings window.
11. Custom extras: Hackatime, Reviews, calendar day view.

---

## 20. Acceptance checklist

- [ ] The frame is one continuous surface: 60 px left, 10 px elsewhere, 25 px inner corners, wallpaper blurred through it.
- [ ] Panels join the frame with smooth concave fillets, with no seam, no overlap line and no double shadow.
- [ ] Panels overshoot slightly and wobble like jelly when they open.
- [ ] Closed panels leave no bulge on the edge, and joints have no dent (corner fill).
- [ ] The shadow is faint: gone 10 px from the edge.
- [ ] The dashboard opens by touching the top edge with the mouse, and closes on leaving.
- [ ] The workspace pill stretches when moving; the focused workspace gets a new random shape every time.
- [ ] Icons change from outlined to filled when selected.
- [ ] The window title in the bar is rotated 90° clockwise.
- [ ] Cards are translucent grey on dark glass, with no borders or shadows.
- [ ] The cover art is a rotating cookie shape under a wavy arc that moves with playback.
- [ ] The OSD handle turns into a number while adjusting.
- [ ] A single window has a 20 px gap; several windows have 5 px outside and 4 px between.
- [ ] No window borders or title bars; windows are 90% opaque.
- [ ] Changing the wallpaper recolours everything in a 300 ms fade.
- [ ] Default text is 16 px (12 pt), not 12 px.
- [ ] The cat, the kurukuru and the dino are present.
- [ ] `>` in the launcher shows commands; `>wallpaper ` previews wallpapers and colours live.
- [ ] Toasts use four distinct colour treatments.
- [ ] Settings rows join into groups: large outer corners, 4 px inner ones.
- [ ] "Add entry" grows into a dialog instead of opening a separate one.
