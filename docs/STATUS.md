# Status

Updated 2026-12-24. Everything here was driven by script, muted, on a hidden
desktop of a test machine. Every image is the game's own 640x480 frame, taken
from softdd's surface, never a screen read.

| | |
|---|---|
| Boots | The logos, the title, the main menu. A first start goes straight into the tutorial, as the original does |
| Plays | The tutorial's first page, a new game on a generated map, a scenario, building a store, setting up and linking units, a supplier at a seaport, sales, reports, settings, typing a name |
| Saves | Saving and loading, from the game and from the main menu; the date, the cash and the store come back as they were |
| Quits | From the main menu, exit code 0 |
| Pace | A day takes what the Speed menu says, within 5 ms (below) |
| Sound | The clicks, the news and the speech through DirectSound, metered; the disc's eight music tracks from its image |
| Window | pcrecomp's presenter: resizing, F10-F12, `--classic`. The pointer is exact at three window sizes (below) |
| Lift | 5,246 functions, 0 errors, 0 unimplemented instructions, 53 files |
| Build | netlab farm, clang-cl /O1, 24 s cold |

![Main menu](img/main-menu.png) ![The tutorial](img/tutorial.png)

## A game played

1. *Start a New Game*, the settings as they are, *Ok*: 10 million dollars on 2
   January 1990.
2. A department store in Chicago for $2.6 million, with a purchasing unit
   ($50,000) and a sales unit ($100,000), linked.
3. Sofas from a seaport at $160 and $35 freight. The first deliveries cost some
   $63,000 a day for three days, then the cash rises with the sales.
4. At Fastest to December 2000: $50 million, and in the product report the
   store has a part of Chicago's sofa market. Rivals have built around it.

![A seaport's goods](img/seaport.png) ![The store, selling](img/store.png)
![The product report](img/product-report.png) ![Two saved games](img/saves.png)
![A scenario](img/scenario.png)

## The pace

The manual gives the speeds as seconds a day. `--log` prints each change of the
date.

| Speed | Manual | Measured | Range |
|---|---|---|---|
| Slowest | 6 s | 6.001 s | 6.001 to 6.002 |
| Slow | 3 s | 3.002 s | 3.001 to 3.002 |
| Normal | 1 s | 1.001 s | 1.000 to 1.003 |
| Fast | 0.5 s | 0.502 s | 0.500 to 0.503 |
| Fastest | "maximum" | 0.034 s | 0.003 to 0.039 |

Those are 3 to 19 days each, and 150 at Fastest, in one run. A longer one at
Normal went through 239 days, eight months: 1.002 s each, 0.998 to 1.005, with
five music tracks one after another.

"Fastest" has no delay in the game: a day is as long as its work takes. That
was 1.6 ms, 640 days a second. The host makes it at least 33 ms
(`--fastest MS`; 0 is the original's).

## The window

The game draws 640x480 in 256 colours, and nothing else. The mouse was moved to
pixels of the game in a window of 640x480, 1280x720 and 900x900, through the
presenter's mapping, and the game's own idea of the pointer read back: all six
were the exact pixel, in `--classic` too.

The hidden desktop has no Direct3D swap chain, so there the presenter drew with
GDI. What it looks like with Direct3D was not seen for this game.

## Two stops, once

In one early run the game stood still for some 15 seconds, twice, at the start of
a music track, and the music with it. It most likely waited for the test
machine's disk: the music was read as it played, under a lock the game's own CD
calls need. The host now reads the music's file once at the start, and it did
not happen again, in runs of up to ten minutes. The cause was not proven.

## Not tried

- A person's hand on the mouse, and a person's ear.
- The window on a visible desktop: fullscreen, the scaling, F10's menu, and what
  happens when another window comes to the front.
- A controller.
- The tutorial after its first page, scenarios to their end, multiplayer (hot
  seat), the map editor, the Hall of Fame with an entry.
- Factories, farms, mines, research, advertising and the stock market from the
  player's side.
- The CD itself in a drive. `tools/unpack.py` was tried with the `.cue`, an
  `.iso` and a folder: the same 1,025 files each time, the music only from the `.cue`.

## Running it

```
build\capplus.exe --run --headless --log --script play.txt --watchdog 120
```

```
wait 8
click 320 240
wait 3
click 320 240
wait 3
click 142 447
wait 2
click 300 200
click 238 438
wait 3
key 82
wait 20
shot after.bmp
```

This skips the logos, loads the second saved game and runs it at Normal for 20
days. `--mailbox FILE` takes the same lines from a file while the game runs, and
`--guard` finds writes past the end of a heap block. The full list of script
lines is above `static void mouse` in `src/runtime/host.c`.
