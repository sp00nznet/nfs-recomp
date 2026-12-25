# Bring-up

## The disc

One data track, 560 MB, files dated June to 28 August 1995: the first PC release, in English and German,
not the 1996 Special Edition. `TNFS.EXE` is the game, `SIMDATA\` the tracks, cars, dashboards and engine
sounds, `FRONTEND\` the menus' pictures, music, speech and films, `GAMEDATA\` the settings. There are no
CD audio tracks: the music is `FRONTEND\MUSIC\*.ASF`.

`INSTALL` can copy as little as 4 MB to the hard disk and leave the rest on the CD. The host does the
same (`install` in `src/runtime/main.c`): `GAMEDATA` and `DOS4GW.EXE` go to `data\NFS`, and it writes
`GAMEDATA\CONFIG\PATHS.DAT`, eighteen folders of 80 bytes each, which tells the game what is on `C:` and
what on `D:`:

| | | | |
|---|---|---|---|
| 0 config | 1 savegame | 2 speech | 3 sound banks |
| 4 music | 5 art | 6 modem | 7 films |
| 8 replays | 9 misc | 10 tracks | 11 slides |
| 12 cars | 13 sound banks | 14 car specs | 15 dashboards |
| 16 misc | 17 showcase | | |

`INSTALL` also writes the game's arguments into `NFS.BAT`. The first is the sound card (`SB16` here;
`NOSOUND`, `SB`, `SB16`, `AWE`, `GUS`, `WSS`); then `GERMAN`, `NOVIDEO` and `LOWVIDEO`. `--args` gives others.

## The program

`TNFS.EXE` (1,257,475 bytes) is a 32-bit Watcom C/C++ program for DOS/4GW with 723 KB of code at 0x400000.
It lifts whole: 7,473 functions, 0 errors, 1.5 million lines of C. No function had to be named by hand. A
scan for instructions written over at run time found only data words kept among the code.

## The walls

| Wall | Fix |
|---|---|
| Files on the CD can't be read | The game reads them by sector: it asks MSCDEX for the file's directory entry (`int 2Fh` 150Fh), then sends the drive a READ LONG request (device request 80h). pcrecomp's `dos32` now lays the disc's files out on sectors and answers both |
| "getvesainfo - INVALID DOS SEGMENT 200" | It refuses a DOS block below 7C00h, where DOS itself would be. `dos32`'s conventional memory now starts at 32 KB |
| It asks to calibrate a joystick nobody has | A game port that never answers counts as a stick held over. The host marks the port empty |
| "locateshape - 'opn1' SHAPE NOT FOUND" when a list of replays opens | The list takes names of up to 20 characters, and the game's file search cuts a found path at `\` and `:` only. `INSTALL` writes its own folders in `PATHS.DAT` with `/`, so names came bare; the host's had `\`, and whole paths ran over the next names. It writes `/` now |
| A click acts on the page it opens as well | Pages wait 0.15 s, which was less than a CD took to bring one. The host lets a press act on the page that last saw the button up (`one_page` in `src/runtime/main.c`): `0x409408` reads the menus' keys and `0x47ECF8` their mouse, and whoever calls those is the page |

The first two are in pcrecomp's `runtime/dos32`.

## Checks

The game wants its CD: the drive must be a CD-ROM (`int 2Fh` 150Bh), or it says "NOT A CD ROM DRIVE". The
host answers for the folder with your copy of the disc. It also checks the size of `DOS4GW.EXE`. There is no
manual lookup that we found, in play or in its texts. The program is unpacked and nothing is patched.

## The screen

The menus and the race are 640x480 in 256 colors (VESA mode 101h, banked); the films are mode 13h with the
VGA set to 320x240. `initgraphics` (0x4820C4) also knows 640x400, 800x600, 1024x768 and 1280x1024 (100h,
103h, 105h, 107h), but every call that names a size asks for 640x480 or 320x200. The race takes its size from
two variables that one function sets (0x45C543): 640x480, or 320x200. The Graphics Detail page chooses between them, and starts at 640x480. With less than 5.1 MB of memory
free the game falls back to 320x200 and 8-bit sound by itself; the host always gives it enough.

## Speed

The race's clock and simulation count 60 steps a second at 0x5338C8. The timer interrupt is 100 Hz. A race draws about 30 new pictures a
second in both sizes, and its clock runs with the wall clock.

## Sound

EA Canada's own library mixes the engines, effects, speech and music in software and plays them through the
card's DMA. pcrecomp's `sb.c` is the card, at A220 I5 D1 H5. With `SBPRO` that is
8-bit stereo, with `SB16`, the default here, 16-bit (DMA 5, commands B6h and C6h). The race has engines and effects, and the
music plays in the menus and on the results page.

## A race's picture, and more of it

`src/runtime/view.c` does both F10 items, with the game's own code.

- **1280x960.** A frame (0x45C7BB) draws into a buffer in memory (0x4EB334), then the dashboard's mask copies it to the
  screen and the dials go on top. The road's corners (0x45A059) and everything in the world (0x45AC11) go through one
  record of centre, focal lengths and rectangle, so for those two the record is doubled and the buffer is a
  1280x960 one. Every second pixel goes back into the game's buffer. When the frame is done, a pixel of the screen
  which is still the world's is shown as the four it came from.
  - The game takes all the memory it is offered, so that buffer is allocated at the program's entry (0x483ED8).
  - The three face fillers (0x48F430, 0x48FB90, 0x4A6C70) keep tables of 768 lines on the stack; what lies below line
    768 is filled as a second face.
- **60 pictures a second.** The race's loop (0x430DA4) makes 30 steps a second and one picture for each. The step's
  picture shows the cars and the camera half way from their last places, and it is drawn again a sixtieth of a second
  later with them where they are. Smoke and skid marks, which move on as they are drawn, do so once a step.
- **No wider view.** The dashboard, its mask, the mirror, the panels and the sky are 640-pixel pictures, so the
  driver's view can't be wider. The two outside views could be; that isn't done.

## Addresses

| | |
|---|---|
| 0x543BA0 | pointers to the cars, the player's first; 0x5570B7 how many |
| car +0, +4, +8 | x, height, z, in 16.16 metres |
| car +10h | heading, 0x1000000 a turn, 0 is +z, clockwise |
| car +48h | the road node it is at |
| car +70h | speed, 16.16 metres a second |
| 0x53EB00 | pointer to the road: 36 bytes a node, about 6 m apart, x, y, z at +8 |
| 0x543B0C | the last node of the stage |
| 0x5338C8 | the simulation's step, 60 a second |
| 0x5486E8, 0x5486EC | the race's screen size; 0x5352F0 is 1 for 640x480 |
| 0x4AB0BA, 0x482FC4 | the keyboard's and the timer's interrupt handlers |
