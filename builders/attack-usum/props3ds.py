"""Whole skins, the meshes' own colours and the 3DS's light for Ultra Sun's models in a bank of scenes.

megafx.py hangs each triangle on one bone, takes a mesh without colours for white and knows no light. For every model that needs it:
  skin     The 3DS hangs a vertex on up to four bones; where the corners of a triangle hang differently the mesh tore. Such a mesh becomes one
           batch in its rest pose with 16 bytes a vertex behind it: s16 normal x y z (1/32767), 2 free, 4 bones, their shares (sum 255). Word 12
           of the batch is the offset of these.
  light    The three tables of the model stay with the material: head +F0 their offset (3 x 256 bytes), +F4 the plan, +F5 to +F7 the angle that
           red, green and blue are read with; the player looks them up at every vertex in every picture (pica_light.py has the plans). The
           material's stages are made anew with the vertex colour in the light's place.
  colour   A mesh without colours at its vertices has one for all of them in its command list (black for hands and feet).
Blend, depth, layer, pictures, motion and everything else of a row stay as they are. A part whose model is not found is left as it is and named."""
from pathlib import Path
import struct

import numpy as np

import gfmotion
import megafx
import pica
import pica_light
import sesd
from usum_scripts import named
from zbank import pad, parts, replaced, rows, u16, with_parts

VERTEX, MATERIAL, BATCH = 40, 0x100, 16


class Rules:
    """how a bank's models are treated; another bank may have more kinds of materials and other lists of its models"""
    first = 20000                      # rows below this number stay as they are
    plans = {None: 0, 'hand': 1, 'glove': 2, 'ice': 3, 'toon': 4, 'whole': 5}      # as the player numbers them
    loose = ('whole',)                 # plans whose stages are not the converter's: its warnings do not matter

    def parts(self, cartridge, row, script):
        """[dict(name, model, frames, bones)] of all models that a row's parts can come from: those its script names"""
        return [described(cartridge, *key) for key in named(sesd.parse(cartridge.script(script))[1])]

    def plan(self, model, material, regs, gf):
        return pica_light.plan(regs)

    def registers(self, regs, how, material, made):
        """-> registers with the vertex colour where the light stood, whether the converter reads them in its 'toon' way
        made: what is known of the material so far"""
        return pica_light.registers(regs, how)

    def pictures(self, regs, how):
        return pica.split(regs)[0]

    def stages(self, regs, constant_of, toon):
        return pica.stages_plain(regs, constant_of, True, toon)

    def finish(self, model, materials, meshes):
        """a last change to what was read of a model"""


def described(cartridge, model, motion):
    data = cartridge.effect(model)
    name = megafx.model_pack(data)[0][0][0]
    frames = gfmotion.read_gfmotion(cartridge.effect(motion))['frames'] if motion else 0
    return dict(name=name, model=model, frames=2 * frames + 1, bones=len(cartridge.model(model)['skeleton']) or 1)


def plain(colour):
    return bytes(max(0, min(255, int(round(c * 255)))) for c in colour)


class Source:
    """a model of the cartridge: its materials with their light, its meshes with weights, normals and own colours"""

    def __init__(self, cartridge, number, rules):
        data, gf = cartridge.effect(number), cartridge.model(number)
        sections = megafx.model_pack(data)
        body = data[sections[0][0][1]:]
        ends = sorted([o for s in sections for _, o in s] + [len(data)])
        shaders = {name: megafx.shader_regs(data[o:ends[ends.index(o) + 1]]) for name, o in sections[4]}
        angles, tables = pica_light.angles(body), pica_light.tables(body)
        self.bones = len(gf['skeleton']) or 1
        self.materials = [self.material(number, m, shaders.get(m['fsh']) or {}, gf, angles, tables, rules) for m in gf['materials']]
        numbers, self.meshes = {}, []
        for i, m in enumerate(gf['materials']):
            numbers.setdefault(m['name'], i)
        for piece in (piece for mesh in gf['meshes'] for piece in mesh['submeshes']):
            if piece['name'] not in numbers or not piece['triangles']:
                continue
            if piece.get('has_color') and piece['colors']:
                colours, kind = [tuple(c) for c in piece['colors']], 'array'
            else:
                colours, kind = [piece['fixed'] or (1.,) * 4] * len(piece['positions']), 'fixed' if piece['fixed'] else 'none'
            self.meshes.append(dict(mat=numbers[piece['name']], sm=piece, colours=colours, kind=kind, joints=self.bones))
        rules.finish(number, self.materials, self.meshes)

    def material(self, number, m, regs, gf, angles, tables, rules):
        how = rules.plan(number, m, regs, gf)
        made = dict(name=m['name'], how=how, layer=m['render_layer'])
        if not how:
            return made
        new, toon = rules.registers(regs, how, m, made)
        tev, buffer = rules.stages(rules.pictures(new, how), list(m['constant_of']), toon)
        # (toon: the alpha of stage 1 is a mix of red and green by a constant's alpha; where that is nothing it is red alone)
        mixes = how != 'toon' or m['constants'][m['constant_of'][1]][3] != 0
        left = [w for w in tev.warnings if mixes or w != 'lit2.g read from the vertex alpha']
        if left and how not in rules.loose:
            raise ValueError('%s: %s' % (m['name'], '; '.join(left)))
        if how == 'whole':
            tev.konst, tev.stages, buffer = [0, 1, 4], [], ('static', 0)
            tev.stage(255, 'rgba', 12, 0, (15, 15, 15, 10, 0, 0, 0, 0), (7, 7, 7, 6, 0, 0, 0, 0))
        if how in ('toon', 'whole'):
            # (the converter takes the mesh's own colour for white here)
            made['own'] = any(a == 0 for s in range(6) for a, _, _ in pica.reads(regs, s, 0))
        if m['name'] not in angles or set(angles[m['name']]) - set(pica_light.ANGLES):
            raise ValueError('%s: the light is read with an angle not known' % m['name'])
        made.update(tev=tev, buf=buffer, angles=list(angles[m['name']]), luts=tables)
        return made


