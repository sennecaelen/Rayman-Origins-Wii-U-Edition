"""Draws our own HD pictures: the button sheet (1024x512) and the Wii U Pro Controller (1024x1024), as SVG,
turned into PNG by Edge without a window. Places are the Wii textures' own, times four.
usage: draw.py <folder for the svg and png files>"""
import base64, os, struct, subprocess, sys
OUT = os.path.abspath(sys.argv[1]); os.makedirs(OUT, exist_ok=True)
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')); sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'hd')); import ipk, paths
EDGE, FF = paths.EDGE, paths.FFMPEG
K = '#0b0b0b'
# letters as pen strokes around (0,0), about 62 high, a little uneven like the game's
G = {
 'A': 'M-25,31 L-3,-31 L4,-31 L25,31 M-15,11 L16,10', 'B': 'M-17,-31 L-17,31 M-24,-27 L3,-28 C24,-28 24,-3 3,-3 L-16,-2 M3,-3 C29,-3 29,27 3,27 L-24,27',
 'X': 'M-22,-30 L22,30 M21,-31 L-22,31', 'Y': 'M-23,-31 L1,2 L23,-31 M0,0 L-1,32', 'L': 'M-13,-31 L-14,25 L18,24',
 'Z': 'M-22,-25 L20,-26 L-20,25 L23,24', 'R': 'M-17,32 L-17,-27 L2,-27 C25,-27 25,3 2,3 L-15,3 M3,4 L22,32',
 '1': 'M-13,-20 L3,-29 L3,33', '2': 'M-20,-14 C-18,-36 21,-35 19,-11 C17,6 -8,14 -19,26 L23,25', '+': 'M-28,0 L28,0 M0,-28 L0,28', '-': 'M-30,1 L31,-1'}
def g(c, x, y, s=1, w=15.5, sx=1): return '<path d="%s" transform="translate(%g,%g) scale(%g,%g)" fill="none" stroke="%s" stroke-width="%g" stroke-linejoin="miter" stroke-miterlimit="3"/>' % (G[c], x, y, s * sx, s, K, w)
def ring(x, y, r=0): return '<g transform="translate(%g,%g) rotate(%g)"><ellipse rx="70" ry="67" fill="#fff"/><path d="M-56,2 C-57,-31 -30,-53 2,-53 C33,-53 57,-30 56,2 C55,32 30,53 -1,53 C-31,53 -55,33 -56,2 Z" fill="#fff" stroke="%s" stroke-width="10.5"/></g>' % (x, y, r, K)
def btn(c, x, y, r=0, s=1): return ring(x, y, r) + g(c, x, y, s * .96)
def octa(r, f, w, x=0): return '<polygon points="%s" fill="%s" stroke="%s" stroke-width="%g" stroke-linejoin="round"/>' % (' '.join('%g,%g' % p for p in [(x, -r), (.72 * r, -.72 * r), (r, 0), (.72 * r, .71 * r), (0, r), (-.72 * r, .72 * r), (-r, 0), (-.71 * r, -.72 * r)]), f, K if w else 'none', w)
def stick(x, y, dx=0, c=None):
    o = '<g transform="translate(%g,%g)">' % (x, y) + octa(75, '#fff', 0) + octa(66, '#fff', 5.5) + octa(57, '#fff', 3.6)
    if dx: o += '<circle cx="-2" r="47" fill="%s"/>' % K + '<circle cx="%g" r="46" fill="#fff" stroke="%s" stroke-width="4"/><circle cx="%g" r="39" fill="none" stroke="%s" stroke-width="3.4"/>' % (dx * .7, K, dx, K)
    else: o += ''.join('<circle r="%g" fill="none" stroke="%s" stroke-width="3.4"/>' % (r, K) for r in (48, 42, 36))
    return o + '</g>' + (g(c, x, y, .72, 17) if c else '')
def poly(p, f, w): return '<polygon points="%s" fill="%s" stroke="%s" stroke-width="%g" stroke-linejoin="round"/>' % (p, f, K if w else '#fff', w or 17)
R1, R2, R3 = 83, 255, 425
s = [btn('A', 85, R1), btn('Y', 257, R1, 40), btn('B', 429, R1, 200), stick(598, R1), stick(769, R1, 0, 'L'), stick(934, R1, -15),
     btn('A', 85, R2, 90), btn('X', 257, R2, 300)]
