"""What Sword's own shaders do with the materials of the move models.

The formulas follow the programs inside the model shaders (nvsym.py folds those into expressions). Every number is the material's own, read by its
name; where a motion moves it, its track is read. Light is linear, the last step (display) is sRGB. In the formulas
    h   sat(.5 N.L + .5), with the relief map's normal where the material has one
    v   |N.V|, the mesh's own normal
    t   the picture's colour, linear: one channel of a grey picture, three of a coloured one
A material is {'F': f(h, v, t, frame) -> linear colour, 'tex': its picture, 'uv': rule, ...}; remat.py bakes it for the GameCube."""
import os

import numpy as np

import anmdump
import gmm

bntx, sword, ROM = gmm.bntx, gmm.sword, gmm.ROM
CLAMP = 0      # GX
NRM = 'fxmt_3_root_normal_y'      # a relief that many models share


def enc(x):
    x = np.clip(x, 0, 1)
    return np.where(x <= .0031308, 12.92 * x, 1.055 * np.power(np.maximum(x, 1e-9), 1 / 2.4) - .055)


def dec(x):
    x = np.clip(x, 0, 1)
    return np.where(x <= .04045, x / 12.92, np.power((x + .055) / 1.055, 2.4))


def tone(c):
    """a colour brighter than the screen can show: half clipped channel by channel as a film curve does (orange goes to yellow), half
    dimmed with its hue kept, and a little towards white; colours up to 1 stay as they are"""
    c = np.maximum(np.asarray(c, float), 0)
    m = c.max(-1, keepdims=True)
    k = np.where(m > 1, 1 / np.maximum(m, 1), 1.)
    o = .5 * np.minimum(c, 1) + .5 * c * k
    return np.where(m > 1, o + (1 - o) * .15 * (1 - k), c)


def sat(x):
    return np.clip(x, 0, 1)


def one(x):
    return np.asarray(x)[..., None]


def A3(*c):
    return np.array(c if len(c) > 1 else c * 3, float)


# pictures
IMAGES, MODELS = {}, {}


def image(name, folder):
    """a picture as the shader reads it: (h, w, 4) linear floats, the first row = v 0"""
    path = ROM + folder + '/' + name + '.bntx'
    path = path if os.path.exists(path) else gmm.find_bntx(name)
    if path not in IMAGES:
        with open(path, 'rb') as f:
            t = next(x for x in bntx.textures(f.read()) if x['name'] == name)
        if t['format'] == 'unknown_a01':      # (16 bits, one channel)
            w, h, raw = bntx.decode(dict(t, format='rg8'))
            q = np.frombuffer(raw, np.uint8).reshape(h, w, 4).astype(float)
            g = (q[:, :, 0] + 256 * q[:, :, 3]) / 65535.
            o = np.stack([g, g, g, np.ones_like(g)], 2)
        else:
            w, h, raw = bntx.decode(t)
            o = np.frombuffer(raw, np.uint8).reshape(h, w, 4) / 255.
            if t['srgb']:
                o = np.concatenate([dec(o[:, :, :3]), o[:, :, 3:]], 2)
        IMAGES[path] = o
    return IMAGES[path]


def shrink(a, n):
    """halved until neither side is over n (rows, columns even)"""
    while max(a.shape[:2]) > n:
        a = .25 * (a[0::2, 0::2] + a[1::2, 0::2] + a[0::2, 1::2] + a[1::2, 1::2])
    return a


def sample(img, u, v, clamp=False):
    """a picture at (u, v), linear filter"""
    H, W = img.shape[:2]
    x, y = u * W - .5, v * H - .5
    x0, y0 = np.floor(x).astype(int), np.floor(y).astype(int)
    fx, fy = (x - x0)[..., None], (y - y0)[..., None]
    at = (lambda k, n: np.clip(k, 0, n - 1)) if clamp else (lambda k, n: k % n)
    return ((img[at(y0, H), at(x0, W)] * (1 - fx) + img[at(y0, H), at(x0 + 1, W)] * fx) * (1 - fy)
            + (img[at(y0 + 1, H), at(x0, W)] * (1 - fx) + img[at(y0 + 1, H), at(x0 + 1, W)] * fx) * fy)


def table(name, folder):
    """a light table: the red of a picture's first row"""
    row = image(name, folder)[0, :, 0]
    n = len(row)
    return lambda x: np.interp(np.clip(x, 0, 1) * n - .5, np.arange(n), row)


def shade(h, S, LT, rng=1.):
    return S + (1 - S) * LT(np.asarray(h) / rng)[..., None]


