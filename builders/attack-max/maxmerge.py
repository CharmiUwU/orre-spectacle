"""The Max and G-Max Moves put into the pack of all move effects, and what must hold for them there."""
import math
import struct

import dmpl
import dmxk
import later
from maxeffects import SHARED
import maxlimits
import maxplaces
from maxplaces import AURA_KEY, MODEL_ENTRY
from maxscript import GIANT, KEYS, NORMAL
from maxmodels import HEAD, MATERIALS, STANDS
from section import Sec

LONGEST = 1200                                  # ticks of a move
FOREVER = 32000                                 # what every giant wears has no end
POINTS = (0, 2, 3, 4, 5, 6, 7, 8, 11, 12, 13, 14, 15, 16, 30, 31, 32, 33, 34)
KINDS = (1, 2, 3, 4, 5, 8, 9)                   # what a track can count from; 5: a point of a body


def merge(pack, files, models, out):
    """pack: the ordinary moves with the Max Moves of the first edition; files: {key: its new effects}; models: the section of the move models.

    Pictures get their numbers in the order of the keys. A key without sets of its own keeps the first edition's; the last key is new."""
    f = dmxk.load(pack)
    pictures, places = dmxk.Pics(f), dmpl.read(f['place'])
    f['keys'].append(dict(name=AURA_KEY, blob=b'', tlist=[], sched=[]))
    number = {k['name']: i for i, k in enumerate(f['keys'])}
    for key in [*KEYS, AURA_KEY]:
        if SHARED.get(key, key) not in files:
            continue
        if key in files:
            blob = dmxk.replace(f, pictures, key, files[key].read_bytes())
            blob['blob'] = maxlimits.effects(key, blob['blob'])
        places[key] = dict(blob=number[SHARED.get(key, key)], sets=maxplaces.entry(key))
    for k in f['keys']:
        if k['name'] != AURA_KEY:
            k['blob'] = later.passed(k['blob'])
    f['place'], f['dmmd'] = dmpl.write(places), models
    check(f, places, files)
    dmxk.store(out, f)


def check(f, places, files):
    """stops at the first number of these keys that the player could not follow"""
    def need(right, *what):
        if not right:
            raise ValueError('The Max and G-Max Moves: ' + ' '.join(map(str, what)))
    sec, blobs = Sec(f['dmmd']), {k['name']: k['blob'] for k in f['keys']}
    need(len(blobs) == len(f['keys']) and set(places) == {*blobs, *SHARED}, 'effects and places are not of the same keys')
    objects = {k['name']: k['objs'] for k in sec.keys}
    for key in [*KEYS, AURA_KEY]:
        if SHARED.get(key, key) not in files:
            continue
        need(struct.unpack_from('>I', blobs[SHARED.get(key, key)], 0x2C)[0] & 0x100, key, 'still has the effects of the first edition')
        stands = []
        for s in places[key]['sets']:
            name, first, last, stop, size, model = *struct.unpack_from('>48s3h', s['head']), *s['head'][0x36:0x38]
            name = dmxk.cstr(name)
            need(0 <= first <= last <= (FOREVER if key == AURA_KEY else LONGEST) and -1 <= stop <= last, key, name, 'plays at', first, last, stop)
            tracks = list(struct.iter_unpack('>hhBBBBfffhBBBBBB', s['tracks']))
            need(tracks, key, name, 'has no place')
            for t in tracks:
                need(t[0] <= t[1] and all(math.isfinite(v) and abs(v) < 200000 for v in t[6:9]) and t[2] in KINDS and
                     (t[2] != 5 or t[4] <= 1 and t[5] in POINTS), key, name, 'has a place', t)
            for r in struct.iter_unpack('>hhfffBB2x', s['scales']):
                need(r[0] <= r[1] and all(math.isfinite(v) and abs(v) < 10000 for v in r[2:5]), key, name, 'has a size', r)
            if model:
                need(name == MODEL_ENTRY, key, name, 'is marked as a model')
                stands.append((struct.unpack_from('>h', s['head'], 0x3A)[0], first, size))
        for o in objects.get(key, ()):
            if o[1] < 0 or sec.name(o[1]) == sec.name(STANDS):
                continue
            need(HEAD.unpack_from(sec.lowpart[o[1]], 0)[MATERIALS], key, sec.name(o[1]), 'has no materials')
            need(sec.models[o[1]][3] > o[3] - o[2] and o[8:10] == [1, o[2]], key, sec.name(o[1]), 'has too few frames')
            for size in (o[4],) if o[4] else (NORMAL, GIANT):
                need(sum(p[:2] == (o[0], o[2]) and p[2] in (0, size) for p in stands) == 1, key, sec.name(o[1]), 'has not one place')
