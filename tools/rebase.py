#!/usr/bin/env python3
"""Copy the module Capitalism Plus runs into work/rebased/, where the lift reads it.

It is one exe (CAPWIN.EXE, MSVC 4.x, linked at 0x00400000) and nothing is
relocated. One thing changes in the copy: where the drawing code checks or clips
at the screen's right edge (SCREEN_EDGE) it does so at 832 pixels, not 640, for
the wider city map (src/runtime/host.c, "the wide view"). The game's surfaces are
that wide in any case; without the setting only the first 640 are shown.

    py -3 tools/rebase.py            # game/ -> work/rebased/
"""
import os
import shutil
import sys

import pefile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

# module -> base. Keep in step with src/runtime/host.c.
MODULES = {'CAPWIN.EXE': 0x00400000}


# Instructions with the screen's width (640, or 639) as their immediate, in the
# game's drawing primitives and its pointer's. Not the ones that center a box.
SCREEN_EDGE = (
    0x4044BD, 0x4044C4, 0x404661, 0x404670, 0x40C9A3, 0x40CAF9, 0x40FACC, 0x40FAD4, 0x41519F, 0x4151A7, 0x415783,
    0x417BAB, 0x417C6C, 0x417C74, 0x417D24, 0x417DD4, 0x417E98, 0x417F32, 0x418025, 0x4181A0, 0x41831A, 0x42E6A4,
    0x42E7D0, 0x42E92D, 0x42EA47, 0x42EEFC, 0x42F0EF, 0x42F61E, 0x453D44, 0x453E21, 0x46B134, 0x46B211, 0x46B451)
WIDER = 192


def widen(path):
    d = bytearray(open(path, 'rb').read())
    pe = pefile.PE(data=bytes(d))
    for va in SCREEN_EDGE:
        o = pe.get_offset_from_rva(va - pe.OPTIONAL_HEADER.ImageBase)
        at = [i for i in range(o + 1, o + 7) if d[i:i + 2] in (b'\x80\x02', b'\x7f\x02')]
        if len(at) != 1:
            sys.exit('%08X: not the CAPWIN.EXE this was written for' % va)
        d[at[0]:at[0] + 2] = (int.from_bytes(d[at[0]:at[0] + 2], 'little') + WIDER).to_bytes(2, 'little')
    open(path, 'wb').write(d)


def main():
    out = os.path.join(ROOT, 'work', 'rebased')
    os.makedirs(out, exist_ok=True)
    for name in MODULES:
        shutil.copyfile(os.path.join(ROOT, 'game', name), os.path.join(out, name))
        widen(os.path.join(out, name))
        print(name)


if __name__ == '__main__':
    main()
