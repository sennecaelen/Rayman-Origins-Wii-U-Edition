"""Draws the "WII U EDITION" banner under the logo with the game's own font (font02 of the PC version, the letters of
Ubisoft's ENHANCED EDITION), and simple boot pictures with it: tv.png, drc.png, icon.png.
usage: banner.py <folder>"""
import base64, os, re, subprocess, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')); sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'hd')); import ipk, paths
OUT = os.path.abspath(sys.argv[1]); os.makedirs(OUT, exist_ok=True)
EDGE, FF, PC = paths.EDGE, paths.FFMPEG, paths.BUNDLE; RED = '#730000'  # the logo's own
ix = ipk.index(PC)[0]
open(OUT + '/font.dds', 'wb').write(ipk.read(PC, ix['itf_cooked/pc/misc/fonts/font02_0.tga.ckd']))
subprocess.run([FF, '-v', 'error', '-y', '-i', OUT + '/font.dds', '-vf', 'format=rgba,lutrgb=r=255:g=255:b=255', '-frames:v', '1', OUT + '/font.png'], check=True)
G = {}
for l in ipk.read(PC, ix['misc/fonts/font02.fnt']).decode('latin1').splitlines():
    if l.startswith('char '):
        d = {k: int(v) for k, v in re.findall(r'(\w+)=(-?\d+)', l)}; G[chr(d['id'])] = d
b64 = lambda p: base64.b64encode(open(p, 'rb').read()).decode()
FONT = 'data:image/png;base64,' + b64(OUT + '/font.png')
blocks = []  # (left, right) of every letter
def text(s, track=3.2, gap=24):
    """the word as pictures of the font's letters, 1 unit = 1 font pixel; capitals about 62 high, top at 0"""
    x, o = 0, ''; blocks.clear()
    for c in s:
        if c == ' ': x += gap; continue
        d = G[c]
        o += '<svg x="%g" y="%g" width="%d" height="%d" viewBox="%d %d %d %d" preserveAspectRatio="none"><image width="1024" height="1024" href="%s"/></svg>' % (x + d['xoffset'], -2, d['width'], 66, d['x'], d['y'], d['width'], d['height'], FONT)
        blocks.append((x + d['xoffset'] + 2, x + d['xoffset'] + d['width'] - 2)); x += d['xadvance'] + track
    return o, x - track
DEF = ('<filter id="sharp" x="-5%" y="-20%" width="110%" height="140%"><feGaussianBlur stdDeviation=".45"/><feComponentTransfer><feFuncA type="linear" slope="3" intercept="-1"/></feComponentTransfer></filter>'
       '<filter id="back" x="-5%" y="-40%" width="110%" height="180%"><feMorphology operator="dilate" radius="11.5"/><feGaussianBlur stdDeviation="1.6"/><feComponentTransfer result="s"><feFuncA type="linear" slope="6" intercept="-2.5"/></feComponentTransfer>'
       '<feFlood flood-color="' + RED + '"/><feComposite in2="s" operator="in"/></filter>').replace('<filter ', '<filter color-interpolation-filters="sRGB" ')
word, W = text('WII U EDITION')
u = W / 100
# the red behind it: a block with cut corners behind every letter, so there are notches between them
cut = [(9, 8), (11, 9), (8, 10), (12, 8), (10, 10), (13, 9)]
body = 'M-4,-4 L%g,-4 L%g,66 L-4,66 Z' % (W + 4, W + 4)
for i, (l, q) in enumerate(blocks):
    (a, b), (c, d) = cut[i % 6], cut[(i * 5 + 2) % 6]; l -= 12; q += 12; t = -12.5 - i % 3 * .5; m = 73 + (i * 2) % 3 * .6
    body += ' M%g,%g L%g,%g L%g,%g L%g,%g L%g,%g L%g,%g L%g,%g L%g,%g Z' % (l + a, t, q - c, t, q, t + d, q, m - b, q - a, m, l + c, m, l, m - d, l, t + b)
bumps = 'M50,-9 L78,-44 C85,-52 91,-47 90,-9 Z M%g,-9 C%g,-29 %g,-40 %g,-40 C%g,-40 %g,-28 %g,-9 Z' % tuple(k * u for k in (59, 62, 64, 67, 70, 72, 76))
spl = 'M%g,-9 l2,-20 l-4,-10 l7,8 l1,-12 l5,11 l5,-10 l-1,13 l8,-8 l-6,13 l2,16 Z' % (87 * u)
banner = '<g fill="%s"><path d="%s"/><path d="%s"/><path d="%s"/></g><g filter="url(#sharp)">%s</g>' % (RED, body, bumps, spl, word)
def shot(name, w, h, html, bg='transparent'):
    f = os.path.join(OUT, name); open(f + '.html', 'w').write('<body style="margin:0;background:%s;overflow:hidden">%s' % (bg, html))
    subprocess.run([EDGE, '--headless=new', '--disable-gpu', '--hide-scrollbars', '--force-device-scale-factor=4', '--default-background-color=00000000', '--window-size=%d,%d' % (w, h), '--user-data-dir=' + os.path.join(OUT, 'edge'), '--screenshot=' + f + '_4x.png', 'file:///' + f.replace('\\', '/') + '.html'], check=True, capture_output=True)
    subprocess.run([FF, '-v', 'error', '-y', '-i', f + '_4x.png', '-vf', 'format=rgba,premultiply=inplace=1,scale=%d:%d:flags=area,unpremultiply=inplace=1' % (w, h), '-frames:v', '1', f + '.png'], check=True)
z = 984 / (W + 24)
shot('banner', 1024, 256, '<svg width="1024" height="256"><defs>%s</defs><g transform="translate(%g,100) scale(%g)">%s</g></svg>' % (DEF, 512 - W * z / 2, z, banner))
print('scale', z)
# plain boot pictures and icon, for who has no pictures of their own (build_edition.py --pictures)
BG = '<radialGradient id="g" cx=".5" cy=".45" r=".75"><stop offset="0" stop-color="#2f8f7c"/><stop offset="1" stop-color="#04211d"/></radialGradient>'
def plain(w, h, part):
    k = w * part / (W + 24)
    return '<svg width="%d" height="%d"><defs>%s%s</defs><rect width="%d" height="%d" fill="url(#g)"/><g transform="translate(%g,%g) scale(%g)">%s</g></svg>' % (w, h, DEF, BG, w, h, w / 2 - W * k / 2, h / 2 - 31 * k, k, banner)
shot('tv', 1280, 720, plain(1280, 720, .7)); shot('drc', 854, 480, plain(854, 480, .7)); shot('icon', 128, 128, plain(128, 128, .92))
