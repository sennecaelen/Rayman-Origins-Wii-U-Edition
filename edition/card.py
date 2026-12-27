"""Puts build/out/sd on the SD card. Only what differs is written, and nothing is deleted: saves and settings
(rayman/save, rayman/port.cfg) are not part of what is made, so they stay."""
import os, shutil, string

WUHB = os.path.join('wiiu', 'apps', 'rayman-origins.wuhb')
BLOCK = 4 << 20


def cards():
    """Drives that can be the Wii U's SD card: removable, FAT32, with a folder wiiu on it."""
    try: import ctypes; k = ctypes.windll.kernel32
    except (ImportError, AttributeError): return []
    k.SetErrorMode(1)  # no window about an empty card reader
    out = []
    for i, c in enumerate(string.ascii_uppercase):
        d = c + ':\\'
        if not k.GetLogicalDrives() >> i & 1 or k.GetDriveTypeW(d) != 2: continue
        kind = ctypes.create_unicode_buffer(32)
        if k.GetVolumeInformationW(d, None, 0, None, None, None, kind, 32) and kind.value == 'FAT32' and os.path.isdir(d + 'wiiu'): out.append(d)
    return out


def same(a, b):
    """The same file? By size and time, and when only the time differs, by what is in it."""
    try: x, y = os.stat(a), os.stat(b)
    except OSError: return False
    if x.st_size != y.st_size: return False
    if abs(x.st_mtime - y.st_mtime) <= 2: return True  # FAT32 keeps time in steps of 2 seconds
    with open(a, 'rb') as f, open(b, 'rb') as g:
        while True:
            p, q = f.read(BLOCK), g.read(BLOCK)
            if p != q: return False
            if not p: return True


def places(src, card):
    """(file, place on the card) of everything; the program last, so that a copy that stopped halfway is not started by accident."""
    out = []
    for at, _, names in os.walk(src):
        for n in names:
            r = os.path.relpath(os.path.join(at, n), src)
            if r != WUHB: out.append((os.path.join(src, r), os.path.join(card, r)))
    apps, to = os.path.join(card, 'wiiu', 'apps'), os.path.join(card, WUHB)
    if not os.path.exists(to):  # some keep each program in a folder of its own
        for at, _, names in os.walk(apps):
            if os.path.basename(WUHB) in names: to = os.path.join(at, os.path.basename(WUHB)); break
    return out + [(os.path.join(src, WUHB), to)]


def write(a, b, show):
    os.makedirs(os.path.dirname(b), exist_ok=True); t = b + '.new'
    if shutil.disk_usage(os.path.dirname(b)).free < os.path.getsize(a) + (1 << 20) and os.path.exists(b): os.remove(b)  # no room for both
    try:
        with open(a, 'rb') as f, open(t, 'wb') as g:
            while d := f.read(BLOCK): g.write(d); show(len(d))
            g.flush(); os.fsync(g.fileno())
        shutil.copystat(a, t); os.replace(t, b)
    except BaseException:
        if os.path.exists(t):
            try: os.remove(t)
            except OSError: pass
        raise


def copy(src, card):
    """Returns how many files were written. OSError when it does not work, for example a full card."""
    print('\n  Comparing with %s ...' % card, flush=True)
    todo = [(a, b) for a, b in places(src, card) if not same(a, b)]
    size = sum(os.path.getsize(a) for a, _ in todo)
    room = shutil.disk_usage(card).free + sum(os.path.getsize(b) for _, b in todo if os.path.exists(b))
    if size > room: raise OSError('the card needs %.1f GB more free space' % ((size - room) / 1e9))
    print('  %d files to copy (%.2f GB). Leave the card in.' % (len(todo), size / 1e9), flush=True)
    state = [0, -1]
    def show(n):
        state[0] += n; p = state[0] * 100 // max(size, 1)
        if p != state[1]: state[1] = p; print('\r  %3d%%' % p, end='', flush=True)
    for a, b in todo: write(a, b, show)
    print('\r  [ok] The game is on the card. Eject it in Windows before you take it out.')
    return len(todo)
