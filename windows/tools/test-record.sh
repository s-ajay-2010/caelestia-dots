#!/bin/bash
# Records the screen for a few seconds, with a pause, and checks the file. Argument: extra options such as "-a default"
cd "$(dirname "$0")/.." || exit 1
export PATH="/c/msys64/ucrt64/bin:$PATH"
name="rectest$RANDOM"; out="$(cygpath -m "$PWD/build/$name.mp4")"
powershell.exe -NoProfile -Command "
\$p = Start-Process -PassThru -WindowStyle Hidden build/bin/caelestia.exe -ArgumentList 'record-host -o \"$out\" $*'
Start-Sleep 3
function Send(\$what) { [Threading.EventWaitHandle]::OpenExisting(\"Local\\caelestia-record-\$(\$p.Id)-\$what\").Set() | Out-Null }
Send pause; Start-Sleep 2; Send pause; Start-Sleep 3; Send stop
if (-not \$p.WaitForExit(20000)) { 'still running'; \$p.Kill() }"
ffprobe -v error -show_entries stream=codec_name,width,height,duration -of csv=p=0 "$out"
rm -f build/"$name"*
