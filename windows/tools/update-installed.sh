#!/bin/bash
# Puts the last build into the installed shell, without collecting the libraries again
cd "$(dirname "$0")/.." || exit 1
export PATH="/c/msys64/ucrt64/bin:$PATH"
app=~/.local/share/caelestia/app
[ -x $app/bin/caelestia.exe ] && $app/bin/caelestia.exe shell stop && $app/bin/caelestia.exe browser stop > /dev/null 2>&1
for exe in caelestia caelestia-shell; do strip -o dist/bin/$exe.exe build/bin/$exe.exe || exit 1; done
for i in $(seq 40); do tasklist | grep -q "^caelestia" || break; sleep 0.25; done # the watcher ends a moment after the shell
MSYS2_ARG_CONV_EXCL='*' robocopy "$(cygpath -w build/bin/qml/qs)" "$(cygpath -w dist/bin/qml/qs)" /MIR /R:15 /W:1 /NFL /NDL /NJH /NJS /NP
for to in dist $app; do MSYS2_ARG_CONV_EXCL='*' robocopy extension "$(cygpath -w $to/extension)" /MIR /NFL /NDL /NJH /NJS /NP; done
MSYS2_ARG_CONV_EXCL='*' robocopy "$(cygpath -w dist/bin)" "$(cygpath -w $app/bin)" /MIR /R:15 /W:1 /NFL /NDL /NJH /NJS /NP
[ $? -lt 8 ]
