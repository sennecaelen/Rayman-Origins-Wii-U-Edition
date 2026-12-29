"""The GamePad's own screen: draws all its parts and letters, from the PC version's pictures, into one picture, adds it
to own.hd and writes where everything is to gx_pad_tab.h (port/src/gx_pad.h draws with it).
After draw.py, banner.py and pack_own.py. usage: pad_screen.py <their folder> <own.hd> <gx_pad_tab.h>"""
import base64, math, os, re, struct, subprocess, sys, zlib
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')); sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'hd')); import ipk, paths
DRAWN, OWN, TAB = os.path.abspath(sys.argv[1]), sys.argv[2], sys.argv[3]
OUT = os.path.join(DRAWN, 'pad'); os.makedirs(OUT, exist_ok=True)
EDGE, FF, PC = paths.EDGE, paths.FFMPEG, paths.BUNDLE; ix = ipk.index(PC)[0]
HEADS = ['rayman_a1', 'rayman_a2', 'rayman_a3', 'globox_a1', 'globox_a2', 'globox_a3'] + ['teensy_a%d' % i for i in range(1, 11)]
SIZE = {'node_a': (1024, 512), 'font02_0': (1024, 1024), 'medal_6slots_a': (1024, 1024), 'medal_3slots_a': (1024, 1024), 'lums_a1': (512, 512), 'lums_a2': (512, 512), 'skullteeth_a': (512, 256),
        'draw/icon_gamepad': (1024, 1024), 'draw/icon_sideway': (1024, 256), 'draw/icon_nunchuk': (1024, 1024), 'draw/icon_classic': (1024, 1024), 'draw/banner': (1024, 256),
        'tree': (256, 256), 'plant2': (256, 256), 'mushroom1_roughs': (128, 128), 'icon_classic': (256, 256)}
SIZE.update(('ui_bar_' + n, (256, 256)) for n in HEADS)
def png(n):
    """our own drawing, or a picture of the PC version"""
    if n.startswith('draw/'): f = os.path.join(DRAWN, n[5:] + '.png')
    else:
        f = os.path.join(OUT, n + '.png'); k = [k for k in ix if k.endswith(('/' + n + '.tga.ckd', '/' + n + '.png.ckd'))][0]
        with open(f[:-3] + 'dds', 'wb') as o: o.write(ipk.read(PC, ix[k]))
        subprocess.run([FF, '-v', 'error', '-y', '-i', f[:-3] + 'dds', '-vf', 'format=rgba', '-frames:v', '1', '-update', '1', f], check=True)
    with open(f, 'rb') as i: return 'data:image/png;base64,' + base64.b64encode(i.read()).decode()
ID = {n: 'p%d' % i for i, n in enumerate(SIZE)}
DEFS = ''.join('<image id="%s" width="%d" height="%d" href="%s"/>' % (ID[n], w, h, png(n)) for n, (w, h) in SIZE.items())
def part(n, box, x, y, w, extra=''):
    """a part of a picture, w wide with its corner at x, y"""
    a, b, c, d = box
    return '<svg x="%g" y="%g" width="%g" height="%g" viewBox="%g %g %g %g" %s><use href="#%s"/></svg>' % (x, y, w, w * d / c, a, b, c, d, extra, ID[n])
G = {}
for l in ipk.read(PC, ix['misc/fonts/font02.fnt']).decode('latin1').splitlines():
    if l.startswith('char '):
        d = {k: int(v) for k, v in re.findall(r'(\w+)=(-?\d+)', l)}; G[chr(d['id'])] = d
COLORS = set()
def plate(x, y, w, h, fill, seed=0, edge='#1a0808', sw=3):
    """a panel with the uneven cut edge of the game's own signs"""
    j = [3, -2, 4, 1, -3, 2, 5, -1, 3, -4, 2, 1]; k = lambda i: j[(i + seed) % 12]
    p = [(x + k(0), y + k(1)), (x + w * .35, y + k(2) - 2), (x + w * .36, y + k(3) + 2), (x + w + k(4), y + k(5)), (x + w - 1, y + h * .55), (x + w - 5, y + h * .57), (x + w + k(6) - 2, y + h + k(7)),
         (x + w * .7, y + h + 2), (x + w * .69, y + h - 2 + k(3)), (x + k(8), y + h + k(9) / 2), (x + 2, y + h * .4), (x - 2, y + h * .38)]
    s = ' '.join('%g,%g' % q for q in p)
    return '<polygon points="%s" transform="translate(4,6)" fill="#000" opacity=".35"/><polygon points="%s" fill="%s" stroke="%s" stroke-width="%g" stroke-linejoin="round"/>' % (s, s, fill, edge, sw)
