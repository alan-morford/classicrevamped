# Classic Revamped for the HP TouchPad

MotionApps' Classic ran Palm OS 5 applications on webOS phones. This brings it
back on the HP TouchPad with the community's webOS 3.1/3.2, full screen.

## Why the original app can't simply be patched

`original/com.motionapps.app.classic_2.1.2_all.ipk` holds only Classic's Mojo
interface. The emulator itself was a browser plugin
(`application/x-motionapps-partsadapter`, `MAPartsAdapter.so`) together with the
Palm OS engine libraries, and both shipped inside the *phone* ROMs. The
TouchPad's webOS has neither. When the app starts it asks the plugin for its
version (`SSystemCheck(1)` in `palmos-assistant.js`), gets nothing back, and
shows the blocking "a system update is available" dialog. Removing that check
would only uncover the missing engine.

## What this is instead

A native webOS 3.x PDK app (SDL 1.2 + PDL) that runs MotionApps' original,
unmodified engine:

- `src/engine.c`: the engine runs in a child process. The C library calls it
  makes with webOS 1.x/2.x paths (`/var/lib/palmos`, `/usr/lib/palmos`, `/tmp`),
  System V shared memory, console ioctls and Luna calls are answered by
  functions of the executable that come before the C library's.
- `src/host.c`: the card. It shows the 320x320 screen scaled to 768x768, with
  Home, Find, Menu, the five-way pad, the keyboard toggle and hard keys 1-3
  beside it. The pen is your finger, and it saves Palm OS's databases when the
  card is left or closed.
- `src/classic_util.c`: paths, layout, keys, text and the scaler.

Ported from [pdk-luneos](https://github.com/webOS-ports/pdk-luneos)'s
`src/classic` (branch `herrie/classic`), Apache-2.0 (`LICENSE.pdk-luneos`). The
engine comes from [classic-engine](https://github.com/webOS-ports/classic-engine).
It belongs to MotionApps and Palm and is not open source.

| on the TouchPad | |
|---|---|
| `/media/internal/palmos` | Palm OS's storage (databases, preferences) |
| `/media/internal/ClassicApps` | the virtual card; put `.prc`/`.pdb` in `Install/` and they are installed at the next start |
| `/tmp/palmclassic/classic.log` | the card's and engine's log |

## Building

Needs the Linaro 7.5 `arm-linux-gnueabi` toolchain (`TC`), the PDK headers
(`PDK`), and the TouchPad on novacom. The first build pulls the device's own
libraries into `build/devroot`, so the binary asks for nothing newer than its
glibc 2.8.

```sh
git clone https://github.com/webOS-ports/classic-engine third_party/classic-engine
make            # build/org.webosports.app.classicrevamped_<ver>_all.ipk
make install    # closes a running Classic Revamped, installs with appinstaller
make test       # the scaler, on the build machine
```

`tools/novacom.sh` uses the Windows `novacom.exe` from WSL, since WSL has no USB.

The launcher icon, `assets/icon.png`, is drawn by `tools/make-icon.py` around
Classic's own icon from the classic-engine checkout
(`python3 tools/make-icon.py assets/icon.png 64`; it needs Pillow).
