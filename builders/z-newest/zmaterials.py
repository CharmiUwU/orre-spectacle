"""The materials of an effect bank as Ultra Sun draws them: every picture on its own set of texture coordinates, and the pieces of
a model in the order their artists gave them.

Both are read from the materials' command lists in the cartridge's models.  Nothing changes its size, a second run changes nothing.
"""
from collections import defaultdict
import struct

import numpy as np

import megafx
import sesd
import zbank
from zbank import u16, u32
from zscript import SKIPPED

SEE_THROUGH = 1, 5                     # layers whose meshes are drawn by their distance


def sources(bank, cartridge):
    """{name of a part: [models]} of all models that the scripts of the rows play; several may have the same name"""
    found = defaultdict(set)
    for script in {r[1] for r in zbank.rows(bank)}:
        for r in sesd.parse(cartridge.script(script))[1]:
            if r.command in (0x45, 0x85) and r.group >> 16 not in SKIPPED:
                data = cartridge.effect(r.i(0))
                if data[:4] == b'\0\0\1\0':
                    found[megafx.model_pack(data)[0][0][0][:31]].add(r.i(0))
    return {name: [Model(cartridge, n) for n in sorted(numbers)] for name, numbers in found.items()}


def sections(data):
    p = 16
    while p + 16 <= len(data):
        tag, n = data[p:p + 8].split(b'\0', 1)[0], struct.unpack_from('<I', data, p + 8)[0]
        if not tag and not n:
            break
        yield tag, p, n
        p = (p + 16 + n + 15) & ~15


def commands(data, p, words):
    """(register, value) of a list of the 3DS's drawing commands"""
    end = p + 4 * words
    while p + 8 <= end:
        value, head = struct.unpack_from('<II', data, p)
        p += 8
        register = head & 0xffff
        yield register, value
        for _ in range(head >> 20 & 0x7ff):
            register += head >> 31
            yield register, struct.unpack_from('<I', data, p)[0]
            p += 4
        p = (p + 7) & ~7


