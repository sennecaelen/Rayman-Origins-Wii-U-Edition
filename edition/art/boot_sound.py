"""The Wii U's boot sound: the PC version's jungle menu music, 48 kHz stereo. Plays once: 4 s at full level, fades out
over the next 1.6 s, then silence, and only the silence loops.
usage: boot_sound.py <out.btsnd>"""
import array, math, os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import wav
FULL, FADE, QUIET = 192384, 76800, 14400  # samples; FULL is two bars
kind, channels, rate, data = wav.pcm('mus_menu_jungle'); assert (kind, channels, rate) == (1, 2, 48000)
a = array.array('h', data[:(FULL + FADE) * 4]); assert len(a) == (FULL + FADE) * 2
for i in range(FULL * 2, len(a)): a[i] = round(a[i] * (.5 + .5 * math.cos(math.pi * (i // 2 - FULL) / FADE)))
a.extend([0] * (QUIET * 2)); a.byteswap()
open(sys.argv[1], 'wb').write(struct.pack('>II', 2, FULL + FADE) + a.tobytes())  # 2 = TV and GamePad; loop start
print('boot sound, %.1f s' % (len(a) / 96000))