def runs(mesh):
    """the triangles as megafx.py wrote them: [(bone, triangles)] by the strongest bone of the first corner"""
    found = {}
    for triangle in mesh['sm']['triangles']:
        weights = mesh['sm']['weights'][triangle[0]]
        found.setdefault(max(weights, key=lambda w: w[1])[0] if weights else 0, []).append(triangle)
    return sorted(found.items())


def mixed(mesh):
    """whether a corner hangs on more than one bone, or the corners of a triangle not all on the same"""
    weights = mesh['sm']['weights']
    hangs = [tuple(sorted((bone, round(x, 4)) for bone, x in w if x > 0)) for w in weights]
    return any(len(hangs[t[0]]) > 1 or len({hangs[v] for v in t}) > 1 for t in mesh['sm']['triangles']) if weights else False


def corner(mesh, v):
    piece = mesh['sm']
    first = piece['uv0'][v]
    places = (*first, *(piece['uv1'][v] if piece.get('uv1') else first), *(piece['uv2'][v] if piece.get('uv2') else first))
    return struct.pack('>3f', *(x * megafx.UNIT for x in piece['positions'][v])) + plain(mesh['colours'][v]) + struct.pack('>6f', *places)


def skin(mesh, v):
    piece = mesh['sm']
    normal = np.asarray(piece['normals'][v][:3] if piece.get('normals') else (0., 1., 0.), float)
    normal = normal / max(1e-6, np.linalg.norm(normal))
    weights = sorted(((x, bone) for bone, x in (piece['weights'][v] if piece['weights'] else []) if x > 0), reverse=True)[:4] or [(1., 0)]
    whole = sum(x for x, _ in weights)
    shares = [int(round(255 * x / whole)) for x, _ in weights]
    shares[0] += 255 - sum(shares)
    bones = [bone if bone < mesh['joints'] else 0 for _, bone in weights]
    return struct.pack('>4h4B4B', *(int(round(32767 * x)) for x in normal), 0, *(bones + [0] * 4)[:4], *(shares + [0] * 4)[:4])


