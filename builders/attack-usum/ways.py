"""The two Pokemon's own ways through a move: x, y, z (cm) and turn, for each tick, and their sizes.

The script's commands (30 frames a second, cm, in the Pokemon's own frame: x its right, y up, z ahead; the player's is the field's: x right,
y up, z from the user to the target):
  01 [who, x y z]                     moved by so much
  02 [who, whose, part, x y z, share] moved to a place at a Pokemon (part 0: where it stands now, 16: its own place), so much of the way
  03 [who]                            back to its place
  04 []                               both turned back
  05 [who, x y z, multiply]           its size
  06 [who, rx ry rz]                  turned by so much
  1a [who, from, to, from, to, axis]  a swing: size and phase (in turns) run between two values each; axis 0 across, 1 up. It stays where it ends
07 (facing each other) needs nothing here."""
import numpy as np

from cues import cues

APART = 400.             # cm between the two on the player's field
HOME = np.array([[0., 0., 0.], [0., 0., APART]])
# How large what belongs to a body is made. XD's arenas have the two 1.75 to 2.8 times as far apart for their size as the 3DS has: a fist for a
# body of 150 cm would be as large as the Pokemon. A move of the user alone is drawn at the bodies' own size.
BODY = .5
MIDDLE = 75.              # cm from a body's feet to its middle
LENS = 11                 # the player's node before the camera


