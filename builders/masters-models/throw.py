"""The Dynamax throw on the two heroes of the battles, Michael and Wes, and where its two balls lie in their hands.

The throw is Sword's (builders/max), here with the heroes' standing pose as the game itself solves it (z-newest/zrig.py)."""
from contextlib import redirect_stdout
import io
from pathlib import Path
import struct

import numpy as np
from scene import max_ball, max_scene, motion
import zrig
import zsource

HEROES = ('michael', .087, 'p2', 62), ('wes', .108, 'p1', 42)      # centimetres of the source in units of the game, Sword's trainer, the throwing hand
TICKS, GREAT, OPENED = 450, 262, 81        # ticks of the throw; from GREAT on it is the great ball, whose motion begins at OPENED
HELD_BY = 416                              # on this tick the ball has left the hand
SMALL_FRAMES, GREAT_FRAMES = 262, 414      # frames each trainer has in the balls' file


def heroes(disc):
    """{hero: (centimetres, [tick, joint, 3, 4])}"""
    zsource.disc = disc
    zsource.xd = lambda name: zrig.stand(disc, name)
    out = {}
    for name, scale, body, _ in HEROES:
        with redirect_stdout(io.StringIO()):                       # (it tells how fast the joints turn, which is of no interest here)
            raw = motion.bake(name, scale, body)
        joints, ticks, centimetres, _ = struct.unpack_from('<IIfI', raw)
        out[name] = centimetres, np.frombuffer(raw, '<f4', joints * ticks * 12, 16 + 4 * joints).reshape(ticks, joints, 3, 4)
    return out


class Balls:
    """The points of the great and the small ball at every frame, as the file of the Dynamax scene holds them."""

    def __init__(self, folder):
        scene, file = folder / 'throw-scene.zip', folder / 'throw-balls.ract'
        max_scene.export(scene)
        max_ball.write(file, scene)
        data, at, self.balls = file.read_bytes(), max_ball.FILE.size, []
        for _ in range(2):
            frames, points, indices, parts, _, unit, *_, size, _, _, _ = max_ball.RIG.unpack_from(data, at)
            first = at + max_ball.RIG.size + max_ball.PART.size * parts + 4 * indices + max_ball.STATIC.itemsize * points
            self.balls.append((unit, np.frombuffer(data, '<i2', frames * points * 6, first).reshape(frames, points, 6)))
            at += size

    def extent(self, tick, trainer):
        """middle and radius at a tick of the throw; the points of what is hidden all lie at 0"""
        great = tick >= GREAT
        unit, points = self.balls[0 if great else 1]
        frame = tick - OPENED + GREAT_FRAMES * trainer if great else tick + SMALL_FRAMES * trainer
        own = points[frame, :, :3].astype(float)
        own = own[(own != 0).any(1)]
        low, high = own.min(0), own.max(0)
        return (low + high) / 2 * unit, (high - low).sum() / 6 * unit


def swollen(tick):
    """how much larger the small ball is drawn while it takes up the power, until it becomes the great one"""
    hold = min(1., (GREAT - 1 - tick) / 30)
    return 1 + (.06 + .025 * min(1, max(0, (tick - OPENED - 1) / 24))) * hold * hold * (3 - 2 * hold)


def in_hand(balls, trainer, centimetres, wrists):
    """[tick, 4]: the ball's radius and its middle in the axes of the throwing hand"""
    rows = []
    for tick in range(TICKS):
        middle, radius = balls.extent(tick, trainer)
        if tick < GREAT:
            radius *= swollen(tick)
        m = wrists[tick]
        rows.append([radius, *(m[:, :3].T @ (middle - m[:, 3] / centimetres))])
    return np.array(rows)


def balls_of(disc, folder):
    """The ball in Wes's hand at every tick, and how far off its path is once it is thrown: Wes stands and throws in another place than Michael, whose
    ball flies as it should all the way."""
    balls, own, ways = Balls(Path(folder)), {}, {}
    moved = heroes(disc)
    for trainer, (name, _, _, wrist) in enumerate(HEROES):
        centimetres, joints = moved[name]
        wrists = joints[:, wrist]
        own[name] = in_hand(balls, trainer, centimetres, wrists)
        ways[name] = wrists[:, :, 3] / centimetres + np.einsum('tab,tb->ta', wrists[:, :, :3], own[name][:, 1:])
    return own['wes'], (ways['michael'] - ways['wes'])[HELD_BY:].mean(0)
