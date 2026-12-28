"""A test of an emitter's vertex program: random particles, a random camera and stirred numbers go in, the values it hands on come out."""
import zlib

import numpy as np

import assembly
import formulas as law

PARTICLES = 32
SUN = np.array([0.31, -0.84, 0.44])
_programs = {}


def program(text):
    """a vertex program, made once and kept while it is needed"""
    key = zlib.crc32(text.encode('latin1')), len(text)
    if key not in _programs:
        if len(_programs) > 8:
            _programs.clear()
        _programs[key] = assembly.Vertex(text)
    return _programs[key]


def bytes32(a):
    return np.asarray(a, np.float32).tobytes()


def rotation(g):
    q, _ = np.linalg.qr(g.normal(size=(3, 3)))
    return q * np.sign(np.linalg.det(q))


def camera(g):
    """the view block (constant buffer 5)"""
    v = np.eye(4)
    v[:3, :3] = rotation(g)
    v[:3, 3] = g.uniform(-3, 3, 3) + np.array([0, 0, -30.])
    near, far, wide, t = 0.5, 500., 16 / 9, np.tan(np.radians(20))
    p = np.zeros((4, 4))
    p[0, 0], p[1, 1], p[2, 2], p[2, 3], p[3, 2] = 1 / (t * wide), 1 / t, -far / (far - near), -far * near / (far - near), -1
    back = np.eye(4)
    back[:3, :3] = v[:3, :3].T
    eye = -v[:3, :3].T @ v[:3, 3]
    raw = np.concatenate([v.ravel(), p.ravel(), (p @ v).ravel(), back.ravel(), [*v[2, :3], 0], [*eye, 0],
                          [near, far, near * far, far - near], [3., 1000., 1., 0.5]])
    return {'view': v, 'screen': p @ v, 'back': back[:3, :3], 'eye': eye, 'near': near, 'far': far, 'raw': raw}


def emitter(g):
    """the emitter's own block (constant buffer 7): colours, time, fade, size, its matrix with and without the scale"""
    R, S, T = rotation(g), g.uniform(0.6, 1.6, 3), g.uniform(-4, 4, 3)
    srt, rt = np.eye(4), np.eye(4)
    srt[:3, :3], srt[:3, 3], rt[:3, :3], rt[:3, 3] = R * S, T, R, T
    d = {'c0': g.uniform(0.2, 1, 4), 'c1': g.uniform(0.2, 1, 4), 'time': float(g.integers(40, 200)), 'fade': g.uniform(0.3, 1),
         'scale': g.uniform(0.6, 1.5, 3), 'srt': srt, 'rt': rt}
    d['raw'] = np.concatenate([d['c0'], d['c1'], [d['time'], 0, 0, 1.0], [d['fade'], *d['scale']], srt.ravel(), rt.ravel()])
    return d


def particles(g, d, n):
    life = np.trunc(g.uniform(10, 90, n))
    age = np.trunc(g.uniform(0, 1, n) * life)
    p = {'life': life, 'age': age, 'birth': d['time'] - age, 'rnd': g.uniform(0, 1, (n, 4)),
         'pos': g.uniform(-3, 3, (n, 3)), 'vel': g.uniform(-0.3, 0.3, (n, 3)), 'scale': g.uniform(0.3, 2, (n, 3)),
         'rot': g.uniform(-3, 3, (n, 3)), 'diff': g.uniform(-0.3, 0.3, (n, 3)),
         'mat': np.stack([np.concatenate([rotation(g) * g.uniform(.6, 1.6, 3), g.uniform(-4, 4, (3, 1))], 1) for _ in range(n)]),
         'vid': g.integers(0, 4, n), 'mpos': g.uniform(-1, 1, (n, 3)), 'uv': g.uniform(0, 1, (n, 4)),
         'col': g.uniform(0, 1, (n, 4)), 'c0': g.uniform(0.1, 1, (n, 4)), 'c1': g.uniform(0.1, 1, (n, 4))}
    p['nor'] = law.unit(g.normal(size=(n, 3)))
    p['corner'] = np.stack([(p['vid'] & 1) - 0.5, (p['vid'] >> 1 & 1) - 0.5], 1)
    return p


