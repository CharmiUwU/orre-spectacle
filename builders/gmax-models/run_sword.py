"""run_sword.py MODEL_ID OUT_DIR: one Sword/Shield Pokémon to the launcher's model folder files (switch2pkx)."""
import os, re, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sword, switch2pkx, bntx, gfpak


def materials(model):
    out = {}
    for name, m in model['materials'].items():
        v = m['values']
        albedo = m['maps'].get('Col0Tex')
        out[name] = {'albedo': albedo, 'wrap': m['wraps'].get('Col0Tex', (0, 0)),
                     'uv_transform': (v.get('ColorUVScaleU', 1.0) or 1.0, v.get('ColorUVScaleV', 1.0) or 1.0,
                                      v.get('ColorUVTranslateU', 0.0) or 0.0, v.get('ColorUVTranslateV', 0.0) or 0.0)}
    _fire(model, out)
    return out

def _fire(model, out):
    """Sword's fire and smoke (Centiskorch's flames, Galarian Weezing's smoke): PokeFire/PokeSmoke shaders. They have no
    colour texture (Col0Tex), so all of them came out as plain white shapes. The *CoreShader material is the flame's
    body: its colour is BaseColor0 and LayerColor0 (sword.read_model's colours) mixed by its Blend0Tex noise; the
    *MaskShader ones are screen masks the core draws through (their Mask0Texture is a few cut-out wisps), not a surface
    of their own, and are left out. So the core is drawn, opaque, in that mix. Off with SWORD_FIRE=off."""
    if os.environ.get('SWORD_FIRE') == 'off':
        return
    for n, m in model['materials'].items():
        if not m['shader'].startswith(('PokeFire', 'PokeSmoke')):
            continue
        if 'Core' not in m['shader']:
            out[n]['skip'] = True
            continue
        # (a smoke core (Galarian Weezing's SmokeCoreA-F) is the whole volume the game shows only through its masks'
        # few thin wisps (Sword's own icon: thin streams off the chimney tops); drawn solid it made clouds 2-3 times
        # the body, so smoke cores are left out. SWORD_CORE_SKIP: the names to leave out, a regular expression)
        if re.fullmatch(os.environ.get('SWORD_CORE_SKIP', 'Smoke.*'), n):
            out[n]['skip'] = True
            continue
        cols = m.get('colours', {})
        base = cols.get('BaseColor0', (1.0, 1.0, 1.0, 0.0))[:3]
        edge = cols.get('LayerColor0', base)[:3]
        tex = model['texture_data'].get(m['maps'].get('Blend0Tex'))
        if not tex:
            out[n].update(albedo=None, colour=base)
            continue
        px = tex['rgba']; w, h = tex['width'], tex['height']
        img = bytearray(w * h * 4)
        for i in range(w * h):
            f = px[i * 4] / 255.0
            for q in range(3):
                c = edge[q] + (base[q] - edge[q]) * f
                img[i * 4 + q] = int(255 * min(1.0, max(0.0, c)) ** (1 / 2.2) + 0.5)
            img[i * 4 + 3] = 255
        key = 'fire_%s_%s' % (m['maps'].get('Blend0Tex'), n)
        model['texture_data'][key] = {'name': key, 'width': w, 'height': h, 'rgba': bytes(img), 'source': tex.get('source')}
        v = m['values']
        out[n].update(albedo=key, wrap=m['wraps'].get('Blend0Tex', (0, 0)),
                      uv_transform=(v.get('Blend0UVScaleU', 1.0) or 1.0, v.get('Blend0UVScaleV', 1.0) or 1.0,
                                    v.get('Blend0UVTranslateU', 0.0) or 0.0, v.get('Blend0UVTranslateV', 0.0) or 0.0))

