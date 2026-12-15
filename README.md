# sudoku

A sudoku game for the 3DS/2DS. Builds as both a `.3dsx` (Homebrew Launcher)
and a `.cia` (HOME menu). Set up from the `hello-cia` template. See
`../hello-cia/README.md` for how the build and CIA packaging work.

## Build commands

| Command | What you get |
|---|---|
| `make` | `sudoku.3dsx` |
| `make cia` | `sudoku.3dsx` **and** `sudoku.cia` |
| `make clean` | deletes all build output |

Quick test over Wi-Fi: open the Homebrew Launcher, press **Y**, then run
`make && 3dslink sudoku.3dsx`.

## Saves

The unfinished game (`game.bin`) and every solve (`history.bin`) go in
`sdmc:/3ds/sudoku/` on the SD card. Delete the folder to reset both.

## Tests

The solver, grader and generator (`source/generator.c`) have no 3DS code, so
they run on the computer. This checks every puzzle has one solution and needs
exactly its difficulty's solving technique, and times them:

    cc -O2 -o /tmp/generator_test tests/generator_test.c source/generator.c && /tmp/generator_test

## Still to do

- Replace `meta/icon.png` (48x48), `meta/banner.png` (256x128) and
  `meta/audio.wav`. These are still the hello-cia artwork.
- Bump `CIA_VERSION_MINOR` in the `Makefile` each time you install an update
  over an older version.
