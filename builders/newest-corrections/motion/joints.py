"""Writes only joints.npz of a look, without converting it: where its joints are in every frame of the game's own faint and at rest, how much skin each carries,
and how tall the look stands. The height pass compares a finished faint with that.

Measured on the model as its files have it: no mesh is lifted, doubled or left out, and the lids go as the files move them."""
from pathlib import Path

import numpy as np

import ground
from ground_rig import Rig
from looks import LOOK
from stances import one_set


def rounded(motion):
    """a motion with the values of its keys as 32-bit numbers: the last digit of a height depends on it"""
    def track(keys):
        return [(key[0], value) for key, value in zip(keys, np.array([key[1] for key in keys], np.float32).tolist())] if keys else keys
    return dict(motion, bones={name: dict(bone, tracks=[track(t) for t in bone['tracks']]) for name, bone in motion['bones'].items()})


def measured(model):
    motions = {kind: [(clip, rounded(motion)) for clip, motion in rows[:1]] for kind, rows in one_set(model['motions']).items()
               if kind in ('idle', 'faint', 'damage')}
    more = {clip: rounded(motion) for clip, motion in ground.more_clips(model).items()}
    look = ground.look_at(Rig(model), motions, more, LOOK['sub'], model.get('motion_report'))[0]
    rig = look.rig
    weight = np.zeros(len(rig.names))
    np.add.at(weight, rig.J.ravel(), rig.W.ravel())
    clip, rest = (rig.world(c.S, c.R, c.T)[:, :, :3, 3] for c in (look.own, look.idle))
    return dict(names=np.array(rig.names), weight=weight, clip=clip, rest=rest[0], height=look.h)


def install():
    import bake3
    import bntx
    import sheets
    import switch2pkx
    import sword
    import trinity
    bntx.decode = lambda *a, **k: (1, 1, b'\xff\xff\xff\xff')   # (only the shape and the motions count)
    for module, name in ((bake3, '_raise'), (bake3, '_stand'), (sheets, 'bring_out'), (sheets, 'add_far'), (sheets, 'add_backs')):
        setattr(module, name, lambda *a: None)
    bake3.GONE.clear()
    eyes, made = trinity.apply_eyes, {}

    def measuring(load):
        def read(*a, **k):
            trinity.apply_eyes = eyes
            model = load(*a, **k)
            if LOOK['sub'] not in made:                         # (Sword's models are read twice, the second time for the shiny look)
                made.clear()
                made[LOOK['sub']] = measured(model)
            return model
        return read
    trinity.load, sword.load = measuring(trinity.load), measuring(sword.load)
    switch2pkx.convert_pair = lambda model, shiny, name, out_dir, *a, **k: np.savez_compressed(Path(out_dir, 'joints.npz'), **made[LOOK['sub']])
