"""The Substitute: Scarlet's clouds of smoke as the doll is made, breaks, makes way for an attack and comes back, with their sounds.

Places, sizes and ticks are those of Scarlet's own scenes (es015 it makes way, es016 it is back, es017 it is made, es018 it
breaks): every cloud stands at the Pokemon's own place on the floor. The first cloud of es017 hides the change, the second one
goes up where the doll lands; the game shows them as two keys."""
import functools
import hashlib
from pathlib import Path
import shutil
import struct

import numpy as np

import bake
import bank
import group
import trpfs

RATE = 32000
CM = 100.                   # a length of Scarlet
#       key                  ticks  effect, first tick, size in cm                                           event, tick
KEYS = {'common-doll-made': (90, [('es017_changesmoke', 10, 80.)], ('PLAY_ES017_01', 10)),
        'common-doll-foot': (90, [('es017_footsmoke', 30, 80.)], None),
        'common-doll-broken': (119, [('es018_vanishsmoke', 10, 100.)], ('PLAY_ES018_01', 10)),
        'common-doll-out': (90, [('es015_changesmoke', 17, 80.), ('es015_footsmoke', 30, 100.)], ('PLAY_ES015_01', 17)),
        'common-doll-in': (90, [('es016_changesmoke', 10, 80.), ('es016_footsmoke', 30, 100.)], ('PLAY_ES016_01', 10))}
OWN_PLACE = 5               # kind of a place: the user's own, on the floor
LOUDEST, MOST = .88, 2.     # Scarlet's sounds play twice as loud as in its bank, as long as the peak allows it
FADE = .018                 # seconds at a sound's end


def archives(scarlet):
    """a function: name of an effect -> its file"""
    game = trpfs.FS(Path(scarlet) / 'arc')

    @functools.cache
    def read(name):
        data = game.read(f'effect/battle_es/{name[:5]}/{name}.ptcl')
        if data is None or data[:4] != b'VFXB':
            raise ValueError(f'Scarlet has no effect {name}.')
        return data
    return read


def places(key):
    """a key's sets in the form of dmpl.read; half a turn, for the clouds' z looks at the foe"""
    ticks, clouds, _ = KEYS[key]
    return [dict(head=struct.pack('>48shhhBBBBHIIfff', name.encode(), first, ticks, ticks - 1, 0, 0, 1, 1, i, 0, 0, 0., 180., 0.),
                 tracks=struct.pack('>hhBBBBfffhBBBBBB', first, first, OWN_PLACE, 0x80, 0, 0, 0., 0., 0., -1, 0, 0, 0, 0, 0, 0),
                 scales=struct.pack('>hhfffBBxx', first, first, size, size, size, 0, 0), list=b'')
            for i, (name, first, size) in enumerate(clouds)]


def sound(key, scarlet):
    """a key's sound, 16 bit, two channels: the scene's whole event, in the middle, the same for both sides"""
    ticks, _, played = KEYS[key]
    if not played:
        return None
    event, tick = played
    bank.VGM, bank.roots['scarlet-upd'] = shutil.which('vgmstream-cli'), Path(scarlet)
    layers = bank.decode(event, 'scarlet-upd')
    if not layers:
        raise ValueError(f'Scarlet has no sound {event}.')
    mix = np.zeros((round(ticks * RATE / 60), 2), np.float32)
    for layer in layers:
        at = round((tick / 60 + layer['delay_ms'] / 1000) * RATE)
        samples = layer['samples'][:len(mix) - at]
        mix[at:at + len(samples)] += samples * 10 ** (layer['gain_db'] / 20)
    mix *= min(LOUDEST / float(np.abs(mix).max()), MOST)
    last = round(FADE * RATE)
    mix[-last:] *= np.linspace(1, 0, last)[:, None]
    return np.rint(mix * 32767).astype('<i2').tobytes()


def write(ctx, dest, kept, tmp):
    archive = archives(ctx['scarlet'])
    source = bake.Source(archive, tmp / 'pictures', unit=CM)
    rows = []
    for key, (ticks, clouds, _) in KEYS.items():
        names = [name for name, *_ in clouds]
        path = kept.path(key, 'effects', names, [hashlib.sha256(archive(name)).hexdigest() for name in names])
        if not path.exists():
            fresh = path.with_suffix('.new')
            about = bake.key(names, source, fresh)
            if about['missing']:
                raise ValueError(f'{key}: missing parts of effects, {about["missing"]}')
            fresh.rename(path)
        samples = sound(key, ctx['scarlet'])
        rows.append(dict(key=key, ticks=ticks, row=None, sounds=samples and (samples, samples), effects=path.read_bytes(), shots=[], places=places(key)))
    group.write(dest / 'doll', rows, group.without_models(list(KEYS)))
    print(f'doll: {len(KEYS)} keys', flush=True)
