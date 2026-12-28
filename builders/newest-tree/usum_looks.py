"""Looks from Ultra Sun: fifteen Pokemon that no game of the Switch has, Castform's weathers and Ultra Necrozma. The shared
converter makes them; put right here, before it samples the clips, is what the battle clips of that game leave open:
  - blows: Clamperl and Castform have one move clip; their blow takes one the same game plays when they are petted;
  - faints: flyers and swimmers end theirs in the air, where the game takes them away: they fall and end lying (ground_faint).
    Clamperl has none: it reels as in its hurt clip and shuts its shell for good;
  - the points of the body where attacks start and land (points), on joints of their own at the end of the skeleton;
  - Ledyba's hind wings solid, Ledian's eyes dark as it faints, rainy Castform's face clear behind its water, Ultra Necrozma's
    armour dark when its light goes out;
  - colours: the converter multiplies every picture's colourfulness by 1.5. Beside the looks of the Switch that is neon:
    1.25 here, and 1 (the game's own) for the shinies."""
import struct

import numpy as np

BLOW = {366: (5, 9), 351: (5, 12)}                                   # (number: file of its nine, clip)
FALL = {22, 165, 166, 277, 351, 367, 368}                            # (their own faint ends in the air)
FLAT = {22}                                                          # (lies on its belly with the wings spread level, as in its flattest glide)
EYES = {366: {'eye_left': ('Head', (3.3, 18.5, 4.0)), 'eye_right': ('Head', (-3.3, 18.5, 4.0))}}     # (cm, in the idle's first frame: Clamperl's are painted on)
BREAST = {22}                                                        # (the neck reaches far before the body: struck on the breast, not on the beak)
LEFT_HAND = {166, 277}                                               # (the left hand strikes in the blow, where the engine looks for the right one)
SOLID = {165: ('BodyRediba_Wing',)}                                  # (sheets of one pale blue whose only transparency is a constant, .447)
DIM = {166: ('Bug',)}
VEIL = {'BodyAPowalenNon': .36}
ARMOUR = ('BodyB01', 'BodyB02Vco')
FORMS = {'19-female': 'female', '20-female': 'female', '165-female': 'female', '166-female': 'female',
         '351-1': 'sunny-form', '351-2': 'rainy-form', '351-3': 'snowy-form', '800-3': 'ultra-necrozma'}
SAME = {'351-1', '351-2', '351-3'}                                   # (the weathers' shinies are the normal ones, colours and all)
LOOK = {}


# ---- a motion of that game on every frame ----
def continuous(R):
    """turns that never jump by a full turn or to the other reading of the same turn"""
    R = R.copy()
    two = 2 * np.pi
    for f in range(1, len(R)):
        p = R[f - 1]
        a = R[f]
        b = np.stack([a[:, 0] + np.pi, np.pi - a[:, 1], a[:, 2] + np.pi], 1)
        a = a - two * np.round((a - p) / two)
        b = b - two * np.round((b - p) / two)
        R[f] = np.where((np.abs(b - p).sum(1) < np.abs(a - p).sum(1) - 1e-9)[:, None], b, a)
    return R


def arrays(rig, mot):
    """a motion on every frame as a Clip, its curves and axis turns worked out as the converter does"""
    import gfmotion
    from ground_rig import Clip
    n = int(mot['frames']) + 1
    tl = [float(f) for f in range(n)]
    ev = gfmotion.evaluate_timeline
    S = np.repeat(rig.bs[None], n, 0)
    R = np.repeat(rig.br[None], n, 0)
    T = np.repeat(rig.bt[None], n, 0)
    named = np.zeros((len(rig.names), 3), bool)
    for nm, mb in mot['bones'].items():
        i = rig.at.get(nm)
        if i is None:
            continue
        t = mb['tracks']
        for c in range(3):
            if t[c]:
                S[:, i, c] = ev(t[c], tl, rig.bs[i, c])
                named[i, 0] = True
            if t[6 + c]:
                T[:, i, c] = ev(t[6 + c], tl, rig.bt[i, c])
                named[i, 2] = True
        if t[3] or t[4] or t[5]:
            named[i, 1] = True
            if mb['is_axis_angle']:
                R[:, i] = [gfmotion.axis_angle_to_euler_xyz(*q) for q in zip(*(ev(t[3 + c], tl, 0.0) for c in range(3)))]
            else:
                R[:, i] = np.stack([ev(t[3 + c], tl, rig.br[i, c]) for c in range(3)], 1)
    return Clip(S, continuous(R), T, named)


