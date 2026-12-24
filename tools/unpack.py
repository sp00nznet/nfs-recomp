#!/usr/bin/env python3
"""Lay your The Need for Speed CD (DOS, 1995) out for the lift and the host.

    py -3 tools/unpack.py "The Need for Speed.cue" [game]

`game/cd` gets the disc's files: TNFS.EXE to lift, and the host's drive D:.
Takes the CUE of a raw image, an ISO, or a folder or drive with the files. The
disc has one track, all data: its music is files, so nothing is lost with an ISO.
"""
import os
import re
import shutil
import sys

_PC = os.environ.get('PCRECOMP') or os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'pcrecomp')
sys.path.insert(0, os.path.join(_PC, 'tools', 'assets'))
from iso_peek import Reader, walk                           # noqa: E402


class BinReader:
    """iso_peek's Reader on a raw image: 2352-byte sectors (mode 1, or mode 2 form 1) holding 2048 of data."""

    def __init__(self, path, mode):
        self.fh, self.head = open(path, 'rb'), 24 if 'MODE2' in mode else 16

    def read(self, off, size):
        first, last = off // 2048, (off + size + 2047) // 2048
        self.fh.seek(first * 2352)
        raw = self.fh.read((last - first) * 2352)
        data = b''.join(raw[i + self.head:i + self.head + 2048] for i in range(0, len(raw), 2352))
        return data[off - first * 2048:][:size]


def main():
    src, game = sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else 'game'
    if os.path.isdir(src):
        files = {os.path.relpath(os.path.join(d, n), src).replace('\\', '/').upper(): os.path.join(d, n)
                 for d, _, ns in os.walk(src) for n in ns}

        def copy(p, to):
            shutil.copyfile(files[p], to)
    else:
        if src.lower().endswith('.cue'):
            cue = open(src, encoding='utf-8', errors='replace').read()
            image, mode = re.search(r'FILE\s+"([^"]+)"', cue), re.search(r'TRACK\s+0?1\s+(\S+)', cue)
            if not image or not mode:
                sys.exit('unpack: %s names no image with a data track' % src)
            path = os.path.join(os.path.dirname(src), os.path.basename(image[1]))
            r = Reader(path) if '/2048' in mode[1] else BinReader(path, mode[1])
        else:
            r = Reader(src)
        files = {p.upper(): (o, s) for p, o, s in walk(r)}

        def copy(p, to):
            off, size = files[p]
            with open(to, 'wb') as f:
                for k in range(0, size, 1 << 24):
                    f.write(r.read(off + k, min(1 << 24, size - k)))
    if 'TNFS.EXE' not in files or not any(p.startswith('SIMDATA/TRACKFAM/') for p in files):
        sys.exit('unpack: %s is not The Need for Speed CD for DOS (no TNFS.EXE and SIMDATA)' % src)
    for p in sorted(files):
        parts = p.split('/')
        if '..' in parts or ':' in p or '\\' in p:
            continue
        to = os.path.join(game, 'cd', *parts)
        os.makedirs(os.path.dirname(to), exist_ok=True)
        copy(p, to)
    print('%d files in %s' % (len(files), os.path.join(game, 'cd')))


if __name__ == '__main__':
    main()