def inputs(slots, p, n):
    """the particles as the vertex program's inputs. slots: {name of an input: its number}"""
    def four(a, w):
        return np.concatenate([a, np.broadcast_to(np.asarray(w, float).reshape(-1, 1), (n, 1))], 1)
    given = {'sysLocalPosAttr': lambda: four(p['pos'], p['life']), 'sysLocalVecAttr': lambda: four(p['vel'], p['birth']),
             'sysScaleAttr': lambda: four(p['scale'], 0), 'sysRandomAttr': lambda: p['rnd'],
             'sysInitRotateAttr': lambda: four(p['rot'], 0), 'sysLocalDiffAttr': lambda: four(p['diff'], 0),
             'sysEmtMat0Attr': lambda: p['mat'][:, 0], 'sysEmtMat1Attr': lambda: p['mat'][:, 1], 'sysEmtMat2Attr': lambda: p['mat'][:, 2],
             'sysPosAttr': lambda: four(p['mpos'], 1), 'sysNormalAttr': lambda: four(p['nor'], 0), 'sysTexCoordAttr': lambda: p['uv'],
             'sysVertexColor0Attr': lambda: p['col'], 'sysColor0Attr': lambda: p['c0'], 'sysColor1Attr': lambda: p['c1']}
    out = {'vertex.attrib[%d]' % slot: given[k]().astype(np.float32) for k, slot in slots.items() if k != 'gl_VertexID'}
    out['vertex.id'] = np.zeros((n, 4), np.int32)
    out['vertex.id'][:, 0] = p['vid']
    return out


def switches(g, B):
    """random flag bits, cell sizes and loop times: what an archive leaves 0 for the game to fill in; the picture slots' numbers are stirred"""
    bits = 1 << int(g.integers(0, 3)) if g.random() < 0.7 else 0
    for s in range(3):
        if g.random() < 0.8:
            bits |= 1 << (law.FIT + 4 * s + int(g.integers(0, 4)))
        bits |= int(g.integers(0, 2)) << (law.LOOP_RANDOM + s)
        o, cells = 704 + 80 * s, 272 + 144 * s
        B.setf(o + 64, *g.choice([1., 2.], 2))
        if B.f(cells) < 1:
            B.setf(cells, float(g.integers(1, 9)))
            B.seti(cells + 16, *[int(x) for x in g.integers(0, 16, 32)])
        for at, low, high, n in ((0, -.02, .02, 2), (8, -1, 1, 2), (16, 0, 1, 2), (24, -.02, .02, 2), (32, .5, 2, 2), (40, 0, .5, 2),
                                 (48, -.1, .1, 1), (52, -3, 3, 1), (56, 0, 3, 1)):
            B.setf(o + at, *g.uniform(low, high, n))
        B.setf(o + 72, float(g.integers(1, 9)), float(g.integers(1, 5)))
    bits |= int(g.integers(0, 64)) << law.MIRROR
    bits |= int(g.integers(0, 8)) << law.REVERSE
    B.seti(80, bits, int(g.random() < 0.3))
    for w in range(5):
        if g.random() < 0.4:
            B.setf(128 + 4 * w, float(g.integers(5, 60)))
            B.setf(148 + 4 * w, float(g.integers(0, 2)))
        else:
            B.setf(128 + 4 * w, 0.0)
    B.setf(944, g.uniform(0.5, 3))


