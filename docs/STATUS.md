# Status

Updated 2026-12-24. Everything here was driven by script, muted, on a hidden
desktop of a test machine, or for the window and the controller on a test
machine's visible desktop. The images are the game's own frames, taken from
softdd's surface, except the one of fullscreen.

| | |
|---|---|
| Boots | The logos, the title, the main menu. A first start goes straight into the tutorial, as the original does |
| Plays | The tutorial's first page, a new game on a generated map, a scenario, building a store, setting up and linking units, a supplier at a seaport, sales, reports, settings, typing a name; the map editor, farms, factories, the stock market (below) |
| Saves | Saving and loading, from the game and from the main menu; the date, the cash and the store come back as they were |
| Quits | From the main menu, exit code 0 |
| Pace | A day takes what the Speed menu says, within 5 ms (below) |
| Sound | The clicks, the news and the speech through DirectSound, metered; the disc's eight music tracks from its image |
| Window | pcrecomp's presenter: resizing, F10-F12, `--classic`, seen on a desktop. The pointer is exact at three window sizes (below) |
| Wider map | `--wide`: 15 columns of the city instead of 9, drawn by the game (below) |
| Controller | The stick is the pointer; tried with a stand-in for the Xbox driver (below) |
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

## Farms, factories, stocks, the map editor

- **A farm** with cattle and sheep: raising, processing, and leather and wool in
  its stock.
- **A factory** that buys the farm's wool and makes and sells sweaters. The
  Manufacturer's Guide opens.
- **The stock market**: $4.75 million for 5% of a rival took its price from
  $10.06 to $11.06; a rival's owner bought too; selling took it down again.
- **The map editor**: a map of all grassland, painted sea and mountains, a city
  added with a typed name, and a game started on it. The editor refuses a city
  on uneven land, as it should.

![The map editor](img/map-editor.png) ![Buying stock](img/stocks.png)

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

On a test machine's desktop (1280x800, Direct3D 11 on Microsoft's software
renderer) the window was looked at in all five scalings, resized with black
bars, and in fullscreen by F11 and back by Alt+Enter; F10's menu opens in both,
and a restart keeps what was set. Real mouse clicks land on the exact pixel in
fullscreen with the wider map too. With another window in front the clock stops,
and the next day comes when the game is in front again.

![Fullscreen, with the wider map](img/fullscreen.png)

## The wider city map

The game cannot simply be given a bigger screen: about 200 functions place its
panels with some 3,000 fixed numbers for 640x480. The city map is the exception.
It is an object with its own rectangle, and its drawing, its scroll bars, its
mouse and the outline in the regional map all follow that rectangle.

`--wide`, or *Wider city map* in F10's menu, makes the screen 832x480 while a
game is on (16:9 or nearly) and that rectangle 192 pixels wider: 15 columns of the city, not 9.
Everything else stays where it was, and the room under the map is filled with
the game's own stone. The menus and windows outside a game stay 640x480. Two
things in the original had to change for it: the drawing code's checks against
the right edge (33 numbers, in `tools/rebase.py`) and the map's rectangle.

The simulation is the same. One saved game was run for 44 days at Fast with the
map as it was, wider, and with `--classic`; the cash of all the rivals together,
different on each of the 44 days, was the same in all three.

![The wider map](img/wide.png)

## The controller

On a test machine's desktop, with a stand-in `xinput1_4.dll` for the Xbox
driver: the left stick moved the pointer and A clicked through to a new game;
X stopped the clock, and Y, LB, RB and RT set normal, slow, fast and fastest;
D-pad up opened the stock market and B closed it; LT zoomed; D-pad down opened
the settings. With `x = MOUSE1` and `a = NONE` in `controller.ini`, X clicked
and A did nothing. Start, Back and D-pad left and right were not checked.

## Not tried

- A person's hand on the mouse, and a person's ear.
- A real controller: the tests used a stand-in for the Xbox driver.
- A graphics card: the test machines draw Direct3D in software.
- The tutorial after its first page, scenarios to their end, multiplayer (hot
  seat), the Hall of Fame with an entry.
- Mines, logging, oil, research and advertising from the player's side.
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
