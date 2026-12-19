#!/bin/bash
# novacom from WSL: WSL has no USB, so use the Windows client.
# NOVACOM_DEVICE: the TouchPad's nduid (novacom.exe -l). Default: first topaz.
N="${NOVACOM:-/mnt/c/Program Files/Palm, Inc/novacom.exe}"
[ -x "$N" ] || N=novacom
if [ -z "$NOVACOM_DEVICE" ]; then
    NOVACOM_DEVICE=$("$N" -l </dev/null | tr -d '\r' | awk '/topaz/{print $2; exit}')
fi
[ -n "$NOVACOM_DEVICE" ] || { echo "novacom: no TouchPad (topaz) connected" >&2; exit 1; }
exec "$N" -d "$NOVACOM_DEVICE" "$@"