def _meshes(gf):
    return [dict(name=m['name'], material=sm['name'], positions=sm['positions'], weights=sm['weights'], triangles=sm['triangles'])
            for m in gf['meshes'] for sm in m['submeshes']]


def rig_of(gf):
    from ground_rig import Rig
    return Rig(dict(skeleton=gf['skeleton'], meshes=_meshes(gf), materials={}))


def retime(mot, src):
    """what a motion holds beside its joints (hidden parts, sliding faces, colours), taken at the frames `src`"""
    import gfmotion
    n = int(mot['frames']) + 1
    near = np.clip(np.round(src).astype(int), 0, n - 1)
    ev = gfmotion.evaluate_track
    out = {'visibility': {k: [v[min(int(f), len(v) - 1)] for f in near] for k, v in mot['visibility'].items() if v}}
    for key in ('uv', 'constants'):
        out[key] = {m: {u: [([(i, float(ev(t, float(f), 0.0)), 0.0) for i, f in enumerate(near)] if t else []) for t in ch] for u, ch in us.items()}
                    for m, us in mot[key].items()}
    return out


# ---- faints ----
def shut_for_good(rig, idle, hurt, close):
    """Clamperl: thrown open by the last hit, it reels, then the shell falls shut and stays so"""
    from ground_faint import blend, ease, take
    F = 58
    k = np.arange(F)
    a = take(hurt, np.interp(k, [0, 5, 22, F], [3, 3.5, 9, 9]), rig.parent)
    a = blend(take(idle, np.zeros(F)), a, ease(k / 6.))
    b = take(close, np.interp(k, [0, 20, 24, 27, 29, F], [10, 10, 10, 12, 13, 13]), rig.parent)
    c = blend(a, b, ease((k - 17) / 7.))
    return blend(c, take(close, np.full(F, 37.)), ease((k - 29) / 5.)), np.zeros(F), 34


def flattest(rig, parsed):
    """the pose of all its clips in which it is lowest from top to bottom"""
    from ground_faint import take
    best = None
    for m in parsed.values():
        if not m['bones'] or len(m['bones']) < 10:
            continue
        c = arrays(rig, m)
        y = np.ptp(rig.points(c)[:, :, 1], axis=1)
        f = int(y.argmin())
        if best is None or y[f] < best[0]:
            best = (float(y[f]), f, c)
    return take(best[2], [best[1]])


def faint(gf, parsed, number):
    """the new faint in parsed[17] -> seconds at which it lies still"""
    import ground_faint
    from ground_rig import tracks
    rig = rig_of(gf)
    idle = arrays(rig, parsed[0])
    own_mot = parsed[17]
    if number == 366:
        c, src, rest = shut_for_good(rig, idle, arrays(rig, parsed[16]), arrays(rig, parsed[8]))
        c = ground_faint.raised(rig, c, -rig.points(c)[:, :, 1].min(1))
        out = tracks(rig, c)
        out.update(retime(parsed[0], src))
    else:
        look = ground_faint.Look(rig, idle, arrays(rig, own_mot), own_mot, {}, None, flies=True, ways=None,
                                 folded=flattest(rig, parsed) if number in FLAT else None, stiff=1.0)
        made = ground_faint.build(look)
        c, src, rest = made.clip, made.src, made.rest
        out = tracks(rig, c)
        out.update(retime(own_mot, src))
    if number in DIM and own_mot.get('constants'):
        # (the eyes' darkening runs over the whole of the game's own clip: here over the whole fall, done when it lies still)
        out['constants'] = retime(own_mot, np.interp(np.arange(c.n), [0, max(1, int(rest))], [0, int(own_mot['frames'])]))['constants']
    out.setdefault('constants', {})
    out.setdefault('uv', {})
    parsed[17] = out
    return rest / 30.0 + .1


