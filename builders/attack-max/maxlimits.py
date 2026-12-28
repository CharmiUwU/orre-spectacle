"""limits.json: what keeps the scenes from flickering, and a few repairs. This module changes the baked effects and the places by it."""
import json
from pathlib import Path
import struct

import dmxk
import emitter
import extra

LIMITS = json.loads((Path(__file__).resolve().parent / 'limits.json').read_text())
FIELDS = {name: ('>%d%s' % (count, emitter.rec.KIND[kind]), at) for name, kind, count, at in emitter.rec.LAYOUT}
CURVES = {'alpha0': (1, 'n_alpha_keys'), 'scale': (4, 'n_scale_keys')}         # its number among the record's six curves, its count
KEYS = 8                                        # a curve has room for so many


def move_of(key):
    return key.removesuffix('-shock').removesuffix('-turn').removesuffix('-only')


def rules(part, key):
    return [r for r in LIMITS[part] if move_of(key) in r['moves']]


def records(blob):
    """(set, emitter, number of its record, where that stands) for every emitter of a key's effects"""
    t = dmxk.tables(blob)
    for i in range(t['nsets']):
        at = t['sets'] + 0x40 * i
        first, count = struct.unpack_from('>HH', blob, at + 48)
        for k in range(first, first + count):
            place = t['rec'] + t['rsz'] * k
            yield dmxk.cstr(blob[at:at + 48]), dmxk.cstr(blob[place:place + 32]), k, place


def curve(blob, at, rule):
    """a curve with another last value, or with one more key"""
    number, count = CURVES[rule['curve']]
    counter, start = at + FIELDS[count][1], at + FIELDS['curves'][1] + 128 * number
    keys = [struct.unpack_from('>4f', blob, start + 16 * k) for k in range(blob[counter])]
    keys = [(round(t, 4), round(v, 4)) for v, _, _, t in keys]
    if 'last' in rule:
        keys[-1] = keys[-1][0], rule['last']
    else:
        keys = sorted(keys + [tuple(rule['put_in'])])
    if len(keys) > KEYS:
        raise ValueError('A curve with more than %d keys.' % KEYS)
    blob[counter] = len(keys)
    for k in range(KEYS):
        t, v = keys[min(k, len(keys) - 1)]
        struct.pack_into('>4f', blob, start + 16 * k, v, v, v, t)


def effects(key, blob):
    """the effects of a key with the changes that limits.json has for its emitters"""
    blob, found = bytearray(blob), list(records(blob))
    for rule in rules('emitters', key):
        hits = [at for name, e, _, at in found if name.endswith(rule['set']) and e == rule['emitter']]
        if not hits and move_of(key) == key:
            raise ValueError('%s has no emitter %s in %s.' % (key, rule['emitter'], rule['set']))
        for at in hits:
            if 'curve' in rule:
                curve(blob, at, rule)
            else:
                fmt, offset = FIELDS[rule['field']]
                struct.pack_into(fmt, blob, at + offset, *(rule['to'] if isinstance(rule['to'], list) else [rule['to']]))
    for rule in rules('words', key):
        lists = extra.read(blob)
        for name, e, k, _ in found:
            if name.endswith(rule['set']) and e in rule['emitters']:
                struct.pack_into('>f', blob, lists[k][rule['block']][0] + 4 * rule['word'], rule['to'])
    return bytes(blob)


def begun(key, places):
    """a set (a row of maxplaces.py) that begins on another tick; its first place and size hold from then on"""
    for rule in rules('sets', key):
        start, to = rule['start'], rule['to']
        if places['name'].endswith(rule['set']) and places['start'] == start:
            places = dict(places, start=to, **{part: [(to, to, *r[2:]) if tuple(r[:2]) == (start, start) else r for r in places[part]]
                                               for part in ('tracks', 'sizes')})
    return places
