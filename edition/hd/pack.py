"""Makes textures.hd: the PC version's textures for the Wii textures of some archives.

usage: pack.py <out> all | <archive> ...      (run by build_edition.py)
Each one is found by a hash of the Wii texture's pixels (colour half and alpha half are two textures on the
Wii). Layout, big-endian: 'RHD1', count, then per texture 32 bytes (gx_hd.h), then the DXT data with mipmaps.
"""
import glob, json, os, struct, sys
from concurrent.futures import ProcessPoolExecutor
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE, os.path.dirname(HERE)]
import ipk, font, layout, paths
PC = paths.BUNDLE

def fnv(b):
    h = 2166136261
    for w in struct.unpack('>%dI' % (len(b) // 4), b):
        h = (h ^ w) * 16777619 & 0xffffffff
    return h or 1

pc = None
def pc_index():
    global pc
    if pc is None: pc = ipk.index(PC)[0]
    return pc

def pc_data(n, m, path):
    """The PC's texture; the font's letters are at other places there (hd/font.py)."""
    x = ipk.read(PC, pc_index()[m])
    if n.rsplit('/', 1)[-1] == 'font02_0.tga.ckd':
        ix = ipk.index(path)[0]; t = 'misc/fonts/font02.fnt'
        d = ipk.read(path, ix[n]); h, w = struct.unpack_from('>II', d, 12); half = (len(d) - 128) // 2
        x = font.make(d[128 + half:128 + half + w * h // 2], w, h, x, ipk.read(path, ix[t]), ipk.read(PC, pc_index()[t]))[0]
    return x

def look(job):
    """(name, None, reason) or (name, (hashes, w, h, W, H, format, mipmaps, bytes), check)"""
    n, m, path, e = job
    d = ipk.read(path, e)
    h, w = struct.unpack_from('>II', d, 12)
    kind = d[84:88]
    size = w * h // 2
    if d[:4] != b' SDD' or kind not in (b'CMPA', b'DXT1') and kind[::-1] not in (b'CMPA', b'DXT1') or w < 16 or h < 16:
        return n, None, '%dx%d %r' % (w, h, kind)
    two = b'CMPA' in (kind, kind[::-1])
    half = (len(d) - 128) // (2 if two else 1)
    parts = [d[128:128 + size], d[128 + half:128 + half + size] if two else b'']
    # one block repeated: the same in many textures, and nothing to sharpen
    hashes = [fnv(p) if p and p != p[:8] * (len(p) // 8) else 0 for p in parts]
    if not any(hashes): return n, None, 'one colour'
    x = pc_data(n, m, path)
    r = layout.same(parts, w, h, x)  # the same picture at the same places? (hd/layout.py)
    if not r or min(r[0][0], r[1][0]) < .9 and max(r[0][1], r[1][1]) > 5: return n, None, 'other layout %r' % (r,)
    H, W = struct.unpack_from('<II', x, 12)
    mips, = struct.unpack_from('<I', x, 28)
    fmt = {b'DXT1': 1, b'DXT3': 2, b'DXT5': 3}.get(x[84:88])
    if not fmt or W * h != w * H or W <= w or W & (W - 1) or H & (H - 1): return n, None, 'PC %dx%d %r' % (W, H, x[84:88])
    p, k = 128, 0
    while k < max(1, mips) and (k == 0 or min(W, H) >> k >= 32):
        p += (W >> k) // 4 * ((H >> k) // 4) * (8 if fmt == 1 else 16); k += 1
    if p > len(x): return n, None, 'PC file too short'
    return n, (hashes, w, h, W, H, fmt | (0 if two else 8), k, p - 128), r

if __name__ == '__main__':
    out, names = sys.argv[1], sys.argv[2:]
    if names == ['all']: names = [os.path.basename(p)[:-8] for p in sorted(glob.glob(paths.wii('*')))]
    low = {n.lower(): n for n in pc_index()}
    jobs, known, skipped = [], set(), []
    for b in names:
        path = paths.wii(b)
        for n, e in ipk.index(path)[0].items():
            if not n.lower().endswith(('.png.ckd', '.tga.ckd')) or (n, e[1]) in known: continue
            known.add((n, e[1]))
            m = low.get(n.lower().replace('/wii/', '/pc/'))
            if m: jobs.append((n, m, path, e))
            else: skipped.append((n, 'not on the PC'))
    with ProcessPoolExecutor(max(1, min(8, (os.cpu_count() or 4) - 2))) as pool: found = list(pool.map(look, jobs, chunksize=4))
    seen, items = {}, []
    for job, (n, i, why) in zip(jobs, found):
        if not i: skipped.append((n, why)); continue
        if tuple(i[0]) in seen: continue
        seen[tuple(i[0])] = n
        items.append((i, job, why))
    pos = (8 + 32 * len(items) + 63) & ~63
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out + '.part', 'wb') as f:
        f.write(b'RHD1' + struct.pack('>I', len(items)))
        for (hs, w, h, W, H, fmt, mi, size), _, _ in items:
            f.write(struct.pack('>IIHHHHHHIII', *hs, w, h, W, H, fmt, mi, pos, size, 0))
            pos = (pos + size + 63) & ~63
        for i, (n, m, path, e), _ in items:
            f.write(b'\0' * (-f.tell() % 64)); f.write(pc_data(n, m, path)[128:128 + i[7]])
    os.replace(out + '.part', out)
    json.dump({'items': [(i, j[0], j[2], r) for i, j, r in items], 'skipped': skipped}, open(os.path.join(paths.WORK, 'pack.json'), 'w'))
    print(len(items), 'textures, %.1f MB' % (os.path.getsize(out) / 2**20), '| left out', len(skipped))
