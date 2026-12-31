#!/usr/bin/env bash
# Builds everything it can and lists the distinct errors.
cd "$(dirname "$0")/.."
timeout "${T:-580}" ./build.sh -- -k 0 "$@" > build/log.txt 2>&1
echo "failed: $(grep -c '^FAILED' build/log.txt)"
grep -E '(error|undefined reference|multiple definition)[: ]|CMake Error|stage:' build/log.txt | sed "s|$(cygpath -m "$PWD" 2>/dev/null || pwd)/||g" | cut -c1-300 | grep -vE '^C:/msys64|^        •' | awk '!s[$0]++' | head -"${N:-50}"
tail -1 build/log.txt | cut -c1-200
