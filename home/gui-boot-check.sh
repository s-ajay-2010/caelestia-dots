#!/usr/bin/env bash
# Report what slows the GUI from boot to a usable Hyprland session.
# Runs unprivileged; re-execs itself with sudo only if a read needs root.

set -u

needs_root=0
if [ "$(id -u)" -ne 0 ]; then
    if ! journalctl -b -p warning --no-pager -n 1 >/dev/null 2>&1; then
        needs_root=1
    fi
fi

if [ "$needs_root" -eq 1 ]; then
    echo "Root is needed to read the system journal; asking for sudo."
    exec sudo "$0" "$@"
fi

section() { printf '\n== %s ==\n' "$1"; }

section "Total boot time"
systemd-analyze time

section "Critical chain to graphical.target"
systemd-analyze critical-chain graphical.target 2>&1 | head -30

section "Slowest system units"
systemd-analyze blame 2>&1 | head -15

section "Slowest user units (session/GUI)"
systemd-analyze --user blame 2>&1 | head -15

section "Hyprland session chain"
systemd-analyze --user critical-chain wayland-wm@hyprland.desktop.service 2>&1 | head -15

section "Warnings and errors this boot (system)"
journalctl -b -p warning --no-pager 2>&1 | tail -25

section "Warnings and errors this boot (user)"
journalctl --user -b -p warning --no-pager 2>&1 | tail -25
