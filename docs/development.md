# How Classic Revamped works, and building it

MotionApps' Classic ran Palm OS 5 applications on webOS phones. This brings it
back on the HP TouchPad with the community's webOS 3.1/3.2, full screen.

## Why the original app can't simply be patched

MotionApps' `com.motionapps.app.classic_2.1.2_all.ipk` holds only Classic's Mojo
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
- `src/host.c`: the card. It shows the 320x320 screen and the controls. Upright
  they are at the bottom for two thumbs: the five-way pad on the left, hard
  keys 1-4 on the right, and Home, Menu, Find and the keyboard toggle between
  them. On its side they are a column on the right, with hard keys 1-3. The pen is
  your finger, and it saves Palm OS's databases when the card is left or
  closed.
- `src/classic_util.c`: paths, layout, touch, turning, keys, text and the
  scaler.
- `src/update.c`, `src/release.c`: the offer of a newer release.

**Fingers.** Every finger does its own thing, settled by where it lands: one
is the pen, others hold buttons. The buttons they hold between them go to the
engine as separate keys, and it keeps those as bits of one mask, so any
application that reads several at once gets them; nothing is per application.
On the pad a corner holds two directions, and a thumb can slide around it.

**Turning.** The card follows PDL's orientation sensor, all four ways up, except
while a finger is down or the system's rotation lock is on. The Palm
screen is 768x768 both ways: upright with the controls below it, on its side
with them in a column to its right. webOS doesn't turn a PDK app's picture, so the card draws
itself turned and maps touches back. The sensor's "normal" is the
device's natural way up: portrait on the TouchPad, landscape on the TouchPad
Go. The card tells them apart by `BUILDNAME` in `/etc/palm-build-info`
(`Nova-HP-Topaz`, `Nova-HP-Opal`), as vitayt does.

**The screen's timeout.** webOS keeps the screen lit for a full-screen PDK
window unless told not to, and the card says so before its window opens. Said
later, a card opened while the screen is off leaves webOS counting one block too
many, and then nothing times out until webOS restarts. Being put away and the
screen going off look the same to SDL, so the card also follows
`palm://com.palm.display/status`: only the first leaves the Palm application.

While the screen is off the engine is stopped (`SIGSTOP`), or a game would play
and sound on. It goes on when the card is back in front, when it is closed, and
for a minute when a Palm alarm is due: `engine.c` notes the time as the alarm is
set.

Ported from [pdk-luneos](https://github.com/webOS-ports/pdk-luneos)'s
`src/classic` (branch `herrie/classic`), Apache-2.0 (`LICENSE`). The
engine comes from [classic-engine](https://github.com/webOS-ports/classic-engine).
It belongs to MotionApps and Palm and is not open source.

| on the TouchPad | |
|---|---|
| `/media/internal/palmos` | Palm OS's storage (databases, preferences) |
| `/media/internal/ClassicApps` | the virtual card; put `.prc`/`.pdb` in `Install/` and they are installed at the next start |
| `/tmp/palmclassic/classic.log` | the card's and engine's log |

## Updates

15 seconds after each start, Classic asks GitHub for its releases
(`RELEASES` in `src/update.c`). When one is newer than `appinfo.json`'s version
and has an `.ipk`, it shows the release's notes and offers to install it, as
soon as the launcher is in front. "Update" opens Preware with the package's
address, where Install finishes it; Classic closes meanwhile. The check needs
webOS CE's `/usr/bin/curl`. When anything fails, there is no offer.

In `/media/internal/palmos`, a file `no-update-check` turns this off, and
`update-test.json` (a GitHub release list) stands in for GitHub's reply.

## Building

Needs the Linaro 7.5 `arm-linux-gnueabi` toolchain (`TC`), the PDK headers
(`PDK`), and the TouchPad on novacom. The first build pulls the device's own
libraries into `build/devroot`, so the binary asks for nothing newer than its
glibc 2.8.

```sh
git clone https://github.com/webOS-ports/classic-engine third_party/classic-engine
make            # build/org.webosports.app.classicrevamped_<ver>_all.ipk
make install    # closes a running Classic Revamped, installs with appinstaller
make test       # the scaler, layout, touch, turning and releases, on the build machine
```

`tools/novacom.sh` uses the Windows `novacom.exe` from WSL, since WSL has no USB.

The launcher icon, `assets/icon.png`, is drawn by `tools/make-icon.py` around
Classic's own icon from the classic-engine checkout
(`python3 tools/make-icon.py assets/icon.png 64`; it needs Pillow).