def command_list(data, start, length):
    """(priority, layer, number, commands) of a material; the list lies behind its texture units, after a header of eight words"""
    end = start + 16 + length
    best = None
    for p in range((start + 31) & ~15, end - 32, 16):
        n, priority, number, layer = struct.unpack_from('<4I', data, p)
        if 64 <= n <= end - p - 32 and n % 4 == 0 and priority < 256 and layer < 256:
            try:
                found = list(commands(data, p + 32, n // 4))
            except struct.error:
                continue
            if {0x101, 0x107} <= {register for register, _ in found}:
                best = priority, layer, number & 0xffffff, found
    return best


def coordinate_sets(found):
    """The vertex program's first number: which set of coordinates each of the three pictures lies on.  None: not said."""
    sets, words = None, None
    for register, value in found:
        if register == 0x2c0:
            words = [] if value == 0x80000000 else None
        elif 0x2c1 <= register <= 0x2c8 and words is not None:
            words.append(value)
            if len(words) == 4:
                sets, words = [struct.unpack('<f', struct.pack('<I', w))[0] for w in reversed(words)], None
    return sets


class Model:
    """A model of the cartridge, as far as the order and the pictures of its materials go."""

    def __init__(self, cartridge, number):
        pack = cartridge.effect(number)
        self.data = pack[megafx.model_pack(pack)[0][0][1]:]
        self.gf = cartridge.model(number)
        self.names = [m['name'] for m in self.gf['materials']]
        self.lists = [command_list(self.data, p, n) for tag, p, n in sections(self.data) if tag == b'material']
        self._moved = self._order = None

    def moved(self):
        """{number of a material: (sets its pictures take, coordinates of the converter's three columns)} where they are not
        what the converter took: set 0 1 2 in this order, or set 0 for want of the other"""
        if self._moved is None:
            self._moved = {}
            for number, (material, commands_) in enumerate(zip(self.gf['materials'], self.lists)):
                units = [t['unit'] for t in material['tex_coords']]
                sets = coordinate_sets(commands_[3]) if commands_ else None
                if sets is None or not units:
                    continue
                want = [int(round(sets[k])) if k in units else None for k in range(3)]
                if any(w not in (None, k) for k, w in enumerate(want)):
                    columns = self.columns(material['name'], want)
                    if columns:
                        self._moved[number] = want, columns
        return self._moved

    def columns(self, material, want):
        columns, wrong = [set(), set(), set()], False
        for mesh in self.gf['meshes']:
            for s in mesh['submeshes']:
                if s['name'] != material or not s['triangles']:
                    continue
                have = [s.get(f'uv{k}') or None for k in range(3)]
                for k, w in enumerate(want):
                    if w is not None:
                        taken = have[k] or have[0]
                        wrong |= taken is not have[w] and not np.allclose(taken, have[w])
                corners = [c for t in s['triangles'] for c in t]
                for k in range(3):
                    taken = have[k] or have[0]
                    columns[k].update(tuple(float(np.float32(x)) for x in taken[c]) for c in corners)
        return columns if wrong else None

    def order(self):
        """[(priority, layer, number, middle)] of the materials"""
        if self._order is None:
            self._order = []
            for material, found, middle in zip(self.gf['materials'], self.lists, self.middles()):
                own = material['render_priority'], material['render_layer']
                if found and found[:2] != own:
                    raise ValueError(f"{material['name']}: two readings of its layer and priority")
                self._order.append((*own, found[2] if found else 0, middle))
        return self._order

    def middles(self):
        """[(1, or 2 for the mean of several, x, y, z, mesh or -1) or None]: the middle of the box of the mesh each material is on"""
        boxes = [p + 16 for tag, p, _ in sections(self.data) if tag == b'mesh']
        if len(boxes) != len(self.gf['meshes']):
            raise ValueError('A model has other meshes than its file says')
        found, on = [[] for _ in self.names], [set() for _ in self.names]
        for i, (p, mesh) in enumerate(zip(boxes, self.gf['meshes'])):
            low, high = struct.unpack_from('<3f', self.data, p + 0x48), struct.unpack_from('<3f', self.data, p + 0x58)
            middle = tuple((a + b) * .5 * megafx.UNIT for a, b in zip(low, high))
            for s in mesh['submeshes']:
                if s['name'] in self.names and s['triangles']:
                    k = self.names.index(s['name'])
                    on[k].add(i)
                    if middle not in found[k]:
                        found[k].append(middle)
        return [(1 if len(f) == 1 else 2, *(sum(m[k] for m in f) / len(f) for k in range(3)), min(o) if len(o) == 1 else -1)
                if f else None for f, o in zip(found, on)]


def parts(bank):
    """(name, offset) of every part of every effect in a bank"""
    for at in sorted({r[4] for r in zbank.rows(bank)}):
        for i in range(u32(bank, at + 8)):
            p = at + u32(bank, at + u32(bank, at + 12) + 4 * i)
            yield bytes(bank[p:p + 32]).split(b'\0')[0].decode('latin1'), p


def uv(bank, models):
    """Which of its mesh's sets of coordinates a picture lies on is said in the material's command list; the converter gave picture k
    the set k.  The bank holds three columns for each corner, so they are only exchanged."""
    for name, p in parts(bank):
        need = {}
        for model in models.get(name, ()):
            for number, (want, columns) in model.moved().items():
                if need.setdefault(number, (want, columns))[0] != want:
                    raise ValueError(f'Two models of the name {name} disagree about their pictures')
        for k in range(u16(bank, p + 0x26)):
            number, _, corners, at = struct.unpack_from('>HHII', bank, p + u32(bank, p + 0x38) + 16 * k)
            if number not in need or not corners:
                continue
            want, columns = need[number]
            v = np.frombuffer(memoryview(bank), '>f4', corners * 10, p + at).reshape(corners, 10)
            have = [v[:, 4 + 2 * q:6 + 2 * q].copy() for q in range(3)]
            points = [{(float(x), float(y)) for x, y in column} for column in have]
            if all(points[q] <= columns[q] for q in range(3)):
                v[:, 4:10] = np.hstack([have[q if w is None else w] for q, w in enumerate(want)])
            elif not all(w is None or points[q] <= columns[w] for q, w in enumerate(want)):
                raise ValueError(f'{name}: the corners are not those of the model in the cartridge')


def prio(bank, models):
    """The 3DS sorts all pieces of a picture by layer and priority, in the see-through layers then the farthest mesh first, in the
    others by a number of the material.  The pieces of every part are put in this order; where only the distance between two meshes
    decides, the file's order stays.  So that the player can do the same across several models a material also says
      +0x0D u8  its priority + 1;  +0x0E u8  1: the middle of its mesh's box follows (2: the mean of its meshes' middles)
      +0x2C, +0xF8, +0xFC f32  that middle"""
    for name, p in parts(bank):
        count, pieces = u16(bank, p + 0x24), u16(bank, p + 0x26)
        materials, first = p + u32(bank, p + 0x34), p + u32(bank, p + 0x38)
        fit = [o for o in (m.order() for m in models.get(name, ()))
               if len(o) == count and all(o[k][1] == bank[materials + 256 * k + 7] for k in range(count))]
        if not fit or any(o != fit[0] for o in fit):
            continue
        own = fit[0]
        for k, (priority, _, _, middle) in enumerate(own):
            m = materials + 256 * k
            data = struct.pack('>BBx3f', priority + 1, *(middle[:4] if middle else (0, 0, 0, 0)))
            bank[m + 13:m + 16], bank[m + 44:m + 48], bank[m + 248:m + 256] = data[:3], data[3:7], data[7:]
        listed = [bytes(bank[first + 16 * k:first + 16 * k + 16]) for k in range(pieces)]
        bank[first:first + 16 * pieces] = b''.join(in_order(listed, own))


def in_order(pieces, own):
    def mesh(number):
        priority, layer, _, middle = own[number]
        return layer, priority, middle[4] if middle and middle[4] >= 0 else f'm{number}'

    first = {}
    for k, piece in enumerate(pieces):
        first.setdefault(mesh(u16(piece, 0)), k)

    def key(piece):
        number = u16(piece, 0)
        priority, layer, place, _ = own[number]
        return layer, priority, first[mesh(number)] if layer in SEE_THROUGH else 0, place
    return sorted(pieces, key=key)