def numbers(g, B, e):
    """numbers for the block that tell its fields apart: constant colours, fades, the keys"""
    colour = e['color']
    for o, count, ty, low, n in ((960, 96, 'color0', .2, 3), (1216, 104, 'color1', .2, 3), (1088, 100, 'alpha0', .4, 1),
                                 (1344, 108, 'alpha1', .4, 1)):
        if colour[ty + '_type'] == 0:                       # a constant stands in key 0
            B.setf(o, *g.uniform(low, 1, n))
            B.seti(count, 1)
    B.setf(1480, 0.15, 0.9, 5.0, 45.0, 5.0, 60.0, 1.2, 0.0, -1.0)      # fresnel, near fade, far fade, decal, alpha threshold
    B.setf(1520, 0.0, 2.0)
    B.setf(256, 0.21, 0.13)
    for w, o in enumerate(law.KEYS):                        # unused keys: the last value again, later than any time
        m = max(1, B.i(96 + 4 * w))
        for i in range(m, 8):
            B.setf(o + 16 * i, *B.f(o + 16 * (m - 1), 3), 2.0 + i)
    B.setf(224, *g.uniform(.2, .7, 2))
    if not B.i(80) & 7:                                     # some wave must be on
        B.seti(80, B.i(80) | 1)
    for w, n in ((5, 3), (0, 3), (1, 1), (2, 3), (3, 1)):   # different numbers in every key, so that x, y and z can be told apart
        m, o = max(1, B.i(96 + 4 * w)), law.KEYS[w]
        for i in range(8):
            B.setf(o + 16 * i, *(g.uniform(.1 if w == 5 else .2, .9 if w == 5 else 1., n) if i < m else
                                 np.atleast_1d(B.f(o + 16 * (m - 1), n))))
    for s in range(3):                                      # the slots' switches decide whether these count
        o = 704 + 80 * s
        B.setf(o, *(B.f(o, 6) + g.uniform(-.05, .05, 6)))
        B.setf(o + 24, *(B.f(o + 24, 6) + g.uniform(-.05, .05, 6)))
        if e['tex_anim'][s]['rotate']:
            B.setf(o + 48, *(B.f(o + 48, 3) + g.uniform(-.05, .05, 3)))


def buffers(t):
    """the constant buffers of a trial"""
    scene = np.ones(80, np.float32)
    scene[36:39] = SUN
    return {5: bytes32(t.v['raw']), 6: bytes(t.B.raw), 7: bytes32(t.d['raw']), 10: bytes32(t.K) + bytes(256), 11: scene.tobytes()}


def world(clip, v):
    """points on the screen back in the world"""
    w = clip.astype(float) @ np.linalg.inv(v['screen']).T
    return w[:, :3] / w[:, 3:]


class Trial:
    """one run: B block, d emitter, v camera, p particles, K the emitter's free numbers, W vertices, C centres, out what the program hands on"""

    def __init__(self, emitter_row, seed):
        r, n = emitter_row, PARTICLES
        self.e, self.n, self.older, self.inputs = r.e, n, r.older, r.inputs
        g = np.random.default_rng(seed)
        self.K = np.random.default_rng(seed + 3).uniform(.3, 2.5, 64)
        self.K[:3] = [0.7, 0.4, -0.6]
        self.K[26] = 1.0
        self.B = law.Block(r.raw, not r.older)
        switches(g, self.B)
        self.prepare(g, r)
        self.run(g, r)

    def prepare(self, g, r):
        B = self.B
        B.setf(216, 0.0)
        B.setf(1856, 20.0, 32.0)
        B.setf(208, *g.uniform(-1, 1, 2))
        for a, k in enumerate('xyz'):
            if not r.e['particle']['is_rotate_' + k]:       # the game clears the numbers of a switched-off axis
                for o in (1808, 1824, 1840):
                    B.setf(o + 4 * a, 0.0)
        numbers(g, B, r.e)

    def run(self, g, r):
        n, B = self.n, self.B
        self.d, self.v = emitter(g), camera(g)
        self.p = p = particles(g, self.d, n)
        self.mesh = 'sysPosAttr' in r.inputs
        if 'sysNormalAttr' not in r.inputs:                 # a card
            p['nor'] = np.tile([0., 0., 1.], (n, 1))
        code, given = program(r.vertex), buffers(self)
        self.out = code.run(n, inputs(r.inputs, p, n), given)
        self.W = world(self.out['result_position'], self.v)
        point = code.run(n, inputs(r.inputs, dict(p, scale=p['scale'] * 0.0), n), given)      # of size 0: its centre
        self.C = world(point['result_position'], self.v)
