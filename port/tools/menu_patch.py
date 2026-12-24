"""Add "Controls" and "Language" buttons and their pages to Rayman Origins' pause menus, for the Wii U port.

The menu pages are scenes in menus_WII.ipk. This copies the archive and adds new versions of a few scenes behind
its end, where the archive's index then points:
 - the pause pages (levels, world map, home) get two more buttons, made from their own buttons
 - "menuplay", "menumain" and "menustart", pages the Wii version loads but never shows (it has its own menuplaywii,
   menumainwii and menustart_wii), become the Controls page, the Players page behind it, and behind that the page to
   switch players on and off
 - "menuback", which nothing opens, becomes the Language page
The texts are added by loc_patch.py; src/controls.c does what the buttons say. Everything comes from the player's
own file. The result goes to sd:/rayman/mods/menus_WII.ipk (used instead of the disc file).

usage: menu_patch.py <original menus_WII.ipk> <output menus_WII.ipk>
"""
import struct
import sys

SCENES = 'itf_cooked/wii/scene/menus/'
PAGE, PLAYERS, SWITCHES, LANGUAGE = 'menuplay', 'menumain', 'menustart', 'menuback'
SCREEN = 900.0  # height the positions are in
ACTOR = bytes.fromhex('97ca628b')
# button ids and texts, also in src/controls.c
OPEN, T_OPEN, T_BACK = 0x57550000, 9100, 9101
OPEN_LANGUAGE, T_LANGUAGE = 0x5755000F, 9104
BACK = ('wiiu_back', 0x57550005, T_BACK, '')
PAGES = [  # name, distance between the buttons, buttons: name, id, text, page it opens
    (PAGE, 0.09, [('wiiu_jump', 0x57550001, 9110, ''), ('wiiu_buttons', 0x57550002, 9120, ''), ('wiiu_rumble', 0x57550003, 9130, ''),
                  ('wiiu_players', 0x57550004, 9102, PLAYERS), BACK]),
    (PLAYERS, 0.076, [('wiiu_player%d' % (i + 1), 0x57550006 + i, 9200 + 10 * i, '') for i in range(4)] +
     [('wiiu_switches', 0x5755000A, 9103, SWITCHES), BACK]),
    (SWITCHES, 0.09, [('wiiu_switch%d' % (i + 1), 0x5755000B + i, 9240 + 10 * i, '') for i in range(4)] + [BACK]),
    (LANGUAGE, 0.07, [('wiiu_language%d' % (i + 1), 0x57550010 + i, 9300 + i, '') for i in range(6)] + [BACK]),
]

src, dst = sys.argv[1:3]
d = bytearray(open(src, 'rb').read())
assert d[:4] == b'\x50\xec\x12\xba', 'not an .ipk archive'
base, = struct.unpack_from('>I', d, 12)
count, = struct.unpack_from('>I', d, 0x2C)
index = {}
p = 0x30
for _ in range(count):
    n, size, packed, _t = struct.unpack_from('>IIIQ', d, p)
    at = p
    off, = struct.unpack_from('>Q', d, p + 20)
    p += 20 + 8 * n
    k, = struct.unpack_from('>I', d, p)
    index[d[p + 4:p + 4 + 2 * k].decode('utf-16-be')] = (at, n, size, packed, base + off)
    p += 4 + 2 * k


def scene(name):
    at, n, size, packed, off = index[SCENES + name + '.isc.ckd']
    assert n == 1 and not packed, name
    b = bytes(d[off:off + size])
    parts = b.split(ACTOR)
    head, actors = parts[0], [ACTOR + a for a in parts[1:]]
    assert struct.unpack('>I', head[-4:])[0] == len(actors), name + ': another version of the game'
    return head[:-4], actors


def store(name, head, actors):
    b = head + struct.pack('>I', len(actors)) + b''.join(actors)
    while len(d) % 32: d.append(0)
    at = index[SCENES + name + '.isc.ckd'][0]
    struct.pack_into('>I', d, at + 4, len(b))
    struct.pack_into('>Q', d, at + 20, len(d) - base)
    d.extend(b)


