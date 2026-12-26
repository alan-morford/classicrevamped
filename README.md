<p align="center"><img src="release/icon.png" width="128" alt="Classic Revamped icon"></p>

# Classic Revamped

**Palm OS 5 applications on the HP TouchPad, full screen.**

MotionApps' *Classic* ran Palm OS applications on the webOS phones. It never
worked on the TouchPad. On today's community webOS 3.x it stops at a "system
update" message, because the emulator it relies on only shipped inside the
phones' system software. Classic Revamped is a new native TouchPad app built
around the same Palm OS engine. It runs your Palm OS apps and games across the
whole TouchPad screen, with sound and a set of on-screen hardware buttons.

![Palm OS launcher on the TouchPad](release/screenshots/palm-launcher.png)

## Features

- **Full screen, either way up.** The Palm screen fills a 768 × 768 square,
  sharp at 2.4× scale, and turns with the TouchPad.
- **Two-handed controls.** Held upright, the 5-way pad is under your left thumb
  and application buttons 1–4 under your right, with Home, Menu, Find and the
  keyboard between them. Held sideways, the buttons are in a column on the
  right.
- **Multitouch.** Hold several buttons at once, such as run and jump, in any
  Palm OS app that supports it. Slide your thumb around the pad for diagonals.
- **Touch as the stylus.** Tap, drag and write anywhere on the Palm screen.
- **Sound.** Palm OS sounds and game audio play through the TouchPad's
  speaker, and the TouchPad's volume buttons control them.
- **Games play properly.** The 5-way pad is reported both ways Palm OS games
  look for it: the Treo/Centro way and the standard Palm OS 5 navigator way.
  SEGA's Palm titles, such as *Sonic the Hedgehog* and *Dr. Robotnik's Mean
  Bean Machine*, get working left and right.
- **Easy app install.** Drop `.prc` and `.pdb` files into a folder on the
  TouchPad's USB drive, and they are installed the next time the app starts.
- **Your data is kept.** Palm OS storage lives on the USB drive and is saved
  when you close the card, so apps, records and settings survive restarts and
  reinstalls.
- **Updates itself.** When a new version is released here, the app shows what's
  new and hands it to Preware to install.
- **Sleeps like any app.** Leave it untouched and the screen turns off after the
  time set in webOS. Palm OS pauses, sound included, and your app or game goes
  on where it was when you wake it.
- **Light on the battery.** When the Palm screen is idle the app uses only a
  few percent of the CPU: it only redraws the parts of the screen that change.

<p align="center"><img src="release/screenshots/portrait-sonic.png" width="384" alt="Sonic the Hedgehog held upright, with right and button 1 pressed together"></p>

| Calculator | Memos | Galaga |
|---|---|---|
| ![Calculator](release/screenshots/calculator.png) | ![Memos](release/screenshots/memos.png) | ![Galaga](release/screenshots/galaga.png) |

## Requirements

- An HP TouchPad running webOS 3.x. It was tested on the community's webOS CE
  3.2.0. Turning on the TouchPad Go is built in but not tested yet.
- About 11 MB free for the app, plus a few MB on the USB drive for Palm OS's
  storage.

## Installing

Download the `.ipk` from the
[releases page](https://github.com/alan-morford/classicrevamped/releases), then
install it with any of:

- **WebOS Quick Install** (Windows, macOS, Linux): connect the TouchPad over
  USB, drag the `.ipk` into the window and press Install.
- **Preware**: copy the `.ipk` to the TouchPad's USB drive, then install it
  from Preware's *Install Package* menu.
- **The webOS SDK**: `palm-install org.webosports.app.classicrevamped_<version>_all.ipk`

Classic Revamped then appears in the launcher's **Downloads** tab.

If you had MotionApps' original Classic installed, you can remove it. It
cannot run on the TouchPad, and Classic Revamped does not need it.

## Using it

1. **Open Classic Revamped.** The first start sets up Palm OS and takes a few
   seconds. Later starts are quicker.
2. **Tap the Palm screen** as you would with a stylus.
3. **Use the buttons** below the Palm screen, or to its right when held
   sideways:

   | Button | Does |
   |---|---|
   | ⌂ (Home) | Palm OS launcher. Press again to step through its categories. |
   | 🔍 (Find) | Palm OS Find |
   | ☰ (Menu) | Opens the current app's menus |
   | ▲ ▼ ◀ ▶ ● | The 5-way: up, down, left, right, centre/select |
   | ⌨ (Keyboard) | Shows or hides the webOS on-screen keyboard, for typing into Palm OS |
   | 1 2 3 4 | Application buttons (4 only when held upright). In many games these are the action buttons. |

   Hold a button down and it repeats, as a real one would.
4. **Close it** by throwing the card away, like any webOS app. Palm OS saves
   everything first.

### Installing Palm OS apps and games

1. Connect the TouchPad to your computer in USB drive mode.
2. Copy your `.prc` (application) and `.pdb` (database) files into
   **`ClassicApps/Install`** on the USB drive. Classic Revamped creates the
   folder the first time it runs.
3. Eject the drive, then open Classic Revamped. If it is already open, close
   its card first. The files are installed as it starts, and the apps appear
   in the Palm OS launcher.

Palm OS 5 apps work best. Some older Palm OS 3/4 apps run, but draw small, at
the top of the screen, because they were written for the low-resolution
screens of the time.

### Where your data lives

| Folder on the USB drive | Holds |
|---|---|
| `palmos/` | Palm OS's storage: your installed apps, their records, and settings |
| `ClassicApps/` | Palm OS's virtual memory card. `Install/` is the drop folder for new apps. |

To back up Palm OS, copy the `palmos` folder while Classic Revamped is closed.

## Updates

Shortly after it starts, Classic Revamped asks GitHub whether there is a newer
release. If there is, it shows what's new the next time you are in the Palm OS
launcher. **Update** opens Preware with the package filled in: tap **Install**
there. **Not now** asks again the next time you start the app.

This needs Preware and the `curl` that comes with webOS CE. To turn it off, put
an empty file named `no-update-check` in the `palmos` folder on the USB drive.

## Tips

- **Games too quiet?** Palm OS plays game sound at a quarter of full volume
  by default. Turn the TouchPad up, or look for a volume setting in the game.
- **A game stuck or showing garbage?** Close the card and open it again. Some
  games save their state when they quit, so a game that froze may come back
  the same way. If it does, try starting a new game from its menu.

## Known limitations

- Not yet tested: the TouchPad Go, typing on a Bluetooth keyboard, and Palm OS
  alarms while the app is closed.
- HotSync and Palm OS's networking have not been tried.

## Credits

- The Palm OS engine is MotionApps' *Classic*, preserved by the
  [webOS Ports classic-engine](https://github.com/webOS-ports/classic-engine)
  project.
- The TouchPad app grew out of Herrie's Classic card for LuneOS in
  [webOS-ports/pdk-luneos](https://github.com/webOS-ports/pdk-luneos)
  (Apache-2.0).
- Palm OS is a trademark of its respective owner. Classic Revamped is a
  community project, not affiliated with MotionApps, Palm, HP or ACCESS.

## Building

See [docs/development.md](docs/development.md) for how it works and how to
build it.

## License

The code in this repository is under the [Apache License 2.0](LICENSE), like
the pdk-luneos code it is based on. That does not cover the Palm OS engine and
ROM, which are not in this repository but are included in the `.ipk`, or
Classic's own icon, which the app's icon is drawn around. Those belong to
MotionApps and Palm and are not open source.
