# Changelog

## [Unreleased]

- `--fast`, for tests: a run on the game's own clock, the same race every time, with a line a step to compare builds by.

### Fixed
- `build.cmd`, which Setup runs, takes a pcrecomp path with a space in it.

## [0.1.0] - 2026-12-25

- `tools/unpack.py` lays out the CD (a CUE, an ISO, a drive or a folder).
- `TNFS.EXE` lifted whole with 0 errors.
- The host: the smallest installation as `C:\NFS`, your copy of the disc as `D:`, a Sound Blaster,
  pcrecomp's window, a pad on the game's keys, headless runs with a mailbox.
- From the opening film to a race: a City stage driven by script to its finish and its results.
- `Setup.cmd` and the launcher's files.
- Sound Blaster 16 sound, now the default (pcrecomp #366); `--args SBPRO` for the 8-bit card.
- A race at 1280x960 and 60 pictures a second in a race, both off by default (F10, `nfs.ini`, `--detail`, `--smooth`);
  `--check` tests that neither changes the game.
- The pad's stick steers and its triggers push the pedals as far as they are moved (F10 turns it off).
- A held Enter, Space, Esc or mouse button acts on one page only; the game's pointer follows the window's exactly.
- The lists of replays and tournaments open: their folders' names, written the way `INSTALL` writes them, stopped the
  game with "locateshape: opn1".
- `--classic`: all of that off, whatever the settings say; what the keys and the F10 menu change there leaves your own
  settings as they were.
- Setup asks for a pcrecomp with the Sound Blaster 16.
