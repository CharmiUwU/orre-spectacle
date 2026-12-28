"""A pixel program as a few lines of GLSL that set rgb and a.

Everything that every program does is taken off: gain and output mode, the way to luminance and back, soft edge, fresnel and fade behind
the alpha. What is left is said by name: uv0-2 the pictures' coordinates, C0 C1 A0 A1 the colours, param, P the mesh's own colour, N V
camBack, worldPos eye centre, K[i] the emitter's own free numbers, gap the way to the scene behind, t the age 0..1, r four random numbers."""
import re
import struct

import glsl
from graph import Graph
from symbolic import Pixel

PICTURES = {0: 'tex0', 1: 'tex1', 2: 'tex2', 3: 'frameTex', 4: 'depthTex'}
XYZ = 'xyz'
# rgb = Y + 1.402 V, Y - 0.344 U - 0.714 V, Y + 1.772 U
YUV = {(1.0, 0.0, 1.402): 0, (1.0, -0.344, -0.714): 1, (1.0, 1.772, 0.0): 2}
LUMA = '0.299', '0.587', '0.114'
UNIT = ('normalize(N)', 'V', 'camBack')
# the words of an emitter's block (constant buffer 6) that a pixel program reads
STATIC = {256: 'coef.x', 260: 'coef.y', 1480: 'fresnel.x', 1484: 'fresnel.y', 1524: 'softDist'}


def known(raw, zeros):
    """what is folded in: how near a decal keeps to the scene; gain 1, output 'rgb, a', the picture behind used whole; zeros: the free
    numbers taken as 0"""
    return {(6, 1504): struct.unpack_from('<f', raw, 1504)[0], (13, 0): 1.0, (13, 4): 0.0, (12, 16): 1.0, (12, 20): 1.0,
            **{(10, 4 * i): 0.0 for i in zeros}}


