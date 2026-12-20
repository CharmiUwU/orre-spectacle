"""Battle Revolution's colosseums (bf_00 .. bf_10) as the stadium job's neutral, static stage (the form stage_read.py
documents), read from the owner's own disc files (see pbr_unpack.py).

read_pbr('bf_04') returns {'name', 'source', 'meshes', 'materials', 'textures', ...} with every mesh in world space, Y up,
in PBR's own unit (a decimetre, as XD's: UNIT = 0.1 m), texture coordinates v-down as glTF's (GX's own way round:
nothing is turned over), RGBA8 top-down pictures at the source's own size (level 0 of each picture's mip chain).

A stage is ONE .sdr model file (the same format as PBR's Pokemon, read with the port's own tools/pbr2pkx/sdr.py for the
pieces it already knows) that holds many "skeletons": a camera, three or four lights, a fog, a collision node, an `ef`
tree of particle emitters, and the scenery groups. What this reader adds to sdr.py for stages:
  * vertex colours: mesh +0x10 is an RGBA8 array (attribute 0x0B, CLR0, indexed like the others); mesh +0x04 is a u16
    count of them and +0x06 the u16 number of UV sets (sdr.py reads the two as one u32 and gets by)
  * the part's own render state (part +0x00 == 0, state at +0x04), 28 bytes, read here as:
      +0 blend on, +1 source factor, +2 destination factor (GX's: 4 SRCALPHA, 5 INVSRCALPHA, 1 ONE, 2 SRCCLR),
      +6 depth compare on, +7 depth write on, +8 depth function, +9 alpha test on, +10 its comparison (4 GREATER,
      7 ALWAYS), +11 its reference (0x0A = 10 of 255 everywhere), +15 cull (2 back faces, 0 none)
    part +0x00 == 1 is PBR's default state (opaque, back faces culled), 2 its default blended one
  * mesh flags (+0x00 u16): 0x40 a card turned to the camera, 0x80 a card turned about its upright axis, 0x400 and
    0x20 not understood (recorded in stage.json, drawn as ordinary meshes)
  * node kinds: 0 a transform group, 2 a joint, 3 a mesh node, 4 the camera, 5 a light, 6 collision, 7 a particle
    emitter; every node's local matrix is made as convert.py's node_local makes it (Maya pivots, precomputed)
  * a texture's header +0x05 is its number of mip levels (1 to 6); +0x10/+0x14 wrap (0 clamp, 1 repeat, 2 mirror)

  * SKINNED MESHES (pbr-courtyard, 12-12): a mesh with weights (+0x0C) has its vertices stored in the space its joints were
    bound in (the skeleton's root space: world space for a stage), NOT in the mesh node's space. Each vertex is put at
    sum(weight x joint's world matrix at rest x joint's inverse bind matrix (joint +0x44, 3 x 4)) x stored position, as the
    port's Pokemon converter does with the same records; the mesh node's own matrix is not used. A joint whose parent joint
    is scaled sits by that scale but does not take it (Maya's segment scale compensate: node flags 0x08 and joint flags
    +0x30 & 8), as convert.py's compensates_scale. `skin=` / env PBR_SKIN: 'rest' (default, as above), 'bind' (the stored
    positions as they are: the shape the mesh was bound in), 'node' (the old way: stored positions x mesh node's matrix).
    A dict {mesh name part: mode} (env: PBR_SKIN=rest,Line=bind) chooses per mesh. stage['skin_report'] says what was done.

What it does NOT do (each is listed per stage in stage.json under 'not_handled'): see HOWTO-PBR.md.
"""
import glob, math, os, struct, sys


SRC = os.environ['ROM_PBR']

import sdr as sdrlib   # noqa: E402  (the port's own PBR model reader, read-only)
import mat4            # noqa: E402

UNIT = 0.1   # metres per PBR unit
NAMES = {'bf_00': 'gateway', 'bf_01': 'main-street', 'bf_02': 'waterfall', 'bf_03': 'neon', 'bf_04': 'crystal', 'bf_05': 'sunny-park',
         'bf_06': 'magma', 'bf_07': 'courtyard', 'bf_08': 'sunset', 'bf_09': 'stargazer', 'bf_10': 'lagoon'}
GX_FMT = {0x00: 'C4', 0x01: 'C8', 0x30: 'C14X2', 0x40: 'I4', 0x41: 'IA4', 0x42: 'I8', 0x43: 'IA8', 0x44: 'RGB565', 0x45: 'RGBA8',
          0x90: 'RGB5A3', 0xB0: 'CMPR'}
GX_ID = {'I4': 0, 'I8': 1, 'IA4': 2, 'IA8': 3, 'RGB565': 4, 'RGB5A3': 5, 'RGBA8': 6, 'C4': 8, 'C8': 9, 'C14X2': 10, 'CMPR': 14}
WRAP = {0: 'clamp', 1: 'repeat', 2: 'mirror'}
A_POS, A_NRM, A_CLR0, A_TEX0, A_NBT = 0x09, 0x0A, 0x0B, 0x0D, 0x19


# ---- GX pictures -> RGBA8, top-down (level 0 only) ----
def _565(c):
    r, g, b = (c >> 11) & 31, (c >> 5) & 63, c & 31
    return ((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2))


def _5a3(c):
    if c & 0x8000:
        r, g, b = (c >> 10) & 31, (c >> 5) & 31, c & 31
        return ((r << 3) | (r >> 2), (g << 3) | (g >> 2), (b << 3) | (b >> 2), 255)
    a, r, g, b = (c >> 12) & 7, (c >> 8) & 15, (c >> 4) & 15, c & 15
    return (r * 17, g * 17, b * 17, (a << 5) | (a << 2) | (a >> 1))


