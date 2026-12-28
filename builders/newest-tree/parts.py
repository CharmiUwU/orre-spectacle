"""The parts of a look that its battle motions show and hide (open and folded wings, claws, closed eyes, Hisuian Goodra's
shell), as the games' own visibility tracks say. install() adds
  - after a model is read: each part's state in every motion it will use (mot['visibility'], which convert._sample_animations
    turns into material alpha tracks), parts never seen left out, alike parts merged into one mesh;
  - in switch2pkx.build: those parts drawn through their material's alpha.
Also Sword's scale flag (joint field 4: a joint is not scaled with its parent), which sword.read_model reads as 'visible'."""
import copy
import inspect
import sys

from visibility import gfbanm, tracm

GRID = 96
ARRAYS = ('positions', 'normals', 'uv0', 'uv1', 'colors', 'weights', 'tangents', 'binormals')


def _clips(read, names):
    """{clip: ({part: [shown per frame]}, frames)} of the clips that say anything"""
    out = {}
    for n in names:
        if n in out:
            continue
        try:
            out[n] = read(n)
        except Exception:
            out[n] = None
    return {k: v for k, v in out.items() if v and v[0]}


def _states(model, read):
    """the motions the slots use: [(motion, {part: [shown per frame]})], the idle first; None without any track"""
    import switch2pkx as S
    parsed, _slots, used = S._motions(model)
    name = {id(m): n for lst in model['motions'].values() for n, m in lst}
    used = [i for i in used if id(parsed[i]) in name]
    if not used:
        return None
    clips = _clips(read, [c for i in used for c in name[id(parsed[i])].split('+')])
    if not clips:
        return None
    out, rest = [], {}
    for i in used:
        mot = parsed[i]
        total = int(mot['frames']) + 1
        cs = name[id(mot)].split('+')
        known = sum(clips[c][1] for c in cs if c in clips)
        lost = [c for c in cs if c not in clips]
        n_lost = max(1, (total - known) // len(lost)) if lost else 0
        parts = {p for c in cs if c in clips for p in clips[c][0]}
        arr = {}
        for p in parts | set(rest):
            a = []
            for c in cs:
                t = clips.get(c)
                k = t[1] if t else n_lost
                a += t[0][p] if t and p in t[0] else [a[-1] if a else rest.get(p, True)] * k
            arr[p] = (a + [a[-1]] * total)[:total]
        if not out:                                                  # (a part a later motion does not name stays as the idle has it)
            rest = {p: a[0] for p, a in arr.items()}
        out.append((mot, arr))
    for mot, arr in out:
        for p in rest:
            arr.setdefault(p, [rest[p]] * (int(mot['frames']) + 1))
    every = {p for _m, a in out for p in a}
    for mot, arr in out:
        for p in every:
            arr.setdefault(p, [rest.get(p, True)] * (int(mot['frames']) + 1))
    return out


def _cells(mesh):
    """the squares of its picture a mesh uses"""
    s = set()
    uv = mesh.get('uv0') or []
    if not uv:
        return s
    for a, b, c in mesh['triangles']:
        if max(a, b, c) >= len(uv):
            continue
        A, B, D = uv[a], uv[b], uv[c]
        for x, y, z in ((1 / 3, 1 / 3, 1 / 3), (.8, .1, .1), (.1, .8, .1), (.1, .1, .8), (.45, .45, .1), (.45, .1, .45), (.1, .45, .45)):
            s.add((int((A[0] * x + B[0] * y + D[0] * z) * GRID) % GRID, int((A[1] * x + B[1] * y + D[1] * z) * GRID) % GRID))
    return s


def _merge(first, more):
    for m in more:
        n = len(first['positions'])
        for k in ARRAYS:
            if k in first:
                first[k] = list(first[k]) + list(m.get(k) or [])
        first['triangles'] = list(first['triangles']) + [(a + n, b + n, c + n) for a, b, c in m['triangles']]
        m['skip'] = True
        m['_appear'] = False
        m['triangles'] = []


def _alike(a, b):
    return all(bool(a.get(k)) == bool(b.get(k)) for k in ARRAYS)


def attach(model, read, part_of, texture_of):
    """gives the model's motions their parts' visibility and marks its meshes"""
    st = _states(model, read)
    if not st:
        return
    sig = {}
    for mesh in model['meshes']:
        p = part_of(mesh)
        seen = [a.get(p) for _m, a in st]
        if seen[0] is None:
            continue
        flat = [x for a in seen for x in a]
        if all(flat):
            mesh.pop('skip', None)
            continue
        if not any(flat):
            mesh['skip'] = True
            continue
        mesh.pop('skip', None)
        mesh['_appear'] = True
        mesh['_idle'] = any(seen[0])
        sig.setdefault((mesh['material'], tuple(tuple(a) for a in seen)), []).append(mesh)
    if not sig:
        return
    for group in sig.values():
        base = []
        for m in group:
            b = next((x for x in base if _alike(x, m)), None)
            if b:
                _merge(b, [m])
            else:
                base.append(m)
        group[:] = base
    hideable = set()
    for (_mat, seen), group in sig.items():
        for m in group:
            hideable.add(m['name'])
            for (mot, _a), a in zip(st, seen):
                mot.setdefault('visibility', {})[m['name']] = list(a)
    # (a part the idle hides that shares its skin with one it shows adds no shade of its own to it)
    shown = {}
    for mesh in model['meshes']:
        if not mesh.get('skip') and (not mesh.get('_appear') or mesh['_idle']):
            shown.setdefault(texture_of(mesh), set()).update(_cells(mesh))
    for group in sig.values():
        for m in group:
            if m['_idle']:
                continue
            own = shown.get(texture_of(m))
            c = _cells(m)
            if own and c and sum(1 for x in c if x in own) >= .8 * len(c):
                m['skip'] = True
    model['_hideable'] = hideable


# ---- in the file that is written ----
def _shows(mat, hide):
    if hide and mat is not None:
        if not mat.is_translucent:
            mat.is_translucent = True
        mat.fragment_blending = None
    return mat


def _vis_tracks(tracks, meshes):
    """copies of the parts' alpha tracks (0 shown, 1/255 hidden), a see-through part shown at its own alpha"""
    alpha = {m.id: (m.material.alpha if m.material else 1.0) for m in meshes}
    out = []
    for t in tracks:
        t = copy.deepcopy(t)
        a = alpha.get(t.material_mesh_name, 1.0)
        if a < .999:
            for k in t.alpha:
                if k.value <= 0.0:
                    k.value = (1.0 - a) / 255.0
        out.append(t)
    return out


def _kept_eyes(ids):
    """Sword's eye sheets move only on the meshes really built"""
    skins = sys.modules.get('skinbake')
    ctx = getattr(skins, '_eye_ctx', None) if skins else None
    if ctx and 'meshes' in ctx:
        ctx['meshes'] = {m: [i for i in l if i in ids] for m, l in ctx['meshes'].items()}


def _patch_build():
    """switch2pkx.build with the parts' tracks in it: eight places of its text"""
    import switch2pkx as S
    src = inspect.getsource(S.build)
    for a, b in (
            ("mesh.get('skip') or not mesh['triangles']", "(mesh.get('skip') and not mesh.get('_appear')) or not mesh['triangles']"),
            ("    if not reuse:\n        sampled, _mat_tracks,",
             "    hideable = {g[0] for g in geometry} & set(model.get('_hideable') or ())\n    _kept_eyes({g[2]['id'] for g in geometry})\n    if not reuse:\n        sampled, _mat_tracks,"),
            ("parsed, used, geometry, set(),", "parsed, used, geometry, hideable,"),
            ("material=_material(model['materials'].get(mat_name), textures, images, max_texture, log)",
             "material=_shows(_material(model['materials'].get(mat_name), textures, images, max_texture, log), mn in hideable)"),
            ("bone_fields, parsed, slot_actions, set())", "bone_fields, parsed, slot_actions, hideable)"),
            ("material_tracks=[]", "material_tracks=_vis_tracks(_mat_tracks.get(idx, []), meshes)"),
            ("'sampled': C._clone_sampled(sampled),", "'sampled': C._clone_sampled(sampled), 'vis': _mat_tracks,"),
            ("reuse['lengths'], reuse['timelines']", "reuse['lengths'], reuse['timelines']; _mat_tracks = reuse['vis']")):
        if src.count(a) != 1:
            raise RuntimeError('switch2pkx.build has changed: %d x %r' % (src.count(a), a))
        src = src.replace(a, b)
    S._shows, S._vis_tracks, S._kept_eyes = _shows, _vis_tracks, _kept_eyes
    exec(compile(src, S.__file__ + ' (parts)', 'exec'), S.__dict__)
    one = S.IRBoneAnimationSet
    S.IRBoneAnimationSet = lambda **k: one(**dict(k, material_tracks=S.C._merged(k.get('material_tracks') or [])))


# ---- where the games keep them ----
def _newer():
    """Scarlet, Legends: Arceus, Legends: Z-A: parts by their shape's name"""
    import trinity
    load = trinity.load

    def load_parts(fs, folder, model_id, max_texture=256, motion_names=None, layout=None, *a, **k):
        model = load(fs, folder, model_id, max_texture, motion_names, layout, *a, **k)
        raw = model.get('materials_raw') or {}

        def read(n):
            d = fs.read(folder + (layout['anm'] if layout else '') + '%s_%s.tracm' % (model_id, n))
            return tracm(d) if d else None

        def texture(mesh):
            m = (raw.get(mesh['material']) or {}).get('maps') or {}
            return (m.get('BaseColorMap'), m.get('LayerMaskMap')) if m.get('BaseColorMap') or m.get('LayerMaskMap') else mesh['material']
        attach(model, read, lambda m: m.get('shape'), texture)
        return model
    trinity.load = load_parts


def _sword():
    """Sword: parts by the joint their group hangs on"""
    import gfpak
    import skinbake
    import sword
    read_model, load, bake_with = sword.read_model, sword.load, skinbake._bake_with

    def flagged(data):
        model = read_model(data)
        for b in model['skeleton']:
            b['flags'] = 1 if b.get('visible') else 0
        return model

    def load_parts(pak_path, model_id, max_texture=256, shiny=False):
        model = load(pak_path, model_id, max_texture, shiny)
        pak = gfpak.GFPak(pak_path)
        bones = model['skeleton']

        def read(n):
            d = pak.read('bin/pokemon/%s/anm/%s_%s.gfbanm' % (model_id, model_id, n))
            return gfbanm(d) if d else None
        attach(model, read, lambda m: bones[m['bone']]['name'],
               lambda m: (model['materials'].get(m['material']) or {}).get('maps', {}).get('Col0Tex') or m['material'])
        return model
    sword.read_model, sword.load = flagged, load_parts
    skinbake._bake_with = lambda mats, meshes, *a, **k: bake_with(mats, [m for m in meshes if not m.get('skip')], *a, **k)


def install():
    import legs_fix
    _patch_build()
    _newer()
    _sword()
    # the hit reaction, drawn out by legs_fix: its parts follow the same timeline
    again = legs_fix.resampled

    def resampled(mot, skel, timeline):
        out = again(mot, skel, timeline)
        out['visibility'] = {n: [v[min(int(f), len(v) - 1)] for f in timeline] for n, v in (mot.get('visibility') or {}).items()}
        return out
    legs_fix.resampled = resampled
