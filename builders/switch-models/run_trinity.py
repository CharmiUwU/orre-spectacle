"""run_trinity.py GAME MODEL_ID OUT_DIR: one Scarlet / Legends Arceus / Z-A Pokémon to the launcher's model
folder files (switch2pkx). GAME is the extract folder name (scarlet, arceus, za); MODEL_ID e.g. pm1112_00_00"""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import trpfs, trinity, switch2pkx, gfpak



def materials(raw, keys):
    out = {}
    for name, m in raw.items():
        so = m['vec4'].get('UVScaleOffset', (1.0, 1.0, 0.0, 0.0))
        out[name] = {'albedo': keys.get(name), 'wrap': m.get('_wrap', (0, 0)),   # (mirrored halves: trinity._colour_wrap)
                     'uv_transform': (so[0] or 1.0, so[1] or 1.0, so[2], so[3]),
                     'translucent': (m.get('alpha_type') or 'Opaque').lower() not in ('opaque', 'cutout', 'alphatest', '')}
        # (an aura the games draw only through its displacement mask, as Rabsca's smoke round its ball: drawn as it is,
        # a solid black ball over the Pokémon)
        shader = m['shader'][0][0] if m['shader'] else ''
        if shader == 'Standard' and 'DisplacementMap' in m['maps'] and name.lower().split('_')[0] in ('smoke', 'effect'):
            out[name]['skip'] = True
    return out

