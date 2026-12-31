#!/bin/bash
# Drags tiled windows with Super and the real mouse, using two terminals of its own on workspace 5: test-drag.sh move|resize
cd "$(dirname "$0")/.." || exit 1
P="powershell.exe -NoProfile -ExecutionPolicy Bypass -File"
for i in $(seq 40); do t=$($P tools/idle.ps1 | tr -d '\r'); [ "${t%%.*}" -ge 5 ] && break; sleep 1; done
[ "${t%%.*}" -ge 5 ] || { echo "The computer is in use"; exit 2; }
case ${1:-move} in
move) steps=(at:500,500 hold:lwin down glide:1500,500 wait:300 list shot:d1 up let:lwin wait:900 list shot:d2 \
  at:1500,500 hold:lwin down glide:500,980 wait:200 up let:lwin wait:900 list shot:d3 \
  at:1500,500 hold:lwin down glide:500,500 wait:200 up let:lwin wait:900 list shot:d4) ;;
resize) steps=(at:900,300 hold:lwin rdown glide:1200,300 wait:200 rup let:lwin wait:900 list shot:d1 \
  at:500,500 wait:300 lwin+t wait:900 list at:900,500 hold:lwin down glide:1100,650 wait:200 up let:lwin wait:600 list shot:d2 \
  at:1100,650 hold:lwin rdown glide:1250,750 wait:200 rup let:lwin wait:600 list shot:d3 lwin+t wait:900 list shot:d4) ;;
esac
# Only on a workspace with nothing of the user's
g="/c/Program Files/glzr.io/GlazeWM/cli/glazewm.exe"
"$g" command focus --workspace 5 > /dev/null; sleep 1
"$g" query workspaces | /c/msys64/ucrt64/bin/python.exe -I -c "
import json,sys
w=[w for w in json.load(sys.stdin)['data']['workspaces'] if w['hasFocus']]
sys.exit(0 if w and w[0]['name']=='5' and not w[0]['children'] else 1)" || { echo "Workspace 5 is not free"; exit 3; }
$P tools/keys.ps1 lwin+enter wait:3000 lwin+enter wait:3000 list "${steps[@]}"
tools/close-terminals.sh; "$g" command focus --workspace ${BACK:-1} > /dev/null; $P tools/held.ps1
COLS=2 tools/crop.sh a 1920x1080+0+0 d1 d2 d3 d4
