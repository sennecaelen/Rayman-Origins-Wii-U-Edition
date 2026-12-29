"""The Dream menu, the achievements, the online screens and the music page: draws all their parts into one picture and puts it in
own.hd. Writes gx_dream_tab.h. The small pictures of the levels are in edition/media. Sizes are in points of 1280x720.
usage: dream_screen.py <own.hd to change> <gx_dream_tab.h>"""
import base64, math, os, struct, subprocess, sys, zlib
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE, os.path.join(HERE, '..'), os.path.join(HERE, '..', 'hd')]; import paths
import design as D, menus as M, award_texts, dxt, songs
from design import plate, el, cup, ray, glo, crop, bar, badge
OWN, TAB = sys.argv[1:3]; FF = paths.FFMPEG; MEDIA = os.path.join(paths.ROOT, 'edition', 'media')
def media(n):
    f = os.path.join(MEDIA, n + '.jpg')
    if not os.path.isfile(f): return ''
    with open(f, 'rb') as i: return 'data:image/jpeg;base64,' + base64.b64encode(i.read()).decode()
P = []
def add(n, w, h, ox, oy, s): P.append((n, w, h, ox, oy, s))
def tile(n, w, h, colour, seed, pic):
    o = plate(0, 0, w, h, colour, seed) + '<radialGradient id="dt%d"><stop stop-color="#fff" stop-opacity=".32"/><stop offset="1" stop-color="#fff" stop-opacity="0"/></radialGradient><ellipse cx="%g" cy="%g" rx="%g" ry="%g" fill="url(#dt%d)"/>' % (seed, w / 2, h * .38, w * .42, h * .42, seed)
    add(n, w + 24, h + 28, 12 + w // 2, 12 + h // 2, '<g transform="translate(%d,%d)">%s<g filter="url(#art)">%s</g></g>' % (-(w // 2), -(h // 2), o, pic))
add('BACK', 1280, 720, 0, 0, D.back(1280, 720))
NOTE = '<g transform="translate(%g,%g) scale(%g)"><path d="M-22,30 V-34 L34,-46 V18" fill="none" stroke="#3a1a10" stroke-width="19" stroke-linejoin="round" stroke-linecap="round"/><path d="M-22,-18 L34,-30" stroke="#3a1a10" stroke-width="22"/><g stroke="#3a1a10" stroke-width="9"><ellipse cx="-35" cy="32" rx="17" ry="13" transform="rotate(-18 -35 32)"/><ellipse cx="21" cy="20" rx="17" ry="13" transform="rotate(-18 21 20)"/></g><g fill="#fff"><ellipse cx="-35" cy="32" rx="17" ry="13" transform="rotate(-18 -35 32)"/><ellipse cx="21" cy="20" rx="17" ry="13" transform="rotate(-18 21 20)"/><path d="M-22,30 V-34 L34,-46 V18" fill="none" stroke="#fff" stroke-width="8" stroke-linejoin="round"/><path d="M-22,-28 L34,-40" stroke="#fff" stroke-width="13"/></g></g>'
M.PIC['Muziek'] = lambda x, y, s: NOTE % (x, y, s / 118); M.COL['Muziek'] = '#3f8f2e'
# Miiverse: our own drawing, a balloon that laughs
TALK = '<g transform="translate(%g,%g) scale(%g)"><path d="M-46,-6 C-46,-34 -24,-46 2,-46 C32,-46 48,-30 48,-6 C48,20 30,32 4,32 C-2,32 -8,31 -13,30 C-20,40 -30,46 -42,48 C-36,40 -33,32 -33,23 C-42,16 -46,6 -46,-6 Z" fill="#fff6dc" stroke="#3a1a10" stroke-width="7" stroke-linejoin="round"/><g fill="#3a1a10"><ellipse cx="-14" cy="-14" rx="5.5" ry="9"/><ellipse cx="17" cy="-14" rx="5.5" ry="9"/></g><path d="M-22,4 Q2,28 26,4 Z" fill="#c8321e" stroke="#3a1a10" stroke-width="5" stroke-linejoin="round"/></g>'
M.PIC['Miiverse'] = lambda x, y, s: TALK % (x, y, s / 104); M.COL['Miiverse'] = '#6fa51c'
T7 = ('Voortgang', 'Achievements', 'Muziek', 'Miiverse', 'Spelers', 'Besturing', 'Taal', 'Online') # TAB_* of mainmenu.h
def tiles(n, names, w, h, pic=1): # of the title screen, of the GamePad
    for i, k in enumerate(names): tile('%s%d' % (n, i), w, h, M.COL[k], i + 1, M.PIC[k](w / 2, h * .35 - (h < 175) * 2, h * (.52 if h > 175 else .46)) if pic else '')
    add(n + 'SEL', w + 40, h + 46, 20 + w // 2, 20 + h // 2, '<g transform="translate(%d,%d)">%s</g>' % (-(w // 2), -(h // 2), plate(-7, -7, w + 14, h + 14, M.Y, 2, '#5a1a00', 4)))
TT = ('Spelen', 'Online', 'Achievements', 'Opties') # their pictures apart: they move
tiles('TITLE', TT, 272, 170, 0)
for i, k in enumerate(TT): add('TPIC%d' % i, 120, 120, 60, 60, '<g filter="url(#art)">%s</g>' % M.PIC[k](0, 0, 86))
tiles('PAD', T7, 198, 184)
add('PADBUTTON', 242, 76, 12, 12, plate(0, 0, 218, 50, M.OR, 4, '#5a1a00', 4))
add('SMALL', 194, 68, 97, 34, '<g transform="translate(-85,-22)">%s</g>' % plate(0, 0, 170, 44, '#730000', 3))
add('SMALLSEL', 208, 84, 104, 42, '<g transform="translate(-85,-22)">%s</g>' % plate(-6, -6, 182, 56, M.Y, 3, '#5a1a00', 4))
add('STRIP', 1280, 104, 0, 0, '<rect width="1280" height="104" fill="#3a0505" opacity=".92"/>')
add('DUSK', 1280, 234, 0, 0, '<linearGradient id="dn" x2="0" y2="1"><stop stop-color="#0b2a28" stop-opacity="0"/><stop offset=".16" stop-color="#0b2a28"/><stop offset="1" stop-color="#061a19"/></linearGradient><rect width="1280" height="234" fill="url(#dn)"/>')
for i, k in enumerate(T7):
    add('TAB%d' % i, 202, 114, 12, 12, plate(0, 0, 178, 88, M.COL[k], i, '#1a0808', 4))
    add('ICON%d' % i, 64, 64, 32, 32, '<g filter="url(#art)">%s</g>' % M.PIC[k](0, 0, 46))
add('TABOFF', 202, 90, 12, 12, plate(0, 0, 178, 64, '#730000', 1, '#1a0808', 2))
# to draw with on the GamePad: three pens, a rubber, back one line, all gone
PEN = '<g transform="rotate(45)" stroke="#3a1a10" stroke-width="4" stroke-linejoin="round"><rect x="-8" y="-40" width="16" height="50" fill="#f2b01e"/><rect x="-8" y="-46" width="16" height="10" fill="#e0527a"/><path d="M-8,10 L0,28 L8,10 Z" fill="#fff6dc"/></g>'
TOOLS = ['<g transform="translate(12,-10) scale(.9)">%s</g><circle cx="-26" cy="26" r="%g" fill="#1a0808"/>' % (PEN, r) for r in (3, 6, 10)] + [
    '<g transform="rotate(-28)" stroke="#3a1a10" stroke-width="4" stroke-linejoin="round"><rect x="-34" y="-16" width="68" height="32" rx="5" fill="#fff6dc"/><path d="M-6,-16 H29 Q34,-16 34,-11 V11 Q34,16 29,16 H-6 Z" fill="#e0527a"/></g>',
    '<path d="M-24,-6 H8 Q28,-6 28,10 Q28,26 8,26 H-8" fill="none" stroke="#3a1a10" stroke-width="16" stroke-linecap="round"/><path d="M-10,-30 L-36,-6 L-10,18 Z" fill="#fff6dc" stroke="#3a1a10" stroke-width="5" stroke-linejoin="round"/><path d="M-20,-6 H8 Q28,-6 28,10 Q28,26 8,26 H-8" fill="none" stroke="#fff6dc" stroke-width="8" stroke-linecap="round"/>',
    '<g stroke-linecap="round"><path d="M-24,-24 L24,24 M24,-24 L-24,24" stroke="#3a1a10" stroke-width="20"/><path d="M-24,-24 L24,24 M24,-24 L-24,24" stroke="#fff6dc" stroke-width="10"/></g>']
for i, q in enumerate(TOOLS): tile('M_TOOL%d' % i, 116, 104, '#6fa51c' if i < 4 else '#d9772a', i + 1, '<g transform="translate(58,52)">%s</g>' % q)
add('M_TOOLSEL', 156, 146, 78, 74, '<g transform="translate(-58,-52)">%s</g>' % plate(-7, -7, 130, 118, M.Y, 2, '#5a1a00', 4))
add('M_LOGO', 256, 256, 128, 128, '<g filter="url(#art)">%s</g>' % M.PIC['Miiverse'](0, 0, 194)) # large, on the page Miiverse
add('CARD', 880, 296, 12, 12, plate(0, 0, 856, 268, M.CR, 1))
add('MEDAL', 60, 60, 30, 30, D.med(6, 0, 0, 50)); add('TOOTH', 60, 60, 30, 30, D.gem(0, 0, 52, 8))
for i, c in enumerate(('#2e9e5b', '#d9772a', '#e0527a', '#2673b8', '#7a62c0')):
    o = '10,11 80,8 152,10 151,48 153,84 60,82 9,85' if i & 1 else '9,9 90,11 152,8 153,84 88,82 10,85 11,46'
    add('WORLD%d' % i, 186, 214, 12, 12, plate(0, 0, 162, 186, c, i + 1) + '<clipPath id="wc%d"><polygon points="%s"/></clipPath><image href="%s" x="7" y="6" width="148" height="80" clip-path="url(#wc%d)"/><polygon points="%s" fill="none" stroke="#1a0808" stroke-width="3" stroke-linejoin="round"/>' % (i, o, media('world%d' % i), i, o))
add('CLOSED', 186, 214, 12, 12, plate(0, 0, 162, 186, '#3c5a5c', 5) + '<g filter="url(#art)">%s</g>' % crop('node_a', 290, 78, 334, 117, 81, 52, 60))
for n, w in (('ROW', 760), ('LEFT', 500), ('RIGHT', 246)):
    add(n, w + 24, 100, 12, 12, plate(0, 0, w, 72, '#730000', 2)); add(n + 'SEL', w + 40, 116, 20, 20, plate(-7, -7, w + 14, 86, M.Y, 2, '#5a1a00', 4))
FACES = (('rayman', 'a1'), ('globox', 'a1'), ('teensy', 'a1'), ('teensy', 'a2'), ('rayman', 'a2'), ('rayman', 'a3'), ('globox', 'a2'), ('globox', 'a3'), ('teensy', 'a3'), ('teensy', 'a4'), ('teensy', 'a5'), ('teensy', 'a6'), ('teensy', 'a7')) # in the order of kCharacters
# where each is in its picture of 256x256, with all of its hat, and how large it becomes
BOX = {'rayman': (58, 72, 204, 246, 62), 'globox': (34, 62, 219, 241, 62), 'teensy': (46, 100, 240, 241, 66), 'teensy_a1': (68, 120, 240, 241, 60), 'teensy_a3': (2, 46, 252, 243, 80), 'teensy_a4': (23, 86, 239, 241, 70), 'teensy_a5': (4, 60, 248, 241, 80), 'teensy_a7': (10, 98, 241, 243, 74)}
for i, (n, c) in enumerate(FACES): a, b, d, e, z = BOX.get(n + '_' + c, BOX[n]); add('FACE%d' % i, 92, 76, 46, 38, crop('ui_bar_%s_%s' % (n, c), a, b, d, e, 0, 0, z, px=1))
def head(c, size, name): # Rayman's without his shoulders: larger
    x, y, w, h = 86, 72, 118, 132; f = size / h
    q = ' '.join('%g,%g' % ((58 + u - x - w / 2) * f, (72 + v - y - h / 2) * f) for u, v in ((20, -2), (150, -2), (150, 134), (80, 130), (64, 126), (48, 112), (20, 112)))
    return '<clipPath id="hd%s"><polygon points="%s"/></clipPath><g clip-path="url(#hd%s)">%s</g>' % (name, q, name, crop('ui_bar_rayman_' + c, x, y, x + w, y + h, 0, 0, size, px=1))
# and as large as in the lists: two pixels for each on the screen, so that none is skipped
for s, w, h, k in (('M', 78, 64, .84), ('T', 58, 48, .63)):
    for i, (n, c) in enumerate(FACES): a, b, d, e, z = BOX.get(n + '_' + c, BOX[n]); add('FACE_%s%d' % (s, i), w, h, w // 2, h // 2, head(c, z * k * .9, s + c) if n == 'rayman' else crop('ui_bar_%s_%s' % (n, c), a, b, d, e, 0, 0, z * k, px=1))
add('GLOBE', 280, 280, 140, 140, M.globe(0, 0, 3))
add('DREAMBUTTON', 424, 120, 12, 12, plate(0, 0, 400, 92, M.COL['Achievements'], 4))
add('HEAD', 584, 98, 12, 12, plate(0, 0, 560, 72, '#730000', 0))
add('ELECTOON', 84, 84, 42, 42, el(0, 0, 70, -8)); add('ELECTOON_S', 36, 36, 18, 18, el(0, 0, 29, -8))
add('CUP', 84, 84, 42, 42, cup(0, 0, 72, -8))
add('COUNT', 370, 98, 12, 12, plate(0, 0, 346, 72, '#730000', 4))
add('DETAIL', 1238, 150, 12, 12, plate(0, 0, 1212, 122, '#f4e6c0', 2))
add('BAR', 304, 30, 2, 2, bar(0, 0, 300, 26, 0))
add('FILL', 64, 24, 2, 2, '<rect width="60" height="20" rx="10" fill="url(#gold)"/>') # round, as the bar: gx_menu.h keeps the ends as they are
add('HALO', 200, 200, 100, 100, '<circle r="98" fill="url(#halo)"/>')
add('LIGHT', 480, 780, 240, 610, M.light(0, 0, 260, 520))
add('NOTICE', 526, 108, 12, 12, plate(0, 0, 500, 80, '#730000', 0))
add('SPARK', 16, 16, 8, 8, '<circle r="6" fill="#fff07a"/>')
for n, t in (('A', 'A'), ('B', 'B'), ('ONE', '1'), ('TWO', '2'), ('L', 'L'), ('R', 'R'), ('PLUS', '+')): add('HINT_' + n, 44, 44, 22, 22, M.key(t, 0, 0))
add('HINT_MINUS', 44, 44, 22, 22, '<circle r="17" fill="#fff" stroke="#3a1a10" stroke-width="3"/><rect x="-9" y="-3" width="18" height="6" rx="2" fill="#7a2a00"/>')
for i in range(36): add('DONE%d' % i, 146, 152, 73, 80, badge(i, 0, 0, 114, 1))
for i in range(36): add('OPEN%d' % i, 146, 152, 73, 80, badge(i, 0, 0, 114, 0))
# The online screens (gx_online.h)
def panel(n, w, h, colour, seed, edge='#1a0808', sw=3, more=''): add(n, w + 24, h + 28, 12, 12, plate(0, 0, w, h, colour, seed, edge, sw) + more)
def chosen(n, w, h, seed=2): add(n, w + 44, h + 48, 20, 20, plate(-7, -7, w + 14, h + 14, M.Y, seed, '#5a1a00', 4))
panel('O_HEAD', 620, 72, M.RED, 0); panel('O_WHO', 366, 72, M.RED, 4); panel('O_ROOM', 420, 72, M.RED, 0); panel('O_KIND', 268, 72, M.RED, 2); panel('O_LEVEL', 476, 120, M.CR, 1)
panel('O_TILE', 470, 112, M.RED, 1); panel('O_TILEON', 470, 112, '#d8481f', 0); chosen('O_TILESEL', 470, 112, 0)
panel('O_LIST', 694, 508, M.CR, 1); chosen('O_LISTSEL', 646, 62, 1)
for n, c in (('O_ON', '#fff8e2'), ('O_OFF', '#e6d8b2')): add(n, 650, 66, 2, 2, '<rect width="646" height="62" rx="8" fill="%s"/>' % c)
for n, c, k in (('O_GREEN', '#2e9e5b', 0), ('O_GREY', '#8a7a66', 1), ('O_BLUE', '#2877c9', 2)): panel(n, 146, 36, c, k, '#1a0808', 2)
for n, c in (('O_DOTON', '#37b24d'), ('O_DOTOFF', M.GREY)): add(n, 24, 24, 12, 12, M.dot(0, 0, c))
panel('O_ROW', 1192, 114, M.CR, 1); panel('O_REDROW', 1192, 114, M.RED, 2); chosen('O_ROWSEL', 1192, 114, 1)
panel('O_PICKED', 342, 64, M.Y, 1); panel('O_PICK', 342, 64, '#4a0808', 2); panel('O_OPEN', 500, 84, '#2e9e5b', 3, '#1a0808', 4); chosen('O_OPENSEL', 500, 84, 3)
for i, c in enumerate(M.C4):
    panel('O_NAME%d' % i, 276, 66, c, i); panel('O_STEP%d' % i, 260, 140, c, i, '#1a0808', 4); add('O_POINT%d' % i, 24, 20, 12, 2, '<path d="M-9,1 H9 L0,13 Z" fill="%s" stroke="#1a0808" stroke-width="2.5" stroke-linejoin="round"/>' % c)
    add('O_TAG%d' % i, 208, 44, 4, 6, plate(0, 0, 196, 31, c, i, '#1a0808', 2.5))
panel('O_EMPTY', 276, 66, '#3c5a5c', 3); panel('O_READY', 120, 36, '#2e9e5b', 0, '#1a0808', 2); panel('O_NOTYET', 120, 36, '#4a0808', 1, '#1a0808', 2)
add('O_SHADOW', 204, 40, 102, 20, '<ellipse rx="100" ry="18" opacity=".3"/>')
add('O_FREE', 124, 124, 62, 62, '<circle r="56" fill="#0d4a45" stroke="#ffe2a0" stroke-width="4" stroke-dasharray="14 10"/>')
add('O_BUBBLE', 126, 102, 63, 45, M.bubble(0, 0, ''))
for i, q in enumerate((D.crop('heart_a', 0, 3, 285, 218, 0, 0, 56), D.L(0, 0, 58), el(0, 0, 52, -8), D.fist(0, 0, 54), D.gem(0, 0, 50, 8))): add('O_EMO%d' % i, 68, 68, 34, 34, q)
for i in range(4): add('O_BARS%d' % i, 36, 30, 3, 25, M.bars(0, 0, i))
add('O_GLOBE', 60, 60, 30, 30, M.globe(0, 0, .62)); add('O_HEADS', 104, 72, 52, 36, M.heads(0, 0, 60))
panel('O_INVITE', 446, 118, M.RED, 0); panel('O_WAIT', 700, 330, M.CR, 1); panel('O_CARD', 290, 84, M.CR, 1); panel('O_ADD', 250, 104, '#2877c9', 2); panel('O_WON', 620, 84, M.RED, 0)
# Each at the size it is shown: a stretched button is blurred and its edges are not equally thick
panel('O_KEYON', 124, 124, M.Y, 0, '#1a0808', 4); panel('O_KEY', 124, 124, '#4a0808', 2, '#1a0808', 4); panel('O_PICKED3', 224, 64, M.Y, 1); panel('O_PICK3', 224, 64, '#4a0808', 2)
add('O_UP', 52, 36, 26, 18, '<path d="M-19,11 L0,-11 L19,11 Z" fill="#730000" stroke="#1a0808" stroke-width="4" stroke-linejoin="round"/>'); add('O_DOWN', 52, 36, 26, 18, '<path d="M-19,-11 L0,11 L19,-11 Z" fill="#730000" stroke="#1a0808" stroke-width="4" stroke-linejoin="round"/>')
panel('O_WAITING', 600, 36, '#730000', 0); panel('O_WHY', 600, 66, '#730000', 0)
for i, c in enumerate('ABCDEFGHJKLMNPQRSTUVWXYZ23456789'): add('O_LETTER%d' % i, 84, 84, 42, 12, D.write(c, 0, 0, 58, '#ffffff', None, .5)) # of a room's code; white, coloured by the game
add('O_DIM', 16, 16, 0, 0, '<rect width="16" height="16" fill="#052a2c"/>')
add('O_LUM', 52, 52, 26, 26, D.L(0, 0, 44)); add('O_HIT', 40, 40, 20, 20, D.fist(0, 0, 32)); add('O_BUB', 40, 40, 20, 20, D.bub(0, 0, 30))
for i in range(64):
    q = media('level%02d' % i); add('O_PIC%d' % i, 168, 98, 4, 4, '<rect width="160" height="90" fill="#0a2a26"/>' + ('<image href="%s" width="160" height="90"/>' % q if q else '') + '<rect width="160" height="90" rx="2" fill="none" stroke="#1a0808" stroke-width="4"/>')
# The music page: a cover for each song, out of a recording of a level, large and for the list; a record; and what moves while it plays
DEF = '<linearGradient id="cvs" x2="1" y2="1"><stop stop-color="#fff" stop-opacity=".34"/><stop offset=".38" stop-color="#fff" stop-opacity=".05"/><stop offset=".39" stop-color="#fff" stop-opacity="0"/></linearGradient><linearGradient id="cvd" x2="0" y2="1"><stop offset=".6" stop-opacity="0"/><stop offset="1" stop-opacity=".55"/></linearGradient>'
def sleeve(i, s, art, colour): # a square of s: its picture, a back of colour on the left, some light on it
    e = s / 264
    o = DEF + '<rect x="%g" y="%g" width="%g" height="%g" opacity=".35"/>' % (4 * e, 6 * e, s, s) + art
    if s > 100: o += '<rect width="%g" height="%g" fill="url(#cvd)"/><path d="M0,%g L%g,%g V%g H0 Z" fill="%s" stroke="#1a0808" stroke-width="2"/>' % (s, s, s * .84, s, s * .9, s, colour) + NOTE % (s * .92, s * .8, .3)
    return o + '<rect width="%g" height="%g" fill="%s"/><rect width="%g" height="%g" fill="url(#cvs)"/><rect width="%g" height="%g" fill="none" stroke="#1a0808" stroke-width="%g"/>' % (9 * e, s, colour, s, s, s, s, 4 if s > 100 else 2.5)
TINT = ('#2e9e5b', '#d9772a', '#d8481f', '#2877c9', '#8a4bc4', '#4a4a66')
def tint(level): return TINT[0 if level < 15 else 1 if level < 29 else 2 if level < 40 else 3 if level < 51 else 4 if level < 63 else 5]
OWN_ART = '<radialGradient id="cvo"><stop stop-color="#ffd86a"/><stop offset="1" stop-color="#c8401a"/></radialGradient><rect width="264" height="264" fill="url(#cvo)"/>' + ''.join('<path d="M132,120 L%g,%g L%g,%g Z" fill="#fff" opacity=".14"/>' % (132 + 260 * math.cos(a), 120 + 260 * math.sin(a), 132 + 260 * math.cos(a + .26), 120 + 260 * math.sin(a + .26)) for a in [k * math.pi / 6 for k in range(12)]) + ray(136, 124, 148)
cover = [('<svg width="264" height="264">%s</svg>' % OWN_ART, '#730000')] + [('<image href="%s" width="264" height="264"/>' % media('song_' + k), tint(c[0])) for k, _, c, _ in songs.SONGS]
for i, (a, c) in enumerate(cover): add('COVER%d' % i, 276, 276, 4, 4, '<svg x="-4" y="-4" width="276" height="276" viewBox="-4 -4 276 276">%s</svg>' % sleeve(i, 264, a, c))
for i, (a, c) in enumerate(cover): add('THUMB%d' % i, 64, 64, 3, 3, sleeve(i, 56, '<g transform="scale(%g)">%s</g>' % (56 / 264, a), c))
add('RECORD', 236, 236, 118, 118, '<circle r="115" fill="#17141c" stroke="#050308" stroke-width="3"/>' + ''.join('<circle r="%d" fill="none" stroke="#fff" stroke-opacity="%g"/>' % (r, .05 + .05 * (r % 3)) for r in range(48, 113, 5)) + '<path d="M0,0 L-34,-108 A113,113 0 0 1 12,-112 Z M0,0 L34,108 A113,113 0 0 1 -12,112 Z" fill="#fff" opacity=".13"/><circle r="40" fill="#d8481f" stroke="#050308" stroke-width="2"/><path d="M-28,-14 A31,31 0 0 1 28,-14" fill="none" stroke="#ffd21f" stroke-width="6"/><circle cy="20" r="6" fill="#ffd21f"/><circle r="6" fill="#0a0a0a"/>')
add('BEAT', 12, 32, 6, 32, '<rect x="-5" y="-31" width="10" height="30" rx="3" fill="#ffd21f" stroke="#5a1a00" stroke-width="2"/>')
# How fine a part is kept: what moves, turns or is shown larger would be blurred at one pixel for each point
def fine(n):
    k = n.rstrip('0123456789')
    return 2 if k in ('FACE', 'FACE_M', 'FACE_T', 'ELECTOON', 'ELECTOON_S', 'O_HEADS', 'O_BARS', 'TAB', 'TABOFF', 'ICON') or n.startswith('HINT_') else 1.5 if k in ('CUP', 'THUMB', 'M_LOGO', 'RECORD', 'BEAT', 'TPIC', 'O_GLOBE', 'O_EMO', 'O_BUBBLE', 'O_FREE', 'O_LUM', 'O_HIT', 'O_BUB', 'O_TAG', 'O_POINT', 'O_LETTER', 'O_UP', 'O_DOWN', 'O_DOTON', 'O_DOTOFF') else 1
W = 2048
for q in P: assert q[1] * fine(q[0]) % 1 == 0 == q[2] * fine(q[0]) % 1, q[0]
SIZE = [(i, int(q[1] * fine(q[0])), int(q[2] * fine(q[0]))) for i, q in enumerate(P)]
def pack(order): # each as high up as it fits, holes too; free: the largest empty rectangles, which overlap
    at = {}; top = 0; free = [(0, 0, W + 2, 1 << 20)]
    for i, w, h in sorted(SIZE, key=order):
        w = (w + 3) & ~1; h = (h + 3) & ~1
        y, x = min((f[1], f[0]) for f in free if f[2] - f[0] >= w and f[3] - f[1] >= h)
        at[i] = (x, y); top = max(top, y + h); X, Y = x + w, y + h; new = []; cut = []
        for f in free:
            if f[0] >= X or f[2] <= x or f[1] >= Y or f[3] <= y: new.append(f); continue
            cut += [g for g in ((f[0], f[1], x, f[3]), (X, f[1], f[2], f[3]), (f[0], f[1], f[2], y), (f[0], Y, f[2], f[3])) if g[2] - g[0] > 8 and g[3] - g[1] > 8]
        cut = list(set(cut))
        inside = lambda a, b: a != b and a[0] >= b[0] and a[1] >= b[1] and a[2] <= b[2] and a[3] <= b[3]
        free = new + [a for a in cut if not any(inside(a, b) for b in cut) and not any(inside(a, b) for b in new)]
    return top, at
top, at = min((pack(o) for o in (lambda q: (-q[2], -q[1], q[0]), lambda q: (-q[1], -q[2], q[0]), lambda q: (-q[1] * q[2], q[0]), lambda q: (-q[1] - q[2], q[0]), lambda q: (-max(q[1:]), -min(q[1:]), q[0]))), key=lambda q: q[0])
Hh = (top + 63) & ~63; assert Hh <= 8192; print(len(P), 'parts', W, Hh)
body = ''.join('<svg x="%d" y="%d" width="%d" height="%d" viewBox="%d %d %d %d">%s</svg>' % (*at[i], w * fine(n), h * fine(n), -ox, -oy, w, h, s) for i, (n, w, h, ox, oy, s) in enumerate(P))
class Sub: # design.py's own drawing, but see-through
    @staticmethod
    def run(args, **kw):
        f = D.H + '/dream_sheet.html'; s = open(f, encoding='utf-8').read().replace('background:#17262a', 'background:transparent'); open(f, 'w', encoding='utf-8').write(s)
        return subprocess.run(args[:2] + ['--default-background-color=00000000'] + args[2:], **kw)
D.subprocess = Sub; D.out('dream_sheet', W, Hh, body, 2); png = D.H + '/dream_sheet.png'
raw = subprocess.run([FF, '-v', 'error', '-i', png, '-vf', 'format=rgba,premultiply=inplace=1,scale=%d:%d:flags=area,unpremultiply=inplace=1' % (W, Hh), '-f', 'rawvideo', '-pix_fmt', 'rgba', '-'], capture_output=True, check=True).stdout
assert len(raw) == W * Hh * 4, len(raw)
packed = dxt.dxt5(raw, W, Hh)
o = '// Made by edition/art/dream_screen.py: where the parts of the Dream menu and the achievements are in their picture in own.hd.\nenum { %s, DREAM_PARTS };\n' % ', '.join('DP_' + p[0] for p in P)
o += 'static const struct { uint16_t x, y, w, h; int16_t ox, oy; float fine; } kDream[DREAM_PARTS] = {\n' + ''.join('   {%d, %d, %d, %d, %d, %d, %g}, // %s\n' % (*at[i], *p[1:5], fine(p[0]), p[0]) for i, p in enumerate(P)) + '};\n'
check = zlib.crc32(o.encode() + packed)
o += '#define DREAM_W %d.0f\n#define DREAM_H %d.0f\n#define DREAM_CHECK 0x%08Xu // the second "hash" of the picture in own.hd\n' % (W, Hh, check) + award_texts.table()
open(TAB, 'w', encoding='utf-8', newline='\n').write(o)
def read(f):
    b = open(f, 'rb').read(); n, = struct.unpack_from('>I', b, 4)
    return [(e[:8], b[e[8]:e[8] + e[9]]) for e in (struct.unpack_from('>IIHHHHHHIII', b, 8 + 32 * i) for i in range(n))]
DREAM_ID = 0x4452454D
items = [i for i in read(OWN) if i[0][0] != DREAM_ID] + [((DREAM_ID, check, 0, 0, W, Hh, 11, 1), packed)]
pos = (8 + 32 * len(items) + 63) & ~63; head = b'RHD1' + struct.pack('>I', len(items)); rest = b''
for e, q in items: head += struct.pack('>IIHHHHHHIII', *e, pos + len(rest), len(q), 0); rest += q + b'\0' * (-len(q) % 64)
open(OWN, 'wb').write(head + b'\0' * (pos - len(head)) + rest); print(OWN, len(items), 'pictures', os.path.getsize(OWN))
