"""poses.pcm: what the characters of the online menu shout when their player is ready, over the game's little tune of
victory. From the user's own game (PC). Then the sounds of that menu. usage: poses.py <out>
Big-endian: 'RPS1', characters, the place of each and of the end, in samples; then 16 bits mono at 32 kHz. In the order of lobby.py."""
import array, os, re, struct, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE, os.path.join(HERE, '..'), os.path.join(HERE, '..', 'hd')]; import ipk, paths, preview as P
OUT = sys.argv[1]; FF = paths.FFMPEG; TMP = os.path.join(paths.WORK, 'sound'); os.makedirs(TMP, exist_ok=True)
# the voice, and how much faster (higher) it is played
WHO = [('ray_yeah_03', 1), ('glo_jump', 1), ('tee_npc_yeah_01', 1), ('rw_vox_yeah_02', 1), ('ray_yeah_05', 1), ('ray_yeah_02', 1), ('glo_jump', .9), ('glo_jump', 1.1),
       ('tee_npc_yeah_02', 1), ('tee_npc_yeah_01', 1.12), ('tee_npc_yeah_02', .9), ('tee_npc_hello_02', 1), ('tee_npc_yeah_01', .88)]
names = {n.rsplit('/', 1)[1][:-8]: n for n in P.ix if n.endswith('.wav.ckd')}
def sound(name, fast=1):
    d = ipk.read(P.PC, P.ix[names[name]]); f = os.path.join(TMP, 't.wav'); open(f, 'wb').write(d[d.index(b'RIFF'):])
    r = subprocess.run([FF, '-v', 'error', '-i', f, '-af', 'aresample=32000,asetrate=%d,aresample=32000' % round(32000 * fast), '-ac', '1', '-f', 's16le', '-'], capture_output=True, check=True).stdout
    a = array.array('h', r); top = max(max(a), -min(a), 1); return [v / top for v in a]
tune = sound('oukloum_dance_victory03'); at, out = [0], array.array('h')
for name, fast in WHO:
    v = sound(name, fast); late = 3200; n = max(len(tune), len(v) + late); s = [0.0] * n
    for i, q in enumerate(tune): s[i] += .30 * q
    for i, q in enumerate(v): s[i + late] += .62 * q
    for i in range(640): s[-1 - i] *= i / 640
    out.extend(int(max(-1, min(1, q)) * 30000) for q in s); at.append(len(out))
# after these the sounds of the online menu, in the order of UI_* in port.h
UI = [('sfx_menu_itemchange_01', .30), ('sfx_menu_itemchange_02', .30), ('sfx_menu_itemchange_05', .30), ('sfx_press_start', .50), ('sfx_menu_close', .50), ('sfx_menu_itemchange_04', .45), ('player_join', .65),
      ('hud_worldmap_recap_disappear', .55), ('gpe_bubbleprize_appear', .60), ('sfx_reward_unlocked', .60), ('sfx_hud_worldmap_appear_invalid', .55), ('vox_electoon_free_03', .55), ('sfx_scoremap_fireworks', .45)]
for name, loud in UI:
    s = sound(name); n = max(i for i, q in enumerate(s) if abs(q) > .01) + 1; s = s[:n]
    for i in range(min(320, n)): s[-1 - i] *= i / 320
    out.extend(int(q * loud * 30000) for q in s); at.append(len(out))
out.byteswap(); open(OUT, 'wb').write(b'RPS1' + struct.pack('>I%dI' % len(at), len(at) - 1, *at) + out.tobytes()); print(OUT, os.path.getsize(OUT))
