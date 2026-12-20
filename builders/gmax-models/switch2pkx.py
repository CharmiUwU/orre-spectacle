"""A Switch Pokémon (any reader's plain model: sword.py, trinity.py) as a Colosseum/XD .pkx, through 3ds2pkx's back half:
its skeleton preparation, animation sampling, portraits and PKX header, and StarsMmd's add-on's compose, serialize and
package phases (GPL-3.0). Materials are flattened to their albedo texture (Col0Tex / BaseColorMap) with its UV
transform and wrap; normal, ambient-occlusion, emission, layer and shader effects are left out.

Battle motions by name (pbr2pkx's way): idle, physical, special, damage, faint, into Colosseum's 17 slots."""
import os, sys, time

import convert as C   # noqa: E402
from convert import (IRScene, IRModel, IRMesh, IRUVLayer, IRBoneWeights, IRMaterial, IRTextureLayer, IRBoneAnimationSet,  # noqa: E402
                     SkinType, WrapMode, LayerBlendMode, LightmapChannel, ColorSource, LightingModel, CoordType,
                     FragmentBlending, OutputBlendEffect, BlendFactor, PKXHeader, AnimMetadataEntry, SubAnim, BODY_MAP_KEYS,
                     StubLogger, refine_bone_flags, compose_scene, serialize, package_output)

UNIT = C.UNIT
WRAPS = {0: WrapMode.REPEAT, 1: WrapMode.CLAMP, 2: WrapMode.MIRROR, 3: WrapMode.CLAMP}
# the 3DS motion indices convert.py's SLOTS pick from, for each kind of motion
KIND_NAME = {0: 'idle', 1: 'idle', 8: 'physical', 9: 'physical', 10: 'physical', 11: 'physical', 12: 'special', 13: 'special',
             14: 'special', 15: 'special', 16: 'damage', 17: 'faint'}
KIND_INDEX = {'idle': [0, 1], 'physical': [8, 9, 10, 11], 'special': [12, 13, 14, 15], 'damage': [16], 'faint': [17]}


def _tex(t):
    """a decoded texture as convert.py's (rows bottom-up)"""
    w, h, px = t['width'], t['height'], t['rgba']
    flipped = b''.join(px[(h - 1 - y) * w * 4:(h - y) * w * 4] for y in range(h))
    return {'name': t['name'] + '.tga', 'width': w, 'height': h, 'rgba_flipped': bytearray(flipped)}


def _material(mat, textures, images, max_size, log):
    """the material's albedo, drawn lit, see-through where its texture is"""
    layers, alpha = [], 'opaque'
    tex = textures.get(mat.get('albedo')) if mat else None
    if tex:
        key = tex['name'].lower()
        if key not in images:
            images[key] = C._make_ir_image(_tex(tex), 0x7000 + len(images), max_size)
        img = images[key]
        alpha = C.ALPHA_KIND.get((img.name, img.image_id), 'opaque')
        ws, wt = mat.get('wrap', (0, 0))
        layers.append(IRTextureLayer(
            image=img, coord_type=CoordType.UV, uv_index=0, rotation=(0.0, 0.0, 0.0), scale=(1.0, 1.0, 1.0),
            translation=(0.0, 0.0, 0.0), wrap_s=WRAPS.get(ws, WrapMode.REPEAT), wrap_t=WRAPS.get(wt, WrapMode.REPEAT),
            repeat_s=1, repeat_t=1, interpolation=None, color_blend=LayerBlendMode.MIX,
            alpha_blend=LayerBlendMode.NONE if alpha == 'opaque' else LayerBlendMode.MULTIPLY, blend_factor=1.0,
            lightmap_channel=LightmapChannel.DIFFUSE, is_bump=False, combiner=None))
    translucent = alpha == 'blend' or bool(mat and mat.get('translucent'))
    cut = None if translucent or alpha != 'cut' else FragmentBlending(
        effect=OutputBlendEffect.OPAQUE, source_factor=BlendFactor.ONE, dest_factor=BlendFactor.ZERO,
        alpha_test_threshold_0=4, alpha_test_threshold_1=7, alpha_test_op=0, depth_compare=3)
    colour = tuple(mat.get('colour', (1.0, 1.0, 1.0))) + (1.0,) if mat else (1.0, 1.0, 1.0, 1.0)
    out = IRMaterial(diffuse_color=colour, ambient_color=(0.5, 0.5, 0.5, 1.0), specular_color=(1.0, 1.0, 1.0, 1.0),
                     alpha=float(mat.get('alpha', 1.0)) if mat else 1.0, shininess=50.0, color_source=ColorSource.MATERIAL,
                     alpha_source=ColorSource.MATERIAL, lighting=LightingModel.LIT, enable_specular=False,
                     is_translucent=translucent, texture_layers=layers, fragment_blending=cut)
    out.no_depth_update = bool(mat and mat.get('no_depth') and translucent)   # (glass: the lit eyes behind it show through)
    return out


