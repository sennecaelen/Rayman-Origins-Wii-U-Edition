"""The port's build steps, with relative paths and in parallel: game() makes game_final.o from the split decomp
(as prep/make_game_object.sh + classify), rpx() makes rayman.rpx from it and port/src (as port/tools/build.sh)."""
import glob
import hashlib
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

import constants
import lowmem
from paths import DKP, OUT, ROOT, WORK

PREP = os.path.join(ROOT, 'prep')
PORT = os.path.join(ROOT, 'port')
PROJ = os.path.join(ROOT, 'decomp')
BIN = os.path.join(DKP, 'devkitPPC', 'bin')
JOBS = max(2, (os.cpu_count() or 4) - 2)
OBJ_REL = '../../decomp/build/SOJP41/obj/'  # relative to WORK: the full path can have spaces


def tool(name):
    return os.path.join(BIN, 'powerpc-eabi-' + name + '.exe')


def run(args, **kw):
    r = subprocess.run(args, capture_output=True, text=True, **kw)
    if r.returncode:
        raise SystemExit(f'FAILED ({r.returncode}): {" ".join(args)[:600]}\n{r.stdout[-3000:]}\n{r.stderr[-3000:]}')
    return r.stdout, r.stderr


def write(name, text):
    with open(os.path.join(WORK, name), 'w', newline='\n') as f:
        f.write(text)


def script_text(name):
    """A prep script with its ~/ paths pointed at this folder."""
    s = open(os.path.join(PREP, name), encoding='utf-8').read()
    for old, new in (('~/tools/binutils', BIN), ('~/proj', PROJ), ('~/port', WORK), ('~/scripts', PREP),
                     ('~/boundary', os.path.join(WORK, 'boundary'))):
        s = s.replace(old, new.replace('\\', '/'))
    return s


# What the patched game calls (port/tools/game_patch.py): nothing in port/src does, so the linker has to be told
GAME_CALLS = '''
port_loc_gettext port_bink_alloc port_bink_free port_bink_draw port_bink_do_frame port_menu_show port_menu_item
port_menu_sound port_message_text port_players port_tag_data port_tag_text port_audio_path port_audio_volume
port_item_text port_menu_show_game port_level_empty port_lum_picked port_loc_template_gettext port_boot_map
port_costume port_bubbles port_bubble_there port_bubble_seen port_frame port_actor port_rand port_bird port_receive
port_game_time port_map_loaded port_rand_sound port_view_ready port_world_ready port_power port_seed_sound
port_seed_actor port_fx_count_r3 port_shooter_id port_fx_count_r4 port_skip_button port_skip_asked port_physics
port_beat_start port_beat_reset port_beat_params port_beat_update port_play_mode_game port_title_page
port_title_update port_title_icons port_menu_previous port_pause_back port_fx_playing port_keep_alive port_to_map
port_fx_box port_fx_box_there port_map_join port_map_join_game port_award_new port_award_event port_award_resume
port_award_pause port_actor_ready port_scene_ready port_add port_scene_add port_files port_active port_res_destroy
port_res_tell port_build port_map_ready
'''.split()


def number():
    """The number of this build, which the online room compares: the date and time in port/build.txt when the source is the one
    that was released, else 1, so that a changed program is not taken for the same."""
    h = hashlib.sha256()
    for f in sorted(glob.glob(os.path.join(PORT, 'src', '*.[chS]')) + glob.glob(os.path.join(PORT, 'tools', '*.py'))):
        with open(f, 'rb') as i: h.update(os.path.basename(f).encode() + i.read().replace(b'\r\n', b'\n'))
    with open(os.path.join(PORT, 'build.txt'), encoding='utf-8') as f: n, of = f.read().split()
    if of != h.hexdigest(): print('port/src is not as released: this build has no number'); n = 1
    write('build_number.h', '#define BUILD_NUMBER %su // made by edition/steps.py\n' % n)
    return h.hexdigest()


