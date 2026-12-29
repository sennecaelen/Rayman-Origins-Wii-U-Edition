"""The main menu after the title screen: draws its parts and letters, from the PC version's pictures, into one picture, adds
it to own.hd and writes where everything is to gx_menu_tab.h (port/src/gx_menu.h draws with it). Sizes are in points of
1280x720. After draw.py, banner.py and pack_own.py. usage: menu_screen.py <their folder> <own.hd> <gx_menu_tab.h>"""
import base64, json, os, re, struct, subprocess, sys, zlib
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE, os.path.join(HERE, '..'), os.path.join(HERE, '..', 'hd')]; import anim, dxt, ipk, paths
DRAWN, OWN, TAB = os.path.abspath(sys.argv[1]), sys.argv[2], sys.argv[3]
OUT = os.path.join(DRAWN, 'menu'); os.makedirs(OUT, exist_ok=True)
EDGE, FF, PC = paths.EDGE, paths.FFMPEG, paths.BUNDLE; ix = ipk.index(PC)[0]; C = 'itf_cooked/pc/'; MENU_ID = 0x5749504D
def data(f):
    with open(f, 'rb') as i: return 'data:image/png;base64,' + base64.b64encode(i.read()).decode()
def png(n):
    f = os.path.join(OUT, n + '.png'); k = [k for k in ix if k.endswith(('/' + n + '.tga.ckd', '/' + n + '.png.ckd'))][0]
    with open(f[:-3] + 'dds', 'wb') as o: o.write(ipk.read(PC, ix[k]))
    subprocess.run([FF, '-v', 'error', '-y', '-i', f[:-3] + 'dds', '-vf', 'format=rgba', '-frames:v', '1', '-update', '1', f], check=True)
    return f
def shot(name, w, h, body, z=1):
    p = os.path.join(OUT, name)
    with open(p + '.html', 'w', encoding='utf-8') as o: o.write('<meta charset=utf-8><body style="margin:0;overflow:hidden;background:transparent">' + body)
    subprocess.run([EDGE, '--headless=new', '--disable-gpu', '--hide-scrollbars', '--default-background-color=00000000', '--force-device-scale-factor=%d' % z, '--window-size=%d,%d' % (w, h),
                    '--user-data-dir=' + os.path.join(OUT, 'edge'), '--screenshot=' + p + '.png', 'file:///' + (p + '.html').replace('\\', '/').replace(' ', '%20')], check=True, capture_output=True, timeout=120)
    return p + '.png'

# one frame of an animation of the game, drawn in triangles
JS = '''<canvas id=c width=%d height=%d></canvas><script>const T=%s,P=%s,X=%g,Y=%g,S=%g,G=%g;let im=[],n=0;const g=c.getContext('2d');g.imageSmoothingQuality='high';
T.forEach((u,i)=>{const m=im[i]=new Image;m.onload=()=>{if(++n==T.length)go()};m.src=u});
function tri(m,p,q,r){const W=m.width,H=m.height,a=p[2]*W,b=p[3]*H,c1=q[2]*W,d=q[3]*H,e=r[2]*W,f=r[3]*H,D=(c1-a)*(f-b)-(e-a)*(d-b);if(!D)return;
const A=((q[0]-p[0])*(f-b)-(r[0]-p[0])*(d-b))/D,B=((r[0]-p[0])*(c1-a)-(q[0]-p[0])*(e-a))/D,E=((q[1]-p[1])*(f-b)-(r[1]-p[1])*(d-b))/D,F=((r[1]-p[1])*(c1-a)-(q[1]-p[1])*(e-a))/D;
g.save();g.beginPath();const mx=(p[0]+q[0]+r[0])/3,my=(p[1]+q[1]+r[1])/3;[p,q,r].forEach(v=>{const x=v[0]-mx,y=v[1]-my,l=Math.hypot(x,y)||1;g.lineTo(v[0]+x/l*G,v[1]+y/l*G)});g.clip();g.transform(A,E,B,F,p[0]-A*a-B*b,p[1]-E*a-F*b);g.drawImage(m,0,0);g.restore()}
function go(){for(const [t,Q,al] of P){g.globalAlpha=al;for(let i=0;i+1<Q.length;i++){const v=(r,o)=>[X+r[o]*S,Y-r[o+1]*S,r[o+2],r[o+3]];const a=v(Q[i],0),b=v(Q[i+1],0),d=v(Q[i],4),e=v(Q[i+1],4);tri(im[t],a,b,d);tri(im[t],b,e,d)}}}</script>'''
memo = {}
def banks(path):
    k = C + path[:-3] + 'pbk.ckd'
    if path not in memo: memo[path] = anim.bank(ipk.read(PC, ix[k])) if k in ix else {}
    return memo[path]
