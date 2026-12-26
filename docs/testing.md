# Testing: headless runs, the mailbox, screenshots

Never run the original program. Runs are headless (no window) and make no sound; screenshots are the
game's own picture, taken at its retrace.

```
build\nfs.exe --headless --watchdog 60 --shot 5 film.bmp
```

| Flag | |
|---|---|
| `--game DIR` | your copy, as `tools/unpack.py` lays it out (default `game`; `cd` in it is `D:`) |
| `--data DIR` | the folder the game runs in, seen as `C:\` (default `data`; made on the first run) |
| `--args A` | the game's own arguments (default `SB16`) |
| `--headless`, `--seconds S`, `--watchdog S` | no window; end after S seconds; end S seconds after the start whatever happens |
| `--fast` | headless, with the game's own turns as the clock: faster than real time, and the script and `drive` act at the same game step every run. While `drive` is on, a `[step]` line for each step seen: compare two builds' logs. No `--wav`. Set `DOS32_EPOCH` too, for the same date |
| `--shot S FILE`, `--keys "S:key,..."` | save the screen; press keys at S seconds, in order of time |
| `--mailbox FILE` | read commands from FILE as they arrive |
| `--scale MODE`, `--look natural\|vivid`, `--fullscreen`, `--windowed`, `--gdi`, `--no-pad` | the window (pcrecomp's presenter) |
| `--detail 1\|2` | a race's road and cars at the game's size, or at twice that each way |
| `--smooth 0\|1` | a race's pictures: one a step (30 a second), or two |
| `--check` | a test: see "The simulation" below |
| `--classic` | plain pixels and natural color, detail 1, smooth 0, no analogue pad, and the menus' keys as they were, whatever the ini says |
| `--mute`, `--wav FILE` | no sound device (`PCRECOMP_MUTE=1` too); the mix into a WAV |
| `--log` | log the DOS host's calls |

A key is held 0.15 s; `key+S` holds it S seconds, `+key` and `-key` press it and let it go.
`click@X;Y`, `rclick@X;Y` and `move@X;Y` are the mouse, in screen pixels: a click acts on what is lit, so move there
half a second before.

## The mailbox

The file is taken and deleted as it is read, so write it elsewhere and rename it in place. A line is a key
as above, or one of these, which `--keys` also takes as `S:!line`:

| | |
|---|---|
| `drive 1 [SIDE [MAX]]`, `drive 0` | drive the player's car along the road with its keys: SIDE metres right of the middle (3), MAX metres a second (60) |
| `shot PATH`, `burst N DT PREFIX` | a picture; N of them DT s apart |
| `peek ADDR N`, `mem ADDR LEN FILE`, `dump FILE` | guest memory: dwords with the time, a range, the program's image and data |
| `pad LX LT RT` | the stick (-1 to 1) and the triggers (0 to 1), with no pad; headless only |
| `where`, `vga`, `ptest DIR`, `quit` | the function running; the VGA's registers; the picture at every scaling; end |

`drive` reads the road's nodes and the cars, changes lanes for traffic, brakes for bends, and presses A when the
car stands in neutral. It writes nothing into the game.

## The route to a race

| Seconds | Screen | Do |
|---|---|---|
| 4 | films | `esc` |
| 14 | Control Central | `move@170;404`, a second later `click@170;404` (DRIVE); Options is at 190;364, the road at 450;318 |
| 18 | "Please enter name" | `enter` |
| 28 | the grid, green at about 27 s | `!drive 1 3 50` (or A for first gear, and the arrows) |
| about 250 | the stage's results | `enter` |

```
build\nfs.exe --headless --watchdog 330 --keys "4:esc,13:move@170;300,14:move@170;404,15:click@170;404,16.5:move@170;300,18.5:enter,28:!drive 1 3 50" --shot 270 end.bmp
```

A slow machine reaches Control Central some seconds later; a click that comes too early is lost.

## The simulation

The clock in the race's own picture runs with the wall clock, and `peek 0x5338C8 1` twice gives the
simulation's steps: 60 a second (30 steps of 2).

`--check` with `--detail 2` or `--smooth 1` draws every frame of a race twice: as asked, then, with the program's data
and its cars put back as they were, as the game does it. It prints each piece of memory that comes out different, once.
What it lists should be the drawing's own: projected corners, work lists, the marks of the last dials drawn, the
counts of pictures.
