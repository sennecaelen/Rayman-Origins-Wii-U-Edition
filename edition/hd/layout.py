"""Does a PC texture have the same picture in the same places as the Wii's? Compares the mean of every 4x4 block
with the PC mipmap of the Wii's size. same(wii, pc) -> [(correlation, mean difference 0..255) of colour, alpha]."""
import struct, sys, os
sys.path.insert(0, os.path.dirname(__file__))
def _lum(c): return ((c >> 11) * 255 / 31 * 2 + (c >> 5 & 63) * 255 / 63 * 5 + (c & 31) * 255 / 31) / 8
L = [_lum(c) for c in range(65536)]
N = [[sum((b >> 2 * k & 3) == v for k in range(4)) for v in range(4)] for b in range(256)]
def _mean(a, b, idx, four):
    n = [sum(N[i][v] for i in idx) for v in range(4)]
    x, y = L[a], L[b]
    if four or a > b: return (n[0] * x + n[1] * y + n[2] * (2 * x + y) / 3 + n[3] * (x + 2 * y) / 3) / 16
    return (n[0] * x + n[1] * y + n[2] * (x + y) / 2) / 16
def wii(d, w, h):
    W = w // 4; o = [0] * (W * (h // 4)); p = 0
    for ty in range(0, h // 4, 2):
        for tx in range(0, W, 2):
            for y, x in ((0, 0), (0, 1), (1, 0), (1, 1)):
                a, b = struct.unpack_from('>HH', d, p); o[(ty + y) * W + tx + x] = _mean(a, b, d[p + 4:p + 8], 0); p += 8
    return o
def pc(x, w, h):
    H, W = struct.unpack_from('<II', x, 12); f = x[84:88]; s = 8 if f == b'DXT1' else 16; p = 128
    while W > w: p += W // 4 * (H // 4) * s; W //= 2; H //= 2
    n = w // 4 * (h // 4)
    if W != w or H != h or p + n * s > len(x): return None
    col, al = [], []
    for i in range(p, p + n * s, s):
        a, b = struct.unpack_from('<HH', x, i + s - 8); col.append(_mean(a, b, x[i + s - 4:i + s], s == 16))
        if f == b'DXT3': al.append(sum((c & 15) + (c >> 4) for c in x[i:i + 8]) * 17 / 16)
        elif f == b'DXT5':
            a, b = x[i], x[i + 1]; v = int.from_bytes(x[i + 2:i + 8], 'little')
            t = [a, b] + ([(a * (7 - k) + b * k) / 7 for k in range(1, 7)] if a > b else [(a * (5 - k) + b * k) / 5 for k in range(1, 5)] + [0, 255])
            al.append(sum(t[v >> 3 * k & 7] for k in range(16)) / 16)
    return col, al
def corr(a, b, m=None):
    if m: a, b = [v for v, k in zip(a, m) if k > 100], [v for v, k in zip(b, m) if k > 100]
    n = len(a)
    if n < 8: return 1, 0
    A, B = sum(a) / n, sum(b) / n
    s = sum((x - A) * (y - B) for x, y in zip(a, b)); p = sum((x - A) ** 2 for x in a); q = sum((y - B) ** 2 for y in b)
    return (s / (p * q) ** .5 if p > n and q > n else 1), sum(abs(x - y) for x, y in zip(a, b)) / n
def same(parts, w, h, x):
    r = pc(x, w, h)
    if not r: return None
    al = wii(parts[1], w, h) if parts[1] else None
    return corr(wii(parts[0], w, h), r[0], al), corr(al, r[1]) if al and r[1] else (1, 0)
