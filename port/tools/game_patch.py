"""Patch individual instructions of the linked game code (post-link, like wgp_patch.py).

Each patch names a game function, an offset in it, the expected original word and the new one,
so a wrong match fails the build instead of corrupting code.

usage: game_patch.py <nm-bin> <elf>
"""
import struct
import subprocess
import sys

nm, elf = sys.argv[1:3]

# (function, offset, expected word, new word) - or a branch to a port function: new word given
# as the name of the target symbol.
PATCHES = [
    # LocalisationManager::getText tail-calls Localisation_Template::getText: go through
    # port_loc_gettext (loc_hook.c) for the controller-specific texts.
    ('getText__Q23ITF19LocalisationManagerCFRCQ23ITF14LocalisationId', 0x0C, None, 'port_loc_gettext'),
    # ...which calls the original at this distance from itself
    ('port_loc_template_gettext', 0, 0xDEAD0001, ('addr', 'getText__Q23ITF21Localisation_TemplateCFRCQ23ITF14LocalisationIdQ23ITF12ITF_LANGUAGE')),
    # raki ADPCMStreamSoundNative::postCallback compares the AX voice's current address
    # (nibbles, /2) with stream buffer addresses converted to Wii physical addresses
    # (addis -0x8000). Game memory is at 0x1xxxxxxx here, where that conversion no longer
    # matches the address encoding the voice reports: compare the plain addresses instead.
    ('postCallback__Q24raki22ADPCMStreamSoundNativeFv', 0x54, 0x3CA58000, 0x60000000),  # addis r5,r5,-32768 -> nop
    ('postCallback__Q24raki22ADPCMStreamSoundNativeFv', 0x64, 0x3C848000, 0x60000000),  # addis r4,r4,-32768 -> nop
    # Movies: Bink's memory comes from the Wii U's heap (wii_rad.c). The game's own heap has no room for
    # the PC version's 1280x720 movies.
    # The Wii's GPU has no textures over 1024 pixels wide; this one has.
    ('Create_Bink_textures__3ITFFP4BINKPQ33ITF11videoHandle7BINKSET', 0x58, 0x4081000C, 0x4800000C),  # ble -> b
    # A movie is drawn into the Wii's 640 wide framebuffer first, at its own size: at 640x456 instead, which
    # is 1280x720 pixels here.
    ('Create_Bink_textures__3ITFFP4BINKPQ33ITF11videoHandle7BINKSET', 0x168, 0x80A10034, 0x38A00280),  # li r5, 640
    ('Create_Bink_textures__3ITFFP4BINKPQ33ITF11videoHandle7BINKSET', 0x178, 0x80010044, 0x38000280),  # li r0, 640
    ('Create_Bink_textures__3ITFFP4BINKPQ33ITF11videoHandle7BINKSET', 0x188, 0x8001003C, 0x380001C8),  # li r0, 456
    ('Create_Bink_textures__3ITFFP4BINKPQ33ITF11videoHandle7BINKSET', 0x19C, 0x80C1002C, 0x38C001C8),  # li r6, 456
    ('render__Q23ITF11videoHandleFv', 0x70, 0x80A30000, 0x38A00280),
    ('render__Q23ITF11videoHandleFv', 0x74, 0x80030004, 0x380001C8),
    ('render__Q23ITF11videoHandleFv', 0x158, None, ('bl', 'port_bink_draw')),  # Draw_Bink_textures, with the movie's own size (wii_rad.c)
    ('update__Q23ITF11videoHandleFi', 0xBC, None, ('bl', 'port_bink_do_frame')),
    ('update__Q23ITF11videoHandleFi', 0xEC, None, ('bl', 'port_bink_do_frame')),
    ('port_bink_do_frame_game', 0, 0xDEAD0003, 'BinkDoFrame'),
    ('port_bink_draw_game', 0, 0xDEAD0002, 'Draw_Bink_textures__3ITFFP14BINKTEXTURESETffff'),
    ('BINK_CALLBACK_Alloc__3ITFFUi', 0, None, 'port_bink_alloc'),
    ('BINK_CALLBACK_Free__3ITFFPv', 0, None, 'port_bink_free'),
    # Wii Health & Safety screen (SystemAdapter_SplashScreen::update, states 1 fade in,
    # 2 wait for a button / time, 3 fade out): every state ends at once.
    ('update__Q23ITF26SystemAdapter_SplashScreenFv', 0x094, 0x40800028, 0x60000000),  # fade in: bge (still fading) -> nop
    ('update__Q23ITF26SystemAdapter_SplashScreenFv', 0x0F0, 0x40800060, 0x60000000),  # fade out: bge (still fading) -> nop
    ('update__Q23ITF26SystemAdapter_SplashScreenFv', 0x1C8, 0x41800020, 0x48000020),  # wait: blt (time up) -> b
    # Title screen: the first time, "Press any button" and the music wait until 3 seconds after loading.
    # Not any more, as on later visits: the time to wait stays 0 (r0 is 0 here, the low half is already).
    ('onWorldLoaded__Q23ITF23Ray_GameScreen_MainMenuFv', 0x50, 0xD81F0070, 0x901F0070),  # stfd f0 -> stw r0, 0x70(r31)
]

