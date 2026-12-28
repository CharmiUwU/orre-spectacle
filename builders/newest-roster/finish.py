"""From a finished conversion to what goes into the pack: hits, a faint that ends lying, even turns; and how the look stands.

What this changes in a model is kept in ctx['parts'], so a run that was stopped goes on."""
from functools import lru_cache
import hashlib
import json
import os
from pathlib import Path
import struct
import zlib

import numpy as np

import clips
import giants
import halfturn
import hits
import idle
import settle

FAINT = 10                              # the section of the faint
# the modules that decide what a look becomes
CODE = {'newest-roster': ('archive', 'body', 'clips', 'finish', 'giants', 'halfturn', 'hits', 'idle', 'keys', 'motions', 'settle', 'turns'),
        'z-body': ('hsd_read', 'measure', 'model'), 'gmax-models': ('fb', 'gcloud', 'gfpak', 'sword', 'trinity'), 'motion': ('trpfs',)}


@lru_cache(maxsize=1)
def _code():
    digest = hashlib.sha256()
    for folder, names in CODE.items():
        for name in names:
            digest.update((Path(__file__).resolve().parents[1] / folder / (name + '.py')).read_bytes())
    return digest


@lru_cache(maxsize=1)
def _puffs():
    return giants.puffs()


def read(model):
    return model if isinstance(model, bytes) else Path(model).read_bytes()


def difference(old, new):
    """what makes one file of the other, small as long as most of it stays where it is"""
    size = max(len(old), len(new))
    a, b = (np.frombuffer(blob.ljust(size, b'\0'), np.uint8) for blob in (old, new))
    return struct.pack('>I', len(new)) + zlib.compress((a ^ b).tobytes(), 1)


def changed(old, difference):
    size, = struct.unpack_from('>I', difference)
    apart = np.frombuffer(zlib.decompress(difference[4:]), np.uint8)
    return (np.frombuffer(old.ljust(len(apart), b'\0'), np.uint8) ^ apart).tobytes()[:size]


def make(look, models):
    """(how the look stands, its two models as they go into the pack)"""
    plain = models[0]
    if look.get('giant'):
        stand = dict(idle.stand(plain, True), cloud=giants.carried(plain, _puffs()))
        return stand, [halfturn.even(model) for model in models]
    stand = idle.stand(plain)
    found = hits.find(plain, clips.Clips(*look['clips']) if look['clips'] else None)
    for motion, by_hand in look['hits'].items():
        found[int(motion)][:2] = by_hand
    models = [hits.write(model, found) for model in models]
    if 'settle' in look:
        models = settle.settle(*models, hits.motion_of(plain, FAINT), look['settle'])
    return stand, [halfturn.even(model) for model in models]


def finish(look, parts):
    """make what goes into the pack, unless it is there. -> the file it lies in"""
    models = [read(model) for model in look['models']]
    digest = _code().copy()
    digest.update(json.dumps({k: v for k, v in look.items() if k != 'models'}, sort_keys=True).encode())
    for model in models:
        digest.update(hashlib.sha256(model).digest())
    part = Path(parts) / digest.hexdigest()[:32]
    if not part.exists():
        stand, new = make(look, models)
        rows = [json.dumps(stand).encode(), *map(difference, models, new)]
        waiting = part.with_name(f'{part.name}.{os.getpid()}')
        waiting.write_bytes(struct.pack('>3I', *map(len, rows)) + b''.join(rows))
        waiting.rename(part)
    return str(part)


def _rows(part):
    data = Path(part).read_bytes()
    at, rows = 12, []
    for size in struct.unpack_from('>3I', data):
        rows.append(data[at:at + size])
        at += size
    return rows


def stand(part):
    return json.loads(_rows(part)[0])


def finished(look, part):
    """the two models as they go into the pack"""
    return [changed(read(model), row) for model, row in zip(look['models'], _rows(part)[1:])]
