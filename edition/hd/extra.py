"""Makes extra.hd: textures that pack.py left out for no good reason: the PC has them without compression, or in
another shape. usage: extra.py <out> [folder for pictures to compare]     (after pack.py)
Same layout as textures.hd; format 4 is R8G8B8A8."""
import glob, io, json, os, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE, os.path.dirname(HERE)]
import numpy as np
from PIL import Image
import ipk, layout, paths
from pack import fnv, pc_index, PC

def pixels(x):
    H, W = struct.unpack_from('<II', x, 12)
    if x[84:88] == b'\0\0\0\0':
        assert struct.unpack_from('<I', x, 88)[0] == 32
        m = struct.unpack_from('<IIII', x, 92); a = np.frombuffer(x[128:128 + W * H * 4], '<u4').reshape(H, W)
        ch = [(a >> (k and (k & -k).bit_length() - 1)) & 255 if k else np.full_like(a, 255) for k in m]
        return np.dstack(ch).astype(np.uint8)
    return np.array(Image.open(io.BytesIO(x[:128] + x[128:])).convert('RGBA'))

def levels(a, least):
    """The mipmaps, colours weighed by alpha; what cannot be seen gets the colour next to it instead of black."""
    c = a[..., :3].astype(float) * a[..., 3:] ; al = a[..., 3:].astype(float); all = [(c, al)]
    while min(c.shape[:2]) > 1:
        H, W = c.shape[:2]
        c, al = (q.reshape(H // 2, 2, W // 2, 2, -1).mean((1, 3)) for q in (c, al)); all.append((c, al))
    fill = None; out = []
    for c, al in all[::-1]:
        own = np.divide(c, al, out=np.zeros_like(c), where=al > 0)
        if fill is not None:
            up = fill.repeat(2, 0).repeat(2, 1); own = np.where(al > 0, own, up)
        fill = own; out.append(np.dstack([own, al]).round().clip(0, 255).astype(np.uint8))
    out = out[::-1]; return [m for k, m in enumerate(out) if k < 8 and (k == 0 or min(m.shape[:2]) >= least)]

def small(a, w, h): return np.asarray(Image.fromarray(a).resize((w, h), Image.BOX)).astype(float)

def main(out, show):
    skipped = {n for n, why in json.load(open(os.path.join(paths.WORK, 'pack.json')))['skipped'] if why != 'one colour' and why != 'not on the PC'}
    low = {n.lower(): n for n in pc_index()}; items = []; seen = set()
    for path in sorted(glob.glob(paths.wii('*'))):
        for n, e in ipk.index(path)[0].items():
            if n not in skipped or 'tools/' in n: continue
            d = ipk.read(path, e); h, w = struct.unpack_from('>II', d, 12); s = w * h // 2
            if w < 16 or h < 16: continue
            two = b'CMPA' in (d[84:88], d[84:88][::-1]); half = (len(d) - 128) // (2 if two else 1)
            parts = [d[128:128 + s], d[128 + half:128 + half + s] if two else b'']
            hs = tuple(fnv(p) if p and p != p[:8] * (len(p) // 8) else 0 for p in parts)
            if not any(hs) or hs in seen: continue
            x = ipk.read(PC, pc_index()[low[n.lower().replace('/wii/', '/pc/')]]); raw = x[84:88] == b'\0\0\0\0'
            H, W = struct.unpack_from('<II', x, 12)
            if not raw and W <= w: continue            # no finer, and compressed as well
            if W & (W - 1) or H & (H - 1): continue
            a = pixels(x); m = small(a, w // 4, h // 4); lum = (m[..., 0] * 2 + m[..., 1] * 5 + m[..., 2]) / 8
            al = np.array(layout.wii(parts[1], w, h)) if two else None
            c = layout.corr(layout.wii(parts[0], w, h), lum.ravel().tolist(), al.tolist() if two else None) if hs[0] else (1, 0)
            b = layout.corr(al.tolist(), m[..., 3].ravel().tolist()) if two and hs[1] else (1, 0)
            good = all(r[0] > .87 or r[1] < 5 for r in (c, b)); name = n.split('/')[-1][:-8]
            print('%-4s %dx%d -> %dx%d %s colour %.3f %.1f alpha %.3f %.1f %s' % ('ok' if good else 'NO', w, h, W, H, 'raw' if raw else x[84:88].decode(), *c, *b, name))
            if show:
                v = np.array(layout.wii(parts[0], w, h)).reshape(h // 4, w // 4); q = [v, lum] + ([al.reshape(h // 4, w // 4), m[..., 3]] if two else [])
                Image.fromarray(np.hstack(q).clip(0, 255).astype(np.uint8)).resize((w // 4 * len(q) * 2, h // 2)).save('%s/%s_%s.png' % (show, 'ok' if good else 'no', name))
            if not good: continue
            seen.add(hs)
            if raw:
                m = levels(a, 32); assert (m[0][a[..., 3] > 0] == a[a[..., 3] > 0]).all(); data, k = b''.join(i.tobytes() for i in m), len(m)
                items.append((hs, w, h, W, H, 4 | (0 if two else 8), k, data))
            else:
                mips = max(1, struct.unpack_from('<I', x, 28)[0]); f = {b'DXT1': 1, b'DXT3': 2, b'DXT5': 3}[x[84:88]]; p, k = 128, 0
                while k < min(8, mips) and (k == 0 or min(W, H) >> k >= 32): p += (W >> k) // 4 * ((H >> k) // 4) * (8 if f == 1 else 16); k += 1
                assert p <= len(x); items.append((hs, w, h, W, H, f | (0 if two else 8), k, x[128:p]))
    pos = (8 + 32 * len(items) + 63) & ~63
    with open(out + '.part', 'wb') as f:
        f.write(b'RHD1' + struct.pack('>I', len(items))); at = pos
        for hs, w, h, W, H, fmt, k, data in items: f.write(struct.pack('>IIHHHHHHIII', *hs, w, h, W, H, fmt, k, at, len(data), 0)); at = (at + len(data) + 63) & ~63
        for i in items: f.write(b'\0' * (-f.tell() % 64)); f.write(i[7])
    os.replace(out + '.part', out); print(len(items), 'textures, %.1f MB' % (os.path.getsize(out) / 2**20))
if __name__ == '__main__': main(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None)
