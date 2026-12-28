"""The last steps on a pack of effects, when all others have been merged into it. `made` is the folder of this stage, which holds what
they need from the games (ahead.py)."""
import collections
import json
from pathlib import Path
import struct

import dmpl
import dmxk
import emitter
import extra

DRAW_PATH = next(at for name, _, _, at in emitter.rec.LAYOUT if name == 'draw_path')
PASS, UNIT = 42, 39                     # the numbers of EMIT that take the drawing pass and say how long a length of the source is
OWN = 6                                 # a command that starts a set leaves every emitter its own pass
NOT_PLAYED = 1
CLUBS, CLUB = ('move-20904', 'move-30904', 'move-40904', 'move-50904'), 220


def places(src, dst, made):
    """the newest places of all ordinary moves, and the club of Ogerpon's own attacks in its user's hand"""
    f = dmxk.load(src)
    now = dmpl.read(f['place'])
    for key, k in dmpl.read((Path(made) / 'later/places.bin').read_bytes()).items():
        if key not in now:
            raise ValueError('The pack of effects lacks the places of ' + key)
        now[key]['sets'] = k['sets']
    f['place'] = dmpl.write(now)
    f['dmmd'] = club(f['dmmd'])
    return dmxk.store(dst, f)


def club(models):
    """Ivy Cudgel's club winds up before its user, who has none in the hand here, and flies over with the camera"""
    d = bytearray(models)
    n, at = struct.unpack_from('>2I', d, 16)
    for k in range(at, at + 0x40 * n, 0x40):
        if dmxk.cstr(d[k:k + 32]) not in CLUBS:
            continue
        objects, first = struct.unpack_from('>2I', d, k + 32)
        for o in range(first, first + 24 * objects, 24):
            events, e = struct.unpack_from('>HI', d, o + 10)
            placed = [i for i in range(e, e + 32 * events, 32) if struct.unpack_from('>H', d, i + 4)[0] == 125]
            if struct.unpack_from('>h', d, o)[0] != CLUB or len(placed) != 2:
                continue
            start, flight = placed
            d[start + 10] = 0                                       # at the user, upright on the ground 1.5 m before it
            struct.pack_into('>3f', d, start + 12, 0.0, 5.0, 150.0)
            struct.pack_into('>2h', d, flight, 122, 136)            # over to the target while the camera goes there
            d[flight + 7] = 3
    return bytes(d)


def passed(blob):
    """a key's file with the drawing pass of every emitter in its list of blocks: bits 12 to 15 the pass, bit 16 says it is known

    Low passes are drawn first, over all sets together. The usual one is 4 in Sword and 3 in Scarlet and Z-A, whose lengths are
    metres; it is written as 4 for all, so that sets of both kinds stand right beside each other."""
    d, h = bytearray(blob), dmxk.tables(blob)
    for i, blocks in enumerate(extra.read(blob) or ()):
        at, n = blocks.get('EMIT', (0, 0))
        if n <= PASS:
            continue
        step = blob[h['rec'] + h['rsz'] * i + DRAW_PATH]
        if step == 3 and struct.unpack_from('>f', blob, at + 4 * UNIT)[0] > 50:
            step = 4
        word = struct.unpack_from('>I', blob, at + 4 * PASS)[0]
        struct.pack_into('>I', d, at + 4 * PASS, word & ~0x1F000 | step << 12 | 1 << 16)
    return bytes(d)


def passes(src, dst):
    """the pack src with the drawing passes of all its keys -> dst"""
    f = dmxk.load(src)
    for k in f['keys']:
        k['blob'] = passed(k['blob'])
    return dmxk.store(dst, f)


