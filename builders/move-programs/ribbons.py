"""The test of a ribbon's vertex program: its vertices are strips that the game itself lays along a way, instead of particles.

The game hands each strip's numbers over in a block of its own (constant buffer 9): 0-3 randoms, 4 5 alpha at head and tail, 6 7 width at
head and tail, 8-11 colour 0, 12-15 colour 1, 16 age, 17 points, 18 pass, 19 life."""
import struct

import numpy as np

import formulas as law
import rig

STRIPS, POINTS = 6, 40.


class Trial(rig.Trial):
    def prepare(self, g, r):
        if 'EP03' not in r.e['attrs'] or struct.unpack_from('<2I', r.e['attrs']['EP03'][0]) != (0, 0) or r.older:
            raise ValueError('A ribbon of an unknown kind: %s in %s.' % (r.name, r.archive))
        self.B.setf(216, 0.0)
        self.B.setf(1856, 20.0, 1e6)
        self.B.setf(208, 0., 0.)
        rig.numbers(g, self.B, r.e)

    def run(self, g, r):
        self.d, self.v, self.mesh = rig.emitter(g), rig.camera(g), False
        code, given, parts, outs = rig.program(r.vertex), rig.buffers(self), [], []
        for rows in np.array_split(np.arange(self.n), STRIPS):
            p, block, attributes = strip(g, len(rows))
            inputs = {'vertex.attrib[%d]' % slot: attributes[int(k[-1])] for k, slot in r.inputs.items()}
            outs.append(code.run(len(rows), inputs, {**given, 9: block.tobytes(), 14: bytes(256)}))
            parts.append(p)
        self.p = p = {k: np.concatenate([x[k] for x in parts]) for k in parts[0]}
        self.out = {k: np.concatenate([x[k] for x in outs]) for k in outs[0]}
        p['strip'] = True
        p['tones'] = p.pop('tone0'), p.pop('tone1')
        self.W, self.C = rig.world(self.out['result_position'], self.v), p['pos']
        side = law.unit((self.C - self.W) * np.sign(p['wide'])[:, None])
        p['nor'] = law.unit(np.cross(side, p['way']))


def strip(g, m):
    """m points of one strip: what they are, the strip's block, the vertices' four inputs"""
    block = np.zeros(32, np.float32)
    block[:4], block[4:6], block[6:8], block[8:16] = g.uniform(0, 1, 4), g.uniform(.2, 1, 2), g.uniform(.2, 2, 2), g.uniform(.1, 1, 8)
    life = float(g.integers(20, 90))
    block[16:20] = np.trunc(g.uniform(0, 1) * life), POINTS, g.integers(0, 2), life
    A = [g.uniform(-3, 3, (m, 4)).astype(np.float32) for _ in range(4)]
    A[0][:, 3] = g.uniform(.3, 2, m) * g.choice([-1, 1], m)
    point = np.trunc(g.uniform(0, POINTS, m))
    u, v = np.where(A[0][:, 3] > 0, 0., 1.), g.uniform(0, 1, (m, 3))
    A[1][:, 3], A[3][:, :3] = point, v
    whole = {'rnd': block[:4], 'age': block[16], 'life': block[19], 'tone0': block[8:12], 'tone1': block[12:16], 'scale': np.ones(3),
             'vel': np.zeros(3), 'rot': np.zeros(3), 'diff': np.zeros(3), 'mat': np.eye(3, 4)}
    p = {k: np.tile(np.asarray(x, float), (m,) + (1,) * np.ndim(x)) for k, x in whole.items()}
    p.update(corners=np.stack([np.c_[u - .5, .5 - v[:, s]] for s in range(3)], 1), corner=np.c_[u - .5, .5 - v[:, 0]],
             along=block[4] + (block[5] - block[4]) * point / (POINTS - 1), pos=A[0][:, :3].astype(float),
             way=law.unit(A[1][:, :3].astype(float)), wide=A[0][:, 3].astype(float))
    return p, block, A


def uv(B, s, p, switches):
    """picture coordinates of slot s on a strip: a card's, but the mirror turns 0..1 into 0..-1, and the u scroll runs the other way"""
    a, r = p['corners'][:, s].copy(), p['rnd'][:, ((0, 1), (2, 3), (1, 2))[s]]
    if B.bit(law.MIRROR + 2 * s):
        a[:, 0] = np.where(r[:, 0] > .5, -(a[:, 0] + .5), a[:, 0] + .5) - .5
    if B.bit(law.MIRROR + 2 * s + 1):
        a[:, 1] = .5 - np.where(r[:, 1] > .5, -(.5 - a[:, 1]), .5 - a[:, 1])
    plain = law.Block(B.raw, B.newer)
    plain.seti(80, B.i(80) & ~(63 << law.MIRROR))
    moving = any(switches[w] for w in ('pattern_type', 'scroll', 'rotate', 'scale'))
    q = law.uv(plain, s, a, False, p['age'], np.full(len(a), 100.), p['rnd'], dict(switches, rotate=1) if moving else switches)
    if moving:
        q[:, 0] += 2 * B.f(704 + 80 * s) * p['age']
    return q
