"""Keeps the window floating, on top and on every workspace under Hyprland.

Other desktops just get a normal window. Nothing here touches the user's config:
the calls only affect our own window while it is open.
"""

import json
import os
import subprocess


def _hyprctl(*args: str) -> str:
    if not os.environ.get("HYPRLAND_INSTANCE_SIGNATURE"):
        return ""
    try:
        done = subprocess.run(["hyprctl", *args], capture_output=True, text=True, timeout=3)
    except (OSError, subprocess.TimeoutExpired):
        return ""
    return done.stdout


def _find(app_id: str) -> dict | None:
    try:
        clients = json.loads(_hyprctl("clients", "-j"))
    except ValueError:
        return None
    ours = (c for c in clients if c.get("class") == app_id and c.get("pid") == os.getpid())
    return next(ours, None)


def prepare(app_id: str, take_focus: bool) -> None:
    """Set how our next window opens: floating, opaque, and maybe without focus.

    A pop-up must not take the keyboard. You are probably typing somewhere else, and
    those keystrokes would land in the diary instead.
    """
    pattern = "^" + app_id.replace(".", "\\\\.") + "$"
    no_focus = "false" if take_focus else "true"
    _hyprctl(
        "eval",
        f'hl.window_rule({{ name = "daily-tracker", match = {{ class = "{pattern}" }}, '
        f"float = true, center = true, opaque = true, no_initial_focus = {no_focus}, no_follow_mouse = {no_focus} }})",
    )


def bring_up(app_id: str, stay_on_top: bool, take_focus: bool) -> bool:
    """Raise the window, pinned over every workspace or not. False if not mapped yet."""
    if not os.environ.get("HYPRLAND_INSTANCE_SIGNATURE"):
        return True
    client = _find(app_id)
    if client is None:
        return False
    window = f'window = "address:{client["address"]}"'
    if client.get("pinned") != stay_on_top:
        action = "on" if stay_on_top else "off"
        _hyprctl("dispatch", f'hl.dsp.window.pin({{ action = "{action}", {window} }})')
    # Raising a window also focuses it, so only do that when asked to. A pop-up is
    # newly opened, which already puts it on top.
    if take_focus:
        _hyprctl("dispatch", f'hl.dsp.window.alter_zorder({{ mode = "top", {window} }})')
        _hyprctl("dispatch", f"hl.dsp.focus({{ {window} }})")
    return True
