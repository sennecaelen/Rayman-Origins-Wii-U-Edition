#!/usr/bin/env python3
"""Builds Rayman Origins: Wii U Edition from your own copies of the game. "Build Wii U Edition.bat" asks for
everything step by step (wizard.py); this is the same without questions:

  python edition/build_edition.py --disc <Wii disc> --pc <PC version> --glslcompiler <glslcompiler.rpl>

--disc  your disc of Rayman Origins (Europe, SOJP41): an image (.iso, .rvz, .wbfs, ...) or the extracted folder
        with sys/ and files/ in it
--pc    the folder of the PC version (GOG, Steam or Ubisoft): its GameData folder has bundle_PC.ipk

Makes build/out/sd (copy to the SD card) and, with --wup, build/out/install: the title to install on the Wii U Menu.
--wup asks for the common key of your own Wii U. Nothing is downloaded except what decomp/configure.py fetches (its compiler and dtk). What is made
contains the game: it is for you only, do not share it. See README.md.
"""
import argparse, contextlib, getpass, hashlib, importlib, os, re, shutil, struct, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
DOL = '0a2b590b87adfd696320f9e41d6653d99c1dbf39'
NAME, SHORT, AUTHOR = 'Rayman Origins: Wii U Edition', 'Rayman Origins', 'PeperNuts port'
FILMS = ('intro', 'cine_fin', 'rolling_demo')  # the PC version's, 720p; same film, same name
STEPS = ('decomp', 'game', 'textures', 'art', 'rpx', 'sd',  # art before rpx: the program is built with the GamePad picture's layout
         'title', 'wup')

ABOUT = {'decomp': 'Taking the Wii game apart', 'game': 'Preparing its code for the Wii U', 'rpx': 'Building the program', 'textures': 'HD textures',
         'art': 'Buttons, title, GamePad screen and boot sound', 'sd': 'Files for the SD card', 'title': 'Files for the Wii U Menu title', 'wup': 'Packing the title'}


def stop(text):
    raise SystemExit('\nStopped: ' + text)


