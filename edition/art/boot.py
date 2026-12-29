"""Draws the pictures the Wii U shows for the game: tv.png and drc.png while it starts, icon.png in its menu. From the PC
version's own logo and characters, in front of the jungle of the title screen (edition/media/title.jpg, a recording).
After banner.py and menu_screen.py. usage: boot.py <their folder>"""
import io, os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE, os.path.join(HERE, '..'), os.path.join(HERE, '..', 'hd')]
import anim, ipk, preview as P
from PIL import Image, ImageDraw, ImageFilter
OUT = os.path.abspath(sys.argv[1]); PICS = {}

def picture(path):
    """a texture of the game, by its path"""
    if path not in PICS:
        k = [k for k in P.ix if k.endswith('/' + os.path.basename(path) + '.ckd')][0]
        PICS[path] = Image.open(io.BytesIO(ipk.read(P.PC, P.ix[k]))).convert('RGBA')
    return PICS[path]

def triangle(to, pic, p, z):
    """one triangle of a picture onto to: p has (x, y, u, v) three times"""
    w, h = pic.size; (a, b, c, d), (e, f, g, i), (j, k, l, m) = p
    c, g, l = c * w, g * w, l * w; d, i, m = d * h, i * h, m * h
    D = (e - a) * (k - b) - (j - a) * (f - b)
    if abs(D) < 1e-6: return
    # from the place on the screen to the place in the picture
    A, B = ((g - c) * (k - b) - (l - c) * (f - b)) / D, ((l - c) * (e - a) - (g - c) * (j - a)) / D
    E, F = ((i - d) * (k - b) - (m - d) * (f - b)) / D, ((m - d) * (e - a) - (i - d) * (j - a)) / D
    mx, my = (a + e + j) / 3, (b + f + k) / 3; q = []
    for x, y in ((a, b), (e, f), (j, k)): r = max(((x - mx) ** 2 + (y - my) ** 2) ** .5, 1); q.append((x + (x - mx) / r * z, y + (y - my) / r * z))
    x0, y0 = int(min(v[0] for v in q)) - 1, int(min(v[1] for v in q)) - 1; x1, y1 = int(max(v[0] for v in q)) + 2, int(max(v[1] for v in q)) + 2
    x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, to.width), min(y1, to.height)
    if x1 <= x0 or y1 <= y0: return
    n = pic.transform((x1 - x0, y1 - y0), Image.AFFINE, (A, B, c + A * (x0 - a) + B * (y0 - b), E, F, d + E * (x0 - a) + F * (y0 - b)), Image.BICUBIC)
    mask = Image.new('L', n.size, 0); ImageDraw.Draw(mask).polygon([(x - x0, y - y0) for x, y in q], fill=255)
    return n, mask, (x0, y0)

def figure(who, clip, frame, height):
    """a character in a frame of one of its animations, this high"""
    big = height * 2; t = P.track(who, clip); parts = [(p, [list(r) for r in rows]) for z, p, rows, al in anim.pose(P.skel(who), P.banks, t, min(frame, t.length - 1), 12) if al > .02]
    xs = [v for p in parts for r in p[1] for v in (r[0], r[4])]; ys = [v for p in parts for r in p[1] for v in (r[1], r[5])]
    s = big / (max(ys) - min(ys)); w, h = int((max(xs) - min(xs)) * s) + 40, big + 40; X, Y = 20 - min(xs) * s, 20 + max(ys) * s
    all = Image.new('RGBA', (w, h))
    for path, rows in parts:
        pic = picture(path); one = Image.new('RGBA', (w, h)); v = lambda r, o: (X + r[o] * s, Y - r[o + 1] * s, r[o + 2], r[o + 3])
        for i in range(len(rows) - 1):
            a, b, c, d = v(rows[i], 0), v(rows[i + 1], 0), v(rows[i], 4), v(rows[i + 1], 4)
            for tri in ((a, b, c), (b, d, c)):
                r = triangle(one, pic, tri, 1.5)
                if r: one.paste(r[0], r[2], r[1])
        all.alpha_composite(one)
    all = all.crop(all.getbbox()); return all.resize((round(all.width * height / all.height), height), Image.LANCZOS)

def shadow(to, im, x, y, dx, dy, blur, strength):
    s = Image.new('L', to.size, 0); s.paste(im.getchannel('A'), (round(x + dx), round(y + dy))); s = s.filter(ImageFilter.GaussianBlur(blur)).point(lambda v: int(v * strength))
    to.paste((4, 22, 20), (0, 0), s); to.alpha_composite(im, (round(x), round(y)))

def wide(f, w):
    im = Image.open(os.path.join(OUT, f)).convert('RGBA'); im = im.crop(im.getbbox()); return im.resize((w, round(im.height * w / im.width)), Image.LANCZOS)

W, H = 1280, 720; jungle = Image.open(os.path.join(HERE, '..', 'media', 'title.jpg')).convert('RGBA')
tv = jungle.resize((W * 2, H * 2), Image.LANCZOS)  # drawn twice as large
rayman, globox = figure('rayman', 'cine_pw_posingend_02', 40, 740), figure('globox', 'cine_pw_posingend', 40, 700)
shadow(tv, globox, 1235, 725, 10, 26, 18, .5); shadow(tv, rayman, 1740, 40, 10, 26, 18, .5)
logo = wide('menu/logo.png', 1270); name = wide('banner_4x.png', 690)
shadow(tv, logo, 90, 200, 8, 20, 14, .55); shadow(tv, name, 90 + (logo.width - name.width) // 2 - 20, 200 + logo.height - 84, 6, 14, 10, .5)
tv = tv.convert('RGB'); tv.resize((W, H), Image.LANCZOS).save(os.path.join(OUT, 'tv.png')); tv.resize((854, 480), Image.LANCZOS).save(os.path.join(OUT, 'drc.png'))

# the icon: Rayman's face from the side, on white with soft rings
S = 1024; icon = Image.new('RGBA', (S, S), (255, 255, 255, 255)); d = ImageDraw.Draw(icon)
d.ellipse((90, 60, 1000, 970), fill=(226, 232, 236, 255)); d.ellipse((190, 160, 900, 870), fill=(255, 255, 255, 255)); d.ellipse((300, 270, 790, 760), fill=(238, 242, 244, 255)); icon = icon.filter(ImageFilter.GaussianBlur(5))
all = figure('rayman', 'stand', 0, 1857); r = Image.new('RGBA', (all.width + 800, all.height + 800)); r.paste(all, (400, 400))
r = r.rotate(-13, Image.BICUBIC, center=(1712, 791)).crop((1712 - 640, 791 - 480, 1712 - 640 + S, 791 - 480 + S))  # his head a bit forward
shadow(icon, r, 0, 0, 6, 16, 14, .25)
icon.convert('RGB').resize((128, 128), Image.LANCZOS).save(os.path.join(OUT, 'icon.png'))
print('boot pictures and icon: tv.png, drc.png, icon.png')
