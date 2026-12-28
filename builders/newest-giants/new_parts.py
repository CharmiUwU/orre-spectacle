"""Meshes of Sword's added to a giant as parts of its own."""
import struct

import numpy as np

from swordfix import put_x, put_y
from source import UNIT

POSITION, NORMAL, UV = 9, 10, 13
STRIP, TRIANGLES = 0x98, 0x90
GROUPS = 10                            # (sets of joints that one list of polygons may use)
# how a material is drawn -> the joint's bit for it, and that of all joints above it
ROUNDS = {0: (1 << 18, 1 << 28), 0x40000000: (1 << 20, 1 << 30), 0x60000000: (1 << 19, 1 << 29)}


def strips(triangles):
    """triangles (three point numbers each) -> (strips, single triangles), the sense of every triangle kept"""
    beside, left = {}, set(range(len(triangles)))
    for k, t in enumerate(triangles):
        for a in range(3):
            beside.setdefault((t[a], t[(a + 1) % 3]), []).append(k)

    def run(k, a):
        t = triangles[k]
        strip, used = [t[a], t[(a + 1) % 3], t[(a + 2) % 3]], [k]
        while True:
            edge = (strip[-1], strip[-2]) if len(strip) % 2 else (strip[-2], strip[-1])      # (every second triangle turns the other way)
            k = next((x for x in beside.get(edge, ()) if x in left and x not in used), None)
            if k is None:
                return strip, used
            t = triangles[k]
            strip.append(next(t[(i + 2) % 3] for i in range(3) if (t[i], t[(i + 1) % 3]) == edge))
            used.append(k)
    out, single = [], []
    for k in range(len(triangles)):
        if k in left:
            strip, used = max((run(k, a) for a in range(3)), key=lambda z: len(z[1]))
            if len(used) < 2:
                single.append(triangles[k])
            else:
                out.append(strip)
            left -= set(used)
    return out, single


def tenths(weights):
    """a point's joints as the first conversion rounded them: four at most, in steps of a tenth"""
    most = sorted(((b, x) for b, x in weights if x > 0), key=lambda p: -p[1])[:4]
    total = sum(x for _b, x in most)
    out = [(b, x) for b, x in ((b, round(x / total * 10)) for b, x in most) if x > 0]
    out[0] = out[0][0], out[0][1] + 10 - sum(x for _b, x in out)
    joined = {}
    for b, x in out:
        joined[b] = joined.get(b, 0) + x
    return tuple(sorted(joined.items()))


def _bind(giant, joint):
    """a joint that no part had hung on yet gets the inverse of its place at rest"""
    if giant.model.joints[joint].inv_bind is None and joint not in giant.bound:
        giant.bound.add(joint)
        inverse = np.linalg.inv(np.vstack([giant.rest()[joint], [0, 0, 0, 1]]))[:3]
        at = giant.joint_at[joint]
        giant.point(at + 0x38, giant.add(np.asarray(inverse, '>f4').tobytes()))
        giant.set(at + 4, giant.u32(at + 4) | 1)


def _list(giant, values):
    """values as a list in the data, each once: (its place, the number of every value)"""
    unique, numbers = np.unique(np.asarray(values, '>f4'), axis=0, return_inverse=True)
    return giant.add(unique.astype('>f4').tobytes(), 32), numbers.reshape(-1)


def layout(giant, rows):
    """how the points' values are stored: rows of (which value, how it is given, how many numbers it has, the bytes of one,
    the place of its list); the lists' numbers take two bytes"""
    at = giant.add(b''.join(struct.pack('>4I2BHI', value, given, count, 4, 0, 0, size, 0) for value, given, count, size, _list_at in rows)
                   + struct.pack('>4I2BHI', 0xFF, 0, 0, 0, 0, 0, 0, 0))
    for k, row in enumerate(rows):
        if row[4]:
            giant.point(at + 24 * k + 20, row[4])
    return at


