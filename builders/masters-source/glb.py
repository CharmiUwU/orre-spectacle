"""Writes a trainer as model.glb: its own skeleton, weights, texture places and pictures. Only the axes and the unit change."""
import io
import json
from pathlib import Path
import struct

import numpy as np
from PIL import Image

from gamemesh import unit
from glass import piece, steps
from parts import Parts
from surface import FLIP
from tools.common import require

UNIT = .1                                           # metres in a unit of the files
MODES = 'OPAQUE', 'MASK', 'BLEND'
NUMBERS = {'f4': 5126, 'u2': 5123, 'u4': 5125}


class Writer:
    """the numbers of a .glb and the tables that say where they are"""

    def __init__(self):
        self.blob, self.views, self.accessors = bytearray(), [], []

    def view(self, data, **more):
        self.blob += bytes(-len(self.blob) % 4)
        self.views.append({'buffer': 0, 'byteOffset': len(self.blob), 'byteLength': len(data), **more})
        self.blob += data
        return len(self.views) - 1

    def add(self, rows, kind, target=None, bounds=False):
        view = self.view(rows.tobytes(), **({'target': target} if target else {}))
        self.accessors.append({'bufferView': view, 'componentType': NUMBERS[rows.dtype.str[1:]], 'count': len(rows), 'type': kind,
                               **({'min': rows.min(0).tolist(), 'max': rows.max(0).tolist()} if bounds else {})})
        return len(self.accessors) - 1

    def points(self, p, used, uvs, normals, number):
        """what belongs to the points of one part"""
        return {'POSITION': self.add((p.points[used] * FLIP * UNIT).astype('<f4'), 'VEC3', 34962, True),
                'NORMAL': self.add(normals.astype('<f4'), 'VEC3', 34962),
                'TEXCOORD_0': self.add(uvs.astype('<f4'), 'VEC2', 34962),
                'JOINTS_0': self.add(number[p.joints[used]].astype('<u2'), 'VEC4', 34962),
                'WEIGHTS_0': self.add(p.weights[used].astype('<f4'), 'VEC4', 34962)}


def points_of(p, triangles, light=None):
    """-> the points of these triangles, their normals, and the triangles by their numbers among them. light: the normal of each corner
    (relight.py); a point with several becomes several points."""
    if light is None:
        used, corners = np.unique(triangles, return_inverse=True)
        normals = unit(p.normals[used] * FLIP, 1e-9)
    else:
        rows = np.concatenate([triangles.reshape(-1, 1), light.reshape(-1, 3).view('<i4')], 1)
        _, first, corners = np.unique(rows, axis=0, return_index=True, return_inverse=True)
        used, normals = triangles.ravel()[first], light.reshape(-1, 3)[first]
    return used, normals, corners.reshape(-1, 3)


