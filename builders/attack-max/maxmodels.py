"""The models of the Max and G-Max Moves with Sword's own materials, motions and colour commands.

The first edition packed 19 models for these moves, each with one motion and without its materials. Here every object of a script gets a
model of its own: skin and joints are the packed ones; the joints are read out at the frame that the script's speed commands (c150) give for
every tick of its life, so that it runs at speed 1 from its first tick on; the materials are those of maxlooks.py, moved by its motion (c148) and
by the script (c144 a colour, c145 a value). An object that both sizes of the target share is parted when the script colours it differently
for the two. The place, turn and size of an object stand with the places of the move (maxplaces.py)."""
import hashlib
import struct

import numpy as np

import maxlooks
from maxscript import GIANT, NORMAL
from maxway import Script
import reanim
import remat
from script import cstr, floats, stem
from section import Sec, write_section

PACKED = 19                                     # models of the first edition, at the front of the section
STANDS = 6                                      # the one among them that is never drawn
ROOTS = 'eg773_0812'                            # Drum Solo's roots: packed with fewer frames than their motions have
HEAD = struct.Struct('>12I')                    # of a model's low part: places, normals, weights, joints, attachments, size, ...
MATERIALS = 10                                  # the word there that leads to the materials


def between(rows, frames):
    """rows of numbers at frames that need not be whole"""
    q = np.clip(frames, 0, len(rows) - 1)
    i = q.astype(int)
    j = np.minimum(i + 1, len(rows) - 1)
    t = (q - i).reshape((-1,) + (1,) * (rows.ndim - 1))
    return rows[i] * (1 - t) + rows[j] * t


def frames_of(speeds, first, ticks):
    """the motion's frame on every tick of an object; speeds: {tick of the script: speed from then on}"""
    out, speed = [0.], 1.
    for tick in range(first, first + ticks - 1):
        speed = speeds.get(tick, speed)
        out.append(out[-1] + speed)
    return np.array(out)


def with_joints(low, row, joints, attach):
    """the skin of a low part with other joints"""
    corners, places = row[1], HEAD.unpack_from(low, 0)
    out, at = bytearray(48), []
    parts = [low[p:p + n] for p, n in zip(places, (12 * corners, 12 * corners, 8 * corners))]
    for part in parts + [np.asarray(a).astype('>f4').tobytes() for a in (joints, attach)]:
        out += bytes(-len(out) % 16)
        at.append(len(out))
        out += part
    out += bytes(-len(out) % 16)
    struct.pack_into('>6I', out, 0, *at, len(out))
    return bytes(out)


