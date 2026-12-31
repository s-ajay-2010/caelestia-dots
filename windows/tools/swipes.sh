#!/bin/bash
# Records the main screen while fingers swipe: swipes.sh '-X -30 -Ms 400' 'wait 1' '-X 30' ...
# Prints the workspace after each swipe, how smooth it was, and leaves build/anim/swipe.png
cd "$(dirname "$0")/.." || exit 1
P="powershell.exe -NoProfile -ExecutionPolicy Bypass -File"; ff=/c/msys64/ucrt64/bin/ffmpeg; py=/c/msys64/ucrt64/bin/python
for _ in $(seq 60); do t=$($P tools/idle.ps1 | tr -d '\r'); [ "${t%%.*}" -ge 3 ] && break; sleep .5; done
[ "${t%%.*}" -ge 3 ] || { echo "The computer is in use"; exit 3; }
mkdir -p build/anim; rm -f build/anim/swipe.raw
"$ff" -v error -y -f lavfi -i "ddagrab=output_idx=0:framerate=75:draw_mouse=0,hwdownload,format=bgra" -t "${SECONDS_MAX:-8}" \
    -vf scale=320:180:flags=area -pix_fmt rgb24 -f rawvideo build/anim/swipe.raw &
sleep .5
for s in "$@"; do
    case $s in wait*) sleep "${s#wait }";; *) $P tools/swipe.ps1 $s | tr -d "\r"; sleep .7
        echo "$s: $($py tools/places.py show | grep -o "'shown.*")";; esac
done; wait
$py -I - <<'PY'
size=320*180*3
data=open('build/anim/swipe.raw','rb').read(); n=len(data)//size
f=[data[i*size:(i+1)*size] for i in range(n)]
d=[0]+[sum(abs(a-b) for a,b in zip(f[i][::97],f[i-1][::97]))/(size/97) for i in range(1,n)]
runs=[]
for i in range(1,n):
    if d[i]>.25:
        if runs and i-runs[-1][-1]<=12: runs[-1].append(i)
        else: runs.append([i])
picks=[]
for r in runs:
    if len(r)<4: continue
    gaps=[b-a for a,b in zip(r,r[1:])]
    print(f"at {r[0]/75:.2f} s for {(r[-1]-r[0])/75:.2f} s: {len(r)} new frames, longest freeze {max(gaps)*1000/75:.0f} ms, darkest {min(sum(f[i][::97])/(size/97) for i in r):.0f}, brightest {max(sum(f[i][::97])/(size/97) for i in r):.0f}")
    picks+=[r[0]-1+round((r[-1]-r[0]+1)*k/9) for k in range(10)]
picks=picks[:50]
if picks:
    import subprocess
    subprocess.run(['C:/msys64/ucrt64/bin/ffmpeg.exe','-v','error','-y','-f','rawvideo','-pix_fmt','rgb24','-s','320x180','-i','-','-vf',f'scale=200:-1,tile=10x{len(picks)//10}','-frames:v','1','build/anim/swipe.png'],input=b''.join(f[min(i,n-1)] for i in picks))
PY
rm -f build/anim/swipe.raw