def text(s):
    return struct.pack('>I', len(s)) + s.encode('ascii')


class Button:
    """A menu button: an actor whose first component is a menu item"""

    def __init__(self, b):
        self.b = b
        p = 36  # after class, id, position, angle and scale
        for skip in (24, 0, 0):  # name, folder, file; after the name two empty fields and the box
            k, = struct.unpack_from('>I', b, p)
            p += 4 + k + skip
        self.item = p + 4 + 12 + 4  # after the file's code, three fields with the number of components, its class
        self.ry, = struct.unpack_from('>f', b, self.item + 4)
        q = self.item + 8
        v = []
        for kind in 'siss':  # name, id, page, page it opens
            k, = struct.unpack_from('>I', b, q)
            v.append(b[q + 4:q + 4 + k].decode('ascii') if kind == 's' else k)
            q += 4 + (k if kind == 's' else 0)
        self.name, self.id, self.page, self.opens = v
        zero, self.first, one, self.line = struct.unpack_from('>4I', b, q)
        assert zero == 0 and self.first < 2 and one == 1, 'another version of the game'
        self.end = q + 16

    @staticmethod
    def is_one(b):
        return b'button' in b[40:60]

    def make(self, ry, new=None):
        """The button at another height (0 to 1); new: (number, name, id, page, opens, first, text)"""
        b = self.b
        if new:
            num, name, ident, page, opens, first, line = new
            k, = struct.unpack_from('>I', b, 36)
            actor = b[:8] + struct.pack('>I', 0x57550000 + num) + b[12:36] + text('button@wiiu%d' % num) + b[40 + k:self.item]
        else:
            name, ident, page, opens, first, line = self.name, self.id, self.page, self.opens, self.first, self.line
            actor = b[:self.item]
        actor = actor[:16] + struct.pack('>f', ry * SCREEN) + actor[20:]
        return (actor + b[self.item:self.item + 4] + struct.pack('>f', ry) + text(name) + struct.pack('>I', ident) + text(page) + text(opens) +
                struct.pack('>4I', 0, first, 1, line) + b[self.end:])


def heights(n, middle, step):
    return [middle + (i - (n - 1) / 2) * step for i in range(n)]


num = 0
for name, step in (('pause/menupause', 0.09), ('pause/menuworldmap', 0.108), ('pause/menuhomemap', 0.108)):
    head, actors = scene(name)
    old = sorted((Button(a) for a in actors if Button.is_one(a)), key=lambda b: b.ry)
    rest = [a for a in actors if not Button.is_one(a)]
    num += 1
    middle = (old[0].ry + old[-1].ry) / 2
    ys = heights(len(old) + 2, middle, step)
    new = old[0].make(ys[1], (num, 'wiiu_controls', OPEN, old[0].page, PAGE, 0, T_OPEN))
    new2 = old[0].make(ys[2], (4 + num, 'wiiu_language', OPEN_LANGUAGE, old[0].page, LANGUAGE, 0, T_LANGUAGE))
    buttons = [old[0].make(ys[0]), new, new2] + [b.make(y) for b, y in zip(old[1:], ys[3:])]
    store(name, head, buttons + rest)
    print('menu_patch: %s: %d buttons' % (name, len(buttons)))

_, actors = scene('pause/menuworldmap')
like = Button(next(a for a in actors if Button.is_one(a)))
rest = [a for a in actors if not Button.is_one(a)]
for n, (page, step, items) in enumerate(PAGES):
    head, _ = scene('mainmenu/' + page)
    buttons = [like.make(y, (0x10 * (n + 1) + i, name, ident, page, opens, int(i == 0), line))
               for i, ((name, ident, line, opens), y) in enumerate(zip(items, heights(len(items), 0.512, step)))]
    store('mainmenu/' + page, head, buttons + rest)
    print('menu_patch: %s: %d buttons' % (page, len(buttons)))
open(dst, 'wb').write(d)
print('menu_patch: %d bytes' % len(d))
