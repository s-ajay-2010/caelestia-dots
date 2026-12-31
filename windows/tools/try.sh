#!/bin/bash
# Starts a preview shell, runs the steps of tools/try.py in it, and stops it again.
#   SECONDS_MAX=60 tools/try.sh 'wait:1' 'ShellState.forActive().dashboard = true' 'wait:1.5' 'shot:dash'
cd "$(dirname "$0")/.." || exit 1
export PATH="/c/msys64/ucrt64/bin:$PATH" CAELESTIA_HOME="$(cygpath -m "$PWD/build/testhome")" USERNAME=caelestia-test
[[ $CAELESTIA_HOME == *testhome ]] || exit 1 # Or "stop" would reach the installed shell
tools/run-test.sh "${SECONDS_MAX:-60}" --no-keybinds > /dev/null 2>&1 &
sleep 1 # try.py waits for the rest
python.exe -I tools/try.py "$@"
build/bin/caelestia.exe shell stop
wait
