"""The materials of the models in the Max and G-Max Moves, by the formulas of Sword's own model shaders.

The words are those of builders/attack-models/matspec.py: h the light, v how much the surface faces us, t the picture's colour. Every number
is the material's own, moved by the model's motion and by the script's colour commands; where they move, a material gets one light picture for
every second tick."""
import hashlib

import numpy as np

import anmdump
from matspec import A3, FIXED, NRM, TINTED, enc, image, one, read, sample, sat, shade, table, uvrule


class Look:
    """the materials of one model for the ticks of one object of a script"""

    def __init__(self, name, ticks):
        self.name, self.ticks, self.model = name, ticks, read(name)
        self.materials = self.model['materials']
        self.rows = {}                          # (material, parameter): its value on every tick

    def own(self, material, key):
        m = self.materials[material]
        if key in m['values']:
            return np.array([m['values'][key]], float)
        return np.array(m['colours'][key][:3], float)

    def motion(self, name, frames):
        """what a motion moves of the materials; frames: the motion's frame (60 a second) on every tick"""
        _, fps, moved = anmdump.materials(name)
        for material, parts in moved.items():
            if material not in self.materials:
                continue
            for part in ('values', 'vectors'):
                for key, (_, v) in parts.get(part, {}).items():
                    if v is None:
                        continue
                    v = np.array(v, float).reshape(len(v), -1)
                    q = np.clip(np.asarray(frames) * fps / 60., 0, len(v) - 1)
                    i = q.astype(int)
                    j = np.minimum(i + 1, len(v) - 1)
                    self.rows[material, key] = v[i] * (1 - (q - i))[:, None] + v[j] * (q - i)[:, None]

    def command(self, material, key, first, last, v):
        """the script moves a value from what it is to v, from one of the object's ticks to another. Some scripts name what a model has not"""
        if material not in self.materials or not any(key in self.materials[material][part] for part in ('values', 'colours')):
            return
        r = self.rows.get((material, key))
        r = np.repeat(self.own(material, key)[None], self.ticks, 0) if r is None else r.copy()
        ticks = np.arange(self.ticks)
        k = np.clip((ticks - first) / float(last - first), 0, 1) if last > first else (ticks >= first).astype(float)
        i = min(max(first, 0), self.ticks - 1)
        self.rows[material, key] = np.where((ticks >= first)[:, None], r[i] + (np.array(v, float) - r[i]) * k[:, None], r)

    def __call__(self, material, key):
        """a function: tick -> the number or the colour"""
        r, own = self.rows.get((material, key)), self.own(material, key)
        if r is None:
            return lambda tick: own if len(own) > 1 else own[0]
        return lambda tick: r[min(tick, self.ticks - 1)] if r.shape[1] > 1 else r[min(tick, self.ticks - 1)][0]

    def digest(self):
        """equal for two objects that are coloured in the same way"""
        rows = [(k, np.round(r, 5).tobytes()) for k, r in sorted(self.rows.items()) if np.abs(r - self.own(*k)).max() > 1e-6]
        return hashlib.sha1(repr(rows).encode()).hexdigest()

    def lit(self, material, spec, still=(64, 64), moving=(32, 32)):
        """a material with the size of its light picture, and how many of them"""
        moves = any(m == material and np.abs(r - r[0]).max() > 1e-6 for (m, _), r in self.rows.items())
        spec['grid'] = moving if moves else still
        if moves:
            spec['frames'], spec['step'] = self.ticks, 2
        return spec


def rim(look, material):
    """the light at the edges: min(strength (1 - v)^power, 1) x colour"""
    power, strength, colour = (look(material, key) for key in ('FresnelPowerCol', 'FresnelStrengthCol', 'FresnelColor'))
    return lambda v, f: np.minimum(strength(f) * one(np.power(np.maximum(1 - v, 0), power(f))), 1) * colour(f)


# -------------------------------------------------------------------- pictures put together from several
def grid(w, h):
    return np.meshgrid((np.arange(w) + .5) / w, (np.arange(h) + .5) / h)


def channel(img, rule, u, v, mirrored=False, k=0):
    """one channel of a picture where a rule of texture coordinates takes the mesh's (u, v)"""
    x = rule[0][0] * u + rule[0][1] * v + rule[0][2]
    y = rule[1][0] * u + rule[1][1] * v + rule[1][2]
    if mirrored:
        x, y = (np.where(q > 1, 2 - q, q) for q in (np.mod(x, 2.), np.mod(y, 2.)))
    return sample(img[:, :, k:k + 1], x, y, clamp=mirrored)[..., 0]


def three_colours(t1, t2, c1, c2, c3):
    """two colours by the first picture, the third by the second"""
    x = A3(*c2) + one(t1) * (A3(*c1) - A3(*c2))
    return x + one(t2) * (one(t2) * A3(*c3) - x)


