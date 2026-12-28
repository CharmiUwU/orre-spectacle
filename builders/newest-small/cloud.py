"""The red cloud over a giant: Sword's own 33 puffs and their motion, in the form the game draws them from.

DMCL, big-endian: 0x00 magic | 0x04 version 1 | 0x08 meshes, puffs, frames, frames a second (u32 each) | 0x18 vertices: place, number |
0x20 mesh table | 0x24 puff table | 0x28 frames | 0x2C picture | 0x30 its width, height (u16) | 0x34 its GX format | 0x38 size |
0x3C the light (s8 x3)
vertex: position f32 x3, normal f32 x3 | mesh: its display list's place and size, first vertex, vertices (u32) | puff: its mesh (u8) |
frame: 33 puffs x (turn f32 x9 by rows, place f32 x3, size f32); the ring's radius is 1 (Sword's 1000)
"""
import struct

import numpy as np

import gcloud

RADIUS = 1000.0
# Sword's shader lights the cloud in two tones and brightens its rim. A picture stands for it: across it the side that faces the
# light, down it how much a point faces the viewer. The two tones are those of the clouds the Gigantamax looks carry.
LIT, DARK, LIGHT = (216, 40, 76), (104, 20, 36), (.27, .80, .53)
WIDTH, HEIGHT = 32, 64


def turn(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def strips(triangles):
    """the triangles as strips, longest first way out of three; each triangle once, its side kept"""
    triangles = [tuple(int(x) for x in t) for t in triangles]
    edges = {}
    for i, t in enumerate(triangles):
        for k in range(3):
            edges.setdefault((t[k], t[(k + 1) % 3]), []).append(i)
    used = [False] * len(triangles)

    def walk(i, k):
        t = triangles[i]
        strip, seen = [t[k], t[(k + 1) % 3], t[(k + 2) % 3]], {i}
        while True:
            a, b = strip[-2:]
            # the shared edge as the next triangle has it: the turn alternates along a strip
            edge = (b, a) if len(strip) % 2 else (a, b)
            following = next((j for j in edges.get(edge, ()) if not used[j] and j not in seen), None)
            if following is None:
                return strip, seen
            seen.add(following)
            strip.append(next(v for v in triangles[following] if v not in edge))
    out = []
    for i in range(len(triangles)):
        if used[i]:
            continue
        strip, seen = max((walk(i, k) for k in range(3)), key=lambda x: len(x[1]))
        for j in seen:
            used[j] = True
        out.append(strip)
    return out


def triangles_of(strip):
    """the triangles of a strip, each beginning at its lowest corner"""
    for i in range(len(strip) - 2):
        t = (strip[i], strip[i + 1], strip[i + 2]) if i % 2 == 0 else (strip[i + 1], strip[i], strip[i + 2])
        low = t.index(min(t))
        yield t[low:] + t[:low]


def picture():
    """what stands for the shader, as GameCube RGBA8 (4x4 tiles: alpha and red pairs, then green and blue)"""
    def linear(colour):
        return (np.array(colour) / 255.) ** 2.2
    rim = np.array(gcloud.RIM_RGB) * 2
    pixels = np.zeros((HEIGHT, WIDTH, 4), np.uint8)
    pixels[..., 3] = 255
    for y in range(HEIGHT):
        facing = max((y + .5) / HEIGHT * 2 - 1, 0)
        for x in range(WIDTH):
            c = linear(LIT if (x + .5) / WIDTH * 2 - 1 >= 0 else DARK) + rim * (1 - facing) ** 5 * .5
            top = c.max()
            c = c / top if top > 1 else c
            pixels[y, x, :3] = np.round(255 * np.clip(c, 0, 1) ** (1 / 2.2))
    tiles = b''
    for y in range(0, HEIGHT, 4):
        for x in range(0, WIDTH, 4):
            t = pixels[y:y + 4, x:x + 4].reshape(16, 4)
            tiles += t[:, [3, 0]].tobytes() + t[:, [1, 2]].tobytes()
    return tiles


def puffs():
    """the different meshes, and for each puff its mesh and its joint"""
    model = gcloud._load()[0]
    rest = gcloud.world(None)
    meshes, which, joints = [], [], []
    for mesh in model['meshes']:
        used = {bone for weights in mesh['weights'] for bone, _ in weights}
        if len(used) != 1:
            raise ValueError('A puff of the cloud hangs on more than one joint.')
        joint = used.pop()
        places, normals = zip(*[gcloud.unbind(rest, joint, p, n) for p, n in zip(mesh['positions'], mesh['normals'])])
        places, normals = np.array(places) / RADIUS, np.array(normals)
        normals /= np.linalg.norm(normals, axis=1, keepdims=True)
        corners = np.array(mesh['triangles']).reshape(-1, 3)
        same = next((i for i, (p, n, t) in enumerate(meshes) if p.shape == places.shape and np.abs(p - places).max() < 1e-4 and
                     np.abs(n - normals).max() < .02 and (t == corners).all()), None)
        if same is None:
            same = len(meshes)
            meshes.append((places, normals, corners))
        which.append(same)
        joints.append(joint)
    return meshes, which, joints


def motion(joints):
    """one row a frame: each puff's turn, place and size"""
    rows = []
    for frame in range(gcloud._load()[2] - 1):          # the last frame is the first again
        world = gcloud.world(frame)
        row = []
        for joint in joints:
            q, place, size = world[joint]
            if max(size) - min(size) >= 1e-3 * max(size):
                raise ValueError('A puff of the cloud is stretched one way.')
            row.append(np.concatenate([turn(q).ravel(), np.array(place) / RADIUS, [size[0]]]))
        rows.append(row)
    return np.array(rows)


def make():
    """the finished file"""
    meshes, which, joints = puffs()
    frames = motion(joints)
    if (len(meshes), len(which), len(frames)) != (11, 33, 300):
        raise ValueError(f"Sword's cloud has {len(meshes)} meshes, {len(which)} puffs and {len(frames)} frames, not 11, 33 and 300.")
    vertices, table, lists = [], [], []
    first = 0
    for places, normals, corners in meshes:
        found = strips(corners)
        whole = sorted(t for s in found for t in triangles_of(s))
        if whole != sorted(t for c in corners for t in triangles_of([int(x) for x in c])):
            raise ValueError('The strips of a puff are not its triangles.')
        # (the triangles keep Sword's order, against the clock seen from outside: GX's back, so the game culls the front)
        commands = b''.join(struct.pack('>BH', 0x9F, len(s)) + b''.join(struct.pack('>HH', v + first, v + first) for v in s) for s in found)
        lists.append(commands + b'\0' * (-len(commands) % 32))
        table.append((len(lists[-1]), first, len(places)))
        first += len(places)
        vertices.append(np.hstack([places, normals]))
    out = bytearray(0x40)

    def add(data):
        out.extend(b'\0' * (-len(out) % 32))
        at = len(out)
        out.extend(data)
        return at
    at_vertices = add(np.vstack(vertices).astype('>f4').tobytes())
    at_lists = [add(commands) for commands in lists]
    at_table = add(b''.join(struct.pack('>4I', at, *row) for at, row in zip(at_lists, table)))
    at_puffs = add(bytes(which))
    at_frames = add(frames.astype('>f4').tobytes())
    at_picture = add(picture())
    struct.pack_into('>4s11I2H2I3b', out, 0, b'DMCL', 1, len(meshes), len(which), len(frames), 60, at_vertices, first, at_table, at_puffs,
                     at_frames, at_picture, WIDTH, HEIGHT, 6, len(out), *[round(127 * x) for x in LIGHT])
    return bytes(out)
