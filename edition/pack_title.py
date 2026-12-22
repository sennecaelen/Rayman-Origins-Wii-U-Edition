"""Packs a title folder (code/, meta/, content/) into the encrypted package a Wii U title installer takes.
No other programs needed: the encryption is the one built into Windows (bcrypt.dll).

A package has numbered parts. Part 0 is the list of files (FST); the others hold the files, each at a multiple of
32 bytes. Plain parts are one AES-CBC stream. Hashed parts are made of 64 KB blocks: 1 KB of hashes, 63 KB of data. The
layout follows what NUSPacker by Maschell makes (github.com/Maschell/nuspacker), whose work showed the way.
"""
import ctypes, hashlib, os, re, struct

PLAIN, HASHED = 0x2001, 0x2003
DATA, BLOCK, PAD = 0xFC00, 0x10000, 0x8000
LIMIT = int(0xBFFFFFFF * .975)  # of files in one part: with the hashes it stays under 4 GB, the most FAT32 can hold


class Aes:
    """AES-128-CBC with Windows' own bcrypt.dll."""
    def __init__(self, key):
        self.d = d = ctypes.WinDLL('bcrypt'); self.alg, self.key = ctypes.c_void_p(), ctypes.c_void_p()
        mode = 'ChainingModeCBC'.encode('utf-16-le') + b'\0\0'
        self.ok(d.BCryptOpenAlgorithmProvider(ctypes.byref(self.alg), ctypes.c_wchar_p('AES'), None, 0))
        self.ok(d.BCryptSetProperty(self.alg, ctypes.c_wchar_p('ChainingMode'), mode, len(mode), 0))
        self.ok(d.BCryptGenerateSymmetricKey(self.alg, ctypes.byref(self.key), None, 0, key, len(key), 0))
        self.n = ctypes.c_ulong()

    @staticmethod
    def ok(status):
        if status: raise OSError('Windows encryption failed: %08x' % (status & 0xffffffff))

    def encrypt(self, data, iv):
        """-> the encrypted data; iv is a buffer of 16 bytes, left ready for the data that follows"""
        out = ctypes.create_string_buffer(len(data))
        self.ok(self.d.BCryptEncrypt(self.key, data, len(data), None, iv, 16, out, len(data), ctypes.byref(self.n), 0))
        return out.raw


def iv_of(b): return ctypes.create_string_buffer(b.ljust(16, b'\0'), 16)
def up(n, to): return (n + to - 1) // to * to
def sha1(b): return hashlib.sha1(b).digest()


class Part:
    def __init__(self, kind, group=0, parent=0, flags=0):
        self.kind, self.group, self.parent, self.flags = kind, group, parent, flags
        self.files, self.used, self.size, self.hash, self.h3 = [], 0, 0, bytes(20), b''


class Entry:
    def __init__(self, path, up_):
        self.path, self.up, self.name, self.dir = path, up_, os.path.basename(path), os.path.isdir(path)
        self.part, self.at, self.size, self.kids = None, 0, 0 if self.dir else os.path.getsize(path), []
        if self.dir:  # files first, then folders
            names = sorted(os.listdir(path), key=str.upper); full = [os.path.join(path, n) for n in names]
            self.kids = [Entry(p, self) for p in full if not os.path.isdir(p)] + [Entry(p, self) for p in full if os.path.isdir(p)]

    def walk(self):
        yield self
        for k in self.kids: yield from k.walk()


