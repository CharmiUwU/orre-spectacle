"""Sword's own clips of a giant: where they lie, and how its joints stand in them."""
import functools
import os
import struct

import numpy as np

import gfpak
import sword
from fb import T

IDLE, SPECIAL, PHYSICAL, HURT, FAINT = 'ba10_waitA01', 'ba21_tokusyu01', 'ba20_buturi01', 'ba30_damageS01', 'ba41_down01'
ALWAYS = 'loop01'                      # (runs beside every other clip)
MOTIONS = {1: (SPECIAL, PHYSICAL), 2: (PHYSICAL, SPECIAL), 3: (HURT,), 4: (FAINT,)}


def pack_path(model):
    return '%s/archive/pokemon/%s.gfpak' % (os.environ['SWORD_BIN'], model)


@functools.lru_cache(2)
def files(model):
    return gfpak.GFPak(pack_path(model))


def content(model, clip):
    """a clip's file, None when the giant has no such clip"""
    return files(model).read('bin/pokemon/%s/anm/%s_%s.gfbanm' % (model, model, clip))


def clip_of(model, motion):
    """the clip that a motion of the finished model was made from (some giants attack in one way only)"""
    return next(clip for clip in MOTIONS[motion] if content(model, clip))


def free_of_parent(model):
    """{joint: whether Sword keeps its parent's scale from it}"""
    data = files(model).read('bin/pokemon/%s/mdl/%s.gfbmdl' % (model, model))
    return {b.str(0): bool(b.has(4) and b.sc(4, 'B')) for b in T.root(data).vtables(9)}


def _vector(data, at):
    return struct.unpack_from('<3f', data, at)


def _turn(data, at):
    return sword.quat(*struct.unpack_from('<3H', data, at))


@functools.lru_cache(8)
def joints(model, clip):
    """({joint: [sizes, turns (x y z w), places], each for every frame or None}, frames, frames a second)"""
    data = content(model, clip)
    root = T.root(data)
    info = root.table(0)
    frames, rate = info.sc(1, 'I'), info.sc(2, 'I') or 30
    out = {}
    for bone in root.table(1).vtables(0):
        rows = []
        for field, read, size in ((1, _vector, 12), (3, _turn, 6), (5, _vector, 12)):
            table = bone.table(field + 1) if bone.has(field + 1) else None
            keys = sword._track(table, bone.sc(field, 'B'), frames, read, size)
            rows.append(np.array(keys, float) if keys else None)
        out[bone.str(0)] = rows
    return out, frames, rate
