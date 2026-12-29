"""Numbers that the disassembler took for addresses.

The game's class codes and names are CRC32 numbers. A few of them happen to lie where the Wii has the game's code (0x80......),
and the disassembly then has `function+0xC` in their place. Linked for the Wii that gives the same number, but here the code is
somewhere else, so the number changed with it: the bird boss's class code 0x804D1AAC became 0x024AF7C4, the game did not know its
own boss any more, and it slept on whoever hung on its braid. No real address points into the middle of a function.
"""
import re

LIS = re.compile(r'^(/\* \w+ \w+  \w\w \w\w (\w\w) (\w\w) \*/\t(lis r\d+, |addi r\d+, r\d+, ))(?:"[^"]+"|[^\s"+]+)\+0x[0-9A-F]+@(ha|l)$', re.M)
WORD = re.compile(r'^(\s*\.4byte )("[^"]+"|[^\s"+]+)\+0x([0-9A-F]+)$', re.M)


def symbols(path):
    """The address of each function on the Wii."""
    out = {}
    for l in open(path, encoding='utf-8'):
        m = re.match(r'(.+) = \.text:0x([0-9A-F]{8});.*type:function', l)
        if m:
            out[m[1]] = int(m[2], 16)
    return out


def fix(text, functions):
    """The text with the numbers back in, and which ones."""
    done = []

    def code(m):
        v = int(m[2] + m[3], 16)
        if m[5] == 'l' and v >= 0x8000:
            v -= 0x10000
        done.append(m[0].split('\t')[1][:60] + ' -> ' + hex(v))
        return m[1] + str(v)

    def word(m):
        name = m[2].strip('"')
        if name not in functions:
            return m[0]
        v = functions[name] + int(m[3], 16)
        done.append('word ' + hex(v))
        return m[1] + '0x%08X' % v
    return WORD.sub(word, LIS.sub(code, text)), done
