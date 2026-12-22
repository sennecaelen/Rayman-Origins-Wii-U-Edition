"""Finds (and patches) the game's reads of Wii low memory (0x8000xxxx) that prep/patch_asm.py's short look-ahead misses:
the compiler keeps 0x80000000 in a saved register and reads the bus clock (0x800000F8) through it much later.

A `lis rX, 0x8000` is patched when, in its function, nothing else writes rX before the function's end and every use of rX is a
load from 0xF8(rX). Everything else that goes through such a register is returned, for a person to look at."""
import re
INS = re.compile(r'^(/\*[^*]*\*/\s*)(\S+)\s*(.*?)\s*$')
MEM = re.compile(r'(-?(?:0x)?[0-9a-f]+)\((r\d+)\)', re.I)
STORES = ('st', 'psq_st', 'cmp', 'mt', 'dcb', 'icb', 'tw', 'b', 'cr')

def functions(lines):
    start = None
    for i, l in enumerate(lines):
        if l.startswith('.fn '): start = i
        elif l.startswith('.endfn') and start is not None: yield start, i; start = None

def patch(text):
    L = text.split('\n'); fixed, left = [], []
    for a, b in functions(L):
        name = L[a].split()[1].rstrip(',')
        code = [(i, *m.groups()) for i in range(a, b) if (m := INS.match(L[i]))]
        for k, (i, pre, op, args) in enumerate(code):
            if op != 'lis' or not re.fullmatch(r'r\d+, 0x8000', args): continue
            rx = args.split(',')[0]; loads, other, writes = [], [], 0
            for j, p2, o2, a2 in code[k + 1:]:
                if not re.search(r'\b' + rx + r'\b', a2): continue
                ops = [t.strip() for t in a2.split(',')]
                m = MEM.search(a2)
                if m and m.group(2) == rx:
                    (loads if o2 == 'lwz' and int(m.group(1), 0) == 0xF8 else other).append((j, o2, a2))
                    if ops[0] == rx and not o2.startswith('st'): break
                    continue
                if ops[0] == rx and not o2.startswith(STORES):
                    if rx in ops[1:]: other.append((j, o2, a2))
                    writes += 1; break
                other.append((j, o2, a2))
            if not loads: 
                mem = [x for x in other if MEM.search(x[2])]
                if mem: left.append((name, i + 1, args, mem[:3]))
                continue
            if other: left.append((name, i + 1, args, other[:4], 'loads', len(loads))); continue
            L[i] = f'{pre}lis {rx}, wii_OSBusClock@ha  # wiiu: was lis {rx}, 0x8000 (lowmem.py)'
            for j, o2, a2 in loads:
                pj = INS.match(L[j]).group(1); rd = a2.split(',')[0]
                L[j] = f'{pj}lwz {rd}, wii_OSBusClock@l({rx})  # wiiu: was 0xf8 (lowmem.py)'
            fixed.append((name, rx, len(loads), 'rewritten later' if writes else ''))
    return '\n'.join(L), fixed, left