# ---- the points of the body ----
def add_points(gf, parsed, number):
    """joints for them at the end of the skeleton -> {point: joint's name}"""
    import points
    rig = rig_of(gf)
    c = arrays(rig, parsed[0])
    rest = rig.world(c.S[:1], c.R[:1], c.T[:1])[0]

    class Body(points.Body):
        def _rest(self, model):
            return rest

    def hidden(name):
        v = parsed[0]['visibility'].get(name)
        return bool(v) and not v[0]
    model = dict(skeleton=gf['skeleton'], materials={}, meshes=[m for m in _meshes(gf) if not hidden(m['name'])])
    for m in model['meshes']:
        if m['material'] == 'Bug':                                   # (Ledian's eyes)
            m['material'] = 'Eye'
    body = Body(model)
    q = points.Places(body, {}, sure=False)
    names = [x['name'] for x in gf['skeleton']]
    at = q.all()
    lips = np.zeros(len(body.P), bool)
    for x in body.parts:
        if x['material'].lower() == 'mouth':
            lips[x['a']:x['b']] = x['used']
    if lips.any() and (at['mouth'][2] != 'lips' or number == 366):
        # (a mouth without a jaw is a patch of its own on these models: its front. Clamperl's jaw joint is the hinge of its shell)
        v = q.idle[lips]
        mid = (v.min(0) + v.max(0)) / 2
        f = v[np.argsort(-v[:, 2] + .3 * np.abs(v[:, 0] - mid[0]))[:4]].mean(0)
        new = q.in_idle(np.array([mid[0], mid[1], f[2]]), names.index('Head'), 'mouth patch')
        was = at['mouth']
        for k in ('mouth', 'tongue', 'shot', 'hand_left', 'hand_right'):
            if k == 'mouth' or np.abs(q.posed(at[k], rest) - q.posed(was, rest)).max() < 1e-3:
                at[k] = new[:2] + (at[k][2] if k != 'mouth' else new[2],)
    for k, place in EYES.get(number, {}).items():
        at[k] = q.in_idle(np.array(place[1], float), names.index(place[0]), 'by hand')
    if number in BREAST:
        M = q.skin(q.under([names.index('Spine')], r'neck|head|jaw|arm|shoulder|wing|feeler|finger|tail|thigh|leg|foot|toe'))
        v = q.idle[M]
        c = q.posed(at['center'], rest)
        g = v[(np.abs(v[:, 0] - c[0]) < .05 * q.H) & (np.abs(v[:, 1] - c[1]) < .06 * q.H)]
        at['chest'] = q.in_idle(g[g[:, 2].argmax()], names.index('Spine'), 'breast')
    have, out = {}, {}
    for k, (i, off, _how) in at.items():
        off = np.asarray(off, float)
        key = (i,) + tuple(np.round(off, 2))
        if key not in have:
            m = body.rest[i][:, :3]
            m = m / np.maximum(np.linalg.norm(m, axis=0), 1e-9)
            u, _s, v = np.linalg.svd(m)
            r = u @ v
            if np.linalg.det(r) < 0:
                r = np.eye(3)
            have[key] = 'pt_' + k
            gf['skeleton'].append(dict(name=have[key], parent=names[i], scale=(1.0, 1.0, 1.0), rotation=tuple(float(x) for x in points.matrix_euler(r.T)),
                                       translation=tuple(float(x) for x in off), flags=0))
        out[k] = have[key]
    return out


def put_points(data, names, at, number):
    """the maps of a finished file's sections, one a motion, name those joints"""
    import points
    data = bytearray(data)
    o, n = points.sections_at(data)
    for i in range(n):
        m = {e: at[points.TAKES.get(e, e)] for e in points.ENTRIES if points.TAKES.get(e, e) in at}
        if i in points.BLOWS and number in LEFT_HAND:
            m['hand_left'], m['hand_right'] = m['hand_right'], m['hand_left']
        for e, name in m.items():
            struct.pack_into('>i', data, o + 0xD0 * i + 0x4C + 4 * points.ENTRIES.index(e), names.index(name))
    return bytes(data)


# ---- materials ----
def solid(gf, number):
    """insects' wings are drawn solid, as the games of the Switch and Ledian's own are. The colour stays the game's"""
    for m in gf['materials']:
        if m['name'] in SOLID.get(number, ()):
            m['diffuse'] = tuple(m['diffuse'][:3]) + (1.0,)
            m['constants'] = [tuple(c[:3]) + (1.0,) if k == 2 else c for k, c in enumerate(m['constants'])]
            m.update(blend_enabled=False, blend_src=1, blend_dst=0, alpha_test=False, alpha_func=0, alpha_ref=0, depth_write=True, render_layer=0)


def veil(gf):
    """Rainy Castform's drop is two sheets: its far wall, solid, and its near one over the ball with the face. The near one's
    strength is (.52 + how much the place turns away from the eye) x .62 in the game's own mixing stages: .32 in the middle,
    over the face, and .62 only at the rim, where the solid wall is behind it anyway. The converter takes .62 all over, which
    leaves the face pale; here the middle's with a little of the rim"""
    for m in gf['materials']:
        if m['name'] in VEIL:
            i = m['constant_of'][4]
            if abs(m['constants'][i][3] - .62) > .01:
                raise ValueError('Castform\'s water is not what it was: %s' % (m['constants'][i],))
            m['constants'] = [tuple(c[:3]) + (VEIL[m['name']],) if j == i else c for j, c in enumerate(m['constants'])]