def node_place(node):
    """where a node of the player's stands on its field: 0 the user's feet, 1 its middle, 2 and 3 the target's; 7 to 10 their places without their own
    ways (feet, feet, middle, middle); 11 is the lens"""
    if node == LENS:
        return np.zeros(3)
    if node >= 7:
        node = (node - 7) * 2 if node <= 8 else (node - 9) * 2 + 1
    return np.array([0., MIDDLE * (node % 2), APART * (node // 2)])


def fit(scene):
    return 1. if scene.alone else BODY


def smooth(u):
    return u * u * (3. - 2. * u)


def number(r, k):
    """parameter k, which the scripts hold as a float or as a whole number"""
    return r.f(k) if abs(r.i(k)) > 4096 else float(r.i(k))


def vector(r, k):
    return np.array([number(r, k), number(r, k + 1), number(r, k + 2)])


def share(r, k):
    """parameter k in hundredths"""
    return number(r, k) / 100.


def field(who, v):
    """from a Pokemon's own frame to the field's"""
    return np.array([-v[0], v[1], -v[2]]) if who else v


def ramp(r, ticks):
    """a record's first tick, and how much of it is done at every tick from there on"""
    first, last = 2 * r.first, 2 * r.last
    t = np.arange(first, ticks)
    return first, (np.ones(len(t)) if last <= first else np.clip((t - first) / (last - first), 0., 1.))[:, None]


def written(scene):
    """(ticks, 2, 4) as the script has it"""
    ticks, size = 2 * scene.length, fit(scene)
    pos, yaw, swing = np.zeros((ticks, 2, 3)), np.zeros((ticks, 2)), np.zeros((ticks, 2, 3))
    for r in scene.records:
        c = r.command
        if c not in (0x01, 0x02, 0x03, 0x04, 0x06, 0x1a) or 2 * r.first >= ticks:
            continue
        a, u = ramp(r, ticks)
        if c == 0x04:
            for w in (0, 1):
                yaw[a:, w] = (((yaw[a, w] + 180.) % 360.) - 180.) * (1. - smooth(u[:, 0]))
            continue
        w = r.i(0)
        if w not in (0, 1):
            continue
        if scene.alone:
            w = 0
        p = pos[a, w].copy()
        if c == 0x01:
            pos[a:, w] = p + field(w, vector(r, 1)) * size * u
        elif c == 0x02:
            whose, part = 0 if scene.alone else r.i(1), r.i(2)
            if whose not in (0, 1):
                continue
            goal = (HOME[whose] if part == 16 else HOME[whose] + pos[a, whose]) - HOME[w] + field(whose, vector(r, 3)) * size
            if not r.i(8):
                goal[1] = p[1]           # (the height is not part of this one)
            pos[a:, w] = p + (goal - p) * share(r, 6) * u
        elif c == 0x03:
            pos[a:, w] = p * (1. - u)
            swing[a:, w] = swing[a, w].copy() * (1. - u)
            yaw[a:, w] = (((yaw[a, w] + 180.) % 360.) - 180.) * (1. - u[:, 0])
        elif c == 0x06:
            yaw[a:, w] = yaw[a, w] + number(r, 2) * u[:, 0]
        else:
            v = u[:, 0]
            amount = (number(r, 1) + (number(r, 2) - number(r, 1)) * v) * size
            phase = number(r, 3) + (number(r, 4) - number(r, 3)) * v
            swing[a:, w, r.i(5)] = amount * np.sin(2 * np.pi * phase) * (1. if r.i(5) or not w else -1.)
    return np.concatenate([pos + swing, yaw[:, :, None]], axis=2)


def ways(scene, recoil=True):
    """(ticks, 2, 4) as the player shows it"""
    curve = written(scene)
    ticks, when = np.arange(len(curve)), cues(scene)
    if recoil and when.target is not None:
        # a small recoil at each blow, a spring back while the reaction is played
        for hit in when.reactions:
            u = np.maximum(0, (ticks - hit) / 9.)
            push = u * np.exp(1. - u)
            curve[:, 1, 2] += push * 18.
            curve[:, 1, 1] += push * 4.
            curve[:, 1, 3] += push * 4.
    # The player puts both back on their places on the last tick: what is still away then comes home over the last twenty.
    for w in (0, 1):
        tail = curve[-1, w].copy()
        turn = 360. * np.round(tail[3] / 360.)
        if np.abs(tail[:3]).max() <= .05 and abs(tail[3] - turn) <= .05:
            continue
        u = smooth(np.clip((ticks - (len(curve) - 21)) / 20., 0., 1.))
        curve[:, w, :3] *= (1. - u)[:, None]
        curve[:, w, 3] -= (tail[3] - turn) * u
    curve[:, :, 3] = (curve[:, :, 3] + 180.) % 360. - 180.
    curve[-1] = 0.
    if not np.isfinite(curve).all() or np.abs(curve).max() >= 1000.:
        raise ValueError('Ultra Sun script %d: a Pokemon leaves the field' % scene.script)
    return curve


def sizes(scene):
    """(ticks, 2, 3): the size of command 05 is reached over its frames and kept until the next one; 03 and 04 set it back to one"""
    ticks = 2 * scene.length
    out = np.ones((ticks, 2, 3))
    for r in scene.records:
        if r.command not in (0x03, 0x04, 0x05) or 2 * r.first >= ticks or r.command != 0x04 and r.i(0) not in (0, 1):
            continue
        a, u = ramp(r, ticks)
        for w in (0, 1) if r.command == 0x04 else (0,) if scene.alone else (r.i(0),):
            p = out[a, w].copy()
            goal = vector(r, 1) * (p if r.i(4) else 1.) if r.command == 0x05 else np.ones(3)
            out[a:, w] = p + (goal - p) * u
    return out


def way_table(curve):
    """32 bytes a tick; nothing where nobody moves"""
    return curve.astype('>f4').tobytes() if np.any(curve) else b''


def size_table(scene):
    """64 bytes a tick: size x y z and turn about x and z of the user, of the target, six for the camera; nothing where nobody changes, or
    where the one who does is out of sight before (Teleport)"""
    size = sizes(scene)
    if scene.script == 159 or np.abs(size - 1.).max() < 1e-3:
        return b''
    if np.abs(size[-1] - 1.).max() >= 1e-3 or size.min() <= .01 or size.max() >= 10.:
        raise ValueError('Ultra Sun script %d: a Pokemon keeps another size' % scene.script)
    out = np.zeros((len(size), 16))
    out[:, 0:3], out[:, 5:8] = size[:, 0], size[:, 1]
    return out.astype('>f4').tobytes()
