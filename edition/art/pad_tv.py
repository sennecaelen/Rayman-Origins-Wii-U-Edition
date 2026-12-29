"""pad_tv.py <own.hd to add it to> <own.hd to write>: the menu's parts and letters (pad_screen.py) twice as large, so
that they are sharp on the TV at 720p, where 1.5 times would do, also where the lobby shows them larger. The same places in the picture, so gx_pad_tab.h stays as it is."""
import os, re, struct, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE, os.path.join(HERE, '..'), os.path.join(HERE, '..', 'hd')]; import dxt, paths
FF, EDGE = paths.FFMPEG, paths.EDGE; OUT = os.path.join(paths.WORK, 'art', 'pad'); SRC = os.path.join(OUT, 'pad_sheet.html'); TV = 0x57495051
tab = open(os.path.join(paths.WORK, 'gx_pad_tab.h')).read(); W, H = (int(re.search('PAD_%s (\\d+)' % k, tab)[1]) for k in 'WH'); check = int(re.search(r'PAD_CHECK 0x(\w+?)u', tab)[1], 16)
assert 'width="%d" height="%d"' % (W, H) in open(SRC, encoding='utf-8').read()[:400]
w, h = W * 2, H * 2; png = OUT + '/pad_tv.png'
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as t:
    subprocess.run([EDGE, '--headless=new', '--disable-gpu', '--hide-scrollbars', '--default-background-color=00000000', '--force-device-scale-factor=4', '--window-size=%d,%d' % (W, H), '--user-data-dir=' + t, '--screenshot=' + png, 'file:///' + SRC.replace('\\', '/').replace(' ', '%20')], check=True, capture_output=True, timeout=170)
raw = subprocess.run([FF, '-v', 'error', '-i', png, '-vf', 'format=rgba,premultiply=inplace=1,scale=%d:%d:flags=area,unpremultiply=inplace=1' % (w, h), '-f', 'rawvideo', '-pix_fmt', 'rgba', '-'], capture_output=True, check=True).stdout
assert len(raw) == w * h * 4, (len(raw), w, h)
subprocess.run([FF, '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgba', '-s', '%dx%d' % (w, h), '-i', '-', '-frames:v', '1', '-update', '1', OUT + '/pad_tv_1.5x.png'], input=raw, check=True)
b = open(sys.argv[1], 'rb').read(); n, = struct.unpack_from('>I', b, 4)
items = [(e[:8], b[e[8]:e[8] + e[9]]) for e in (struct.unpack_from('>IIHHHHHHIII', b, 8 + 32 * i) for i in range(n)) if e[0] != TV]
items.append(((TV, check, 0, 0, w, h, 11, 1), dxt.dxt5(raw, w, h)))
pos = (8 + 32 * len(items) + 63) & ~63; head = b'RHD1' + struct.pack('>I', len(items)); rest = []; at = pos
for e, q in items: head += struct.pack('>IIHHHHHHIII', *e, at, len(q), 0); q += b'\0' * (-len(q) % 64); rest.append(q); at += len(q)
open(sys.argv[2], 'wb').write(head + b'\0' * (pos - len(head)) + b''.join(rest)); print(sys.argv[2], len(items), 'pictures', at)