syms = {}
for l in subprocess.run([nm, elf], capture_output=True, text=True, check=True).stdout.splitlines():
    p = l.split()
    if len(p) == 3:
        syms[p[2]] = int(p[0], 16)

data = bytearray(open(elf, 'rb').read())
shoff, = struct.unpack('>I', data[0x20:0x24])
shentsize, shnum = struct.unpack('>HH', data[0x2E:0x32])
secs = []
for i in range(shnum):
    sh = data[shoff + i * shentsize:shoff + (i + 1) * shentsize]
    name, typ, flags, addr, off, size = struct.unpack('>IIIIII', sh[:24])
    if typ == 1 and flags & 2:  # PROGBITS, allocated (code and data)
        secs.append((addr, off, size))

# Relocations of the code: the console's loader applies them again, so a patched branch must be patched there
# too, or it goes back to the function it had.
symtab = None
relas = []
for i in range(shnum):
    sh = struct.unpack('>10I', data[shoff + i * shentsize:shoff + i * shentsize + 40])
    if sh[1] == 2:
        symtab = sh
    elif sh[1] == 4:
        relas.append(sh)
index = {}
for i in range(symtab[5] // 16):
    value, kind = struct.unpack_from('>I4xB', data, symtab[4] + i * 16 + 4)
    if kind & 15 in (0, 2) and value:
        index.setdefault(value, i)
rela_at = {}
for sh in relas:
    for o in range(sh[4], sh[4] + sh[5], 12):
        where, info = struct.unpack_from('>II', data, o)
        rela_at.setdefault(where & ~3, []).append((o, info & 255))
moved = 0

for fn, delta, old, new in PATCHES:
    a = syms[fn] + delta
    target = None
    link = 0
    if isinstance(new, tuple) and new[0] == 'bl':  # bl <symbol>
        link, new = 1, new[1]
    if isinstance(new, tuple):  # ('addr', symbol): the symbol's distance from port_loc_gettext
        new = (syms[new[1]] - syms['port_loc_gettext']) & 0xFFFFFFFF
    elif isinstance(new, str):  # b <symbol>
        target = syms[new]
        rel = syms[new] - a
        if not -0x2000000 <= rel < 0x2000000:
            sys.exit('game_patch: %s out of branch range' % new)
        new = 0x48000000 | (rel & 0x03FFFFFC) | link
    for o, kind in rela_at.get(a, []):
        if kind == 0:
            continue
        if kind != 10 or target is None:  # R_PPC_REL24
            sys.exit('game_patch: %s+0x%X has relocation %d' % (fn, delta, kind))
        struct.pack_into('>IIi', data, o, a, index[target] << 8 | kind, 0)
        moved += 1
    for addr, off, size in secs:
        if addr <= a < addr + size:
            fo = off + a - addr
            cur, = struct.unpack('>I', data[fo:fo + 4])
            if old is not None and cur != old:
                sys.exit('game_patch: %s+0x%X is %08X, expected %08X' % (fn, delta, cur, old))
            data[fo:fo + 4] = struct.pack('>I', new)
            break
    else:
        sys.exit('game_patch: %s not in code' % fn)
open(elf, 'wb').write(data)
print('game_patch: %d instructions patched, %d relocations moved' % (len(PATCHES), moved))
