"""Puts the baked moves into the first edition's pack of effects, with the places and cameras of their scripts."""
import collections
import json

import dmpl
import dmxk
import entries
import origins
import tracks


def number_of(shot):
    """which camera track a row of a key's schedule plays"""
    return shot[1] | (shot[2] >> 2) << 8


def numbered(shot, n):
    return (shot[0], n & 255, shot[2] & 3 | (n >> 8) << 2, *shot[3:])


def newer_cameras(f, keys):
    """The camera tracks of Sword's newer moves, by the rule for a plain battle. A key without any keeps the view of the battle (Toxic
    Spikes, Stealth Rock, the terrains); tracks that nobody uses any more go"""
    users = collections.Counter(n for k in f['keys'] for n in {number_of(x) for x in k['sched']})
    for k in f['keys']:
        if k['name'] not in keys or not k['sched']:
            continue
        new = tracks.tracks(k['name'], [(origins.script_name(k['name']), 0)])
        if not new:
            k['sched'] = []
            continue
        numbers = [number_of(x) for x in k['sched']]
        if [x[2] & 3 for x in k['sched']] != [kind for *_, kind in new]:
            raise ValueError('%s: its cameras are for other targets than its script\'s' % k['name'])
        for n, (_, rows, count, _) in zip(numbers, new):
            name, _, before = f['cams'][n]
            if rows != before and users[n] > 1:
                raise ValueError('%s shares a camera that comes out otherwise now' % k['name'])
            f['cams'][n] = (name, count, rows)
    used = sorted({number_of(x) for k in f['keys'] for x in k['sched']})
    f['cams'] = [f['cams'][n] for n in used]
    at = {n: i for i, n in enumerate(used)}
    for k in f['keys']:
        k['sched'] = [numbered(x, at[number_of(x)]) for x in k['sched']]


def older_cameras(f, folder):
    """{key: its schedule}; the tracks of the older moves go behind the pack's own, equal ones once"""
    raw, seen, out = (folder / 'cameras/tracks.bin').read_bytes(), {}, collections.defaultdict(list)
    for t in json.loads((folder / 'cameras/tracks.json').read_text()):
        rows = raw[t['off']:t['off'] + t['size']]
        if rows not in seen:
            seen[rows] = len(f['cams'])
            f['cams'].append((t['name'].encode()[:23], t['rows'], rows))
        out[t['key']].append(numbered((0, 0, t['kind'], 0, 0), seen[rows]))
    return out


def older_places(folder, notes):
    """{key: its sets}; their conditions are chosen already, but for the size of the target"""
    joints = json.loads((folder / 'models/attachments.json').read_text())
    placed = json.loads((folder / 'effects/deliver/placements-8.json').read_text())['keys']
    return {key: entries.build(key, v['script'], v['sets'], joints, lambda c: True, notes) for key, v in placed.items()}


def fill(f, files, older):
    """f: the first edition's pack (dmxk.load); files: {key: its baked file}; older: the folder of the stage attack-classic
    -> what could not be said exactly"""
    notes, pictures = [], dmxk.Pics(f)
    sword = set()
    for k in f['keys']:
        if k['name'] in files:
            data = files[k['name']].read_bytes()
            packs = dmxk.names(data)
            dmxk.replace(f, pictures, k['name'], data)
            if not origins.is_scarlet(packs):
                sword.add(k['name'])
    newer_cameras(f, sword)
    shots = older_cameras(f, older)
    before = dmpl.read(f['place'])
    placed = {key: dict(k, sets=origins.places_of(key, notes)) if key in sword else k for key, k in before.items()}
    for key, sets in older_places(older, notes).items():
        placed[key] = dict(blob=len(f['keys']), sets=sets)
        f['keys'].append(dict(name=key, blob=b'', tlist=[], sched=shots[key]))
        dmxk.replace(f, pictures, key, files[key].read_bytes())
    f['place'] = dmpl.write(placed)
    return notes
