"""The see-through shells of both Primals, made solid.

Primal Kyogre's fins are windows over glowing parts inside its body; Primal Groudon's plates lie over its magma. The game draws both half
transparent. Here a ray goes from each texel of the shell into the body. The picture it meets is mixed under the shell's own colour as
the game would mix it, and the shell is drawn opaque. Parts that only a window showed are left out of the model."""
import itertools

import windows

GAP = 3                                                 # (texels: seams that the rays slip through, between two halves of a lining)
RING = [(dx, dy) for r in range(1, GAP + 1) for dy in range(-r, r + 1) for dx in ((-r, r) if abs(dy) != r else range(-r, r + 1))]
EDGE = -0.08                                            # (how far outside a triangle a texel still belongs to it)
SAME = 40 ** 2                                          # (so near to a colour of the glow a texel counts as that glow)


def looks(model):
    """the pictures of the normal and the shiny look, and which one a material uses"""
    return (('normal', model['texture_data'], model['material_textures']), ('shiny', model['shiny_texture_data'], model['shiny_material_textures']))


def name(mesh):
    return mesh.get('shape') or mesh['name']


def corners(mesh, material, width, height):
    """(triangle, its three corners in the picture) without those that go across the picture's edge"""
    su, sv, tu, tv = material.get('uv_transform', (1.0, 1.0, 0.0, 0.0))
    for triangle in mesh['triangles']:
        spots = [((mesh['uv0'][i][0] * su + tu) % 1.0 * width, (mesh['uv0'][i][1] * sv + tv) % 1.0 * height) for i in triangle]
        xs, ys = zip(*spots)
        if max(xs) - min(xs) <= width / 2 and max(ys) - min(ys) <= height / 2:
            yield triangle, spots


def texels(spots, width, height):
    """(texel, how much of each corner is in it) for a triangle in the picture"""
    (x0, y0), (x1, y1), (x2, y2) = spots
    size = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
    if abs(size) < 1e-12:
        return
    for y in range(max(0, int(min(y0, y1, y2)) - 1), min(height, int(max(y0, y1, y2)) + 2)):
        for x in range(max(0, int(min(x0, x1, x2)) - 1), min(width, int(max(x0, x1, x2)) + 2)):
            px, py = x + 0.5, y + 0.5
            a = ((y1 - y2) * (px - x2) + (x2 - x1) * (py - y2)) / size
            b = ((y2 - y0) * (px - x2) + (x0 - x2) * (py - y2)) / size
            if min(a, b, 1 - a - b) >= EDGE:
                yield y * width + x, (a, b, 1 - a - b)


def mixed(share, values):
    """a value between three corners"""
    return tuple(share[0] * a + share[1] * b + share[2] * c for a, b, c in zip(*values))


def meet(p, way, a, b, c):
    """(distance, u, v) where a ray goes through a triangle, or None"""
    e = b[0] - a[0], b[1] - a[1], b[2] - a[2]
    f = c[0] - a[0], c[1] - a[1], c[2] - a[2]
    h = way[1] * f[2] - way[2] * f[1], way[2] * f[0] - way[0] * f[2], way[0] * f[1] - way[1] * f[0]
    size = e[0] * h[0] + e[1] * h[1] + e[2] * h[2]
    if abs(size) < 1e-9:
        return None
    size = 1.0 / size
    s = p[0] - a[0], p[1] - a[1], p[2] - a[2]
    u = size * (s[0] * h[0] + s[1] * h[1] + s[2] * h[2])
    if u < 0 or u > 1:
        return None
    q = s[1] * e[2] - s[2] * e[1], s[2] * e[0] - s[0] * e[2], s[0] * e[1] - s[1] * e[0]
    v = size * (way[0] * q[0] + way[1] * q[1] + way[2] * q[2])
    if v < 0 or u + v > 1:
        return None
    return size * (f[0] * q[0] + f[1] * q[1] + f[2] * q[2]), u, v


