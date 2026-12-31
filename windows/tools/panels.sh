#!/bin/bash
# Starts a test shell, opens the named panels one after the other and saves a screenshot
# of each to build/shots/<panel>.png. "desktop" is the shell with nothing open.
#   tools/panels.sh desktop dashboard launcher ...
cd "$(dirname "$0")/.." || exit 1
mkdir -p build/shots
cli=build/bin/caelestia.exe
export PATH="/c/msys64/ucrt64/bin:$PATH" CAELESTIA_HOME="$(cygpath -m "$PWD/build/testhome")" USERNAME=caelestia-test
[[ $CAELESTIA_HOME == *testhome ]] || exit 1 # Or "stop" would reach the installed shell
count=$#
tools/run-test.sh $((count * 4 + 12)) --no-keybinds > /dev/null 2>&1 &
for _ in $(seq 40); do "$cli" shell ipc list > /dev/null 2>&1 && break; sleep .3; done
sleep 4
shot() { powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/screenshot.ps1 -Path "$(cygpath -w "$PWD/build/shots/$1.png")" > /dev/null; }
for panel in "$@"; do
    [ "$panel" = desktop ] || "$cli" shell ipc drawers toggle "$panel"
    sleep 1.5
    shot "$panel"
    [ "$panel" = desktop ] || "$cli" shell ipc drawers toggle "$panel"
    sleep .5
done
"$cli" shell stop
wait