class Reader:
    """turns the nodes of a program into those of the graph; reader(node) -> node"""

    def __init__(self, emitter, names, zeros):
        self.names, self.g = names, Graph()
        self.written = {int(k[0]) for k in names} | {int(m) for m in re.findall(r'result\.attrib\[(\d+)\]', emitter.vertex)}
        self.program = Pixel(emitter.pixel, known(emitter.raw, zeros))
        self.nodes, self.done, self.reads = self.program.tree.nodes, {}, {}
        self.turns = ('cb', 5, 0) in self.program.tree.known      # it works with directions as the camera sees them
        self.away = [self.g.add(self.g.sym('worldPos.' + c), self.g.neg(self.g.sym('eye.' + c))) for c in XYZ]

    def __call__(self, x):
        if x not in self.done:
            t = self.nodes[x]
            self.done[x] = getattr(self, 'read_' + t[0], self.read_other)(x, t)
        return self.done[x]

    def uses(self, x, leaf):
        """does node x depend on this leaf: ('cb', buffer, offset) or ('handle', picture)?"""
        if (x, leaf) not in self.reads:
            self.reads[x, leaf] = False
            t = self.nodes[x]
            self.reads[x, leaf] = t == leaf or any(self.uses(y, leaf) for y in self.program.kids(x))
        return self.reads[x, leaf]

    # ------------------------------------------------------------------------------------------------ leaves
    def read_f(self, x, t):
        return self.g.num(t[1])

    read_i = read_f

    def read_in(self, x, t):
        m = re.match(r'fragment\.attrib\[(\d+)\]', t[1])
        name = self.names.get((m.group(1), t[2])) if m else t[1]
        if name is None and int(m.group(1)) not in self.written:      # the vertex program never writes it
            return self.g.num(0)
        if name is None:                                    # nothing the renderer has: headers.py stops when a text still reads it
            name = 'v%s.%s' % (m.group(1), t[2])
        return self.g.num(float(name)) if name in ('0', '1') else self.g.sym(name)

    def read_cb(self, x, t):
        buffer, o = t[1:]
        name = 'cb%d[%d]' % (buffer, o)
        if buffer == 6:
            name = STATIC.get(o, name)
        elif buffer == 10:
            name = 'K[%d]' % (o // 4)
        elif buffer == 5:
            if o < 64:
                name = 'view[%d][%d]' % divmod(o // 4, 4)
            for at, word in ((256, 'camBack.'), (272, 'eye.')):
                if at <= o < at + 12:
                    name = word + XYZ[(o - at) // 4]
            name = {288: 'near', 292: 'far', 296: 'nearfar', 300: 'farnear'}.get(o, name)
        elif buffer == 7 and o in (140, 156, 172):          # the emitter's place
            name = 'place.' + XYZ[(o - 140) // 16]
        elif buffer == 11:
            name = 'sun.' + XYZ[(o - 144) // 4] if 144 <= o < 156 else 'sceneGain' if o == 300 else 'scene[%d]' % (o // 4)
        return self.g.sym(name)

    def read_cbi(self, x, t):
        g, i = self.g, self(t[2])                           # the scene's colours, chosen by the emitter's number K[26]
        if t[1] == 11 and 160 <= t[3] < 172 and any('K[26]' in str(g.nodes[j]) for j in g.under(i)):
            return g.sym('sceneRgb.' + XYZ[(t[3] - 160) // 4])
        return self.read_other(x, t)

    def read_comp(self, x, t):
        g, (_, op, _, handle, *at) = self.g, self.nodes[t[1]]
        name = PICTURES.get(self.nodes[handle][1], 'tex%d' % self.nodes[handle][1])
        at = [self(c) for c in at]
        if op == 'LOD':
            return g.sym('lod')
        if op == 'TXP':
            at = [self.over(at[0], at[3]), self.over(at[1], at[3])]
        return g.mk('tex', name, t[2], *at[:2])

    # ------------------------------------------------------------------------------------------------ arithmetic
    def read_add(self, x, t):
        if self.gap(x):
            return self.g.sym('gap')
        y = self.g.add(self(t[1]), self(t[2]))
        return self.gathered(y) if self.turns else y

    def read_mul(self, x, t):
        g = self.g
        if t[1] == t[2]:
            return g.mk('sq', self(t[1]))
        a, b = self(t[1]), self(t[2])
        for c, away in zip(XYZ, self.away):
            if {a, b} == {g.mk('ilen', g.mk('sym3', 'N')), g.sym('N.' + c)}:
                return g.sym('normalize(N).' + c)
            if self.turns and {a, b} == {g.mk('ilen', g.fold(*self.away)), away}:
                return g.neg(g.sym('V.' + c))
        for p, q in ((a, b), (b, a)):                       # near*far * 1/(..)
            c, rest = g.scaled(p)
            if g.nodes[q][0] == 'inv' and g.mul(*rest) in self.product() and abs(c) == 1:
                y = self.over(g.mul(*rest), g.nodes[q][1])
                return y if c > 0 else g.neg(y)
        return g.mul(a, b)

    def product(self):
        """near*far, as one word of the block or as a product"""
        g = self.g
        return g.sym('nearfar'), g.mul(g.sym('near'), g.sym('far'))

    def read_neg(self, x, t):
        return self.g.neg(self(t[1]))

    def read_div(self, x, t):
        return self.over(self(t[1]), self(t[2]))

    def read_rcp(self, x, t):
        y = self(t[1])
        return self.g.mk('len', self.g.nodes[y][1]) if self.g.nodes[y][0] == 'ilen' else self.g.inv(y)

    def read_rsq(self, x, t):
        g, y = self.g, self(t[1])
        form = g.nodes[y]
        if form[0] == 'dot' and form[1] == form[2]:
            return g.num(1) if self.unit(form[1]) else g.mk('ilen', form[1])
        return g.inv(g.mk('sqrt', y)) if self.turns else g.mk('rsq', y)

    def read_sel(self, x, t):
        c, a, b = self(t[1]), self(t[2]), self(t[3])
        return a if a == b else self.g.mk('sel', c, a, b)

    def read_dot3(self, x, t):
        y = self.luminance(t)
        return self.read_dot(x, t) if y is None else y

    def read_dot(self, x, t):
        n = len(t) // 2
        a, b = [self(q) for q in t[1:1 + n]], [self(q) for q in t[1 + n:]]
        return self.seen(a, b) or self.seen(b, a) or self.dot(self.vector(a), self.vector(b))

    read_dot2 = read_dot4 = read_dot

    def read_other(self, x, t):
        return self.g.fn(t[0], *[self(q) for q in self.program.kids(x)])

    # ------------------------------------------------------------------------------------------------ what a program means by it
    def over(self, a, b):
        """a / b, where the screen's place and the view distance are recognised"""
        g = self.g
        screen = [g.sym('scr.x'), g.sym('scr.y')]
        if a in self.product():                             # near*far/((far-near)*z - far) is the distance, negative
            T = g.terms(b)
            z = [y for y in T if g.sym('scr.z') in g.factors(y)]
            if len(T) == 2 and len(z) == 1:
                y = next(y for y in T if y != z[0])
                if y in (g.sym('far'), g.neg(g.sym('far'))):
                    return g.sym('viewDist') if y == g.sym('far') else g.neg(g.sym('viewDist'))
        if not g.is_(b, 'scr.w'):
            return g.mul(a, g.inv(b))
        if a in screen:
            return g.sym('screenUv.' + 'xy'[screen.index(a)])
        T = g.terms(a)
        for y in T:                                         # (x + scr.x)/scr.w  ->  x/w + screenUv.x
            if y in screen:
                rest = list(T)
                rest.remove(y)
                return g.add(g.sym('screenUv.' + 'xy'[screen.index(y)]), *([g.mul(g.add(*rest), g.inv(g.sym('w')))] if rest else []))
        return g.mul(a, g.inv(g.sym('w')))

    def unit(self, v):
        """is this vector 1 long?"""
        g, t = self.g, self.g.nodes[v]
        return t[0] == 'norm' or t[0] == 'sym3' and t[1] in UNIT or self.turns and v == g.neg(g.mk('sym3', 'V'))

    def vector(self, parts):
        g = self.g
        shared = set.intersection(*[set(g.factors(x)) for x in parts])
        for c in (c for c in shared if g.nodes[c][0] == 'ilen'):      # 1/length(w) * w
            rest = []
            for x in parts:
                f = g.factors(x)
                f.remove(c)
                rest.append(g.mul(*f) if f else g.num(1))
            w = self.vector(rest)
            if g.nodes[c][1] == (g.nodes[w][1] if g.nodes[w][0] == 'turned' else w):
                return self.normal(w)
        turned = self.turned(parts) if self.turns and len(parts) == 3 else None
        if turned is not None:
            return g.mk('turned', turned)
        return g.fold(*parts)

    def normal(self, w):
        g = self.g
        if g.nodes[w][0] == 'turned':
            return g.mk('turned', self.normal(g.nodes[w][1]))
        if w == g.mk('sym3', 'N'):
            return g.mk('sym3', 'normalize(N)')
        eye, here = g.mk('sym3', 'eye'), g.mk('sym3', 'worldPos')
        if w == g.add(eye, g.neg(here)):
            return g.mk('sym3', 'V')
        if w == g.add(here, g.neg(eye)):
            return g.neg(g.mk('sym3', 'V'))
        return g.mk('norm', w)

    # ------------------------------------------------------------------------------------------------ what the camera sees
    def dot(self, a, b):
        g = self.g
        if g.nodes[a][0] == g.nodes[b][0] == 'turned':      # both turned alike: the turn does not count
            a, b = g.nodes[a][1], g.nodes[b][1]
        return g.fn('dot', a, b)

    def seen(self, row, v):
        """a row of the view times a point (w = 1) or a direction (w = 0), None for anything else"""
        g = self.g
        if len(row) != 4 or g.value(v[3]) not in (0, 1):
            return None
        for r, axis in enumerate(self.axes()):
            if row == [g.sym('view[%d][%d]' % (r, c)) for c in range(4)]:
                w = self.vector(v[:3])
                return g.fn('dot', g.add(w, g.neg(g.mk('sym3', 'eye'))) if g.value(v[3]) else w, axis)
        return None

    def axes(self):
        return [self.g.mk('sym3', axis) for axis in ('camRight', 'camUp', 'camBack')]

    def along(self, x, axis):
        """w of a node dot(w, axis), None for anything else"""
        t = self.g.nodes[x]
        return next((w for w in t[1:] if w != axis), None) if t[0] == 'dot' and axis in t[1:] else None

    def gathered(self, x):
        """dot(a, axis)*s + dot(b, axis)*t is dot(a*s + b*t, axis)"""
        g = self.g
        for axis in self.axes():
            sums, rest = [], []
            for y in g.terms(x):
                parts = g.factors(y)
                f = next((f for f in parts if self.along(f, axis) is not None), None)
                if f is None:
                    rest.append(y)
                    continue
                parts.remove(f)
                w = self.along(f, axis)
                if g.mk('ilen', w) in parts:
                    parts.remove(g.mk('ilen', w))
                    w = self.normal(w)
                sums.append(g.mul(w, *parts))
            if len(sums) > 1:
                return g.add(g.fn('dot', g.add(*sums), axis), *rest)
        return x

    def turned(self, parts):
        """a vector out of its three parts along the camera's axes, or out of three sums over a column of the view each: the vector that
        was turned; None for anything else"""
        g, found = self.g, []
        seen = {self.along(x, axis) for x, axis in zip(parts, self.axes())}
        if len(seen) == 1 and None not in seen:
            return seen.pop()
        for c, x in enumerate(parts):
            rows = self.rows(x, c)
            if rows is None or not {0, 1, 2} <= set(rows):
                return None
            found.append([g.add(*rows[r]) for r in range(3)])      # row 3 is 0
        if found[0] != found[1] or found[0] != found[2]:
            return None
        here = [g.sym('worldPos.' + c) for c in XYZ]
        lamp = [g.value(g.add(x, y)) for x, y in zip(found[0], here)]
        if None in lamp:
            return self.vector(found[0])
        # a lamp at a fixed point of the original's field, whose middle is 0: the emitter's place stands for that middle
        return g.add(g.mk('sym3', 'place'), g.mk('num3', *['%.7g' % v for v in lamp]), g.neg(g.mk('sym3', 'worldPos')))

    def rows(self, x, c):
        """{row of the view: [what it is multiplied with]} of a sum over column c, None when it holds anything else"""
        g, t = self.g, self.g.nodes[x]
        m = re.match(r'view\[(\d)\]\[%d\]$' % c, t[1]) if t[0] == 'sym' else None
        if m:
            return {int(m.group(1)): [g.num(1)]}
        if t[0] == '+':
            out = {}
            for y in t[1:]:
                part = self.rows(y, c)
                if part is None:
                    return None
                for r, xs in part.items():
                    out.setdefault(r, []).extend(xs)
            return out
        if t[0] == '*':
            for i, y in enumerate(t[1:], 1):
                part = self.rows(y, c)
                if part is not None:
                    rest = g.mul(*(t[1:i] + t[i + 1:]))
                    return {r: [g.mul(rest, z) for z in xs] for r, xs in part.items()}
        return None

    def gap(self, x):
        """the way from the pixel to the scene behind it: a distance out of the depth picture less one without it"""
        t, depth, scale = self.nodes[x], ('handle', 4), ('cb', 5, 296)
        if not self.uses(x, depth):
            return False
        return any(self.uses(p, depth) and not self.uses(q, depth) and self.uses(p, scale) and self.uses(q, scale) and
                   {self.nodes[p][0], self.nodes[q][0]} <= {'div', 'mul', 'neg'} for p, q in (t[1:], t[:0:-1]))

    def luminance(self, t):
        """rgb(yuv(c)) is c; with a changed luminance it is c + (Y' - Y)"""
        N, g = self.nodes, self.g

        def constants(nodes):
            return tuple(N[q][1] for q in nodes) if all(N[q][0] == 'f' for q in nodes) else ()
        channel = YUV.get(tuple(round(c, 3) for c in constants(t[4:])))
        if channel is None:
            return None
        for u in (N[t[2]], N[t[3]]):                        # U or V: a product with the same three colours
            if u[0] == 'dot3' and constants(u[4:]) and abs(sum(constants(u[4:]))) < 0.01:
                colour, y = self(u[1 + channel]), N[t[1]]
                if y[0] == 'dot3' and y[1:4] == u[1:4] and [round(c, 3) for c in constants(y[4:])[:1]] == [0.299]:
                    return colour
                old = g.fn('dot', self.vector([self(q) for q in u[1:4]]), g.mk('num3', *LUMA))
                return g.add(colour, self(t[1]), g.neg(old))
        return None


# ---------------------------------------------------------------------------------------------------- one program
class Translation:
    """rgb and a of a program, and its ending: what it does behind its alpha (tail), with which part of the picture it goes out (out), no
    colour below 0 (clamped), a fresnel over a bulge that is not brought to length 1 (rim)"""

    def __init__(self, emitter, names, zeros=()):
        read = Reader(emitter, names, zeros)
        self.g = g = read.g
        self.tail, self.out, self.rim = [], 'rgb, a', False
        colour = read.program.out
        alpha, rgb = read(colour['w']), [read(colour[c]) for c in XYZ]
        rest = self.ending(g.factors(alpha))
        if g.value(alpha) == 0:                             # alpha 0 goes out, rgb carries the real one
            rgb, rest = self.carried(rgb)
        elif alpha != g.num(1):
            free = [self.without(g.factors(x), g.factors(alpha)) for x in rgb]
            if None not in free:
                rgb, self.out = free, 'rgb*a, a'
        zero = g.num(0)
        open_ = [next((y for y in g.nodes[x][1:] if y != zero), None) if g.nodes[x][0] == 'max' and zero in g.nodes[x][1:] else None for x in rgb]
        self.clamped = None not in open_                    # no colour below 0
        self.rgb = g.fold(*(open_ if self.clamped else rgb))
        self.a = g.mul(*rest)

    def lines(self):
        return glsl.Text(self.g).lines([self.rgb, self.a], ['rgb', 'a'])

    def without(self, parts, others):
        """a product less some of its factors, None when it does not have them all"""
        parts, others = list(parts), [y for y in others if y != self.g.num(1)]
        if not all(y in parts for y in others):
            return None
        for y in others:
            parts.remove(y)
        return self.g.mul(*parts)

    def soft(self, y):
        """clamp(gap/softDist, 0, 1)"""
        g, t = self.g, self.g.nodes[y]
        parts = g.factors(t[1]) if t[0] == 'sat' else []
        return g.sym('gap') in parts and g.inv(g.sym('softDist')) in parts

    def ending(self, parts):
        """takes fade, soft edge and fresnel off a product"""
        g, rest = self.g, []
        for y in parts:
            if g.is_(y, 'fade') or self.soft(y):
                self.tail.append('fade' if g.is_(y, 'fade') else 'soft')
            else:
                rest.append(y)
        for y in rest:                                      # f*f*(3 - 2*f)
            f = g.nodes[y][1] if g.nodes[y][0] == 'sq' else None
            if f is None or g.nodes[f][0] != 'sat':
                continue
            other, under = g.add(g.num(3), g.mul(g.num(-2), f)), g.under(f)
            if other in rest and g.sym('fresnel.x') in under and any(g.nodes[z][0] in ('abs', 'dot') for z in under):
                rest.remove(y)
                rest.remove(other)
                bulge = g.mk('sym3', 'dome')
                self.rim = bulge in under and g.mk('norm', bulge) not in under
                self.tail += ['fresnel'] * (not self.rim)
                break
        return rest

    def carried(self, rgb):
        """the factors that all three channels share are the alpha"""
        g, parts = self.g, [self.g.factors(x) for x in rgb]
        shared = [y for y in dict.fromkeys(parts[0]) if all(y in p for p in parts)]
        if g.sym('fade') not in shared:
            raise ValueError('An effect program that hands over no alpha at all.')
        rgb = [self.without(p, shared) for p in parts]
        minus = any((g.value(y) or 0) < 0 for y in shared)
        self.out = '-rgb*a, 0' if minus else 'rgb*a, 0'
        return rgb, self.ending([y for y in shared if g.value(y) != -1])
