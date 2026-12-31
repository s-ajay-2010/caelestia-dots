#!/usr/bin/env bash
# Start the services stopped to speed up boot: Docker and PostgreSQL.

set -u

if [ "$(id -u)" -ne 0 ]; then
    echo "Starting services needs root; asking for sudo."
    exec sudo "$0" "$@"
fi

services=(docker postgresql fprintd)

for svc in "${services[@]}"; do
    if systemctl start "$svc"; then
        echo "started: $svc ($(systemctl is-active "$svc"))"
    else
        echo "failed:  $svc" >&2
    fi
done
