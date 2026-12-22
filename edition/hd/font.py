"""The PC's font in the Wii font's layout: its letters are at other places and of another size, so the PC texture
can't be used as it is. Every letter is drawn where the Wii has it, in 1024x1024; one that the PC doesn't have or
that looks different (Wii buttons) is the Wii's own."""
import os, re, struct, sys
sys.path.insert(0, os.path.dirname(__file__))
S = 1024
def table(d):
    c = {}
    for l in d.decode('latin1').splitlines():
        if l.startswith('char '):
            v = {a: int(b) for a, b in re.findall(r'(\w+)=(-?\d+)', l)}; c[v['id']] = v
    return c
def _g(c): return (c >> 5 & 63) * 255 / 63
def wii_alpha(d, w, h):
    o = [0] * (w * h); p = 0
    for ty in range(0, h, 8):
        for tx in range(0, w, 8):
            for by, bx in ((0, 0), (0, 4), (4, 0), (4, 4)):
                a, b, i = struct.unpack_from('>HHI', d, p); p += 8; x, y = _g(a), _g(b)
                q = [x, y, (2 * x + y) / 3, (x + 2 * y) / 3] if a > b else [x, y, (x + y) / 2, 0]
                for k in range(16): o[(ty + by + k // 4) * w + tx + bx + k % 4] = q[i >> (30 - 2 * k) & 3]
    return o
def pc_alpha(x):
    H, W = struct.unpack_from('<II', x, 12); assert x[84:88] == b'DXT3' and W == H == S
    o = [0] * (W * H); p = 128
    for y in range(0, H, 4):
        for tx in range(0, W, 4):
            v, = struct.unpack_from('<Q', x, p); p += 16
            for k in range(16): o[(y + k // 4) * W + tx + k % 4] = (v >> 4 * k & 15) * 17
    return o
def sample(I, W, x, y, x0, y0, x1, y1):  # texel units, kept inside one letter's box
    x = min(max(x - .5, x0), x1 - 1); y = min(max(y - .5, y0), y1 - 1); i, j = int(x), int(y); f, g = x - i, y - j
    i1, j1 = min(i + 1, x1 - 1), min(j + 1, y1 - 1)
    return (I[j * W + i] * (1 - f) + I[j * W + i1] * f) * (1 - g) + (I[j1 * W + i] * (1 - f) + I[j1 * W + i1] * f) * g
def corr(a, b):
    n = len(a); A, B = sum(a) / n, sum(b) / n
    s = sum((x - A) * (y - B) for x, y in zip(a, b)); p = sum((x - A) ** 2 for x in a); q = sum((y - B) ** 2 for y in b)
    return s / (p * q) ** .5 if p > 1 and q > 1 else 0
def dxt5(o, W):
    out = bytearray(); white = struct.pack('<HHI', 0xffff, 0xffff, 0)
    for y in range(0, W, 4):
        for x in range(0, W, 4):
            v = [int(o[(y + j) * W + x + i] + .5) for j in range(4) for i in range(4)]; a, b = max(v), min(v)
            bits = 0
            if a > b:
                for k, c in enumerate(v):
                    n = round((a - c) * 7 / (a - b)); bits |= (0 if n == 0 else 1 if n == 7 else n + 1) << 3 * k
            out += bytes((a, b)) + bits.to_bytes(6, 'little') + white
    return bytes(out)
def make(wii, w, h, pc, ft_w, ft_p):
    assert w == h == S // 2
    A, P, tw, tp = wii_alpha(wii, w, h), pc_alpha(pc), table(ft_w), table(ft_p)
    o = [A[(y >> 1) * w + (x >> 1)] for y in range(S) for x in range(S)]
    own = []; used = 0
    for i, c in sorted(tw.items()):
        x0, y0, cw, ch = c['x'], c['y'], c['width'], c['height']
        if cw < 6 or ch < 6: continue
        def draw(I, W, bx, by, bw, bh, pad):  # inside the padding, the one letter fits on the other
            fx, fy = (bw - 2 * pad) / (cw - 4), (bh - 2 * pad) / (ch - 4)
            return [sample(I, W, bx + pad + (x + .5 - 2) * fx, by + pad + (y + .5 - 2) * fy, int(bx), int(by), -int(-(bx + bw) // 1), -int(-(by + bh) // 1)) for y in range(ch) for x in range(cw)]
        old = draw(A, w, x0 / 2, y0 / 2, cw / 2, ch / 2, 1)
        q = tp.get(i); new = draw(P, S, q['x'], q['y'], q['width'], q['height'], 2) if q and q['width'] > 5 else None
        r = corr(old, new) if new else 0
        if r < .93: own.append((i, round(r, 2))); new = old
        else: used += 1
        for y in range(ch): o[(y0 + y) * S + x0:(y0 + y) * S + x0 + cw] = new[y * cw:(y + 1) * cw]
    print('font:', used, 'letters from the PC,', len(own), 'the Wii\'s own', own)
    head = bytearray(pc[:128]); head[84:88] = b'DXT5'; data = b''; W = S; n = 0; full = o
    while W >= 32:
        data += dxt5(o, W); n += 1; W //= 2
        o = [(o[2 * y * 2 * W + 2 * x] + o[2 * y * 2 * W + 2 * x + 1] + o[(2 * y + 1) * 2 * W + 2 * x] + o[(2 * y + 1) * 2 * W + 2 * x + 1]) / 4 for y in range(W) for x in range(W)]
    struct.pack_into('<I', head, 28, n)
    return bytes(head) + data, full, A
