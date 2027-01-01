# Changes

## 1st January 2027 : version 1.4

- **Ctrl-F11 opens the menu**, and closes it. It was Print Screen, which Windows and Linux use for a picture of the screen. Print Screen is now an ordinary key.
- **The Windows and Linux downloads have `control.py`**, which works the emulator from a script or the command line. It needs Python 3. `control.md` has its commands.
- `install.md` explains the launcher, which keeps several emulators on the board.

## 1st January 2027 : version 1.3

- **On the SD card, everything but the ROMs is in `/software/gametank`**, which was `/gametank`. Move yours, or it won't find them. That is the games, the disks, and the settings. The ROMs stay in `/systems/roms/gametank`.
- **The 65C02's decimal `SBC` is right for bytes that aren't decimal** (with a digit from A to F) as well : `$00 - $0F` is `$8B`, not `$9B`. No program is known to need it. Found by the published tests of each opcode, in the Foenix F256's emulator.
- **On the PC, a file is started by its name by itself**, as the last thing on the line. `-start` is for one on the storage. `usage.md` has them.
- The parts that the emulators have in common are in one place, https://github.com/esp32-systems/components, as `source/shared`. Nothing is different to use. A `git clone` needs `--recurse-submodules`, or the first `make` fetches it.

## 29th December 2026 : version 1.2

- **A quick tap of Scroll Lock always stops it for the debugger**, and quick taps of the debugger's own keys work too. One that was let go before the debugger looked was missed.
- **Games on the SD card are looked for in `/gametank`**, not `/roms/gametank`. Move yours, or it won't find them.
- **The lists of files show everything.** What can't be used here is grey, after the rest.

## 28th December 2026 : version 1.1

- **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift, on a board that has the launcher.
- **`control.py` is the same in every one of these emulators.** What is only for this one is in `machine.py`, beside it. All the commands are in `documents/control.md`. Some have changed : joysticks are numbered from 1, `run` takes its frames in decimal. It can `try` a file from the PC, and `shot` takes PNG or PPM.
- **The debugger's keys are the same in every one of these emulators.** Up and Down move its memory, and Escape runs it. They are all in `documents/usage.md`.
- **The debugger's cycles are those since the frame began**, in decimal.
- **The debugger's names are green and its values cyan**, in columns.

## 26th December 2026 : version 1.0

- **The first version.** A GameTank : both processors, the blitter, cartridges of 8K to 2M and what they save, two gamepads or a keyboard for two, a menu, and a debugger for both processors.