def game():
    os.makedirs(os.path.join(WORK, 'patched_obj'), exist_ok=True)
    asm = os.path.join(PROJ, 'build', 'SOJP41', 'asm')
    objdir = os.path.join(PROJ, 'build', 'SOJP41', 'obj')
    patched_dir = os.path.join(WORK, 'patched_asm')

    out, _ = run([sys.executable, '-I', os.path.join(PREP, 'patch_asm.py'), asm, patched_dir])

    ns = {}
    exec(script_text('boundary.py').split('gof={u:group(u)')[0], ns)
    kept = [os.path.splitext(u)[0] for u in ns['units'] if not ns['group'](u) and u != '__ppc_eabi_init.cpp']
    functions = constants.symbols(os.path.join(PROJ, 'config', 'SOJP41', 'symbols.txt'))
    for u in kept:  # the clock reads patch_asm's look-ahead misses
        p = os.path.join(patched_dir, u + '.s')
        src = p if os.path.exists(p) else os.path.join(asm, u + '.s')
        if not os.path.exists(src):
            continue
        text, fixed, left = lowmem.patch(open(src).read())
        if left:
            raise SystemExit(f'lowmem: {u}: low-memory use that needs a look: {left}')
        text, numbers = constants.fix(text, functions)
        if numbers:
            print('constants:', u, numbers)
        if fixed or numbers:
            open(p, 'w', newline='\n').write(text)
            print('lowmem:', u, fixed)
    patched = {f[:-2] for f in os.listdir(patched_dir)}
    todo = [u for u in kept if u in patched]
    # clock reads patch_asm could not patch: only a problem in units that stay (the Wii SDK's are replaced)
    unsafe = [l for l in out.splitlines() if l.endswith(' REUSED') and l.split('.s:')[0] in kept]
    if unsafe:
        raise SystemExit('patch_asm: a bus clock read was not safe to patch: ' + str(unsafe))

    def assemble(u):
        run([tool('as'), '-mgekko', '-I', os.path.join(PROJ, 'build', 'SOJP41', 'include'),
             os.path.join(patched_dir, u + '.s'), '-o', os.path.join(WORK, 'patched_obj', u + '.o')])
    with ThreadPoolExecutor(JOBS) as ex:
        list(ex.map(assemble, todo))

    objs = [('patched_obj/' if u in patched else OBJ_REL) + u + '.o' for u in kept]
    objs += [OBJ_REL + f for f in sorted(os.listdir(objdir)) if f.startswith('auto_')]
    write('objs.txt', '\n'.join(objs) + '\n')
    print(len(todo), 'patched units,', len(objs), 'objects')

    run([tool('ld'), '-r', '-d', '-T', '../../prep/game_r.ld', '-o', 'game_r.o', '@objs.txt'], cwd=WORK)
    undef = sorted({l.split()[1] for l in run([tool('nm'), '-u', 'game_r.o'], cwd=WORK)[0].splitlines() if l.strip()})
    write('undef.txt', '\n'.join(undef) + '\n')
    names = {l.split()[-1] for l in run([tool('nm'), 'game_r.o'], cwd=WORK)[0].splitlines() if l.strip()}
    ren = [f'{n} {n.replace("@", "$")}' for n in sorted(names) if '@' in n]
    ren += [f'{n} wii_{n}' for n in undef if not n.startswith('wii_')]
    ren.append('main rayman_main')
    write('rename.txt', '\n'.join(ren) + '\n')
    run([tool('objcopy'), '--redefine-syms=rename.txt', 'game_r.o', 'game_s1.o'], cwd=WORK)
    keep = ['rayman_main'] + [f'__game_{s}_{e}' for s in ('text', 'extab', 'extabindex', 'ctors') for e in ('start', 'end')]
    write('keep.txt', '\n'.join(keep) + '\n')
    run([tool('objcopy'), '--keep-global-symbols=keep.txt', 'game_s1.o', 'game_final.o'], cwd=WORK)

    left = [l.split()[1] for l in run([tool('nm'), '-u', 'game_final.o'], cwd=WORK)[0].splitlines() if l.strip()]
    bad = [n for n in left if not n.startswith('wii_')]
    print('undefined:', len(left), 'without wii_:', bad)
    if bad:
        raise SystemExit('undefined symbols that are not the port layer\'s')

    for name in ('classify.py', 'classify2.py'):
        write('_' + name, script_text(name))
        print(run([sys.executable, '-I', os.path.join(WORK, '_' + name)], cwd=WORK)[0].strip()[-600:])


