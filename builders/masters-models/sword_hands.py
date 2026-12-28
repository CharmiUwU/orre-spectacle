"""The hands of Sword's own trainer: the shapes that a converted trainer's hands take in the battle motions, and the fingers in the Dynamax throw."""
from functools import lru_cache

import numpy as np
from scene.max_ball import sample_clip
from scene.max_scene import motion
from scene.max_trainer import CHARA, THROW, _base, _member
from scene.source_models import ModelPak, sword

import hand

BODY = 'p1'
# Each shape is a hand at one frame of a motion (motion:frame:hand), or the mean of two; the motions by their place in the battle archive: 0 waiting,
# 6 pointing, 17 a spread hand, 21 the Dynamax throw, 23 a command. rest: hanging loosely, soft: a little more closed, open: spread, call: held out, fist,
# point, grip: round a ball, max and giant: round the small and the great ball of the Dynamax throw.
SHAPES = dict(restL='23:0:L+17:130:L', restR='23:0:L*.7+17:130:R', softL='0:0:L', softR='0:0:R', open='17:0:L', call='23:236:R', fist='6:30:R', point='6:30:L',
              grip='23:0:R', max='21:39:R', giant='21:219:R', giantL='21:289:L')
LET = 23, 200, 240, 2                      # the hand that lets a ball go: motion, first frame, end, step


def upright(matrices):
    """the turns alone, without the scale"""
    u, _, v = np.linalg.svd(matrices)
    return u @ v


def fingers(model, clip):
    """{hand: [frame, 15, 3, 3]} of a motion"""
    names = [bone['name'] for bone in model['skeleton']]
    world = sample_clip(model, clip)
    own = {name: upright(world[:, i, :3, :3]) for i, name in enumerate(names) if 'Finger' in name or name in ('LHand', 'RHand')}
    return {side: hand.turns(own.__getitem__, side) for side in 'LR'}


@lru_cache(maxsize=None)
def archive():
    folder = CHARA / 'pc' / BODY
    model = sword.read_model(ModelPak(folder / 'mdl' / f'{BODY}_base.gfpak').read_index(0))
    return ModelPak(folder / 'anm' / f'{BODY}_base_battle01.gfpak'), model


@lru_cache(maxsize=None)
def clip(number):
    pak, model = archive()
    return fingers(model, motion(pak.read_index(number)))


def quaternion(m):
    """x y z w of a turn"""
    q, trace = np.empty(4), np.trace(m)
    k = np.argmax([trace, m[0, 0], m[1, 1], m[2, 2]])
    if k == 0:
        q[3] = 1 + trace
        q[0], q[1], q[2] = m[2, 1] - m[1, 2], m[0, 2] - m[2, 0], m[1, 0] - m[0, 1]
    else:
        i = k - 1
        j, l = (i + 1) % 3, (i + 2) % 3
        q[i] = 1 + 2 * m[i, i] - trace
        q[j], q[l], q[3] = m[j, i] + m[i, j], m[l, i] + m[i, l], m[l, j] - m[j, l]
    return q / np.linalg.norm(q)


def matrix(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def mean(text):
    """the fifteen turns of a shape"""
    total = None
    for part in text.split('+'):
        place, *weight = part.split('*')
        weight = float(weight[0]) if weight else 1.
        number, frame, side = place.split(':')
        q = np.array([quaternion(m) for m in clip(int(number))[side][int(frame)]])
        total = q * weight if total is None else total + q * weight * np.sign((total * q).sum(1, keepdims=True) + 1e-12)
    return [matrix(q / np.linalg.norm(q)) for q in total]


def rounded(turns):
    """quaternions of four decimals, w not negative"""
    out = []
    for m in turns:
        q = quaternion(m)
        out.append([round(float(v), 4) for v in q * (1 if q[3] >= 0 else -1)])
    return out


def shapes():
    """all shapes by their names, and the hand that lets go frame by frame"""
    number, first, end, step = LET
    return {**{name: rounded(mean(text)) for name, text in SHAPES.items()}, 'let': [rounded(turns) for turns in clip(number)['R'][first:end:step]]}


def throw():
    """[tick, hand, 15, 3, 3] of the Dynamax throw, its three motions one after the other"""
    pak, model = archive()
    parts = []
    for label, _, ticks in THROW:
        own = fingers(model, motion(_member(pak, f'pc000{BODY[-1]}_00_{label}.gfbanm')))
        parts.append(np.stack([own[side][:ticks] for side in 'LR'], 1))
    return np.concatenate(parts)