def uvrule(su=1., sv=1., tu=0., tv=0., rot=0.):
    """Sword's texture coordinates (rot in degrees): the rows (a b c / d e f) that take a mesh's (u, v) to a picture's"""
    c, s = np.cos(np.radians(rot)), np.sin(np.radians(rot))
    return np.array([[c * su, -s * su, su * (.5 - .5 * c + .5 * s - tu)], [-s * sv, -c * sv, 1 - sv * (.5 - .5 * s - .5 * c - tv)]])


def FIXED(*c):
    return dict(col=np.array(c, float), fixed=True)


def TINTED(*c):
    return dict(col=np.array(c, float), fixed=False)


# a material's own numbers
def read(model):
    if model not in MODELS:
        with open(ROM + model + '/' + model + '.gfbmdl', 'rb') as f:
            MODELS[model] = sword.read_model(f.read())
    return MODELS[model]


def track(motion, material, key):
    """a number or colour of a material in every frame of a motion"""
    parts = anmdump.materials(motion)[2][material]
    v = np.array(next(parts[p][key][1] for p in ('values', 'vectors') if key in parts.get(p, {})), float)
    return v[:, 0] if v.shape[1] == 1 else v


class Own:
    """a material (without a name: the one that the model's meshes use). Its numbers come short, three digits of a colour and four of others."""
    def __init__(self, model, name=None):
        self.model = model
        self.name = name or read(model)['meshes'][0]['material']
        self.m = read(model)['materials'][self.name]

    def colour(self, key, places=4):
        return np.array([round(float('%.3g' % x), places) for x in self.m['colours'][key][:3]])

    def value(self, key, digits=4):
        return float('%.*g' % (digits, self.m['values'][key]))

    def picture(self, key):
        return next(v for k, v in self.m['maps'].items() if k.startswith(key))

    def image(self, key):
        return image(self.picture(key), self.model)

    def table(self, key='LightTableTex'):
        return table(self.picture(key), self.model)

    def uv(self, key='Tex01', **other):
        rule = {k: float('%.4g' % self.m['values'].get(key + long, d)) for k, long, d in (
            ('su', 'ScaleU', 1.), ('sv', 'ScaleV', 1.), ('tu', 'TranslateU', 0.), ('tv', 'TranslateV', 0.), ('rot', 'Rotate', 0.))}
        return uvrule(**{**rule, **other})

    def outline(self):
        on = self.m['switches']
        if on.get('NormalEdgeEnable') or on.get('OutLineIDEnable'):
            return (FIXED if on.get('OutLineColFixed') else TINTED)(*[round(x, 3) for x in self.m['colours']['OutLineCol'][:3]])

    def edge(self):
        """the rim's light over v; some materials turn it round, bright where one looks straight at them"""
        colour, power, strength = self.colour('FresnelColor'), self.value('FresnelPowerCol'), self.value('FresnelStrengthCol')
        turned = self.m['values'].get('Def0_OneMin1_FreCol')
        return lambda v: np.minimum(strength * one((v if turned else 1 - v) ** power), 1) * colour


SWORD = {}      # model -> function returning its materials, by name ('*': all)


def model(*names):
    def put(f):
        SWORD.update({n: (lambda n=n: f(n)) for n in names})
        return f
    return put


# hands, limbs and other plain bodies: a colour and a rim, no light at all
def rim(base, power, strength, colour, cap=1.):
    base, colour = A3(*np.atleast_1d(base)), A3(*np.atleast_1d(colour))
    return lambda h, v, t, f: base + np.minimum(strength * one(np.power(np.maximum(1 - v, 0), power)), cap) * colour


@model('ew462_handM', 'ew689_hand', 'ew511_hand', 'ew372_hand_right', 'ew372_hand_left', 'ew501_hand_left', 'ew501_hand_right', 'ew708_at_bone',
       'ew490_foot', 'ew359_hand_L')
def _(n):
    m = Own(n)
    return {'*': dict(F=rim(m.colour('ConstantColor01'), m.value('FresnelPowerCol'), m.value('FresnelStrengthCol'), m.colour('FresnelColor')),
                      outline=m.outline())}


@model('ew401_tail')
def _(n):      # (its motion holds other numbers than the model, the same ones all the time)
    m = Own(n)
    base, power, colour = (np.round(track(n, m.name, key)[0], 3) for key in ('ConstantColor01', 'FresnelPowerCol', 'FresnelColor'))
    return {'*': dict(F=rim(base, float(power), m.value('FresnelStrengthCol'), colour))}


