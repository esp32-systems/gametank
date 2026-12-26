# What it doesn't do

## What it hasn't got

- The expansion port on the back, and things that plug into it.
- Paddles, a mouse or other controllers. Only gamepads.
- Cartridges with chips of their own, besides 2M of flash and 32K of RAM.

## What differs

- **The colours** are those that the console's author captured from a real one. A television's could be a little different.
- **Its memory is empty when it is turned on.** A real one's has anything in it, so a program that forgets to clear it might work here, and not there.
- Flash is written and erased at once. A real one takes about a second to erase 64K, and can't be read meanwhile, so a program that forgets to wait works here.
- Turbo is for the main processor only. A game that waits for the blitter is no quicker.
- An instruction that uses a register does so in its last cycle. For most that is right. `inc` and others that read and then write do both then.
- **On the board**, the sound processor is up to a frame behind the main one. That is hidden, but for one case : the first time that it writes to a byte, the main one may see it that late. No game was found that shows it.
