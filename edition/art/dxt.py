"""Packs a picture (RGBA) as DXT5. What cannot be seen gets the colour of what is next to it: it used to be white, and wherever a picture is shown smaller or
larger than it is, a little of that came through as a thin white line along dark edges."""
import struct
import numpy as np
SEEN = 24
def fill(d, w, h, far=12): # RGBA bytes -> the same with the colour of the nearest visible pixel in the invisible ones; further than far: black
    a = np.frombuffer(d, np.uint8).reshape(h, w, 4).copy(); c = a[..., :3].astype(np.int32); known = a[..., 3] > SEEN; c[~known] = 0
    for _ in range(far):
        s = np.zeros_like(c); n = np.zeros((h, w), np.int32)
        for to, of in ((np.s_[1:, :], np.s_[:-1, :]), (np.s_[:-1, :], np.s_[1:, :]), (np.s_[:, 1:], np.s_[:, :-1]), (np.s_[:, :-1], np.s_[:, 1:])):
            s[to] += c[of] * known[of][..., None]; n[to] += known[of]
        new = ~known & (n > 0)
        if not new.any(): break
        c[new] = s[new] // n[new][:, None]; known |= new
    a[..., :3] = c
    return a
def c565(c): return (int(c[0]) * 31 + 127) // 255 << 11 | (int(c[1]) * 63 + 127) // 255 << 5 | (int(c[2]) * 31 + 127) // 255
def rgb(v): return ((v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31)
def lum(p): return p[0] * 3 + p[1] * 6 + p[2]
memo = {}
def block(b):
    if b in memo: return memo[b]
    px = [b[i:i + 4] for i in range(0, 64, 4)]; al = [p[3] for p in px]; a0, a1 = max(al), min(al); bits = 0
    if a0 > a1:
        for k, a in enumerate(al):
            n = ((a0 - a) * 14 + (a0 - a1)) // (2 * (a0 - a1)); bits |= (0 if n == 0 else 1 if n == 7 else n + 1) << 3 * k
    seen = [p for p in px if p[3] > SEEN] or px
    hi, lo = max(seen, key=lum), min(seen, key=lum); u, v = c565(hi), c565(lo)
    if u < v: u, v = v, u
    P = [rgb(u), rgb(v)]; P += [tuple((2 * x + y) // 3 for x, y in zip(*P[:2])), tuple((x + 2 * y) // 3 for x, y in zip(*P[:2]))]
    ix = 0
    if u != v:
        for k, p in enumerate(px): ix |= min(range(4), key=lambda q: sum((p[c] - P[q][c]) ** 2 for c in (0, 1, 2))) << 2 * k
    r = memo[b] = bytes((a0, a1)) + bits.to_bytes(6, 'little') + struct.pack('<HHI', u, v, ix)
    return r
def blocks(a): # h x w x 4 -> one row of 64 bytes for each block
    h, w = a.shape[:2]; return a.reshape(h // 4, 4, w // 4, 4, 4).transpose(0, 2, 1, 3, 4).reshape(-1, 64)
def dxt5(d, w, h): return b''.join(block(b.tobytes()) for b in blocks(fill(d, w, h)))
