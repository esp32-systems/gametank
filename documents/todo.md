# What could still be done

- **The music was slow once** (the owner, on the board, 27th December 2026). Afterwards it sounded right, and so did HOPMAN. It was right after the debugger was closed and the games were started again, with nothing changed, and then ran at 60.0 frames a second with core 1 over 70% idle. The cause isn't known : if it comes back, run `control.py cores` and `control.py speed` before restarting anything.
- Play it with real gamepads, if the owner hasn't.
- Paddles, with a mouse. The author has a test program for them.
- Compare the colours and the sound with a real console's.
- Which quarter of the sprites the processor sees, after a blit that ends at a quarter's edge, on a real console : `development/hardware.md`.
