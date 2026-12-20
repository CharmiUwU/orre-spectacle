"""megafix.py: conv-d's corrections for its six Z-A Megas, installed by tools/megas_build.py (and render_faces_d.py)
over the final-4 rules. MEGAFIX=off leaves them out.

  Mega Blaziken's wrist flames (pm0257_51_00, material "fire", Unlit with EnableDisplacementMap): in the model file the
  four flames are thin square tubes (~6 cm across); Z-A's shader pushes each vertex out along its normal by
  DisplacementHeight (0.12, in metres: the model is in cm) x the vertex colour's red (0.0 at the wrist .. 0.9 along the
  flame) x the DisplacementMap (fire_msk, a soft noise; UV set 2 scaled by UVScaleOffset3 (1, 2)), so in the game they
  are wide, uneven flame ribbons. Converted as stored, they were thin orange strings. Here the displacement is baked
  into the bind pose once (the game scrolls the noise; the XD port has no such shader, so the flames hold one shape).
  OFF BY DEFAULT (BLAZIKEN_FIRE=on to try it; BLAZIKEN_FIRE_CM sets the height, default 12): tried 18:35 and judged
  at full size against Z-A's own in-game picture: the noise inflation gives lumpy tubes, not Z-A's smooth wide ribbons
  (their shape and rainbow edge come from more than this one parameter), so it is not used."""
import os

# Mega Rayquaza (pm0384_51_00): colours tuned to HOME and the current look (coordinator review 2026-12-14 19:40).
# Cause looked for first (work/mats-384.txt, work/tex-384, work/baked-384): the bake reads Z-A's data as it is.
#  - body: layer (0.066, 0.33, 0.198) linear = sRGB 72, 155, 124, a sea green, the same as Z-A's own icon measures
#    (72, 144, 120); the in-game skin bake takes the lit colour x IK_GAIN 1.3 (the shadow colour only weighs where a
#    texel is not covered, at most 14 %), so there is no hue shift from the blue shadow colour in the in-game texture.
#  - black sections: layer (0.085, 0.1, 0.091) = sRGB 81, 89, 85, a mid grey in the data itself; x 1.3 = 92, 101, 97.
#    Z-A draws it near black by its lighting (specular / dark toon ramp), which XD's light has nothing of.
#  - whisker rings (Unlit beam_a / beam_b, no emission layer, EmissionIntensity 1.0 = full bright, already baked
#    unshaded): layer 2 (1.0, 0.371, 0.258) = sRGB 255, 163, 139, salmon, its layer 1 yellow; Z-A's bloom makes it
#    read as glowing gold-orange, a flat texture reads pale.
#  - orbs (FresnelEffect body_b_01): tint (0.8, 0.32, 0.16) = sRGB 231, 153, 111, peach; lit by XD it comes out brown.
# So the data, baked correctly, does not give HOME's colours: tuned here, values linear before the bake's gain.
# Each tuned IkCharacter layer also gets a shadow colour of its own hue (x 0.55), so no blue shadow lifts a black.
# The rings' own bake fault (found in the in-game frames of the first tuned build, 19:47): their layer mask's two
# channels add up to 1 everywhere (yellow R + orange G, a blend between the two), but the bake paints the layers one
# after the other over the white albedo, so (1 - R)(1 - G) of white stays (19 % in the middle): the orange came out
# peach, the blend pale. Fixed at the cause: the albedo under the ring layers is taken as layer 1's colour, which
# makes the sequential mix exactly (1 - G) x layer 1 + G x layer 2 where R + G = 1.
# RQ_TUNE=off builds the first-pass look.
RQ_MODEL = 'pm0384_51_00'
RQ_TUNE = [   # (materials, layer key, old value (matched to 3 decimals), new value, why)
    (('body_a_00', 'body_b_00'), 'BaseColorLayer', (0.066, 0.33, 0.198), (0.022, 0.225, 0.055), 'body: emerald (HOME 48-72, 120-144, 48-72) for Z-A teal'),
    (('body_a_00', 'body_b_00'), 'BaseColorLayer', (0.085, 0.1, 0.091), (0.0135, 0.016, 0.0145), 'black sections: black (Z-A icon 48, HOME 0-24) for mid grey'),
    (('body_a_00', 'body_b_00'), 'BaseColorLayer', (0.068, 0.068, 0.08), (0.012, 0.012, 0.014), 'shiny body: black'),
    (('body_a_00', 'body_b_00'), 'BaseColorLayer', (0.06, 0.048, 0.06), (0.010, 0.008, 0.010), 'shiny dark sections: black'),
    (('body_a_00', 'body_b_00'), 'BaseColorLayer', (0.65, 0.098, 0.19), (0.68, 0.024, 0.041), 'shiny trim: red (current look, HOME) for pink'),
    (('body_b_01',), 'BaseColorLayer', (0.8, 0.32, 0.16), (0.83, 0.09, 0.017), 'orbs along the body: red-orange for peach (in XD light: brown)'),
    (('beam_a', 'beam_b'), 'BaseColorLayer', (1.0, 0.371, 0.258), (0.955, 0.262, 0.013), 'whisker rings: orange (HOME, current) for salmon'),
    (('beam_a', 'beam_b'), 'BaseColorLayer', (0.847, 0.305, 0.105), (0.85, 0.26, 0.03), 'shiny whisker rings: orange'),
]


