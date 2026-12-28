"""The materials of two of Scarlet's move models, for remat.py: Hard Press's plates and Dragon Cheer's tail.

The plates are bare metal without a colour picture: such a surface has no colour in a light of its own, it shows what is round it, times its base colour. Round it
is here the reflection picture that Sword gives its own steel, blurred the more the rougher the metal is; the plates' normal maps become a relief in grey. The tail
is not lit: its base colour and its rim. (The weapon of Ivy Cudgel and Malignant Chain's chain have colour pictures and stay as the first conversion made them.)"""
import numpy as np

import bntx
import matspec as ms
import movemodels
import trinity

MODELS = 'ew0912_press', 'ew0880_tail'
ROUGH = .5
STEEL = 'fxmt_3_steel201_base_a', 'ew677_df_chain01'


def blurred(a, times):
    for _ in range(times):
        a = (a + np.roll(a, 1, 0) + np.roll(a, -1, 0) + np.roll(a, 1, 1) + np.roll(a, -1, 1)) / 5
    return a


def relief(picture, height):
    """a normal map in light from above and the front, as grey round one half"""
    width, high, raw = bntx.decode(bntx.textures(movemodels.scarlet(picture))[0])
    n = np.frombuffer(raw, np.uint8).reshape(high, width, 4)[:, :, :2] / 127.5 - 1
    n = ms.shrink(n - n.reshape(-1, 2).mean(0), 256)
    return np.clip((1 + height * 4 * (.35 * -n[:, :, 0] + .55 * n[:, :, 1])) * .5, 0, 1)[:, :, None]


def metal(m, folder, base):
    """the light tables of a reflecting body: how much of its surroundings it shows"""
    picture = m['maps'].get('NormalMap')
    mirror = blurred(ms.shrink(ms.image(*STEEL)[:, :, :1], 128), 14)
    if m['floats']['Roughness'] >= ROUGH:
        mirror = blurred(mirror, 60)
    light = ms.enc(np.clip(.25 + 1.1 * np.meshgrid(np.linspace(0, 1, 64), np.linspace(0, 1, 4))[0], 0, 1))
    return dict(F=None, relief=relief(folder + picture, round(m['floats']['NormalHeight'], 3)) if picture else np.full((8, 8, 1), .5),
                mirror=mirror * base if picture else mirror, uv=np.c_[np.eye(2) * m['vec4']['UVScaleOffset'][0], np.zeros(2)],
                baked=dict(A=[np.repeat(light[:, :, None], 3, 2)], B=[], kA=1, kN=0, slope=None, size=(64, 4), step=1))


def spec(model):
    """{number of a material: what remat.rebuild wants}"""
    folder, out = 'effect/battle_ew/%s/%s/' % (model[:6], model), {}
    for number, m in enumerate(trinity.read_materials(movemodels.scarlet(folder + model + '.trmtr')).values()):
        base, edge = (ms.A3(*np.round(m['vec4'][name][:3], 3)) for name in ('BaseColor', 'RimColor'))
        out[number] = metal(m, folder, base) if m['floats'].get('Metallic') else dict(
            F=ms.rim(base, round(m['floats']['RimPower'], 3), m['floats']['RimIntensity'], edge, 9.))
    return out