def shade(n, x, y, w, c, flip=0):
    a, b = SIZE[n]; COLORS.add(c)
    return '<g filter="url(#c%s)" transform="translate(%g,%g) scale(%g,1)">%s</g>' % (c[1:], x + (w if flip else 0), y, -1 if flip else 1, part(n, (0, 0, a, b), 0, 0, w))

LUMMEDAL, ELECTOON, CLOCK = (922, 71, 84, 79), (52, 84, 170, 171), (8, 77, 76, 91)
def medal(slots, won, cx, cy, r):
    """the game's medallion (it lies in two halves in the picture), with an electoon in the places won"""
    if slots == 6: n, x, y, dx, dy, turn, holes = 'medal_6slots_a', 681, 465, 1, -196, 0, [(687, 283), (512, 404), (857, 410), (584, 607), (798, 621), (688, 456)]
    else: n, x, y, dx, dy, turn, holes = 'medal_3slots_a', 677, 480, -4, -175, -115, [(827, 564), (533, 570), (687, 310)]
    o = ''.join('<g transform="translate(%g,%g) rotate(%g)">%s</g>' % (x, y, a, part(n, q, -q[2] / 2, -308 - q[3], q[2])) for a, q in zip((-85, -157, 143, 65, -13), ((19, 298, 235, 123), (39, 448, 208, 100), (41, 602, 210, 94), (28, 729, 232, 108), (27, 872, 241, 120))))
    # only what lies in the circle, without the loose bits next to the halves; dark gold shows in the seam
    up = 'M300,100 H1050 V570 H%s V100 Z' % ('775 V492 H440 V570 H300' if slots == 6 else '300')
    low = 'M300,577 H%s V1020 H300 Z' % ('1050' if slots == 6 else '465 V650 H770 V577 H1050')
    disc = ('<clipPath id="u%d"><path d="%s"/></clipPath><clipPath id="l%d"><path d="%s"/></clipPath><clipPath id="r%d"><circle cx="%g" cy="%g" r="335"/></clipPath><circle cx="%g" cy="%g" r="318" fill="#7a4a0c"/><g clip-path="url(#r%d)"><g clip-path="url(#u%d)">%s</g><g transform="rotate(4 %g %g) translate(%g,%g)" clip-path="url(#l%d)">%s</g></g>'
            % (slots, up, slots, low, slots, x, y, x, y, slots, slots, part(n, (340, 130, 680, 440), 340, 130, 680), x, y, dx, dy, slots, part(n, (340, 577, 680, 420), 340, 577, 680)))
    e = ''
    for i in won:
        a, b = holes[i][0] - x, holes[i][1] - y; k = math.radians(turn)
        e += part(n, ELECTOON, x + a * math.cos(k) - b * math.sin(k) - 85, y + a * math.sin(k) + b * math.cos(k) - 85, 170)
    return '<g transform="translate(%g,%g) scale(%g) translate(%g,%g)" filter="url(#drop)">%s<g transform="rotate(%g %g %g)">%s</g>%s</g>' % (cx, cy, r / 333, -x, -y, o, turn, x, y, disc, e)
GRAD = ('<radialGradient id="glow"><stop offset=".45" stop-color="#ffd21f" stop-opacity=".75"/><stop offset="1" stop-color="#ffd21f" stop-opacity="0"/></radialGradient>'
        '<filter id="noglow" color-interpolation-filters="sRGB"><feComponentTransfer><feFuncA type="linear" slope="1.65" intercept="-.65"/></feComponentTransfer></filter>'  # the Lums' own glow, which the edge of the part would cut off
        '<filter id="wing" color-interpolation-filters="sRGB"><feColorMatrix values="0 0 0 0 .62 0 0 0 0 .62 0 0 0 0 .05 0 0 0 1.5 0"/></filter>'
        '<filter id="drop" x="-20%" y="-20%" width="140%" height="140%" color-interpolation-filters="sRGB"><feDropShadow dx="10" dy="16" stdDeviation="9" flood-color="#4a2a10" flood-opacity=".5"/></filter>'
        '<linearGradient id="sky" x2="0" y2="1"><stop stop-color="#0c6a63"/><stop offset=".55" stop-color="#2fa585"/><stop offset="1" stop-color="#14635a"/></linearGradient>'
        '<linearGradient id="gold" x2="0" y2="1"><stop stop-color="#fff07a"/><stop offset="1" stop-color="#f7a800"/></linearGradient>'
        '<filter id="off" color-interpolation-filters="sRGB"><feColorMatrix type="saturate" values=".15"/><feComponentTransfer><feFuncA type="linear" slope=".75"/></feComponentTransfer></filter>')
