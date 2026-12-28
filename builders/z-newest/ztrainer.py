"""The trainers' file of the Z-Moves: 35 dances with their cameras and 16 throws during the attacks.

The dances and throws are those of `builders/z`.  Three things are different here: the trainers' standing pose comes from
the game's own rules (zrig), the throw of Catastropika runs to its end, and the camera of Lunala's opening goes round
him by the angle that the script turns him.
"""
from contextlib import closing, redirect_stdout
import io
import math
import struct

import numpy as np

import zrig
import zsource
zsource.xd = lambda name: zrig.stand(zsource.disc, name)
import check
import dance
import guest
import rom3ds
import zscript
from tools.gcdisc import Disc

THROW = 658, 0, 166, 1269          # move, first tick, last tick, motion: the whole throw instead of its first 136 ticks
CUT = 0x29, 0x2a                   # camera commands: a motion of the camera, resource in word 1
TURN = 0x06


def turned(records, frame):
    """How far the script has turned the user by this frame, in degrees about the height."""
    angle = 0.
    for r in records:
        if r.command != TURN or r.i(0) or r.first > frame:
            continue
        part = 1. if r.last <= r.first else min(1., (frame - r.first) / (r.last - r.first))
        to = zscript.number(r, 2)
        angle = angle + to * part if r.i(4) else angle + (to - angle) * part
    return angle


def direction(records, frame):
    """The way from what is looked at to the lens, as an angle about the height in the scene's own axes."""
    start, cut = [(r.first, r) for r in records if r.command in CUT and r.first <= frame][-1]
    pose = zsource.camera(zscript.resource(zsource.cartridge, cut.i(1)), np.array([float(frame - start)]))
    z = zsource.xyz(pose[None, 0, 4:7])[0][:, 2]
    return math.degrees(math.atan2(z[0], z[2]))


def wrap(angle):
    return (angle + 180) % 360 - 180


def go_round(data):
    """An opening's second half films the Pokemon from the side the 3DS does, seen from the Pokemon's own front.  Where the
    script turns the Pokemon, the camera has to go round it by the same angle."""
    magic, version, count, _, _, rigs = struct.unpack_from('<4s5I', data)
    at, joints = 24, []
    for _ in range(rigs):
        joints.append(struct.unpack_from('<I', data, at)[0])
        at += 16 + 4 * joints[-1]
    moved = []
    for i in range(count):
        move, script, _, pose, ticks = struct.unpack_from('<5I', data, at)
        at += 20
        if i < len(dance.DANCE):
            if move:
                records = zscript.selected(zsource.cartridge, script)[1]
                for t in range(pose, ticks):
                    angle = turned(records, t / 2.)
                    if abs(angle) < .01:
                        continue
                    c = list(struct.unpack_from('<6f', data, at + 28 * t))
                    now = math.degrees(math.atan2(c[0] - c[3], c[2] - c[5]))
                    if abs(wrap(now - wrap(direction(records, t / 2.) - angle) - angle)) >= 3.:
                        raise ValueError(f'Opening of Z-Move {move}: the camera is not where the script puts it')
                    co, si = math.cos(math.radians(-angle)), math.sin(math.radians(-angle))
                    for k in (0, 3):
                        c[k], c[k + 2] = c[k] * co + c[k + 2] * si, c[k + 2] * co - c[k] * si
                    struct.pack_into('<6f', data, at + 28 * t, *c)
                    if move not in moved:
                        moved.append(move)
            at += 28 * ticks
        at += sum(48 * pose * j for j in joints)
    if at != len(data) or moved != [725]:
        raise ValueError(f'The trainers\' file is not laid out as expected (cameras turned: {moved})')


def build(ctx, dest, scratch):
    guest.GUESTS[:] = [THROW if g[0] == THROW[0] and g[1] == THROW[1] else g for g in guest.GUESTS]
    zsource.disc = Disc(ctx['xd'])
    with closing(zsource.disc.f), rom3ds.Rom3DS(ctx['usum']) as zsource.cartridge:
        with redirect_stdout(io.StringIO()):       # (they tell every measurement)
            dance.main(scratch)
            guest.main(scratch)
            check.validate(scratch)
        data = bytearray((scratch / 'trainer-z3.bin').read_bytes())
        go_round(data)
    dest.write_bytes(data)
