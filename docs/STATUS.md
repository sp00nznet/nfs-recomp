# Status

2026-12-23. Every line marked "works" was seen in the recompiled program's own frames, in a headless run on a
Windows test VM unless the line says "window". Nobody has played it by hand yet.

| Stage | State |
|---|---|
| Unpacking the disc | works from a CUE and a folder: 1,055 files, the same as the disc's |
| Lift of `TNFS.EXE` | 7,473 functions, 0 errors |
| Films (EA, Pioneer, the title film, the cars') | work |
| Control Central, options, graphics, audio and controls pages, name entry, mouse | work |
| Car showcase | opens, with its General page; the other pages untested |
| A race: head to head, City, stage 1 | works: driven by script with the game's own keys from the grid to the finish, 3:39.3, 2nd of 2, and the results page. With traffic, a crash, the crash camera and a police warning on the way |
| Pace | the race clock runs with the wall clock; over 297.7 s of a race the simulation did 17,860 steps, 60.0 a second, and drew 30 new pictures a second |
| Stages 2 and 3 after the results, a whole route | untested |
| The attract demo (a replay of a circuit, with its replay bar) | works |
| German (`--args "SBPRO GERMAN"`), no films (`NOVIDEO`) | work: menus and a race; menus and the demo |
| Effects, engines, music, speech on the Sound Blaster Pro | play: measured in a WAV, not listened to |
| `SB16` | silent: pcrecomp's Sound Blaster is an SB Pro. The others (`GUS`, `WSS`, `AWE`, `SB`) are untested |
| 640x480 (the default) and 320x200 races | work: the Graphics Detail page switches between them; about 31 new pictures a second at 320x200 (501 in 16.1 s) |
| Circuits, laps | work: all eight laps of Rusty Springs in the Diablo VT, driven by script to the results page: 8:54.4, 2nd of 2. The other circuits are untested |
| Leaving the game | works: Esc at Control Central, "Exit to system?", Yes; the program ends with code 0 |
| Tournament, time trial, single race with eight cars to its end | untested (a single race's start was seen) |
| Saved games, settings kept in a new run, replays of your own | untested |
| Modem and serial play | untested |
| The window and pad | work on a VM's desktop (window, Direct3D 11's software renderer) with a stand-in pad: menus, gear, gas, steering, camera, brake, pause. A real pad, a real graphics card and full screen are untested |
| `Setup.cmd` | works from a clean clone of `81dc63f` on a Windows VM, given the disc's folder: 454 s, and the program it built runs. Needs pcrecomp #352 and #353, on its `main` since 24 December 2026; the script's check for them passes there |
| Linux, macOS | no |

## Known faults

- **A held Enter acts twice.** The menus look at whether the key is down, and a page now opens at once, so an
  Enter held 0.15 s also changes the first line of the page it opens: Options goes from "Head to head" to
  "Single race", Graphics Detail from 640x480 to 320x200. Taps of
  0.03 and 0.08 s do not. The original on a slower machine opened its pages later.
- **Loud races clip.** The game's own 8-bit mix reaches its limits (0.1 to 0.4% of a race's samples) at its
  default volumes; the host adds nothing to that.
