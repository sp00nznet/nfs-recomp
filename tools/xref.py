#!/usr/bin/env python3
"""Who refers to an address or a string: xref.py tnfs ADDR|"text"  (fixups, and call/jmp rel32)."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import run_lift
rel = run_lift.PROGS[sys.argv[1]][0]
le = run_lift.LEImage(open(os.path.join(os.path.dirname(run_lift.__file__), 'game', rel), 'rb').read())
img, base, objs, relocs = le.build(run_lift.LOAD_BASE)
img = bytes(img)
for what in sys.argv[2:]:
    try:
        targets = [int(what, 16)]
    except ValueError:
        targets, p = [], img.find(what.encode())
        while p >= 0:
            targets.append(base + img.rfind(b'\0', 0, p) + 1)      # the whole string's start
            p = img.find(what.encode(), p + 1)
    for t in targets:
        hits = ['%X' % r['at'] for r in relocs if r['target'] == t]
        for p in range(0, 0xb07cf - 5):
            if img[p] in (0xE8, 0xE9) and base + p + 5 + int.from_bytes(img[p + 1:p + 5], 'little', signed=True) == t:
                hits.append('%s %X' % ('call' if img[p] == 0xE8 else 'jmp', base + p))
        print('%X: %s' % (t, ', '.join(hits)))