def _rq_tune(mats, log):
    done = []
    for names, key, old, new, why in RQ_TUNE:
        for n in names:
            m = mats.get(n)
            if not m:
                continue
            for k in range(1, 7):
                c = m['vec4'].get('%s%d' % (key, k))
                if c and all(abs(c[i] - old[i]) < 0.0015 for i in range(3)):
                    m['vec4']['%s%d' % (key, k)] = tuple(new) + (1.0,)
                    if m['vec4'].get('ShadowingColorLayer%d' % k):
                        m['vec4']['ShadowingColorLayer%d' % k] = tuple(x * 0.55 for x in new) + (0.0,)
                    done.append('%s L%d' % (n, k))
    return done

FIRE_MODEL = 'pm0257_51_00'
STATS = []   # what was done, per model loaded (megas_build.py writes it into the manifest)


def _fire(model, read):
    import bntx
    mats = model['materials_raw']
    m = mats.get('fire')
    if not m:
        return 'no fire material'
    height = float(os.environ.get('BLAZIKEN_FIRE_CM', '0') or 0) or float(m['floats'].get('DisplacementHeight', 0.12) if 'floats' in m else 0.12) * 100.0
    so = m['vec4'].get('UVScaleOffset3') or (1.0, 1.0, 0.0, 0.0)
    data = read(m['maps']['DisplacementMap'])
    t = bntx.textures(data)[0]
    w, h, px = bntx.decode(t, 1024)
    done = 0
    for me in model['meshes']:
        if me.get('material') != 'fire':
            continue
        uvs = me.get('uv1') or me['uv0']
        P, N, C = me['positions'], me['normals'], me['colors']
        for i, (p, n, c, uv) in enumerate(zip(P, N, C, uvs)):
            u = (uv[0] * so[0] + so[2]) % 1.0
            v = (uv[1] * so[1] + so[3]) % 1.0
            x, y = min(w - 1, int(u * w)), min(h - 1, int(v * h))
            k = px[(y * w + x) * 4] / 255.0
            d = height * max(0.0, c[0]) * k
            P[i] = (p[0] + n[0] * d, p[1] + n[1] * d, p[2] + n[2] * d)
            done += 1
    return '%d flame vertices pushed out (%.1f cm x red x mask)' % (done, height)


