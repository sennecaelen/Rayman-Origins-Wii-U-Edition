"""Reads UbiArt .ipk archives (version 3): the same layout on the Wii and the PC."""
import struct, zlib

def index(path):
    """{name: (position in the file, size, compressed size or 0)}, end of the list, start of the data"""
    out = {}
    with open(path, 'rb') as f:
        h = f.read(0x30)
        assert h[:4] == b'\x50\xec\x12\xba', path
        base, = struct.unpack('>I', h[12:16])
        n, = struct.unpack('>I', h[0x2c:0x30])  # the count at 0x10 can be a few more
        f.seek(0)
        d = f.read(base)
    p = 0x30
    for _ in range(n):
        c, size, z, t = struct.unpack_from('>IIIQ', d, p)
        p += 20
        off = struct.unpack_from('>%dQ' % c, d, p)
        p += 8 * c
        l, = struct.unpack_from('>I', d, p)
        out[d[p + 4:p + 4 + 2 * l].decode('utf-16-be')] = (base + off[0], size, z)
        p += 4 + 2 * l
    return out, p, base

def read(path, e):
    with open(path, 'rb') as f:
        f.seek(e[0])
        d = f.read(e[2] or e[1])
    return zlib.decompress(d) if e[2] else d
