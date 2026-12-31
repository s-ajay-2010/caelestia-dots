#!/bin/bash
# Records what the screen really shows while a panel opens and closes, and counts the frames
#   tools/smooth.sh dashboard 520x460+700+0
cd "$(dirname "$0")/.." || exit 1
ff=/c/msys64/ucrt64/bin/ffmpeg; cli=~/.local/share/caelestia/app/bin/caelestia.exe
name=$1; IFS='x+' read -r w h x y <<< "$2"
mkdir -p build/anim
"$ff" -v error -y -f lavfi -i "ddagrab=output_idx=0:framerate=75:draw_mouse=0:video_size=${w}x$h:offset_x=$x:offset_y=$y,hwdownload,format=bgra" -t 4 \
    -f framemd5 "build/anim/$name.md5" &
sleep 1.3; "$cli" shell ipc drawers toggle "$name"
sleep 1.1; powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/screenshot.ps1 -Path "$(cygpath -w "$PWD/build/shots/live-$name.png")" > /dev/null
"$cli" shell ipc drawers toggle "$name"; wait
/c/msys64/ucrt64/bin/python.exe -I - "build/anim/$name.md5" "$name" <<'PY'
import sys
rows=[l.split(',') for l in open(sys.argv[1]) if l.strip() and l[0]!='#']
change=[i for i in range(1,len(rows)) if rows[i][5]!=rows[i-1][5]]
runs=[]
for i in change:
    if runs and i-runs[-1][-1]<=12: runs[-1].append(i)
    else: runs.append([i])
for r in runs:
    if len(r)<5: continue
    gaps=[b-a for a,b in zip(r,r[1:])]
    print(f"{sys.argv[2]:12} {len(r)} new frames in {(r[-1]-r[0])*1000/75:.0f} ms = {(len(r)-1)*75/max(1,r[-1]-r[0]):.0f} fps, longest freeze {max(gaps)*1000/75:.0f} ms")
    print(" " * 12, "new frame at", " ".join(f"{(i-r[0])*1000/75:.0f}" for i in r[:14]), "ms")
PY
