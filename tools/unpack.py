#!/usr/bin/env python3
"""unpack.py DISC [GAMEDIR]: lay out the Capitalism Plus CD for the host.

DISC is the CUE of a BIN/CUE image, an ISO, or the folder or drive of a disc.
GAMEDIR gets the disc's CAPWIN.EXE and CAPPLUS.EXE (the game looks for that
one to know its disc; it is never run) and the folders the game reads. From a
CUE it also gets the music: music.bin, the disc's audio tracks one after
another, and music.cue. The disc's other files (demos of other games, DirectX,
the manual's PDF, the DOS sound drivers) are left alone.

Saved games live in GAMEDIR too; nothing but the disc's own files is written.
"""
import os
import re
import sys

_PC = os.environ.get('PCRECOMP') or os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'pcrecomp')
sys.path.insert(0, os.path.join(_PC, 'tools', 'assets'))
from iso_peek import Reader, walk                           # noqa: E402

FILES = ('CAPWIN.EXE', 'CAPPLUS.EXE', 'README.TXT')
DIRS = ('GAMESET', 'MAPS', 'RESOURCE', 'SCENARIO', 'SOUNDS', 'TUTORIAL')
SECTOR = 2352


class BinReader:
    """iso_peek's Reader on a raw BIN: 2352-byte sectors (mode 1, or mode 2 form 1) holding 2048 of data."""

    def __init__(self, path, mode):
        self.fh, self.head = open(path, 'rb'), 24 if 'MODE2' in mode else 16

    def read(self, off, size):
        first, last = off // 2048, (off + size + 2047) // 2048
        self.fh.seek(first * SECTOR)
        raw = self.fh.read((last - first) * SECTOR)
        data = b''.join(raw[i + self.head:i + self.head + 2048] for i in range(0, len(raw), SECTOR))
        return data[off - first * 2048:][:size]


def tracks(cue_path):
    """[(number, mode, file, first sector, end sector)] of a CUE, by each track's INDEX 01."""
    out, bin_, num, mode = [], None, 0, ''
    for line in open(cue_path, encoding='utf-8', errors='replace'):
        if m := re.match(r'\s*FILE\s+"?([^"]+?)"?\s+\w+\s*$', line):
            bin_ = os.path.join(os.path.dirname(cue_path), os.path.basename(m[1].replace('\\', '/')))
        elif m := re.match(r'\s*TRACK\s+(\d+)\s+(\S+)', line):
            num, mode = int(m[1]), m[2]
        elif m := re.match(r'\s*INDEX\s+01\s+(\d+):(\d+):(\d+)', line):
            out.append([num, mode, bin_, (int(m[1]) * 60 + int(m[2])) * 75 + int(m[3]), 0])
    for i, t in enumerate(out):
        same = i + 1 < len(out) and out[i + 1][2] == t[2]
        t[4] = out[i + 1][3] if same else os.path.getsize(t[2]) // SECTOR
    return out


def msf(n):
    return '%02d:%02d:%02d' % (n // 4500, n // 75 % 60, n % 75)


def put(path, data):
    os.makedirs(os.path.dirname(path) or '.', exist_ok=True)
    with open(path + '.part', 'wb') as f:
        f.write(data)
    os.replace(path + '.part', path)


def music(ts, game):
    """music.bin and music.cue. The game plays tracks 2 to 9 by number, so track 1 stays: one sector of it."""
    audio = [t for t in ts if t[1] == 'AUDIO']
    if not audio or audio[0][0] != 2:
        return 0
    cue, at = ['FILE "music.bin" BINARY', '  TRACK 01 MODE1/2352', '    INDEX 01 00:00:00'], 1
    with open(os.path.join(game, 'music.bin.part'), 'wb') as f:
        f.write(bytes(SECTOR))
        for num, _, path, a, b in audio:
            cue += ['  TRACK %02d AUDIO' % num, '    INDEX 01 ' + msf(at)]
            with open(path, 'rb') as src:
                src.seek(a * SECTOR)
                left = (b - a) * SECTOR
                while left:
                    chunk = src.read(min(left, 1 << 20))
                    if not chunk:
                        sys.exit('unpack: %s ends inside track %d' % (path, num))
                    f.write(chunk)
                    left -= len(chunk)
            at += b - a
    os.replace(os.path.join(game, 'music.bin.part'), os.path.join(game, 'music.bin'))
    put(os.path.join(game, 'music.cue'), ('\n'.join(cue) + '\n').encode())
    return len(audio)


def main():
    src, game = sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else 'game'
    ts = []
    if os.path.isdir(src):
        names = [os.path.relpath(os.path.join(d, n), src).replace('\\', '/') for d, _, ns in os.walk(src) for n in ns]
        read = {n.upper(): (lambda n=n: open(os.path.join(src, n), 'rb').read()) for n in names}
    else:
        if src.lower().endswith('.cue'):
            ts = tracks(src)
            if not ts or not ts[0][1].startswith('MODE'):
                sys.exit('unpack: %s has no data track' % src)
            r = Reader(ts[0][2]) if ts[0][1].endswith('/2048') else BinReader(ts[0][2], ts[0][1])
        else:
            r = Reader(src)
        read = {p.upper(): (lambda o=o, s=s: r.read(o, s)) for p, o, s in walk(r)}
    if 'CAPWIN.EXE' not in read or 'CAPPLUS.EXE' not in read:
        sys.exit('unpack: %s is not the Capitalism Plus CD (no CAPWIN.EXE and CAPPLUS.EXE at its top)' % src)
    n = 0
    os.makedirs(game, exist_ok=True)
    for p in sorted(read):
        parts = p.split('/')
        if p in FILES or parts[0] in DIRS and '..' not in parts and ':' not in p and '\\' not in p:
            put(os.path.join(game, *parts), read[p]())
            n += 1
    print('%d files copied to %s' % (n, game))
    n = music(ts, game)
    print('%d music tracks in music.bin' % n if n else
          'No CUE with audio tracks given: the game will have no music unless the CD is in a drive')


if __name__ == '__main__':
    main()
