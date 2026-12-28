"""The model of Sword that a giant was made from: its meshes, what its materials say, and their pictures."""
import struct
from types import SimpleNamespace

import numpy as np

import finer
import sword
import sword_clips
import swordfix
from fb import T

UNIT = .1                              # (one of Sword's units in ours)


def _see_through(name, shiny):
    """{material: how it is laid on what is behind it, 0 for solid}"""
    data = sword_clips.files(name).read('bin/pokemon/%s/mdl/%s%s.gfbmdl' % (name, name, '_rare' if shiny else ''))
    return {m.str(0): struct.unpack_from('<I', data, m.pos + m.off(6))[0] if m.has(6) else 0 for m in T.root(data).vtables(6)}


def _eighths(info):
    """a sheet whose scale is two steps by an eighth: a quarter of its picture all the same"""
    for n in info.mats:
        sheet = info.sheet(n)
        if not sheet or not sheet.get('free'):
            continue
        look = info.look(n)
        found = {}
        for lead, layer, place in (('c', 'Color', look['C']), ('l', 'Layer1', look['L'])):
            far, steps = 0.0, True
            for clip in info.used + ['eye01']:
                for k, axis in enumerate('UV'):
                    for _frame, v in info.keys(clip, n, layer + 'UVTranslate' + axis) or ():
                        far = max(far, abs(v - place[2 + k]) * place[k])
                        steps = steps and abs(v * place[k] * 4 - round(v * place[k] * 4)) < .02
            if far > .1 and steps:
                found[lead] = dict(lead=lead, par=layer + 'UVTranslate', scale=place[:2], rest=place[2:4])
        if 'c' in found:
            found['c']['both'] = 'l' in found
            info._sheet[n] = found['c']


class Layers:
    """the pictures of a source's materials, plain or doubled"""

    def __init__(self, materials, pictures):
        self.materials, self.pictures, self._read = materials, pictures, {}

    def name(self, material, which):
        """the name of a material's picture, None where it has none"""
        name = self.materials[material]['maps'].get(which)
        return name if name in self.pictures else None

    def rgba(self, material, which):
        """a picture as it is, None where the material has none"""
        name = self.name(material, which)
        if name is None:
            return None
        p = self.pictures[name]
        return np.frombuffer(bytes(p['rgba']), np.uint8).reshape(p['height'], p['width'], 4)

    def colour(self, material, which='Col0Tex'):
        """a picture in linear colours, with its opacity"""
        name = self.name(material, which)
        if name is not None and name not in self._read:
            self._read[name] = swordfix.dec(self.pictures[name])
        return self._read.get(name)

    def light(self, material):
        """how much each texel of a material shines by itself, None for one that does not"""
        a = self.rgba(material, 'EmissionMaskTex')
        return None if a is None else a[:, :, :1].astype(np.float32) / 255


class Source:
    """sheets: {material: another one whose sheet it reads} (a lid's sheet lies where the glowing eye over it lies: the same
    sheet, whose eye shapes must meet)"""

    def __init__(self, name, shiny, sheets):
        self.name = name
        model = self.model = sword.load(sword_clips.pack_path(name), name, 1024, shiny)
        model['meshes'] = [dict(x, uv0=[(u[0], 1 - u[1]) for u in x['uv0']]) for x in model['meshes']]
        self.info = swordfix.Info(model, sword_clips.pack_path(name), name)
        _eighths(self.info)
        for n, other in sheets.items():
            self.info.look(n)['C'] = self.info.look(other)['C']
        self.blend = _see_through(name, shiny)
        self.joints = [b['name'] for b in model['skeleton']]
        materials, pictures = model['materials'], model['texture_data']
        self.plain = Layers(materials, pictures)
        cut = {m['maps'].get('Col0Tex') for m in self.info.mats.values() if m['values'].get('DiscardValuie')}
        self.finer = Layers(materials, finer.Pictures(pictures, materials, cut))
        self.meshes = []
        for x in model['meshes']:
            t = np.array(x['triangles'], int).reshape(-1, 3)
            t = t[(t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])]
            points = np.array(x['positions'], float)[:, :3] * UNIT
            self.meshes.append(SimpleNamespace(
                name=x['name'], joint=self.joints[x['bone']], material=x['material'], points=points, triangles=t,
                uv=np.array([u[:2] for u in x['uv0']], float), middles=points[t].mean(1), given=x))
        self._extent = {}

    def extent(self, material, place):
        """the least and the greatest place at which the material's meshes read a picture that lies at `place`"""
        key = material, tuple(place)
        if key not in self._extent:
            at = np.concatenate([swordfix.corners(m.given, place).reshape(-1, 2) for m in self.meshes if m.material == material])
            self._extent[key] = at.min(0), at.max(0)
        return self._extent[key]