def treated(part, source, plans):
    """a part with all this, or None where it needs none of it or has it already. ValueError: it was not made from this model"""
    _, bones, materials, count = struct.unpack_from('>4H', part, 0x20)
    first, table = struct.unpack_from('>2I', part, 0x34)
    batches = [struct.unpack_from('>HHIII', part, table + BATCH * i) for i in range(count)]
    if any(skins or bone > 0x3FFF for _, bone, _, _, skins in batches):      # (facing.py's marks come after this)
        return None
    if (bones, materials) != (source.bones, len(source.materials)):
        raise ValueError('it has other bones or materials')
    # the batches as they were written: mesh after mesh, bone after bone, then by their layers
    made = [(k, bone, triangles) for k, mesh in enumerate(source.meshes) for bone, triangles in runs(mesh)]
    made.sort(key=lambda m: source.materials[source.meshes[m[0]]['mat']]['layer'])
    if len(made) != count:
        raise ValueError('it has other batches')
    colours = {}
    for (k, bone, triangles), (material, own_bone, corners, offset, _) in zip(made, batches):
        mesh = source.meshes[k]
        if (material, own_bone, corners) != (mesh['mat'], bone if bone < mesh['joints'] else 0, 3 * len(triangles)):
            raise ValueError('it has other batches')
        order = [v for t in triangles for v in t]
        for j in range(0, corners, max(1, corners // 40)):
            o, want = offset + VERTEX * j, corner(mesh, order[j])
            if part[o:o + 12] != want[:12] or part[o + 16:o + VERTEX] != want[16:]:
                raise ValueError('it has other corners')
        colours.setdefault(k, []).append((b''.join(part[offset + VERTEX * j + 12:offset + VERTEX * j + 16] for j in range(corners)),
                                          b''.join(plain(mesh['colours'][v]) for v in order)))
    todo = {}
    for k, mesh in enumerate(source.meshes):
        if source.materials[mesh['mat']]['how'] or mixed(mesh):
            todo[k] = 'skin'
        elif mesh['kind'] == 'fixed' and any(have != want for have, want in colours[k]):
            todo[k] = 'colour'
    if not todo:
        return None
    out = bytearray(part[:table])
    for i, material in enumerate(source.materials):
        if material['how']:
            head = memoryview(out)[first + MATERIAL * i:first + MATERIAL * (i + 1)]
            put_stages(head, material['tev'], material['buf'])
            head.release()
    new, done = [], set()
    for (k, _, triangles), (material, bone, corners, offset, _) in zip(made, batches):
        mesh = source.meshes[k]
        if todo.get(k) == 'skin':
            if k not in done:
                done.add(k)
                order = [v for t in mesh['sm']['triangles'] for v in t]
                new.append((material, 0, b''.join(corner(mesh, v) for v in order), b''.join(skin(mesh, v) for v in order)))
        elif k in todo:
            new.append((material, bone, b''.join(corner(mesh, v) for t in triangles for v in t), b''))
        else:
            new.append((material, bone, part[offset:offset + VERTEX * corners], b''))
    table = len(pad(out))
    out += bytes(BATCH * len(new))
    for i, (material, bone, vertices, skins) in enumerate(new):
        if len(vertices) >= VERTEX << 16:
            raise ValueError('a mesh with too many corners')
        offset = len(pad(out))
        out += vertices
        skin_offset = len(pad(out)) if skins else 0
        out += skins
        struct.pack_into('>HHIII', out, table + BATCH * i, material, bone, len(vertices) // VERTEX, offset, skin_offset)
    for i, material in enumerate(source.materials):
        if material['how']:
            struct.pack_into('>I4B', out, first + MATERIAL * i + 0xF0, len(pad(out)), plans[material['how']], *material['angles'])
            out += material['luts']
    struct.pack_into('>H', out, 0x26, len(new))
    struct.pack_into('>I', out, 0x38, table)
    return bytes(pad(out))


def put_stages(head, tev, buffer):
    """other stages into a material's head (megafx.write_material says how it is laid out)"""
    if any(head[0xF0:]) or len(tev.stages) > 12 or len(tev.konst) > 4 or any(stage[0] != 255 and stage[0] >= head[9] for stage in tev.stages):
        raise ValueError('a material that its head has no room for')
    kind, value = buffer
    fixed = value if kind == 'static' else 0
    head[8], head[10], head[11], head[12] = len(tev.stages), len(tev.konst), int(kind == 'konst'), value if kind == 'konst' else 0
    head[0x10:0x14] = struct.pack('<I', fixed)
    head[0x14:0x18] = bytes((list(tev.konst) + [0] * 4)[:4])
    head[0x30:0xF0] = bytes(0xC0)
    for j, (picture, swap, colour_constant, alpha_constant, c, a) in enumerate(tev.stages):
        o = 0x30 + 16 * j
        head[o:o + 14] = bytes((picture, megafx.SWIZZLE[swap], colour_constant, alpha_constant, *c[:4], c[4] | c[5] << 1 | c[6] << 3 | c[7] << 5,
                                *a[:4], a[4] | a[5] << 1 | a[6] << 3 | a[7] << 5))


def treat(cartridge, data, rules=None):
    """a bank (bytes) -> the bank with skins, own colours and light, what there is to say about it"""
    rules, sources, new, notes = rules or Rules(), {}, {}, []

    def source(number):
        if number not in sources:
            sources[number] = Source(cartridge, number, rules)
        return sources[number]
    with pica.extended():
        table = [r for r in rows(data) if r[0] >= rules.first]
        for r in table:
            if r[4] in new:
                continue
            block, change = data[r[4]:r[4] + r[5]], {}
            candidates = None
            for i, part in enumerate(parts(block)):
                candidates = candidates if candidates is not None else rules.parts(cartridge, r[0], r[1])
                name = part[:32].split(b'\0')[0].decode()
                made, why = None, 'no model of its script fits'
                for q in candidates:
                    if (q['name'][:31], q['frames'], q['bones']) != (name, u16(part, 0x20), u16(part, 0x22)):
                        continue
                    try:
                        made, why = treated(part, source(q['model']), rules.plans), None
                        break
                    except ValueError as error:
                        why = str(error)
                if why:
                    notes.append('row %d, %s: left as it is, %s' % (r[0], name, why))
                elif made:
                    change[i] = made
            if change:
                new[r[4]] = with_parts(block, change)
    notes.append('skins and light: %d of %d rows' % (sum(r[4] in new for r in table), len(table)))
    return replaced(data, new), notes


def apply(cartridge, source, out, rules=None):
    """the same from file to file"""
    data, notes = treat(cartridge, Path(source).read_bytes(), rules)
    print('\n'.join(notes))
    Path(out).write_bytes(data)
