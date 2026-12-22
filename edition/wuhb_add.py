"""Adds files to the meta folder of a .wuhb (wuhbtool has no option for the boot sound).
usage: python wuhb_add.py <file.wuhb> <name in meta>=<file> ..."""
import struct, sys
NONE = 0xffffffff
def al(v, n): return (v + n - 1) & -n
def phash(parent, name):
    h = parent ^ 123456789
    for c in name.upper(): h = ((h >> 5) | (h << 27)) & NONE; h ^= c
    return h
def count(n):
    if n < 3: return 3
    if n < 19: return n | 1
    while any(n % p == 0 for p in (2, 3, 5, 7, 11, 13, 17)): n += 1
    return n
def parse(d):
    assert d[:4] == b'WUHB'
    h = struct.unpack('>9Q', d[8:80]); dh, dhs, dt, dts, fh, fhs, ft, fts, base = h
    dirs, files, p = [], [], 0
    while p < dts:
        e = struct.unpack('>6I', d[dt + p:dt + p + 24]); dirs.append([p, *e[:5], d[dt + p + 24:dt + p + 24 + e[5]]]); p += 24 + al(e[5], 4)
    p = 0
    while p < fts:
        a, s, o, z, x, l = struct.unpack('>IIQQII', d[ft + p:ft + p + 32]); n = d[ft + p + 32:ft + p + 32 + l]; files.append([p, a, s, o, z, x, n]); p += 32 + al(l, 4)
    return h, dirs, files
def build(d, new):
    h, dirs, files = parse(d); base = h[8]; meta = [q for q in dirs if q[6] == b'meta'][0][0]
    end = max(f[3] + f[4] for f in files); body = bytearray(d[:base + end]); pos = h[7]
    for name, data in new:
        last = [f for f in files if f[1] == meta and f[2] == NONE][0]; last[2] = pos
        o = al(len(body) - base, 16); body += bytes(base + o - len(body)) + data
        files.append([pos, meta, NONE, o, len(data), NONE, name]); pos += 32 + al(len(name), 4)
    n = count(len(files)); table = [NONE] * n; out = b''
    for f in files:
        k = phash(f[1], f[6]) % n; f[5] = table[k]; table[k] = f[0]
        out += struct.pack('>IIQQII', *f[1:6], len(f[6])) + f[6] + bytes(al(len(f[6]), 4) - len(f[6]))
    dh = al(len(body), 4); body += bytes(dh - len(body)); dt = dh + h[1]; fh = dt + h[3]; ft = fh + 4 * n
    body += d[h[0]:h[0] + h[1]] + d[h[2]:h[2] + h[3]] + struct.pack('>%dI' % n, *table) + out
    body[8:80] = struct.pack('>9Q', dh, h[1], dt, h[3], fh, 4 * n, ft, len(out), base)
    return bytes(body)
def find(d, path):  # as the console looks it up: through the hash tables
    h, dirs, files = parse(d); at = 0; *ds, name = path.encode().split(b'/')
    for q in ds: at = [x[0] for x in dirs if x[6] == q and x[1] == at][0]
    e = struct.unpack('>I', d[h[4] + 4 * (phash(at, name) % (h[5] // 4)):][:4])[0]
    while e != NONE:
        f = [x for x in files if x[0] == e][0]
        if f[1] == at and f[6] == name: return d[h[8] + f[3]:h[8] + f[3] + f[4]]
        e = f[5]
if __name__ == '__main__':
    d = open(sys.argv[1], 'rb').read(); assert build(d, []) == d, 'not the layout wuhbtool makes'
    new = [(a.split('=')[0].encode(), open(a.split('=')[1], 'rb').read()) for a in sys.argv[2:]]
    o = build(d, new)
    for f in parse(d)[2]: assert f[6] in [g[6] for g in parse(o)[2]]
    for n, b in new: assert find(o, 'meta/' + n.decode()) == b
    assert find(o, 'code/root.rpx') == find(d, 'code/root.rpx') is not None and find(o, 'meta/meta.ini') == find(d, 'meta/meta.ini')
    open(sys.argv[1], 'wb').write(o); print('added', [n.decode() for n, _ in new], len(o), 'bytes')
