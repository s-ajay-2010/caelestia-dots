#!/bin/bash
# Do the keyboard and the mouse still reach the installed shell after a lot of quick input?
cd "$(dirname "$0")/.." || exit 1
P="powershell.exe -NoProfile -ExecutionPolicy Bypass -File"; cli=~/.local/share/caelestia/app/bin/caelestia.exe
for _ in $(seq 40); do t=$($P tools/idle.ps1 | tr -d '\r'); [ "${t%%.*}" -ge 3 ] && break; sleep .5; done
[ "${t%%.*}" -ge 3 ] || { echo "The computer is in use"; exit 3; }
open() { "$cli" shell ipc drawers isOpen "$1" | tr -d '\r'; }
check() {
    $P tools/keys.ps1 lwin wait:500; local win; win=$(open launcher); $P tools/keys.ps1 lwin wait:400
    $P tools/keys.ps1 at:960,300 glide:960,1 wait:500; local hover; hover=$(open dashboard); $P tools/keys.ps1 glide:960,700 wait:300
    echo "$1: Win opens the launcher: $win, top edge opens the dashboard: $hover"
}
check before
$P tools/keys.ps1 at:960,540 hold:lwin spin:${1:-60} let:lwin wait:600
check after
