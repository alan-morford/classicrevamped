#!/bin/bash
# Install an ipk on the TouchPad with the system's own installer, as an app
# from the catalogue would be, so it can be removed like any other.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
ipk=${1:?usage: install.sh PKG.ipk}
# a running copy keeps running the old files: close it first. The card saves
# Palm OS's databases on SIGTERM (the engine itself ignores it), then stops.
"$here/novacom.sh" run file:///bin/sh <<'EOS' | tr -d '\r'
pids=$(pidof classic) || exit 0
kill -TERM $pids
for i in $(seq 10); do pidof classic >/dev/null || exit 0; sleep 1; done
echo "classic did not stop: killing it"; kill -KILL $(pidof classic)
EOS
"$here/novacom.sh" put file:///media/internal/.classic-install.ipk < "$ipk"
# luna-send's output only arrives once it has ended, so it writes to a file;
# it stays subscribed after the last reply, so it is stopped once that comes
"$here/novacom.sh" run file:///bin/sh <<'EOS' | tr -d '\r'
rm -f /tmp/classic-install.log
luna-send -n 8 -f palm://com.palm.appinstaller/installNoVerify \
  '{"subscribe":true,"target":"/media/internal/.classic-install.ipk"}' > /tmp/classic-install.log 2>&1 &
installer=$!
for i in $(seq 60); do
    sleep 1
    grep -q -E '"status": "(SUCCESS|FAILED[^"]*)"' /tmp/classic-install.log && break
done
kill $installer 2>/dev/null
grep -o '"status": "[A-Z_]*"' /tmp/classic-install.log | tail -1
rm -f /media/internal/.classic-install.ipk
EOS
