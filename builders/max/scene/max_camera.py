"""Read Sword's 60 Hz Max entrance cameras in local centimetres.

The trainer and the Pokémon each have a local frame facing +Z. Keep the
camera in the active frame so Revolution can place it on either side of a
Singles or Doubles arena. GFBCAMA stores radians, SESD camera keys use degrees.
"""
from __future__ import annotations

from bisect import bisect_right
from contextlib import nullcontext
import json
import math
import struct
from zipfile import ZipFile

from . import max_timeline
from .max_scene import OUTPUT

_ZERO = (0., 0., 0.)


def _lerp(a, b, t):
    if t <= 0:
        return a
    if t >= 1:
        return b
    if isinstance(a, (tuple, list)):
        return tuple(x + (y - x) * t for x, y in zip(a, b))
    return a + (b - a) * t


def _channel(track, frame, default):
    if track is None:
        return default
    times, values = track['frames'], track['values']
    if not times or len(times) != len(values):
        raise ValueError('Invalid camera channel')
    # Duplicate times are possible in GF sparse data. The last key wins.
    i = bisect_right(times, frame)
    if not i:
        return values[0]
    if i == len(times):
        return values[-1]
    return _lerp(values[i-1], values[i], (frame-times[i-1]) / (times[i]-times[i-1]))


def _clip(base, animation, tick, offset):
    t = min(animation['frames'] - 1, tick * animation['fps'] / 60.)
    eye, target, fov, roll = (_channel(animation[k], t, base[k])
                              for k in ('eye', 'target', 'fov', 'roll'))
    return (*(x + y for x, y in zip((*eye, *target), offset * 2)),
            math.degrees(fov), roll)


def _cross(a, b):
    return tuple(a[i-2]*b[i-1] - a[i-1]*b[i-2] for i in range(3))


def _unit(v):
    length = math.hypot(*v)
    if length < 1.e-10:
        raise ValueError('Degenerate Sword camera')
    return tuple(x / length for x in v)


def _view(eye, target, roll):
    """Right-handed GX view matrix. Roll agrees with the GF camera quaternion."""
    z = _unit(tuple(x-y for x, y in zip(eye, target)))
    x = _unit((z[2], 0., -z[0]))
    y = _cross(z, x)
    c, s = math.cos(roll), math.sin(roll)
    right = tuple(c*a + s*b for a, b in zip(x, y))
    up = tuple(c*b - s*a for a, b in zip(x, y))
    return tuple((*axis, -sum(a*b for a, b in zip(axis, eye))) for axis in (right, up, z))


def _script_key(event, previous, anchors):
    """Decode the world, Pokémon-point and named trainer locator cameras.

    The last six flags address eye.xyz and target.xyz independently. In
    particular the rival's final camera overwrites just eye.z from point 31.
    """
    code, words = event['command'], event['words']
    if code == 50:
        point = event['node']
        values = (*event['eye'], *event['target'], event['fov'])
    else:
        if code == 47:
            return (*struct.unpack('<7f', struct.pack('<7i', *words[:7])), 0.), 0
        point = struct.pack('<8i', *words[1:9]).partition(b'\0')[0].decode('ascii')
        values = struct.unpack('<7f', struct.pack('<7i', *words[9:16]))
    xyz = anchors.get(point, _ZERO)
    coords = tuple(values[i] + xyz[i % 3] if flag else previous[i]
                   for i, flag in enumerate(words[-6:]))
    fov = values[6] or previous[6]
    return (*coords, fov, 0.), words[-7]


