"""Asks for everything step by step and then builds the game (build_edition.py). Started by "Build Wii U Edition.bat",
and with --again by "Update.bat": then it only asks what it does not know from last time."""
import hashlib, importlib, json, os, shutil, site, subprocess, sys, urllib.request, webbrowser

HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE); sys.path.insert(0, HERE)
SAVED = os.path.join(ROOT, 'build', 'wizard.json')  # the choices of last time
GLSL_URL = 'https://github.com/Exzap/CafeGLSL/releases/download/v0.2.0/glslcompiler.rpl'
GLSL_SHA = '536d8ded63d7ad62ef966ee4b26561cd7da528bba94d2ad126325b56b633c0d7'
DKP_URL = 'https://devkitpro.org/wiki/Getting_Started'


def head(n, text): print('\n' + '=' * 70 + '\n  STEP %d OF 4: %s\n' % (n, text) + '=' * 70)


def yes(q):
    while True:
        a = input(q + ' [y/n] ').strip().lower()
        if a in ('y', 'yes', 'n', 'no'): return a[0] == 'y'


def choose(title, folder=False, kinds=()):
    """A path: typed or pasted, or picked in a window after Enter."""
    p = input('Press Enter to choose it, or paste its path here: ').strip().strip('"')
    if p: return p
    try:
        import tkinter; from tkinter import filedialog
        w = tkinter.Tk(); w.withdraw(); w.attributes('-topmost', True)
        p = filedialog.askdirectory(title=title, parent=w) if folder else filedialog.askopenfilename(title=title, filetypes=kinds, parent=w)
        w.destroy(); return p
    except Exception: return ''


def sha256(path):
    with open(path, 'rb') as f: return hashlib.sha256(f.read()).hexdigest()


def pip(*packages):
    subprocess.run([sys.executable, '-m', 'pip', 'install', *packages])
    own = site.getusersitepackages()  # where pip puts them when Python's own folder may not be written: new to this program the first time
    if os.path.isdir(own) and own not in sys.path: site.addsitedir(own)
    importlib.invalidate_caches()


def programs(b):
    """What the build needs. Offers to install what can be installed with one command."""
    from paths import first
    while True:
        dkp = first(r'C:\devkitPro\opt\devkitpro', r'C:\devkitPro', os.environ.get('DEVKITPRO'))
        have = {'devkitPro with the Wii U tools': all(os.path.exists(os.path.join(dkp, *p)) for p in (('devkitPPC', 'bin'), ('wut', 'lib', 'libwut.a'), ('tools', 'bin', 'wuhbtool.exe'))) if dkp else False,
                'ffmpeg': bool(b.find_ffmpeg()), 'ninja': bool(b.find_ninja()), 'numpy and Pillow': all(b.find_package(n) for n in b.PACKAGES)}
        for n, ok in have.items(): print('  [%s] %s' % ('ok' if ok else '  ', n))
        if all(have.values()): return
        if not have['ninja'] and yes('\nninja is missing. Install it now (pip install ninja)?'):
            pip('ninja')
        if not have['numpy and Pillow'] and yes('\nnumpy or Pillow is missing, two packages of Python. Install them now (pip install numpy Pillow)?'):
            pip(*b.PACKAGES.values())
        if not have['ffmpeg']:
            if shutil.which('winget') and yes('\nffmpeg is missing. Install it now (winget install Gyan.FFmpeg)?'):
                subprocess.run(['winget', 'install', '--id', 'Gyan.FFmpeg', '-e'])
            else: print('\nInstall ffmpeg from https://ffmpeg.org/download.html and put it on the PATH.')
        if not have['devkitPro with the Wii U tools']:
            print('\ndevkitPro is missing, or its Wii U tools are.\n'
                  '  1. Download and run the Windows installer from the page that opens now, and keep the folder C:\\devkitPro.\n'
                  '     Its list has no Wii U: that is step 2. (Already have devkitPro? Start there.)\n'
                  '  2. Open MSys2 from the folder devkitPro in the Start menu, type this and press Enter:\n'
                  '         pacman -S wiiu-dev\n'
                  '     Press Enter for all packages, then Y.')
            webbrowser.open(DKP_URL)
        input('\nPress Enter when that is done, to check again (or close this window to stop). ')
        print()


def shader_compiler():
    p = os.path.join(ROOT, 'build', 'glslcompiler.rpl')
    if os.path.exists(p) and sha256(p) == GLSL_SHA: return p
    print('\nThe game also needs glslcompiler.rpl 0.2.0 from CafeGLSL by Exzap (3.8 MB):\n  ' + GLSL_URL)
    if yes('Download it now?'):
        try:
            with urllib.request.urlopen(GLSL_URL, timeout=60) as r: d = r.read()
        except OSError as e: d = b''; print('That did not work: %s' % e)
        if hashlib.sha256(d).hexdigest() == GLSL_SHA:
            with open(p, 'wb') as f: f.write(d)
            print('  [ok] glslcompiler.rpl'); return p
        if d: print('The file is not the expected one, so it was not kept.')
    while True:
        print('\nWhere is your glslcompiler.rpl?'); q = choose('glslcompiler.rpl', kinds=[('glslcompiler.rpl', '*.rpl')])
        if q and os.path.isfile(q): return q
        print('Not found.')