p = '378,193 478,190 480,310 470,315 385,320 383,280 379,278'
s += [poly(p, '#fff', 0).replace('17"', '30"'), poly(p, '#fff', 11), g('B', 429, 254, 1.02, 16.5)]
s += ['<ellipse cx="767" cy="258" rx="83" ry="65" fill="#fff"/><path d="M693,256 C692,224 722,203 768,202 C815,202 842,226 841,258 C840,292 812,313 766,313 C722,313 694,292 693,256 Z" fill="#fff" stroke="%s" stroke-width="10"/>' % K, g('Z', 739, 258, 1, 17), g('R', 797, 256, .98, 17)]
p = '901,223 938,219 976,223 986,252 976,286 901,286 890,252'
s += [poly(p, '#fff', 0).replace('17"', '28"'), poly(p, '#fff', 10), g('Z', 938, 255, .66, 17)]
s += [ring(85, R3, 20), '<path d="M85,393 L118,424 L108,424 L107,456 L63,456 L62,424 L52,424 Z" fill="#19c3e8"/><rect x="76" y="429" width="18" height="16" rx="2" fill="#fff"/>',
      btn('+', 257, R3, 70, 1), btn('1', 427, R3, 130), btn('2', 597, R3, 250), btn('-', 766, R3, 10)]
d = 'M912,356 L963,355 L964,400 L1009,401 L1008,451 L963,452 L962,497 L913,496 L912,451 L868,450 L867,402 L911,401 Z'
s += ['<path d="%s" fill="#fff" stroke="#fff" stroke-width="22" stroke-linejoin="round"/><path d="%s" fill="#fff" stroke="%s" stroke-width="8" stroke-linejoin="round"/>' % (d, d, K),
      '<path d="M937,372 L938,394 M937,459 L937,480 M884,426 L905,425 M969,426 L991,427" stroke="%s" stroke-width="6.5" fill="none"/>' % K]
_ix = ipk.index(paths.BUNDLE)[0]; _d = ipk.read(paths.BUNDLE, _ix[[k for k in _ix if k.endswith('/x360_pad_buttons.tga.ckd')][0]])
assert struct.unpack_from('<II', _d, 12) == (256, 512)  # plain BGRA
pc = base64.b64encode(subprocess.run([FF, '-v', 'error', '-f', 'rawvideo', '-pix_fmt', 'bgra', '-s', '512x256', '-i', '-', '-frames:v', '1', '-f', 'image2pipe', '-c:v', 'png', '-pix_fmt', 'rgba', '-'], input=_d[128:128 + 512 * 256 * 4], capture_output=True, check=True).stdout).decode()  # the horn creature: from the PC's sheet
horn = '<svg x="517" y="187" width="154" height="120" viewBox="258 96 82 63" preserveAspectRatio="none"><image width="512" height="256" href="data:image/png;base64,%s"/></svg>' % pc
# a barely uneven line, as if drawn by hand
F = '<filter id="h" x="0" y="0" width="100%%" height="100%%" filterUnits="userSpaceOnUse" primitiveUnits="userSpaceOnUse" color-interpolation-filters="sRGB"><feTurbulence type="fractalNoise" baseFrequency="%g" numOctaves="2" seed="7"/><feDisplacementMap in="SourceGraphic" scale="%g" xChannelSelector="R" yChannelSelector="G"/></filter>'
def svg(w, h, body): return '<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %d %d">%s</svg>' % (w, h, w, h, body)
P = {'wii_pad_buttons': (1024, 512, svg(1024, 512, F % (.018, 6) + '<g filter="url(#h)">' + ''.join(s) + '</g>' + horn))}

