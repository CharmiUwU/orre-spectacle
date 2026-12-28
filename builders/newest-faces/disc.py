"""The pictures of Pokemon that XD's disc has. The game's sharp set replaces them by name, so their names are worked out here, and which species shows which."""
import struct

from tools.gcdisc import Disc, Fsys, be32

import gx

INDEXED = 1                             # a picture of 256 colours
SPECIES, ROW, TABLE = 413, 0x124, 0x29DA8   # the game's species, the bytes of a row, where the table starts
ICONS = 0x118, 0x120                    # in a row: the numbers of the normal and of the shiny box icon


class Pictures:
    def __init__(self, path):
        self.disc = Disc(path)
        self.faces, self.icons = self.named('poke_face.fsys', 0), self.named('poke_dance.fsys', 0xA0)

    def members(self, archive):
        """(name, number, bytes) of everything in an archive"""
        data = self.disc.read(archive)
        box = Fsys(data)
        table = be32(data, be32(data, 0x18))
        for e in box.entries:
            yield e.name, be32(data, be32(data, table + 4 * e.index)), box.extract(e)

    def member(self, archive, name=None):
        return next(data for own, _, data in self.members(archive) if name in (None, own))

    def named(self, archive, at):
        """{name: (width, height, name of its sharp picture, number)}; at: where the picture starts in its file"""
        out = {}
        for name, number, data in self.members(archive):
            w, h = struct.unpack_from('>HH', data, at)
            if be32(data, at + 8) == INDEXED:
                texels, colours = at + be32(data, at + 0x28), at + be32(data, at + 0x48)
                size = (w + 7) // 8 * ((h + 3) // 4) * 32
                out[name] = w, h, gx.indexed_name(w, h, data[texels:texels + size], data[colours:colours + 512]), number
        return out

    def species(self):
        """{species: (its face, its normal box icon, its shiny one)} by the names on the disc"""
        table, out = self.member('common.fsys', 'common_rel'), {}
        icon = {number: name for name, (_, _, _, number) in self.icons.items()}
        for i in range(1, SPECIES):
            two = [icon.get(be32(table, TABLE + ROW * i + k)) for k in ICONS]
            face = 'face201a' if i == 201 else 'face%03d' % i
            if two[0] and two[1] and face in self.faces:
                out[i] = face, *two
        return out
