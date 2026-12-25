#!/usr/bin/env python3
"""The Need for Speed (DOS, Electronic Arts 1995) lift driver.

TNFS.EXE is one Watcom C/C++ 32-bit program for DOS/4GW. pcrecomp's LE front
end (tools/le/le_parse.py) lays the objects out at LOAD_BASE with every fixup
applied; disasm32 finds the functions, lift32 lifts them with dos=True (int,
port I/O, cli/sti and segment loads call the DOS host, runtime/dos32), and
generate.py writes the chunks. The driver is Jagged Alliance's.

Output goes to src/recomp/gen/tnfs/, which is gitignored: it is derived from
the game binary and never distributed.

    py -3 run_lift.py [--game game]
"""
import argparse
import bisect
import hashlib
import json
import os
import struct
import subprocess
import sys
import time

_HERE = os.path.dirname(os.path.abspath(__file__))
_PC = os.path.join(os.environ.get('PCRECOMP') or os.path.join(_HERE, '..', 'pcrecomp'), 'tools')
sys.path.insert(0, os.path.join(_PC, 'lift'))
sys.path.insert(0, os.path.join(_PC, 'le'))

from capstone import Cs, CS_ARCH_X86, CS_MODE_32            # noqa: E402
from capstone.x86 import X86_OP_MEM                          # noqa: E402
from generate import (LinearInstruction,                     # noqa: E402
                      linear_disassemble_function, lift_function_linear, write_chunk)
from le_parse import LEImage, code_pointers, to_pe          # noqa: E402
from lift32 import Lifter                                   # noqa: E402
from recover import recover_functions                       # noqa: E402

# Where the LE objects go in guest memory: above conventional memory and the
# VGA window, as in Theme Park.
LOAD_BASE = 0x400000

# The program this lift knows, byte for byte: the TNFS.EXE of the 1995 CD
# (USA; English, French, German, Spanish), which its installer copies as is.
PROGS = {
    'tnfs': ('cd/TNFS.EXE', '97be08e32b0092161cda730dbaeef95653b42d6c'),
}

# Entries nothing static points at, found by the host's ICALL/ITAIL reports.
FORCED = {}

# Functions the host takes over (src/runtime): address -> C name. The host's
# function gets the lifted one, to call or not.
OVERRIDES = {'tnfs': {0x483ED8: 'nfs_start',         # the program's entry
                      0x409408: 'nfs_menu_key',      # which key is down, for the menus
                      0x47ECF8: 'nfs_page_mouse',    # the mouse, for the menus
                      0x44ED8B: 'nfs_controls',      # the driver's controls, 30 times a second
                      0x4AB44F: 'nfs_mouse',         # reads the mouse's motion
                      0x45A059: 'nfs_road',          # a race's picture: the road's corners projected,
                      0x45AC11: 'nfs_world',         # the world drawn into the picture,
                      0x48F430: 'nfs_face', 0x48FB90: 'nfs_face', 0x4A6C70: 'nfs_face',   # its faces,
                      0x45C7BB: 'nfs_race_frame'}}   # and all of it


def head_disassemble_function(md, code, cs, start, end, heads):
    """Decode only at disasm32's instruction heads in [start, end): Watcom
    keeps switch tables in the code object, which a linear sweep would decode."""
    lo, hi = bisect.bisect_left(heads, start), bisect.bisect_left(heads, end)
    insns, leaders = [], {start}
    for h in heads[lo:hi]:
        i = next(md.disasm(code[h - cs:h - cs + 16], h, count=1), None)
        if i is None:
            continue
        li = LinearInstruction(i)
        if insns and insns[-1].end_address != h:
            leaders.add(h)
        insns.append(li)
        if li.is_cond_jump or li.is_uncond_jump:
            t = li.get_branch_target()
            if t and start <= t < end:
                leaders.add(t)
            leaders.add(li.end_address)
    return insns, leaders


def patched_operands(md, code, cs, ce, heads):
    """The game's span drawers rewrite their own operands: `mov [0x430AA2], eax` puts a texture step
    where the file has `adc edx, 0x12345678`. Every dword of the code that an instruction writes to
    by its address and that holds that placeholder; the lift reads those operands from memory."""
    sites = set()
    for h in heads:
        i = next(md.disasm(code[h - cs:h - cs + 16], h, count=1), None)
        for o in i.operands[:1] if i is not None else ():
            a = o.mem.disp & 0xFFFFFFFF if o.type == X86_OP_MEM and not o.mem.base and not o.mem.index else 0
            if cs <= a < ce and i.mnemonic == 'mov' and code[a - cs:a - cs + 4] == b'\x78\x56\x34\x12':
                sites.add(a)
    return sites


