"""What is measured on the games' own trainers. Every function is one task for one of several processes, which keep the heads they have read."""
import functools
import os

import dances
import faces
import teeth
import trainers
import zsource
from clips import CALM, SPEAKING


@functools.lru_cache(None)
def dancer(who):
    if not hasattr(zsource, 'cartridge'):
        zsource.cartridge = zsource.rom3ds.Rom3DS(os.environ['ULTRA_SUN'])      # (open as long as the process lives)
    trainer = dances.Trainer(who)
    return trainer, teeth.Head(trainer)


@functools.lru_cache(4)
def fighter(name):
    trainer = trainers.Trainer(name)
    return trainer, teeth.Head(trainer)


def dance(motion, ticks):
    """(face, how far the picture of the eyes has slid, what is seen of the mouth) in a clip of Ultra Sun"""
    boy, head = dancer(0)
    worlds, slid = boy.dance(motion, ticks)
    face = faces.measure(boy.names, boy.rest, worlds)       # (the girl's motion too: one mouth is the measure for all the lips)
    if motion == dances.GIRL:
        girl, head = dancer(1)
        worlds, _ = girl.dance(motion, ticks)
    return face, slid.astype('f4'), head.clip(worlds)


def battle(name, clip):
    """(face, what is seen of the mouth) in a clip of one of Sword's trainers"""
    trainer, head = fighter(name)
    worlds = trainer.clip(clip)
    return faces.measure(trainer.names, trainer.rest, worlds), None if clip == CALM else head.clip(worlds)


def speaker(name, motions):
    """{clip: face} of one of Sword's trainers who speaks, None when the mouth is covered"""
    trainer = trainers.Trainer(name, motions)
    if 'LSideLip' not in trainer.names:
        return None
    return {clip: faces.measure(trainer.names, trainer.rest, trainer.clip(clip)) for clip in (CALM, *SPEAKING.values())}
