"""Started by "Update.bat": looks on GitHub for a newer version, puts it in place of this one and builds the game again
with the choices of last time (wizard.py --again). What was made before stays in the folder build, and the files that
are replaced go to build/update/old."""
import hashlib, io, json, os, re, shutil, subprocess, sys, urllib.request, zipfile

HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
REPO = 'sennecaelen/Rayman-Origins-Wii-U-Edition'
API = 'https://api.github.com/repos/%s/releases/latest' % REPO
KEEP = ('build', '.git')  # never touched
MERGE = 'decomp'          # has the taken apart game in it, so that the next build is quicker: only its own files are replaced


def number(text):
    """'v1.1.2' -> (1, 1, 2), None if it is not a version."""
    m = re.fullmatch(r'v?(\d+)\.(\d+)(?:\.(\d+))?', text.strip())
    return tuple(int(x or 0) for x in m.groups()) if m else None


def version(root):
    """The version of the program in this folder: the one the game itself shows."""
    with open(os.path.join(root, 'port', 'src', 'main.c'), encoding='utf-8') as f:
        m = re.search(r'#define PORT_VERSION "[^"]*?(v[\d.]+)', f.read())
    return m[1] if m else ''


def get(url):
    r = urllib.request.Request(url, headers={'User-Agent': 'Wii-U-Edition-Update', 'Accept': '*/*'})
    with urllib.request.urlopen(r, timeout=60) as f: return f.read()


def latest():
    """(version, address of its ZIP, sha256 of it) of the newest release."""
    d = json.loads(get(API)); tag = d['tag_name']
    for a in d['assets']:
        if a['name'].lower().endswith('.zip') and a['browser_download_url'].startswith('https://github.com/%s/releases/download/' % REPO):
            digest = a.get('digest') or ''
            return tag, a['browser_download_url'], digest[7:] if digest.startswith('sha256:') else ''
    raise ValueError('the release has no ZIP file')


def unpack(data, to):
    """The ZIP's one folder, checked: nothing may land outside it. Returns that folder."""
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        names = z.namelist(); top = names[0].split('/')[0]
        for n in names:
            parts = n.split('/')
            if parts[0] != top or '..' in parts or '\\' in n or ':' in n: raise ValueError('unexpected file in the ZIP: ' + n)
        if z.testzip(): raise ValueError('the ZIP is damaged')
        z.extractall(to)
    new = os.path.join(to, top)
    for n in ('edition/build_edition.py', 'edition/wizard.py', 'port/src/main.c', 'Build Wii U Edition.bat'):
        if not os.path.isfile(os.path.join(new, *n.split('/'))): raise ValueError('the ZIP misses ' + n)
    return new


def parts(new):
    """What is replaced, as paths in the program's folder: whole folders and files, but in decomp one level deeper."""
    out = []
    for n in sorted(os.listdir(new)):
        if n in KEEP: continue
        out += [os.path.join(n, m) for m in sorted(os.listdir(os.path.join(new, n)))] if n == MERGE else [n]
    return out


def replace(new, old, root=ROOT):
    """Moves the program's files to old and the new ones in their place. Puts everything back when something goes wrong."""
    done = []
    try:
        for n in parts(new):
            at, keep = os.path.join(root, n), os.path.join(old, n)
            os.makedirs(os.path.dirname(keep), exist_ok=True); os.makedirs(os.path.dirname(at), exist_ok=True)
            had = os.path.exists(at)
            if had: os.rename(at, keep)
            done.append((n, had))
            os.rename(os.path.join(new, n), at)
    except OSError:
        for n, had in reversed(done):
            at = os.path.join(root, n)
            if os.path.exists(at): os.rename(at, os.path.join(new, n))
            if had: os.rename(os.path.join(old, n), at)
        raise


def yes(q):
    while True:
        a = input(q + ' [y/n] ').strip().lower()
        if a in ('y', 'yes', 'n', 'no'): return a[0] == 'y'


def main():
    here = version(ROOT)
    print('Rayman Origins: Wii U Edition - Update\n\nThis folder has %s. Looking for a newer one...' % here)
    try: tag, url, digest = latest()
    except (OSError, ValueError, KeyError) as e:
        print('\nGitHub could not be reached (%s).\nTry again later, or look at https://github.com/%s/releases' % (e, REPO)); return
    if not number(tag) or not number(here): print('\nCould not compare %s with %s.' % (here, tag)); return
    if number(tag) <= number(here):
        print('\nYou have the newest version.')
        if yes('Build it again anyway, with the choices of last time?'): build()
        return
    print('\n%s is available: https://github.com/%s/releases/tag/%s' % (tag, REPO, tag))
    if os.path.isdir(os.path.join(ROOT, '.git')): print('This folder is a git clone. Get the new version with "git pull".'); return
    if not yes('Download it and build the game again?'): return

    work = os.path.join(ROOT, 'build', 'update')
    if os.path.isdir(work): shutil.rmtree(work)  # of the update before, made here
    os.makedirs(work)
    try:
        data = get(url)
        if digest and hashlib.sha256(data).hexdigest() != digest: raise ValueError('the download is damaged')
        new = unpack(data, os.path.join(work, 'new'))
        if number(version(new)) != number(tag): raise ValueError('the ZIP is not %s' % tag)
        replace(new, os.path.join(work, 'old'))
    except (OSError, ValueError, zipfile.BadZipFile) as e:
        print('\nThe update did not work, and nothing was changed: %s\nClose other programs that use this folder and try again.' % e); return
    print('\n  [ok] This folder has %s now.' % tag)
    build()


def build():
    # a new process, as the program may just have been replaced
    sys.stdout.flush()
    subprocess.run([sys.executable, '-B', os.path.join(ROOT, 'edition', 'wizard.py'), '--again'])


if __name__ == '__main__':
    try: main()
    except (KeyboardInterrupt, EOFError): print('\nStopped.')
