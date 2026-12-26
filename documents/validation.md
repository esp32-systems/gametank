# What was tried

26th December 2026. Nobody has listened to it, or played it with a real gamepad.

## The tests

`python3 source/tests/gametank/run.py` : none is wrong. `development/tests.md` says what they check. Klaus Dormann's tests of the 65C02, and of its extra instructions, pass for both processors.

## Programs, on the PC

Each was started by a script that pressed some buttons, and pictures of them were looked at. They were started, and not played.

| | Tried | |
| --- | --- | --- |
| Games, from https://gametank.zone/games | All 41 | All start, and all are in a game by the end, or in the menu that the script's buttons led to |
| The author's test programs, tutorial and demonstrations | 26 | All ran. Those that should draw did. The blitter's test and the sound player were not compared with a real console |
| The sound, from 5 games | | There was some, at a sensible level. Its pitch was only measured with the tests' own programs |

Two of the games saved something in flash.

It wasn't compared with the author's emulator running, only with what its source says.

## On the board

At full speed, with every picture drawn :

| | Core 0 | Core 1 : the sound processor | Core 1 : drawing |
| --- | --- | --- | --- |
| GameTank Racing, the busiest found | 42% | 66% | 2% |
| Accursed Fiend | 37% | 17% | 2% |
| Cubicle Knight | 29% | 24% | 1% |
| Tanks | 28% | 18% | 1% |
| Bad Apple! | 26% | 19% | 3% |
| Tetris | 23% | 15% | 1% |
| One made for this : a sound program that never rests, the blitter always busy, and every pixel changing each frame | 26% | 53% | 21% |

- Turbo gives the main processor 17.8MHz in GameTank Racing. Flat out that game is 1.5 times real speed, as the sound processor is what limits it, and CRACKY is 4 times.
- 32K starts in 0.3 seconds, and 2M in 0.7.
- The menu, both views, the debugger with both processors, the settings, and saving flash and having it back were seen.

## The Windows version

It builds, and under Wine it drew the same picture of Tetris as the Linux one, to the pixel.
