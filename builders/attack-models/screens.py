"""What a move does to the whole picture, as its own script has it: fades, dark plates, the stage's colour, the stage taken away.

    c197 c196  a fade to a colour and back          c332  a plate of a colour at once: on, and its colour and strength
    c333       a plate that grows or goes; mode 1: the stage times a colour (x = v / .3 + 1 - v[3])
    c191       the stage is away (0) from this tick or there again (1)

The first conversion held the picture back: full fades stopped at three quarters, plates at four fifths, and through that grey veil one saw the scene change behind
it. Here they have the script's values and ticks. A key is only made anew if all its other rows come out of its script as they are."""
import json
import os
from pathlib import Path
import runpy
import struct
import sys

import conversion
import gmm
import movemodels
import placing
import scarlet
from section import EVENT

M = gmm.M
FADES, STAGE, PLATE = (196, 197, 333), 191, 332
# converted by themselves: their script plays under these conditions only
RESERVE = {n: {} for n in (742, 747, 748, 750, 752, 753, 775, 777, 810)} | {756: {'c6': 67}, 811: {'c0': 7}}
# Scarlet: the version of a move's script (Electro Shot's second turn, Raging Bull and Ivy Cudgel by the user's form); the moves whose rows were set by hand
FORMS = {905: 'attack', 20873: 'fire', 30873: 'water', 40873: 'fighting', 20904: 'fire', 30904: 'water', 40904: 'grass', 50904: 'rock'}
BY_HAND = 851, 860, 865, 906, 907, 30906


def rows(data):
    return [EVENT.unpack_from(data, i) for i in range(0, len(data), EVENT.size)]


def pack(e):
    return EVENT.pack(*placing.row(e))


def in_order(events):
    return sorted(events, key=lambda e: (e['a'], e['b'], e['c'] != 29))


def field(q):
    """rows with Scarlet's field colours (mask 0) as they are meant: they multiply. A colour holds while its section runs; a reset inside such a section is another
    effect's, a blur's, and is left out"""
    held = [e for e in q if e[2] == 333 and e[6] == 0 and e[12] > 0]
    out = []
    for e in q:
        if e[2] == 333 and e[6] == 0:
            if e[12] <= 0 and any(h[0] <= e[0] < h[1] for h in held):
                continue
            e = e[:5] + (1,) + e[6:]
        out.append(e)
    return out


def giants():
    """{key: script} of the Max Moves, a giant's entrance and return"""
    path = list(sys.path)
    known = runpy.run_path(str(movemodels.BUILDERS / 'max-audio/build.py'))['sets']()
    sys.path[:] = path
    folder = Path(os.environ['ORRE_SWORD']) / 'bin/battle/waza/sequence'
    return {k['key']: k['script'] for k in known if (folder / (k['script'] + '.bseq')).exists()}


