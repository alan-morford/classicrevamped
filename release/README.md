<p align="center"><img src="icon.png" width="128" alt="Classic Revamped icon"></p>

# Classic Revamped 1.0.0

**Palm OS 5 applications on the HP TouchPad, full screen.**

MotionApps' *Classic* ran Palm OS applications on the webOS phones. It never
worked on the TouchPad. On today's community webOS 3.x it stops at a "system
update" message, because the emulator it relies on only shipped inside the
phones' system software. Classic Revamped is a new native TouchPad app built
around the same Palm OS engine. It runs your Palm OS apps and games across the
whole TouchPad screen, with sound and a set of on-screen hardware buttons.

![Palm OS launcher on the TouchPad](screenshots/palm-launcher.png)

## Features

- **Full screen.** Palm OS fills a 768 × 768 square on the left of the
  TouchPad's screen, sharp at 2.4× scale, instead of a small phone-sized
  window.
- **Hardware buttons on screen.** A column on the right has Home, Find and
  Menu, a 5-way pad (up, down, left, right, centre), an on-screen keyboard
  button, and application buttons 1–3.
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
- **Light on the battery.** When the Palm screen is idle the app uses only a
  few percent of the CPU: it only redraws the parts of the screen that change.

| Calculator | Memos | Galaga |
|---|---|---|
| ![Calculator](screenshots/calculator.png) | ![Memos](screenshots/memos.png) | ![Galaga](screenshots/galaga.png) |

## Requirements

- An HP TouchPad running webOS 3.x. It was tested on the community's webOS CE
  3.2.0.
- About 11 MB free for the app, plus a few MB on the USB drive for Palm OS's
  storage.

## Installing

Install `org.webosports.app.classicrevamped_1.0.0_all.ipk` with any of:

- **WebOS Quick Install** (Windows, macOS, Linux): connect the TouchPad over
  USB, drag the `.ipk` into the window and press Install.
- **Preware**: copy the `.ipk` to the TouchPad's USB drive, then install it
  from Preware's *Install Package* menu.
- **The webOS SDK**: `palm-install org.webosports.app.classicrevamped_1.0.0_all.ipk`

Classic Revamped then appears in the launcher's **Downloads** tab.

![Classic Revamped in the webOS launcher](screenshots/webos-launcher.png)

If you had MotionApps' original Classic installed, you can remove it. It
cannot run on the TouchPad, and Classic Revamped does not need it.

## Using it

1. **Open Classic Revamped.** The first start sets up Palm OS and takes a few
   seconds. Later starts are quicker.
2. **Tap the Palm screen** as you would with a stylus.
3. **Use the button column** on the right:

   | Button | Does |
   |---|---|
   | ⌂ (Home) | Palm OS launcher. Press again to step through its categories. |
   | 🔍 (Find) | Palm OS Find |
   | ☰ (Menu) | Opens the current app's menus |
   | ▲ ▼ ◀ ▶ ● | The 5-way: up, down, left, right, centre/select |
   | ⌨ (Keyboard) | Shows or hides the webOS on-screen keyboard, for typing into Palm OS |
   | 1 2 3 | Application buttons. In many games these are the action buttons. |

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

## Tips

- **Games too quiet?** Palm OS plays game sound at a quarter of full volume
  by default. Turn the TouchPad up, or look for a volume setting in the game.
- **A game stuck or showing garbage?** Close the card and open it again. Some
  games save their state when they quit, so a game that froze may come back
  the same way. If it does, try starting a new game from its menu.

## Known limitations

- The layout is landscape only. The Palm screen does not rotate with the
  TouchPad.
- Not yet tested: the on-screen keyboard button, typing on a Bluetooth
  keyboard, and Palm OS alarms while the app is closed.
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

## Checksum

```
SHA-256  3ef60719e11706f76da210b9b796ab53e436dcde47a9fd8939c08c430f74c098
         org.webosports.app.classicrevamped_1.0.0_all.ipk
```