def install(log=print):
    import trinity
    if getattr(trinity, '_megafix', False):
        return
    trinity._megafix = True
    load = trinity.load

    def load_m(fs, folder, model_id, *a, **k):
        if model_id == RQ_MODEL and os.environ.get('RQ_TUNE') != 'off':
            rm = trinity.read_materials
            seen = []

            def read_materials(data):
                mats = rm(data)
                seen.append(_rq_tune(mats, log))
                return mats
            trinity.read_materials = read_materials
            try:
                model = load(fs, folder, model_id, *a, **k)
            finally:
                trinity.read_materials = rm
            note = 'Rayquaza colours tuned: ' + '; '.join('%d layers' % len(x) for x in seen)
            STATS.append(note)
            log('megafix: ' + note)
            return model
        model = load(fs, folder, model_id, *a, **k)
        if model_id == FIRE_MODEL and os.environ.get('BLAZIKEN_FIRE') == 'on':
            layout = k.get('layout') if 'layout' in k else (a[3] if len(a) > 3 else None)

            def read(n):
                return fs.read(folder + ((layout['mdl'] + n) if layout else n))
            model['_megafix'] = _fire(model, read)
            STATS.append(model['_megafix'])
            log('megafix: ' + model['_megafix'])
        return model
    trinity.load = load_m
    try:
        import skinbake
    except ImportError:
        skinbake = None
    if skinbake and not getattr(skinbake.bake_texture, '_rq', False):
        bt = skinbake.bake_texture

        def bake_texture(mats, meshes, decode, target, log=None):
            m = mats[0]
            f = m['maps'].get('BaseColorMap') or ''
            c = m['vec4'].get('BaseColorLayer1')
            if f.startswith(RQ_MODEL + '_beam') and c and os.environ.get('RQ_TUNE') != 'off':
                dec = decode

                def decode(name, *a, **k):   # (the albedo under the ring layers: layer 1's colour, not white)
                    t = dec(name, *a, **k)
                    if t and name == f:
                        lut = [bytes(trinity.to_srgb(TO * c[q]) for TO in trinity.TO_LIN) for q in range(3)]
                        px = bytearray(t['rgba'])
                        for q in range(3):
                            px[q::4] = px[q::4].translate(lut[q])
                        t = dict(t, rgba=bytes(px))
                    return t
                STATS.append('Rayquaza rings: %s albedo = layer 1' % m['name'])
                tex = bt(mats, meshes, decode, target, log)
                if os.environ.get('RQ_SOLID') != 'off':
                    # (revision 3, owner rule 2026-12-14: no see-through parts. The streamer card's alpha (its outline)
                    # had anti-aliased edges, 6 % of its texels between 1 and 249: the converter then drew the whole
                    # material blended (XLU) and the overlay's glb as BLEND without depth writes. Alpha made 0 or 255
                    # at half: the converter classifies it 'cut' (alpha test, depth-writing, solid colour))
                    px = bytearray(tex['rgba'])
                    mid = sum(1 for a in px[3::4] if 0 < a < 255)
                    px[3::4] = bytes(255 if a >= 128 else 0 for a in px[3::4])
                    tex['rgba'] = bytes(px)
                    if mid:
                        STATS.append('Rayquaza rings: %s alpha made binary (%d texels in between)' % (m['name'], mid))
                return tex
            return bt(mats, meshes, decode, target, log)
        bake_texture._rq = True
        skinbake.bake_texture = bake_texture
    import switch2pkx   # (sets up the 3ds2pkx converter's path; its module 'convert' makes the images)
    C = switch2pkx.C
    if C and not getattr(C._make_ir_image, '_rq', False):
        mk = C._make_ir_image

        def make_ir_image(tex, image_id, max_size):
            # (revision 3: the streamer card, its alpha now 0 or 255, is classified 'cut' and would go to CMPR, whose
            # transparent texels are black: the game's bilinear filter and its alpha test (alpha > 0) then drew a dark
            # rim round the yellow. RGB5A3 keeps the yellow under the cut-out (the colour bled under the edge))
            img = mk(tex, image_id, max_size)
            if tex['name'].startswith(RQ_MODEL + '_beam_b') and os.environ.get('RQ_SOLID') != 'off':
                img.gx_format_override = C.GXTextureFormat.RGB5A3
                STATS.append('Rayquaza streamer card %s: RGB5A3 (%s)' % (tex['name'], C.ALPHA_KIND.get((tex['name'], image_id))))
            return img
        make_ir_image._rq = True
        C._make_ir_image = make_ir_image