class Source:
    """The scripts of the keys of a section. older: the older moves' rows of keys.json and the module with their conditions (attack-classic), for a section that has them"""
    def __init__(self, older=None):
        self.asset, self.giants = placing.ordinary(), giants()
        self.entries = {e['key']: e for e in self.asset.ENTRIES}
        keys, self.choice = older or ((), None)
        self.old = {k['key']: k for k in keys}
        chosen = json.loads((movemodels.BUILDERS / 'motion/selectors.json').read_text())
        self.trinity = set(chosen['scarlet']) - set(BY_HAND) | set(chosen['reserve']) - set(RESERVE)

    def sword(self, key):
        """a move's rows for the screen from Sword's script; None: it has none there"""
        number = int(key[5:])
        if key in self.entries:
            frames, _, records = self.asset.records(self.entries[key])
        elif number in RESERVE:
            frames, records = M.load('ew%d' % number)
            records = [r for r in records if all(RESERVE[number].get(k) == v for k, v in r['cond'].items())]
        else:
            return None
        records = [dict(r, cond={k: v for k, v in r['cond'].items() if k in ('side', 'target_size')}) for r in records]
        name = 'script of ' + key
        M._cache[name] = frames, records
        out = gmm.key_screen(key, name)
        conversion.adapt_tint(out, [])
        plates = [e for e in out if e['c'] == PLATE]
        for i, v in self.words([(e['a'], e['i0']) for e in plates], records):
            plates[i]['v'] = v + [0.]
        return in_order(out + self.stage(records))

    def words(self, plates, records):
        """[(which, its colour and strength)] of the plates (tick, on or off) that are on; two of one tick in the script's order"""
        theirs = [(r['a'], M.u(r, 0) & 255, [gmm.word_float(r, i) for i in range(1, 5)]) for r in records
                  if r['c'] == PLATE and gmm.cond_side_ok({k: v for k, v in r['cond'].items() if k in ('side', 'target_size')})]
        out = []
        for j, plate in enumerate(plates):
            i = next((i for i, w in enumerate(theirs) if w[:2] == plate), None)
            if i is not None:
                v = theirs.pop(i)[2]
                if plate[1]:
                    out.append((j, v))
        return out

    def stage(self, records):
        return [dict(a=r['a'], b=r['a'], c=STAGE, size=int(r['cond'].get('target_size', 0) or 0), ease=0, mode=0, mask=7, i0=M.u(r, 0) & 255, i1=M.u(r, 1) & 255, v=[0.] * 5)
                for r in records if r['c'] == STAGE and gmm.cond_side_ok(r['cond'])]

    def records(self, key):
        """the records of a giant's key or of an older move; None: it is neither"""
        if key in self.giants:
            return M.load(self.giants[key])[1]
        if key in self.old:
            return [dict(r, cond=self.choice.rest(r['cond']), a=r['a'] + at, b=r['b'] + at) for script, at in self.old[key]['parts']
                    for r in M.load(script)[1] if self.choice.ok(r['cond'], script)]
        return None

    def scarlet(self, key):
        """a move's rows for the screen from Scarlet's script; None: it has none there"""
        number = int(key[5:])
        if number not in self.trinity:
            return None
        stem = 'ew%04d' % (number % 10000)
        script = stem + ('_' + FORMS[number] if number in FORMS else '')
        script = scarlet.decode(number, script, movemodels.scarlet('effect/battle_ew/%s/%s.trtml' % (stem, script)))
        out = []
        for e in scarlet.active(script):
            name, a, c, v = e['command'], e['args'], 0, [0.] * 5
            if name == 'Title/Fade/SetFadeOut':
                c, v[:4] = 197, [min(max(x / 255., 0.), 1.) for x in a['FadeColor'] + [a['Alpha']]]
            elif name == 'Title/Fade/SetFadeIn':
                c = 196
            elif name == 'Title/PostEffect/FieldColorParam':
                colour = [min(max(x, 0.), 1.) for x in a['RGB']]
                c, v[:4] = 333, [(x - min(colour)) * .3 for x in colour] + [1. - min(colour)]
            elif name == 'Light/ResetDirectApplier':
                c = 333
            if c:
                out.append(dict(a=e['start'], b=e['end'], c=c, size=0, ease=0, mode=0, mask=0, i0=0, i1=0, v=v))
        return out


def renew(sec, source):
    """the rows of the moves' keys anew from their scripts -> how many keys changed"""
    others = lambda q: sorted(e[:9] if e[2] == PLATE else e for e in q if e[2] not in (*FADES, STAGE))
    ours = lambda q: sorted(e[2] for e in q if e[2] in FADES)
    changed = 0
    for key in sec.keys:
        if not key['name'].startswith('move-'):
            continue
        new = source.sword(key['name'])
        if new is None:
            new = source.scarlet(key['name'])
        if new is None:
            continue
        old, new = rows(key['scr']), rows(b''.join(pack(e) for e in new))
        if others(old) == others(new) and ours(old) == ours(new) and sorted(old) != sorted(field(new)):
            key['scr'] = b''.join(EVENT.pack(*e) for e in field(new))
            changed += 1
    return changed


def stage(sec, source):
    """c191, the plates' own colours and Scarlet's colours, for the keys that lack them and whose script has them -> how many keys changed"""
    changed = 0
    for key in sec.keys:
        name, old = key['name'], rows(key['scr'])
        new, records = field(old), source.records(name)
        if any(e[2] == STAGE for e in old):
            more = []
        elif records is not None:
            more = source.stage(records)
        else:
            more = [e for e in source.sword(name) or () if e['c'] == STAGE] if name.startswith('move-') else []
        if more:
            new = sorted(new + rows(b''.join(pack(e) for e in more)), key=lambda e: (e[0], e[1], e[2] != 29))
        if records is not None:
            plates = [i for i, e in enumerate(new) if e[2] == PLATE]
            for j, v in source.words([(new[i][0], new[i][7]) for i in plates], records):
                new[plates[j]] = new[plates[j]][:9] + struct.unpack('>5f', struct.pack('>5f', *v, 0.))
        if new != old:
            key['scr'] = b''.join(EVENT.pack(*e) for e in new)
            changed += 1
    return changed
