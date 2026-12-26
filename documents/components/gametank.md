# The console

## The machine : `gametank_machine.c`

The 65C02 is built in it. Memory is eight pieces of 8K, each read through a pointer. One without a pointer goes to `_ReadSlowly()` : the registers, and `4000` while the blitter is busy.

It runs to the end of a line, or to an interrupt if that is sooner. Everything else is brought up to a time when it is needed. An instruction that changes when the next interrupt is stops it (`_InterruptsChanged()`), so that it is worked out again.

`gametank_run.c` keeps it in time, and in step with the display.

## The blitter : `blitter`

`BLTRun()` does all the pixels up to a time. It is called before anything that could show the difference. A row is done in pieces that are together in both memories, so most is `memcpy()`.

## The sound processor : `acp`, and `gametank_sound.c`

`acp.c` is the chip : another 65C02, built with other names (`C02_CORE`), 4K, the counter and the DAC. A `jmp` to itself, or `wai`, passes the time until the next tick, which is how most sound programs wait.

`gametank_sound.c` runs it. On the board it has a task on core 1. What the main one writes is queued with its time. Reading is harder, as games do it up to 800 times a frame, and waiting each time took more than all of core 0. They only read what they wrote themselves, so there is a copy, and `acpWrote[]` says which bytes the sound processor has written. Only those are waited for.

The DAC is made into samples as it goes, each the average over its time. `AUDFill()` takes them, and keeps the ring about 40ms full by making them up to 1.5% longer or shorter.

## The picture : `gametank_video.c`

A row is copied when the television gets to it, and goes in a queue to core 1, which makes 5 or 7 lines of the display from it. A row that is the same as it was isn't drawn.

## Cartridges : `gametank_cartridge.c`, and `flash`

`flash.c` is the chip and its commands. It keeps which 4K blocks have changed, and those are what is saved, with a check of the cartridge that they are for.

## Pads : `gametank_pads.c`

The keys, USB pads and `control.py` are all put together once a frame.
