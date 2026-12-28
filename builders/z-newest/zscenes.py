"""The base bank's Z-Moves and ordinary moves, each just as Ultra Sun plays its script.

A scene's block keeps its models, pictures and particles; what the script does with them is written anew behind them (ztracks.py,
zopenings.py), and so are the camera, the ways and poses of the two and their actions.  Only the common opening keeps its list.  Then:

  the pooled groups' models and sets that a scene lacks are put behind its own (zadded.py)
  what ends in the very frame its shot does is no longer drawn in the next one
  the script's colours over the stage are as strong as it says, and the dark blue behind a hidden arena is out
  the arena, the move's own ground and the camera change over in the same tick
  the pictures in between, worked out across a cut or where a picture starts over, are held there (between.py)
  the materials get the faces they leave out, their blend equation and their depth test (states.py), the ribbons their own numbers"""
import struct

import numpy as np

import between
import megafx
import particles
import states
import zadded
import zgroups
import zopenings
import zparticles
from zplay import Play
import zscript
import zusers
import ztracks
from ztracks import ACTION, COLOUR_OVER, EVENT, INSTANCE, KEY, OUT, SET, SHOWN, STAGE, VIEW
from zbank import PIECES, ROW, pad, rows, u32

OPENING, ORDINARY = 10000, 20000                 # (a row's number: from here on openings, ordinary moves)
GROUNDS = 3, 8, 10, 12, 13                       # (kinds of models that are a ground or a sky)
NEAR = 14                                        # (ticks within which the ways back to the arena belong together)
PLACES, TURNS = [3, 7, 11], [0, 1, 2, 4, 5, 6, 8, 9, 10]      # (of a bone's twelve numbers)


class Numbers(dict):
    """the number of a thing in a block; what is not there yet comes next"""

    def __init__(self, things):
        super().__init__((thing, k) for k, thing in enumerate(things))
        self.first = len(self)

    def __call__(self, thing):
        return self.setdefault(thing, len(self))

    def new(self):
        return [thing for thing, k in self.items() if k >= self.first]