def frame(out, folder, skel, clip, f, width, grow):
    """draws it this wide, with 20 around it"""
    rd = lambda n: ipk.read(PC, ix[C + folder + n]); d = rd(clip + '.anm.ckd'); t = anim.lists(d, anim.track(d)); names, P = [], []
    for z, p, rows, al in anim.pose(anim.skeleton(rd(skel + '.skl.ckd')), banks, t, min(f, t.length - 1), 12):
        n = os.path.basename(p)[:-4]
        if al < .02: continue
        if n not in names: names.append(n)
        P.append((names.index(n), [list(r) for r in rows], min(1, al)))
    xs = [v for p in P for r in p[1] for v in (r[0], r[4])]; ys = [v for p in P for r in p[1] for v in (r[1], r[5])]; s = width / (max(xs) - min(xs)); w, h = width + 40, int((max(ys) - min(ys)) * s + 40)
    shot(out, w, h, JS % (w, h, json.dumps([data(png(n)) for n in names]), json.dumps(P), 20 - min(xs) * s, 20 + max(ys) * s, s, grow))
    return w, h
def solid(out, w, h, wipe=''):
    """only its shape, white, with the hairlines between the triangles closed; wipe: a loose bit to leave out"""
    f = '[0]format=rgba,alphaextract%s%s%s[a];color=white:s=%dx%d,format=rgb24[c];[c][a]alphamerge' % (wipe, ',dilation' * 4, ',erosion' * 4, w, h)
    subprocess.run([FF, '-v', 'error', '-y', '-i', os.path.join(OUT, out + '.png'), '-filter_complex', f, '-frames:v', '1', '-update', '1', os.path.join(OUT, out + '_s.png')], check=True)
    return os.path.join(OUT, out + '_s.png')
BUB = 'world/common/ui/bubblemenu/animation/'
SIZE = {}; FILE = {}
def have(n, f): FILE[n] = f; SIZE[n] = struct.unpack('>II', open(f, 'rb').read(24)[16:])
w, h = frame('idle', BUB, 'bubblemenu_squeleton', 'basicbutton_idle', 0, 2400, 1.6); have('idle', solid('idle', w, h))
w, h = frame('over', BUB, 'bubblemenu_squeleton', 'basicbutton_over', 999, 2400, 1.6); have('over', solid('over', w, h, r",drawbox=1390:460:130:115:black:fill,lut=c0='if(lt(val,20),0,val)'"))
frame('logo', 'actor/ui/logo/animation/', 'logo_template1', 'log_swarming', 30, 2400, 1.2); have('logo', os.path.join(OUT, 'logo.png'))
have('banner', os.path.join(DRAWN, 'banner_4x.png') if os.path.exists(os.path.join(DRAWN, 'banner_4x.png')) else os.path.join(DRAWN, 'banner.png')); have('font', png('font02_0'))
print({n: SIZE[n] for n in SIZE})
use = lambda n, s, x, y, f='': '<g transform="scale(%g) translate(%g,%g)"%s><use href="#i_%s"/></g>' % (s, -x, -y, ' filter="url(#%s)"' % f if f else '', n)
G = {}
for l in ipk.read(PC, ix['misc/fonts/font02.fnt']).decode('latin1').splitlines():
    if l.startswith('char '):
        d = {k: int(v) for k, v in re.findall(r'(\w+)=(-?\d+)', l)}; G[chr(d['id'])] = d
def letters(s, x, y, size):
    z = size / 62; x -= sum(G[q]['xadvance'] + 2 for q in s) * z / 2; o = ''
    for q in s:
        d = G[q]; o += '<svg x="%g" y="%g" width="%g" height="%g" viewBox="%d %d %d %d"><use href="#i_font"/></svg>' % (x + d['xoffset'] * z, y + (d['yoffset'] - G['H']['yoffset']) * z, d['width'] * z, d['height'] * z, d['x'], d['y'], d['width'], d['height']); x += (d['xadvance'] + 2) * z
    return '<g filter="url(#key)">%s</g>' % o
def plate(w, h, fill, edge):
    s = ' '.join('%g,%g' % q for q in ((3, -2), (w * .35, 2), (w * .36, 3), (w + 2, 5), (w - 1, h * .55), (w - 5, h * .57), (w + 1, h + 4), (w * .7, h + 2), (w * .69, h - 1), (2, h + 1), (2, h * .4), (-2, h * .38)))
    return '<polygon points="%s" transform="translate(5,8)" opacity=".4"/><polygon points="%s" fill="%s" stroke="%s" stroke-width="5" stroke-linejoin="round"/>' % (s, s, fill, edge)
