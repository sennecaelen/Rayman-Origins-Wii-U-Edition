import os, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')); sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'hd')); import ipk, paths
P = paths.BUNDLE; IX = ipk.index(P)[0]
def pcm(name):
    d = ipk.read(P, IX[[x for x in IX if x.endswith('/' + name + '.wav.ckd')][0]]); p = 12; f = b''
    while p < len(d) - 8:
        t, l = d[p:p + 4], struct.unpack('<I', d[p + 4:p + 8])[0]
        if t == b'fmt ': f = d[p + 8:p + 8 + l]
        if t == b'data': return struct.unpack('<HHI', f[:8]) + (d[p + 8:p + 8 + l],)
        p += 8 + l + (l & 1)
    raise ValueError(name + repr(d[:64]))
