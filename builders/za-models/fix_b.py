"""megafix.py (megas2 CONV-B): per-look fixes for the Z-A update Megas, keyed by model id (as fixes4.FIXES). Each says
what it changes and why (see PROGRESS.md for the review that found it). MEGAFIX=off (megas_build.py) leaves them out;
MEGAFIX_ONLY=name,name keeps only those.

  golurk (pm0623_51_00): the flames and the chest/arm bands are 'FresnelBlend' materials (body_c, body_b_02). Their
    layer mask paints layer 1 (orange) everywhere (R all white) and layer 2 (purple) on the flame tips (G); both layers
    glow (EmissionColorLayer1/2 = their colours, intensity 1). The bake summed the layers' glows where the masks overlap,
    so the tips came out pink (orange glow + purple) and the shiny's tan (green glow + maroon) where Z-A draws them
    violet / hot pink. Fixed as forms2-art fixed Terapagos's FresnelBlend fur: each layer's glow covers the one under it
    as its colour does (skinbake_art flag 1024). The glow is kept at full strength (the reference flames are a pale,
    blown-out glow; weighting it by the Fresnel mean as Terapagos's needed made them dull orange).
    FresnelBlend's layers 6-9 are each base layer's grazing-angle colour (layer k -> BaseColorLayer(k+5): body_c
    orange -> tan, purple -> violet; body_b_02 orange (layer 2) -> tan (layer 7); the shiny's green -> light green,
    maroon -> pink): each layer colour is mixed toward it by the Fresnel term's mean over the visible hemisphere,
    bias + (1 - bias) * 2 / ((p + 1)(p + 2)) (FresnelAngleBias 0.3/0.35, FresnelPower 4 -> 0.35/0.40).
  crabominable (pm0860_51_00): the ice on the claws and legs is a 'FresnelEffect' crystal (body_a_01, body_b_01:
    metallic 1, LocalSpecularProbeIntensity 3, no layer mask): Z-A lights it by its reflection probe, so it shows about
    its BaseColorLayer1 (sRGB 77, 201, 235, the reference's sky blue). The bake multiplies the colour by the crystal's
    detail albedo (fresnel_alb, mean 0.73 in linear light) and then shades it: it came out dark teal. The colour is
    divided by the albedo's linear mean (the detail stays, its mean is the layer colour), and the shading is kept.
  meowstic (pm0734_51_00), pictures only: its ear spots are an eye-shader material (eye_b: the yellow rings, on the ear bones);
    taken for its eyes by the picture framing, they spread the "eyes" over the ears and the HUD face showed the hair
    and arm, not the face. For the pictures (HUD face, box picture, overlay portrait) only eye parts on the head bone
    count as eyes (EARS_NOT_EYES; render_faces_megas.py applies the same rule to the overlay portrait).
"""
import os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
EXE_ART = os.environ['SKIN_ART']
_lerp = [False]
STATS = []


def fresnel_mean(p, bias=0.0):
    return bias + (1.0 - bias) * 2.0 / ((p + 1.0) * (p + 2.0))


def golurk(mats):
    for name, m in mats.items():
        sh = m['shader'][0][0] if m['shader'] else ''
        if sh != 'FresnelBlend':
            continue
        f, v = m['floats'], m['vec4']
        fm = fresnel_mean(f.get('FresnelPower', 1.0) or 1.0, f.get('FresnelAngleBias', 0.0) or 0.0)
        for k in range(1, 5):
            c, g = v.get('BaseColorLayer%d' % k), v.get('BaseColorLayer%d' % (k + 5))
            if c and g and any(c[:3]) and any(g[:3]):
                v['BaseColorLayer%d' % k] = tuple(c[q] + (g[q] - c[q]) * fm for q in range(3)) + tuple(c[3:])
                STATS.append('%s layer %d -> %.3f of layer %d (fresnel mean)' % (name, k, fm, k + 5))
        m['_mega_lerp'] = True


_alb_mean = {}


def _albedo_lin_mean(folder, name):
    if name not in _alb_mean:
        import trpfs, bntx, trinity
        fs = trpfs.FS(os.path.join(os.environ['ROM_za'],'arc'))
        t = bntx.textures(fs.read(folder + name))[0]
        w, h, px = bntx.decode(t)
        tl = trinity.TO_LIN
        n = w * h
        _alb_mean[name] = tuple(sum(tl[px[i]] for i in range(q, len(px), 4)) / n for q in range(3))
    return _alb_mean[name]


def crabominable(mats):
    for name, m in mats.items():
        sh = m['shader'][0][0] if m['shader'] else ''
        c = m['vec4'].get('BaseColorLayer1')
        alb = m['maps'].get('BaseColorMap')
        if sh != 'FresnelEffect' or m['maps'].get('LayerMaskMap') or not c or not alb:
            continue
        mean = _albedo_lin_mean('ik_pokemon/data/pm0860/pm0860_51_00/', alb)
        m['vec4']['BaseColorLayer1'] = tuple(c[q] / max(0.05, mean[q]) for q in range(3)) + tuple(c[3:])
        STATS.append('%s crystal colour / albedo mean %s' % (name, tuple(round(x, 3) for x in mean)))


FIXES = {'pm0623_51_00': golurk, 'pm0860_51_00': crabominable}
EARS_NOT_EYES = {'pm0734_51_00'}
_current = [None]


def head_eyes_only(parts):
    """eye parts whose points are mostly off the head bone are not eyes (for the picture framing)"""
    return [dict(p, eye=False) if p.get('eye') and p.get('head') and
            sum(1 for w in p['head'] if w >= 0.5) < 0.5 * len(p['head']) else p for p in parts]


def install_pictures(portrait):
    """the EARS_NOT_EYES rule on the converter's picture module (convert.portrait)"""
    import trinity
    if getattr(trinity, '_megafix_pic', False):
        return
    trinity._megafix_pic = True
    l0 = trinity.load
    def load(fs, folder, model_id, *a, **k):
        _current[0] = model_id
        return l0(fs, folder, model_id, *a, **k)
    trinity.load = load
    r0 = portrait.render
    def render(parts, *a, **k):
        if _current[0] in EARS_NOT_EYES:
            parts = head_eyes_only(parts)
            STATS.append('%s pictures: eyes on the head bone only' % _current[0])
        return r0(parts, *a, **k)
    portrait.render = render


def install():
    import fixes4, skinbake, struct
    only = set(filter(None, os.environ.get('MEGAFIX_ONLY', '').split(',')))
    fixes4.FIXES.update({k: v for k, v in FIXES.items() if not only or v.__name__ in only})
    if getattr(skinbake, '_megafix', False):
        return
    skinbake._megafix = True
    run0 = skinbake.run
    def run(job, out_w, out_h):
        if _lerp[0]:
            job = bytearray(job)
            struct.pack_into('<I', job, 20, struct.unpack_from('<I', job, 20)[0] | 1024)
            old = skinbake.EXE
            skinbake.EXE = EXE_ART
            try:
                return run0(bytes(job), out_w, out_h)
            finally:
                skinbake.EXE = old
        return run0(job, out_w, out_h)
    skinbake.run = run
    bt0 = skinbake.bake_texture
    def bake_texture(mats, meshes, decode, target, log=None):
        _lerp[0] = bool(mats and mats[0].get('_mega_lerp'))
        try:
            return bt0(mats, meshes, decode, target, log)
        finally:
            _lerp[0] = False
    skinbake.bake_texture = bake_texture
