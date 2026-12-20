"""Bake both of Sword's original player trainer throws for Revolution.

The raw player parts, animation clips and G-Band come directly from the
owner's Sword archives. All positions stay in trainer-local centimetres,
including authored root motion. The battle timeline applies the same scene
anchor to the trainer, ordinary Ball and Max Ball.
"""
from __future__ import annotations

from functools import lru_cache
from pathlib import Path
import struct

import numpy as np

from .dynamax import SWORD
from .max_ball import sample_clip, bind_matrices
from .max_scene import motion

CHARA = SWORD / 'archive/chara/data'
OUTPUT = Path(__file__).resolve().parents[1] / '.local/dynamax/scene/trainer.ract'
ORDER = ('p2', 'p1')  # Sword female player first, male player second
THROW = (('ba0120_g_ballthrow01_start', 51, 51),
         ('ba0121_g_ballthrow01_loop', 31, 30),
         ('ba0122_g_ballthrow01_end', 371, 369))


def _member(pak, name):
    """Look up a basename in the single folder of a Sword battle01 archive."""
    from .source_models import gfpak
    folders, table, _, start = struct.unpack_from('<IQQQ', pak.data, 20)
    count = len(pak.entries)
    if (folders != 1 or table > len(pak.data) or start + 16*(1+count) != table
            or struct.unpack_from('<I', pak.data, start+8)[0] != count):
        raise ValueError('Invalid Sword trainer animation index')
    key = gfpak.fnv1a64(name)
    for hashed, idx in struct.iter_unpack('<QI4x', pak.data[start+16:table]):
        if hashed == key and idx < count:
            return pak.read_index(idx)
    raise ValueError(f'Missing original Sword clip {name}')


@lru_cache(maxsize=4)
def _clips(pc, part='base'):
    if pc not in ORDER:
        raise ValueError(f'Unknown Sword trainer {pc!r}')
    from .source_models import ModelPak
    pak = ModelPak(CHARA/'pc'/pc/'anm'/f'{pc}_{part}_battle01.gfpak')
    result = []
    for label, length, _ in THROW:
        name = f'pc000{pc[-1]}_00_{label}.gfbanm'
        clip = motion(_member(pak, name))
        if clip['fps'] != 60 or clip['frames'] != length:
            raise ValueError(f'Unexpected frame count in {name}')
        result.append(clip)
    return result


@lru_cache(maxsize=2)
def _base(pc):
    clips = _clips(pc)
    from .source_models import ModelPak, sword
    pak = ModelPak(CHARA/'pc'/pc/'mdl'/f'{pc}_base.gfpak')
    model = sword.read_model(pak.read_index(0))
    matrices = np.concatenate([sample_clip(model, clip)[:take]
                               for clip, (_, _, take) in zip(clips, THROW)])
    return model, matrices


def locator(pc, name='loc_ob_ball'):
    """Return the active Sword attachment in scene cm for all 450 VI ticks."""
    model, poses = _base(pc)
    names = [b['name'] for b in model['skeleton']]
    out = poses[:, names.index(name)].copy()
    return out
