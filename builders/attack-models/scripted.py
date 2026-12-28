"""The models of a list of moves straight from their scripts: a section of move models of its own, with the moves' rows for the screen and for the cameras.

Geometry, skins and motions come from the first conversion (particles/models), its motions then by the joints' own rule (reanim.py), the materials from
matspec.py or the shaders themselves (autospec.py), the places from the script (placing.py). Nothing is fitted by hand."""
import json
from pathlib import Path
import struct

import numpy as np

import asset
import autospec
import conversion
import dmmd
import gmm
import matspec
import placing
import reach
import reanim
import remat
import section

M = gmm.M
LOAD, MOTION, CONFIG, SPEED = 120, 151, 148, 150      # commands of the scripts
NOTHING = section.HEAD.pack(b'DMMD', 1, 0, 32, 0, 32, 32, 0)


def rows_of(entry, choice):
    """a move's frames and the records that play, of all its scripts, with nothing but the target's size left as a condition"""
    out, end = [], 0
    for i, (script, at) in enumerate(entry['parts']):
        frames, records = M.load(script)
        end = max(end, at + frames)
        for r in records:
            if choice.ok(r['cond'], script):
                assert not i or r['c'] not in (LOAD, 110, 135), (script, r['c'], 'a model in a second script')
                out.append(dict(r, cond=choice.rest(r['cond']), a=r['a'] + at, b=r['b'] + at, g=r['g'] + 200 * i))
    return end, out


def segments(o, rows):
    """An object's motions in their order, (tick, name). The script names them, else its config: the motion of that name, or the state its machine begins with. A
    motion whose file says that it repeats is put after itself until the object goes."""
    folder = asset.ROM / 'anm'
    mine = [r for r in rows if r['g'] == o['group'] and o['a'] <= r['a'] <= o['b']]
    found = sorted({(r['a'], M.text(r)) for r in mine if r['c'] == MOTION})
    if not found:
        for r in mine:
            if r['c'] == CONFIG:
                name = Path(M.text(r)).stem
                if not (folder / (name + '.gfbanm')).exists():
                    states = (folder / (name + '.gfbanmcfg')).read_bytes()
                    name = states[:states.index(b'Top/Entry')].rsplit(b'Top/', 1)[1].split(b'\0')[0].decode()
                found = [(r['a'], name)]
                break
    out = []
    for i, (tick, name) in enumerate(found):
        if not (folder / (name + '.gfbanm')).exists():
            return None
        out.append((tick, name))
        about, end = gmm.FB.root((folder / (name + '.gfbanm')).read_bytes()).table(0), found[i + 1][0] if i + 1 < len(found) else o['b']
        if about.has(0) and about.sc(0, 'I'):
            length = round(about.sc(1, 'I') * 60 / about.sc(2, 'I'))
            while out[-1][0] + length < end:
                out.append((out[-1][0] + length, name))
    return out


def objects_of(entry, frames, rows):
    """the models that a move's script loads, with their motions and commands"""
    loads = [r for r in rows if r['c'] == LOAD]
    for load in loads:
        mine = [r for r in rows if r['g'] == load['g']]
        if load['a'] == load['b']:      # (loaded for no time: it stays until its last command)
            load['b'] = max([r['b'] for r in mine if r['c'] in gmm.MODEL_CMDS] + [load['b']])
        for r in mine:
            if r['c'] == 123 and load['a'] <= r['a'] <= load['b']:      # (released)
                load['b'] = r['a']
    name = 'script of ' + entry['key']
    M._cache[name] = frames, [r for r in rows if r['c'] not in (126, 130, 135)]      # (these place it: placing.py)
    objects = gmm.key_objects(entry['key'], name)[0]
    assert len(objects) == len(loads), (entry['key'], len(objects), len(loads))
    for o in objects:
        try:
            o['motion'] = conversion.resolve_motion(o, rows)[0]
        except ValueError:
            o['motion'] = None
        order = segments(o, rows)
        if order and (len(order) > 1 or o['motion'] is None):
            o['mstart'] = order[0][0]
            o['motion'] = order[0][1] if len(order) == 1 else ';'.join('%s@%d' % (motion, tick - o['mstart']) for tick, motion in order)
        o['nodes'] = asset.attached(rows, o['group'])
    return objects, gmm.key_screen(entry['key'], name)


def cameras(rows):
    out = []
    for r in rows:
        size, u, w = r['cond'].get('target_size', 0), (lambda i: M.u(r, i)), (lambda first: [gmm.word_float(r, first + i) for i in range(7)])
        if r['c'] == 47:
            out.append((r['a'], r['b'], 47, size, u(7), w(0), u(8), 0, 0, 0))
        elif r['c'] == 50:
            out.append((r['a'], r['b'], 50, size, u(14), w(2), 0, u(0), u(1), sum((u(10 + i) & 1) << i for i in range(4))))
    return sorted(out, key=lambda t: t[:2])


