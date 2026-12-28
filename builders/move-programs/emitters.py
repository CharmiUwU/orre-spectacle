"""The emitters that draw with a program of their own, as the games hold them: block, switches, programs and inputs.

The finished effect pack says which archives play and with which pixel program each of their emitters draws. The archives lie in Sword
(names like ew123_ or eg), in Scarlet (names like ew0856_) and, for the moves that came last, in Legends: Z-A."""
import hashlib
import re
import struct

import archives
import bnsh
import trpfs
import vfxb

EMIT = 0x454D4954


def word(d, at):
    return struct.unpack_from('>I', d, at)[0]


def used(pack):
    """{archive: the short numbers of the pixel programs that its emitters draw with}, in the order of the finished pack"""
    out = {}
    for at in (m.start() for m in re.finditer(b'MPTC', pack)):
        sets, start = struct.unpack_from('>2I', pack, at + 8)
        more = word(pack, at + 0x38)
        if not more:
            continue
        for k in range(sets):
            row = at + start + 64 * k
            name = pack[row:row + 48].split(b'\0')[0].decode('latin1')
            first, count = struct.unpack_from('>2H', pack, row + 48)
            for j in range(first, first + count):
                p = at + word(pack, at + more + 4 * j)
                while word(pack, p):
                    if word(pack, p) == EMIT:
                        out.setdefault(name, set()).add('%08x' % word(pack, p + 8 + 4 * 40))
                    p += 8 + 4 * word(pack, p + 4)
    return out


class Games:
    """the effect archives of the three games by name"""

    def __init__(self, scarlet, za):
        scarlet, za = trpfs.FS(scarlet), trpfs.FS(za)
        self.places = [(scarlet, 'effect/battle_ew/{0}/{1}.ptcl'), (za, 'ik_effect/data/battle/ew09/{0}/{1}.ptcl'),
                       (za, 'ik_effect/data/battle/cmn/ready/{1}.ptcl')]

    def read(self, name):
        """(is it Sword's, the archive); None for a set that this edition has put together itself"""
        if (archives.folder() / (name + '.gfpak')).is_file():
            return True, archives.effect(name)
        folder = re.match(r'[^_]*', name).group()
        for files, path in self.places:
            if files.has(path.format(folder, name)):
                return False, files.read(path.format(folder, name))
        return False, None


class Emitter:
    """e: the switches; raw: the block; vertex, pixel: the programs as assembly text; inputs: {vertex input: its number}"""

    def __init__(self, archive, older, e, raw, program):
        self.archive, self.older, self.e, self.raw, self.name = archive, older, e, raw, e['name']
        self.vertex, self.pixel = program['vp'][0], program['fp'][0]
        self.vertex_id, self.pixel_id = identity(self.vertex), identity(self.pixel)
        self.inputs = program['names']['vp']['in']
        self.ribbon = 'sysEmitterPluginAttr0' in self.inputs


def identity(text):
    return hashlib.sha1(text.encode('latin1')).hexdigest()[:12]


def of(archive, older, d):
    """every emitter of an archive that has a pixel program, children after their parents"""
    programs = bnsh.variations(d, names=True)[1]
    ids = [identity(p['fp'][0]) if 'fp' in p else '' for p in programs]
    out = []

    def walk(section, e):
        at = section.off + section.bin
        k = e['shader']['shader_index']
        if ids[k]:
            out.append(Emitter(archive, older, e, d[at:at + vfxb.EMITTER_SIZE], programs[k]))
        for s, child in zip(section.children(), e['children']):
            walk(s, child)
    sets = vfxb.load(d)['sets']
    sections = [s for top in vfxb.top_sections(d)[1] if top.magic == 'ESTA' for s in top.children()]
    for s, known in zip(sections, sets):
        for child, e in zip(s.children(), known['emitters']):
            walk(child, e)
    return out


def drawing(played, games, wanted):
    """{program: the emitters that draw with it}; played: used(..)"""
    short, out = {name[:8] for name in wanted}, {name: [] for name in wanted}
    for archive, ids in played.items():
        if ids & short:
            older, d = games.read(archive)
            for emitter in of(archive, older, d) if d else ():
                if emitter.pixel_id in out:
                    out[emitter.pixel_id].append(emitter)
    return out
