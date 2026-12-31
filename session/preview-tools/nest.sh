unset DISPLAY HYPRLAND_INSTANCE_SIGNATURE HYPRLAND_CMD NOTIFY_SOCKET
export HYPRLAND_NO_SD_VARS=1 HYPRLAND_NO_SD_NOTIFY=1
B=$(ls $XDG_RUNTIME_DIR/hypr)
Hyprland -c $PREVIEW/home/.config/hypr/hyprland.lua > $PREVIEW/nest.log 2>&1 & HP=$!
for n in 1 2 3 4 5 6 7 8; do sleep .5; for x in $(ls $XDG_RUNTIME_DIR/hypr); do echo "$B" | grep -qx "$x" || SIG=$x; done; [ -n "$SIG" ] && [ -S $XDG_RUNTIME_DIR/hypr/$SIG/.socket.sock ] && break; done
[ -n "$SIG" ] || { echo "nested compositor did not start"; tail -5 $PREVIEW/nest.log; kill $HP; exit 1; }
export HYPRLAND_INSTANCE_SIGNATURE=$SIG; sleep .8
hyprctl output create headless PREV; sleep 1
export WAYLAND_DISPLAY=$(sed -n 2p $XDG_RUNTIME_DIR/hypr/$SIG/hyprland.lock)
MON=PREV; hyprctl monitors | grep ^Monitor; echo "nested $WAYLAND_DISPLAY"
i(){ qs -p $PREVIEW/shell/shell.qml ipc call prev "$@" 2>&1; }; g(){ grim -o $MON $PREVIEW/shots/$1.png; }
qs -p $PREVIEW/shell/shell.qml > $PREVIEW/gal.log 2>&1 & Q=$!
sleep 3.5; i text "" | grep -q "No running" && { echo "PREVIEW NOT UP"; tail -5 $PREVIEW/gal.log; kill $Q $HP; exit 1; }
eval "$STEPS"; kill $Q; sleep .3; kill $HP; wait 2>/dev/null
