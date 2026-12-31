#!/bin/bash
# Puts parts of screenshots side by side: tools/crop.sh out WxH+X+Y name... -> build/shots/out.png
cd "$(dirname "$0")/../build/shots" || exit 1
out=$1; IFS='x+' read -r w h x y <<< "$2"; shift 2
args=(); graph=; labels=; n=0
for name in "$@"; do args+=(-i "$name.png"); graph+="[$n]crop=$w:$h:$x:$y[c$n];"; labels+="[c$n]"; n=$((n + 1)); done
cols=${COLS:-2}; layout=
for ((i = 0; i < n; i++)); do layout+="$((i % cols * w))_$((i / cols * h))|"; done
[ $n = 1 ] && graph="[0]crop=$w:$h:$x:$y" || graph+="${labels}xstack=inputs=$n:layout=${layout%|}:fill=black"
/c/msys64/ucrt64/bin/ffmpeg.exe -v error -y "${args[@]}" -filter_complex "$graph" -frames:v 1 "$out.png"
