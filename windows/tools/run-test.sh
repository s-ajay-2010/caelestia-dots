#!/bin/bash
# Runs the built shell for a while in a throwaway home folder, then stops it.
# Always a preview: it cannot lock, blank, sleep or shut down the PC, and leaves the taskbar alone.
#   tools/run-test.sh [seconds] [shell arguments...]
cd "$(dirname "$0")/.." || exit 1
seconds="${1:-15}"; shift
home="$(cygpath -m "$PWD/build/testhome")"
export CAELESTIA_HOME="$home" USERNAME=caelestia-test # A shell, pipes and all, next to the installed one
[[ $CAELESTIA_HOME == *testhome ]] || exit 1
unset XDG_CONFIG_HOME XDG_STATE_HOME XDG_CACHE_HOME XDG_DATA_HOME
if [ ! -d "$home/.config" ]; then
    mkdir -p "$home/.config" "$home/.local/state/caelestia/wallpaper" "$home/.cache"
    cp -r ../.config/caelestia "$home/.config/"
    cp windows-home/config/shell.json "$home/.config/caelestia/" 2> /dev/null
    cp ../.local/state/caelestia/scheme.json "$home/.local/state/caelestia/" 2> /dev/null
    printf %s "$(cygpath -m "$PWD/../wallpapers/snep-1.jpg")" > "$home/.local/state/caelestia/wallpaper/path.txt"
fi
export PATH="/c/msys64/ucrt64/bin:$PATH"
timeout -k 3 "$seconds" build/bin/caelestia-shell.exe --preview "$@" > build/run.log 2>&1
echo "exit: $?"