def decode(fmt, w, h, d, palette=None, palette_format=None):
    """one GX picture (its first level) as RGBA8 bytes, rows top-down"""
    out = bytearray(w * h * 4)
    o = 0

    def put(x, y, px):
        if x < w and y < h:
            i = (y * w + x) * 4
            out[i:i + 4] = bytes(px)
    if fmt == 'CMPR':
        for by in range(0, h, 8):
            for bx in range(0, w, 8):
                for sy in (0, 4):
                    for sx in (0, 4):
                        c0, c1, bits = struct.unpack_from('>HHI', d, o)
                        o += 8
                        p0, p1 = _565(c0), _565(c1)
                        if c0 > c1:
                            pal = (p0 + (255,), p1 + (255,), tuple((2 * a + b) // 3 for a, b in zip(p0, p1)) + (255,),
                                   tuple((a + 2 * b) // 3 for a, b in zip(p0, p1)) + (255,))
                        else:
                            mid = tuple((a + b) // 2 for a, b in zip(p0, p1))
                            pal = (p0 + (255,), p1 + (255,), mid + (255,), mid + (0,))
                        pb = [bytes(p) for p in pal]
                        for ty in range(4):
                            y = by + sy + ty
                            if y >= h:
                                continue
                            row = (bits >> (24 - 8 * ty)) & 0xFF
                            x = bx + sx
                            if x + 4 <= w:
                                i = (y * w + x) * 4
                                out[i:i + 16] = pb[(row >> 6) & 3] + pb[(row >> 4) & 3] + pb[(row >> 2) & 3] + pb[row & 3]
                            else:
                                for tx in range(4):
                                    put(x + tx, y, pal[(row >> (6 - 2 * tx)) & 3])
        return bytes(out)
    if fmt == 'RGBA8':
        for by in range(0, h, 4):
            for bx in range(0, w, 4):
                ar = d[o:o + 32]
                gb = d[o + 32:o + 64]
                o += 64
                for k in range(16):
                    put(bx + k % 4, by + k // 4, (ar[2 * k + 1], gb[2 * k], gb[2 * k + 1], ar[2 * k]))
        return bytes(out)
    tile = {'I4': (8, 8), 'I8': (8, 4), 'IA4': (8, 4), 'IA8': (4, 4), 'RGB565': (4, 4), 'RGB5A3': (4, 4), 'C4': (8, 8), 'C8': (8, 4),
            'C14X2': (4, 4)}.get(fmt)
    if tile is None:
        raise ValueError('picture format %r is not read' % fmt)
    pal = None
    if fmt in ('C4', 'C8', 'C14X2'):
        n = len(palette or b'') // 2
        vals = struct.unpack_from('>%dH' % n, palette or b'')
        if palette_format == 0:      # IA8
            pal = [(v & 0xFF, v & 0xFF, v & 0xFF, v >> 8) for v in vals]
        elif palette_format == 1:    # RGB565
            pal = [_565(v) + (255,) for v in vals]
        else:                        # RGB5A3
            pal = [_5a3(v) for v in vals]
    tw, th = tile
    nib = False
    for by in range(0, h, th):
        for bx in range(0, w, tw):
            for ty in range(th):
                for tx in range(tw):
                    if fmt in ('I4', 'C4'):
                        v = (d[o] >> 4) if not nib else (d[o] & 15)
                        if nib:
                            o += 1
                        nib = not nib
                        px = (v * 17,) * 4 if fmt == 'I4' else pal[v] if v < len(pal) else (0, 0, 0, 0)
                    elif fmt == 'I8':
                        px = (d[o],) * 4
                        o += 1
                    elif fmt == 'C8':
                        px = pal[d[o]] if d[o] < len(pal) else (0, 0, 0, 0)
                        o += 1
                    elif fmt == 'IA4':
                        i = (d[o] & 15) * 17
                        px = (i, i, i, (d[o] >> 4) * 17)
                        o += 1
                    elif fmt == 'IA8':
                        px = (d[o + 1], d[o + 1], d[o + 1], d[o])
                        o += 2
                    elif fmt == 'RGB565':
                        px = _565(struct.unpack_from('>H', d, o)[0]) + (255,)
                        o += 2
                    elif fmt == 'RGB5A3':
                        px = _5a3(struct.unpack_from('>H', d, o)[0])
                        o += 2
                    else:   # C14X2
                        v = struct.unpack_from('>H', d, o)[0] & 0x3FFF
                        px = pal[v] if v < len(pal) else (0, 0, 0, 0)
                        o += 2
                    put(bx + tx, by + ty, px)
    return bytes(out)


def level0_bytes(fmt, w, h):
    bw, bh, bpp = {'CMPR': (8, 8, 4), 'RGBA8': (4, 4, 32), 'I4': (8, 8, 4), 'I8': (8, 4, 8), 'IA4': (8, 4, 8), 'IA8': (4, 4, 16),
                   'RGB565': (4, 4, 16), 'RGB5A3': (4, 4, 16), 'C4': (8, 8, 4), 'C8': (8, 4, 8), 'C14X2': (4, 4, 16)}[fmt]
    return ((w + bw - 1) // bw * bw) * ((h + bh - 1) // bh * bh) * bpp // 8


# ---- nodes ----
def node_local(n, precomputed):
    """as tools/pbr2pkx/convert.py's node_local, at the node's rest values"""
    T, E, S = mat4.translation, mat4.euler, mat4.scaling
    t, r, s = n['t'], n['r'], n['s']
    if n['kind'] == 2:
        p = n.get('parent')
        if p is not None and p['kind'] == 2 and n['flags'] & 8 and n.get('bone_flags', 0) & 8 and any(abs(x - 1.0) > 1e-6 for x in p['s']) \
                and all(abs(x) > 1e-9 for x in p['s']):
            # segment scale compensate: the joint sits where its parent's scale puts it, and does not take that scale
            return mat4.mul(T(t), S([1.0 / x for x in p['s']]), E(n['orient']), E(r), S(s))
        return mat4.mul(T(t), E(n['orient']), E(r), S(s))
    if n['pivots']:
        p = n['pivots']
        sp, st, rp = p[0:3], p[3:6], p[6:9]
        if precomputed:
            t1, t2, t3 = sp, st, rp
        else:
            rt = p[9:12]
            t1 = [-x for x in sp]
            t2 = [a + b - c for a, b, c in zip(sp, st, rp)]
            t3 = [a + b for a, b in zip(rp, rt)]
        return mat4.mul(T(t), T(t3), E(r), T(t2), S(s), T(t1))
    return mat4.mul(T(t), E(r), S(s))


def _walk(r, at, parent, world, out, precomputed, skeleton):
    while at:
        n = {'at': at, 'kind': r.u32(at), 'name': r.string(r.u32(at + 4)), 'index': r.u16(at + 8), 'flags': r.u16(at + 0x0A), 'skeleton': skeleton,
             'parent': parent}
        t, ro, s, pv = r.u32(at + 0x0C), r.u32(at + 0x10), r.u32(at + 0x14), r.u32(at + 0x18)
        n['t'] = r.vec(t) if t else (0.0, 0.0, 0.0)
        n['r'] = r.vec(ro) if ro else (0.0, 0.0, 0.0)
        n['s'] = r.vec(s) if s else (1.0, 1.0, 1.0)
        n['pivots'] = r.vec(pv, 12) if pv else None
        n['orient'] = r.vec(at + 0x34) if n['kind'] == 2 else (0.0, 0.0, 0.0)
        n['bone_flags'] = r.u32(at + 0x30) if n['kind'] == 2 else 0
        n['inverse_bind'] = [list(r.vec(at + 0x44 + row * 16, 4)) for row in range(3)] + [[0.0, 0.0, 0.0, 1.0]] if n['kind'] == 2 else None
        n['animated'] = bool(r.u32(at + 0x20))
        n['world'] = mat4.mul(world, node_local(n, precomputed))
        n['mesh'] = r.u32(at + 0x30) if n['kind'] == 3 else 0
        out.append(n)
        child = r.u32(at + 0x24)
        if child:
            _walk(r, child, n, n['world'], out, precomputed, skeleton)
        at = r.u32(at + 0x28)


def _materials(r, textures_at):
    """address -> material, as sdr.read_sdr reads them, with the texture slots as indices into the texture list"""
    mats = {}
    mat_list, mat_count = r.u32(0x14), r.u16(0x1E)
    rgba = lambda at: tuple(r.u8(at + c) / 255 for c in range(4))
    for i in range(mat_count):
        m = r.u32(mat_list + i * 4)
        slots = [textures_at.get(r.u32(m + 0x18 + 4 * k)) for k in range(4)]
        blocks = [r.u32(m + 0x2C + 4 * k) for k in range(4)]
        texgens = [(r.u8(g), r.u8(g + 1)) if g else None for g in blocks]
        placements = [(r.f32(g + 0x10), r.f32(g + 0x14), r.f32(g + 4), r.f32(g + 8)) if g else (1.0, 1.0, 0.0, 0.0) for g in blocks]
        stages = [(r.u16(t), r.u8(t + 4), r.u8(t + 5), r.d[t:t + 0x10].hex()) for t in (r.u32(m + 0x40 + 4 * k) for k in range(min(r.u8(m + 0x5C), 8))) if t]
        holder = sdrlib.Node()
        if r.u32(m + 0x84):
            sdrlib.read_channels(r, r.u32(m + 0x84), holder)
        anim = sorted({(c['component'], c['axis'], c['channel']) for cs in holder.channels.values() for c in cs})
        mats[m] = {'index': i, 'name': r.string(r.u32(m)), 'konst': [rgba(m + 4 + 4 * k) for k in range(min(r.u8(m + 0x58), 4))], 'slots': slots, 'texgens': texgens, 'placements': placements, 'stages': stages,
                   'flags': r.u8(m + 0x5D), 'ambient': rgba(m + 0x60), 'diffuse': rgba(m + 0x64), 'emission': rgba(m + 0x70),
                   'reflection': None if r.u8(m + 0x76) == 0xFF else r.u8(m + 0x76), 'glow': None if r.u8(m + 0x6E) == 0xFF else (r.u8(m + 0x6E), r.u8(m + 0x6F)),
                   'animation': anim, 'channels': holder.channels}
        # (pbr-magma, read in the game's code, main.dol 801EA44C / 801EC0D4) +0x5E / +0x5F: GX's ambient / material colour SOURCE
        # (0 a register, 1 the vertex colour); +0x04..: up to four constant colours K0..K3 (count +0x58) the TEV stages name;
        # +0x78 / +0x7C: the specular colour and shininess of the second channel (flag 0x04)
        mats[m].update({'sources': (r.u8(m + 0x5E), r.u8(m + 0x5F)), 'konst': [rgba(m + 4 + 4 * k) for k in range(min(r.u8(m + 0x58), 4))],
                        'specular': rgba(m + 0x78), 'shininess': round(r.f32(m + 0x7C), 2)})
    return mats


# ---- pbr-magma: PBR's LIGHTS (the generic gap "lights/ambient applied"); switch: env PBR_LIGHTS=0 = the reader as it was ----
# Read in the game's code (PAL main.dol; channel set-up 801EA44C, GXSetChanCtrl wrapper 8023378C, light nodes 801E6148):
#  * a material whose colour sources are (1, 1) is NOT lit: GX's channel is switched off and the rasterised colour AND alpha
#    are the vertex colour as it is (the material's diffuse, its alpha and the stage's lights are not used). That is 7 of the
#    11 colosseums entirely, and most of the other four.
#  * sources (0, 0) with flag 0x01: colour = diffuse x clamp01(ambient x ambient light + sum over the lights with a diffuse
#    part of light colour x max(0, N.L)), alpha = the diffuse alpha; the mesh's vertex colours are NOT used. No fall-off.
#  * sources (0, 0) without flag 0x01: colour = ambient x ambient light.
#  * a light node (+0x30 flags): bits 0-1 type (0 directional along the node's -Z; 1 point; 2 spot), 0x04 diffuse part,
#    0x08 specular part, 0x10 on. The one with neither part is the ambient light.
# Baked per vertex into the mesh's colours here (exact for a still stage: nothing in it depends on the camera).
# Flag 0x02 adds the emission colour AFTER the layers: baked when the material has no picture, otherwise named in `pbr`.
# Flag 0x04 (specular highlight, second channel) depends on the camera: not baked, named in `pbr`.
LIGHTS_ON = os.environ.get('PBR_LIGHTS', '1') != '0'
# Flag 0x02 WITH a picture (material +0x6E the coordinate block, +0x6F the picture slot): the game adds picture x emission
# colour after everything (801E7FA4): the lit windows, signs and lamps of the night stages (Gateway: 126 materials). It
# cannot be a texture layer of the same material (the layers are multiplied by the channel colour, this is not), so it
# goes out as a MESH OF ITS OWN on the same triangles, `<part>+glow`, material alpha 'add', vertex colour = the emission
# colour: the shared writers draw it added over the part. Switch: env PBR_GLOW=0 leaves it out (and says so).
GLOW_ON = LIGHTS_ON and os.environ.get('PBR_GLOW', '1') != '0'


def stage_lights(light_nodes):
    """(ambient rgb 0..1, [(type, rgb, direction-to-light or position)]) from the stage's light nodes"""
    ambient, diffuse = None, []
    for flags, colour, world in light_nodes:
        if not flags & 0x10:
            continue
        rgb = tuple(c / 255 for c in colour[:3])
        if not flags & 0x0C:
            ambient = ambient or rgb
        elif flags & 0x04 and len(diffuse) < 8:
            kind = flags & 3
            diffuse.append((kind, rgb, mat4.normalized(mat4.apply3(world, (0.0, 0.0, 1.0))) if kind == 0 else tuple(mat4.apply(world, (0.0, 0.0, 0.0)))))
    return ambient or (0.0, 0.0, 0.0), diffuse


def lit_colours(mat, positions, normals, ambient_light, lights):
    """the game's channel colour at each vertex of a register-sourced material (see above)"""
    amb = [mat['ambient'][c] * ambient_light[c] for c in range(3)]
    if not (mat['flags'] & 1 and lights and normals):
        return [(amb[0], amb[1], amb[2], mat['ambient'][3])] * len(positions)
    dif, out = mat['diffuse'], []
    for p, n in zip(positions, normals):
        acc = list(amb)
        for kind, rgb, v in lights:
            if kind == 0:
                l = v
            else:
                l = mat4.normalized((v[0] - p[0], v[1] - p[1], v[2] - p[2]))
            dn = n[0] * l[0] + n[1] * l[1] + n[2] * l[2]
            if dn > 0:
                acc[0] += rgb[0] * dn; acc[1] += rgb[1] * dn; acc[2] += rgb[2] * dn
        out.append((min(1.0, acc[0]) * dif[0], min(1.0, acc[1]) * dif[1], min(1.0, acc[2]) * dif[2], dif[3]))
    return out
def gx_rgba8(rgba, w, h):
    """GX RGBA8 tile bytes of a top-down RGBA picture (4 x 4 tiles: 16 AR pairs, then 16 GB pairs)"""
    out = bytearray()
    for ty in range(0, h, 4):
        for tx in range(0, w, 4):
            ar, gb = bytearray(), bytearray()
            for y in range(ty, ty + 4):
                for x in range(tx, tx + 4):
                    o = (min(y, h - 1) * w + min(x, w - 1)) * 4
                    ar += bytes((rgba[o + 3], rgba[o])); gb += bytes((rgba[o + 1], rgba[o + 2]))
            out += ar + gb
    return bytes(out)


# A TEV stage record is 8 bytes (pbr-crystal, read in PBR's own code, main.dol 801E74B0, the per-stage set-up, and 801EC0D4, the
# constant colours): +0 u8 SOURCE (0 the picture: colour TEXC, factor = the picture's alpha; 1 a constant colour and no
# picture: +4 / +5 pick the constant; 2 the picture with a CONSTANT as the factor: +6 picks it, 0x0C..0x0F = the
# material's constant colours K0..K3 at material +0x04.., count at +0x58), +1 u8 OPERATION, +4 u8 picture slot,
# +5 u8 coordinate block. With prev = the colour the stages before made (the stages run first; the vertex colour /
# light is multiplied in AFTER the last stage, 801E7FA4):
#   0  colour = picture                               (the base)
#   1  prev mixed toward the picture by the factor     lerp(prev, tex, f)          'mix'
#   2  prev x factor                                                               'fade'       (not written)
#   3  prev x (1 - factor)                                                         'fade_out'   (not written)
#   4  prev + picture x factor                                                     'add'
#   5  prev - picture x factor                                                     'subtract'
#   6  prev x picture                                                              'multiply'
#   7  prev x lerp(white, picture, factor)   (two stages: REG2 = lerp(1, tex, f); prev x REG2)   'multiply_mix'
#   10 colour unchanged, ALPHA = the picture's alpha (a cut-out / fade mask)       'alpha'
# The u16 the pathfinder called "kind" is SOURCE << 8 | OPERATION: 0x204 = add x constant, 0x207 = multiply_mix by a constant.
LAYER_MODES = {6: 'multiply', 4: 'add', 7: 'multiply_mix', 1: 'mix', 5: 'subtract'}   # (10 'alpha' is handled where the layers are listed)
LAYER_WORDS = {0: 'base', 1: 'mix', 2: 'fade', 3: 'fade_out', 4: 'add', 5: 'subtract', 6: 'multiply', 7: 'multiply_mix', 10: 'alpha'}
ANIM_WORDS = {20: 'texture scroll', 21: 'texture swap (flip-book)', 22: 'texture scale', 23: 'colour/alpha key (23)', 24: 'colour/alpha key (24)',
              27: 'colour key (27)', 28: 'colour key (28)'}


def _skin_modes(skin):
    """'rest' | 'bind' | 'node', or {'': default, name part: mode}; env PBR_SKIN=rest,Line=bind"""
    if skin is None:
        skin = os.environ.get('PBR_SKIN', 'rest')
    if isinstance(skin, str):
        modes = {'': 'rest'}
        for part in skin.split(','):
            if '=' in part:
                k, v = part.split('=', 1)
                modes[k.strip()] = v.strip()
            elif part.strip():
                modes[''] = part.strip()
        skin = modes
    for v in skin.values():
        if v not in ('rest', 'bind', 'node'):
            raise ValueError('skin mode %r: rest, bind or node' % v)
    return dict(skin)


def _scales(m):
    return [math.sqrt(m[0][j] ** 2 + m[1][j] ** 2 + m[2][j] ** 2) for j in range(3)]


def read_pbr(stage_id, name=None, src=SRC, keep_sky=True, skin=None):
    path = sorted(glob.glob(os.path.join(src, stage_id, '*.sdr')))[0]
    d = open(path, 'rb').read()
    r = sdrlib.Reader(d)
    precomputed = r.u8(0) < 1 or r.u16(2) < 3 or r.u8(4) == 0
    skin_modes = _skin_modes(skin)
    stage = {'name': name or 'pbr-' + NAMES.get(stage_id, stage_id), 'source': 'Pokemon Battle Revolution (PAL, RPBP01) %s.fsys, model %s' % (stage_id, os.path.basename(path)),
             'meshes': [], 'materials': {}, 'textures': {}, 'pieces': [], 'dropped': [], 'unit': UNIT, 'lights': [], 'camera': None, 'fog': [],
             'cards': [], 'animated_nodes': [], 'skinned': [], 'skin_report': [], 'mesh_flags': {}, 'emitters': [], 'not_handled': []}
    # pictures
    tex_list, tex_count = r.u32(0x0C), r.u16(0x1A)
    textures_at, raw = {}, []
    for i in range(tex_count):
        t = r.u32(tex_list + i * 4)
        textures_at[t] = i
        w, h, code, pal_fmt = r.u16(t), r.u16(t + 2), r.u32(t + 8), r.u32(t + 0x0C)
        image, size, pal_at = t + r.u32(t + 0x28), r.u32(t + 0x4C), r.u32(t + 0x48)
        raw.append({'name': 't%03d' % i, 'width': w, 'height': h, 'gs_format': code, 'format': GX_FMT.get(code, hex(code)), 'mips': r.u8(t + 5),
                    'wrap': (WRAP.get(r.u32(t + 0x10), 'repeat'), WRAP.get(r.u32(t + 0x14), 'repeat')), 'offset': image, 'size': size,
                    'palette_at': pal_at, 'palette_format': sdrlib.PALETTES.get(pal_fmt), 'header': d[t:t + 0x50].hex()})
    used = set()
    mats = _materials(r, textures_at)
    # nodes
    nodes = []
    sk_list, sk_count = r.u32(0x08), r.u16(0x18)
    for i in range(sk_count):
        s = r.u32(sk_list + i * 4)
        sk_name = r.string(r.u32(s))
        first = len(nodes)
        _walk(r, r.u32(s + 0x10), None, mat4.eye(), nodes, precomputed, sk_name)
        actions = [r.string(r.u32(a)) for a in (r.u32(s + 0x0C) + j * 0x30 for j in range(r.u16(s + 8)))]
        mine = nodes[first:]
        by_index = {n['index']: n for n in mine}
        for n in mine:
            n['bones'] = by_index   # a mesh's weights name joints by their index in the mesh's own skeleton
        stage['pieces'].append({'skeleton': sk_name, 'nodes': len(mine), 'mesh_nodes': sum(1 for n in mine if n['mesh']), 'actions': actions,
                                'animated_nodes': sum(1 for n in mine if n['animated'])})
    front = [0.0, 0.0]   # winding vote: does (a, b, c) as stored agree with the stored normals?
    built = []
    light_nodes = []   # (pbr-magma) (flags, colour, world matrix) of every light node
    for n in nodes:
        k = n['kind']
        if k == 5:
            at = n['at']
            stage['lights'].append({'name': n['name'], 'flags': hex(r.u32(at + 0x30)), 'colour': [r.u8(at + 0x34 + c) for c in range(4)],
                                    'colour2': [r.u8(at + 0x38 + c) for c in range(4)], 'f': [round(x, 4) for x in r.vec(at + 0x3C, 6)],
                                    'position': [round(x, 3) for x in n['t']], 'rotation': [round(x, 4) for x in n['r']]})
            light_nodes.append((r.u32(at + 0x30), [r.u8(at + 0x34 + c) for c in range(4)], n['world']))
        elif k == 4:
            at = n['at']
            stage['camera'] = {'name': n['name'], 'position': [round(x, 3) for x in n['t']], 'rotation': [round(x, 4) for x in n['r']],
                               'raw': d[at + 0x30:at + 0x48].hex(), 'fov_y_radians': round(r.f32(at + 0x34), 4), 'aspect': round(r.f32(at + 0x38), 3),
                               'near': r.f32(at + 0x3C), 'far': r.f32(at + 0x40)}
        elif k == 7:
            stage['emitters'].append({'name': n['name'], 'skeleton': n['skeleton'], 'position': [round(x, 2) for x in mat4.apply(n['world'], (0, 0, 0))]})
        elif n['skeleton'].startswith('environmentFog'):
            stage['fog'].append({'name': n['name'], 'kind': k, 'raw': d[n['at'] + 0x30:n['at'] + 0x70].hex()})
        elif n['skeleton'] == 'ef' and n['parent'] is not None:
            # the `ef` tree: named points the stage's script hangs its particle files (.gpt) on
            stage['emitters'].append({'name': n['name'], 'skeleton': 'ef', 'position': [round(x, 2) for x in mat4.apply(n['world'], (0, 0, 0))]})
        if n['animated']:
            stage['animated_nodes'].append('%s/%s' % (n['skeleton'], n['name']))
        m = n['mesh']
        if not m or not r.u32(m + 0x18):
            continue
        flags, vcount, ccount, uvsets = r.u16(m), r.u16(m + 2), r.u16(m + 4), r.u16(m + 6)
        base, weights_at, col_at, uv_list = r.u32(m + 8), r.u32(m + 0x0C), r.u32(m + 0x10), r.u32(m + 0x14)
        mname = '%s/%s' % (n['skeleton'], n['name'])
        if flags:
            stage['mesh_flags'][mname] = hex(flags)
        if flags & 0xC0:
            stage['cards'].append({'mesh': mname, 'kind': 'upright' if flags & 0x80 else 'facing', 'at': [round(x, 2) for x in mat4.apply(n['world'], (0, 0, 0))]})
        world = n['world']
        skin_at = None     # per stored vertex: its place (and a 3 x 3 for its normal), where the mesh is skinned
        if weights_at:
            stage['skinned'].append(mname)
            mode = skin_modes['']
            for part, v in skin_modes.items():
                if part and part in mname:
                    mode = v
            rep = {'mesh': mname, 'mode': mode, 'vertices': vcount, 'joints': [], 'note': ''}
            stage['skin_report'].append(rep)
            if mode != 'node':
                weights = sdrlib.read_weights(r, weights_at, vcount)
                mats_, worst = {}, 1.0
                for b in sorted({b for ws in weights for b, _ in ws}):
                    bn = n['bones'].get(b)
                    if bn is None or bn['inverse_bind'] is None:
                        # not a joint (no bind matrix): the vertex stays where it is stored
                        mats_[b] = mat4.eye()
                        rep['joints'].append({'index': b, 'name': bn['name'] if bn else None, 'kind': bn['kind'] if bn else None, 'note': 'no bind matrix: left as stored'})
                        continue
                    mats_[b] = mat4.mul(bn['world'], bn['inverse_bind']) if mode == 'rest' else mat4.eye()
                    rs, bs = _scales(bn['world']), _scales(mat4.inv(bn['inverse_bind']))
                    ratio = [round(a / c, 4) if c > 1e-9 else None for a, c in zip(rs, bs)]
                    for q in ratio:
                        if q:
                            worst = max(worst, q, 1.0 / q)
                    rep['joints'].append({'index': b, 'name': bn['name'], 'animated': bn['animated'], 'rest_over_bind_scale': ratio,
                                          'rest_at': [round(bn['world'][i_][3], 2) for i_ in range(3)],
                                          'bind_at': [round(mat4.inv(bn['inverse_bind'])[i_][3], 2) for i_ in range(3)]})
                rep['rest_over_bind_scale_worst'] = round(worst, 3)
                if worst > 1.05:
                    rep['note'] = ('the joints\' size at rest is not their size when the mesh was bound (up to x%.1f): at rest the mesh is squashed or '
                                   'stretched against its bound shape; which of the two the game shows was not checked: look at it, PBR_SKIN=%s=bind '
                                   'keeps the bound shape' % (worst, n['name']))
                skin_at = []
                for vi in range(vcount):
                    ws = weights[vi]
                    if len(ws) == 1:
                        skin_at.append(mats_[ws[0][0]])
                    else:
                        acc = [[0.0] * 4 for _ in range(3)]
                        for b, wt in ws:
                            mb = mats_[b]
                            for i_ in range(3):
                                for j_ in range(4):
                                    acc[i_][j_] += mb[i_][j_] * wt
                        skin_at.append(acc + [[0.0, 0.0, 0.0, 1.0]])
        p, pi = r.u32(m + 0x18), 0
        while p:
            attrs, strides, a = [], {}, r.u32(p + 0x10)
            while r.u8(a) != 0xFF:
                attrs.append(r.u8(a))
                strides[r.u8(a)] = r.u8(a + 5)
                a += 8
            kind = r.u32(p)
            st = d[r.u32(p + 4):r.u32(p + 4) + 0x1C] if kind == 0 and r.u32(p + 4) else None
            mat = mats.get(r.u32(p + 8))
            q = r.u32(p + 0x14)
            na = len(attrs)
            pstride = strides.get(A_POS, 24)
            verts, index, tris = [], {}, []
            for _ in range(r.u16(p + 0x0C)):
                op, count = r.u8(q), r.u16(q + 1)
                q += 3
                flat = struct.unpack_from('>%dH' % (count * na), d, q)
                q += count * na * 2
                ids = []
                for v in range(count):
                    key = flat[v * na:(v + 1) * na]
                    i = index.get(key)
                    if i is None:
                        i = index[key] = len(verts)
                        verts.append(key)
                    ids.append(i)
                op &= 0xF8
                if op == 0x80:
                    for j in range(0, count - 3, 4):
                        tris += [(ids[j], ids[j + 1], ids[j + 2]), (ids[j], ids[j + 2], ids[j + 3])]
                elif op == 0x90:
                    tris += [(ids[j], ids[j + 1], ids[j + 2]) for j in range(0, count - 2, 3)]
                elif op == 0x98:
                    tris += [(ids[j], ids[j + 1], ids[j + 2]) if j % 2 == 0 else (ids[j + 1], ids[j], ids[j + 2]) for j in range(count - 2)]
                elif op == 0xA0:
                    tris += [(ids[0], ids[j + 1], ids[j + 2]) for j in range(count - 2)]
                else:
                    stage['not_handled'].append('%s: primitive 0x%02x' % (mname, op))
            tris = [t for t in tris if t[0] != t[1] and t[1] != t[2] and t[0] != t[2]]
            col = {a: i for i, a in enumerate(attrs)}
            ip = col.get(A_POS)
            inr = col.get(A_NRM, col.get(A_NBT))
            ic = col.get(A_CLR0)
            iu = [col.get(A_TEX0 + k) for k in range(4)]
            local = [r.vec(base + v[ip] * pstride) for v in verts]
            if skin_at is not None:
                # (pbr-courtyard) skinned: the stored position is in the joints' bind space; the mesh node's matrix is not used
                pos = [mat4.apply(skin_at[v[ip]], p_) for v, p_ in zip(verts, local)]
            else:
                pos = [mat4.apply(world, p_) for p_ in local]
            nrm = []
            if inr is not None and pstride >= 24:
                if skin_at is not None:
                    nrm = [mat4.normalized(mat4.apply3(skin_at[v[inr]], r.vec(base + v[inr] * pstride + 12))) for v in verts]
                else:
                    nrm = [mat4.normalized(mat4.apply3(world, r.vec(base + v[inr] * pstride + 12))) for v in verts]
            colors = [tuple(c / 255 for c in d[col_at + v[ic] * 4:col_at + v[ic] * 4 + 4]) for v in verts] if ic is not None and col_at else []
            uvs = []
            for k in range(4):
                if iu[k] is None or not uv_list or k >= max(uvsets, 1):
                    uvs.append([])
                    continue
                uv_at = r.u32(uv_list + k * 8)
                ts = strides.get(A_TEX0 + k, 8)
                uvs.append([r.vec(uv_at + v[iu[k]] * ts, 2) for v in verts])
            # winding vote against the stored normals
            if nrm:
                for a_, b_, c_ in tris[:200]:
                    pa, pb, pc = pos[a_], pos[b_], pos[c_]
                    ux, uy, uz = pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2]
                    vx, vy, vz = pc[0] - pa[0], pc[1] - pa[1], pc[2] - pa[2]
                    g = (uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx)
                    dn = g[0] * nrm[a_][0] + g[1] * nrm[a_][1] + g[2] * nrm[a_][2]
                    front[0 if dn > 0 else 1] += abs(dn)
            if mat4.det3(world) < 0 and skin_at is None:   # (a skinned mesh does not use its node's matrix: pbr-courtyard)
                # (pbr-gateway) a node mirrored by a negative scale (Gateway's mountain, its woods, two lamp sheets, a
                # reflection; Stargazer's towers 2 and 4): its triangles turn the other way round in the world, so they
                # are reversed here, or the part is drawn inside out (culled from the side it is seen from)
                tris = [(a_, c_, b_) for a_, b_, c_ in tris]
                stage.setdefault('mirrored_nodes', []).append('%s/%d' % (mname, pi))
            built.append({'name': '%s/%d' % (mname, pi), 'mat': mat, 'kind': kind, 'state': st, 'flags': flags, 'positions': pos, 'normals': nrm,
                          'colors': colors, 'uvs': uvs, 'triangles': tris, 'attrs': attrs,
                          'card': {'kind': 'upright' if flags & 0x80 else 'facing', 'world': [list(row) for row in world], 'local': [tuple(p_) for p_ in local],
                                   'node': mname} if flags & 0xC0 else None})   # (pbr-neon: a card keeps its node's matrix and its own-space corners)
            p = r.u32(p + 0x1C)
            pi += 1
    # GX front faces are clockwise as stored; the neutral form (glTF) wants counter-clockwise: the vote decides, and is reported
    flip = front[1] > front[0]
    stage['winding'] = {'agree_as_stored': round(front[0], 1), 'agree_reversed': round(front[1], 1), 'reversed': flip}
    decoded = {}
    ambient_light, dif_lights = stage_lights(light_nodes)
    for li, (lf, lc, lw) in zip(stage['lights'], light_nodes):   # (pbr-magma) what each light is, in words
        li['role'] = ('off' if not lf & 0x10 else 'ambient' if not lf & 0x0C else '+'.join(w for b_, w in ((4, 'diffuse'), (8, 'specular')) if lf & b_)
                      + (' directional', ' point', ' spot', ' ?')[lf & 3])
        if lf & 0x10 and lf & 0x0C and not lf & 3:
            li['to_light'] = [round(x, 4) for x in mat4.normalized(mat4.apply3(lw, (0.0, 0.0, 1.0)))]
    lit_report = {'switch': 'PBR_LIGHTS=%s' % ('1' if LIGHTS_ON else '0'), 'unlit_vertex_coloured': 0, 'lit_baked': [], 'ambient_only': [], 'emission_baked': [],
                  'emission_left_out': [], 'specular_left_out': [], 'constant_base': []}
    stage['lighting'] = lit_report

    def picture(i):
        t = raw[i]
        if t['name'] not in decoded:
            fmt = t['format']
            data = d[t['offset']:t['offset'] + level0_bytes(fmt, t['width'], t['height'])]
            pal = d[t['palette_at']:t['palette_at'] + 2 * (16 if fmt == 'C4' else 256 if fmt == 'C8' else 16384)] if t['palette_at'] else None
            rgba = decode(fmt, t['width'], t['height'], data, pal, t['palette_format'])
            al = rgba[3::4]
            n = len(al)
            clear = sum(1 for a in al if a < 16)
            soft = sum(1 for a in al if 16 <= a < 240)
            t['alpha'] = 'opaque' if clear + soft == 0 else 'soft' if soft > n // 200 else 'cut'
            decoded[t['name']] = rgba
            # pbr-waterfall: the picture's whole mip chain as the source stores it (GX's own layout: level 0, then each
            # smaller level, every level padded to whole tiles), when the stored size holds all of its levels
            sizes = [level0_bytes(fmt, max(1, t['width'] >> l), max(1, t['height'] >> l)) for l in range(t['mips'])]
            # (one picture of bf_06 stores MORE than its header's levels need, a full 8-level chain under a count of 5: the
            # counted levels are taken, as the game's sampler would)
            chain = bytes(d[t['offset']:t['offset'] + sum(sizes)]) if t['mips'] > 1 and sum(sizes) <= t['size'] and fmt not in ('C4', 'C8', 'C14X2') else None
            if t['mips'] > 1 and chain is None:
                stage['not_handled'].append('%s: %d mip levels stored in %d bytes, expected %d: its level 0 only is handed on' % (t['name'], t['mips'], t['size'], sum(sizes)))
            stage['textures'][t['name']] = {'width': t['width'], 'height': t['height'], 'rgba': rgba, 'format': fmt, 'mips': t['mips'], 'alpha': t['alpha'],
                                            'gx_level0': bytes(data) if fmt not in ('C4', 'C8', 'C14X2') else None,   # (the source's own tile bytes, for a writer to carry over)
                                            'gx_levels': chain, 'gx_level_sizes': sizes,   # (pbr-waterfall: level 0 + the source's smaller levels)
                                            'sampler_raw': t['header'][0x30:0x50],        # (header +0x18..+0x27: two words and two bytes that differ between pictures; not decoded)
                                            'gx': {'format_id': GX_ID.get(fmt), 'offset_in_sdr': t['offset'], 'size_with_mips': t['size'],
                                                   'palette_at': t['palette_at'], 'palette_format': t['palette_format'], 'wrap': t['wrap']}}
        return t
    for b in built:
        mat = b['mat']
        st, kind = b['state'], b['kind']
        # the first TEV stage's picture is the surface's own; the others are listed, and the second is carried where its kind is known
        layers = []
        if mat:
            for (skind, slot, block, rawst) in mat['stages']:
                ti = mat['slots'][slot] if slot < 4 else None
                gen = mat['texgens'][block] if block < 4 else None
                rec = bytes.fromhex(rawst)[:8]
                source, op, sel = skind >> 8, skind & 0xFF, rec[6]
                factor = None   # (None = the picture's own alpha)
                if source == 2:
                    kc = mat['konst'][sel - 12] if 12 <= sel <= 15 and sel - 12 < len(mat['konst']) else None
                    factor = [round(c, 4) for c in kc[:3]] if kc else [(8 - sel) / 8.0] * 3 if sel < 8 else None
                    if factor is None:
                        stage['not_handled'].append('%s: stage constant selector 0x%02x not understood' % (mat['name'], sel))
                        factor = [1.0, 1.0, 1.0]
                layers.append({'kind': skind, 'source': source, 'op': op, 'word': LAYER_WORDS.get(op, 'op %d' % op), 'factor': factor,
                               'texture': raw[ti]['name'] if ti is not None and source != 1 else None, 'uv_source': gen[1] - 4 if gen and gen[0] == 1 else 'normal' if gen else None,
                               'placement': mat['placements'][block] if block < 4 else None, 'raw': rawst[:16]})
        first = next((l for l in layers if l['texture'] and l['uv_source'] in (0, 1, 2, 3)), None)
        albedo, wrap, uvt, uvset = None, ('repeat', 'repeat'), (1, 1, 0, 0, 0), 0
        # (pbr-magma) a material whose FIRST layer is a constant colour (record byte 0 = 1, mode 0: colour K[byte 4 - 0x0C])
        # under a picture that is ADDED to it (mode 4; with source 2 the picture is scaled by K[byte 6 - 0x0C]): Magma's sky is
        # K0 + clouds x K1. The neutral form has no "constant + picture", so the sum is worked out here, texel by texel as the
        # game's TEV does (8 bits, clamped), and handed on as a picture of ours with the source's size: `made` says so.
        made_from = None
        if LIGHTS_ON and mat and first and layers and layers[0]['texture'] is None and layers[0]['kind'] == 0x100 and layers.index(first) == 1 \
                and first['kind'] in (0x004, 0x204):
            rec0, rec1 = bytes.fromhex(layers[0]['raw'])[:8], bytes.fromhex(first['raw'])[:8]
            k0 = mat['konst'][rec0[4] - 12] if 12 <= rec0[4] <= 15 and rec0[4] - 12 < len(mat['konst']) else None
            k1 = (1.0, 1.0, 1.0, 1.0) if first['kind'] == 0x004 else mat['konst'][rec1[6] - 12] if 12 <= rec1[6] <= 15 and rec1[6] - 12 < len(mat['konst']) else None
            if k0 and k1:
                made_from = (first['texture'], [round(c * 255) for c in k0[:3]], [round(c * 255) for c in k1[:3]], first['kind'])
            else:
                stage['not_handled'].append('%s: constant first layer with selectors %02x / %02x not understood' % (mat['name'], rec0[4], rec1[6]))
        elif mat and layers and layers[0]['texture'] is None and layers[0]['kind'] >> 8 == 1:
            stage['not_handled'].append('%s: its first layer is a constant colour (%s): not applied' % (mat['name'], [(hex(l['kind']), l['texture']) for l in layers]))
        if first:
            ti = int(first['texture'][1:])
            t = picture(ti)
            albedo, wrap = t['name'], t['wrap']
            if made_from:
                src_t = stage['textures'][t['name']]
                name2 = '%sk%d' % (t['name'], mat['index'])
                if name2 not in stage['textures']:
                    px, k0c, k1c = src_t['rgba'], made_from[1], made_from[2]
                    out = bytearray(len(px))
                    if made_from[3] == 0x004:   # (source 0: the picture's own alpha is the factor)
                        for o in range(0, len(px), 4):
                            a_ = px[o + 3]
                            out[o] = min(255, k0c[0] + px[o] * a_ // 255); out[o + 1] = min(255, k0c[1] + px[o + 1] * a_ // 255)
                            out[o + 2] = min(255, k0c[2] + px[o + 2] * a_ // 255); out[o + 3] = 255
                    else:
                        for o in range(0, len(px), 4):
                            out[o] = min(255, k0c[0] + px[o] * k1c[0] // 255); out[o + 1] = min(255, k0c[1] + px[o + 1] * k1c[1] // 255)
                            out[o + 2] = min(255, k0c[2] + px[o + 2] * k1c[2] // 255); out[o + 3] = 255
                    w2, h2 = src_t['width'], src_t['height']
                    stage['textures'][name2] = {'width': w2, 'height': h2, 'rgba': bytes(out), 'format': 'RGBA8', 'mips': 1, 'alpha': 'opaque',
                                                'gx_level0': gx_rgba8(out, w2, h2), 'gx_levels': None, 'gx_level_sizes': [w2 * h2 * 4],
                                                'made': 'constant %s + %s x %s (the material %s\'s own two TEV layers, summed as the game does); stored RGBA8 so that '
                                                        'nothing is compressed twice' % (k0c, t['name'], 'its alpha' if made_from[3] == 0x004 else k1c, mat['name']),
                                                'gx': {'format_id': GX_ID['RGBA8'], 'offset_in_sdr': None, 'size_with_mips': w2 * h2 * 4, 'palette_at': 0,
                                                       'palette_format': None, 'wrap': t['wrap']}}
                    lit_report['constant_base'].append({'material': mat['name'], 'picture': name2, 'made': stage['textures'][name2]['made']})
                albedo = name2
            su, sv, tu, tv = first['placement']
            uvt = (su, sv, 0, tu, tv)
            uvset = first['uv_source']
        for l in layers:
            if l['texture']:
                picture(int(l['texture'][1:]))
        # every later layer whose operation is written (LAYER_MODES; read in the game's code, see above) is carried, in the
        # source's order, as the material's `over` list: {'texture', 'mode', 'uv': n (the mesh's 'uv<n>', the layer's own
        # placement already applied), 'factor': None (the picture's alpha) or [r, g, b] (a constant)}. The first of them is
        # also the neutral form's old `second` (texture, mode, 1) so that the shared writers still find a multiply map.
        over, over_uv, lost, mask_alpha = [], [], [], None
        if first:
            for l in layers[layers.index(first) + 1:]:
                mode = LAYER_MODES.get(l['op']) if l['source'] in (0, 2) else None
                if mode and l['texture'] and l['uv_source'] in (0, 1, 2, 3) and b['uvs'][l['uv_source']]:
                    su2, sv2, tu2, tv2 = l['placement']
                    t2 = raw[int(l['texture'][1:])]
                    over.append({'texture': l['texture'], 'mode': mode, 'uv': len(over) + 1, 'factor': l['factor'], 'wrap': t2['wrap'],
                                 'uv_source': l['uv_source'], 'placement': l['placement']})
                    over_uv.append([(u * su2 + tu2, v * sv2 + tv2) for u, v in b['uvs'][l['uv_source']]])
                elif l['source'] == 0 and l['op'] == 10 and l['texture'] and l['uv_source'] in (0, 1, 2, 3) and b['uvs'][l['uv_source']]:
                    # operation 10: the colour stays, the ALPHA is this picture's. Carried (mode 'alpha') only when that
                    # changes anything: another picture's alpha, or the same on other coordinates
                    same = (stage['textures'][l['texture']]['rgba'][3::4] == stage['textures'][albedo]['rgba'][3::4]
                            and l['uv_source'] == first['uv_source'] and tuple(l['placement']) == tuple(first['placement']))
                    if same:
                        continue
                    su2, sv2, tu2, tv2 = l['placement']
                    t2 = raw[int(l['texture'][1:])]
                    over.append({'texture': l['texture'], 'mode': 'alpha', 'uv': len(over) + 1, 'factor': None, 'wrap': t2['wrap'],
                                 'uv_source': l['uv_source'], 'placement': l['placement']})
                    over_uv.append([(u * su2 + tu2, v * sv2 + tv2) for u, v in b['uvs'][l['uv_source']]])
                    mask_alpha = t2['alpha']
                else:
                    lost.append('%s %s' % (l['word'], l['texture'] or 'constant'))
        second = next(((o['texture'], o['mode'], o['uv']) for o in over if o['mode'] != 'alpha'), None)
        second_uv = over_uv[0] if over else []
        tex_alpha = 'opaque' if made_from else (mask_alpha or (raw[int(albedo[1:])]['alpha'] if albedo else 'opaque'))   # (an alpha layer's picture decides)
        # (pbr-magma) the game's channel colour: see LIGHTS_ON above
        sources = tuple(mat['sources']) if mat else (1, 1)
        lit = None
        if LIGHTS_ON and mat:
            if sources == (0, 0):
                lit = 'baked' if mat['flags'] & 1 and dif_lights and b['normals'] else 'ambient'
                b['colors'] = lit_colours(mat, b['positions'], b['normals'], ambient_light, dif_lights)
                (lit_report['lit_baked'] if lit == 'baked' else lit_report['ambient_only']).append(b['name'])
            elif sources == (1, 1):
                lit_report['unlit_vertex_coloured'] += 1
            else:
                stage['not_handled'].append('%s: colour sources %s (one register, one vertex): not worked out, drawn as picture x vertex colour' % (b['name'], sources))
            glow = None
            if GLOW_ON and mat['flags'] & 2 and max(mat['emission'][:3]) > 0 and mat['glow'] is not None and mat['glow'][0] < 4 and mat['glow'][1] < 4:
                g_gen, g_ti = mat['texgens'][mat['glow'][0]], mat['slots'][mat['glow'][1]]
                g_uv = g_gen[1] - 4 if g_gen and g_gen[0] == 1 else None
                if g_ti is not None and g_uv in (0, 1, 2, 3) and b['uvs'][g_uv]:
                    glow = (g_ti, g_uv, mat['placements'][mat['glow'][0]])
            if glow:
                lit_report.setdefault('emission_overlay', []).append(b['name'])
            elif mat['flags'] & 2 and max(mat['emission'][:3]) > 0:
                if not any(l['texture'] for l in layers) and mat['glow'] is None and b['colors']:
                    e = mat['emission']   # (no picture at all: channel colour + emission is the whole surface)
                    b['colors'] = [(min(1.0, c[0] + e[0]), min(1.0, c[1] + e[1]), min(1.0, c[2] + e[2]), c[3]) for c in b['colors']]
                    lit_report['emission_baked'].append(b['name'])
                else:
                    lit_report['emission_left_out'].append(b['name'])
            if mat['flags'] & 4:
                lit_report['specular_left_out'].append(b['name'])
        vertex_alpha = bool(b['colors']) and min(c[3] for c in b['colors']) < 0.98
        cull = 'back'
        alpha, ref = 'opaque', 0.0
        depth_test, depth_write = True, True
        if kind == 2:
            alpha = 'blend'
        elif st is not None:
            cull = 'back' if st[15] == 2 else 'none'
            depth_test, depth_write = bool(st[6]), bool(st[7])
            if st[0] == 1 and st[2] == 1:
                alpha = 'add'
            elif st[0] == 1:
                soft = tex_alpha == 'soft' or vertex_alpha or (mat and mat['diffuse'][3] < 0.98 and not (LIGHTS_ON and sources == (1, 1))) or any(c[0] in (23, 24) for c in (mat['animation'] if mat else []))
                alpha = 'blend' if soft else 'test' if tex_alpha == 'cut' else 'opaque'
                ref = 0.5 if alpha == 'test' else st[11] / 255 if st[9] else 0.0
        diffuse = mat['diffuse'] if mat else (1, 1, 1, 1)
        has_vc = bool(b['colors'])
        colour = (1.0, 1.0, 1.0, diffuse[3]) if has_vc else tuple(diffuse)
        notes = []
        if LIGHTS_ON and has_vc and (sources == (1, 1) or lit):
            colour = (1.0, 1.0, 1.0, 1.0)   # (the channel's alpha is the vertex alpha (1, 1) or already in the baked colours (0, 0))
        if lit:
            notes.append('lit in the game (colour sources 0, 0): %s' % ('diffuse x (ambient + the stage\'s lights) baked into the vertex colours' if lit == 'baked'
                                                                         else 'no light reaches it: ambient x ambient light as its colour'))
        if made_from:
            notes.append('albedo MADE: constant %s + %s x %s' % (made_from[1], made_from[0], made_from[2]))
        if LIGHTS_ON and mat and mat['flags'] & 2 and max(mat['emission'][:3]) > 0:
            notes.append('emission %s is added after the layers in the game%s' % ([round(c * 255) for c in mat['emission'][:3]],
                         ': baked (no picture)' if b['name'] in lit_report['emission_baked'] else ' through a picture: the mesh `+glow` over this one'
                         if b['name'] in lit_report.get('emission_overlay', ()) else ' (through picture slot %s): left out' % (mat['glow'],)))
        if LIGHTS_ON and mat and mat['flags'] & 4:
            notes.append('specular highlight (colour %s, shininess %s) left out: it depends on the camera' % ([round(c * 255) for c in mat['specular'][:3]], mat['shininess']))
        if len(layers) > 1:
            notes.append('TEV stages %s: the first is the albedo%s' % ([(l['kind'], l['texture'], l['uv_source']) for l in layers],
                                                                          ', carried over it: %s' % ', '.join('%s (%s%s)' % (o['texture'], o['mode'], '' if o['factor'] is None else ' x %s' % o['factor']) for o in over) if over else '; no other is carried')
                         + ('; NOT carried: %s' % ', '.join(lost) if lost else ''))
        if mat and mat['animation']:
            notes.append('animated: %s' % sorted({ANIM_WORDS.get(c[0], 'component %d' % c[0]) for c in mat['animation']}))
        if mat and mat['reflection'] is not None:
            notes.append('reflection (sphere map) slot %d left out' % mat['reflection'])
        if b['flags'] & 0xC0:
            notes.append('card turned to the camera in the game (%s): exported as it lies in the file' % ('upright' if b['flags'] & 0x80 else 'facing'))
        if st is not None and not depth_test:
            notes.append('drawn without a depth test (a sky)')
        key = '%03d_%s%s' % (mat['index'] if mat else 999, mat['name'] if mat else 'none',
                             '' if (kind, cull, alpha) == (1, 'back', 'opaque') else '~%s%s%s' % (alpha[0], 'n' if cull == 'none' else '', '' if has_vc else 'u'))
        if key not in stage['materials']:
            stage['materials'][key] = {'albedo': albedo, 'second': second, 'over': over, 'alpha': alpha, 'alpha_ref': ref, 'cull': cull, 'uv': uvt, 'wrap': wrap,
                                       'colour': colour, 'emission': None, 'vertex_colour': has_vc, 'unlit': True, 'note': '; '.join(notes),
                                       'pbr': {'flags': hex(mat['flags']) if mat else None, 'part_kind': kind, 'state': st.hex() if st is not None else None,
                                               'depth_test': depth_test, 'depth_write': depth_write, 'layers': layers, 'uv_set': uvset,
                                               'ambient': mat['ambient'] if mat else None, 'diffuse': mat['diffuse'] if mat else None,
                                               'emission': mat['emission'] if mat else None, 'animation': mat['animation'] if mat else []}}
            stage['materials'][key]['pbr'].update({'colour_sources': list(sources), 'lit': lit, 'konst': [list(k_) for k_ in mat['konst']] if mat else [],
                                                   'specular': mat['specular'] if mat else None, 'shininess': mat['shininess'] if mat else None,
                                                   'glow_slot': mat['glow'] if mat else None})
        uv0 = b['uvs'][uvset] if isinstance(uvset, int) and b['uvs'][uvset] else b['uvs'][0]
        other = second_uv if stage['materials'][key]['over'] else []
        tris = [(a_, c_, b_) for a_, b_, c_ in b['triangles']] if flip else b['triangles']
        stage['meshes'].append({'name': b['name'], 'material': key, 'positions': b['positions'], 'normals': b['normals'], 'uv0': [tuple(v) for v in uv0],
                                'uv1': [tuple(v) for v in other], 'colors': b['colors'], 'triangles': tris, 'card': b['card']})
        for n_, uvn in enumerate(over_uv[1:], 2):   # (the third and later layers' coordinates: 'uv2', 'uv3')
            stage['meshes'][-1]['uv%d' % n_] = [tuple(v) for v in uvn]
        if LIGHTS_ON and mat and b['name'] in lit_report.get('emission_overlay', ()):
            # (pbr-magma) the emission picture, added over the part (see GLOW_ON)
            g_ti, g_uv, (gsu, gsv, gtu, gtv) = glow
            gt = picture(g_ti)
            gkey = '%03d_%s+glow%s' % (mat['index'], mat['name'], 'n' if cull == 'none' else '')
            e = mat['emission']
            if gkey not in stage['materials']:
                stage['materials'][gkey] = {'albedo': gt['name'], 'second': None, 'over': [], 'alpha': 'add', 'alpha_ref': 0.0, 'cull': cull, 'uv': (gsu, gsv, 0, gtu, gtv),
                                            'wrap': gt['wrap'], 'colour': (1.0, 1.0, 1.0, 1.0), 'emission': None, 'vertex_colour': True, 'unlit': True, 'overlay': 'glow',
                                            'note': 'the emission picture of %s (%s x emission %s), added over the part as the game\'s last TEV stage does%s'
                                                    % (mat['name'], gt['name'], [round(c * 255) for c in e[:3]],
                                                       '; its own alpha is NOT part of the game\'s sum but scales it here' if gt['alpha'] != 'opaque' else ''),
                                            'pbr': {'flags': hex(mat['flags']), 'part_kind': kind, 'state': None, 'depth_test': True, 'depth_write': False, 'layers': [],
                                                    'uv_set': g_uv, 'ambient': None, 'diffuse': None, 'emission': e, 'animation': [], 'colour_sources': list(sources),
                                                    'lit': None, 'konst': [], 'specular': None, 'shininess': None, 'glow_slot': mat['glow']}}
            stage['meshes'].append({'name': b['name'] + '+glow', 'material': gkey, 'positions': b['positions'], 'normals': b['normals'],
                                    'uv0': [tuple(v) for v in b['uvs'][g_uv]], 'uv1': [], 'colors': [(e[0], e[1], e[2], 1.0)] * len(b['positions']),
                                    'triangles': tris, 'card': b['card']})
    stage['texture_list'] = [{k: t[k] for k in ('name', 'width', 'height', 'format', 'mips', 'wrap', 'offset', 'size')} | {'used': t['name'] in decoded} for t in raw]
    multi = sum(1 for m in stage['materials'].values() if len(m['pbr']['layers']) > 1)
    anim = sum(1 for m in stage['materials'].values() if m['pbr']['animation'])
    if multi:
        carried = sum(len(m['over']) for m in stage['materials'].values())
        total = sum(len(m['pbr']['layers']) - 1 for m in stage['materials'].values() if len(m['pbr']['layers']) > 1)
        stage['not_handled'].append('%d materials have more than one texture layer (%d later layers): %d are carried in `over` (multiply / add / '
                                    'multiply_mix / mix / subtract / alpha, each on its own coordinates, with the source\'s constant factor); an alpha layer equal to '
                                    'the base\'s own alpha needs nothing; operations 2, 3 and constant-colour stages are left out (each material\'s pbr.layers has them all)' % (multi, total, carried))
    if anim:
        stage['not_handled'].append('%d materials are animated (texture scroll / flip-book / colour keys): exported at rest' % anim)
    if stage['animated_nodes']:
        stage['not_handled'].append('%d nodes move in the game (exported at rest)' % len(stage['animated_nodes']))
    if stage['cards']:
        stage['not_handled'].append('%d meshes are cards the game turns to the camera: exported as they lie in the file' % len(stage['cards']))
    if stage['skinned']:
        modes = sorted({q['mode'] for q in stage['skin_report']})
        stage['not_handled'].append('%d skinned meshes (flags, balloons) are posed once (%s: %s) and do not wave' % (len(stage['skinned']), ' / '.join(modes),
                                    'by their joints at the rest values of the file' if modes == ['rest'] else 'see skin_report'))
        for q in stage['skin_report']:
            if q['note']:
                stage['not_handled'].append('skinned %s: %s' % (q['mesh'], q['note']))
    if stage['emitters']:
        stage['not_handled'].append('%d particle points (the `ef` tree: fire, spray, sparkles from the .gpt files) are listed, not exported' % len(stage['emitters']))
    if LIGHTS_ON:
        lr = lit_report
        stage['not_handled'].append('lights (pbr-magma): %d parts are vertex-coloured and NOT lit in the game (picture x vertex colour is their look); %d parts are lit: '
                                    'diffuse x (ambient + %d lights) baked into their vertex colours; %d get ambient only; emission baked on %d parts, LEFT OUT on %d; '
                                    'emission pictures added over %d parts as `+glow` meshes; specular highlights LEFT OUT on %d parts (they depend on the camera); fog: none in the model file'
                                    % (lr['unlit_vertex_coloured'], len(lr['lit_baked']), len(dif_lights), len(lr['ambient_only']), len(lr['emission_baked']),
                                       len(lr['emission_left_out']), len(lr.get('emission_overlay', ())), len(lr['specular_left_out'])))
    else:
        stage['not_handled'].append('the stage\'s own lights (%d) and fog are listed, not applied: surfaces are picture x vertex colour' % len(stage['lights']))
    return stage


def summary(stage):
    tris = sum(len(m['triangles']) for m in stage['meshes'])
    lo, hi = [1e18] * 3, [-1e18] * 3
    for m in stage['meshes']:
        for v in m['positions']:
            for q in range(3):
                if v[q] < lo[q]: lo[q] = v[q]
                if v[q] > hi[q]: hi[q] = v[q]
    return {'name': stage['name'], 'meshes': len(stage['meshes']), 'triangles': tris, 'materials': len(stage['materials']),
            'textures': len(stage['textures']), 'texels': sum(t['width'] * t['height'] for t in stage['textures'].values()),
            'largest_texture': max([(t['width'], t['height']) for t in stage['textures'].values()] or [(0, 0)]),
            'bounds_units': ([round(x, 1) for x in lo], [round(x, 1) for x in hi]), 'winding': stage['winding'],
            'alpha': {a: sum(1 for m in stage['materials'].values() if m['alpha'] == a) for a in ('opaque', 'test', 'blend', 'add')}}
