"""bones.py <out>: bones.bin, how the skeletons of Rayman, Globox and the Teensies stand in every frame of the online menu's clips
(lobby.py), out of the user's own game. The workshop makes the clips of a downloaded skin with it (port/src/ws_skin.h)."""
import sys, os, re, struct
H = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, H)
import preview as P, anim
src = open(H + '/lobby.py', encoding='utf-8').read(); env = {}; exec(src[src.index('DANCE = '):src.index('\nwii = {}')], env); CLIPS = env['CLIPS']
def family(fam):
    B, order = P.skel(fam); at = {i: k for k, i in enumerate(order)}; o = struct.pack('>II', len(B), len(CLIPS[fam]))
    for i in order: o += struct.pack('>Iif', B[i].id, at[B[i].up] if B[i].up >= 0 else -1, B[i].dyn[3])  # parents first
    for name, first, last, step, back in CLIPS[fam]:
        t = P.track(fam, name); assert not t.moves; fr = list(range(first, last + 1, step)); o += struct.pack('>HHHH', len(fr), (back - first) // step, 60 // step, 0)
        for f in fr:
            use = ([l for g, l in t.bml if g <= f][-1:] or [t.bml[0][1]])[0]; u = []
            for tex, tid in use:
                m = re.fullmatch(fam + r'_([a-z])\d+\.tga', os.path.basename(t.tex.get(tex) or ''))
                if m: u.append((ord(m[1]) - 97, tid))
            o += struct.pack('>I', len(u)) + b''.join(struct.pack('>II', *q) for q in u)
            for i in order:
                _, _, _, _, x, y, ang, z, sx, sy, al = B[i].dyn; ps, pn, zs, zn = t.bone[i] if i < len(t.bone) else (0, 0, 0, 0)
                if pn:
                    a, px, py, qx, qy = anim.between(t.pas[ps:ps + pn], f, 5); k = 1 / 32768
                    ang += a * k * t.angle; x += px * k * t.pos; y += py * k * t.pos; sx *= qx * k * t.scale; sy *= qy * k * t.scale
                if zn: q = anim.between([(e[0], e[1], e[2]) for e in t.zal[zs:zs + zn]], f, 2); z += q[0]; al += q[1] / 255
                o += struct.pack('>7f', x, y, ang, z, sx, sy, al)
    return o
f = [family(x) for x in ('rayman', 'globox', 'teensy')]; p = [16, 16 + len(f[0]), 16 + len(f[0]) + len(f[1])]
open(sys.argv[1], 'wb').write(b'RBN1' + struct.pack('>3I', *p) + b''.join(f)); print([len(x) >> 10 for x in f], 'KB')