def unwrapped(at, values, triangles, n):
    """values of a mesh's corners spread over the unit square of its second coordinates: (n, n, how many values)"""
    out, on = np.zeros((n, n, values.shape[1])), np.zeros((n, n), bool)
    for t in triangles:
        p = at[t] * n - .5
        lo = np.maximum(np.floor(p.min(0)).astype(int), 0)
        hi = np.minimum(np.ceil(p.max(0)).astype(int), n - 1)
        if (hi < lo).any():
            continue
        x, y = np.meshgrid(np.arange(lo[0], hi[0] + 1), np.arange(lo[1], hi[1] + 1))
        e, g = p[1] - p[0], p[2] - p[0]
        d = e[0] * g[1] - e[1] * g[0]
        if abs(d) < 1e-9:
            continue
        b = ((x - p[0, 0]) * g[1] - (y - p[0, 1]) * g[0]) / d
        c = ((y - p[0, 1]) * e[0] - (x - p[0, 0]) * e[1]) / d
        k = (b >= -1e-3) & (c >= -1e-3) & (b + c <= 1.001)
        first, second, third = values[t]
        out[y[k], x[k]] = first + b[k][:, None] * (second - first) + c[k][:, None] * (third - first)
        on[y[k], x[k]] = True
    for _ in range(8):                          # the seams: a texel without a triangle takes its neighbour's
        if on.all():
            break
        for axis, step in ((0, 1), (0, -1), (1, 1), (1, -1)):
            neighbour = np.roll(on, step, axis)
            free = ~on & neighbour
            out[free] = np.roll(out, step, axis)[free]
            on |= free
    return out


# -------------------------------------------------------------------- the models
LOOKS = {}                                      # model -> function (look) -> {material: formula}


def model(*names):
    def put(f):
        LOOKS.update(dict.fromkeys(names, f))
        return f
    return put


@model('eg770_c01_iwa01')
def slab(look):
    """Max Rockfall's slab: the stone, a see-through grey crust, moss"""
    n = look.name
    first, second = image('fxmt_3_cloud212_a', n), image('fxmt_3_cloud008_m', n)
    light, shine = table('fxmt_cmn_lt001_m_lta', n), table('fxmt_cmn_ht003_m_lta', n)

    def colours(m, t1, t2):
        return three_colours(t1, t2, *[look.own(m, 'ConstantColor0%d' % k) for k in (1, 2, 3)])

    def stone(m, height):
        shadow, highlight = look.own(m, 'Shadow_Color'), look.own(m, 'HighLight_Color')
        return lambda h, t: shade(h, shadow, light, .3) * t + sat(one(shine(height * np.asarray(h))) * highlight)
    # The stone: the first picture 8 times along v, turned by 3 degrees, mirrored. A tile of 4 u by 1 v holds whole periods when the turn is
    # taken as a shear of half a period a unit (3.6 degrees); the relief lies at the same coordinates
    m = 'sh_base04_normal'
    x, y = grid(1024, 1024)
    u, v = 4 * x, y
    middle = uvrule(1., 8., rot=3.) @ np.array([.5, 1., 1.])
    rule = np.array([[1., 0., middle[0] - .5], [-.5, -8., middle[1] + 8.25]])
    paint = colours(m, channel(first, rule, u, v, True), channel(image('fxmt_3_cloud203_a', n), uvrule(3., 3.), u, v))
    relief = np.stack([channel(image(NRM, n), rule, u, v, k=k) for k in range(3)], 2)
    body, edge = stone(m, .6), rim(look, m)
    out = {m: look.lit(m, dict(F=lambda h, v, t, f: sat(body(h, t)) + edge(v, f), tex=paint, size=1024, uv=np.array([[.25, 0, 0], [0, 1., 0]]),
                               wrap=(1, 1), nrm=.5 * (relief[0::2] + relief[1::2]), nrmsize=1024))}
    # The crust: all of its coordinates (-1 to 2, -1 to 3) in one picture
    m = 'sh_base02_mult'
    x, y = grid(512, 1024)
    u, v = 3 * x - 1, 4 * y - 1
    paint = colours(m, channel(first, uvrule(), u, v), channel(second, uvrule(1., 1.2), u, v))
    crust = stone(m, .5)
    out[m] = dict(F=lambda h, v, t, f: sat(crust(h, t)), tex=paint, size=1024, blend='alpha', grid=(64, 4), wrap=(0, 0),
                  alpha=sat(channel(image('fxmt_3_cloud009_m', n), uvrule(2.5, 2., rot=45.), u, v)),
                  uv=np.array([[1 / 3., 0, 1 / 3.], [0, .25, .25]]))
    # The moss: its mask lies in the second coordinates, which cover the unit square once: the picture is made in these
    m = 'sh_base05_mult'
    mesh = next(q for q in look.model['meshes'] if q['material'] == m)
    uv = unwrapped(np.array(mesh['uv1'], float), np.array(mesh['uv0'], float), np.array(mesh['triangles'], int), 1024)
    u, v = uv[:, :, 0], uv[:, :, 1]
    paint = colours(m, channel(first, uvrule(), u, v), channel(second, uvrule(tu=look.own(m, 'Tex02TranslateU')[0]), u, v))
    x, y = grid(1024, 1024)
    glow = rim(look, m)
    out[m] = look.lit(m, dict(F=lambda h, v, t, f: sat(t) + glow(v, f), tex=paint, size=1024, blend='alpha', uv1=True, wrap=(0, 0),
                              alpha=sat(channel(image('fxmt_3_flow010_m', n), uvrule(), x + .2 * y, y)), uv=np.array([[1., 0, 0], [0, 1., 0]])),
                      (4, 64), (4, 32))
    return out


