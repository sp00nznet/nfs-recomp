# The Need for Speed — Static Recompilation

Static recompilation of **Road & Track Presents: The Need for Speed** (Electronic Arts / Pioneer Productions,
DOS CD, 1995) to a native Windows program. The game is one 32-bit Watcom program for DOS/4GW, `TNFS.EXE`; it
is lifted to C and built into a host of its own. No emulator, no DOSBox.

Built on the [pcrecomp](https://github.com/sp00nznet/pcrecomp) toolchain: its LE front end lifts the program,
and its DOS/4GW host (`runtime/dos32`) answers DOS, DPMI, VESA, the timer, the keyboard, the mouse, the Sound
Blaster and the CD. The lift driver and the host come from the
[Micro Machines 2](https://github.com/sp00nznet/mm2-recomp) and Mass Destruction recomps.

![City, from the driver's seat](docs/screenshots/race.png)

## What it adds

- **A window of its own.** F11 or Alt+Enter is fullscreen, F12 goes through the scalings (sharp, smooth, CRT,
  nearest, integer), F9 is vivid color, F10 the settings menu. The picture keeps its 4:3 shape, and what you
  choose is saved in `nfs.ini`.
- **An Xbox pad**, on the game's own keys: the triggers are gas and brake, the left stick or the d-pad steers
  (all or nothing, as the arrow keys do), the bumpers change gear, X is the handbrake, Y the camera, B the horn,
  A is Enter and Start is Esc. `controller.ini` beside the program changes it (F10 opens it).
- `--classic` starts with plain pixels and natural color, whatever the settings say.

The game itself is untouched: the same speed, rules and pictures.

## Getting Started

You need **your own copy** of *The Need for Speed* for DOS (1995): the CD, or an image of it. Nothing from the
game is in this repository or downloaded for you; everything is built on your machine from your copy. The lift
knows one `TNFS.EXE`, of 28 August 1995; the 1996 Special Edition is a different program and won't work.

### The setup script

It needs a pcrecomp with `dos32`'s CD reads by sector and its conventional memory from 32 KB (pcrecomp #352 and
#353, on `main` since 24 December 2026), and says so if yours is older.

1. Download this repository and unzip it somewhere with 2 GB free.
2. Windows: double-click **`Setup.cmd`** and give it the CD or its image. Linux and macOS: not yet.
3. Play with the **`The Need for Speed`** shortcut in that folder.

### Building by hand

1. Install Python 3.10+ with `pefile` and `capstone`, Visual Studio 2022 with clang-cl, CMake and Ninja.
2. Put [pcrecomp](https://github.com/sp00nznet/pcrecomp) beside this folder (or name it with `PCRECOMP`).
3. Lay the game out, lift and build:

   ```
   py -3 tools\unpack.py "The Need for Speed.cue" game
   py -3 run_lift.py
   build.cmd
   ```

4. Play: `build\nfs.exe`. The first run makes `data\`, the game's `C:`, with its settings, saves and replays, so
   your copy is never written to. `--args "SBPRO GERMAN"` is the German version.

### Keys

The game's own: the arrows drive, **A** and **Z** change gear up and down, **C** the camera, **Space** the
handbrake, **H** the horn, **Esc** pauses. Even with the automatic gearbox a race starts in neutral: press
**A** once. Press Enter briefly in the menus: held, it also changes the first line of the page it opens.

## Status

**In game:** driven by script with the game's own keys, a whole City stage runs from the grid to its results page,
and so does an eight-lap circuit race. Nobody has played it by hand yet.

| Stage | State |
|---|---|
| Lift | 7,473 functions, 0 errors |
| Films, menus, options, car showcase, the attract demo | ✅ |
| A stage raced to its finish, with traffic, a crash and the police | ✅ at the original's 60 steps a second, 30 pictures a second |
| Sizes | 640x480 (the default) and 320x200, as the original |
| Effects, engines, music, speech | play; measured, not listened to |
| Linux, macOS | not yet |

The full table is [docs/STATUS.md](docs/STATUS.md).

## Screenshots

Real output of the recompiled program, saved from the game's own framebuffer:

| | |
|---|---|
| ![The title film](docs/screenshots/film.png) | ![Control Central](docs/screenshots/control-central.png) |
| ![The grid](docs/screenshots/grid.png) | ![Traffic in the tunnel](docs/screenshots/tunnel.png) |
| ![Stopped by the police](docs/screenshots/police.png) | ![The stage's results](docs/screenshots/results.png) |
| ![Rusty Springs in the Diablo](docs/screenshots/circuit.png) | ![The attract demo, a replay](docs/screenshots/replay.png) |
| ![The car showcase](docs/screenshots/showcase.png) | |

## Documentation

- [docs/STATUS.md](docs/STATUS.md): what works, and what nobody has tried
- [docs/bringup.md](docs/bringup.md): the disc, the program, and every wall so far and its fix
- [docs/testing.md](docs/testing.md): headless runs, the mailbox, the route to a race
- [ROADMAP.md](ROADMAP.md), [CHANGELOG.md](CHANGELOG.md)

## Contributors

See **[CONTRIBUTORS.md](CONTRIBUTORS.md)** for who did what. Thank you, all of you.

## License

MIT for this repository's own code ([LICENSE](LICENSE)). The Need for Speed is © Electronic Arts; none of its
files, and nothing generated from them, is in this repository ([NOTICE.md](NOTICE.md)).