def sample(archive=OUTPUT, name='eg_ball01', side='player', branch=123, view=None,
           *, anchors=None, trainer=None):
    """Return one camera dictionary per VI tick, indexed from zero.

    `archive` is a path or open Max scene ZipFile. `side` selects the player
    or rival tracks. Supply `trainer='tr0001_00'` etc. for a named eg_ball02
    throw. Optional `anchors` maps Sword point IDs (7, 31) or the eg_ball03
    trainer's 'loc_eff_eye' to local XYZ coordinates in cm. Absent points
    leave the authored offsets relative to the origin.

    Each row has a 3x4 view, vertical FOV in degrees, eye, target, up,
    roll in radians, space and source. Multiply only the last column of
    the view by Wii units per cm. Keep the authored shot on the final
    preset request until the caller can hand back to its battle camera.
    """
    kind = name.removesuffix('_crw')
    if kind not in ('eg_ball01', 'eg_ball02', 'eg_ball03'):
        raise ValueError('Expected a Sword Max Ball scene')
    anchors = anchors or {}
    with (nullcontext(archive) if isinstance(archive, ZipFile) else ZipFile(archive)) as z:
        manifest = json.loads(z.read('manifest.json'))
        assets = manifest['assets']

        def read(path):
            return json.loads(z.read(assets[path]['track']))

        scene = max_timeline.read(z, name)
        events = max_timeline.select(scene, side, branch, view)
        landing = [e for e in events if e['command'] == 59]
        if len(landing) != 1:
            raise ValueError(f'No unique landing camera for branch {branch}, view {view}')
        # At the cut #59 binds to the actor's origin. Capture its #2 lift
        # here, before the actor descends separately during the dolly out.
        lift = next((e['position'][1] for e in reversed(events) if e['command'] == 2
                     and e['start'] < landing[0]['start'] and '9' in e['conditions']), 0.)
        cameras = {}
        if trainer is not None:
            if kind != 'eg_ball02' or trainer not in manifest['trainer_cameras']:
                raise ValueError(f'No Sword trainer camera {trainer!r} for {name}')
            cameras = manifest['trainer_cameras'][trainer]
        shots, rolls, presets, shakes = [], {}, {}, []
        for e in events:
            code, start, end = e['command'], e['start'], e['end']
            if code in (61, 59):
                base, anim = e['assets']
                if code == 61 and cameras:
                    stage = {4: 'start', 5: 'loop', 6: 'end'}[e['words'][0]]
                    anim = cameras[stage]
                    base = anim[:-1]
                offset = (0., lift, 0.) if code == 59 else _ZERO
                space = 'actor' if code == 59 else 'trainer'
                shots.append((start, end, space, anim, (read(base), read(anim), offset)))
            elif code in (47, 50, 73):
                space = {47: 'world', 50: 'actor', 73: 'trainer'}[code]
                shots.append((start, end, space, code, e))
            elif code == 58:
                rolls[start] = math.radians(e['roll'])
            elif code == 52:
                presets[start] = e['preset']
            elif code == 57:
                shakes.append((start, end, *e['shake'], *e['words'][3:]))

    if not shots or shots[0][0] != 0:
        raise ValueError('Missing opening camera')
    rows, index, pose, preset = [], 0, None, None
    for frame in range(scene['end']):
        # Adjacent ramps can share an endpoint. Resolve that exact pose
        # before the next key reads the active components as its start.
        if index and isinstance(source, int) and frame == last:
            pose = goal
        while index < len(shots) and shots[index][0] == frame:
            first, last, space, source, payload = shots[index]
            index += 1
            preset, roll, curve = None, None, 0
            if isinstance(source, int):
                origin = pose
                goal, curve = _script_key(payload, pose, anchors)
                if first == last:
                    pose = goal
        if isinstance(source, str):
            base, anim, offset = payload
            pose = _clip(base, anim, frame-first, offset)
        elif first != last:
            # The standard 123/226 route has only instant SESD keys. Other
            # branches also span keyframes. Interpolate lens and coordinates
            # together and keep the curve ID for the game's easing routine.
            pose = _lerp(origin, goal, (frame-first) / (last-first))
        roll = rolls.get(frame, roll)
        preset = presets.get(frame, preset)
        eye, target, fov = pose[:3], pose[3:6], pose[6]
        angle = pose[7] if roll is None else roll
        if not (0 < fov < 180 and math.isfinite(angle) and all(map(math.isfinite, pose))):
            raise ValueError(f'Invalid Sword camera at frame {frame}')
        matrix = _view(eye, target, angle)
        rows.append(dict(frame=frame, space=space, source=source, view=matrix, fov=fov,
                         eye=eye, target=target, up=matrix[1][:3], roll=angle, curve=curve,
                         preset=preset, shake=tuple(s for s in shakes if s[0] <= frame < s[1])))
    return rows
