"""Makes lobby.bin: the characters of the online menu, standing, in their own pose, four dances, the dance at a freed cage, and Rayman's peace sign, from the user's own game
(gx_lobby.h draws them with the HD textures). usage: lobby.py <textures.hd> <disc/files folder> <out>
Big-endian: 'RLB1', characters; each: id, pictures, clips, then per picture its hash in textures.hd, and per clip: frames,
frame to go back to, frames a second, 0; the place of each frame. A frame: pieces; each piece: picture, alpha, 2 x 5 points x, y, u, v."""
import glob, os, re, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE, os.path.join(HERE, '..'), os.path.join(HERE, '..', 'hd')]; import ipk, anim, pack
import preview as P
HD, DISC, OUT = sys.argv[1:4]; C = 'itf_cooked/pc/'
WHO = [(0xB223CCE9, 'rayman', 'rayman'), (0x25470236, 'globox', 'globox'), (0xE4C24A87, 'teensy', 'teensy'), (0x33DA5C7A, 'teensy', 'teensy_mago'), (0x3222498E, 'rayman', 'rayman_a2'), (0xDD4A3107, 'rayman', 'rayman_a3'),
       (0x91E347D6, 'globox', 'globox_a2'), (0xED913B65, 'globox', 'globox_a3'), (0xC935346D, 'teensy', 'teensy_a3'), (0xBF748AC5, 'teensy', 'teensy_a4'), (0x4C48ED29, 'teensy', 'teensy_a5'), (0x3CC3E54D, 'teensy', 'teensy_a6'), (0x8783D7D0, 'teensy', 'teensy_a7')]
# clip: animation, first and last frame, step, frame to go back to at the end
DANCE = tuple((a, 0, 58, 2, 0) for a in ('cine_dance02', 'cine_dance04', 'cine_dance05')) # on the podium
CLIPS = {'rayman': (('stand', 0, 118, 2, 0), ('cine_dance_poaseend', 0, 236, 2, 72), *DANCE, ('cine_dance03_mid', 0, 58, 2, 0), ('cine_lumsdance', 0, 58, 2, 0), ('yeah_cage', 0, 86, 2, 44)), 'globox': (('stand', 0, 118, 2, 0), ('cine_dance_final_pose', 0, 256, 2, 90), *DANCE, ('cine_dance03', 0, 58, 2, 0), ('cine_lumsdance', 0, 58, 2, 0)), 'teensy': (('stand', 0, 118, 2, 0), ('cine_dance_posend', 0, 202, 2, 70), *DANCE, ('cine_dance03', 0, 58, 2, 0), ('cine_lumsdance', 0, 58, 2, 0))}

wii = {}
for f in sorted(glob.glob(os.path.join(DISC, '*_WII.ipk'))):
    for n, e in ipk.index(f)[0].items():
        m = re.search(r'/((?:rayman|globox|teensy)_[a-i]\d+)\.tga\.ckd$', n)
        if m and ('playablecharacter' in n or 'friendly/teensy' in n): wii.setdefault(m[1], (f, e))
h = open(HD, 'rb').read(8 + 32 * 4000); hd = {}
for i in range(struct.unpack_from('>I', h, 4)[0]): a, b = struct.unpack_from('>II', h, 8 + 32 * i); hd[a, b] = i
def hash_of(path):
    n = os.path.basename(path)[:-4]
    if n not in wii: return None
    f, e = wii[n]; d = ipk.read(f, e); y, x = struct.unpack_from('>II', d, 12); s = x * y // 2; half = (len(d) - 128) // 2
    k = tuple(pack.fnv(q) for q in (d[128:128 + s], d[128 + half:128 + half + s]))
    return k[0] if k in hd else None

def costume(who, act):
    """{picture's id: picture} as this costume has them"""
    d = ipk.read(P.PC, P.ix[C + ('world/1_jungleworld/friendly/teensy/' if who == 'teensy' else 'actor/playablecharacter/%s/' % who) + act + '.act.ckd']); out = {}
    for m in re.finditer(rb'(....)\0\0\0([\x10-\x60])', d, re.S):
        a = m.end(); n = m[2][0]; p = d[a:a + n]
        if not re.fullmatch(rb'[a-z0-9_/]+/', p): continue
        k, = struct.unpack_from('>I', d, a + n); q = d[a + n + 4:a + n + 4 + k]
        if k < 60 and q.endswith(b'.tga'): out.setdefault(struct.unpack('>I', m[1])[0], (p + q).decode())
    return out

out = b'RLB1' + struct.pack('>I', len(WHO)); size = 0
for id_, who, act in WHO:
    change = costume(who, act); tex, clips = [], []
    for name, first, last, step, back in CLIPS[who]:
        t = P.track(who, name); mine = {k: change.get(k, v) for k, v in t.tex.items()}; old, t.tex = t.tex, mine; frames = []
        for f in range(first, last + 1, step):
            o = b''; n = 0
            for z, path, rows, al in anim.pose(P.skel(who), P.banks, t, f):
                al = max(0, min(255, round(al * 255)))
                if al < 4: continue
                if path not in tex: tex.append(path)
                n += 1; o += struct.pack('>BB', tex.index(path), al)
                for r in rows: o += struct.pack('>hhHHhhHH', *(max(-32768, min(32767, round(v * 8192))) if i % 4 < 2 else max(0, min(65535, round(v * 65535))) for i, v in enumerate(r)))
            frames.append(struct.pack('>HH', n, 0) + o + b'\0' * (-len(o) % 4))
        t.tex = old; clips.append((frames, (back - first) // step, 60 // step))
    hashes = [hash_of(p) for p in tex]
    print('%08x %-12s %s, %s pieces' % (id_, act, ', '.join(os.path.basename(p)[:-4] + ('' if k else ' NOT IN HD') for p, k in zip(tex, hashes)), max(struct.unpack_from('>H', f)[0] for c in clips for f in c[0])))
    out += struct.pack('>IHH', id_, len(tex), len(clips)) + b''.join(struct.pack('>I', k or 0) for k in hashes)
    for frames, back, fps in clips:
        out += struct.pack('>HHHH', len(frames), back, fps, 0); p = 0
        for f in frames: out += struct.pack('>I', p); p += len(f)
        out += struct.pack('>I', p) + b''.join(frames)
open(OUT, 'wb').write(out); print(OUT, len(out))
