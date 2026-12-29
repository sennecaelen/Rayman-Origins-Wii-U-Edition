"""menu_tv.py <own.hd to change> <own.hd to write>: the main menu's parts and letters (menu_screen.py) one and a half times as
fine, so that they stay sharp where they move or are shown larger. The same places, so gx_menu_tab.h stays as it is."""
import os, re, struct, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE, os.path.join(HERE, '..'), os.path.join(HERE, '..', 'hd')]; import dxt, paths
import numpy as np
from PIL import Image, ImageFilter
FF, EDGE = paths.FFMPEG, paths.EDGE; OUT = os.path.join(paths.WORK, 'art', 'menu'); SRC = os.path.join(OUT, 'menu_sheet.html'); TV = 0x5749504D
tab = open(os.path.join(paths.WORK, 'gx_menu_tab.h')).read(); W, H = (int(re.search('MENU_%s (\\d+)' % k, tab)[1]) for k in 'WH'); check = int(re.search(r'MENU_CHECK 0x(\w+?)u', tab)[1], 16)
assert 'width="%d" height="%d"' % (W, H) in open(SRC, encoding='utf-8').read()[:400]
w, h = W * 3 // 2, H * 3 // 2; png = OUT + '/menu_tv.png'
PARTS = 6; low = H // PARTS; assert low * PARTS == H # in strips: Edge leaves out letters of a sheet this large
page = open(SRC, encoding='utf-8').read(); svg = '<svg width="%d" height="%d">' % (W, H); assert page.count(svg) == 1
def strip(i):
    f = OUT + '/menu_tv_%d' % i; open(f + '.html', 'w', encoding='utf-8').write(page.replace(svg, svg[:-1] + ' style="display:block;margin-top:-%dpx">' % (i * low)))
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as t:
        subprocess.run([EDGE, '--headless=new', '--disable-gpu', '--hide-scrollbars', '--default-background-color=00000000', '--force-device-scale-factor=3', '--window-size=%d,%d' % (W, low), '--user-data-dir=' + t, '--screenshot=' + f + '.png', 'file:///' + (f + '.html').replace('\\', '/').replace(' ', '%20')], check=True, capture_output=True, timeout=110)
    return f + '.png'
from concurrent.futures import ThreadPoolExecutor
with ThreadPoolExecutor(3) as pool: strips = list(pool.map(strip, range(PARTS)))
subprocess.run([FF, '-v', 'error', '-y'] + [a for f in strips for a in ('-i', f)] + ['-filter_complex', 'vstack=%d' % PARTS, '-frames:v', '1', '-update', '1', png], check=True)
raw = subprocess.run([FF, '-v', 'error', '-i', png, '-vf', 'format=rgba,premultiply=inplace=1,scale=%d:%d:flags=area,unpremultiply=inplace=1' % (w, h), '-f', 'rawvideo', '-pix_fmt', 'rgba', '-'], capture_output=True, check=True).stdout
assert len(raw) == w * h * 4, (len(raw), w, h)
# Edge sometimes leaves a loose white block in a sheet: only what is in the ordinary one too, or next to it, stays
seen = Image.open(OUT + '/menu_sheet.png').convert('RGBA').getchannel('A').resize((W, H), Image.BOX).point(lambda v: 255 if v > 2 else 0).filter(ImageFilter.MaxFilter(7))
raw = np.frombuffer(raw, np.uint8).reshape(h, w, 4).copy(); raw[np.asarray(seen.resize((w, h), Image.NEAREST)) == 0] = 0; raw = raw.tobytes()
subprocess.run([FF, '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgba', '-s', '%dx%d' % (w, h), '-i', '-', '-frames:v', '1', '-update', '1', OUT + '/menu_tv_1.5x.png'], input=raw, check=True)
b = open(sys.argv[1], 'rb').read(); n, = struct.unpack_from('>I', b, 4)
items = [(e[:8], b[e[8]:e[8] + e[9]]) for e in (struct.unpack_from('>IIHHHHHHIII', b, 8 + 32 * i) for i in range(n)) if e[0] != TV]
items.append(((TV, check, 0, 0, w, h, 11, 1), dxt.dxt5(raw, w, h)))
pos = (8 + 32 * len(items) + 63) & ~63; head = b'RHD1' + struct.pack('>I', len(items)); rest = []; at = pos
for e, q in items: head += struct.pack('>IIHHHHHHIII', *e, at, len(q), 0); q += b'\0' * (-len(q) % 64); rest.append(q); at += len(q)
open(sys.argv[2], 'wb').write(head + b'\0' * (pos - len(head)) + b''.join(rest)); print(sys.argv[2], len(items), 'pictures', at)