def in_a_row(name, motion, nodes, seen):
    """a model with several motions one after the other ('name@tick;name@tick')"""
    parts, starts = [], []
    for step in motion.split(';'):
        one, tick = step.split('@')
        c = dict(conversion.raw_model(name, one, nodes))
        c['low'] = reanim.redo(name, [None, c['nv'], c['nb'], c['nf']], c['low'], [one], seen) or c['low']
        parts.append(c)
        starts.append(int(tick))
    end, pick = starts[-1] + parts[-1]['nf'], []
    for f in range(end):
        i = max(j for j, start in enumerate(starts) if start <= f)
        pick.append((i, min(f - starts[i], parts[i]['nf'] - 1)))
    places = [struct.unpack_from('>8I', p['low']) for p in parts]
    matrices = [np.frombuffer(p['low'][L[3]:L[4]], '>f4').reshape(p['nf'], -1) for p, L in zip(parts, places)]
    joints = [np.frombuffer(p['low'][L[4]:L[4] + 48 * p['nf']], '>f4').reshape(p['nf'], 12) for p, L in zip(parts, places)]
    c, L = dict(parts[0]), places[0]
    assert all(p['gx'] == c['gx'] and p['nb'] == c['nb'] for p in parts)
    low = bytearray(c['low'][:L[3]]) + np.array([matrices[i][f] for i, f in pick]).astype('>f4').tobytes()
    struct.pack_into('>I', low, 16, len(low))
    low += np.array([joints[i][f] for i, f in pick]).astype('>f4').tobytes()
    struct.pack_into('>3I', low, 20, *[at + len(low) - L[5] for at in L[5:8]])
    c.update(low=bytes(low + c['low'][L[5]:]), nf=end, nodes={n: np.array([parts[i]['nodes'][n][f] for i, f in pick]) for n in nodes})
    return c


def collect(entries, choice, screen, seen):
    """every model once for each motion, speed and set of lent joints; per move its objects, screen rows, cameras, joints for particles and records"""
    played = {entry['key']: rows_of(entry, choice) for entry in entries}
    loaded = {asset.model_name(r): 0 for _, rows in played.values() for r in rows if r['c'] == LOAD}
    unseen = {n for n in loaded if n != 'cmn_locator' and any(word in n.lower() for word in ('loc', 'null'))}      # (these only lend their joints)
    models, numbers, keys, lent = [], {}, {}, {}
    for entry in entries:
        frames, rows = played[entry['key']]
        rows = [dict(r) for r in rows]
        objects, shown = objects_of(entry, frames, rows)
        conversion.adapt_tint(shown, [])
        shown = screen(entry['key'], shown) if screen else shown
        joints, hung = asset.mapped(rows), []
        if joints:
            lent[entry['key']] = joints
        for o in objects:
            name, motion, nodes = o['model'], o['motion'], tuple(o['nodes'])
            if name == 'cmn_locator':
                o['mi'] = -1
                continue
            speeds = tuple((e['a'], e['v'][0]) for e in o['events'] if e['c'] == SPEED)
            kind = name, motion, nodes, speeds
            if kind not in numbers:
                several = motion and ';' in motion
                c = in_a_row(name, motion, nodes, seen) if several else conversion.raw_model(name, motion, nodes)
                c.update(label=name + ('@' + motion if motion else ''), name='-' if several else name, flags=c['flags'] | (name in unseen))
                if speeds:
                    dmmd.retime(c, o)
                    c['label'] += '#g%d' % o['group']
                numbers[kind] = len(models)
                models.append(c)
            o['mi'] = numbers[kind]
            c = models[o['mi']]
            if 'baked_rates' in c['info']:
                o['speed'] = 1.
            for node, group in joints.get(str(o['group']), {}).items():
                hung.append(dict(o, mi=len(models), group=group, proxy=node))
                models.append(dict(dmmd.proxy(name + '/' + node, c, node), name=name + '/' + node))
        objects += hung
        assert len(objects) <= 16, (entry['key'], len(objects), 'models at once')
        keys[entry['key']] = dict(objects=objects, cameras=cameras(rows), screen=sorted(shown, key=lambda e: (e['a'], e['b'], e['c'] != 29)))
    motions = {n: set() for n in loaded}
    for c in models:
        name, _, motion = c['label'].partition('@')
        if motion:
            motions.setdefault(name.split('#')[0], set()).add(motion.split('#')[0])
    return models, keys, lent, {n: sorted(v) for n, v in motions.items()}, {key: rows for key, (_, rows) in played.items()}


def materials(name, motions):
    if name in matspec.SWORD:
        return matspec.SWORD[name]()
    return autospec.spec_of(name, [step.split('@')[0] for motion in motions for step in motion.split(';')])


def build(ctx, dest, entries, choice, name='classic.dmmd', screen=None):
    """Writes models/<name>, models/attachments.json (joints that sets of particles hang on), models/materials.json (what the materials approximate) and
    work/motions-of-models.json. entries: a move's key and its scripts with the ticks they start at; choice: which conditional records play (ok, rest); screen(key,
    rows): changes a move's rows for the screen"""
    autospec.NOTES.clear()
    seen, looks = {}, {}
    models, keys, lent, motions, rows = collect(entries, choice, screen, seen)
    sec = section.Sec(dmmd.write_draft(NOTHING, models, keys))
    names = [c['label'].split('@')[0].split('#')[0] for c in models]
    reanim.every(sec, names=[c['name'] for c in models], seen=seen)
    print('%d models of %d moves' % (len(models), len(entries)), flush=True)
    for i, own in enumerate(names):
        if sec.models[i][8] & 1:
            continue
        if own not in looks:
            looks[own] = materials(own, motions[own])
        meshes = gmm.sword.read_model(reanim.model(own))['meshes']
        autospec.fit_meshes(looks[own], meshes)
        sec.models[i], sec.lowpart[i], sec.gxpart[i] = remat.rebuild(own, sec.models[i], sec.lowpart[i], looks[own], meshes)
    for key in sec.keys:
        if key['objs']:
            placing.events(key['name'], key['objs'], names, rows[key['name']])
    reach.mark(sec)
    for folder in ('models', 'work'):
        (dest / folder).mkdir(parents=True, exist_ok=True)
    (dest / 'models' / name).write_bytes(section.write_section(sec))
    (dest / 'models/attachments.json').write_text(json.dumps(lent, indent=1))
    (dest / 'models/materials.json').write_text(json.dumps(autospec.NOTES, indent=1))
    (dest / 'work/motions-of-models.json').write_text(json.dumps(motions, indent=0))