def see_through(model, fs, folder, layout=None):
    """what the games draw see-through, made so (after materials()): glass ('Transparent' shader: Rabsca's ball) at its
    facing Fresnel alpha, kept between 0.35 and 0.85 (the games also refract it, which we cannot); and an aura drawn
    through its displacement mask (Rabsca's smoke, which materials() would drop) as its own colour with the mask as its
    alpha, at most 0.6. Returns the materials changed."""
    import bntx
    done = []
    for name, m in model['materials_raw'].items():
        mat = model['materials'].get(name)
        if mat is None:
            continue
        shader = m['shader'][0][0] if m['shader'] else ''
        if shader == 'Transparent':
            fa = m.get('floats', {}).get('FresnelAlphaMin', 1.0)
            mat['translucent'] = True
            mat['alpha'] = max(0.35, min(0.85, fa))
            mat['no_depth'] = os.environ.get('GLASS_DEPTH') == 'off'   # (opt-in experiment: glass writing no depth; the lit eyes did not need it)
            done.append('%s alpha %.2f' % (name, mat['alpha']))
        elif mat.get('skip') and 'DisplacementMap' in m['maps']:
            key = model['material_textures'].get(name)
            tex = model['texture_data'].get(key)
            n = m['maps']['DisplacementMap']
            if layout:
                n = layout['mdl'] + n
            raw = fs.read(folder + n)
            if not tex or not raw:
                continue
            t = bntx.textures(raw)[0]
            mw, mh, mpx = bntx.decode(t, max(tex['width'], tex['height']))
            glow = _aura_glow(m)
            top = 217 if glow else 153   # (a glowing aura is drawn denser: at most 0.85, the rest at most 0.6)
            def masked(tex):
                w, h = tex['width'], tex['height']
                px = bytearray(tex['rgba'])
                for y in range(h):
                    for x in range(w):
                        a = mpx[((y * mh // h) * mw + x * mw // w) * 4]
                        px[(y * w + x) * 4 + 3] = min(top, a * top // (110 if glow else 255))
                return dict(tex, rgba=px)
            model['texture_data'][key] = _tinted(masked(tex), glow)
            g = model.get('shiny_material_textures', {}).get(name)
            if g in model.get('shiny_texture_data', {}):
                model['shiny_texture_data'][g] = _tinted(masked(model['shiny_texture_data'][g]), glow)
            mat.pop('skip', None)
            mat['translucent'] = True
            done.append('%s through its mask%s' % (name, ' in its glow colour' if glow else ''))
    done += _unlit_masks(model, fs, folder, layout)
    return done

def _aura_glow(m):
    """an aura's glow colour: the strongest emission layer (EmissionColorLayerN times its intensity) that is not white,
    brought to full brightness. The games draw these auras mostly by their glow (Basculegion's spirits: a white layer
    under a red glow, pink-red in its picture); drawn by the white layer alone they came out grey. None if it has none"""
    if os.environ.get('AURA_GLOW') == 'off':
        return None
    best, top = None, 0.0
    for k in range(1, 6):
        c = m['vec4'].get('EmissionColorLayer%d' % k)
        i = m['floats'].get('EmissionIntensityLayer%d' % k, 0.0) or 0.0
        if not c or i <= 0 or tuple(round(x, 2) for x in c[:3]) == (1.0, 1.0, 1.0):
            continue
        s = max(c[:3]) * i
        if s > top:
            best, top = c[:3], s
    if not best or max(best) <= 0:
        return None
    mx = max(best)
    return tuple(trinity.to_srgb(x / mx) for x in best)

def _tinted(tex, glow, amount=0.85):
    if not glow:
        return tex
    px = bytearray(tex['rgba'])
    for i in range(0, len(px), 4):
        for q in range(3):
            px[i + q] = int(px[i + q] + (glow[q] - px[i + q]) * amount)
    return dict(tex, rgba=bytes(px))

def _unlit_masks(model, fs, folder, layout):
    """'Unlit' materials with no colour texture, only opacity masks (the Paradox Iron Pokémon's lit eyes: Iron Bundle's
    blue eyes): drawn as their BaseColor through OpacityMap (and OpacityMap1, the iris, brighter), see-through outside.
    Without it they had no texture and showed as nothing or a flat white shape. Off with UNLIT_EYES=off"""
    import bntx
    if os.environ.get('UNLIT_EYES') == 'off':
        return []
    done = []
    for name, m in model['materials_raw'].items():
        mat = model['materials'].get(name)
        shader = m['shader'][0][0] if m['shader'] else ''
        if mat is None or shader != 'Unlit' or m['maps'].get('BaseColorMap') or not m['maps'].get('OpacityMap'):
            continue
        def dec(n):
            raw = fs.read(folder + ((layout['mdl'] + n) if layout else n)) if n else None
            if not raw:
                return None
            t = bntx.textures(raw)[0]
            w, h, px = bntx.decode(t, 256)
            return {'width': w, 'height': h, 'rgba': px, 'source': (t['width'], t['height'], t['format'])}
        op, op1 = dec(m['maps']['OpacityMap']), dec(m['maps'].get('OpacityMap1'))
        if not op:
            continue
        c = m['vec4'].get('BaseColor', (1.0, 1.0, 1.0, 1.0))
        e = max(1.0, float(m['floats'].get('EmissionIntensity', 1.0) or 1.0))
        col = [min(1.0, c[q] * e) for q in range(3)]
        w, h = op['width'], op['height']
        px = bytearray(w * h * 4)
        for y in range(h):
            for x in range(w):
                i = (y * w + x) * 4
                a = op['rgba'][i]
                b = 0
                if op1:
                    b = op1['rgba'][((y * op1['height'] // h) * op1['width'] + x * op1['width'] // w) * 4]
                for q in range(3):
                    v = col[q] + (1.0 - col[q]) * (b / 255) * 0.6
                    px[i + q] = trinity.to_srgb(v)
                px[i + 3] = max(a, b)
        key = 'unlit_%s_%s' % (m['maps']['OpacityMap'].rsplit('.', 1)[0], name)
        tex = {'name': key, 'width': w, 'height': h, 'rgba': bytes(px), 'source': op['source']}
        model['texture_data'][key] = tex
        model.setdefault('material_textures', {})[name] = key
        if 'shiny_texture_data' in model:
            model['shiny_texture_data'][key] = dict(tex, name=key + '_rare')
            model.setdefault('shiny_material_textures', {})[name] = key
        mat['albedo'] = key
        mat['translucent'] = True
        mat['last'] = True
        # (the games draw these glowing on top of the visor around them, Iron Bundle's dark 'screen' layer; ours were
        # hidden behind it, only a faint grid showing: lifted out along their normals by 1% of the model's height)
        ys = [p[1] for me in model['meshes'] for p in me['positions']]
        lift = (max(ys) - min(ys)) * float(os.environ.get('UNLIT_LIFT', '0.01')) if ys else 0.0
        for me in model['meshes']:
            if me['material'] == name and me.get('normals'):
                me['positions'] = [tuple(p[q] + nn[q] * lift for q in range(3)) for p, nn in zip(me['positions'], me['normals'])]
        done.append('%s lit through its opacity mask' % name)
    return done

class PakFS:
    """Legends: Arceus: a Pokémon's files in its own GFPAK (bin/archive/pokemon/<id>.gfpak)"""
    def __init__(self, pak):
        self.p = gfpak.GFPak(pak)
    def read(self, path):
        try:
            return self.p.read(path)
        except Exception:
            return None

def fs_for(game, model_id=None):
    romfs = os.environ['ROM_'+game]
    if game == 'arceus':
        return PakFS(os.path.join(romfs, 'bin/archive/pokemon/%s.gfpak' % model_id))
    return trpfs.FS(os.path.join(romfs, 'arc'))

def where(game, model_id):
    """(folder, layout) of a model's files"""
    if game == 'arceus':
        return 'bin/pokemon/%s/%s/' % (model_id[:6], model_id), {'mdl': 'mdl/', 'anm': 'anm/'}
    if game == 'za':
        return 'ik_pokemon/data/%s/%s/' % (model_id[:6], model_id), None
    return 'pokemon/data/%s/%s/' % (model_id[:6], model_id), None
