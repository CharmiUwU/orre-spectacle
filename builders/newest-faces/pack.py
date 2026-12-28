"""Packs of battle models: a head, then parts. A part is a tag, its size, how many rows it has and the rows; a row's pictures and
models each stand behind their size. Every one of them begins at a multiple of four bytes."""
import contextlib
import mmap
import struct

from tools.common import require

HEAD = 16
FACTS = 0x11C                           # what a species row holds between its numbers and its name


def padded(n):
    return (n + 3) & ~3


class Pack:
    def __init__(self, path):
        with open(path, 'rb') as file:
            self.data = mmap.mmap(file.fileno(), 0, access=mmap.ACCESS_READ)
        require(self.data[:8] == b'CPKM\0\0\0\2', f'{path} is no pack of battle models')
        self.head, self.parts, at = self.data[:HEAD], {}, HEAD
        for _ in range(self.u32(8)):
            tag, size = self.data[at:at + 4].decode(), self.u32(at + 4)
            require(tag not in self.parts, f'{path} has two parts {tag}')
            self.parts[tag] = at + 8, size
            at = padded(at + 8 + size)
        require(padded(at) == padded(len(self.data)), f'{path} is not complete')

    def u32(self, at):
        return struct.unpack_from('>I', self.data, at)[0]

    def u16(self, at, count):
        return struct.unpack_from('>%dH' % count, self.data, at)

    def count(self, tag):
        return self.u32(self.parts[tag][0])

    def part(self, tag):
        """a whole part as it is"""
        at, size = self.parts[tag]
        return self.data[at:at + size]

    def _pieces(self, at, count):
        """pieces with their size in front, and where they end"""
        pieces = []
        for _ in range(count):
            size = self.u32(at)
            pieces.append(self.data[at + 4:at + 4 + size])
            at = padded(at + 4 + size)
        return pieces, at

    def models(self, tag, with_pieces=True):
        """rows of a part with models: (row, form, everything in front of its pieces, [model, shiny, pictures ...])"""
        at = self.parts[tag][0] + 4
        for _ in range(self.count(tag)):
            row, form = self.u16(at, 2)
            start, count = at, 2
            if tag == 'SPEC':
                form, count = 0, 6
                at = padded(at + 8 + FACTS + 2 * self.u16(at + 4, 1)[0])
            else:
                at += 4
            head = self.data[start:at]
            if with_pieces:
                pieces, at = self._pieces(at, count)
            else:
                pieces = None
                for _ in range(count):
                    at = padded(at + 4 + self.u32(at))
            yield row, form if tag == 'FORM' else 0, head, pieces

    def faces(self):
        """(row, form, everything in front of the picture, the picture)"""
        at = self.parts['FFAC'][0] + 4
        for _ in range(self.count('FFAC')):
            row, form, name, _ = self.u16(at, 4)
            start, at = at, padded(at + 8 + 2 * name)
            head = self.data[start:at]
            (face,), at = self._pieces(at, 1)
            yield row, form, head, face

    def _icons(self, at, width, height):
        """the two menu pictures of a look, each with the colours it uses, and where they end"""
        icons = []
        for _ in range(2):
            colours, = self.u16(at, 1)
            start, at = at, padded(padded(at + 4 + 2 * colours) + width * height) if colours else at + 4
            icons.append(self.data[start:at])
        return icons, at

    def boxes(self):
        """(row, form, [picture, shiny picture], width and height of the menu pictures, the two of them)"""
        at = self.parts['FBOX'][0] + 4
        for _ in range(self.count('FBOX')):
            row, form = self.u16(at, 2)
            bodies, at = self._pieces(at + 4, 2)
            size = self.data[at], self.data[at + 1]
            icons, at = self._icons(at + 4, *size) if all(size) else ([], at + 4)
            yield row, form, bodies, size, icons

    def icons(self):
        """(row, width and height, the two menu pictures)"""
        at = self.parts['ICON'][0] + 4
        for _ in range(self.count('ICON')):
            row, size = self.u16(at, 1)[0], (self.data[at + 2], self.data[at + 3])
            icons, at = self._icons(at + 4, *size)
            yield row, size, icons


class Writer:
    """a new pack, written from front to back"""
    def __init__(self, path, head, parts):
        self.file = open(path, 'wb')
        self.file.write(head[:8] + struct.pack('>I', parts) + head[12:HEAD])
        self.rows = 0

    @contextlib.contextmanager
    def part(self, tag):
        """the rows written inside belong to this part"""
        start, self.rows = self.file.tell(), 0
        self.file.write(tag.encode() + bytes(8))
        yield
        end = self.file.tell()
        self.file.seek(start + 4)
        self.file.write(struct.pack('>2I', end - start - 8, self.rows))
        self.file.seek(end)
        self.fill()

    def whole(self, tag, data):
        """a part as another pack has it"""
        self.file.write(tag.encode() + struct.pack('>I', len(data)) + data)
        self.fill()

    def fill(self):
        self.file.write(bytes(-self.file.tell() % 4))

    def row(self, head, pieces=()):
        self.file.write(head)
        self.rows += 1
        for piece in pieces:
            self.file.write(struct.pack('>I', len(piece)))
            self.file.write(piece)
            self.fill()

    def close(self):
        self.file.close()