def add_mesh(giant, mesh, material, place, both_sides=False):
    """a mesh of Sword's as a part of ours, weighted to its joints, its points where the body rests: the place of the part.
    place: Sword's uv -> ours. both_sides: whether it is seen from behind, too"""
    names, ours = giant.source.joints, {j.name: k for k, j in enumerate(giant.model.joints)}
    points, uv = np.array(mesh['positions'], float)[:, :3] * UNIT, place(np.array(mesh['uv0'], float)[:, :2])
    normals = np.array(mesh['normals'], float)[:, :3]
    normals /= np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-9)
    weights = [tenths(w) for w in mesh['weights']]
    # the first conversion turned every triangle round, too
    triangles = [t[::-1] for t in np.array(mesh['triangles'], int).reshape(-1, 3).tolist() if len(set(t)) == 3]
    for joint in sorted({ours[names[b]] for w in weights for b, _v in w}):
        _bind(giant, joint)
    (points_at, p), (normals_at, n), (uv_at, u) = (_list(giant, x) for x in (points, normals, uv))
    rows = (0, 1, 0, 0, 0), (POSITION, 3, 1, 12, points_at), (NORMAL, 3, 0, 12, normals_at), (UV, 3, 1, 8, uv_at)
    stored = layout(giant, rows)
    groups = []                                          # (each triangle to the list of polygons that grows least by it)
    for t in triangles:
        sets = {weights[v] for v in t}
        best = min((g for g in groups if len(g[0] | sets) <= GROUPS), key=lambda g: len(g[0] | sets) - len(g[0]), default=None)
        if best:
            best[0].update(sets)
            best[1].append(t)
        else:
            groups.append((sets, [t]))
    places, last, first = {}, None, 0
    for sets, own in groups:
        sets = sorted(sets)
        number = {s: k for k, s in enumerate(sets)}

        def corner(v):
            return struct.pack('>B3H', 3 * number[weights[v]], p[v], n[v], u[v])
        long, single = strips(own)
        content = b''.join(struct.pack('>BH', STRIP, len(s)) + b''.join(corner(v) for v in s) for s in long)
        if single:
            content += struct.pack('>BH', TRIANGLES, 3 * len(single)) + b''.join(corner(v) for t in single for v in t)
        content += bytes(-len(content) % 32)
        drawn = giant.add(content, 32)
        for s in sets:
            if s not in places:
                places[s] = giant.add(b''.join(struct.pack('>If', 0, v / 10) for _b, v in s) + bytes(8))
                for k, (b, _v) in enumerate(s):
                    giant.point(places[s] + 8 * k, giant.joint_at[ours[names[b]]])
        joints = giant.add(bytes(4 * len(sets) + 4))
        for k, s in enumerate(sets):
            giant.point(joints + 4 * k, places[s])
        polygons = giant.add(struct.pack('>3I2H2I', 0, 0, 0, 0x2001 if both_sides else 0xA001, len(content) // 32, 0, 0))
        for offset, to in ((8, stored), (0x10, drawn), (0x14, joints)):
            giant.point(polygons + offset, to)
        if last is None:
            first = polygons
        else:
            giant.point(last + 4, polygons)
        last = polygons
    return add_part(giant, material, first)


def add_part(giant, material, polygons):
    at = giant.add(bytes(16))
    giant.point(at + 8, material)
    giant.point(at + 12, polygons)
    return at


def hang(giant, joint, parts, flags=0x84):
    """parts on an empty joint, which the game then visits for the rounds they are drawn in"""
    at, u32 = giant.joint_at[joint], giant.u32
    giant.link(at + 0x10, parts, 4)
    rounds = {u32(u32(p + 8) + 4) & 0x60000000 for p in parts}
    giant.set(at + 4, flags | sum(ROUNDS[r][0] for r in rounds))
    up = giant.model.joints[joint].parent
    while up >= 0:
        at = giant.joint_at[up] + 4
        giant.set(at, u32(at) | sum(ROUNDS[r][1] for r in rounds))
        up = giant.model.joints[up].parent


def placing(giant, part):
    """Sword's uv -> the uv of a new point that reads the picture as `part` does"""
    (a, b, c, d), _miss = giant.fit(part)
    t = part.texture
    across, down = t.repeat_s / t.scale[0], t.repeat_t / t.scale[1]
    return lambda uv: np.stack([(uv[:, 0] - b) / a / across + t.trans[0], (uv[:, 1] - d) / c / down + t.trans[1]], 1)


def plain_placing(place):
    """Sword's uv -> the uv of a new point that reads a picture laid once and plainly"""
    return lambda uv: np.stack([put_x(place, uv[:, 0]), put_y(place, uv[:, 1])], 1)


def copy(giant, at, size, pointers):
    """a piece of the data once more, with its pointers"""
    new = giant.add(bytes(giant.data[at:at + size]))
    for p in pointers:
        giant.point(new + p, giant.u32(new + p))
    return new


def lay(giant, at, scale, place, wrap):
    """how the picture object at `at` lies on a part: its scale and place, how it goes on past its edges"""
    struct.pack_into('>9f2I2B', giant.data, at + 0x10, 0, 0, 0, scale[0], scale[1], 1, place[0], place[1], 0, wrap[0], wrap[1], 1, 1)


def new_picture(giant, content, w, h, form, ahead=False):
    """a picture behind the data: the place of its entry, which stands behind its bytes or ahead of them"""
    entry = struct.pack('>I2H2I2f', 0, w, h, form, 0, 0.0, 0.0)
    if ahead:
        entry, at = giant.add(entry), giant.add(content, 32)
    else:
        at, entry = giant.add(content, 32), giant.add(entry)
    giant.point(entry, at)
    return entry
