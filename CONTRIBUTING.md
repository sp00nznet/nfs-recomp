# Contributing

Issues and pull requests are welcome.

## The one rule

**Nothing from the game goes in the repository.** No game files (the `.EXE`s,
tracks, cars, graphics, films, music, saves), no lifted C (`src/recomp/gen/`), no
function catalog (`analysis/`), nothing from `work/` or `data/`, no
disassembly listings. The tool ships; its output is made on each person's
machine from their own copy. `.gitignore` covers the usual paths; check
`git status` before you commit anyway. Screenshots of the game running are
fine.

## Where your code comes from

Contributions must be your own work or MIT-compatible. No code or tables from
other Need for Speed projects, leaked source included: this project lifts the
game's own program. No cracks and no patched executables either: the lift pins
the binary by SHA-1.

## Testing

See [docs/testing.md](docs/testing.md). Run headless; never run the original
executables.
