"""Reads the game's animations (.skl skeleton, .pbk pieces of a picture, .anm movement, as cooked for Origins on the PC)
and works out where every piece is in a frame, as AnimationSkeleton/AnimationTrack/AnimationDraw of the game do."""
import math, re, struct, sys, os

class R:
    def __init__(s, d, p=0): s.d, s.p = d, p
    def u32(s, n=None): v = struct.unpack_from('>%dI' % (n or 1), s.d, s.p); s.p += 4 * (n or 1); return v[0] if n is None else v
    def f(s, n=None): v = struct.unpack_from('>%df' % (n or 1), s.d, s.p); s.p += 4 * (n or 1); return v[0] if n is None else v
    def u8(s): s.p += 1; return s.d[s.p - 1]
    def keys(s):
        a = s.u32(s.u32()) if struct.unpack_from('>I', s.d, s.p)[0] else (s.u32(), ())[1]
        n = s.u32(); return a, (s.u32(n) if n else ())

class Bone: pass
def bones(r):
    out = []
    for _ in range(r.u32()):
        b = Bone(); b.ptr, b.id, b.flag = r.u32(), r.u32(), r.u8(); n = r.u32(); b.points = r.u32(n) if n else (); b.parent = r.u32(); out.append(b)
    n = r.u32(); assert n == len(out), (n, len(out))
    for b in out: b.dyn = r.f(11)
    return out

def skeleton(d):
    r = R(d); assert r.u32() == 11
    ids, _ = r.keys(); refs, _ = r.keys(); b = bones(r); at = {q.ptr: i for i, q in enumerate(b)}
    for q in b: q.up = at.get(q.parent, -1)
    order, seen = [], set()
    while len(order) < len(b):
        n = len(order)
        for i, q in enumerate(b):
            if i not in seen and (q.up < 0 or q.up in seen): order.append(i); seen.add(i)
        assert len(order) > n
    return b, order

def bank(d):
    """{template id: (ratio, bones, points, patches, the picture's width / height)}: v is measured in widths"""
    r = R(d); assert r.u32() == 13; r.u32(); shape = r.f(); ids, ix = r.keys(); out = {}; ts = []
    for _ in range(r.u32()):
        r.keys(); ratio = r.f(); bs = bones(r); at = {b.ptr: b for b in bs}; pts = {}; pat = []
        for _ in range(r.u32()):
            p, i = r.u32(), r.u32(); v = r.f(4); b = r.u32(); pts[p] = (v, at[b], r.f(4))
        for _ in range(r.u32()):
            r.u32(); r.u32(); n = r.u8(); pat.append([pts[q] for q in r.u32(n)])
        ts.append((ratio, bs, pts, pat, shape))
    for k, i in zip(ids, ix): out[k] = ts[i]
    return out

class Track: pass
def track(d):
    r = R(d); t = Track(); t.version, t.length = r.u32(), r.f(); t.bml = []
    for _ in range(r.u32()): f = r.f(); n = r.u32(); q = r.u32(2 * n) if n else (); t.bml.append((f, list(zip(q[::2], q[1::2]))))
    t.poly = r.u32() if t.version != 0x1a else 0
    t.pas = []
    for _ in range(r.u32()): t.pas.append(struct.unpack_from('>H5h', d, r.p)); r.p += 12
    t.zal = []
    for _ in range(r.u32()): t.zal.append(struct.unpack_from('>Hfhf', d, r.p)); r.p += 12
    t.moves = 0
    t.angle, t.pos, t.scale = r.f(3); t.lists = r.p
    return t

def lists(d, t):
    r = R(d, t.lists); r.u32(); n = r.u32()
    t.bone = [struct.unpack_from('>4H', d, r.p + 8 * i) for i in range(n)]
    # the pictures: {id: path}
    p = d.index('.skl'.encode('utf-16-be'), r.p) + 8; r = R(d, p); ids, ix = r.keys(); s = []
    for _ in range(r.u32()): r.u32(); n = r.u32(); n *= 2; s.append(d[r.p:r.p + n].decode('utf-16-be')); r.p += n
    t.tex = {k: s[i] for k, i in zip(ids, ix)}
    return t

def between(k, f, n):
    """the values of keys k at frame f"""
    if f <= k[0][0]: return k[0][1:]
    if f >= k[-1][0]: return k[-1][1:]
    i = max(i for i in range(len(k)) if k[i][0] <= f); a, b = k[i], k[i + 1]; u = (f - a[0]) / (b[0] - a[0])
    return [x + (y - x) * u for x, y in zip(a[1:], b[1:])]