def rpx():
    os.makedirs(OUT, exist_ok=True)
    number()
    gcclib = sorted(glob.glob(os.path.join(DKP, 'devkitPPC', 'lib', 'gcc', 'powerpc-eabi', '*')))[-1]
    lib = os.path.join(DKP, 'devkitPPC', 'powerpc-eabi', 'lib')
    stubs = os.path.join(WORK, 'stubs.S')
    src = os.path.join(PORT, 'src')
    tools = os.path.join(PORT, 'tools')
    print(run([sys.executable, '-I', os.path.join(tools, 'gen_stubs.py'), os.path.join(WORK, 'undef.txt'),
               os.path.join(WORK, 'undef_info.json'), os.path.join(PROJ, 'config', 'SOJP41', 'symbols.txt'),
               os.path.join(PROJ, 'orig', 'SOJP41', 'sys', 'main.dol'), src, stubs])[0].strip())
    cflags = ['-mcpu=750', '-meabi', '-mhard-float', '-msdata=none', '-G0', '-O2', '-g', '-fno-pic', '-fno-common',
              '-ffunction-sections', '-fno-builtin-printf', '-Wall', '-Wshadow',
              '-Werror=implicit-function-declaration',
              '-isystem', os.path.join(DKP, 'wut', 'include'),
              '-D__WIIU__', '-D__WUT__', '-DESPRESSO', '-I' + src, '-I' + WORK]  # WORK: gx_pad_tab.h and the others that the step "art" makes
    files = [os.path.join(src, f) for f in sorted(os.listdir(src)) if f.endswith(('.c', '.S')) and f[0] != '.'] + [stubs]

    def compile_one(f):
        o = os.path.join(OUT, re.sub(r'\.\w+$', '.o', os.path.basename(f)))
        own = ['-mstrict-align'] if os.path.basename(f) == 'workshop.c' else []  # it reads files of others
        warn = run([tool('gcc'), *own, *cflags, '-c', f, '-o', o])[1]
        return o, warn
    with ThreadPoolExecutor(JOBS) as ex:
        done = list(ex.map(compile_one, files))
    for _, w in done:
        if w.strip():
            print(w.strip()[:1500])
    elf = os.path.join(OUT, 'rayman.elf')
    _, w = run([tool('ld'), '-T', os.path.join(PORT, 'rayman.ld'), '--gc-sections', *sum((['-u', n] for n in GAME_CALLS), []), '--emit-relocs', '--no-eh-frame-hdr', '--wrap=GX2GetSystemTVScanMode', '-z', 'nocopyreloc',
                '-Map', os.path.join(OUT, 'rayman.map'), '-o', elf,
                os.path.join(gcclib, 'ecrti.o'), os.path.join(gcclib, 'crtbegin.o'), *[o for o, _ in done],
                os.path.join(WORK, 'game_final.o'), os.path.join(PORT, 'lib', 'curl.o'), os.path.join(DKP, 'wut', 'lib', 'libwut.a'),
                os.path.join(gcclib, 'libgcc.a'), '--start-group', os.path.join(lib, 'libsysbase.a'),
                os.path.join(lib, 'libc.a'), os.path.join(lib, 'libm.a'), '--end-group',
                os.path.join(gcclib, 'libgcc.a'), os.path.join(gcclib, 'crtend.o'), os.path.join(gcclib, 'ecrtn.o')])
    if w.strip():
        print(w.strip()[:2000])
    print(run([sys.executable, '-I', os.path.join(tools, 'wgp_patch.py'), tool('objdump'), tool('nm'), elf])[0].strip()[-800:])
    print(run([sys.executable, '-I', os.path.join(tools, 'game_patch.py'), tool('nm'), elf])[0].strip()[-800:])
    s, r = os.path.join(OUT, 'rayman_stripped.elf'), os.path.join(OUT, 'rayman_rpl.elf')
    run([tool('objcopy'), '--strip-debug', '-R', '.note.GNU-stack', elf, s])
    print(run([sys.executable, '-I', os.path.join(tools, 'neutralize_sda.py'), s, r])[0].strip()[-400:])
    final = os.path.join(OUT, 'rayman.rpx')
    run([os.path.join(DKP, 'tools', 'bin', 'elf2rpl.exe'), r, final])
    print(final, os.path.getsize(final), 'bytes')
