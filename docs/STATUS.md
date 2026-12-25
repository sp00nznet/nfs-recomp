# Status

2026-12-25. Every line marked "works" was seen in the recompiled program's own frames, in a headless run on a
Windows test VM unless the line says "window". The VMs draw with Direct3D 11's software renderer. Nobody has played it
by hand or listened to it yet.

| Stage | State |
|---|---|
| Unpacking the disc | works from a CUE and a folder: 1,055 files, the same as the disc's |
| Lift of `TNFS.EXE` | 7,473 functions, 0 errors |
| Films (EA, Pioneer, the title film, the cars', the police's) | work |
| Control Central, options, graphics, audio, controls and modem pages, name entry, mouse | work |
| Car showcase | the General and Mechanical pages work; the others untested |
| Head to head, City, stage 1 | works: driven by script with the game's own keys from the grid to the finish, 3:39.3, 2nd of 2, and the results page. With traffic, a crash, the crash camera and a police warning on the way; a third ticket ends the race with its film, as it should |
| Tournament, eight cars | works: City's first stage to its results, 3:10.2, 8th of 8. A tournament saved at Control Central loads in a later run and races on; at a checkpoint the game offers no saving. The rest of a tournament is untested |
| Time trial, and the next stage of a route | work: City's first stage in 3:26.0, the Checkpoint page, Continue, and the second stage's first minute. A third stage and a route's end are untested |
| Single race | its start was seen |
| The six roads | City as above; Coastal driven to its third mile, until the police ended it; Alpine, Autumn Valley and Vertigo Ridge for 45 s each |
| Circuits, laps | work: all eight laps of Rusty Springs in the Diablo VT, driven by script to the results page: 8:54.4, 2nd of 2 |
| Pause: continue, replay, quit | work; a replay from the pause has its bar and cameras |
| Pace | the race clock runs with the wall clock; the simulation does 60.0 steps a second, and the game draws 30 new pictures a second |
| Saved replays | work: one saved after a race is on the list in a later run, plays with its cameras, and is deleted again; the five that came with the game are listed. "View highlights" lists them too; none was watched |
| The attract demo (a replay of a circuit, with its replay bar) | works |
| German (`--args "SB16 GERMAN"`), no films (`NOVIDEO`) | work: menus and a race; menus and the demo |
| Sound Blaster 16 (the default) and Pro (`--args SBPRO`) | effects, engines, speech and the menus' music play: measured in WAVs, not listened to. `GUS`, `WSS`, `AWE` and `SB` are untested |
| Music in a race | there is none on this disc: it has music for the credits, the pause, the showcase and the statistics, and a race opens no other |
| 640x480 (the default) and 320x200 races | work: the Graphics Detail page switches between them; 320x200 also at twice the detail (640x400) and 60 pictures a second |
| Leaving the game | works: Esc at Control Central, "Exit to system?", Yes; the program ends with code 0 |
| Modem and serial play | untested |
| `Setup.cmd` | works from a clean clone on a VM with pcrecomp `main` (#366): 325 s, and what it built starts a race |
| Linux, macOS | no |

## What the recomp adds

| | State |
|---|---|
| The window | works (window): F11 and Alt+Enter, F12's scalings, F9, the F10 menu, 4:3 with bars, the mouse in both, settings kept in `nfs.ini` |
| 1280x960 races (`--detail 2`, F10) | work, also in the window and full screen: the driver's view, both outside cameras, and a whole stage with eight cars |
| 60 pictures a second (`--smooth 1`, F10) | works: 60 a second at 60.0 steps a second through a whole stage, with 1280x960 on |
| Are they the same game? | `--check` in a race with each: no memory the simulation reads differs, only the drawing's own |
| A wider picture | no: the dashboard, its mask, the mirror, the panels and the sky are pictures 640 pixels wide. The outside views could be wider; that isn't done |
| The pad | works (window) with a stand-in pad: menus, gears, gas, steering, camera, brake, pause; and with buttons changed in `controller.ini`. The stick and the triggers are proportional. A real pad is untested |
| `--classic` | works: none of the above, and the menus' keys as they were |

## Known faults

- **Loud races clip**, on the Sound Blaster Pro more than on the 16. The game's own mix reaches its limits at its
  default volumes; the host adds nothing to that.