D = '#30290f'
def line(d, w=9, f='#fff'): return '<path d="%s" fill="%s" stroke="%s" stroke-width="%g" stroke-linejoin="round" stroke-linecap="round"/>' % (d, f, D, w)
def both(x): return x + '<g transform="translate(1024,0) scale(-1,1)">' + x + '</g>'
def face(x, y, r): return '<circle cx="%g" cy="%g" r="%g" fill="%s"/><circle cx="%g" cy="%g" r="%g" fill="#fff"/>' % (x, y, r, D, x, y + 2.5, r - 6)
def knob(x, y): return '<circle cx="%g" cy="%g" r="84" fill="#fff" stroke="%s" stroke-width="7"/>' % (x, y, D) + '<circle cx="%g" cy="%g" r="64" fill="%s"/><circle cx="%g" cy="%g" r="51" fill="#fff"/><circle cx="%g" cy="%g" r="42" fill="%s"/><circle cx="%g" cy="%g" r="30" fill="#fff"/>' % (x, y + 4, D, x, y + 9, x, y + 9, D, x, y + 13)
half = 'M512,262 C452,262 420,246 362,234 C272,216 196,224 146,284 C92,350 46,560 40,712 C36,806 74,858 130,852 C196,844 236,776 280,716 C308,680 340,666 392,666 L512,666'
body = half + ' L632,666 C684,666 716,680 744,716 C788,776 828,844 894,852 C950,858 988,806 984,712 C978,560 932,350 878,284 C828,224 752,216 662,234 C604,246 572,262 512,262 Z'
q = [both(line('M150,272 C166,214 226,172 304,170 C332,170 346,178 354,192 L372,232 L160,290 Z')),        # ZL / ZR
     both(line('M142,292 C160,232 236,196 322,204 C352,207 372,216 384,240 L372,262 L150,322 Z')),         # L / R
     line(body, 10),
     both(line('M150,306 C204,250 284,246 362,262 C420,274 456,290 512,290', 6, 'none')),                  # edge of the front
     both(line('M74,640 C92,560 128,486 134,408', 6, 'none')), both(line('M286,690 C262,654 226,640 190,650', 6, 'none'))]
q += [knob(262, 372), knob(762, 372)]
c = 'M330,480 L382,480 L382,526 L430,526 L430,578 L382,578 L382,624 L330,624 L330,578 L282,578 L282,526 L330,526 Z'
q += [line(c, 7), '<path d="M330,480 H382 V493 H330 Z M282,526 H330 V538 H282 Z M382,526 H430 V538 H382 Z" fill="%s"/>' % D]
q += [face(668, 494, 35), face(668, 612, 35), face(608, 553, 35), face(728, 553, 35)]
q += [face(446, 430, 19), face(512, 430, 23), face(578, 430, 19), face(512, 520, 16)]
q += ['<rect x="%g" y="596" width="13" height="13" rx="3" fill="%s"/>' % (x, D) for x in (463, 491, 519, 547)]
q += ['<path d="M441,330 L452,364 L464,336 L476,364 L487,330 M500,344 V365 M517,344 V365 M543,330 V352 C543,369 575,369 575,352 V330" fill="none" stroke="%s" stroke-width="8.5" stroke-linejoin="round"/><circle cx="500" cy="332" r="5" fill="%s"/><circle cx="517" cy="332" r="5" fill="%s"/>' % (D, D, D)]
P['icon_classic'] = (1024, 1024, svg(1024, 1024, F % (.009, 9) + '<g filter="url(#h)">' + ''.join(q) + '</g>'))
for n, (w, h, x) in P.items():
    f = os.path.join(OUT, n); open(f + '.svg', 'w').write(x)
    open(f + '.html', 'w').write('<body style="margin:0;background:transparent;overflow:hidden">' + x)
    subprocess.run([EDGE, '--headless=new', '--disable-gpu', '--hide-scrollbars', '--force-device-scale-factor=4', '--default-background-color=00000000', '--window-size=%d,%d' % (w, h), '--user-data-dir=' + os.path.join(OUT, 'edge'), '--screenshot=' + f + '_4x.png', 'file:///' + (f + '.html').replace('\\', '/').replace(' ', '%20')], timeout=50, capture_output=True)
    subprocess.run([FF, '-v', 'error', '-y', '-i', f + '_4x.png', '-vf', 'format=rgba,premultiply=inplace=1,scale=%d:%d:flags=area,unpremultiply=inplace=1' % (w, h), '-frames:v', '1', f + '.png'], check=True)
    print(n, os.path.getsize(f + '.png'))
