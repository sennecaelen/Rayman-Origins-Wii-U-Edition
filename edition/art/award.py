"""award.pcm: the sound of an achievement, the PC version's own for a reward. usage: award.py <out>
16 bits mono at 32 kHz, big-endian."""
import os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE, os.path.join(HERE, '..'), os.path.join(HERE, '..', 'hd')]; import ipk, paths, preview as P
d = ipk.read(P.PC, P.ix['itf_cooked/pc/sound/400_ui/410_menu/sfx_reward_unlocked.wav.ckd'])
r = subprocess.run([paths.FFMPEG, '-v', 'error', '-i', '-', '-ac', '1', '-ar', '32000', '-f', 's16be', '-'], input=d[d.index(b'RIFF'):], capture_output=True, check=True).stdout
with open(sys.argv[1], 'wb') as f: f.write(r)
print(sys.argv[1], len(r))
