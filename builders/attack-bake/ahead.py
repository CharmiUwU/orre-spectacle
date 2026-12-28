"""What the last steps on the joined pack (later.py) need from the games, worked out once: the newest places of all ordinary moves, and
what the commands that start an effect set say in Sword's scripts."""
import struct

from dmxk import cstr
import origins
import scarletplaces
import script

START, SHOT, GLIDE = 95, 47, 50         # the commands that start a set and that place the camera
# Its size comes one tick after its start; the game shows both in one picture, here it had the wrong one on that tick.
LATE = {'move-53': ('ew053_fire_splash', 81)}


def cuts(names):
    """{(set, start, end): the cut} of these scripts: sets that end one picture (two ticks) after a cut of the camera"""
    out = {}
    for name in names:
        records = script.load(name).records
        cut = set()
        for r in records:
            c = script.cond(r)
            if r.idx in (SHOT, GLIDE) and r.start == r.end and not (
                    c.get('side') in (2, 3) or c.get('c6') == 66 or c.get('c0') in (2, 4, 6) or c.get('c5') == 64):
                cut.add(r.start)
        for r in records:
            if r.idx == START:
                before = [t for t in cut if r.start < t < r.end and r.end // 2 - t // 2 == 1]
                if before:
                    out[script.stem(r), r.start, r.end] = max(before)
    return out


def with_the_cut(sets, names):
    """the sets of a key; one that would outlast a cut by a single picture ends with it"""
    ends, out = cuts(names), []
    for s in sets:
        head = bytearray(s['head'])
        start, end = struct.unpack_from('>2h', head, 0x30)
        struct.pack_into('>h', head, 0x32, ends.get((cstr(head[:48]), start, end), end))
        out.append(dict(s, head=bytes(head)))
    return out


def at_once(sets, name, start):
    """what the set `name` does one tick after its start happens with it"""
    def early(rows, step):
        b = bytearray(rows)
        for o in range(0, len(b), step):
            if struct.unpack_from('>2h', b, o) == (start + 1, start + 1):
                struct.pack_into('>2h', b, o, start, start)
        return bytes(b)
    return [dict(s, tracks=early(s['tracks'], 0x1C), scales=early(s['scales'], 0x14))
            if (cstr(s['head'][:48]), struct.unpack_from('>h', s['head'], 0x30)[0]) == (name, start) else s for s in sets]


def newest(placed, scripts, games, notes):
    """{key: its sets} for all ordinary moves

    placed    the places in the pack (dmpl.read)
    scripts   {key: names of its scripts} for Sword's moves; all other keys are Scarlet's and Z-A's
    games     scenes.Scenes"""
    out = {}
    for key, k in placed.items():
        n = origins.number(key)
        if n is None or n in origins.PARTNER:
            continue
        sets = k['sets']
        if key in scripts:
            sets = with_the_cut(sets, scripts[key])
        else:
            sets = scarletplaces.places(key, sets, games, notes)
        if key in LATE:
            sets = at_once(sets, *LATE[key])
        out[key] = dict(blob=0, sets=sets)
    return out


def starts():
    """{set: [[script, tick, group, ticks its effect has run already, drawing pass, kind of battle, size of the target]]}"""
    out = {}
    for name in script.names():
        for r in script.load(name).records:
            if r.idx == START:
                step, begun = struct.unpack_from('<2i', r.params, 4 * 67)
                out.setdefault(script.stem(r), []).append([name, r.start, r.group, begun, step, r.opts[0], r.opts[4]])
    return out