class Starts:
    """What the scripts say of a set in the command that starts it.

    A set of the pack is looked for in one script: the one that starts most of the key's sets at the same tick in the same group, and
    before all others the move's own. There the command of the same tick and group counts, else those of the group, else all of them,
    and only a value that they share."""
    SCRIPT, TICK, GROUP, BEGUN, STEP, BATTLE, SIZE = range(7)

    def __init__(self, made):
        self.rows = json.loads((Path(made) / 'later/starts.json').read_text())

    def of(self, name, size):
        """the commands for our battle: no raid, and the target's size as the entry has it"""
        return [r for r in self.rows.get(name, ()) if r[self.BATTLE] != 6 and (r[self.SIZE] not in (62, 63) or size in (0, r[self.SIZE]))]

    def script(self, key, sets):
        """sets: [(name, start, group, size of the target)]"""
        score = collections.Counter(b for name, start, group, size in sets for b in
                                    {r[self.SCRIPT] for r in self.of(name, size) if (r[self.TICK], r[self.GROUP]) == (start, group)})
        own = key[5:].split('-')[0] if key.startswith('move-') else ''
        if own.isdigit():
            for b in ('ew%03d' % (int(own) % 10000), 'ew%03d_attack' % (int(own) % 10000)):
                score[b] += 1000 if score[b] else 0
        return min(score, key=lambda b: (-score[b], '_poke_only' in b, '_crw' in b, len(b), b), default=None)

    def say(self, script, name, start, group, size, what):
        """the value, None where no command starts the set or where they do not agree"""
        rows = self.of(name, size)
        rows = [r for r in rows if r[self.SCRIPT] == script] or rows
        for some in ([r for r in rows if (r[self.TICK], r[self.GROUP]) == (start, group)], [r for r in rows if r[self.GROUP] == group], rows):
            values = {r[what] for r in some}
            if len(values) == 1:
                return values.pop()
        return None


def described(head):
    """(name, start, group, size of the target) of a set"""
    return dmxk.cstr(head[:48]), struct.unpack_from('>h', head, 0x30)[0], struct.unpack_from('>H', head, 0x3A)[0], head[0x36]


def sets(src, dst, made):
    """The drawing pass that a script gives to a whole set, over those of its emitters (Spacial Rend's glass shows its beams broken, the
    lines of Smart Strike's cut come on top). Sets that share their records get the one that most starts name"""
    f, starts = dmxk.load(src), Starts(made)
    placed = dmpl.read(f['place'])
    for k in f['keys']:
        found = [described(s['head']) for s in placed.get(k['name'], dict(sets=()))['sets'] if s['head'][0x37] != NOT_PLAYED]
        script = starts.script(k['name'], found)
        said = collections.defaultdict(collections.Counter)
        for name, start, group, size in found:
            step = starts.say(script, name, start, group, size, starts.STEP)
            if step is not None:
                said[name][step] += 1
        steps = {name: max(c, key=lambda x: (c[x], x)) for name, c in said.items()}
        if any(step != OWN for step in steps.values()):
            k['blob'] = in_pass(k['blob'], {name: step for name, step in steps.items() if step != OWN})
    return dmxk.store(dst, f)


def in_pass(blob, steps):
    """a key's file with these sets drawn in one pass: {set: pass}"""
    d, h, blocks = bytearray(blob), dmxk.tables(blob), extra.read(blob)
    for o in range(h['sets'], h['sets'] + 0x40 * h['nsets'], 0x40):
        step = steps.get(dmxk.cstr(blob[o:o + 48]))
        if step is None:
            continue
        first, n = struct.unpack_from('>2H', blob, o + 48)
        for i in range(first, first + n):
            if blocks and 'EMIT' in blocks[i]:
                at = blocks[i]['EMIT'][0] + 4 * PASS
                struct.pack_into('>I', d, at, struct.unpack_from('>I', d, at)[0] & ~0x1F000 | step << 12 | 1 << 16)
    return bytes(d)


def begun(src, dst, made):
    """How many ticks of its effect have passed when a set begins (storms and auras are in full swing when their shot begins): byte 0x37
    of its head, 2 to 255; 1 there says that the set does not play"""
    f, starts = dmxk.load(src), Starts(made)
    section = bytearray(f['place'])
    n, at = struct.unpack_from('>2I', section, 8)
    for e in range(at, at + 0x30 * n, 0x30):
        count, first = struct.unpack_from('>2I', section, e + 32)
        heads = range(first, first + 0x50 * count, 0x50)
        found = [described(section[h:h + 0x50]) for h in heads]
        script = starts.script(dmxk.cstr(section[e:e + 32]), found)
        for h, one in zip(heads, found):
            ticks = None if section[h + 0x37] == NOT_PLAYED else starts.say(script, *one, starts.BEGUN)
            if ticks is not None:
                section[h + 0x37] = min(255, ticks) if ticks > 1 else 0
    f['place'] = bytes(section)
    return dmxk.store(dst, f)