# lit by a table: the body, a highlight by a second table, the rim
def lit(m, paint, width=None):
    """paint(light, t): the body's colour in that light"""
    S, LT, width = m.colour('Shadow_Color'), m.table(), width or m.value('ShadowRange')
    shine = 'HighLightTableTex' in m.m['maps'] and (m.table('HighLightTableTex'), m.value('HighLightRange'), m.colour('HighLight_Color'))
    edge = m.edge() if 'FresnelColor' in m.m['colours'] else None

    def F(h, v, t, f):
        x = paint(shade(h, S, LT, width), t)
        if shine:
            x = x + sat(one(shine[0](shine[1] * h)) * shine[2])
        return sat(x) + edge(v) if edge else sat(x)
    return F


def coloured(m, width=None, places=4):
    c = m.colour('ConstantColor01', places)
    return dict(F=lit(m, lambda light, t: light * c, width), outline=m.outline())


def pictured(m, channels=3):
    return dict(F=lit(m, lambda light, t: light * t), tex=m.image('Tex01')[:, :, :channels], uv=m.uv(), outline=m.outline())


@model('ew607_hands', 'ew811_whistle', 'ew616_floor')
def _(n):
    return {'*': coloured(Own(n))}


@model('ew415_at_cup01')
def _(n):      # (its picture is white all over)
    return {'*': coloured(Own(n), places=3)}


@model('ew438_whip')
def _(n):
    return {'*': coloured(Own(n), .7519)}


@model('fxm_ew587_lock_y')
def _(n):
    return {'ShaderfxShader2': coloured(Own(n, 'ShaderfxShader2')), 'ShaderfxShader1': dict(F=lambda h, v, t, f: 0 * one(h) * A3(1))}


@model('ew606_box01')
def _(n):
    def box(m):      # (its shadow table: the side away from the light is darker)
        body, TT, k = coloured(m), m.table('ShadowToonTable'), m.value('ShadowIntensity')
        return dict(body, F=lambda h, v, t, f: body['F'](h, v, t, f) * (1 - k + k * one(TT(h))))
    return {k: box(Own(n, k)) for k in ('sh_ribon01_sdw', 'sh_base_box_sdw')}


# ... with a relief map
@model('ew778_root', 'ew778_root_at')
def _(n):
    m = Own(n)
    uv = m.uv(sv=.5803) if n == 'ew778_root' else m.uv()
    return {'*': dict(F=lit(m, lambda light, t: light * t), const=m.colour('ConstantColor01'), nrm=m.picture('NormalMap'), uv=uv,
                      outline=m.outline())}


@model('ew452_hammer_k')
def _(n):      # (the program reads only the red of its coloured picture)
    m = Own(n)
    c = m.colour('ConstantColor01')
    return {'*': dict(pictured(m, 1), F=lit(m, lambda light, t: light * c * t), nrm=m.picture('NormalMap'))}


@model('fxm_ew561_tatami_y', 'ew747_nut_k')
def _(n):
    m = Own(n)
    return {'*': dict(pictured(m), nrm=m.picture('NormalMap'))}


def chain(m, again=False):
    p = dict(pictured(m, 1), nrm=m.picture('NormalMap'), outline=None)
    return dict(p, tex=dec(p['tex'])) if again else p


@model('ew677_df_chain01')
def _(n):
    return {'ShaderfxShader1': chain(Own(n, 'ShaderfxShader1')), 'ShaderfxShader2': coloured(Own(n, 'ShaderfxShader2'))}


@model('ew677_df_chain02')
def _(n):      # (the second chain's shader takes the picture to linear once more)
    return {'*': chain(Own(n), True)}


@model('ew753_line01')
def _(n):
    m = Own(n, 'sh_base02')
    mark, c = m.image('Tex02')[:, :, :3], m.colour('ConstantColor01')
    return {'sh_base01': coloured(Own(n, 'sh_base01')),
            'sh_base02': dict(pictured(m), tex=c + (mark - c) * mark[:, :, :1], nrm=m.picture('NormalMap'))}


# ... with a picture
@model('ew529_bullet03')
def _(n):
    m = Own(n)
    a, b = m.colour('ConstantColor02'), m.colour('ConstantColor01')
    return {'*': dict(pictured(m, 1), F=lit(m, lambda light, t: light * (a + (b - a) * t)), wrap=(CLAMP, CLAMP))}


@model('ew720_bullet_poke')
def _(n):
    return {'sh_base01': coloured(Own(n, 'sh_base01')), **{k: pictured(Own(n, k)) for k in ('sh_base02_tubu', 'sh_other01')}}