def write(p, path):
    """the model p, read and mended, into the file `path`"""
    parts, out = Parts(p), Writer()
    joints, number = parts.joints, np.zeros(len(p.names), int)
    number[joints] = np.arange(len(joints))
    place = p.places * FLIP * UNIT
    nodes = []
    for j in joints:
        up, below = p.parents[j], [int(number[k]) for k in joints if p.parents[k] == j]
        nodes.append({'name': parts.names[j], 'translation': (place[j] - (place[up] if up >= 0 else 0)).tolist(),
                      **({'children': below} if below else {})})
    nodes.append({'name': 'mesh', 'mesh': 0, 'skin': 0})

    images, materials, primitives, kept = [], [], [], {}
    for k, part in enumerate(parts.rows):
        used, normals, corners = points_of(p, part.triangles, p.light.get(k))
        name, picture, uvs, whole = part.picture, parts.pictures[part.picture], p.uvs[used], 1.
        if part.how:                                # (a picture of its own, no larger than the glass needs)
            picture, uvs = piece(picture, uvs)
            name = f'{name} {k}'
        if part.how == 2:
            picture, whole = steps(picture, uvs, corners, p.points[used])
        if name not in kept:
            data = io.BytesIO()
            picture.save(data, 'PNG')
            kept[name] = len(images)
            images.append({'bufferView': out.view(data.getvalue()), 'mimeType': 'image/png', 'name': name or 'plain'})
        # (of the material's own colour only how far one sees through it: the grey of .8 or .9 in 32 of the files is a default of the
        # program that wrote them, all materials alike; the skin in the pictures is the same as in the other outfits, whose files say white)
        materials.append({'name': part.material.name, 'doubleSided': not part.one_sided, 'alphaMode': MODES[part.how],
                          'pbrMetallicRoughness': {'baseColorFactor': [1, 1, 1, part.material.alpha * whole],
                                                   'baseColorTexture': {'index': kept[name]}}})
        primitives.append({'attributes': out.points(p, used, uvs, normals, number),
                           'indices': out.add(corners.astype('<u4').ravel(), 'SCALAR', 34963), 'material': k})
    bind = np.repeat(np.eye(4)[None], len(joints), 0)
    bind[:, 3, :3] = -place[joints]                 # (column after column: the place is in the last four numbers)
    inverse = out.add(bind.astype('<f4').reshape(-1, 16), 'MAT4')
    out.blob += bytes(-len(out.blob) % 4)
    text = json.dumps({
        'asset': {'version': '2.0', 'extras': {'gown': p.gown, **({'slim': p.slim} if p.slim else {})}},
        'scene': 0, 'scenes': [{'nodes': [int(number[j]) for j in joints if p.parents[j] < 0] + [len(joints)]}], 'nodes': nodes,
        'meshes': [{'primitives': primitives}], 'skins': [{'joints': list(range(len(joints))), 'inverseBindMatrices': inverse}],
        'materials': materials, 'images': images, 'textures': [{'source': k, 'sampler': 0} for k in range(len(images))],
        'samplers': [{'wrapS': 10497, 'wrapT': 10497}], 'accessors': out.accessors, 'bufferViews': out.views,
        'buffers': [{'byteLength': len(out.blob)}]}).encode()
    text += b' ' * (-len(text) % 4)
    Path(path).write_bytes(struct.pack('<4s4I', b'glTF', 2, 28 + len(text) + len(out.blob), len(text), 0x4E4F534A) + text
                           + struct.pack('<2I', len(out.blob), 0x004E4942) + out.blob)


def check(path):
    """Is the file whole? Every part has a picture, triangles, and points with joints of the skeleton whose shares make one."""
    data = Path(path).read_bytes()
    size, = struct.unpack_from('<I', data, 12)
    table, blob = json.loads(data[20:20 + size]), data[28 + size:]

    def numbers(accessor):
        accessor = table['accessors'][accessor]
        at, form = table['bufferViews'][accessor['bufferView']]['byteOffset'], {n: '<' + form for form, n in NUMBERS.items()}
        wide = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}[accessor['type']]
        return np.frombuffer(blob, form[accessor['componentType']], accessor['count'] * wide, at).reshape(-1, wide)
    joints, parts = len(table['skins'][0]['joints']), table['meshes'][0]['primitives']
    require(len(data) == struct.unpack_from('<I', data, 8)[0] and parts, 'the model is not whole.')
    for part in parts:
        name, triangles = table['materials'][part['material']]['name'], numbers(part['indices'])
        points, normals, uvs, own, shares = (numbers(part['attributes'][key]) for key in (
            'POSITION', 'NORMAL', 'TEXCOORD_0', 'JOINTS_0', 'WEIGHTS_0'))
        require(len(triangles) and len(triangles) % 3 == 0 and triangles.max() < len(points), f'the triangles of "{name}" are not right.')
        require(all(np.isfinite(rows).all() for rows in (points, normals, uvs)), f'the points of "{name}" are not right.')
        require(own.max() < joints and np.abs(shares.sum(1) - 1).max() < .001, f'the weights of "{name}" are not right.')
    for image in table['images']:
        view = table['bufferViews'][image['bufferView']]
        with Image.open(io.BytesIO(blob[view['byteOffset']:view['byteOffset'] + view['byteLength']])) as picture:
            picture.verify()
