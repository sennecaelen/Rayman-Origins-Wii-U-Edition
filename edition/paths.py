"""Where everything is. build_edition.py fills these in from its options (as environment variables, so that the
separate steps and their worker processes see them too)."""
import os, shutil

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WORK = os.path.join(ROOT, 'build', 'work')
OUT = os.path.join(ROOT, 'build', 'out')
DISC = os.environ.get('RO_DISC', '')      # the extracted disc: holds sys/ and files/
PC = os.environ.get('RO_PC', '')          # the PC version's GameData folder
DKP = os.environ.get('RO_DEVKITPRO', '')  # holds devkitPPC/, wut/ and tools/
FFMPEG = os.environ.get('RO_FFMPEG', '')
EDGE = os.environ.get('RO_EDGE', '')
BUNDLE = os.path.join(PC, 'bundle_PC.ipk')

def wii(name): return os.path.join(DISC, 'files', name + '_WII.ipk')

def first(*options):
    """The first of these programs or folders that exists."""
    for o in options:
        if o and os.path.exists(o): return os.path.abspath(o)
        if o and shutil.which(o): return shutil.which(o)
    return ''