def to_card(out):
    """Offers to copy the version for the SD card to it. Returns whether that was done."""
    import card
    while True:
        found = card.cards()
        if not found:
            if not yes('\nCopy it to your SD card now? Put the card in this PC first.'): return False
            found = card.cards()
            if not found: print('No SD card found: it has to be FAT32, with the folder "wiiu" of Aroma on it.'); continue
        for d in found:
            if not yes('\nCopy the game to the SD card %s ? Files of the older version are replaced, your saves stay.' % d): continue
            try: card.copy(os.path.join(out, 'sd'), d); return True
            except OSError as e: print('\n  That did not work: %s' % e)
        return False


def main(again=False):
    print('Rayman Origins: Wii U Edition\n\nThis makes the game from your own Wii disc and your own PC version. It takes about 10 minutes of\n'
          'work for the computer and 16 GB of space. What it makes contains the game: keep it to yourself.')
    if shutil.disk_usage(ROOT).free < 16e9 and not yes('\nThis drive has less than 16 GB free. Go on anyway?'): return
    try:
        with open(SAVED, encoding='utf-8') as f: old = json.load(f)
    except (OSError, ValueError): old = {}
    os.makedirs(os.path.dirname(SAVED), exist_ok=True)
    import build_edition as b

    pics = old.get('pictures', '')
    # everything from last time is still there
    again = again and os.path.exists(old.get('disc') or '?') and os.path.isdir(old.get('pc') or '?') \
        and (not pics or os.path.isdir(pics))
    if again:
        print('\nThe choices of last time:\n  Wii disc    %s\n  PC version  %s\n  Pictures    %s' % (old['disc'], old['pc'], pics or 'made from your game'))
        again = yes('Use these again?')

    head(1, 'PROGRAMS'); programs(b); glsl = shader_compiler()

    head(2, 'YOUR WII DISC')
    print('Rayman Origins for Wii, EUROPE (SOJP41), as an image: .iso, .rvz, .wbfs, .wia, .ciso or .gcz.\n'
          'You make one from your own disc with a Wii or Wii U and CleanRip.')
    disc = old.get('disc', '')
    if not again and not (os.path.exists(disc) and yes('\nUse %s again?' % disc)):
        while True:
            disc = choose('Your image of the Wii disc', kinds=[('Wii disc images', '*.iso *.rvz *.wbfs *.wia *.ciso *.gcz'), ('All files', '*.*')])
            if os.path.isfile(disc) or os.path.isdir(os.path.join(disc or '?', 'sys')): break
            print('That is not a disc image. Try again.')

    head(3, 'YOUR PC VERSION')
    print('The folder of the original Rayman Origins for PC (2012), for the HD textures and films. The GOG version is tested,\n'
          'the Steam version should work too. Not the Enhanced Edition. In Steam: right-click the game, Manage, Browse local files.')
    ok = lambda p: bool(p) and any(os.path.isfile(os.path.join(p, *q, 'bundle_PC.ipk')) for q in ((), ('GameData',)))
    pf = os.environ.get('ProgramFiles(x86)', r'C:\Program Files (x86)'); pc = ''
    if again and ok(old['pc']): pc = old['pc']
    for p in () if pc else (old.get('pc'), r'C:\GOG Games\Rayman Origins', pf + r'\GOG Galaxy\Games\Rayman Origins', pf + r'\Steam\steamapps\common\Rayman Origins',
              pf + r'\Ubisoft\Ubisoft Game Launcher\games\Rayman Origins'):
        if ok(p):
            if yes('\nFound %s. Use it?' % p): pc = p
            break
    while not ok(pc):
        pc = choose('The folder of Rayman Origins for PC', folder=True)
        if not ok(pc): print('No GameData\\bundle_PC.ipk in that folder. Choose the folder that has GameData in it.')

    if not again: print('\nYour own icon.png (128x128), tv.png (1280x720) and drc.png (854x480) for the Wii U Menu and the boot screen?')
    if not again: pics = choose('Folder with your pictures', folder=True) if yes('Use your own pictures? (n = they are made from your game)') else ''
    with open(SAVED, 'w', encoding='utf-8') as f: json.dump({'disc': disc, 'pc': pc, 'pictures': pics}, f)

    head(4, 'BUILDING')
    args = ['--disc', disc, '--pc', pc, '--glslcompiler', glsl]
    if pics: args += ['--pictures', pics]
    b.main(args)

    out = os.path.join(ROOT, 'build', 'out'); print('\n' + '=' * 70 + '\n  READY\n' + '=' * 70)
    if to_card(out): print('\nPut the card back in the Wii U, start Aroma and choose Rayman Origins: Wii U Edition in the Wii U Menu.')
    else: print('\nFOR THE SD CARD\n  1. Copy the folders in build\\out\\sd ("wiiu" and "rayman") to the root of your SD card (6 GB).\n'
                '  2. Start Aroma on the Wii U and choose Rayman Origins: Wii U Edition in the Wii U Menu.')
    print('\nA newer version later on? Double-click "Update.bat" in this folder.')
    print('\nHave fun! Keep these files to yourself: they contain the game.')
    try: os.startfile(out)
    except OSError: pass


if __name__ == '__main__':
    try: main('--again' in sys.argv)
    except (KeyboardInterrupt, EOFError): print('\nStopped.')