hx = lambda c: [int((c if len(c) == 7 else '#' + ''.join(k * 2 for k in c[1:]))[i:i + 2], 16) / 255 for i in (1, 3, 5)]
def finish():
    f = ''.join('<filter id="c%s" x="-5%%" y="-10%%" width="110%%" height="120%%" color-interpolation-filters="sRGB"><feColorMatrix values="0 0 0 0 %g 0 0 0 0 %g 0 0 0 0 %g 0 0 0 1 0"/></filter>' % ((c[1:],) + tuple(hx(c))) for c in COLORS)
    return '<defs>%s%s%s</defs>' % (DEFS, GRAD, f)
def c565(c): return (int(c[0]) * 31 + 127) // 255 << 11 | (int(c[1]) * 63 + 127) // 255 << 5 | (int(c[2]) * 31 + 127) // 255
def rgb(v): return ((v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31)
memo = {}
def block(b):
    if b in memo: return memo[b]
    px = [b[i:i + 4] for i in range(0, 64, 4)]; al = [p[3] for p in px]; a0, a1 = max(al), min(al); bits = 0
    if a0 > a1:
        for k, a in enumerate(al):
            n = ((a0 - a) * 14 + (a0 - a1)) // (2 * (a0 - a1)); bits |= (0 if n == 0 else 1 if n == 7 else n + 1) << 3 * k
    seen = [p for p in px if p[3] > 24] or [b'\xff\xff\xff\0']
    lum = lambda p: p[0] * 3 + p[1] * 6 + p[2]
    hi, lo = max(seen, key=lum), min(seen, key=lum); u, v = c565(hi), c565(lo)
    if u < v: u, v = v, u
    P = [rgb(u), rgb(v)]; P += [tuple((2 * x + y) // 3 for x, y in zip(*P[:2])), tuple((x + 2 * y) // 3 for x, y in zip(*P[:2]))]
    ix = 0
    if u != v:
        for k, p in enumerate(px):
            if p[3] <= 24: continue  # not visible: the brightest, as the white rim
            ix |= min(range(4), key=lambda q: sum((p[c] - P[q][c]) ** 2 for c in (0, 1, 2))) << 2 * k
    r = memo[b] = bytes((a0, a1)) + bits.to_bytes(6, 'little') + struct.pack('<HHI', u, v, ix)
    return r
def dxt5(d, w, h):
    return b''.join(block(b''.join(d[((y + j) * w + x) * 4:((y + j) * w + x + 4) * 4] for j in range(4))) for y in range(0, h, 4) for x in range(0, w, 4))
# the parts: name -> width, height, the point in it that is placed at x, y, what is drawn (with 0, 0 at that point)
P = []
def add(name, w, h, ox, oy, body): P.append((name, w, h, ox, oy, body))
def off(s): return '<g filter="url(#off)">%s</g>' % s
add('WHITE', 8, 8, 0, 0, '<rect x="-4" y="-4" width="16" height="16" fill="#fff"/>')
add('TITLE', 584, 84, 10, 8, plate(0, 0, 560, 62, '#730000', 0))
add('TIME', 262, 84, 10, 8, plate(0, 0, 238, 62, '#730000', 4) + part('node_a', CLOCK, 14, 1, 48))
add('PANELA', 424, 224, 10, 10, plate(0, 0, 400, 200, '#f4e6c0', 2))
add('PANELB', 424, 224, 10, 10, plate(0, 0, 400, 200, '#f4e6c0', 6))
for i, c in enumerate(('#e2571c', '#1b8fd6', '#c2306a', '#4d9a2e')): add('PLAYER%d' % i, 216, 116, 10, 10, plate(0, 0, 192, 92, c, 3 * i + 1))
add('NOPLAYER', 216, 116, 10, 10, plate(0, 0, 192, 92, '#12302e', 4))
for i, s in enumerate((0, 5, 8)): add('BUTTON%d' % i, 286, 74, 10, 10, plate(0, 0, 262, 50, '#ffb52e', s, '#5a1a00', 4))
for n in (6, 3): add('MEDAL%d' % n, 224, 212, 112, 100, medal(n, (), 0, 0, 76))
add('ELECTOON', 96, 96, 48, 48, part('medal_6slots_a', ELECTOON, -46, -46, 92))
add('ELECTOON_S', 44, 44, 22, 22, part('medal_6slots_a', ELECTOON, -20, -20, 40))
add('ELECTOON_OFF', 44, 44, 22, 22, off(part('medal_6slots_a', ELECTOON, -20, -20, 40)))
def lum(*a): return '<g filter="url(#noglow)">%s</g>' % part(*a)
add('LUMMEDAL', 48, 44, 24, 22, part('node_a', LUMMEDAL, -21, -20, 42))
add('LUMMEDAL_OFF', 48, 44, 24, 22, off(part('node_a', LUMMEDAL, -21, -20, 42)))
add('GLOW', 144, 144, 72, 72, '<circle r="70" fill="url(#glow)"/>')
add('SPARK', 44, 44, 22, 22, '<circle r="21" fill="url(#glow)"/><circle r="8" fill="#fff07a"/>')
add('LUM', 84, 96, 42, 40, lum('lums_a2', (31, 229, 93, 106), -41, -38, 82))
add('LUM_HAPPY', 100, 124, 60, 52, '<ellipse cx="0" cy="15" rx="33" ry="26" fill="#5a1a10"/>' + lum('lums_a2', (320, 66, 116, 146), -57, -50, 94))
add('LUM_KING', 108, 184, 64, 112, '<ellipse cx="0" cy="15" rx="33" ry="26" fill="#5a1a10"/>' + lum('lums_a1', (320, 4, 126, 208), -57, -100, 102))
add('WING_L', 40, 50, 38, 47, '<g filter="url(#wing)">%s</g>' % part('lums_a2', (6, 4, 43, 54), -36, -45, 36))
add('WING_R', 41, 50, 2, 47, '<g filter="url(#wing)">%s</g>' % part('lums_a2', (49, 4, 45, 54), 0, -44, 37))
add('BAR', 348, 24, 1, 1, '<rect width="344" height="22" rx="11" fill="#5b3a1c"/>')
add('FILL', 340, 16, 1, 1, '<rect width="336" height="14" rx="7" fill="url(#gold)"/>')
add('TOOTH', 38, 76, 2, 2, part('skullteeth_a', (0, 0, 118, 250), 0, 0, 33))
add('LOGO', 368, 96, 184, 48, part('draw/banner', (0, 0, 1024, 256), -182, -45, 364))
for n in HEADS:
    a, b = {'rayman': (54, 74), 'globox': (52, 66)}.get(n[:6], (52, 66))
    add('HEAD_' + n.upper(), 82, 82, 41, 41, '<clipPath id="k%s"><circle r="37"/></clipPath><g clip-path="url(#k%s)"><circle r="37" fill="#d8f3ee"/>%s</g><circle r="37" fill="none" stroke="#fff" stroke-width="4"/>' % (n, n, part('ui_bar_' + n, (a, b, 150, 150), -37, -37, 74)))
add('PAD_GAMEPAD', 88, 56, 0, 0, part('draw/icon_gamepad', (0, 200, 1024, 640), 1, 1, 84))
add('PAD_REMOTE', 92, 26, 0, -14, part('draw/icon_sideway', (0, 0, 1024, 256), 0, 15, 90))
add('PAD_NUNCHUK', 62, 58, -14, 0, part('draw/icon_nunchuk', (0, 0, 1024, 1024), 16, 0, 56))
add('PAD_CLASSIC', 62, 58, -14, 0, part('icon_classic', (0, 0, 256, 256), 16, 0, 56))
add('PAD_PRO', 62, 58, -14, 0, part('draw/icon_classic', (0, 0, 1024, 1024), 16, 0, 56))
add('SHADE', 864, 490, 0, 0, '')  # the background, grey: coloured per world

# letters, white, and their edge apart: size of a capital, thickness of the edge, which ones
FONTS = [(13, 1, None), (25, 1, None), (56, .7, '0123456789:')]
LETTERS = [(f, c) for f, (_, _, s) in enumerate(FONTS) for c in (s or sorted(k for k in G if 32 < ord(k) < 127 or 160 < ord(k) < 0x180))]
cells = [(w, h, ('p', i)) for i, (_, w, h, _, _, _) in enumerate(P)]
for i, (f, c) in enumerate(LETTERS):
    size = FONTS[f][0]; z = size / 62; m = 4 if f == 0 else 6; d = G[c]
    cells += [(int(d['width'] * z) + 2 * m + 1, int(d['height'] * z) + 2 * m + 1, (k, i)) for k in 'fe']
W = 2048; at_ = {}; x = y = row = 0
for w, h, k in sorted(cells, key=lambda q: (-q[1], -q[0], str(q[2]))):
    if x + w + 2 > W: x, y, row = 0, y + row, 0
    at_[k] = (x, y); x += w + 2; row = max(row, h + 2)
H = (y + row + 63) & ~63
print('%d parts, %d letters, %dx%d' % (len(P), len(LETTERS), W, H))

grey = {'#1c7a6a': '#5c5c5c', '#0d4a45': '#343434'}
bg = '<rect width="864" height="490" fill="url(#grey)"/><g fill="#fff" opacity=".10"><path d="M300,-20 L390,-20 L250,480 L60,480 Z"/><path d="M460,-20 L500,-20 L460,480 L370,480 Z"/><path d="M600,-20 L690,-20 L800,480 L620,480 Z"/></g>'
bg += shade('mushroom1_roughs', 270, 170, 230, '#5c5c5c') + shade('tree', 520, 120, 260, '#5c5c5c') + shade('tree', 40, 150, 250, '#5c5c5c', 1)
bg += shade('plant2', -70, 250, 250, '#343434') + shade('plant2', 690, 250, 240, '#343434', 1) + shade('mushroom1_roughs', 370, 300, 180, '#343434') + '<path d="M0,440 Q120,415 260,436 T540,430 T864,438 V490 H0 Z" fill="#343434"/>'
P[-1] = P[-1][:5] + (bg,)
GRAD += '<linearGradient id="grey" x2="0" y2="1"><stop stop-color="#5e5e5e"/><stop offset=".55" stop-color="#b4b4b4"/><stop offset="1" stop-color="#565656"/></linearGradient>'
body = ''; tab = []
for i, (name, w, h, ox, oy, s) in enumerate(P):
    x, y = at_['p', i]; tab.append((x, y, w, h, ox, oy))
    body += '<svg x="%d" y="%d" width="%d" height="%d" viewBox="%d %d %d %d">%s</svg>' % (x, y, w, h, -ox, -oy, w, h, s)
glyphs = []
for f, (size, thick, _) in enumerate(FONTS):
    z = size / 62; m = 4 if f == 0 else 6; fill = edge = ''
    for i, (g, c) in enumerate(LETTERS):
        if g != f: continue
        d = G[c]; w, h = int(d['width'] * z) + 2 * m + 1, int(d['height'] * z) + 2 * m + 1
        a, b = at_['f', i], at_['e', i]
        cell = lambda q: '<svg x="%g" y="%g" width="%g" height="%g" viewBox="%d %d %d %d"><use href="#%s"/></svg>' % ((q[0] + m) / z, (q[1] + m) / z, d['width'], d['height'], d['x'], d['y'], d['width'], d['height'], ID['font02_0'])
        fill += cell(a); edge += cell(b)
        glyphs.append((f, ord(c), a[0], a[1], b[0], b[1], w, h, d['xoffset'] * z - m, (d['yoffset'] - G['H']['yoffset']) * z - m, (d['xadvance'] + 2) * z))
    r = 7 * thick * (1.25 if size < 24 else 1); box = 'filterUnits="userSpaceOnUse" x="0" y="0" width="%g" height="%g" color-interpolation-filters="sRGB"' % (W / z, H / z)
    GRAD += '<filter id="ff%d" %s><feColorMatrix values="0 0 0 0 1 0 0 0 0 1 0 0 0 0 1 0 0 0 1 0"/></filter>' % (f, box)
    GRAD += '<filter id="fe%d" %s><feMorphology in="SourceAlpha" operator="dilate" radius="%g"/><feGaussianBlur stdDeviation="1.2"/><feComponentTransfer result="s"><feFuncA type="linear" slope="6" intercept="-2"/></feComponentTransfer><feFlood flood-color="#fff"/><feComposite in2="s" operator="in"/></filter>' % (f, box, r)
    body += '<g transform="scale(%g)"><g filter="url(#ff%d)">%s</g><g filter="url(#fe%d)">%s</g></g>' % (z, f, fill, f, edge)

p = os.path.join(OUT, 'pad_sheet')
def sheet(z):
    open(p + '.html', 'w', encoding='utf-8').write('<meta charset=utf-8><body style="margin:0;overflow:hidden;background:transparent"><svg width="%d" height="%d">%s%s</svg>' % (W, H, finish(), body))
    subprocess.run([EDGE, '--headless=new', '--disable-gpu', '--hide-scrollbars', '--default-background-color=00000000', '--force-device-scale-factor=%d' % z, '--window-size=%d,%d' % (W, H), '--user-data-dir=' + os.path.join(OUT, 'edge'), '--screenshot=' + p + '.png', 'file:///' + (p + '.html').replace('\\', '/').replace(' ', '%20')], check=True, capture_output=True, timeout=120)
sheet(2)
raw = subprocess.run([FF, '-v', 'error', '-i', p + '.png', '-vf', 'format=rgba,premultiply=inplace=1,scale=%d:%d:flags=area,unpremultiply=inplace=1' % (W, H), '-f', 'rawvideo', '-pix_fmt', 'rgba', '-'], capture_output=True, check=True).stdout
assert len(raw) == W * H * 4, len(raw)
subprocess.run([FF, '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgba', '-s', '%dx%d' % (W, H), '-i', '-', '-frames:v', '1', '-update', '1', p + '_1x.png'], input=raw, check=True)
data = dxt5(raw, W, H)

o = '// Made by edition/art/pad_screen.py: where the parts and letters of the GamePad\'s screen are in its picture in own.hd.\n'
o += 'enum { %s, PADS };\n' % ', '.join('PAD_' + n[0].replace('PAD_', 'HAS_') for n in P)
o += 'static const struct { uint16_t x, y, w, h; int16_t ox, oy; } kPad[PADS] = {\n' + ''.join('   {%d, %d, %d, %d, %d, %d}, // %s\n' % (t + (n[0],)) for t, n in zip(tab, P)) + '};\n'
o += 'static const struct { float size; uint16_t first, count; } kPadFonts[%d] = {' % len(FONTS)
o += ', '.join('{%g, %d, %d}' % (q[0], [g[0] for g in glyphs].index(f), sum(g[0] == f for g in glyphs)) for f, q in enumerate(FONTS)) + '};\n'
o += 'static const struct { uint16_t code, x, y, ex, ey; uint8_t w, h; float dx, dy, next; } kPadLetters[%d] = {\n' % len(glyphs)
o += ''.join('   {%d, %d, %d, %d, %d, %d, %d, %.2ff, %.2ff, %.2ff},\n' % g[1:] for g in glyphs) + '};\n'
o += '#define PAD_SPACE %.4ff // a space, next to the height of a capital\n' % ((G[' ']['xadvance'] + 2) / 62)
check = zlib.crc32(o.encode())
o += '#define PAD_W %d.0f\n#define PAD_H %d.0f\n#define PAD_CHECK 0x%08Xu // the second "hash" of the picture in own.hd\n' % (W, H, check)
open(TAB, 'w', newline='\n').write(o)

b = open(OWN, 'rb').read(); n, = struct.unpack_from('>I', b, 4); items = []
for i in range(n):
    e = struct.unpack_from('>IIHHHHHHIII', b, 8 + 32 * i)
    if e[0] != 0x57495041: items.append((e[:8], b[e[8]:e[8] + e[9]]))
items.append(((0x57495041, check, 0, 0, W, H, 11, 1), data))
pos = (8 + 32 * len(items) + 63) & ~63; head = b'RHD1' + struct.pack('>I', len(items)); rest = b''
for e, q in items: head += struct.pack('>IIHHHHHHIII', *e, pos + len(rest), len(q), 0); rest += q + b'\0' * (-len(q) % 64)
open(OWN, 'wb').write(head + b'\0' * (pos - len(head)) + rest); print(OWN, len(items), 'pictures', os.path.getsize(OWN))
