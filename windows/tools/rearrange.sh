#!/bin/bash
# Records two terminals of its own on workspace 5 while they change places: rearrange.sh drag|keys|float|bare|click
# Leaves build/anim/rearrange.mp4 and a sheet of frames from second FROM (default 1) on, one in EVERY (default 3)
cd "$(dirname "$0")/.." || exit 1
P="powershell.exe -NoProfile -ExecutionPolicy Bypass -File"; ff=/c/msys64/ucrt64/bin/ffmpeg; g="/c/Program Files/glzr.io/GlazeWM/cli/glazewm.exe"
idle() { for _ in $(seq 60); do t=$($P tools/idle.ps1 | tr -d '\r'); [ "${t%%.*}" -ge "${IDLE:-8}" ] && return; sleep .5; done; echo "The computer is in use"; exit 3; }
case ${1:-drag} in
drag) steps=('at:500,500 hold:lwin down glide:1300,540 wait:700 list up let:lwin wait:1000 list' 'at:1300,500 hold:lwin down glide:700,850 up let:lwin wait:1000 list') ;;
keys) steps=('list lwin+shift+left wait:900 list' 'lwin+t wait:900 list' 'lwin+t wait:900 list' 'lwin+f wait:900 list' 'lwin+f wait:900 list') ;;
float) steps=(lwin+t lwin+t lwin+t lwin+t lwin+t lwin+t) ;;
bare) steps=(toggle toggle toggle toggle toggle toggle) ;; # The same without the shell, for comparison
click) steps=('list at:500,500 hold:lwin down up let:lwin wait:800 list') ;;
esac
idle; mkdir -p build/anim
"$g" command focus --workspace 5 > /dev/null; sleep 1
"$g" query workspaces | /c/msys64/ucrt64/bin/python.exe -I -c "
import json,sys
w=[w for w in json.load(sys.stdin)['data']['workspaces'] if w['hasFocus']]
sys.exit(0 if w and w[0]['name']=='5' and not w[0]['children'] else 1)" || { echo "Workspace 5 is not free"; exit 4; }
# The user may come back at any time, and then these keys would reach other windows
mine() {
    "$g" query workspaces | /c/msys64/ucrt64/bin/python.exe -I -c "
import json,sys
w=[w for w in json.load(sys.stdin)['data']['workspaces'] if w['hasFocus']]
def windows(c): return [c] if c['type']=='window' else [x for k in c['children'] for x in windows(k)]
sys.exit(0 if w and w[0]['name']=='5' and all(x['processName']=='WindowsTerminal' for x in windows(w[0])) else 1)" && return
    echo "Somebody else is at the computer"; kill %1 2> /dev/null; tools/close-terminals.sh; rm -f build/anim/rearrange.*; exit 5
}
$P tools/keys.ps1 lwin+enter wait:2500; mine; $P tools/keys.ps1 lwin+enter wait:2500; mine
"$ff" -v error -y -f lavfi -i "ddagrab=output_idx=0:framerate=60,hwdownload,format=bgra" -t "${SECONDS_MAX:-12}" -vf scale=960:-2 -c:v libx264 -preset ultrafast -crf 20 build/anim/rearrange.mp4 &
sleep 1; for step in "${steps[@]}"; do
    mine
    if [ "$step" = toggle ]; then "$g" command toggle-floating --centered > /dev/null; else $P tools/keys.ps1 $step; fi
    sleep .4
done; mine; wait %1
tools/close-terminals.sh; "$g" command focus --workspace "${BACK:-1}" > /dev/null; $P tools/held.ps1
"$ff" -v error -y -ss "${FROM:-1}" -i build/anim/rearrange.mp4 -vf "select=not(mod(n\,${EVERY:-3})),scale=400:-2,tile=6x8" -fps_mode passthrough -frames:v 1 build/anim/rearrange.png
