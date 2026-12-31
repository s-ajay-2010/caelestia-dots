#!/bin/bash
# Collects everything the shell needs in dist/, so that it runs without MSYS2
cd "$(dirname "$0")/.." || exit 1
export PATH="/c/msys64/ucrt64/bin:$PATH"
prefix=/c/msys64/ucrt64
rm -rf dist && mkdir -p dist/bin dist/share dist/setup || exit 1
cp build/bin/caelestia.exe build/bin/caelestia-shell.exe dist/bin/ || exit 1
strip dist/bin/*.exe
cp -r build/bin/qml dist/bin/
cp $prefix/bin/ffmpeg.exe dist/bin/
[ -d $prefix/share/qalculate ] && cp -r $prefix/share/qalculate dist/share/
windeployqt6 --release --no-translations --no-system-d3d-compiler --qmldir build/bin/qml --dir dist/bin dist/bin/caelestia-shell.exe > build/deploy.log 2>&1 ||
    { tail -20 build/deploy.log; exit 1; }

# It misses this one. Without it the QML engine crashes instead of reporting an error
cp -r $prefix/share/qt6/qml/QtMultimedia dist/bin/qml/

# windeployqt only knows Qt's own libraries. Follow the imports of everything until nothing is missing
todo=$(find dist/bin -name '*.exe' -o -name '*.dll')
while [ -n "$todo" ]; do
    next=
    for dll in $(echo "$todo" | xargs objdump -p | sed -n 's/.*DLL Name: //p' | tr -d '\r' | sort -fu); do
        if [ -f "$prefix/bin/$dll" ] && [ ! -f "dist/bin/$dll" ]; then
            cp "$prefix/bin/$dll" dist/bin/ && next+="dist/bin/$dll"$'\n'
        fi
    done
    todo=${next%$'\n'}
done
cp -r extension dist/
mkdir -p dist/setup/config dist/setup/state dist/setup/wallpapers
cp ../.config/caelestia/{plugins,region}.json setup/shell.json dist/setup/config/
cp ../.local/state/caelestia/{state,scheme}.json dist/setup/state/
cp ../wallpapers/* dist/setup/wallpapers/
cp ../.config/starship.toml setup/{glazewm.yaml,terminal.json,profile.ps1,install.ps1,restore.ps1} dist/setup/
du -sh dist