tint = lambda n, c: '<filter id="%s" x="-5%%" y="-10%%" width="110%%" height="125%%" color-interpolation-filters="sRGB"><feColorMatrix values="0 0 0 0 %g 0 0 0 0 %g 0 0 0 0 %g 0 0 0 1 0"/><feDropShadow dx="0" dy="9" stdDeviation="7" flood-color="#000" flood-opacity=".5"/></filter>' % ((n,) + tuple(int(c[i:i + 2], 16) / 255 for i in (1, 3, 5)))
DEFS = ''.join('<image id="i_%s" width="%d" height="%d" href="%s"/>' % (n, *SIZE[n], data(FILE[n])) for n in SIZE)
DEFS += tint('orange', '#e0600c') + tint('red', '#7a0a0c') + tint('key', '#7a2a00').replace('<feDropShadow dx="0" dy="9" stdDeviation="7" flood-color="#000" flood-opacity=".5"/>', '')
DEFS += '<filter id="drop" x="-10%" y="-10%" width="120%" height="125%" color-interpolation-filters="sRGB"><feDropShadow dx="3" dy="8" stdDeviation="5" flood-color="#000" flood-opacity=".45"/></filter><radialGradient id="mid"><stop stop-color="#fff"/><stop offset="1" stop-color="#fff" stop-opacity="0"/></radialGradient>'
P = []  # name, width, height, the point in it that is placed at x, y, what is drawn (with 0, 0 at that point)
def add(*p): P.append(p)
z = 546 / SIZE['logo'][0]; lh = SIZE['logo'][1] * z
add('LOGO', 566, int(lh) + 24, 283, 8, use('logo', z, SIZE['logo'][0] / 2, 0, 'drop'))
z = 287 / SIZE['banner'][0]; add('BANNER', 300, 88, 150, 6, use('banner', z, SIZE['banner'][0] / 2, 0, 'drop'))
add('OVER', 572, 340, 260, 167, use('over', .232, 1110, 708, 'orange'))
add('IDLE', 462, 96, 222, 46, use('idle', .187, 1177, 234, 'red'))
add('SHADE', 128, 128, 64, 64, '<circle r="62" fill="url(#mid)"/>')
add('PANEL', 804, 466, 12, 12, plate(776, 432, '#730000', '#1a0808'))
for n, t in (('B', 'B'), ('ONE', '1')): add('KEY_' + n, 44, 44, 22, 22, '<circle r="18" fill="#fff" stroke="#3a1a10" stroke-width="3"/>' + letters(t, 0, -10, 20))
add('KEY_L', 60, 44, 30, 22, '<rect x="-26" y="-16" width="52" height="32" rx="10" fill="#fff" stroke="#3a1a10" stroke-width="3"/>' + letters('L', 0, -10, 20))
add('KEY_MINUS', 44, 44, 22, 22, '<circle r="18" fill="#fff" stroke="#3a1a10" stroke-width="3"/><rect x="-9" y="-3" width="18" height="6" rx="2" fill="#7a2a00"/>')
# letters, white, and their edge apart
FONTS = [18, 26, 36]; LETTERS = [(f, c) for f in range(len(FONTS)) for c in sorted(k for k in G if 32 < ord(k) < 127 or 160 < ord(k) < 0x180)]
m_ = lambda f: 5 if f == 0 else 8
cells = [(p[1], p[2], ('p', i)) for i, p in enumerate(P)]
for i, (f, c) in enumerate(LETTERS): z = FONTS[f] / 62; d = G[c]; cells += [(int(d['width'] * z) + 2 * m_(f) + 1, int(d['height'] * z) + 2 * m_(f) + 1, (k, i)) for k in 'fe']
W = 2048; at = {}; x = y = row = 0
for w, h, k in sorted(cells, key=lambda q: (-q[1], -q[0], str(q[2]))):
    if x + w + 2 > W: x, y, row = 0, y + row, 0
    at[k] = (x, y); x += w + 2; row = max(row, h + 2)
