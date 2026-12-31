#!/bin/bash
# Records the main screen while the workspace changes: switches.sh 'lwin+3' 'wait:1000' 'lwin+1'
# Prints how smooth it is and how much of the bare wallpaper each frame shows, and leaves build/anim/switch.png
# FAST=1 records one line of the screen, at height ROW, and puts the frames below each other in build/anim/lines-<n>.png.
# That shows every step of the movement; recording everything drops frames
cd "$(dirname "$0")/.." || exit 1
P="powershell.exe -NoProfile -ExecutionPolicy Bypass -File"; ff=/c/msys64/ucrt64/bin/ffmpeg
for _ in $(seq 60); do t=$($P tools/idle.ps1 | tr -d '\r'); [ "${t%%.*}" -ge 3 ] && break; sleep .5; done
[ "${t%%.*}" -ge 3 ] || { echo "The computer is in use"; exit 3; }
mkdir -p build/anim
if [ -n "$FAST" ]; then
    "$ff" -v error -y -f lavfi -i "ddagrab=output_idx=0:framerate=75:draw_mouse=0:video_size=1920x16:offset_x=0:offset_y=${ROW:-300},hwdownload,format=bgra" \
        -t "${SECONDS_MAX:-6}" -vf scale=960:2:flags=area,tile=1x150 -pix_fmt rgb24 build/anim/lines-%d.png &
    sleep 1; $P tools/keys.ps1 "$@"; wait; exit
fi
"$ff" -v error -y -f lavfi -i "ddagrab=output_idx=0:framerate=75:draw_mouse=0,hwdownload,format=bgra" -t "${SECONDS_MAX:-6}" \
    -vf scale=320:180:flags=area -pix_fmt rgb24 -f rawvideo build/anim/switch.raw &
sleep 1; $P tools/keys.ps1 "$@"; wait
/c/msys64/ucrt64/bin/python.exe -I - <<'PY'
size=320*180*3
data=open('build/anim/switch.raw','rb').read(); n=len(data)//size
frames=[data[i*size:(i+1)*size] for i in range(n)]
diff=[0]+[sum(abs(a-b) for a,b in zip(frames[i][::97],frames[i-1][::97]))/(size/97) for i in range(1,n)]
runs=[]
for i in range(1,n):
    if diff[i]>.4:
        if runs and i-runs[-1][-1]<=10: runs[-1].append(i)
        else: runs.append([i])
shown=[]
for r in runs:
    if len(r)<3: continue
    moving=[i for i in range(r[0],r[0]+30) if i<n and frames[i]!=frames[i-1]] # The slowest part, at the end, moves less than a pixel
    gaps=[b-a for a,b in zip(moving,moving[1:])]
    print(f"at {r[0]/75:.2f} s: {len(moving)} of 30 frames new, longest freeze {max(gaps)*1000/75:.0f} ms, brightness",
          ' '.join(f"{sum(frames[i][::97])/(size/97):.0f}" for i in range(r[0]-1,min(n,r[-1]+2))))
    shown.append(r[0]-1)
picks=[min(n-1,s+k) for s in shown[:4] for k in (0,1,2,4,7,11,16,22,30,36,40,44)]
if picks:
    import subprocess
    subprocess.run(['C:/msys64/ucrt64/bin/ffmpeg.exe','-v','error','-y','-f','rawvideo','-pix_fmt','rgb24','-s','320x180','-i','-','-vf',f'tile=6x{len(picks)//6}','-frames:v','1','build/anim/switch.png'],input=b''.join(frames[i] for i in picks))
PY
