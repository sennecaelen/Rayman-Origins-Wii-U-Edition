"""The characters' own animations, from the PC version (anim.py reads them): for lobby.py, bones.py, poses.py and music.py"""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE, os.path.join(HERE, '..'), os.path.join(HERE, '..', 'hd')]; import ipk, anim, paths
PC = paths.BUNDLE; ix = ipk.index(PC)[0]; C = 'itf_cooked/pc/'
DIR = {'rayman': ('actor/playablecharacter/rayman/animation/', 'rayman_template1'), 'globox': ('actor/playablecharacter/globox/animation/', 'globox_template1'), 'teensy': ('world/1_jungleworld/friendly/teensy/animation/', 'teensy_squeleton')}
memo = {}
def once(k, f):
    if k not in memo: memo[k] = f()
    return memo[k]
def banks(path): return once(('b', path), lambda: anim.bank(ipk.read(PC, ix[C + path[:-3] + 'pbk.ckd'])) if C + path[:-3] + 'pbk.ckd' in ix else {})
def skel(who): return once(('s', who), lambda: anim.skeleton(ipk.read(PC, ix[C + DIR[who][0] + DIR[who][1] + '.skl.ckd'])))
def track(who, a):
    def go():
        d = ipk.read(PC, ix[C + DIR[who][0] + a + '.anm.ckd']); return anim.lists(d, anim.track(d))
    return once(('t', who, a), go)