def divide(root, title_id, group):
    """Which file goes in which part."""
    parts = [Part(PLAIN)]; at = {}
    for e in root.walk(): at[os.path.relpath(e.path, root.path).replace('\\', '/')] = e
    def give(names, make, limit=None):
        first = part = make(); parts.append(part); total = 0
        for n in names:
            e = at[n]
            if limit and total and total + e.size > limit: part = make(); parts.append(part); total = 0
            total += e.size; e.part = part
            d = e.up
            while d is not None: d.part = first; d = d.up
    meta = lambda: Part(HASHED, 0x400, 0, 0x40)
    files = [n for n, e in at.items() if not e.dir]
    give(['code/app.xml'], lambda: Part(PLAIN)); give(['code/cos.xml'], lambda: Part(PLAIN)); give(['meta/meta.xml'], meta)
    alone = [n for n in ('meta/bootMovie.h264', 'meta/bootLogoTex.tga') if n in at]
    give([n for n in files if n.startswith('meta/') and n not in alone + ['meta/meta.xml']], meta)
    for n in alone: give([n], meta)
    for n in files:
        if re.match(r'code/.*\.(rpx|rpl)$', n): give([n], lambda: Part(PLAIN))
    give([n for n in files if n.startswith('content/')], lambda: Part(HASHED, group, title_id, 0x400), LIMIT)
    left = [n for n in files if at[n].part is None]
    if left: raise ValueError('no place for: ' + ', '.join(left))
    return parts


def stream(part, size):
    """The part's files one after the other, in pieces of `size`, the last one filled up with zeros."""
    buf = bytearray()
    for e in part.files:
        with open(e.path, 'rb') as f:
            n = 0
            while True:
                b = f.read(1 << 22)
                if not b: break
                n += len(b); buf += b; p = 0
                while len(buf) - p >= size: yield bytes(buf[p:p + size]); p += size
                del buf[:p]
            if n != e.size: raise IOError(e.path + ' changed while it was being read')
        buf += bytes(up(e.size, 32) - e.size)
    while len(buf) >= size: yield bytes(buf[:size]); del buf[:size]
    if buf or part.kind == HASHED: yield bytes(buf).ljust(size, b'\0')