def dim(C, parsed, used, geometry, tracks, timelines):
    """Ledian cannot shut its eyes: as it faints the game darkens them instead (the constant their picture is multiplied by goes
    from 1 to .5 there and is 1 in every other clip). The same here, as the colour of the eyes' part, keyed in every motion so
    that it is whole again in the next one. (The exporter multiplies colours by 255, the file holds 0 to 1: divided here)"""
    import gfmotion
    for _mesh, mat, fields in geometry:
        if mat not in DIM.get(LOOK['number'], ()):
            continue
        for q in used:
            ch = (parsed[q].get('constants') or {}).get(mat, {}).get(3)
            n = len(timelines[q])
            v = [[gfmotion.evaluate_track(ch[k], f, 1.0) if ch else 1.0 for f in timelines[q]] for k in range(3)]
            keys = [[C.IRKeyframe(frame=float(f), value=min(1.0, max(0.0, c[f])) / 255.0, interpolation=C.Interpolation.LINEAR)
                     for f in range(n) if f in (0, n - 1) or f % 4 == 0 and max(c) - min(c) > .01] for c in v]
            tracks[q] = list(tracks.get(q, [])) + [C.IRMaterialTrack(material_mesh_name=fields['id'], diffuse_r=keys[0], diffuse_g=keys[1], diffuse_b=keys[2],
                                                                     loop=q in C.IDLE_SLOTS)]


# ---- over the converter ----
def install(C):
    """C: the shared converter (convert.py). LOOK says which look it is making"""
    import rom3ds
    K = rom3ds.Rom3DS
    read, stand, sample, material, make = K.read_pokemon_slot, C._stand_on_floor, C._sample_animations, C._material_of, C.build
    keep = C.FAINT_HIT, C.FAINT_END

    def read_pokemon_slot(self, national, form=0, female=False):
        s = read(self, national, form, female)
        m = s['battle_motions'] = list(s['battle_motions'])
        if national in BLOW and not m[8]:
            k, i = BLOW[national]
            g = self.garc('/a/0/9/4')
            for slot in (s['asset_slot'], read(self, national, 0)['asset_slot']):       # (Castform's weathers have no such clips of their own; the joints are the same)
                P = rom3ds.parse_mini(g.get_entry(slot * 9 + 1 + k))
                if P and len(P[1]) > i and P[1][i]:
                    m[8] = P[1][i]
                    break
        if national == 366 and not m[17]:
            m[17] = m[16]
        return s

    def on_floor(gf, parsed, box, log):
        r = stand(gf, parsed, box, log)
        C.FAINT_HIT, C.FAINT_END = keep
        number = LOOK['number']
        solid(gf, number)
        veil(gf)
        if (number in FALL or number == 366) and 17 in parsed:
            lie = faint(gf, parsed, number)
            C.FAINT_HIT, C.FAINT_END = max(keep[0], lie + 76 / 60.), max(keep[1], lie + 99 / 60.)
        LOOK['points'] = add_points(gf, parsed, number)
        return r

    def sample_animations(gf_skel, order, bone_fields, unique_names, parsed, used, geometry, *a, **k):
        out = sample(gf_skel, order, bone_fields, unique_names, parsed, used, geometry, *a, **k)
        dim(C, parsed, used, geometry, out[1], out[3])
        return out

    def material_of(gf_mat, *a, **k):
        m = material(gf_mat, *a, **k)
        if gf_mat and gf_mat['name'] in DIM.get(LOOK['number'], ()):
            m.texture_layers[0].color_blend = C.LayerBlendMode.MULTIPLY   # (picture x the part's own colour, white at rest: the same picture, but the colour can now be moved)
        return m

    def build(*a, **k):
        out, made = make(*a, **k)
        if made:
            LOOK['names'] = list(made['unique_names'])
        return put_points(out, LOOK['names'], LOOK['points'], LOOK['number']), made
    K.read_pokemon_slot, C._stand_on_floor, C._sample_animations, C._material_of, C.build = read_pokemon_slot, on_floor, sample_animations, material_of, build


