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
| `--args A` | the game's own arguments (default `SBPRO`) |
| `--headless`, `--seconds S`, `--watchdog S` | no window; end after S seconds; end S seconds after the start whatever happens |
| `--shot S FILE`, `--keys "S:key,..."` | save the screen; press keys at S seconds, in order of time |
| `--mailbox FILE` | read commands from FILE as they arrive |
| `--scale MODE`, `--look natural\|vivid`, `--fullscreen`, `--windowed`, `--gdi`, `--no-pad` | the window (pcrecomp's presenter) |
| `--classic` | plain pixels and natural color, whatever the ini says |
| `--mute`, `--wav FILE` | no sound device (`PCRECOMP_MUTE=1` too); the mix into a WAV |
| `--log` | log the DOS host's calls |

A key is held 0.15 s; `key+S` holds it S seconds, `+key` and `-key` press it and let it go. The menus look at
whether a key is down, so an Enter held too long also acts on the page it opens: use `enter+0.03` there.
`click@X;Y`, `rclick@X;Y` and `move@X;Y` are the mouse, in screen pixels.

## The mailbox

The file is taken and deleted as it is read, so write it elsewhere and rename it in place. A line is a key
as above, or one of these, which `--keys` also takes as `S:!line`:

| | |
|---|---|
| `drive 1 [SIDE [MAX]]`, `drive 0` | drive the player's car along the road with its keys: SIDE metres right of the middle (3), MAX metres a second (60) |
| `shot PATH`, `burst N DT PREFIX` | a picture; N of them DT s apart |
| `peek ADDR N`, `mem ADDR LEN FILE`, `dump FILE` | guest memory: dwords with the time, a range, the program's image and data |
| `where`, `vga`, `ptest DIR`, `quit` | the function running; the VGA's registers; the picture at every scaling; end |

`drive` reads the road's nodes and the cars, changes lanes for traffic, brakes for bends, and presses A when the
car stands in neutral. It writes nothing into the game.

## The route to a race

| Seconds | Screen | Do |
|---|---|---|
| 4 | films | `esc` |
| 8 | Control Central | `down` three times to DRIVE, `enter` |
| 15 | "Please enter name" | `enter` |
| 23 | the grid, green at about 22 s | `!drive 1 3 50` (or A for first gear, and the arrows) |
| about 245 | the stage's results | `enter` |

```
build\nfs.exe --headless --watchdog 330 --keys "4:esc,8:down,9:down,10:down,12:enter,15:enter,23:!drive 1 3 50" --shot 250 end.bmp
```

## The pace

The clock in the race's own picture runs with the wall clock, and `peek 0x5338C8 1` twice gives the
simulation's steps: 60 a second.