@model('ew525_tail')
def _(n):
    m = Own(n)
    glow, c, edge = m.value('AddTexColorScale') * m.colour('AddTex_BaseColor'), m.colour('Tex01_Multiply_Color'), m.edge()
    return {'*': dict(F=lambda h, v, t, f: glow + sat(c * t) + edge(v), tex=m.image('Tex01')[:, :, :1],
                      uv=m.uv(tu=m.value('Tex01TranslateU', 2)), outline=m.outline())}


# steel: the light, the vertex colour, dark clouds, and a reflection by the normal in view space
@model('ew544_giar', 'ew508_gear', 'ew674_gearA', 'ew674_gearB', 'ew798_roller')
def _(n):
    m = Own(n)
    LT, S, c = m.table(), m.colour('Shadow_Color'), m.colour('ConstantColor01')
    return {'*': dict(F=lambda h, v, t, f: shade(h, S, LT) * c * t, tex=1 - m.image('Tex02')[:, :, :1], uv=m.uv('Tex02'), vc=True,
                      sphere=m.image('SphereMap')[:, :, :1], outline=m.outline())}


# a picture and no light
@model('ew523_floor')
def _(n):
    m = Own(n)
    last, c = m.colour('LastConstantColor'), m.colour('ConstantColor01')
    return {'*': dict(F=lambda h, v, t, f: sat(last + sat(c * t)), tex=m.image('Tex01')[:, :, :1], uv=m.uv())}


@model('ew388_sporut')
def _(n):
    def leaf(m):
        c, i = m.colour('ConstantColor01'), m.image('Tex01')
        return dict(F=lambda h, v, t, f: sat(c * t), tex=i[:, :, :1], alpha=i[:, :, 3], uv=m.uv(), outline=m.outline())
    return {k: leaf(Own(n, k)) for k in ('leaf2', 'leaf')}


@model('fxm_ew816_bg_mori', 'fxm_ew816_tree')
def _(n):
    def wood(m):
        c, i = m.colour('Tex01_Multiply_Color'), m.image('Tex01')
        return dict(F=lambda h, v, t, f: sat(c * t), tex=i[:, :, :3], alpha=i[:, :, 3] if i[:, :, 3].min() < .9 else None, uv=uvrule(),
                    vc=n == 'fxm_ew816_bg_mori' and m.name != 'fxmt_ew816_bg_ki01')
    return {k: wood(Own(n, k)) for k in read(n)['materials']}


# two pictures
@model('ew529_bullet01')
def _(n):
    X = lambda a, b, t: a + (b - a) * one(t)
    m = Own(n, 'sh_base01')
    c, (T1, T2) = [m.colour('ConstantColor0%d' % k) for k in (1, 2, 3, 4)], [m.image(k)[:, :, 0] for k in ('Tex01', 'Tex02')]
    out = {'sh_base01': dict(F=lambda h, v, t, f: X(c[1], c[0], t[..., 0]), tex=one(T1), uv=uvrule(), uvover=uvrule(), over1=True,
                             over=np.concatenate([enc(X(c[3], c[2], T2)), one(T2)], 2))}
    # the wind lines: all their pictures lie on one coordinate (the second set, a strip of the first): one picture of them in that set
    m = Own(n, 'line_srash01')
    a, b, power = m.value('Tex01_Alpha'), m.value('Tex02_Alpha'), m.value('Alpha_Power')
    u, w = np.meshgrid((np.arange(256) + .5) / 256, (np.arange(512) + .5) / 512)
    me = next(q for q in read(n)['meshes'] if q['material'] == m.name)
    k = np.polyfit(np.array(me['uv1'], float)[:, 1], np.array(me['uv0'], float)[:, 1], 1)
    y = 1 - w
    t1, t2, mask = (sample(m.image(key)[:, :, :1], u, at)[:, :, 0] for key, at in (
        ('Tex01', 1 - (k[0] * y + k[1])), ('Tex02', 1 - m.value('Tex02ScaleV') * y), ('MaskTex', 1 - y)))
    rgb = b * one(t2 ** 2) * m.colour('ConstantColor03') + one((1 - b * t2) * t1) * m.colour('ConstantColor01')
    out['line_srash01'] = dict(F=lambda h, v, t, f: t, tex=sat(rgb).mean(2, keepdims=True), alpha=sat(sat(a * t1 + b * t2) ** power - mask),
                               uv=uvrule(), uv1=True, blend='alpha')
    return out