def options(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--disc', required=True); p.add_argument('--pc', required=True)
    p.add_argument('--glslcompiler', required=True, help='glslcompiler.rpl from github.com/Exzap/CafeGLSL (v0.2.0)')
    p.add_argument('--no-sd', action='store_true', help='do not make the version for the SD card')
    p.add_argument('--title', action='store_true', help='also make the folder of an installable title, not packed')
    p.add_argument('--wup', action='store_true', help='also make the title to install (asks for your common key)')
    p.add_argument('--pictures', help='folder with your own icon.png (128x128), tv.png (1280x720), drc.png (854x480)')
    p.add_argument('--logo-film', help='a Bink film shown instead of the disc\'s opening logo (sample_16x9_WII.bik)')
    p.add_argument('--devkitpro'); p.add_argument('--ffmpeg'); p.add_argument('--edge')
    p.add_argument('--only', nargs='+', choices=STEPS, help='run only these steps')
    return p.parse_args(argv)


def find_ffmpeg(given=None):
    from paths import first
    return first(given, 'ffmpeg', os.path.join(os.environ.get('LOCALAPPDATA', ''), 'Microsoft', 'WinGet', 'Links', 'ffmpeg.exe'))


def find_ninja():
    """A ninja for Windows. The one of MSYS2 or Cygwin (devkitPro puts its MSYS2 on PATH) gives its commands to a Unix
    shell, which drops the backslashes: "can't open file ...toolsdownload_tool.py"."""
    dirs = os.environ['PATH'].split(os.pathsep)
    try:
        import ninja; dirs.append(ninja.BIN_DIR)
    except (ImportError, AttributeError, OSError): pass
    for d in dirs:
        d = d.strip('"'); p = os.path.join(d, 'ninja.exe' if os.name == 'nt' else 'ninja')
        if d and os.path.isfile(p) and not any(os.path.exists(os.path.join(d, n)) for n in ('msys-2.0.dll', 'cygwin1.dll')): return p
    return ''


def extract(P, image):
    """The disc image's data, with the dtk that decomp/configure.py fetches."""
    mark = os.path.join(P.DISC, 'complete.txt'); sign = '%s %d' % (os.path.abspath(image), os.path.getsize(image))
    if os.path.exists(mark):
        with open(mark, encoding='utf-8') as f:
            if f.read() == sign: return
    print('\nReading the disc image (about 4.5 GB is written)...', flush=True)
    d = os.path.join(P.ROOT, 'decomp'); dtk = os.path.join('build', 'tools', 'dtk.exe')
    if not os.path.exists(os.path.join(d, dtk)):
        with open(os.path.join(d, 'configure.py'), encoding='utf-8') as f: tag = re.search(r'dtk_tag = "([^"]+)"', f.read())[1]
        os.makedirs(os.path.join(d, 'build', 'tools'), exist_ok=True)
        run([sys.executable, os.path.join('tools', 'download_tool.py'), 'dtk', dtk, '--tag', tag], cwd=d)
    if os.path.isdir(P.DISC): shutil.rmtree(P.DISC)  # an earlier one, made here
    info = run([os.path.join(d, dtk), 'disc', 'info', image])
    if 'SOJP41' not in info: stop('this is not Rayman Origins for Wii, Europe (SOJP41):\n' + info[:400])
    run([os.path.join(d, dtk), 'disc', 'extract', '-q', image, P.DISC])
    with open(mark, 'w', encoding='utf-8') as f: f.write(sign)


def ask_key():
    """The common key of the owner's Wii U. Not shown, not written anywhere, not sent anywhere."""
    while True:
        k = re.sub(r'\s', '', getpass.getpass('Common key of your Wii U (32 characters, stays hidden), or Enter to stop: '))
        if not k: return None
        if re.fullmatch('[0-9a-fA-F]{32}', k): return bytes.fromhex(k)
        print('That is not a key: it has 32 characters, 0-9 and A-F. You typed %d.' % len(k))


def setup(a):
    """Finds everything first, so that a missing piece shows before the long steps."""
    import paths
    first = paths.first
    dkp = first(a.devkitpro, os.environ.get('DEVKITPRO'), r'C:\devkitPro\opt\devkitpro', r'C:\devkitPro', '/opt/devkitpro')
    pf = [os.environ.get(k, '') for k in ('ProgramFiles(x86)', 'ProgramFiles')]
    found = {
        'RO_DISC': os.path.join(paths.ROOT, 'build', 'disc') if os.path.isfile(a.disc) else os.path.abspath(a.disc),
        'RO_PC': first(os.path.join(a.pc, 'GameData'), a.pc),
        'RO_DEVKITPRO': dkp,
        'RO_FFMPEG': find_ffmpeg(a.ffmpeg),
        'RO_EDGE': first(a.edge, *[os.path.join(x, 'Microsoft', 'Edge', 'Application', 'msedge.exe') for x in pf if x]),
    }
    os.environ.update(found)
    importlib.reload(paths)  # it reads them when loaded
    need = [
        (a.disc, 'the disc (--disc)'),
        *([] if os.path.isfile(a.disc) else [(os.path.join(paths.DISC, 'sys', 'main.dol'), 'the disc\'s sys/main.dol (--disc)'),
                                             (paths.wii('bootsequence'), 'the disc\'s files/ folder (--disc)')]),
        (paths.BUNDLE, 'GameData/bundle_PC.ipk of the PC version (--pc)'),
        (a.glslcompiler, 'glslcompiler.rpl (--glslcompiler)'),
        (os.path.join(dkp, 'devkitPPC', 'bin'), 'devkitPPC (install devkitPro with wiiu-dev, or --devkitpro)'),
        (os.path.join(dkp, 'wut', 'lib', 'libwut.a'), 'wut (devkitPro\'s wiiu-dev)'),
        (os.path.join(dkp, 'tools', 'bin', 'wuhbtool.exe'), 'wuhbtool (devkitPro\'s wut-tools)'),
        (paths.FFMPEG, 'ffmpeg (on the PATH, or --ffmpeg)'),
        (paths.EDGE, 'Microsoft Edge (or --edge with another Chromium browser)'),
        (find_ninja(), 'ninja (pip install ninja)'),
    ]
    if a.pictures: need += [(os.path.join(a.pictures, n + '.png'), n + '.png (--pictures)') for n in ('icon', 'tv', 'drc')]
    if a.logo_film: need.append((a.logo_film, 'the film (--logo-film)'))
    missing = [text for path, text in need if not path or not os.path.exists(path)]
    if missing: stop('not found:\n  - ' + '\n  - '.join(missing))
    for d in (paths.WORK, paths.OUT): os.makedirs(d, exist_ok=True)
    if os.path.isfile(a.disc): extract(paths, a.disc)
    with open(os.path.join(paths.DISC, 'sys', 'main.dol'), 'rb') as f:
        if hashlib.sha1(f.read()).hexdigest() != DOL: stop('this is not the European disc (SOJP41): its main.dol differs')
    return paths


def run(args, **kw):
    r = subprocess.run(args, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, **kw)
    if r.returncode: stop('%s failed:\n%s' % (os.path.basename(str(args[0])), r.stdout[-3000:]))
    return r.stdout.strip()


def script(*parts):
    print(run([sys.executable, os.path.join(HERE, *parts[0].split('/')), *parts[1:]])[-900:])


def put(src, dst):
    """The same file at another place: a hard link where that is possible (no extra space), else a copy."""
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    if os.path.exists(dst): os.remove(dst)
    try: os.link(src, dst)
    except OSError: shutil.copyfile(src, dst)


def decomp(P, a):
    d = os.path.join(P.ROOT, 'decomp'); dol = os.path.join(d, 'orig', 'SOJP41', 'sys', 'main.dol')
    os.makedirs(os.path.dirname(dol), exist_ok=True)
    shutil.copyfile(os.path.join(P.DISC, 'sys', 'main.dol'), dol)
    run([sys.executable, 'configure.py'], cwd=d)
    run([find_ninja() or 'ninja'], cwd=d)
    with open(os.path.join(d, 'build', 'SOJP41', 'main.dol'), 'rb') as f:
        if hashlib.sha1(f.read()).hexdigest() != DOL: stop('the split game does not link back to the same main.dol')
    print('main.dol: OK')


def logged(P, name, step):
    """The compiler's own messages go to a file: they are only of use when something is wrong."""
    with open(os.path.join(P.WORK, name + '.log'), 'w', encoding='utf-8') as f, contextlib.redirect_stdout(f): step()


def game(P, a):
    import steps; logged(P, 'game', steps.game)


def rpx(P, a):
    if not os.path.exists(os.path.join(P.WORK, 'gx_pad_tab.h')): stop('run the step "art" first: it makes gx_pad_tab.h')
    import steps; logged(P, 'rpx', steps.rpx)


def textures(P, a):
    script('hd/pack.py', os.path.join(P.WORK, 'mods', 'hd', 'textures.hd'), 'all')


def art(P, a):
    d = os.path.join(P.WORK, 'art'); os.makedirs(d, exist_ok=True)
    script('art/draw.py', d); script('art/banner.py', d)
    script('art/pack_own.py', d, os.path.join(P.WORK, 'mods', 'hd', 'own.hd'))
    script('art/pad_screen.py', d, os.path.join(P.WORK, 'mods', 'hd', 'own.hd'), os.path.join(P.WORK, 'gx_pad_tab.h'))
    script('art/boot_sound.py', os.path.join(d, 'bootSound.btsnd'))


def mods(P, a, root):
    """The files used instead of the disc's, or next to them."""
    for n in ('textures.hd', 'own.hd'): put(os.path.join(P.WORK, 'mods', 'hd', n), os.path.join(root, 'hd', n))
    for n in FILMS: put(os.path.join(P.PC, n + '.bik'), os.path.join(root, n + '_16x9_WII.bik'))
    if a.logo_film: put(a.logo_film, os.path.join(root, 'sample_16x9_WII.bik'))
    loc = os.path.join(root, 'localisation', 'localisation.loc'); os.makedirs(os.path.dirname(loc), exist_ok=True)
    run([sys.executable, '-I', os.path.join(P.ROOT, 'port', 'tools', 'loc_patch.py'),
         os.path.join(P.DISC, 'files', 'localisation', 'localisation.loc'), loc])
    run([sys.executable, '-I', os.path.join(P.ROOT, 'port', 'tools', 'menu_patch.py'),  # the Controls page
         os.path.join(P.DISC, 'files', 'menus_WII.ipk'), os.path.join(root, 'menus_WII.ipk')])


def files(P, root, leave_out=()):
    top = os.path.join(P.DISC, 'files')
    for at, _, names in os.walk(top):
        for n in names:
            r = os.path.relpath(os.path.join(at, n), top)
            if r not in leave_out and n[0] != '.' and not n.endswith(('.ok', '.elf')): put(os.path.join(at, n), os.path.join(root, r))


def pictures(P, a):
    d = a.pictures or os.path.join(P.WORK, 'art')
    return [os.path.join(d, n + '.png') for n in ('icon', 'tv', 'drc')]


def fresh(path, P):
    assert os.path.dirname(path) == P.OUT
    if os.path.isdir(path): shutil.rmtree(path)  # only what this program made
    return path


def sd(P, a):
    import wuhb_add
    top = fresh(os.path.join(P.OUT, 'sd'), P); apps = os.path.join(top, 'wiiu', 'apps'); os.makedirs(apps)
    icon, tv, drc = pictures(P, a); w = os.path.join(apps, 'rayman-origins.wuhb')
    run([os.path.join(P.DKP, 'tools', 'bin', 'wuhbtool.exe'), os.path.join(P.OUT, 'rayman.rpx'), w, '--name=' + NAME,
         '--short-name=' + SHORT, '--author=' + AUTHOR, '--icon=' + icon, '--tv-image=' + tv, '--drc-image=' + drc])
    with open(w, 'rb') as f: d = f.read()
    with open(os.path.join(P.WORK, 'art', 'bootSound.btsnd'), 'rb') as f: d = wuhb_add.build(d, [(b'bootSound.btsnd', f.read())])
    with open(w, 'wb') as f: f.write(d)
    put(a.glslcompiler, os.path.join(top, 'wiiu', 'libs', 'glslcompiler.rpl'))
    files(P, os.path.join(top, 'rayman', 'files')); mods(P, a, os.path.join(top, 'rayman', 'mods'))
    print('for the SD card:', top)


def tga(P, picture, out, w, h, alpha):
    """As the Wii U Menu wants them: uncompressed, bottom row first, BGR(A), with a TGA 2.0 footer."""
    px = subprocess.run([P.FFMPEG, '-v', 'error', '-i', picture, '-vf', 'scale=%d:%d:flags=area,vflip' % (w, h), '-frames:v', '1',
                         '-f', 'rawvideo', '-pix_fmt', 'bgra' if alpha else 'bgr24', '-'], capture_output=True, check=True).stdout if picture else bytes(w * h * 4)
    assert len(px) == w * h * (4 if alpha else 3)
    with open(out, 'wb') as f:
        f.write(struct.pack('<BBBHHBHHHHBB', 0, 0, 2, 0, 0, 0, 0, 0, w, h, 32 if alpha else 24, 8 if alpha else 0) + px + bytes(8) + b'TRUEVISION-XFILE.\0')


def title(P, a):
    top = fresh(os.path.join(P.OUT, 'title'), P); code, meta = os.path.join(top, 'code'), os.path.join(top, 'meta')
    os.makedirs(code); os.makedirs(meta); src = os.path.join(P.ROOT, 'port', 'title')
    # an ID of its own, so that it does not replace the original port's title
    ids = (('0005000010524F31', '0005000010525545'), ('00004F31', '00005545'), ('WUP-N-RO1E', 'WUP-N-RUEE'))
    for n, to in (('app.xml', code), ('cos.xml', code), ('meta.xml', meta)):
        with open(os.path.join(src, n), encoding='utf-8') as f: s = f.read()
        for old, new in ids: s = s.replace(old, new)
        if n == 'meta.xml':
            s = re.sub(r'(<longname_\w+ [^>]*>)[^<]*', lambda m: m[1] + NAME, s)
            s = re.sub(r'(<shortname_\w+ [^>]*>)[^<]*', lambda m: m[1] + NAME, s)
            s = re.sub(r'(<publisher_\w+ [^>]*>)[^<]*', lambda m: m[1] + AUTHOR, s)
        with open(os.path.join(to, n), 'w', encoding='utf-8', newline='\n') as f: f.write(s)
    put(os.path.join(P.OUT, 'rayman.rpx'), os.path.join(code, 'rayman.rpx'))
    put(a.glslcompiler, os.path.join(code, 'glslcompiler.rpl'))
    icon, tv, drc = pictures(P, a)
    tga(P, icon, os.path.join(meta, 'iconTex.tga'), 128, 128, True)
    tga(P, tv, os.path.join(meta, 'bootTvTex.tga'), 1280, 720, False)
    tga(P, drc, os.path.join(meta, 'bootDrcTex.tga'), 854, 480, False)
    tga(P, None, os.path.join(meta, 'bootLogoTex.tga'), 170, 42, True)  # nothing in the corner
    run([P.FFMPEG, '-v', 'error', '-y', '-loop', '1', '-i', tv, '-t', '2', '-vf', 'scale=256:128:flags=area,format=yuv420p', '-r', '60000/1001',
         '-c:v', 'libx264', '-profile:v', 'high', '-level', '2.0', '-f', 'h264', os.path.join(meta, 'bootMovie.h264')])
    put(os.path.join(P.WORK, 'art', 'bootSound.btsnd'), os.path.join(meta, 'bootSound.btsnd'))
    films = list(FILMS) + (['sample'] if a.logo_film else [])
    files(P, os.path.join(top, 'content', 'files'), [n + '_16x9_WII.bik' for n in films])  # replaced below
    mods(P, a, os.path.join(top, 'content', 'mods'))
    size = sum(os.path.getsize(os.path.join(d, n)) for d, _, f in os.walk(top) for n in f)
    print('folder for the installable title: %s (%.2f GB)' % (top, size / 1e9))


def wup(P, a):
    import pack_title
    out = fresh(os.path.join(P.OUT, 'install'), P); last = [-1]
    def show(x):
        if int(x * 20) != last[0]: last[0] = int(x * 20); print('\r      %3d%%' % (last[0] * 5), end='', flush=True)
    size = pack_title.pack(os.path.join(P.OUT, 'title'), os.path.join(out, NAME.replace(':', '')), a.key, progress=show)
    print('\ntitle to install: %s (%.2f GB)' % (out, size / 1e9))


def main(argv=None, key=None):
    a = options(argv); P = setup(a)
    todo = a.only or [s for s in STEPS if not (s == 'sd' and a.no_sd or s == 'title' and not (a.title or a.wup) or s == 'wup' and not a.wup)]
    a.key = key
    if 'wup' in todo and not key:
        a.key = ask_key()
        if not a.key: stop('no key given')
    for i, s in enumerate([s for s in STEPS if s in todo], 1):
        print('\n[%d/%d] %s' % (i, len(todo), ABOUT[s]), flush=True); t = time.time()
        globals()[s](P, a); print('      %.0f s' % (time.time() - t), flush=True)
    print('\nDone.')


if __name__ == '__main__':
    main()