def close_targets(md, code, cs, ce, fns, heads):
    """Entries for every branch or call target no function covers. disasm32 cuts a function where
    another entry starts, and a jump over the cut (the join after a switch) then has
    nothing to land on. Such an entry runs to the end of the function it lies in."""
    known, headset, work = {a for a, _ in fns}, set(heads), list(fns)
    added = []
    while work:
        new = set()
        for a, e in work:
            insns = head_disassemble_function(md, code, cs, a, e, heads)[0]
            if insns and insns[-1].mnemonic not in ('ret', 'retf', 'iretd', 'jmp'):
                t = insns[-1].end_address                 # runs on past where it was cut
                if t >= e and t not in known and t in headset:
                    new.add(t)
            for i in insns:
                t = i.get_branch_target() if i.mnemonic[0] == 'j' or i.mnemonic == 'call' else None
                if t and cs <= t < ce and t not in known and t in headset and (i.mnemonic == 'call' or not a <= t < e):
                    new.add(t)
        allf = sorted(set(fns) | set(added))
        work = [(t, min([e for a, e in allf if a < t < e] or [min([a for a, _ in allf if a > t] or [ce])])) for t in sorted(new)]
        added += work
        known |= new
    return added


def write_image(path, img, base, entry, stack):
    with open(path, 'w', newline='\n') as f:
        f.write('/* The Need for Speed recomp - AUTO-GENERATED from the game: never distribute */\n'
                '#include <stdint.h>\n'
                'const uint32_t recomp_image_base = 0x%08Xu;\n'
                'const uint32_t recomp_image_size = %du;\n'
                'const uint32_t recomp_image_stack = 0x%08Xu;\n'
                'const uint8_t recomp_image[] = {\n' % (base, len(img), stack))
        for i in range(0, len(img), 32):
            f.write(','.join(str(b) for b in img[i:i + 32]) + ',\n')
        f.write('};\n')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('prog', nargs='?', default='tnfs', choices=sorted(PROGS))
    ap.add_argument('--game', default=os.path.join(_HERE, 'game'))
    ap.add_argument('--split', type=int, default=400)
    args = ap.parse_args()
    rel, want = PROGS[args.prog]
    args.exe = os.path.join(args.game, rel)
    args.catalog = os.path.join(_HERE, 'analysis', args.prog + '_funcs.json')
    args.out = os.path.join(_HERE, 'src', 'recomp', 'gen', args.prog)

    data = open(args.exe, 'rb').read()
    sha = hashlib.sha1(data).hexdigest()
    print('[*] %s: SHA-1 %s' % (os.path.basename(args.exe), sha))
    if sha != want:
        sys.exit('run_lift: this is not the %s this lift knows (%s)' % (rel, want))
    le = LEImage(data)
    img, lo, objs, relocs = le.build(LOAD_BASE)
    entry, stack = le.entry(objs), le.stack(objs)
    code_obj = next(o for o in objs if o['flags'] & 0x4)
    cs, ce = code_obj['addr'], code_obj['addr'] + code_obj['vsize']
    code = bytes(img[cs - lo:ce - lo])
    seeds = code_pointers(objs, relocs, img, lo)
    print('[*] LE: %d objects, %d fixups, code 0x%08X-0x%08X, entry 0x%08X, %d code pointers'
          % (len(objs), len(relocs), cs, ce, entry, len(seeds)))

    os.makedirs(os.path.dirname(args.catalog), exist_ok=True)
    if not os.path.exists(args.catalog):
        print('[*] no catalog yet: running disasm32')
        work = os.path.join(_HERE, 'work')
        os.makedirs(work, exist_ok=True)
        pe_path, seed_path = os.path.join(work, args.prog + '_pe.exe'), os.path.join(work, args.prog + '_seeds.json')
        open(pe_path, 'wb').write(to_pe(img, lo, objs, relocs, entry))
        json.dump(['0x%x' % s for s in seeds], open(seed_path, 'w'))
        subprocess.run([sys.executable, os.path.join(_PC, 'disasm', 'disasm32.py'), pe_path,
                        '--full', '--seed-functions', seed_path, '--output', args.catalog], check=True)
    cat = json.load(open(args.catalog, encoding='utf-8'))
    fns = sorted((f['address'], min(f['end'], ce)) for f in cat['functions'] if cs <= f['address'] < ce)
    heads = sorted({i['address'] for f in cat['functions'] for b in f['blocks'] for i in b['instructions']})
    del cat
    print('[*] disasm32: %d functions, %d instruction heads' % (len(fns), len(heads)))
    starts = {a for a, _ in fns}
    # code_pointers keeps only fixups in tables; Watcom code registers
    # callbacks with `mov [x], offset fn` operands, which it leaves out. Take an
    # operand's target too when it starts right after a ret or padding.
    imms = {r['target'] for r in relocs if r['type'] == 7 and cs <= r['at'] < ce and cs < r['target'] < ce
            and code[r['target'] - cs - 1] in (0xC3, 0x90, 0x00, 0xCB)}
    extra = recover_functions(code, cs, ce, fns, forced=sorted(s for s in set(seeds) | imms | set(FORCED.get(args.prog, ())) if s not in starts))
    md1 = Cs(CS_ARCH_X86, CS_MODE_32)
    interior = set()
    for h in heads:
        i = next(md1.disasm(code[h - cs:h - cs + 16], h, count=1), None)
        if i is not None:
            interior.update(range(h + 1, h + i.size))
    extra = [e for e in extra if e[0] not in interior]
    # disasm32 itself can start a function inside another's instruction
    # (Syndicate's 0x408DC3, the last byte of a jcc): such an entry is dropped,
    # and a function it cut short runs on to where the dropped one ended.
    # (Only instructions that are not themselves an entry count: a dropped
    # entry's first instruction can straddle the real one after it.)
    inside = set()
    for h in heads:
        if h in starts:
            continue
        i = next(md1.disasm(code[h - cs:h - cs + 16], h, count=1), None)
        if i is not None:
            inside.update(range(h + 1, h + i.size))
    bogus = {a: e for a, e in fns if a in inside}
    if bogus:
        print('[*] dropped %d entries inside instructions' % len(bogus))
        fns = [(a, bogus.get(e, e)) for a, e in fns if a not in bogus]
    print('[*] recovered %d more entries' % len(extra))
    fns = sorted(set(fns) | set(extra))
    md = Cs(CS_ARCH_X86, CS_MODE_32)
    md.detail = True
    joins = close_targets(md, code, cs, ce, fns, heads)
    print('[*] %d more entries for branches into the middle of a function' % len(joins))
    fns = sorted(set(fns) | set(joins))
    known = {a for a, _ in fns}

    call_pop = {a for a in known if 0x58 <= code[a - cs] <= 0x5F}
    sites = patched_operands(md, code, cs, ce, heads)
    print('[*] %d operands the program rewrites' % len(sites))
    # The texture steppers carry fractions through adc chains (`adc ebx, ebp` with inc and dec between).
    lifter = Lifter(lifted=known, dos=True, call_pop=call_pop, patch_sites=sites, precise_carry=True, precise_sbb=True)
    os.makedirs(args.out, exist_ok=True)
    for fn in os.listdir(args.out):
        if fn.startswith('recomp_') and fn.endswith('.c'):
            os.remove(os.path.join(args.out, fn))
    entries, chunk, idx, errors, t0 = [], [], 0, 0, time.time()
    seen = set()
    for addr, end in fns:
        if addr in seen:
            continue
        seen.add(addr)
        name = 'sub_%08X' % addr
        try:
            insns, leaders = head_disassemble_function(md, code, cs, addr, end, heads)
            if not insns:
                insns, leaders = linear_disassemble_function(md, code, cs, addr, end)
            body = (lift_function_linear(lifter, name, insns, leaders, addr) if insns
                    else 'void %s(void) { }\n' % name)
            fn = OVERRIDES[args.prog].get(addr)
            if fn:
                body = body.replace('void %s(void)' % name, 'void %s_lifted(void)' % name, 1)
                body += ('\nvoid %s(void (*lifted)(void));\nvoid %s(void) { %s(%s_lifted); }\n' % (fn, name, fn, name))
            chunk.append((body, addr, name))
        except Exception as e:                              # noqa: BLE001 -- counted
            chunk.append(('/* ERROR %s: %s */\nvoid %s(void) {}\n' % (name, e, name), addr, name))
            errors += 1
        entries.append((addr, name))
        if len(chunk) >= args.split:
            write_chunk(args.out, idx, chunk)
            idx += 1
            chunk = []
    if chunk:
        write_chunk(args.out, idx, chunk)
        idx += 1

    with open(os.path.join(args.out, 'recomp_funcs.h'), 'w', newline='\n') as f:
        f.write('/* The Need for Speed recomp - AUTO-GENERATED */\n#pragma once\n#include <stdint.h>\n\n')
        for n in sorted({n for _, n in entries}):
            f.write('void %s(void);\n' % n)
    with open(os.path.join(args.out, 'recomp_dispatch.c'), 'w', newline='\n') as f:
        f.write('/* The Need for Speed recomp - AUTO-GENERATED */\n'
                '#include "recomp_types.h"\n#include "recomp_funcs.h"\n\n'
                'const recomp_dispatch_entry_t recomp_dispatch_table[] = {\n')
        for a, n in sorted(entries):
            f.write('    { 0x%08Xu, %s },\n' % (a, n))
        f.write('};\nconst uint32_t recomp_dispatch_count = %d;\n' % len(entries))
        f.write('const uint32_t recomp_entry_va = 0x%08Xu;\n' % entry)
    write_image(os.path.join(args.out, 'image_data.c'), img, lo, entry, stack)

    lines = sum(sum(1 for _ in open(os.path.join(args.out, fn), encoding='utf-8', errors='replace'))
                for fn in os.listdir(args.out) if fn.startswith('recomp_'))
    print('=' * 60)
    print('  functions %d   errors %d   files %d   lines %s   %.1fs'
          % (len(entries), errors, idx, format(lines, ','), time.time() - t0))
    print('=' * 60)


if __name__ == '__main__':
    main()
