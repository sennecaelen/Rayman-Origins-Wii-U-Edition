"""music.pcm: the music of the online menu, the Dream menu and the music page, from the user's own game (PC): songs.py says which; the first
is the characters' own dance, for the podium. Writes music_tab.h too. usage: music.py <out>
Big-endian: 'RMU2', tunes; each: where it begins, where it goes back to, its end, in frames after the head of 1024 bytes; then 16 bits stereo, 32 kHz."""
import array, math, re, os, struct, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE, os.path.join(HERE, '..'), os.path.join(HERE, '..', 'hd')]; import ipk, paths, preview as P, songs
FF = paths.FFMPEG; TMP = os.path.join(paths.WORK, 'sound'); os.makedirs(TMP, exist_ok=True)
names = {n.rsplit('/', 1)[1][:-8]: n for n in P.ix if n.endswith('.wav.ckd')}
def raw(name):
    d = ipk.read(P.PC, P.ix[names[name]]); return d[d.index(b'RIFF'):]
def pcm(blobs, k=0):  # one after another before the rate is changed: the joins stay whole
    fs = []
    for i, b in enumerate(blobs): fs.append(os.path.join(TMP, 'm%d_%02d.wav' % (k, i))); open(fs[-1], 'wb').write(b)
    cmd = [FF, '-v', 'error'] + [x for f in fs for x in ('-i', f)] + ['-filter_complex', ''.join('[%d]' % i for i in range(len(fs))) + 'concat=n=%d:v=0:a=1,aresample=32000' % len(fs), '-ac', '2', '-f', 's16le', '-']
    return array.array('h', subprocess.run(cmd, capture_output=True, check=True).stdout)
def samples(b): # a wav of 16 bits, stereo, 48 kHz
    at = 12
    while at < len(b) - 8:
        t = b[at:at + 4]; n, = struct.unpack_from('<I', b, at + 4)
        if t == b'fmt ': assert struct.unpack_from('<HHI', b, at + 8) == (1, 2, 48000) and struct.unpack_from('<H', b, at + 22) == (16,)
        if t == b'data': a = array.array('h', b[at + 8:at + 8 + min(n, len(b) - at - 8) // 4 * 4]); return a
        at += 8 + n + (n & 1)
SOFT = 288 # 6 ms: the pieces do not begin where the one before stopped, which ticks. The difference is taken away, and comes back in this time
def soft(k): return .5 + .5 * math.cos(math.pi * k / SOFT)
def clamp(v): return max(-32768, min(32767, int(round(v))))
def joined(first, again): # the pieces after each other without a tick, also from the end to where it goes back to; at 32 kHz
    o = array.array('h'); back = 0
    for i, b in enumerate(first + again):
        a = samples(b)
        if i == len(first): back = len(o) // 2
        if o:
            for c in (0, 1):
                off = 1.5 * o[c - 2] - .5 * o[c - 4] - a[c]
                for k in range(SOFT): a[2 * k + c] = clamp(a[2 * k + c] + off * soft(k))
        o += a
    for c in (0, 1): # the end towards the place it goes back to
        off = o[2 * back + c] - (1.5 * o[c - 2] - .5 * o[c - 4])
        for k in range(SOFT): o[c - 2 - 2 * k] = clamp(o[c - 2 - 2 * k] + off * soft(k))
    n = len(o) // 2; before = o[2 * (n - 960):] if not back else o[:0]; tail = o[2 * back:2 * (back + 960)] # around it: what the ear gets there, for the change of rate
    r = subprocess.run([FF, '-v', 'error', '-f', 's16le', '-ar', '48000', '-ac', '2', '-i', '-', '-af', 'aresample=32000:filter_size=64', '-f', 's16le', '-'], input=(before + o + tail).tobytes(), capture_output=True, check=True).stdout
    skip = len(before) // 2 * 2 // 3; w = array.array('h', r)[2 * skip:2 * (skip + n * 2 // 3)]; return w, back * 2 // 3
def rms(a): s = a[::7]; return (sum(v * v for v in s) / len(s)) ** .5
def level(a, want): # as loud as the others, without clipping
    g = min(want / rms(a), 30000 / max(max(a), -min(a))); a = array.array('h', (int(v * g) for v in a)); a.byteswap(); return a, g
def song(k):
    key, patterns, _, _ = songs.SONGS[k]; first, again = [], []
    for p in patterns:
        found = sorted(n for n in names if re.fullmatch(p.lstrip('+'), n)); assert found or 'intro' in p or 'outro' in p, (key, p)
        (first if p[0] == '+' else again).extend(found)
    w, back = joined([raw(n) for n in first], [raw(n) for n in again]); a = w[:2 * back]; b = w[2 * back:]; w, g = level(w, 2300)
    f = os.path.join(TMP, 'song%d.raw' % k); open(f, 'wb').write(w.tobytes()); print('%-10s %2d+%2d pieces, %5.1f + %5.1f s, volume x%.2f' % (key, len(first), len(again), len(a) / 64000, len(b) / 64000, g), flush=True); return len(a) // 2, len(w) // 2
if __name__ == '__main__':
    if len(sys.argv) == 3: print(song(int(sys.argv[2]))); sys.exit()
    from concurrent.futures import ThreadPoolExecutor
    def run(k): r = subprocess.run([sys.executable, __file__, sys.argv[1], str(k)], capture_output=True, text=True); assert r.returncode == 0, r.stderr; print(r.stdout.splitlines()[0]); return eval(r.stdout.splitlines()[-1])
    with ThreadPoolExecutor(6) as pool: size = list(pool.map(run, range(len(songs.SONGS))))
    tune, voice = pcm([raw('oukloum_dance_short_loop')], 200), pcm([raw('oukloum_dance_voice_loop')], 201); both = array.array('h', (max(-32768, min(32767, int(.6 * x + .75 * y))) for x, y in zip(tune, voice)))
    podium, _ = level(array.array('h', (int(.6 * x) for x in tune)) + both + both + both, 2900)  # 4.5 s each: six beats of 0.75 s
    at = len(podium) // 2; head = struct.pack('>3I', 0, 0, at)
    for a, n in size: head += struct.pack('>3I', at, at + a, at + n); at += n
    with open(sys.argv[1], 'wb') as o:
        o.write((b'RMU2' + struct.pack('>I', len(size) + 1) + head).ljust(1024, b'\0')); o.write(podium.tobytes())
        for k in range(len(size)): f = os.path.join(TMP, 'song%d.raw' % k); o.write(open(f, 'rb').read()); os.remove(f)
    open(os.path.join(paths.WORK, 'music_tab.h'), 'w', encoding='utf-8', newline='\n').write(songs.table()); print(sys.argv[1], os.path.getsize(sys.argv[1]), '%.0f s' % (at / 32000))
