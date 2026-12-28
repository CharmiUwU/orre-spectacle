"""What both Primals of Legends Z-A need on top of the shared converter. settings.json has the numbers for each.

- Primal Kyogre's battle motions are only there as the game's set 10; the converter knows the sets 00 and 20.
- It lies on the water line in them. Here it is raised to where it hovers in Ultra Sun.
- The roar is Ultra Sun's: Legends Z-A has none for the moment they appear. Both games have the same joints under other names.
- The pictures of opaque materials keep no alpha, and the see-through shells become solid (shell.py)."""
import json
import os
from pathlib import Path
import re

from PIL import Image, ImageDraw

import bntx
import run_trinity
import shell
import skinbake
import switch2pkx
from tools.common import require
import trinity

SETTINGS = json.loads(Path(__file__).with_name('settings.json').read_text(encoding='utf8'))
CONVERTER = switch2pkx.C
ROAR, SLOT = 7, 14                      # (the motion in Ultra Sun; the section of a model that the engine plays when a Primal appears)
EASE = 16                               # (frames in which the end of Kyogre's roar comes down to the idle)
LIT = '~u'                              # (ends the name of a material's copy that glows by itself)


def battle_set():
    for names in trinity.BATTLE.values():
        tens = ['+'.join('10' + part[2:] for part in name.split('+')) for name in names if name.startswith('00')]
        names.extend(name for name in tens if name not in names)
    known = skinbake._animated_glow

    def animated_glow(read, model_id):
        found = known(read, model_id)
        for idle in () if found else ('10001_battlewait01_loop', '10000_defaultwait01_loop'):
            data = read(f'{model_id}_{idle}.tracm')
            if data:
                return {word.decode() for word in re.findall(rb'[A-Za-z_][A-Za-z0-9_]{2,}', data)}
        return found
    skinbake._animated_glow = animated_glow


def pictures(how):
    """sizes and colours, before the pictures are made"""
    whole, one = skinbake.bake_model, skinbake.bake_texture

    def bake_model(model, read, log):
        for look, materials in (('normal', model['materials_raw']), ('shiny', model['rare_materials_raw'])):
            for name, values in how.get('colours', {}).get(look, {}).items():
                materials[name]['vec4'].update({key: tuple(value) for key, value in values.items()})
        return whole(model, read, log)

    def bake_texture(materials, meshes, decode, target, log=None):
        size = how['sizes'].get(materials[0].get('name'))
        os.environ['SKIN_SIZE'] = str(size or 'auto')
        try:
            return one(materials, meshes, decode, size or target, log)
        finally:
            os.environ['SKIN_SIZE'] = 'auto'
    skinbake.bake_model, skinbake.bake_texture = bake_model, bake_texture


def raise_by(model, height):
    """the joints below the root, every vertex and the height of those joints in every motion"""
    known = {bone['name'] for bone in model['skeleton']}
    roots = {bone['name'] for bone in model['skeleton'] if bone['parent'] not in known}
    first = {bone['name'] for bone in model['skeleton'] if bone['parent'] in roots}
    for bone in model['skeleton']:
        if bone['name'] in first:
            x, y, z = bone['translation']
            bone['translation'] = x, y + height, z
    for mesh in model['meshes']:
        mesh['positions'] = [(x, y + height, z) for x, y, z in mesh['positions']]
    for motions in model['motions'].values():
        for _, motion in motions:
            for name in first & motion['bones'].keys():
                tracks = motion['bones'][name]['tracks']
                tracks[7] = [(frame, y + height, slope) for frame, y, slope in tracks[7]]