def install_dark(C):
    """Ultra Necrozma's armour is mixed from a dark picture and a glowing one by constant colours that the motions move: gold in
    every battle motion, near black from the frame of the faint on in which the glowing body vanishes. The converter bakes the
    idle's mix alone, so the pieces on the floor stayed gold. Here both mixes are baked, one above the other in one picture; the
    parts' coordinates read the lower half, and the faint steps to the other, as the eyes' sheets are stepped"""
    import gfmotion
    bake, image, sample = C._baked_texture, C._make_ir_image, C._sample_animations
    now = {}

    def baked_texture(gf_mat, regs, tex_dict, max_size, base, sets):
        a = bake(gf_mat, regs, tex_dict, max_size, base, sets)
        ch = now.get('constants', {}).get(gf_mat['name']) if gf_mat and gf_mat['name'] in ARMOUR and 'prismdragon_neon' in gf_mat['shader'].lower() else None
        if not ch:
            return a
        ks = list(gf_mat['constants'])
        for i, cc in ch.items():
            ks[i] = tuple(gfmotion.evaluate_track(cc[k], now['last'], ks[i][k]) for k in range(4))
        b = bake(dict(gf_mat, constants=ks), regs, tex_dict, max_size, base, sets)
        return dict(a, height=2 * a['height'], rgba_flipped=bytearray(a['rgba_flipped']) + bytearray(b['rgba_flipped']), two=True)

    def make_ir_image(tex, number, max_size, *r, **k):
        return image(tex, number, 2 * max_size if tex.get('two') else max_size, *r, **k)

    def sample_animations(gf_skel, order, bone_fields, unique_names, parsed, used, geometry, *r, **k):
        out = sample(gf_skel, order, bone_fields, unique_names, parsed, used, geometry, *r, **k)
        end = parsed[17]
        ch = {n: c for n, c in end['constants'].items() if n in ARMOUR}
        last = int(end['frames'])

        def mix(f):
            return [round(gfmotion.evaluate_track(c[k], f, 0.0), 3) for n in ARMOUR for _i, c in sorted(ch[n].items()) for k in range(4)]

        def far(a, b):
            return sum(abs(x - y) for x, y in zip(mix(a), mix(b)))
        at = next(f for f in range(last + 1) if far(f, last) < .5 * far(0, last))       # (the frame its light goes out)
        now.update(constants=ch, last=last)
        for _mesh, mat, fields in geometry:
            if mat not in ARMOUR:
                continue
            uv = fields['uv_layers'][0].uvs
            if min(t[1] for t in uv) < -.0001 or max(t[1] for t in uv) > 1.0001:
                raise ValueError('Ultra Necrozma\'s armour reads past its picture')
            uv[:] = [(t[0], t[1] * .5) + tuple(t[2:]) for t in uv]
            for q in used:
                n = len(out[3][q])
                step = next((i for i, f in enumerate(out[3][q]) if f >= at), n) if q == 17 else n
                v = [(0, 0.0)] + ([(step, .5), (n - 1, .5)] if step < n else [(n - 1, 0.0)])
                move = C.IRTextureUVTrack(texture_index=0, translation_u=C._uv_keys([(0, 0.0), (n - 1, 0.0)]), translation_v=C._uv_keys(v))
                out[1][q] = list(out[1].get(q, [])) + [C.IRMaterialTrack(material_mesh_name=fields['id'], loop=q in C.IDLE_SLOTS, texture_uv_tracks=[move])]
        return out
    C._baked_texture, C._make_ir_image, C._sample_animations = baked_texture, make_ir_image, sample_animations


def convert(rom, model):
    """model: '19', '19-female', '351-1' (a form's number) -> the two files, normal and shiny"""
    import colour
    import convert as C
    import rom3ds
    number, _, form = model.partition('-')
    LOOK.clear()
    LOOK['number'] = number = int(number)
    strength = [1.25, 1.25 if model in SAME else 1.0]
    if number == 800:
        install_dark(C)
        strength = [colour.CHROMA] * 2                               # (as the first edition's other looks of the same Pokemon)
    else:
        install(C)
    build = C.build

    def coloured(*a, **k):
        colour.CHROMA = strength[1 if k.get('reuse') else 0]
        return build(*a, **k)
    C.build = coloured
    slot = rom3ds.Rom3DS(rom).read_pokemon_slot(number, int(form) if form.isdigit() else 0, form == 'female')
    name = '%d_%s' % (number, FORMS[model]) if form else str(number)
    return C.convert_pair(slot, name, name + '_rare', log=lambda *a: None, bake=number >= 722)
