#!/bin/bash
# Closes the Windows Terminal windows that a test opened (all with the title "PowerShell")
g="/c/Program Files/glzr.io/GlazeWM/cli/glazewm.exe"
"$g" query windows | /c/msys64/ucrt64/bin/python.exe -I -c "
import json,sys
for w in json.load(sys.stdin)['data']['windows']:
    if w['processName']=='WindowsTerminal' and w['title']=='PowerShell': print(w['id'])" | tr -d '\r' | while read -r id; do "$g" command --id "$id" close > /dev/null < /dev/null; done