@model('eg773_0812_root_mesh', 'eg773_0812_root2_mesh')
def roots(look):
    m = 'eg773_0812_mat'
    light, shadow, edge = table('fxmt_cmn_sdw001_m_lta', look.name), look.own(m, 'Shadow_Color'), rim(look, m)
    return {m: dict(F=lambda h, v, t, f: sat(sat(shade(h, shadow, light, 1.5)) * t) + edge(v, f), const=look.own(m, 'ConstantColor01'),
                    nrm=NRM, nrmsize=512, uv=uvrule(), outline=TINTED(*look.own(m, 'OutLineCol')), grid=(64, 64))}


@model('eg764_0569_object01', 'eg764_0569_object02')
def rubbish(look):
    """old toys, a doll and a stack of blocks: the picture's red is how much of its colour shows, there is no light"""
    m = 'ShaderfxShader'
    base, t, edge = look.own(m, 'ConstantColor01'), image('fxmt_eg764_0569_object_m', look.name)[:, :, :3], rim(look, m)
    return {m: dict(F=lambda h, v, t, f: t + edge(v, f), tex=sat(base + t[:, :, :1] * (t * look.own(m, 'Tex02_Multiply_Color') - base)),
                    size=1024, uv=uvrule(2., 1.), wrap=(2, 2), grid=(4, 64))}


@model('eg759_crack', 'eg759_0922_crack')
def crack(look):
    m = 'ShaderfxShader2'
    light, shadow, edge = table('fxmt_cmn_ht002_m_lta', look.name), look.own(m, 'Shadow_Color'), rim(look, m)
    return {m: look.lit(m, dict(F=lambda h, v, t, f: sat(sat(shade(h, shadow, light, .6)) * t) + edge(v, f),
                                const=look.own(m, 'ConstantColor01'), outline=FIXED(*look.own(m, 'OutLineCol'))), (64, 64), (32, 64))}


@model('eg773_at_mashroom01', 'eg773_at_mashroom02', 'eg773_at_mashroom03', 'eg773_at_mashroom04', 'eg773_at_apple01')
def mushroom(look):
    m = 'mushroom1' if 'apple' in look.name else 'mushroom'
    maps, light = look.materials[m]['maps'], table('fxmt_cmn_lt002_m_lta', look.name)
    shadow, edge, width = look.own(m, 'Shadow_Color'), rim(look, m), look.own(m, 'ShadowRange')[0]
    paint = image(maps['Tex01WRAP'], look.name)[:, :, :3] * look.own(m, 'Tex01_Multiply_Color')
    more = image(maps['AddTexWRAP'], look.name)[:, :, :3]
    more = look.own(m, 'AddTexColorScale')[0] * more[:, :, :1] * more * look.own(m, 'AddTex_BaseColor')
    # a light that is added: as the share it takes, over the body's mean colour, of what is left to white on the display
    body = A3(*(.8 * paint.reshape(-1, 3).mean(0)))
    share = sat((enc(body + more) - enc(body)) / np.maximum(1 - enc(body), 1e-3))
    return {m: look.lit(m, dict(F=lambda h, v, t, f: sat(sat(shade(h, shadow, light, width)) * t) + edge(v, f), tex=paint, size=512,
                                uv=uvrule(look.own(m, 'Tex01ScaleU')[0], look.own(m, 'Tex01ScaleV')[0]), add=share, over1=True, uvadd=uvrule(),
                                outline=FIXED(*look.own(m, 'OutLineCol'))))}


@model('eg762_chair', 'eg762_boots', 'eg762_cup', 'eg762_pot')
def furniture(look):
    """each colour from its own channel of the picture; only the pot's program takes the red one for all three"""
    m, pot = 'mt_' + look.name[6:], look.name == 'eg762_pot'
    light, paint = table('fxmt_cmn_sdw001_m_lta', look.name), image(look.materials[m]['maps']['Tex01WRAP'], look.name)[:, :, :1 if pot else 3]
    shadow, edge, colour = look.own(m, 'Shadow_Color'), rim(look, m), look(m, 'ConstantColor01' if pot else 'Tex01_Multiply_Color')
    outline = look.own(m, 'OutLineCol') * paint.reshape(-1, paint.shape[2]).mean(0) * .7
    return {m: look.lit(m, dict(F=lambda h, v, t, f: sat(sat(shade(h, shadow, light)) * colour(f) * t) + edge(v, f), tex=paint, size=512,
                                uv=uvrule(), vc=False if look.name == 'eg762_chair' else 'rgb', outline=FIXED(*outline)))}