class Inside:
    """the triangles of everything but the shell, in a grid"""

    def __init__(self, model, how):
        self.far, self.near, self.cell = how['far'], how['near'], how['cell']
        self.triangles = [(mesh, triangle, [mesh['positions'][i] for i in triangle]) for mesh in model['meshes']
                          if mesh['material'] != how['material'] for triangle in mesh['triangles']]
        self.grid = {}
        for k, (_, _, places) in enumerate(self.triangles):
            reach = [range(int(min(axis) // self.cell), int(max(axis) // self.cell) + 1) for axis in zip(*places)]
            for box in itertools.product(*reach):
                self.grid.setdefault(box, []).append(k)

    def first(self, p, way):
        """(triangle, u, v) that a ray meets first, or None"""
        seen, best = set(), None
        for step in range(int(self.far / (self.cell / 2)) + 2):
            t = min(self.far, step * self.cell / 2)
            if best and t > best[0] + self.cell:
                break
            for k in self.grid.get(tuple(int((p[i] + way[i] * t) // self.cell) for i in range(3)), ()):
                if k not in seen:
                    seen.add(k)
                    hit = meet(p, way, *self.triangles[k][2])
                    if hit and self.near < hit[0] <= self.far and (best is None or hit[0] < best[0]):
                        best = hit[0], k, *hit[1:]
        return best and best[1:]


def behind(model, how, inside, width, height):
    """{texel of the shell: what lies behind it}"""
    material, camera, hits = model['materials'][how['material']], how.get('camera'), {}
    if camera:
        length = sum(x * x for x in camera) ** 0.5
        camera = tuple(x / length for x in camera)
    for mesh in model['meshes']:
        if mesh['material'] != how['material']:
            continue
        for triangle, spots in corners(mesh, material, width, height):
            for texel, share in texels(spots, width, height):
                if texel in hits:
                    continue
                place = mixed(share, [mesh['positions'][i] for i in triangle])
                n = mixed(share, [mesh['normals'][i] for i in triangle])
                length = (n[0] ** 2 + n[1] ** 2 + n[2] ** 2) ** 0.5 or 1.0
                way = -n[0] / length, -n[1] / length, -n[2] / length
                if camera and -(way[0] * camera[0] + way[1] * camera[1] + way[2] * camera[2]) >= how['facing']:
                    way = camera                        # (a window that faces the battle camera: what is seen through it from there)
                hit = inside.first(place, way)
                if not hit and how.get('outwards'):     # (a plate that lies a hair below the skin)
                    hit = inside.first(place, (-way[0], -way[1], -way[2]))
                hits[texel] = hit
    closed = {}
    for texel, hit in hits.items():
        if not hit:
            x, y = texel % width, texel // width
            near = (hits.get((y + dy) * width + x + dx) for dx, dy in RING if 0 <= x + dx < width and 0 <= y + dy < height)
            closed[texel] = next((h for h in near if h and inside.triangles[h[0]][0]['material'] not in how.get('not', ())), None)
    hits.update(closed)
    return hits


def seen(model, pictures, uses, hit, inside, light):
    """the colour at the place a ray met, as the stadium lights it"""
    mesh, (a, b, c), _ = inside.triangles[hit[0]]
    material, picture, uv = model['materials'][mesh['material']], pictures[uses[mesh['material'].split('~')[0]]], mesh['uv0']
    _, u, v = hit
    s, t = ((1 - u - v) * uv[a][i] + u * uv[b][i] + v * uv[c][i] for i in (0, 1))
    su, sv, tu, tv = material.get('uv_transform', (1.0, 1.0, 0.0, 0.0))
    width, height = picture['width'], picture['height']
    at = (int((t * sv + tv) % 1.0 * height) % height * width + int((s * su + tu) % 1.0 * width) % width) * 4
    return [x * (1.0 if material.get('unlit') else light) for x in picture['rgba'][at:at + 3]]


def solid(model, how, glow=None, drawn=None):
    """glow: the colours of what glows inside; drawn: how the windows are drawn over it"""
    shell, light = model['materials'][how['material']], how['light']
    first = model['texture_data'][model['material_textures'][how['material']]]
    width, height = first['width'], first['height']
    inside = Inside(model, how)
    hits = behind(model, how, inside, width, height)
    for look, pictures, uses in looks(model):
        key = uses[how['material']]
        rgba, glows = bytearray(pictures[key]['rgba']), {}
        for texel, hit in hits.items():
            own, alpha = rgba[texel * 4:texel * 4 + 3], rgba[texel * 4 + 3] / 255.0 * shell.get('alpha', 1.0)
            colour = [x * light for x in own] if how.get('unlit') else own
            if hit:
                there = seen(model, pictures, uses, hit, inside, light)
                colour = [x * alpha + y * (1 - alpha) for x, y in zip(colour, there)]
                if glow and model['materials'][inside.triangles[hit[0]][0]['material']].get('unlit'):
                    far, layer = min((sum((x - y) ** 2 for x, y in zip(there, tone)), n) for n, tone in enumerate(glow[look], 1))
                    if far < SAME:
                        glows[texel] = layer
            rgba[texel * 4:texel * 4 + 3] = bytes(max(0, min(255, round(x))) for x in colour)
        if drawn:
            windows.draw(rgba, width, height, hits, glows, drawn, look)
        rgba[3::4] = b'\xff' * (width * height)
        pictures[key] = dict(pictures[key], rgba=bytes(rgba))
    shell['translucent'] = False
    shell.pop('alpha', None)
    shell.pop('no_depth', None)
    if how.get('unlit'):
        shell['unlit'] = True
    model['meshes'][:] = [mesh for mesh in model['meshes'] if not any(part in name(mesh) for part in how.get('gone', ()))]