H = (y + row + 63) & ~63; body = ''; tab = []; glyphs = []
for i, (n, w, h, ox, oy, s) in enumerate(P): x, y = at['p', i]; tab.append((x, y, w, h, ox, oy)); body += '<svg x="%d" y="%d" width="%d" height="%d" viewBox="%d %d %d %d">%s</svg>' % (x, y, w, h, -ox, -oy, w, h, s)
for f, size in enumerate(FONTS):
    z = size / 62; m = m_(f); fill = edge = ''
    for i, (g, c) in enumerate(LETTERS):
        if g != f: continue
        d = G[c]; a, b = at['f', i], at['e', i]
        cell = lambda q: '<svg x="%g" y="%g" width="%g" height="%g" viewBox="%d %d %d %d"><use href="#i_font"/></svg>' % ((q[0] + m) / z, (q[1] + m) / z, d['width'], d['height'], d['x'], d['y'], d['width'], d['height'])
        fill += cell(a); edge += cell(b); glyphs.append((f, ord(c), a[0], a[1], b[0], b[1], int(d['width'] * z) + 2 * m + 1, int(d['height'] * z) + 2 * m + 1, d['xoffset'] * z - m, (d['yoffset'] - G['H']['yoffset']) * z - m, (d['xadvance'] + 2) * z))
    box = 'filterUnits="userSpaceOnUse" x="0" y="0" width="%g" height="%g" color-interpolation-filters="sRGB"' % (W / z, H / z)
    DEFS += '<filter id="f%d" %s><feColorMatrix values="0 0 0 0 1 0 0 0 0 1 0 0 0 0 1 0 0 0 1 0"/></filter>' % (f, box)
    DEFS += '<filter id="e%d" %s><feGaussianBlur in="SourceAlpha" stdDeviation="%g"/><feComponentTransfer result="s"><feFuncA type="linear" slope="14" intercept="-1"/></feComponentTransfer><feFlood flood-color="#fff"/><feComposite in2="s" operator="in"/></filter>' % (f, box, 4 if size > 20 else 5)  # round, unlike a dilation
    body += '<g transform="scale(%g)"><g filter="url(#f%d)">%s</g><g filter="url(#e%d)">%s</g></g>' % (z, f, fill, f, edge)
print('%d parts, %d letters, %dx%d' % (len(P), len(LETTERS), W, H))
s = shot('menu_sheet', W, H, '<svg width="%d" height="%d"><defs>%s</defs>%s</svg>' % (W, H, DEFS, body), 2)
raw = subprocess.run([FF, '-v', 'error', '-i', s, '-vf', 'format=rgba,premultiply=inplace=1,scale=%d:%d:flags=area,unpremultiply=inplace=1' % (W, H), '-f', 'rawvideo', '-pix_fmt', 'rgba', '-'], capture_output=True, check=True).stdout
assert len(raw) == W * H * 4, len(raw)
packed = dxt.dxt5(raw, W, H)

o = '// Made by edition/art/menu_screen.py: where the parts and letters of the main menu are in its picture in own.hd.\n'
o += 'enum { %s, MENU_PARTS };\n' % ', '.join('MENU_' + n[0] for n in P)
o += 'static const struct { uint16_t x, y, w, h; int16_t ox, oy; } kMenu[MENU_PARTS] = {\n' + ''.join('   {%d, %d, %d, %d, %d, %d}, // %s\n' % (t + (n[0],)) for t, n in zip(tab, P)) + '};\n'
o += 'static const struct { float size; uint16_t first, count; } kMenuFonts[%d] = {' % len(FONTS) + ', '.join('{%g, %d, %d}' % (q, [g[0] for g in glyphs].index(f), sum(g[0] == f for g in glyphs)) for f, q in enumerate(FONTS)) + '};\n'
o += 'static const struct { uint16_t code, x, y, ex, ey; uint8_t w, h; float dx, dy, next; } kMenuLetters[%d] = {\n' % len(glyphs) + ''.join('   {%d, %d, %d, %d, %d, %d, %d, %.2ff, %.2ff, %.2ff},\n' % g[1:] for g in glyphs) + '};\n'
o += '#define MENU_SPACE %.4ff // a space, next to the height of a capital\n' % ((G[' ']['xadvance'] + 2) / 62)
check = zlib.crc32(o.encode())
o += '#define MENU_W %d.0f\n#define MENU_H %d.0f\n#define MENU_CHECK 0x%08Xu // the second "hash" of the picture in own.hd\n' % (W, H, check)
with open(TAB, 'w', newline='\n') as t: t.write(o)
b = open(OWN, 'rb').read(); n, = struct.unpack_from('>I', b, 4); items = []
for i in range(n):
    e = struct.unpack_from('>IIHHHHHHIII', b, 8 + 32 * i)
    if e[0] != MENU_ID: items.append((e[:8], b[e[8]:e[8] + e[9]]))
items.append(((MENU_ID, check, 0, 0, W, H, 11, 1), packed))
pos = (8 + 32 * len(items) + 63) & ~63; head = b'RHD1' + struct.pack('>I', len(items)); rest = b''
for e, q in items: head += struct.pack('>IIHHHHHHIII', *e, pos + len(rest), len(q), 0); rest += q + b'\0' * (-len(q) % 64)
with open(OWN, 'wb') as t: t.write(head + b'\0' * (pos - len(head)) + rest)
print(OWN, len(items), 'pictures', os.path.getsize(OWN))