@model('ew447_df_grass01')
def _(n):
    m = Own(n, 'Leaf')
    c, i, blur = m.colour('ConstantColor01'), m.image('Tex01'), m.image('Tex02')[:, :, 0]
    leaf = dict(F=lambda h, v, t, f: sat(t * c), tex=i[:, :, :1], alpha=i[:, :, 3], uv=uvrule(), wrap=(CLAMP, CLAMP), blend='alpha', va=True,
                over=np.concatenate([enc(m.colour('ConstantColor03', 5) * one(blur)), one(blur)], 2), over1=True, overwrap=(CLAMP, CLAMP),
                uvover=m.uv('Tex02', sv=m.value('Tex02ScaleV', 5)))
    return {'Leaf': dict(leaf, track=[uvrule(tv=x) for x in track(n, 'Leaf', 'Tex01TranslateV')]), 'LeafBase': leaf}


@model('ew692_aura_fol')
def _(n):
    a, b = Own(n, 'sh_fol_nor'), Own(n, 'sh_fol_add')
    A, B = (lambda key: track(n, a.name, key)), (lambda key: track(n, b.name, key))
    T, F4, F6 = a.image('Tex01')[:, :, 0], a.image('Tex02')[:, :, 0], b.image('Tex02')[:, :, 0]
    a1, a2, a3 = a.colour('ConstantColor01'), a.colour('ConstantColor02'), a.colour('ConstantColor03')
    b1, b2, b3 = b.colour('ConstantColor01'), b.colour('ConstantColor02'), b.colour('ConstantColor03')
    glow, mean, two = b.value('Tex02ColorScale'), float(F6.mean()), b.value('Tex02ScaleV')
    X = lambda t: b2 + (b1 - b2) * t
    return {a.name: dict(F=lambda h, v, t, f: sat(a2 + (a1 - a2) * t), tex=one(T), alpha=sat(T), uv=uvrule(), wrap=(CLAMP, CLAMP), blend='alpha',
                         track=[uvrule(su=s, tu=u, tv=v) for s, u, v in zip(A('Tex01ScaleU'), A('Tex01TranslateU'), A('Tex01TranslateV'))],
                         over=np.concatenate([enc(one(F4) * a3), one(sat(a.value('Tex02ColorScale') * F4))], 2), uvover=uvrule(),
                         trackover=[uvrule(tu=u, tv=v) for u, v in zip(A('Tex02TranslateU'), A('Tex02TranslateV'))]),
            b.name: dict(F=lambda h, v, t, f: sat(X(t) + glow * mean * (mean * b3 - X(t))), tex=one(T), alpha=sat(T), uv=uvrule(), blend='alpha',
                         track=[uvrule(sv=s, tu=u) for s, u in zip(B('Tex01ScaleV'), B('Tex01TranslateU'))],
                         over=np.concatenate([np.ones(F6.shape + (3,)), one(F6)], 2), uvover=uvrule(sv=two),
                         trackover=[uvrule(sv=two, tv=v) for v in B('MaskTexTranslateV')], asub=True)}


@model('ew504_shell')
def _(n):
    m = Own(n)
    LT, HT, S, width, high = m.table(), m.table('HighLightTableTex'), m.colour('Shadow_Color'), m.value('ShadowRange'), m.value('HighLightRange')
    last, c, shine, strength = m.colour('LastConstantColor'), m.colour('Tex01_Multiply_Color'), m.colour('HighLight_Color'), m.value('FresnelStrengthCol')
    power, cloud, scale, wander, edge = (track(n, m.name, key) for key in ('FresnelPowerCol', 'FresnelDisTexIntensity', 'AddTexColorScale',
                                                                          'AddTexTranslateV', 'FresnelColor'))
    D = np.quantile(m.image('FresnelDisTex')[:, :, 0], (np.arange(24) + .5) / 24)
    A, low, top, full = m.image('AddTex')[:, :, :1], m.colour('AddTex_SubColor'), m.colour('AddTex_BaseColor'), m.value('AddTexColorScale')

    def F(h, v, t, f):
        k = min(int(f), len(power) - 1)
        x = np.maximum((1 - np.asarray(v))[..., None] * (1 + cloud[k] * (D - 1)), 0 if power[k] > 1e-3 else 1.)
        r = np.minimum(strength * np.power(np.maximum(x, 1e-6), power[k]), 1).mean(-1)      # (the rim's cloud: its mean over the cloud's values)
        return sat(last + sat(shade(h, S, LT, width) * c * t + sat(one(HT(high * np.asarray(h))) * shine)) + one(r) * edge[k])
    way = lambda x: np.array([[0, 0, 0.], [0, -1, 1 + x]])
    return {'*': dict(F=F, tex=m.image('Tex01')[:, :, :1], uv=uvrule(), frames=len(power), add=enc(full * A * (low + (top - low) * A)),
                      uvadd=way(0), trackadd=[way(x) for x in wander], kadd=enc(scale / full), outline=m.outline())}
