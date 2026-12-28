"""The models of a script as parts of a block, with their pictures. What the light shades gets its stages later (props3ds.py)."""
import between
import gftexture
import megafx
import pica
import pica_light
import states
from usum_scripts import named

UNIT_MATRIX = (1., 0., 0., 0., 1., 0.)


def convert(cartridge, records):
    """-> [dict(name, model, motion, materials, loop, data)], the pictures [((name, wrap, wrap), (width, height, data))]"""
    parts, pictures = [], {}
    for model, motion in named(records):
        pack, own = cartridge.effect(model), {}
        name = megafx.model_pack(pack)[0][0][0]
        part = bake(name, pack, cartridge.effect(motion) if motion else None, own)
        # two models may have different pictures of the same name
        numbers = []
        for (picture, *wrap), pixels in own.items():
            key = (picture, *wrap)
            if pictures.get(key, pixels) != pixels:
                key = (picture + '#' + str(model), *wrap)
            pictures.setdefault(key, pixels)
            numbers.append(list(pictures).index(key))
        for material in part['mats']:
            material['units'] = [(numbers[k], unit) for k, unit in material['units']]
        data = bytearray(megafx.write_part(part, 0, 0, 0))
        between.pictures(data)
        states.put(data, pack[megafx.model_pack(pack)[0][0][1]:])
        parts.append(dict(name=name, model=model, motion=motion, materials=[m['m']['name'] for m in part['mats']], loop=part['loop'],
                          data=bytes(data)))
    return parts, list(pictures.items())


def material_stages(regs, constant_of, _colours, _light):
    if pica_light.plan(regs):
        tev = megafx.Tev(constant_of)
        tev.stage(255, 'rgba', 12, 28, (15,) * 4 + (0,) * 4, (7,) * 4 + (0,) * 4)
        return tev, ('static', 0)
    return pica.stages(pica.reds(pica.split(regs)[0]), constant_of)


def bake(name, pack, motion, pictures):
    """megafx.bake_part with this folder's materials"""
    with pica.extended(pica_to_tev=material_stages, uses_lit2=lambda regs: False):
        part = megafx.bake_part(name, pack, motion, pictures, [])
    sections = megafx.model_pack(pack)
    ends = sorted([o for s in sections for _, o in s] + [len(pack)])
    shaders = {name: megafx.shader_regs(pack[o:ends[ends.index(o) + 1]]) for name, o in sections[4]}
    for material in part['mats']:
        for new, unit, colour, alpha in pica.split(shaders.get(material['m']['fsh']) or {})[1]:
            second_picture(pack, sections, material, pictures, new, unit, colour, alpha)
        # a picture belongs to the unit its material names, not to its place in the list (Sky Uppercut's arm has one only, in the third)
        have = [unit['unit'] for _, unit in material['units']]
        if have != list(range(len(have))):
            at = [have.index(u) if u in have else None for u in range(max(have) + 1)]
            material['units'] = [material['units'][k or 0] for k in at]
            material['uv'] = [[row[k] if k is not None else UNIT_MATRIX for k in at] for row in material['uv']]
    return part


def second_picture(pack, sections, material, pictures, new, unit, colour, alpha):
    """a picture with one channel of another in its colour and one in its alpha, as the material's next unit"""
    units = [u['unit'] for _, u in material['units']]
    if len(units) != new:
        raise ValueError('%s: no place for a second picture' % material['m']['name'])
    source = material['units'][units.index(unit)][1]
    textures = (gftexture.read_gftexture(pack[o:]) for _, o in sections[1])
    t = next(t for t in textures if t and t['name'].lower() == source['name'].lower())
    pixels = t['rgba_flipped']
    data = bytes(pixels[4 * k + 'rgba'.index(x)] for k in range(t['width'] * t['height']) for x in (colour, colour, colour, alpha))
    key = (source['name'].lower() + '#' + colour + alpha, megafx.WRAP.get(source['wrap_u'], 0), megafx.WRAP.get(source['wrap_v'], 0))
    if key not in pictures:
        pictures[key] = (t['width'], t['height'], megafx.gx_rgba8(t['width'], t['height'], data))
    material['units'].append((list(pictures).index(key), dict(source, unit=new)))
    material['uv'] = [row + [row[units.index(unit)]] for row in material['uv']]
