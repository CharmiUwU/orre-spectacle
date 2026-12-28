"""The compiled shaders of an effect archive: the assembly text of every program, its names, and a short number for it.

The container starts 0x60 into the BNSH file: count of variations at +0x1C, offset of their array at +0x20 (all offsets
from the start of the file). A variation (0x40 bytes) points at +0x10 to its program, a program at +8 and +0x28 to its
vertex and pixel code, a code (0x40 bytes) at +8 to its control section (it holds the text) and at +0x10 to the machine
code; their sizes stand at +0x1C and +0x18."""
import hashlib
import re
import struct

import vfxb

KINDS = {'vp': 0x08, 'fp': 0x28}


def blob(d):
    """(version, the BNSH) of the section with the vertex and pixel programs"""
    ver, tops = vfxb.top_sections(d)
    g = next(s for s in tops if s.magic == 'GRSN')
    a = g.off + g.bin
    if d[a:a + 4] != b'BNSH':
        return ver, None
    return ver, d[a:a + struct.unpack_from('<I', d, a + 0x1C)[0]]


def variations(d, names=False):
    """(version, [{'vp' | 'fp': (text or None, offset of the control section, machine code)}]) by shader index"""
    ver, b = blob(d)
    if b is None:
        return ver, []

    def q(o):
        return struct.unpack_from('<Q', b, o)[0]

    def u(o):
        return struct.unpack_from('<I', b, o)[0]
    if b[0x60:0x64] != b'grsc':
        raise ValueError('An effect archive with an unknown shader container.')
    out = []
    for k in range(u(0x7C)):
        p = q(q(0x80) + 0x40 * k + 0x10)
        programs = {}
        for kind, o in KINDS.items():
            c = q(p + o)
            if not c:
                continue
            control, code = q(c + 8), q(c + 0x10)
            part = b[control:control + u(c + 0x1C)]
            m = re.search(rb'!!NV(vp|fp)5\.0', part)
            text = None
            if m:
                end = re.compile(rb'\nEND[\n\x00]').search(part, m.start())
                text = part[m.start():end.start() + 4].decode('latin1')
            programs[kind] = (text, control, b[code:code + u(c + 0x18)])
        if names:
            programs['names'] = reflection(b, p)
        out.append(programs)
    return ver, out


def reflection(b, p):
    """{'vp' | 'fp': {'in' | 'out' | 'tex' | 'cbuf' | 'sbuf': {name: slot}}} of the program at p"""
    def q(o):
        return struct.unpack_from('<Q', b, o)[0]

    def i(o):
        return struct.unpack_from('<i', b, o)[0]

    def names(o):
        r = []
        for k in range(1, (i(o + 4) + 1) if o else 1):
            s = q(o + 8 + 16 * k + 8)
            r.append(b[s + 2:s + 2 + struct.unpack_from('<H', b, s)[0]].decode())
        return r
    ref, out = q(p + 0x78), {}
    if not ref:
        return out
    for kind, o in (('vp', 0), ('fp', 32)):
        r = q(ref + o)
        if not r:
            continue
        first = [0] + [i(r + 40 + 4 * k) for k in range(4)]
        slots = q(r + 56)
        out[kind] = {w: {n: i(slots + 4 * (first[k] + j)) for j, n in enumerate(names(q(r + 8 * k)))}
                     for k, w in enumerate(('in', 'out', 'tex', 'cbuf', 'sbuf'))}
    return out


def number(text):
    """the number of a program: the first 8 hex digits of the SHA-1 of its text, '0' for none"""
    return hashlib.sha1(text.encode('latin1')).hexdigest()[:8] if text else '0'


def ids(d):
    """[pixel program, vertex program] by shader index"""
    return [[number(v[kind][0]) if kind in v else '0' for kind in ('fp', 'vp')] for v in variations(d)[1]]