class Scene:
    """a row of the bank and its block, as arrays"""

    def __init__(self, base, row):
        self.move, self.script, self.ticks = row[:3]
        self.block = pad(bytearray(base[row[4]:row[4] + row[5]]))
        count, events, self.at, events_at = struct.unpack_from('>HHII', self.block, self.list_at())
        keys_at = self.at + 32*count
        self.instances = np.frombuffer(self.block, INSTANCE, count, self.at).copy()
        self.instances['keys'] -= keys_at
        self.keys = np.frombuffer(self.block, KEY, (events_at - keys_at)//24, keys_at).copy()
        self.events = np.frombuffer(self.block, EVENT, events, events_at).copy()
        self.view = np.frombuffer(base, VIEW, row[7], row[6]).copy()
        self.actions = np.frombuffer(base, ACTION, row[11], row[10]).copy()
        self.ends, self.set_ends = [], []
        self.own = {}                            # {word of the row that says where: the piece} of what is not the base's

    def list_at(self):
        """where the block says where its models and events are"""
        return u32(self.block, u32(self.block, 0x1C) + 12)

    def parts(self):
        """where each part begins"""
        return struct.unpack_from('>%dI' % u32(self.block, 8), self.block, u32(self.block, 12))

    def sets(self):
        """the numbers of its sets of particles"""
        at = u32(self.block, 0x34)
        return [u32(self.block, at + u32(self.block, at + 12) + 64*k) for k in range(u32(self.block, at + 8))] if at else []

    def told(self):
        """its models, their keys and its events, but for the ticks at which something is put down"""
        models, events = self.instances.copy(), self.events.copy()
        models['put'] = events['put'] = 0
        return models.tobytes(), self.keys.tobytes(), events.tobytes()

    def write_list(self):
        models, keys_at = self.instances.copy(), self.at + 32*len(self.instances)
        models['keys'] += keys_at
        events_at = keys_at + 24*len(self.keys)
        self.block[self.at:] = models.tobytes() + self.keys.tobytes() + self.events.tobytes() + self.block[events_at + 48*len(self.events):]
        struct.pack_into('>HHII', self.block, self.list_at(), len(models), len(self.events), self.at, events_at)
        pad(self.block)


def play(cartridge, sets, scene, part, number):
    """the script of a scene in the place of what the base has"""
    picture = scene.events[scene.events['kind'] < SET]
    if scene.move >= OPENING and scene.move < ORDINARY:
        scene.instances, scene.keys, events, scene.ends, scene.set_ends = zopenings.tables(cartridge, scene.script, part, number)
    else:
        ordinary = ztracks.ordinary(scene.script)
        played = Play(cartridge, scene.script, zusers.users(cartridge.rom, scene.move))
        swarm = zgroups.swarms(played, sets)
        scene.instances, scene.keys, scene.ends = ztracks.models(played, swarm, part)
        events, scene.set_ends = ztracks.particles(played, swarm, number)
        view = (ztracks.ordinary_camera if ordinary else ztracks.camera)(played, scene.ticks)
        if len(view):
            scene.view = np.frombuffer(between.cameras(view.tobytes()), VIEW)
            scene.own[6] = scene.view.tobytes()
        way, pose = ztracks.bodies(played, scene.ticks)
        scene.own.update({8: way.tobytes(), 12: pose.tobytes()})
        scene.tall = struct.unpack('>2I', struct.pack('>2f', *played.tall))
        if not ordinary:
            scene.actions = ztracks.shown_when(played, scene.actions, scene.ticks)
    events = np.concatenate([picture, events]).astype(EVENT)      # (numpy turns the byte order around)
    scene.events = events[np.argsort(events['first'], kind='stable')]


def end_with_the_shot(scene):
    """The last frame of a range is the first of the next shot where both end together."""
    events, models = scene.events, scene.instances
    cuts = sorted({*map(int, np.flatnonzero(scene.view['cut'][1:] & 1) + 1), *map(int, events['first'][events['kind'] == STAGE])})
    for m, ends in zip(models, scene.ends):
        first, last = int(m['first']), int(m['last'])
        cut = next((c for c in cuts if last - 2 <= c <= last and c > first), None)
        if ends and cut:
            m['last'] = cut - 1
    for k in np.flatnonzero(events['kind'] == SET):
        first, last = int(events['first'][k]), int(events['last'][k])
        cut = next((c for c in cuts if last - 1 <= c <= last + 1 and c > first + 1), None)
        if scene.set_ends[events['run'][k]] and cut:
            events['last'][k] = cut - 2


def colours_as_told(scene, records):
    """The first converters weakened the script's colours over the stage and laid a dark blue over it wherever the arena is hidden."""
    events = scene.events
    own = iter(np.flatnonzero((events['kind'] == COLOUR_OVER) | (events['kind'] == STAGE)))
    for r in sorted((r for r in records if r.command in (0x7b, 0x7c)), key=lambda r: r.first):
        k = next(own)
        if (events['kind'][k], events['first'][k]) != (STAGE if r.command == 0x7c else COLOUR_OVER, 2*r.first):
            raise ValueError('the base bank has other colours over the stage in script %d' % scene.script)
        if r.command == 0x7c:
            events['run'][k] = r.i(0)
            events['kind'][next(own)] = OUT
        else:
            events['value'][k, :4] = [r.f(j) for j in range(4)]


def jumps(view, first, last):
    """the ticks at which the camera is somewhere else at once"""
    step = np.zeros(len(view))
    for name in ('eye', 'aim'):
        step[1:] += np.linalg.norm(np.diff(view[name].astype(float), axis=0), axis=1)
    return [k for k in range(max(3, first), min(last, len(view) - 4) + 1)
            if step[k] > max(30., 5*max(step[k - 2], step[k - 1], step[k + 2], step[k + 3]))]


def back_to_the_arena(scene):
    """The arena, the move's own stage and the camera change over within a few frames of each other: all of them do where the camera jumps,
    or where the last of the move's own ground ends."""
    events, models, actions = scene.events, scene.instances, scene.actions
    first, last = events['first'].astype(int), events['last'].astype(int)
    shown = [k for k in np.flatnonzero((events['kind'] == STAGE) & (events['run'] == 1)) if first[k] > scene.ticks*.7]
    hidden = [first[k] for k in np.flatnonzero((events['kind'] == STAGE) & (events['run'] == 0)) if shown and first[k] >= first[shown[0]]]
    shown = [k for k in shown if first[k] > max(hidden, default=-1)]
    if not shown or not len(scene.view):
        return
    begins, ends, told = models['first'].astype(int), models['last'].astype(int), first[shown[0]]
    near = jumps(scene.view, told - NEAR, told + NEAR)
    ground = ends[np.isin(models['kind'], GROUNDS) & (begins < told) & (told <= ends) & (ends <= told + 12)]
    at = min(near, key=lambda k: abs(k - told)) if near else max(ground) + 1 if len(ground) else told
    # The script's colour over its stage goes with the stage: some never take it back.
    colour = next((events['value'][k, 3] for k in np.flatnonzero((events['kind'] == COLOUR_OVER) & (first <= at))[::-1]), 0.)
    if colour > .004:
        k = np.flatnonzero((events['kind'] == OUT) & (first == told))[-1]
        events['kind'][k], events['first'][k], events['last'][k], events['value'][k, :4] = COLOUR_OVER, at, at, 0.
    for k in shown:
        if abs(first[k] - at) <= NEAR:
            events['first'][k] = events['last'][k] = at
    models['last'][(begins < at) & (at <= ends) & (ends <= at + 12)] = at - 1
    events['last'][(events['kind'] == SET) & (first < at - 1) & (at - 1 <= last) & (last <= at + 12)] = at - 2
    again = (actions['kind'] == SHOWN) & (actions['value'] == 1) & (actions['first'] == actions['last'])
    again &= (actions['first'] > at) & (actions['first'] <= at + 16)
    actions['first'][again] = actions['last'][again] = at


def wait_for_the_stage(scene):
    """Some scripts go dark over the last picture of the common opening and only then put their stage up.  Here the battle's own picture
    stands before them, so nothing of theirs is seen before their stage: only the picture getting dark."""
    events = scene.events
    at = min(map(int, events['first'][(events['kind'] == STAGE) & (events['run'] == 0)]), default=0)
    if 1 <= at <= 13:
        for table, which in ((scene.instances, slice(None)), (events, events['kind'] == SET)):
            first, last = table['first'].astype(int), table['last'].astype(int)
            early, over = np.zeros(len(table), bool), last < at
            early[which] = first[which] < at
            table['first'][early] = np.where(over, 1, at)[early]
            table['last'][early & over] = 0


def bones(part):
    """the bones of a part (bytearray) between the source's 30 pictures a second, where a bone jumps: held there, or the middle beside it"""
    ticks, count = struct.unpack_from('>2H', part, 0x20)
    at = u32(part, 0x30)
    if ticks < 6:
        return
    old = np.frombuffer(bytes(part[at:at + 48*ticks*count]), '>f4').reshape(ticks, count, 12).astype(float)
    new, span = old.copy(), np.abs(old[:, :, PLACES]).max()
    for bone in range(count):
        x = old[:, bone]
        big = np.linalg.norm(x[:, TURNS], axis=1).max() or 1.
        odd, far, near = between.steps(x[:, PLACES])
        _, wide, usual = between.steps(x[:, TURNS]/big)
        jump = (far > np.maximum(max(.3, .03*span), 6*near)) | (wide > np.maximum(.5, 6*usual))
        for k in np.flatnonzero(jump | np.append(jump[1:], False) | np.append(False, jump[:-1])):
            a, m, b = x[odd[k] - 1:odd[k] + 2]
            if jump[k]:
                if min(np.linalg.norm(m - a), np.linalg.norm(m - b)) >= .04*np.linalg.norm(b - a):
                    new[odd[k], bone] = a
                continue
            off = np.abs(m - .5*(a + b))
            if off[PLACES].max() > .75*far[k] + .02*span + .05 or off[TURNS].max() > .75*wide[k]*big + .05*big:
                new[odd[k], bone] = .5*(a + b)
    part[at:at + 48*ticks*count] = new.astype('>f4').tobytes()


def treat_models(cartridge, scene, names):
    whole = memoryview(scene.block)
    for at, (model, _) in zip(scene.parts(), names):
        part, pack = whole[at:], cartridge.effect(model)
        bones(part)
        between.pictures(part)
        states.put(part, pack[megafx.model_pack(pack)[0][0][1]:])
    if u32(whole, 0x34):
        particles.ribbons(whole[u32(whole, 0x34):], cartridge)
    whole.release()


def converted(cartridge, base):
    """the bank (bytes) with all this, {row: [(model, motion) of its parts]}, and the same without those that zadded.py put behind the base's"""
    table, sets, scenes, models, own = rows(base), zparticles.Sets(cartridge), {}, {}, {}
    for r in table:
        if r[4] in scenes:
            continue
        scene = scenes[r[4]] = Scene(base, r)
        records = zscript.selected(cartridge.rom, scene.script)[1]
        part, number = Numbers(ztracks.parts(scene.script, records)), Numbers(scene.sets())
        if part.first != len(scene.parts()):
            raise ValueError('script %d shows %d models, the base bank has %d' % (scene.script, part.first, len(scene.parts())))
        if scene.move:
            before = scene.told()
            play(cartridge, sets, scene, part, number)
            if scene.told() != before:
                scene.at = len(scene.block)      # (behind all the rest)
            end_with_the_shot(scene)
        colours_as_told(scene, records)
        if scene.move < ORDINARY:
            back_to_the_arena(scene)
        if 0 < scene.move < OPENING:
            wait_for_the_stage(scene)
        parts, pictures = zadded.models(cartridge, scene.block, part.new())
        particles_of = zadded.particle_file(cartridge, scene.script, list(number)) if number.new() else b''
        scene.write_list()
        zadded.grow(scene.block, parts, pictures, particles_of)
        if scene.own:
            scene.own[10] = scene.actions.tobytes()
        struct.pack_into('>I', scene.block, 0x30, len(scene.block))
        treat_models(cartridge, scene, list(part))
        for row in (row for row in table if row[4] == r[4]):
            models[row[0]], own[row[0]] = list(part), list(part)[:part.first]
    return write(base, scenes), models, own


def write(base, scenes):
    """the base bank with these scenes, {offset of the block: Scene}.  What rows share is stored once."""
    table = rows(base)
    kept = {r[o]: r[n]*size for r in table for o, n, size in PIECES if r[o] and (o == 4 or o not in scenes[r[4]].own)}
    out, at, places = bytearray(base[:32 + 64*len(table)]), {}, {}
    for o in sorted(kept):
        at[o] = len(pad(out))
        out += scenes[o].block if o in scenes else base[o:o + kept[o]]
    pad(out)
    for i, r in enumerate(table):
        scene = scenes[r[4]]
        r[4], r[5] = at[r[4]], len(scene.block)
        for o, n, size in PIECES[1:]:
            piece = scene.own.get(o)
            if piece is None:
                r[o] = at[r[o]] if r[o] else 0
                continue
            if piece and piece not in places:
                places[piece] = len(out)
                out += piece
                pad(out)
            r[o], r[n] = places.get(piece, 0), len(piece)//size
        if scene.own:
            r[14:] = scene.tall
        ROW.pack_into(out, 32 + 64*i, *r)
    struct.pack_into('>I', out, 16, len(out))
    return out
