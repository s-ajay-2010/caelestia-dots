#!/bin/bash
# Checks that dist/ runs without MSYS2 on PATH
cd "$(dirname "$0")/.." || exit 1
export USERNAME=caelestia-test CAELESTIA_HOME="$(cygpath -m "$PWD/build/testhome")" PATH=/usr/bin:/c/WINDOWS/system32:/c/WINDOWS
dist/bin/caelestia-shell.exe --preview --no-keybinds > build/dist.log 2>&1 & pid=$!
sleep 7
dist/bin/caelestia.exe shell ipc list | head -3
dist/bin/caelestia.exe shell stop
wait $pid; code=$?
echo "exit $code"; exit $code
