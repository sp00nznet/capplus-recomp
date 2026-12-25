# Bringup notes

What had to be found out to get *Capitalism Plus* running. Addresses are of
`CAPWIN.EXE` (709,120 bytes, linked 29 April 1997, base `0x00400000`).

## Which of the two programs

The disc has the game twice, both version 1.0 and both of 29 April 1997:

| | `CAPPLUS.EXE` | `CAPWIN.EXE` |
|---|---|---|
| Runs on | DOS, DOS/4GW, a VESA 2 driver | Windows 95, DirectDraw |
| Screen | 640x480, 256 colours | the same |
| Music | MIDI (`MUSIC.RES`) | the disc's eight CD audio tracks |
| Sound | real-mode DIGPAK and MIDPAK drivers | DirectSound |
| Data files, saved games' folder, rules | the same | the same |

`CAPWIN.EXE` it is: the same game with better music, and the only host work it
needs is a window, a sound buffer and a CD. The DOS one would need its
real-mode drivers run as well, to end up with MIDI. Its strings show no option
the Windows one lacks.

`CAPSTART.EXE` and `CAP.BAT` belong to the DOS one. They measure the free
extended memory, and under 3.6 MB turn DOS/4GW's virtual memory on
(`DOS4GVM=@CAP.VMC`). Nothing else.

The word "manual" in `CAPPLUS.EXE` is in its message about a missing VESA
driver ("Please read the Trouble Shooting section of the manual"). There is no
manual lookup in either program.

## The disc

`0x410410` goes through the drives C: to Y:, takes those that `GetDriveTypeA`
calls a CD-ROM, and looks for `\CAPPLUS.EXE` there. The scenarios and the
tutorial are then read from that drive, everything else from the current
folder. The check is left alone. The host shows the game's folder as drive D:,
in four calls: `GetDriveTypeA`, `CreateFileA`, `FindFirstFileA`, and
`mmioOpenA` for the tutorial's spoken pages.

`mciSendCommandA` for the `cdaudio` device is answered by pcrecomp's `mcicd32`
from `music.cue`. The game asks for "track n + 1" of a disc whose first track
is data, so `tools/unpack.py` puts one empty data sector before the audio.

## A bug of 1997: closing the wrong thing

`0x413C20`, which lists files, ends with `FindClose(&find_data)`. It should
pass the handle. Windows 95 answered with an error that nobody read. Today's
Windows takes the address for a handle of its own, frees what it finds there,
and stops the program for a corrupt heap. It only happens when the search found
something, so the first start works, and every start after the first saved game
dies on the way to the main menu. The host closes the search the game means
(`cp_FindClose`).

It was found with `--guard`, which gives each heap block a page of its own
that ends in one that is not there. No block was overrun, so it was not the
game's heap at all, and the exception handler then named `FindClose`.

## The clock

The game has one clock, the C runtime's `clock()` (`0x488540`). The main loop
(`0x478460`) does a day's work in three parts and starts the next day when
`clock()` passes `[0x4A6628]` and the speed's delay `[0x4A6614]` is over. The
date is at `0x4A7854`, the player's corporation at `[0x4A782F]`, its cash a
float at +0x18A.

The loop polls `PeekMessageA` without a pause, three million times in five
seconds. The host sleeps 1 ms in it when there is no message, but not at
"Fastest", which is as fast as the machine goes.

## The screen

640x480 in 256 colours, fullscreen DirectDraw, drawn in a surface in memory and
copied whole to the primary about every 33 ms (`0x40CAB0`). The function
invalidates its window and paints it at once. On native32's headless desktop
every invalidate posts a `WM_PAINT`, whose handler does the same again, without
end: the host answers `InvalidateRect` with the plain one.

For the wider city map the back buffer is 832 wide in every mode, and the
drawing code compares with constants instead of the surface's width. So
`tools/rebase.py` raises those 33 numbers, 640 and 639, to 832 and 831 in the
copy that is lifted. Nothing draws past 640 unless something is put there. The
map's object is at `[0x4A5264]`; `widen_map` in `src/runtime/host.c` moves its
right edge, and `wide_strip` fills the room under it with the game's own tile
function.

## Fifteen seconds without a picture

Now and then the game stood still for up to 15 seconds as the music went from
one track to the next. The toolkit's CD code prints a line there while it holds
the music's lock, and with standard output going to a file on a busy disk that
print waited. The host's standard output is buffered now, and its own log is
written by a thread of its own.
