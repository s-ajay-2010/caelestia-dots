#!/bin/bash
# Only copies the QML into the build, for changes without C++
cd "$(dirname "$0")/.." && /c/msys64/ucrt64/bin/python.exe -I tools/stage.py qml .. build/bin/qml/qs
