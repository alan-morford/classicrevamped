#!/bin/bash
# Pull the libraries Classic links against from the TouchPad itself, so the
# binary asks only for the glibc symbol versions webOS 3.x has (glibc 2.8).
# Usage: tools/fetch-devroot.sh [DIR]   (default build/devroot)
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
out=${1:-$here/../build/devroot}
TC=${TC:-$HOME/toolchains/gcc-linaro-7.5.0-2019.12-x86_64_arm-linux-gnueabi}
mkdir -p "$out/lib"
for f in /lib/ld-linux.so.3 /lib/libc.so.6 /lib/libpthread.so.0 /lib/libdl.so.2 /lib/librt.so.1 \
         /lib/libm.so.6 /lib/libgcc_s.so.1 /usr/lib/libSDL-1.2.so.0 /usr/lib/libpdl.so; do
    "$here/novacom.sh" get "file://$f" </dev/null > "$out/lib/$(basename "$f")"
    echo "$f: $(stat -c %s "$out/lib/$(basename "$f")") bytes"
done
cd "$out/lib"
ln -sf libSDL-1.2.so.0 libSDL.so
for l in pthread.so.0 dl.so.2 rt.so.1 m.so.6 gcc_s.so.1; do ln -sf lib$l lib${l%.so.*}.so; done
nonshared=$(find "$TC" -path '*/usr/lib/libc_nonshared.a' | head -1)
cat > libc.so <<EOS
OUTPUT_FORMAT(elf32-littlearm)
GROUP ( $PWD/libc.so.6 $nonshared AS_NEEDED ( $PWD/ld-linux.so.3 ) )
EOS