def write_part(part, no, out, aes, tick):
    name = os.path.join(out, '%08X' % no)
    if part.kind == PLAIN:
        h, iv = hashlib.sha1(), iv_of(struct.pack('>H', no))
        with open(name + '.app', 'wb') as f:
            for b in stream(part, PAD): h.update(b); f.write(aes.encrypt(b, iv)); tick(len(b))
        part.hash = h.digest()
    else:
        level = [[]]
        for b in stream(part, DATA): level[0].append(sha1(b)); tick(len(b) // 2)
        blocks = len(level[0]); group = lambda l, i: b''.join(l[i * 16:i * 16 + 16]).ljust(320, b'\0')
        for k in (1, 2, 3): level.append([sha1(group(level[-1], i)) for i in range(blocks // 16 ** k + 1)])
        part.h3 = b''.join(level[3]); part.hash = sha1(part.h3)
        with open(name + '.h3', 'wb') as f: f.write(part.h3)
        with open(name + '.app', 'wb') as f:
            for i, b in enumerate(stream(part, DATA)):
                h = bytearray((group(level[0], i // 16) + group(level[1], i // 256) + group(level[2], i // 4096)).ljust(0x400, b'\0'))
                start = i % 16 * 20; iv = iv_of(bytes(h[start:start + 16])); h[1] ^= no & 0xff
                f.write(aes.encrypt(bytes(h), iv_of(struct.pack('>H', no))) + aes.encrypt(b, iv)); tick(len(b) // 2)
    part.size = os.path.getsize(name + '.app')


def file_list(root, parts):
    entries = list(root.walk()); place = {id(e): i for i, e in enumerate(entries)}; end = {}
    for i in range(len(entries) - 1, -1, -1):
        e = entries[i]; end[id(e)] = end[id(e.kids[-1])] if e.kids else i + 1
    names, rows = b'\0', struct.pack('>II I I', 1 << 24, 0, len(entries), 0)
    for e in entries[1:]:
        a, b = (place[id(e.up)], end[id(e)]) if e.dir else (e.at >> 5, e.size)
        rows += struct.pack('>IIIHH', e.dir << 24 | len(names), a, b, e.part.flags, parts.index(e.part)); names += e.name.encode() + b'\0'
    head, pos = b'FST\0' + struct.pack('>II', 0x20, len(parts)) + bytes(20), 0
    for i, p in enumerate(parts):
        n = p.size // PAD; shown = max(0, n - (n // 64 + 1) * 2) if p.kind == HASHED else n
        head += struct.pack('>IIQIB11x', pos, 0 if i == 0 else shown, p.parent, p.group, 0 if i == 0 else 2 if p.kind == HASHED else 1)
        pos += 2 if i == 0 else n
    d = head + rows + names
    return d.ljust(up(len(d), PAD), b'\0')


def text(s, at): return s.encode().ljust(at, b'\0')


def pack(folder, out, common_key, title_key=None, progress=None):
    """common_key: that of the owner's Wii U, 16 bytes; it is only used to encrypt title_key in the ticket."""
    if len(common_key) != 16: raise ValueError('the common key is 16 bytes')
    title_key = title_key or os.urandom(16)
    with open(os.path.join(folder, 'code', 'app.xml'), encoding='utf-8') as f: app = f.read()
    val = lambda n: int(re.search(r'<%s [^>]*>([0-9A-Fa-f]+)<' % n, app)[1], 16)
    title_id, group, system, kind, version = (val(n) for n in ('title_id', 'group_id', 'os_version', 'app_type', 'title_version'))
    group &= 0xffff; root = Entry(os.path.abspath(folder), None); parts = divide(root, title_id, group)
    for e in root.walk():
        if not e.dir: e.at = e.part.used; e.part.used += up(e.size, 32); e.part.files.append(e)
    os.makedirs(out, exist_ok=True); done, total = [0], sum(p.used for p in parts)
    def tick(n):
        done[0] += n
        if progress: progress(min(1, done[0] / total))
    aes = Aes(title_key)
    for no, p in enumerate(parts[1:], 1): write_part(p, no, out, aes, tick)
    fst = file_list(root, parts); parts[0].size, parts[0].hash = len(fst), sha1(fst)
    with open(os.path.join(out, '00000000.app'), 'wb') as f: f.write(aes.encrypt(fst, iv_of(b'')))

    rows = b''.join(struct.pack('>IHHQ20s12x', i, i, p.kind, p.size, p.hash) for i, p in enumerate(parts))
    infos = (struct.pack('>HH', 0, len(parts)) + hashlib.sha256(rows).digest()).ljust(0x40 * 0x24, b'\0')
    tmd = (struct.pack('>I', 0x10004) + bytes(0x13C) + text('Root-CA00000003-CP0000000b', 0x40) + struct.pack('>IQQIHI', 1 << 24, system, title_id, 0x100, group, kind)
           + bytes(58 + 4) + struct.pack('>HHHH', version, len(parts), 0, 0) + hashlib.sha256(infos).digest() + infos + rows)
    # the ticket: not signed by Nintendo, so it only installs on a console with custom firmware
    locked = Aes(common_key).encrypt(title_key, iv_of(struct.pack('>Q', title_id)))
    tik = (struct.pack('>I', 0x10004) + os.urandom(0x100) + bytes(0x3C) + text('Root-CA00000003-XS0000000c', 0x7C) + b'\1\0\0' + locked + bytes.fromhex('000005')
           + os.urandom(6) + bytes(4) + struct.pack('>Q', title_id) + bytes.fromhex('00000011000000000000000000000005') + bytes(0xB0)
           + bytes.fromhex('00010014000000AC000000140001001400000000000000280000000100000084000000840003000000000000FFFFFF01') + bytes(0x7C))
    cert = bytearray(0xA00)  # the names of the certificates, not the certificates
    for at, b in ((0, b'\0\1\0\3'), (0x400, b'\0\1\0\4'), (0x700, b'\0\1\0\4'), (0x240, b'Root'), (0x280, b'\0\0\0\1CA00000003'), (0x540, b'Root-CA00000003'),
                  (0x580, b'\0\0\0\1CP0000000b'), (0x840, b'Root-CA00000003'), (0x880, b'\0\0\0\1XS0000000c')): cert[at:at + len(b)] = b
    assert len(tik) == 0x350 and len(tmd) == 0xB04 + 0x30 * len(parts)
    for n, b in (('title.tmd', tmd), ('title.tik', tik), ('title.cert', cert)):
        with open(os.path.join(out, n), 'wb') as f: f.write(b)
    return sum(os.path.getsize(os.path.join(out, n)) for n in os.listdir(out))