STEPS = 4
def pose(skel, banks, t, frame, steps=STEPS):
    """[(z, picture's path, [(ax, ay, au, av, bx, by, bu, bv)...])]: strips from curve a to curve b, y up, back to front"""
    B, order = skel; n = len(B); w = [None] * n
    for i in order:
        b = B[i]; _, _, _, length, x, y, ang, z, sx, sy, alpha = b.dyn
        ps, pn, zs, zn = t.bone[i] if i < len(t.bone) else (0, 0, 0, 0)
        if pn:
            a, px, py, qx, qy = between(t.pas[ps:ps + pn], frame, 5); k = 1 / 32768
            ang += a * k * t.angle; x += px * k * t.pos; y += py * k * t.pos; sx *= qx * k * t.scale; sy *= qy * k * t.scale
        if zn:
            q = between([(e[0], e[1], e[2]) for e in t.zal[zs:zs + zn]], frame, 2); z += q[0]; alpha += q[1] / 255
        w[i] = [x, y, ang, z, sx, sy, alpha, length]
    # lengths are those of the pieces in use; which: the last list at or before this frame
    use = [l for f, l in t.bml if f <= frame][-1:] or [t.bml[0][1]]; pieces = []
    at = {b.id: i for i, b in enumerate(B)}
    for tex, tid in use[0]:
        path = t.tex.get(tex)
        q = banks(path).get(tid) if path else None
        if not q: continue
        pieces.append((path, q))
        for b in q[1]:
            if b.id in at: w[at[b.id]][7] = q[0] * b.dyn[3]
    g = [None] * n
    for i in order:
        x, y, ang, z, sx, sy, alpha, L = w[i]; u = B[i].up
        if u >= 0:
            X, Y, A = g[u][:3]; lx, ly = (x + w[u][7]) * w[u][4], y * w[u][5]; c, s = math.cos(A), math.sin(A)
            x, y, ang = X + lx * c + ly * s, Y + ly * c - lx * s, A + ang
        elif not t.moves: x = y = 0  # ComputeBonesFromLocalToWorld: where the figure is comes from the actor
        g[i] = (x, y, ang)
    out = []
    for path, (ratio, bs, pts, pat, shape) in pieces:
        P = {}
        for k, (uv, b, l) in pts.items():
            i = at.get(b.id)
            if i is None: P[k] = None; continue
            x, y, ang = g[i]; _, _, _, z, sx, sy, alpha, L = w[i]; y = -y
            ax, ay = math.cos(ang) * L * sx, math.sin(ang) * L * sx; m = 1 if sx * sy >= 0 else -1
            nx, ny = -ay * m, ax * m; k2 = abs(ratio * sy / (L * sx)) if L * sx else 0
            vx, vy = ax * l[2] + nx * l[3], ay * l[2] + ny * l[3]; h = math.hypot(vx, vy) or 1  # the length of the axis falls out
            P[k] = (x + ax * l[0] + nx * l[1] * k2, y + ay * l[0] + ny * l[1] * k2, vx / h, vy / h, uv, z, alpha, m < 0)
        ids = {id(v): k for k, v in pts.items()}
        for p in pat:
            q = [P[ids[id(v)]] for v in p]
            if len(q) != 4 or None in q: continue
            def curve(p0, p1, way, flip):
                d = math.hypot(p1[0] - p0[0], p1[1] - p0[1]) / 2 * way * (-1 if flip else 1); e = math.hypot(p1[4][0] - p0[4][0], p1[4][1] - p0[4][1]) / 2 * way
                c = [(p0[0], p0[1]), (p0[0] - p0[3] * d, p0[1] + p0[2] * d), (p1[0] + p1[3] * d, p1[1] - p1[2] * d), (p1[0], p1[1])]
                a, b = p0[4], p1[4]; v = [(a[0], a[1]), (a[0] - a[3] * e * UVW, a[1] + a[2] * e * UVW), (b[0] + b[3] * e * UVW, b[1] - b[2] * e * UVW), (b[0], b[1])]
                o = []
                for i in range(steps + 1):
                    u = i / steps; k = ((1 - u) ** 3, 3 * u * (1 - u) ** 2, 3 * u * u * (1 - u), u ** 3)
                    o.append(tuple(sum(k[j] * c[j][a] for j in range(4)) for a in (0, 1)) + tuple(sum(k[j] * v[j][a] for j in range(4)) * (shape if a else 1) for a in (0, 1)))
                return o
            f = q[0][7]; a, b = curve(q[0], q[2], WAY, f), curve(q[1], q[3], -WAY, f)
            out.append((sum(v[5] for v in q), path, [x + y for x, y in zip(a, b)], sum(v[6] for v in q) / 4))
    out.sort(key=lambda o: o[0])
    return out
WAY, UVW = -1, -1