def _motions(model):
    """parsed motions at convert.py's 3DS indices, and the 17 slots' choices (convert._select_battle_motions's way)"""
    parsed = {}
    for kind, indices in KIND_INDEX.items():
        for i, (_name, mot) in zip(indices, model['motions'].get(kind, [])):
            parsed[i] = mot
    if not parsed:
        parsed = {0: {'frames': 1, 'loop': True, 'bones': {}, 'visibility': {}}}

    def pick(cands):
        for c in cands:
            if c in parsed:
                return c
        return next(iter(parsed))
    slot_actions, used = [], []
    for kind, lists in C.SLOTS:
        chosen = [pick(c) for c in lists] if lists else None
        slot_actions.append((kind, chosen))
        for i in chosen or []:
            if i not in used:
                used.append(i)
    return parsed, slot_actions, used


def one_root(skeleton):
    """the skeleton with one root: a GameCube model's joints are one tree (an envelope on a joint outside it is never
    found: OSPanic pobj.c:709), where Sword's has its skin roots (pm0978_00_00_BodyASkin...) beside its own"""
    root = skeleton[0]['name']
    return [dict(b, parent=b['parent'] or (root if i else '')) for i, b in enumerate(skeleton)]


def build(model, name, textures, max_texture=256, log=print, portraits=None, reuse=None):
    """(pkx bytes, made): made is reused for the shiny (its textures differ, nothing else)"""
    if any(not b['parent'] for b in model['skeleton'][1:]):
        model = dict(model, skeleton=one_root(model['skeleton']))
    if reuse:
        order, orig_to_pos, unique_names, bone_fields = reuse['skel']
        bone_fields = C._clone_bone_fields(bone_fields)
        parsed, slot_actions, used = reuse['motions']
        sampled, lengths, timelines = C._clone_sampled(reuse['sampled']), reuse['lengths'], reuse['timelines']
    else:
        order, orig_to_pos, unique_names, bone_fields = C._prepare_skeleton(model['skeleton'])
        parsed, slot_actions, used = _motions(model)
    geometry = []
    for mi, mesh in enumerate(model['meshes']):
        mat = model['materials'].get(mesh['material']) or {}
        if mat.get('skip') or mesh.get('skip') or not mesh['triangles']:   # (mesh skip: a prop the games keep hidden, trinity.hidden_shapes)
            continue
        n = len(mesh['positions'])
        su, sv, tu, tv = mat.get('uv_transform', (1.0, 1.0, 0.0, 0.0))
        faces, normals, uvs = [], [], []
        for a, b, c in mesh['triangles']:
            if a == b or b == c or a == c or max(a, b, c) >= n:
                continue
            # (the Switch's triangles turn the same way as the 3DS's: counter-clockwise in front)
            faces.append([a, b, c])
            for vi in (a, b, c):
                nr = mesh['normals'][vi] if vi < len(mesh['normals']) else (0.0, 1.0, 0.0)
                normals.append((float(nr[0]), float(nr[1]), float(nr[2])))
                u, v = mesh['uv0'][vi] if vi < len(mesh['uv0']) else (0.0, 0.0)
                # (the Switch's v runs down from the top; IR's, as OpenGL's, up from the bottom)
                uvs.append((u * su + tu, 1.0 - (v * sv + tv)))
        if not faces:
            continue
        assignments, rigid = [], set()
        for vi in range(n):
            mapped = [(orig_to_pos[b], w) for b, w in mesh['weights'][vi] if b in orig_to_pos and w > 0]
            lw = C.limit_weights(mapped, unique_names)
            assignments.append((vi, lw))
            rigid.add(lw[0][0] if len(lw) == 1 and lw[0][1] >= 0.999 else None)
        if len(rigid) == 1 and None not in rigid:
            only = next(iter(rigid))
            weights, parent = IRBoneWeights(type=SkinType.RIGID, bone_name=only), unique_names.index(only)
        else:
            weights, parent = IRBoneWeights(type=SkinType.WEIGHTED, assignments=assignments), 0
        mid = '%s_%d' % (mesh['name'], mi)
        geometry.append((mesh['name'], mesh['material'], dict(
            name=mid, id=mid, vertices=[(x * UNIT, y * UNIT, z * UNIT) for x, y, z in mesh['positions']], faces=faces,
            uv_layers=[IRUVLayer(name='UVMap', uvs=uvs)], color_layers=[], normals=normals, bone_weights=weights,
            parent_bone_index=parent, cull_back=mat.get('cull', True), cull_front=False)))
    # (see-through parts last, as convert.py draws them)
    geometry.sort(key=lambda g: (bool((model['materials'].get(g[1]) or {}).get('translucent')),
                                 bool((model['materials'].get(g[1]) or {}).get('last'))))   # (lit eyes after the glass)
    if not reuse:
        sampled, _mat_tracks, lengths, timelines = C._sample_animations(
            model['skeleton'], order, bone_fields, unique_names, parsed, used, geometry, set(),
            hit_motion=C.HIT_MOTION if C.HIT_MOTION in used else None)
    bones = [C.IRBone(**bf) for bf in bone_fields]
    images, meshes = {}, []
    for mn, mat_name, fields in geometry:
        meshes.append(IRMesh(material=_material(model['materials'].get(mat_name), textures, images, max_texture, log), **fields))
    if portraits is not None:
        try:
            portraits['body'], portraits['face'] = C._portraits({'skeleton': model['skeleton']}, order, meshes, geometry,
                                                                bone_fields, parsed, slot_actions, set())
        except Exception as error:
            log('  portraits: %r' % error)
    for k, m in enumerate(meshes):
        bones[m.parent_bone_index].mesh_indices.append(k)
    refine_bone_flags(bones, meshes, logger=StubLogger())
    C._xlu_flags(bones, meshes)
    for m in meshes:
        C._undeform_normals(m, bones)
    sets = []
    for idx in used:
        sets.append(IRBoneAnimationSet(name='%s_m%02d' % (name, idx), tracks=sampled.get(idx, []), loop=idx in C.IDLE_SLOTS,
                                       material_tracks=[]))
    ir_model = IRModel(name=name, bones=bones, meshes=meshes, bone_animations=sets)
    scene = IRScene(models=[ir_model], lights=[], cameras=[], fogs=[])
    names = [b.name for b in bones]
    lower = [n.lower() for n in names]
    body = []
    for key in BODY_MAP_KEYS:
        chosen = None
        for cand in C.BODY_MAP_PRIORITY[key]:
            if cand in lower:
                chosen = lower.index(cand); break
        body.append(chosen if chosen is not None else (lower.index('origin') if 'origin' in lower else 0))
    header = PKXHeader(is_xd=False)
    header.anim_section_count = len(C.SLOTS)
    header.particle_orientation = -1
    header.head_bone_index = body[BODY_MAP_KEYS.index('mouth')]
    header.colo_part_anim_refs = [-1, -1, -1]
    header.colo_unknown_10 = 5
    header.colo_unknown_14 = -1
    header.type_id = 12
    entries = []
    for slot, (kind, chosen) in enumerate(slot_actions):
        if chosen:
            subs = [SubAnim(motion_type=0, anim_index=used.index(i)) for i in chosen]
            d = [(lengths[i] - 1) / C.FPS for i in chosen]
            hit, end = [x * 0.45 for x in d], list(d)
            if slot in (C.FAINT_SLOT, C.DAMAGE_FAINT_SLOT):
                hit[-1], end[-1] = max(hit[-1], C.FAINT_HIT), max(d[-1], C.FAINT_END)
            timing = {2: (d[0], 0.0, 0.0, 0.0), 4: (hit[0] * 0.5, hit[0], d[0], 0.0), 3: (hit[0], end[0], 0.0, 0.0),
                      5: (hit[0], end[0], hit[-1], end[-1])}[kind]
        else:
            subs, timing = [SubAnim(motion_type=1, anim_index=0)], (0.0, 0.0, 0.0, 0.0)
        entries.append(AnimMetadataEntry(anim_type=kind, sub_anim_count=len(subs), damage_flags=0, timing=timing,
                                         body_map_bones=list(body), sub_anims=subs, terminator=1))
    header.anim_entries = entries
    made = {'skel': (order, orig_to_pos, unique_names, C._clone_bone_fields(bone_fields)), 'motions': (parsed, slot_actions, used),
            'sampled': C._clone_sampled(sampled), 'lengths': lengths, 'timelines': timelines}
    log_ = StubLogger()
    C.boundbox.given = (ir_model, reuse['box']) if reuse and reuse.get('box') else None
    roots, sections = compose_scene(scene, {}, log_)
    made['box'] = C.boundbox.last[1] if C.boundbox.last and C.boundbox.last[0] is ir_model else None
    C.boundbox.given = C.boundbox.last = None
    dat = serialize(roots, sections, log_)
    pkx = package_output(dat, name + '.pkx', {}, log_, shiny_params=None, pkx_header=header)
    made['info'] = {'bones': len(bones), 'meshes': len(meshes), 'triangles': sum(len(m.faces) for m in meshes),
                    'points': sum(len(m.vertices) for m in meshes), 'textures': len(images), 'bytes': len(pkx),
                    'slots': [(kind, None if not chosen else [KIND_NAME.get(i, i) for i in chosen]) for kind, chosen in slot_actions]}
    log('  %d bones, %d meshes (%d triangles, %d points), %d animations (%s), %d textures: %d bytes' % (
        len(bones), len(meshes), sum(len(m.faces) for m in meshes), sum(len(m.vertices) for m in meshes), len(sets),
        ', '.join('%d:%d' % (i, lengths[i]) for i in used), len(images), len(pkx)))
    return pkx, made


def convert_pair(model, shiny_textures, name, out_dir, max_texture=256, log=print):
    """model.pkx, model-shiny.pkx, body/face PNGs (normal and shiny) into out_dir; seconds taken"""
    import portrait
    t0 = time.time()
    os.makedirs(out_dir, exist_ok=True)
    pics = {}
    pkx, made = build(model, name, model['texture_data'], max_texture, log, portraits=pics)
    open(os.path.join(out_dir, 'model.pkx'), 'wb').write(pkx)
    shiny_pics = {}
    pkx2, made2 = build(model, name + '_rare', shiny_textures, max_texture, log, portraits=shiny_pics, reuse=made)
    open(os.path.join(out_dir, 'model-shiny.pkx'), 'wb').write(pkx2)
    for pics_, suffix in ((pics, ''), (shiny_pics, '-shiny')):
        for k in ('body', 'face'):
            if pics_.get(k):
                open(os.path.join(out_dir, '%s%s.png' % (k, suffix)), 'wb').write(pics_[k])
    info = dict(made['info'], shiny_bytes=made2['info']['bytes'], portraits=bool(pics.get('body')))
    return time.time() - t0, info
