#!/bin/bash
# What a preview run logged, without what Qt always says
grep -vE "INFO|DEBUG|propertyCache|_mf @|location access|QML FileView" "$(dirname "$0")/../build/run.log" | cut -d' ' -f2- | sort | uniq -c | sort -rn | head -"${N:-30}"
