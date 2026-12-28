"""The three groups that come from Sword's battle scripts: effects, places, cameras, models and sounds of the keys of commons.py."""
import functools
import json
from pathlib import Path
import struct

import numpy as np

import archives
import bake
import commons
import entries
import group
import places
import script
import scripted
import sword_mix
import tracks
import weather
from tools.common import require, sha

SAMPLES = sword_mix.mix.SR / sword_mix.mix.FPS          # of a tick


@functools.lru_cache(100)
def archive(name):
    return weather.piece(name, archives.effect) if name in weather.CHANGES else archives.effect(name)


def settled(effect):
    """without the placing commands that the next one replaces on their own tick, for the same size (es001 puts its set to 0 0 0, then at the head)"""
    def replaced(t, by):
        return t['from'] == t['to'] == by['from'] == by['to'] and by['kind'] != 'offset' and t['conditions'] == by['conditions']
    track = effect['track']
    effect['track'] = [t for i, t in enumerate(track) if i + 1 == len(track) or not replaced(t, track[i + 1])]
    if track:
        effect['anchor'] = {k: effect['track'][0][k] for k in ('kind', 'node', 'offset', 'side_param', 'ref')}
    return effect


def effects(keys):
    """{key: its effects with their places}: those of the scripts, then the pieces of the weather that lasts"""
    of = places.make(keys, commons.RULE)
    return {k['key']: [settled(e) for e in of[k['key']]['sets']] + weather.sets(k['key'], k['frames']) for k in keys}


def baked(path, names, pictures):
    """in a process of its own: the file of a key's effects"""
    fresh = path.with_suffix('.new')
    about = bake.key(names, bake.Source(archive, pictures), fresh)
    require(not about['missing'], f'{path.stem}: missing parts of effects, {about["missing"]}')
    fresh.rename(path)


def with_weather(samples, key):
    """what the battle itself plays with the weather joins a key's mix; it goes with the picture"""
    event, bank, tick = weather.SOUNDS[key['key']]
    length, first, room, last = (int(round(t * SAMPLES)) for t in (key['frames'], tick, key['frames'] - tick, weather.GOES))
    sound = sword_mix.Mixer([bank]).sound(event)[:room].copy()
    if len(sound) == room:
        sound[-last:] *= np.linspace(1, 0, last)[:, None]
    out = np.zeros((max(length, len(samples), first + len(sound)), 2))
    out[:len(samples)] = samples
    out[first:first + len(sound)] += sound
    return out


def mixed(path, key):
    """in a process of its own: both mixes of a key in one file, two lengths in bytes before the samples"""
    sides = []
    for side in (1, 2):
        samples, ticks = sword_mix.side_mix(key['parts'], side, commons.SOUND_CONDITIONS)
        require(ticks <= key['frames'], f'{key["key"]}: its script is longer than its key')
        sides.append(with_weather(samples, key) if key['key'] in weather.SOUNDS else samples)
    sides = sword_mix.pcm(sides)
    fresh = path.with_suffix('.new')
    fresh.write_bytes(struct.pack('<II', *map(len, sides)) + b''.join(sides))
    fresh.rename(path)


def sounds(path):
    """the two mixes of a file of mixed(), None when the script plays nothing"""
    raw = path.read_bytes()
    first, second = struct.unpack_from('<II', raw)
    require(len(raw) == 8 + first + second, f'{path.name} is cut short')
    return (raw[8:8 + first], raw[8 + first:]) if any(raw[8:]) else None


def parts(kept, pool, sets, key, pictures):
    """(file of a key's effects, file of its sounds, the jobs that make what is not there yet)"""
    name, banks = key['key'], Path(sword_mix.wwise.BANKDIR)
    packs = sorted({s['pack'] for s in sets})
    sources = [archives.folder() / (weather.CHANGES.get(p, (p,))[0] + '.gfpak') for p in packs]
    effect_file = kept.path(name, 'effects', packs, [sha(p) for p in sources])
    scripts = [script.folder() / (own + '.bseq') for own, _ in key['parts']]
    heard = ['Init', sword_mix.ALWAYS, *(bank for own, _ in key['parts'] for bank in sword_mix.banks(sword_mix.script(own)))]
    if name in weather.SOUNDS:
        heard.append(weather.SOUNDS[name][1])
    sound_file = kept.path(name, 'sounds', key, [sha(p) for p in scripts], [sha(banks / (bank + '.bnk')) for bank in heard], sha(sword_mix.wwise.VGM))
    jobs = []
    if not effect_file.exists():
        jobs.append(pool.submit(baked, effect_file, packs, pictures))
    if not sound_file.exists():
        jobs.append(pool.submit(mixed, sound_file, key))
    return effect_file, sound_file, jobs


def write(ctx, dest, kept, pool, tmp):
    groups = {'common': commons.common(), 'gmax-1': commons.numbered(commons.LEFT_BEHIND), 'gmax-2': commons.numbered(commons.THEFT)}
    sets = {name: own for keys in groups.values() for name, own in effects(keys).items()}
    made = {k['key']: parts(kept, pool, sets[k['key']], k, tmp / 'pictures') for keys in groups.values() for k in keys}
    print(f'Common effects of Sword: {len(made)} keys, {sum(len(jobs) for *_, jobs in made.values())} parts to make', flush=True)
    for *_, jobs in made.values():
        for job in jobs:
            job.result()
    for name, keys in groups.items():
        folder = tmp / name
        scripted.build(ctx, folder, keys, commons.RULE, name='common.dmmd', screen=weather.screen)
        joints = json.loads((folder / 'models/attachments.json').read_text())
        rows = []
        for k in keys:
            effect_file, sound_file, _ = made[k['key']]
            at = entries.build(k['key'], k['script'], sets[k['key']], joints, lambda conditions: True, [])      # (choice.py has chosen)
            rows.append(dict(key=k['key'], ticks=k['frames'], row=commons.row(k), sounds=sounds(sound_file), effects=effect_file.read_bytes(),
                             shots=tracks.tracks(k['key'], k['parts']), places=at))
        group.write(dest / name, rows, (folder / 'models/common.dmmd').read_bytes())
        print(f'{name}: {len(keys)} keys', flush=True)