def glowing(model, how, read):
    """the parts that glow by themselves get a material without the stadium's light, and the colours the game's glow has"""
    name = how['material']
    model['materials'][name + LIT] = dict(model['materials'][name], unlit=True)
    parts = [mesh for mesh in model['meshes'] if mesh['material'] == name and any(part in shell.name(mesh) for part in how['parts'])]
    for mesh in parts:
        mesh['material'] = name + LIT
    layers = bntx.textures(read(model['materials_raw'][name]['maps']['LayerMaskMap']))[0]
    for look, textures, uses in shell.looks(model):
        texture = textures[uses[name]]
        width, height, rgba = texture['width'], texture['height'], bytearray(texture['rgba'])
        w, h, data = bntx.decode(layers, max(width, height))
        share = Image.frombytes('RGBA', (w, h), bytes(data)).convert('RGB')
        share = (share if (w, h) == (width, height) else share.resize((width, height), Image.BILINEAR)).tobytes()
        mask = Image.new('L', (width, height), 0)
        for mesh in parts:
            for _, spots in shell.corners(mesh, model['materials'][name], width, height):
                ImageDraw.Draw(mask).polygon(spots, fill=255)
        light = {i: rgba[i * 4] * 0.3 + rgba[i * 4 + 1] * 0.59 + rgba[i * 4 + 2] * 0.11 for i, inside in enumerate(mask.tobytes()) if inside}
        usual = sorted(light.values())[len(light) // 2]
        for i, own in light.items():
            weights = [x / 255.0 for x in share[i * 3:i * 3 + 3]]
            whole = sum(weights)
            if whole > 0:
                relief = max(0.85, min(1.05, own / usual))
                rgba[i * 4:i * 4 + 3] = bytes(max(0, min(255, round(sum(w * tone[q] for w, tone in zip(weights, how[look])) / whole * relief)))
                                              for q in range(3))
        textures[uses[name]] = dict(texture, rgba=bytes(rgba))


def opaque(model):
    """an opaque material's picture holds the alpha of a shell that shares its file: the converter would draw it see-through"""
    for name, material in model['materials_raw'].items():
        if (material.get('alpha_type') or 'Opaque').lower() == 'opaque':
            for _, textures, uses in shell.looks(model):
                texture = textures.get(uses.get(name))
                if texture:
                    rgba = bytearray(texture['rgba'])
                    rgba[3::4] = b'\xff' * (len(rgba) // 4)
                    textures[uses[name]] = dict(texture, rgba=bytes(rgba))


def same_joints(theirs, ours, raised):
    """{joint in Ultra Sun: the same joint here}. Both lists run through the same tree; here are eyelids and meshes besides"""
    theirs = [bone for bone in theirs if not bone['name'].endswith('Skin')]
    end = [bone['name'] for bone in ours].index('lod_group')
    ours = [bone for bone in ours[:end] if '_eye' not in bone['name']]
    names = {a['name']: b['name'] for a, b in zip(theirs, ours)}
    require(len(theirs) == len(ours) == len(names), 'The joints of both games do not match')
    for a, b in zip(theirs, ours):
        lift = raised if b['name'] == 'origin' else 0
        near = all(abs(x + (lift if key == 'translation' and i == 1 else 0) - y) < far for key, far in
                   (('rotation', 0.005), ('scale', 0.001), ('translation', 0.03)) for i, (x, y) in enumerate(zip(a[key], b[key])))
        require(near and names.get(a['parent'], '') == b['parent'], f"The joint {b['name']} is not where Ultra Sun has it")
    return names


def roar(cartridge, how):
    """Ultra Sun's roar as one more motion, played when the Primal appears"""
    import gfmodel
    import gfmotion
    import rom3ds
    choose, raised = switch2pkx._motions, how.get('raised', 0)

    def motions(model):
        parsed, slots, used = choose(model)
        with rom3ds.Rom3DS(cartridge) as rom:
            theirs = rom.read_pokemon_slot(how['national'], 1)
            names = same_joints(gfmodel.read_gfmodel(theirs['model_pc'][0])['skeleton'], model['skeleton'], raised)
            motion = gfmotion.read_gfmotion(theirs['battle_motions'][ROAR])
        bones = {names[name]: tracks for name, tracks in motion['bones'].items()}
        require(not motion['loop'] and not slots[SLOT][1] and ROAR not in parsed, 'Not the roar of a Primal')
        if raised:                      # (the roar has the height itself)
            tracks = bones['waist']['tracks']
            tracks[7] = [(frame, y - raised, slope) for frame, y, slope in tracks[7]]
        parsed[ROAR] = dict(motion, bones=bones)
        slots[SLOT] = 4, [ROAR]
        used.append(ROAR)
        return parsed, slots, used
    switch2pkx._motions = motions


def at(keys, frame):
    """the value of a track at a frame"""
    if frame <= keys[0].frame:
        return keys[0].value
    for a, b in zip(keys, keys[1:]):
        if frame <= b.frame:
            return a.value + (b.value - a.value) * (frame - a.frame) / (b.frame - a.frame)
    return keys[-1].value


def landing():
    """the roar ends a little higher than the idle begins: the waist comes down in the last frames, as fast as the idle goes on"""
    sample = CONVERTER._sample_animations

    def sampled(*args, **kwargs):
        motions, materials, lengths, times = sample(*args, **kwargs)
        idle, own = ({bone.bone_name: bone for bone in motions[i]}['waist'].location for i in (0, ROAR))
        last, keys = lengths[ROAR] - 1, [key for key in own[1] if key.frame < lengths[ROAR] - 1 - EASE]
        for frame in range(last - EASE, last + 1):
            t = (frame - last + EASE) / EASE
            t = t * t * t * (10 + t * (-15 + 6 * t))
            here, there = at(own[1], frame), at(idle[1], (frame - last) % (lengths[0] - 1))
            keys.append(CONVERTER.IRKeyframe(frame=float(frame), value=here + (there - here) * t, interpolation=CONVERTER.Interpolation.LINEAR))
        own[1][:] = keys
        return motions, materials, lengths, times
    CONVERTER._sample_animations = sampled


def install(model_id, cartridge):
    how = SETTINGS[model_id]
    battle_set()
    pictures(how)
    load, finish, material = trinity.load, run_trinity.see_through, switch2pkx._material

    def loaded(*args, **kwargs):
        model = load(*args, **kwargs)
        if 'raised' in how:
            raise_by(model, how['raised'])
        return model

    def see_through(model, fs, folder, layout=None):
        done = finish(model, fs, folder, layout)
        opaque(model)
        if 'glow' in how:
            glowing(model, how['glow'], lambda name: fs.read(folder + (layout['mdl'] if layout else '') + name))
        shell.solid(model, how['shell'], how.get('glow'), how.get('windows'))
        return done

    def unlit(source, *args):
        out = material(source, *args)
        if source and source.get('unlit'):
            out.lighting = switch2pkx.LightingModel.UNLIT
        return out
    trinity.load, run_trinity.see_through, switch2pkx._material = loaded, see_through, unlit
    roar(cartridge, how)
    if 'raised' in how:
        landing()
