"""Remembers which workspace each window is on, as a restart of the shell puts all of them on one.
    tools/places.py save | restore | show"""
import json, subprocess, sys

CLI = "C:/Program Files/glzr.io/GlazeWM/cli/glazewm.exe"
FILE = "build/places.json"


def ask(*args):
    return json.loads(subprocess.run([CLI, *args], capture_output=True).stdout or b"{}").get("data") or {}


def windows(node):
    if node.get("type") == "window":
        yield node
    for child in node.get("children") or []:
        yield from windows(child)


def places():
    spaces = ask("query", "workspaces")["workspaces"]
    return {
        "windows": {str(w["handle"]): s["name"] for s in spaces for w in windows(s)},
        "monitors": {s["name"]: m["x"] for m in ask("query", "monitors")["monitors"] for s in m["children"]},
        "shown": [s["name"] for s in spaces if s["isDisplayed"]],
        "focused": [s["name"] for s in spaces if s["hasFocus"]],
    }


if sys.argv[1] == "save":
    now = places()  # First, as opening empties the file
    json.dump(now, open(FILE, "w"))
elif sys.argv[1] == "restore":
    want = json.load(open(FILE))
    here = {}
    for space in ask("query", "workspaces")["workspaces"]:
        for w in windows(space):
            here[str(w["handle"])] = (w["id"], space["name"])
    for handle, name in want["windows"].items():
        if handle in here and here[handle][1] != name:
            ask("command", "--id", here[handle][0], "move", "--workspace", name)
    # A workspace appears on the monitor with the focus
    for name, x in want["monitors"].items():
        there = places()["monitors"].get(name)
        if there is not None and there != x:
            space = next(s for s in ask("query", "workspaces")["workspaces"] if s["name"] == name)
            ask("command", "--id", space["id"], "move-workspace", "--direction", "left" if there > x else "right")
    for name in [n for n in want["shown"] if n not in want["focused"]] + want["focused"]:
        now = places()
        # Focusing the one with the focus would jump back
        if name not in now["focused"]:
            ask("command", "focus", "--workspace", name)
print(places())
