# Capitalism Plus — Static Recompilation

Static recompilation of **Capitalism Plus** (Enlight Software, 1997), Trevor
Chan's business simulation, from its shipping `CAPWIN.EXE` to C, linked into one
32-bit host on [pcrecomp](https://github.com/sp00nznet/pcrecomp)'s `native32`
runtime. DirectDraw is softdd, a software DirectDraw; the music is the disc's
own CD audio, played from its image. No emulator, and the binary is not patched.

![A store that sells sofas](docs/img/store.png)

## Status

**In game.** The tutorial with its speech, new games, scenarios, the map
editor, stores, farms and factories, the stock market, reports, saving, loading and quitting work, and the days
pass at the speeds the manual gives. It was played by script so far, on our
test machines, not by hand, and nobody has listened to it. See **[docs/STATUS.md](docs/STATUS.md)** for what was measured and what
was not tried.

| Module | Base | Functions | What it is |
|---|---|---|---|
| `CAPWIN.EXE` | `0x00400000` | 5,246 | the whole game (Visual C++, static CRT) |

0 lift errors, 0 unresolved imports. The disc also has a DOS version of the same
game; [why this one](docs/bringup.md#which-of-the-two-programs).

## Getting started

You need **your own Capitalism Plus disc**: its `.cue` and `.bin`, an `.iso`,
the CD, or a folder with its files. The music is on the disc's audio tracks, so
it needs the `.cue`. This repository contains no game files and no generated
source.

1. Download this repository and unzip it somewhere with 1.5 GB free.
2. Double-click **`Setup.cmd`**. It checks the tools (Python, Visual Studio
   2022 C++) and asks before it installs any, finds the disc or asks for it,
   copies the game to `game\`, lifts, builds, and makes a shortcut.
3. Double-click `Capitalism Plus` in that folder.

By hand:

```
py -3 tools\unpack.py "E:\images\Capitalism Plus.cue" game
py -3 tools\rebase.py        # game\ -> work\rebased\
py -3 tools\catalog.py       # finds the functions
py -3 run_lift.py            # src\recomp\gen\, 0 errors expected
build.cmd                    # build\capplus.exe
build\capplus.exe --run
```

This needs an up-to-date pcrecomp `main` (24 December 2026 or later); Setup
checks, and says so if yours is older.

## Playing

The mouse does everything: click to select, double-click to set up a unit,
right-click to close a window or choose a filter. The first run starts the
tutorial.

| Key | |
|---|---|
| Q | Stop the clock |
| W, E, R, T, Y | Slowest, slow, normal, fast, fastest |
| S, L | Save, load |
| M | The newspapers on or off |
| Z, H | Zoom the map, city names |
| 1 to 9 | The reports |
| D | The game's settings |
| Escape, Alt+Q | Leave the game, quit |
| **F10, F11, F12** | The window's: settings, fullscreen, scaling |

**The window** opens at the largest whole multiple of 640x480 that fits and can
be resized; F10 has the scaling, the sound's Mute and the controller, and keeps
them in `capplus.ini` beside the program. `--classic` is the game's own
640x480 and nothing added. The game stops while another window is in front, as it always did.

**A wider city map**: *Wider city map* in F10's menu, or `--wide`, shows 15
columns of the city instead of 9 from the next start. It is the game's own
drawing, not a stretch, and changes nothing in the simulation.

![The wider city map](docs/img/wide.png)

**An Xbox controller** works from the start:

| | |
|---|---|
| Left stick | The pointer |
| A, B | Left and right click |
| X, Y, LB, RB, RT | Stop, normal, slow, fast, fastest |
| D-pad left, right, up, down | Previous firm, next firm, stock market, settings |
| LT, Start, Back | Zoom, Enter, Escape |

F10 turns it off or opens `controller.ini`, where each button can be changed.

- Saved games are in `game\`, as `.SAV` files.
- "Fastest" is 30 days a second at most. `--fastest 0` is the original's: as
  fast as the PC goes, which is ten years in six seconds.
- `PCRECOMP_MUTE=1` in the environment silences it.

For testing, `--headless` runs on a desktop of its own, `--script FILE` plays a
list of clicks and keys, and `--log` prints the days, the cash and the sound
([docs/STATUS.md](docs/STATUS.md#running-it)). `--help` lists the rest.

## Contributors

See [CONTRIBUTORS.md](CONTRIBUTORS.md) for who did what, and
[CONTRIBUTING.md](CONTRIBUTING.md) before you send something.

## License

This repository's own code is MIT ([LICENSE](LICENSE)). Capitalism Plus is ©
1995-1997 Trevor Chan and Enlight Software. None of its files, and nothing
generated from them, is in this repository ([NOTICE.md](NOTICE.md)).
