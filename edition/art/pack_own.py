"""Makes own.hd (same layout as textures.hd, hd/pack.py) from our drawings. usage: pack_own.py <png folder> <out>"""
import os, struct, subprocess, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')); sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'hd')); import ipk, paths
FF = paths.FFMPEG
SRC, OUT = sys.argv[1:3]
def fnv(b):
    h = 2166136261
    for w in struct.unpack('>%dI' % (len(b) // 4), b): h = (h ^ w) * 16777619 & 0xffffffff
    return h or 1
def rgba(f, w, h):
    return subprocess.run([FF, '-v', 'error', '-i', f, '-vf', 'format=rgba,premultiply=inplace=1,scale=%d:%d:flags=area,unpremultiply=inplace=1' % (w, h), '-f', 'rawvideo', '-pix_fmt', 'rgba', '-'], capture_output=True, check=True).stdout
def c565(c): return (int(c[0]) * 31 + 127) // 255 << 11 | (int(c[1]) * 63 + 127) // 255 << 5 | (int(c[2]) * 31 + 127) // 255
def rgb(v): return ((v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31)
memo = {}
def block(b):
    if b in memo: return memo[b]
    px = [b[i:i + 4] for i in range(0, 64, 4)]; al = [p[3] for p in px]; a0, a1 = max(al), min(al); bits = 0
    if a0 > a1:
        for k, a in enumerate(al):
            n = ((a0 - a) * 14 + (a0 - a1)) // (2 * (a0 - a1)); bits |= (0 if n == 0 else 1 if n == 7 else n + 1) << 3 * k
    seen = [p for p in px if p[3] > 24] or [b'\xff\xff\xff\0']
    lum = lambda p: p[0] * 3 + p[1] * 6 + p[2]
    hi, lo = max(seen, key=lum), min(seen, key=lum); u, v = c565(hi), c565(lo)
    if u < v: u, v = v, u
    P = [rgb(u), rgb(v)]; P += [tuple((2 * x + y) // 3 for x, y in zip(*P[:2])), tuple((x + 2 * y) // 3 for x, y in zip(*P[:2]))]
    ix = 0
    if u != v:
        for k, p in enumerate(px):
            if p[3] <= 24: continue  # not visible: the brightest, as the white rim
            ix |= min(range(4), key=lambda q: sum((p[c] - P[q][c]) ** 2 for c in (0, 1, 2))) << 2 * k
    r = memo[b] = bytes((a0, a1)) + bits.to_bytes(6, 'little') + struct.pack('<HHI', u, v, ix)
    return r
def dxt5(d, w, h):
    return b''.join(block(b''.join(d[((y + j) * w + x) * 4:((y + j) * w + x + 4) * 4] for j in range(4))) for y in range(0, h, 4) for x in range(0, w, 4))
items = []
for name, ar in (('wii_pad_buttons', 'bootsequence'), ('icon_nunchuk', 'menus'), ('icon_classic', 'menus'), ('icon_sideway', 'menus')):
    path = paths.wii(ar); ix = ipk.index(path)[0]; d = ipk.read(path, ix[[k for k in ix if k.endswith(name + '.tga.ckd')][0]])
    h, w = struct.unpack_from('>II', d, 12); half = (len(d) - 128) // 2; size = w * h // 2
    W, H = struct.unpack('>II', open('%s/%s.png' % (SRC, name), 'rb').read(24)[16:]); assert W * h == w * H
    data, n = b'', 0
    while min(W, H) >> n >= 32: data += dxt5(rgba('%s/%s.png' % (SRC, name), W >> n, H >> n), W >> n, H >> n); n += 1
    items.append((fnv(d[128:128 + size]), fnv(d[128 + half:128 + half + size]), w, h, W, H, 3, n, data)); print(name, w, h, '->', W, H, n, 'levels', len(data), '%08x %08x' % items[-1][:2])
# the GamePad, drawn instead of the Pro Controller's picture (gx_render.c)
p = '%s/icon_gamepad.png' % SRC; W, H = struct.unpack('>II', open(p, 'rb').read(24)[16:]); assert (W, H) == (1024, 1024)
data = b''.join(dxt5(rgba(p, W >> n, H >> n), W >> n, H >> n) for n in range(6))
items.append((0x57495550, 0, 0, 0, W, H, 3, 6, data)); print('icon_gamepad', W, H)
# the banner under the logo: no texture of the game's, the port draws it itself (gx_banner.h)
p = '%s/banner.png' % SRC; W, H = struct.unpack('>II', open(p, 'rb').read(24)[16:]); assert (W, H) == (1024, 256)
data = b''.join(dxt5(rgba(p, W >> n, H >> n), W >> n, H >> n) for n in range(4))
items.append((0x57494955, 0, 0, 0, W, H, 3, 4, data)); print('banner', W, H)
pos = (8 + 32 * len(items) + 63) & ~63; o = b'RHD1' + struct.pack('>I', len(items)); body = b''
for i in items: o += struct.pack('>IIHHHHHHIII', *i[:8], pos + len(body), len(i[8]), 0); body += i[8] + b'\0' * (-len(i[8]) % 64)
open(OUT, 'wb').write(o + b'\0' * (pos - len(o)) + body); print(OUT, os.path.getsize(OUT))
