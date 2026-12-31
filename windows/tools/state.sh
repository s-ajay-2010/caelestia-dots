#!/bin/bash
# What the installed shell and GlazeWM are doing right now. Argument: a name for a screenshot
cd "$(dirname "$0")/.." || exit 1
mkdir -p build/shots
tasklist | grep -i "^caelestia\|^glaze"
echo "taskbar state: $(cat ~/.local/state/caelestia/taskbar-state 2>&1)"
[ -n "$1" ] && powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/screenshot.ps1 "build/shots/$1.png"
"/c/Program Files/glzr.io/GlazeWM/cli/glazewm.exe" query windows > build/windows.json 2>/dev/null && /c/msys64/ucrt64/bin/python.exe -I -c "
import json
for w in json.load(open('build/windows.json',encoding='utf8'))['data']['windows']:
    print(w['processName'],w['state']['type'],w['x'],w['y'],w['width'],w['height'],w['displayState'],w['title'][:24].encode('ascii','replace').decode())"