class Models:
    """the section, its packed models with their motions, and the models that are made anew"""

    def __init__(self, data):
        self.sec = Sec(data)
        self.names = [self.sec.name(i).split('@')[0] for i in range(PACKED)]
        self.low = {i: self.sec.lowpart[i] for i in range(PACKED) if i != STANDS}
        for i, name in enumerate(self.names):   # one was packed without the scale rule of its joints
            if i in self.low and not name.startswith(ROOTS):
                self.low[i] = reanim.redo(name, self.sec.models[i], self.low[i]) or self.low[i]
        self.motions, self.numbers, self.new = {}, {}, []

    def motion_rows(self, name, motion):
        """(frames at 60 a second, joints, 12) of a model in one of Sword's motions, by the scale rule of its own joints"""
        if (name, motion) not in self.motions:
            model = maxlooks.read(name)
            bones, used = model['skeleton'], reanim.used_bones(name, model)
            back = [np.linalg.inv(b) for b in reanim.world(bones, *reanim.locals_(bones, None, 0), True)]
            m, out = reanim.motion(motion), []
            for k in range(m['frames'] + 1):
                w = reanim.world(bones, *reanim.locals_(bones, m, k), True)
                out.append(np.array([((w[b] @ back[b]) if skinned else w[b])[:3, :4].reshape(12) for b, skinned in used]))
            self.motions[name, motion] = np.array(out)
        return self.motions[name, motion]

    def reading(self, key, o, size):
        """(look, joints, attachments, what makes it differ from others) of an object, by the script for one size of the target"""
        name, first, ticks = self.names[o[1]], o[2], o[3] - o[2] + 2
        script = Script(key, size)
        rows = [r for r in script.objects if (r.group, r.start, stem(r)) == (o[0], first, name)]
        if len(rows) != 1:
            raise ValueError('%s: the script starts the model %s %d times.' % (key, name, len(rows)))
        commands, look = script.commands(rows[0], 144, 150), maxlooks.Look(name, ticks)
        motions = [cstr(r.params[:256]).rsplit('/', 1)[-1].split('.')[0] for r in commands if r.idx == 148]
        frames = frames_of({r.start: floats(r, 0, 1)[0] for r in commands if r.idx == 150}, first, ticks)
        if motions:
            look.motion(motions[-1], frames)
        for r in sorted((r for r in commands if r.idx in (144, 145)), key=lambda r: r.start):
            look.command(cstr(r.params[:32]), cstr(r.params[32:64]), r.start - first, r.end - first, floats(r, 16, 3 if r.idx == 144 else 1))
        low, (_, weights, packed) = self.low[o[1]], self.sec.models[o[1]][1:4]
        places = HEAD.unpack_from(low, 0)
        if name.startswith(ROOTS):
            joints = self.motion_rows(name, motions[-1])
        else:
            joints = np.frombuffer(low, '>f4', 12 * weights * packed, places[3]).reshape(packed, weights, 12).astype(float)
        attach = np.frombuffer(low, '>f4', 12 * packed, places[4]).reshape(packed, 12).astype(float)
        joints, attach = between(joints, frames), between(attach, frames)
        moved = hashlib.sha1(np.round(joints, 4).tobytes() + np.round(attach, 4).tobytes()).hexdigest()
        return look, joints, attach, (name, moved, look.digest())

    def anew(self, key, o):
        """the rows of an object with models of its own"""
        read = [(size, *self.reading(key, o, size)) for size in ((o[4],) if o[4] else (NORMAL, GIANT))]
        if len(read) == 2 and read[0][4] == read[1][4]:
            read = [(0, *read[0][1:])]
        for size, look, joints, attach, digest in read:
            if digest not in self.numbers:
                self.numbers[digest] = len(self.new)
                self.new.append(self.model(o, look, joints, attach))
            row = list(o)
            row[1], row[4], row[8], row[9] = ('new', self.numbers[digest]), size, 1., o[2]
            row[11] = [list(e) for e in o[11] if not size or e[3] in (0, size)]
            yield row

    def model(self, o, look, joints, attach):
        row = list(self.sec.models[o[1]])
        row[3] = look.ticks
        low = with_joints(self.low[o[1]], row, joints, attach)
        spec = maxlooks.LOOKS[look.name](look)
        row, low, gx = remat.rebuild(look.name, row, low, spec, look.model['meshes'], scenery=False)
        row[0] = ('%s@%d' % (look.name, len(self.new))).encode()[:31]
        return row, low, gx

    def written(self):
        """the section: the new models in the places of the packed ones that nobody shows any more, then behind all others"""
        sec = self.sec
        for key in sec.keys:
            if not key['name'].startswith('move-'):
                key['objs'] = [q for o in key['objs'] for q in (self.anew(key['name'], o) if o[1] in self.low else [o])]
        used = {o[1] for key in sec.keys for o in key['objs'] if isinstance(o[1], int)}
        free = [i for i in range(PACKED) if i not in used]
        where = {}
        for k, (row, low, gx) in enumerate(self.new):
            if free:
                i = free.pop(0)
                sec.models[i], sec.lowpart[i], sec.gxpart[i] = row, low, gx
            else:
                i = len(sec.models)
                sec.models.append(row)
                sec.lowpart.append(low)
                sec.gxpart.append(gx)
            where[k] = i
        sec.nm = len(sec.models)
        for key in sec.keys:
            for o in key['objs']:
                if not isinstance(o[1], int):
                    o[1] = where[o[1][1]]
        return write_section(sec)


def joined(first, second):
    """two sections in one: the second's models get the numbers behind the first's"""
    for key in second.keys:
        for o in key['objs']:
            o[1] += first.nm if o[1] >= 0 else 0
    for part in ('models', 'lowpart', 'gxpart', 'keys'):
        setattr(first, part, getattr(first, part) + getattr(second, part))
    first.nm, first.nk = len(first.models), len(first.keys)
    if len({key['name'] for key in first.keys}) != first.nk:
        raise ValueError('A move has models in both sections.')
    return first


def section(data):
    """the section of the move models with the objects of all Max and G-Max Moves made anew"""
    return Models(data).written()
