"""The materials of a move model straight from the pixel programs of its shaders, for the models that matspec.py has no formula for.

nvsym.py turns a program into an expression. Here it is worked out over the light h = sat(.5 N.L + .5) and v = |N.V|, with the pictures at the coordinates that the
program makes of the mesh's own. That gives a material for remat.py: 'tex' is the body's colour over the picture at one light, 'baked' holds the two light tables
(display = A(h, v) tex + B(h, v)).

A material that the model file marks as see-through is laid over what is behind it (its colour + (1 - alpha) of that): colours brighter than its alpha are light
that is added. The others are solid, and cut out where the program's alpha says so. A picture whose coordinates do not follow from the first one's counts with its
mean over the mesh. NOTES says what was approximated."""
import re

import numpy as np

import anmdump
import gmm
import matspec as ms
import nvsym
import nvtext
import remat
from matspec import dec, enc, tone

ROM = ms.ROM
NOTES = {}                              # model -> sentences
AT_LIGHT = .85, .75                     # h and v of the picture
FIRST = 'Tex01', 'Specular', 'Tex02', 'ColorTex', 'AddTex'       # which picture is the first one
PLAIN = np.array([[1., 0, 0], [0, 1, 0]])
WHITE = 1., 1., 1., 1.


def inputs(name, material):
    """number -> name of the pixel program's inputs, as the vertex program fills them: the normal, (the place on the screen,) the place in the world, then the
    mesh's own coordinates (its attributes 3 4 5 are the sets) and colour (7)"""
    path = ROM + name + '/' + material
    with open(path + '.bnsh_fsh', 'rb') as f:
        screen = b'OUT_VsOutPosition' in f.read()
    out = {1: 'Normal', 2: 'VsOutPosition'} if screen else {1: 'Normal'}
    for line in nvtext.text(path + '.bnsh_vsh', 'vp')[0].split('\n'):
        m = re.search(r'result\.attrib\[(\d+)\]\.xy, vertex\.attrib\[(\d)\]', line)
        if m and 3 <= int(m[2]) <= 6:
            out[int(m[1])] = 'uv%d' % (int(m[2]) - 3)
        m = re.search(r'result\.attrib\[(\d+)\], (?:R\d+, \{0\.0039|vertex\.attrib\[7\])', line)
        if m:
            out[int(m[1])] = 'colour'
    out.setdefault(3 if screen else 2, 'WorldPosition')
    return out


# expressions
def parts(e):
    """every part of an expression once"""
    seen, stack = {}, [e]
    while stack:
        x = stack.pop()
        if id(x) not in seen:
            seen[id(x)] = x
            stack += x.a
    return seen.values()


known = lambda x: np.nan_to_num(x, nan=0., posinf=1e9, neginf=-1e9)
OPERATIONS = {
    '+': lambda a, b: a + b, '*': lambda a, b: a * b, 'neg': lambda a: -a, 'sat': lambda a: np.clip(a, 0, 1), 'min': np.minimum, 'max': np.maximum,
    'pow': lambda a, b: np.power(np.maximum(a, 0), b), '/': lambda a, b: known(np.divide(a, b)), 'rcp': lambda a: known(np.divide(1., a)),
    'floor': np.floor, 'trunc': np.trunc, 'frac': lambda a: a - np.floor(a), 'abs': np.abs, 'sin': np.sin, 'cos': np.cos,
    'rsq': lambda a: 1 / np.sqrt(np.maximum(a, 1e-12)), 'exp2': np.exp2, 'exp': np.exp, 'log2': lambda a: np.log2(np.maximum(a, 1e-12)),
    'log': lambda a: np.log(np.maximum(a, 1e-12)), 'ne': lambda a, b: 1. * (a != b), 'eq': lambda a, b: 1. * (a == b), 'gt': lambda a, b: 1. * (a > b),
    'ge': lambda a, b: 1. * (a >= b), 'lt': lambda a, b: 1. * (a < b), 'le': lambda a, b: 1. * (a <= b)}


def value(e, leaf, look, memo):
    """an expression's value; leaf: of an input, look: of a picture"""
    if id(e) not in memo:
        if e.op == 'c':
            memo[id(e)] = e.v
        elif e.op == 's':
            memo[id(e)] = leaf(e.v)
        elif e.op == 'tex':
            memo[id(e)] = look(e)
        else:
            with np.errstate(all='ignore'):
                memo[id(e)] = OPERATIONS[e.op](*[np.asarray(value(x, leaf, look, memo), float) for x in e.a])
    return memo[id(e)]


class Program:
    """a material's program with the numbers of one frame: rgb, a, edge (the outline)"""
    def __init__(self, name, m):
        self.m, self.inputs = m, inputs(name, m['name'])
        out = nvsym.material(name, m)
        self.rgb, self.a, self.edge = out['result_color0'][:3], out['result_color0'][3], out.get('result_color2')
        self.all = [*self.rgb, self.a]
        code = nvtext.text(ROM + name + '/' + m['name'] + '.bnsh_fsh')[0].replace('\n ', '\n').split('\n')
        self.kill = any(line.startswith('KIL') for line in code)
        names = lambda trees: {x.v for e in trees for x in parts(e) if x.op == 's'}
        self.unknown = sorted(x for x in names(self.all) if x[0] not in 'aLNE')
        self.relief = any(x.startswith('Np') for x in names(self.rgb))

    def kind(self, leaf):
        """an input's name and channel"""
        number = re.match(r'a(\d+)\.(\w)', leaf)
        return (self.inputs.get(int(number[1]), '?'), number[2]) if number else (leaf.split('.')[0], leaf.split('.')[-1])

    def pictures(self, trees):
        """[(read, set of coordinates, its rule: rows (a b c / d e f) from the mesh's)]; reads by the normal or the place are left out"""
        out = []
        for e in {id(x): x for t in trees for x in parts(t) if x.op == 'tex'}.values():
            by = {self.kind(x.v)[0] for q in e.a for x in parts(q) if x.op == 's'}
            sets = sorted(x for x in by if x != 'colour')
            if by & {'Normal', 'L', 'Eye', 'Np', 'WorldPosition', 'Tangent'} or not sets:
                continue

            def at(u, v):
                leaf = lambda n: {'x': u, 'y': v}.get(self.kind(n)[1], 0.) if self.kind(n)[0] == sets[0] else 0.
                return np.array([float(value(q, leaf, lambda e: .5, {})) for q in e.a[:2]])
            o, x, y = at(0., 0.), at(1., 0.), at(0., 1.)
            out.append((e, sets[0], np.array([[x[k] - o[k], y[k] - o[k], o[k]] for k in (0, 1)])))
        return out


# what a motion changes
def constants(motions):
    """{material: {('values' or 'colours', name): a sample a frame}}, from the first of the motions that moves any"""
    out = {}
    for motion in motions:
        try:
            moved = anmdump.materials(motion)[2]
        except FileNotFoundError:
            continue
        for material, kinds in moved.items():
            for kind, into in (('values', 'values'), ('vectors', 'colours')):
                for name, (_, samples) in kinds.get(kind, {}).items():
                    if samples is not None:
                        out.setdefault(material, {})[into, name] = np.array(samples, float).reshape(len(samples), -1)
        if out:
            break
    return out


moves = lambda samples: len(samples) > 1 and np.ptp(samples, 0).max() > 1e-4


def at_frame(m, tracks, frame):
    out = dict(m, values=dict(m['values']), colours=dict(m['colours']))
    for (part, name), samples in tracks.items():
        x = samples[min(frame, len(samples) - 1)]
        if name in out[part]:
            out[part][name] = float(x[0]) if part == 'values' else tuple(x) + tuple(out[part][name][len(x):])
    return out


# one material
def through(rule, points):
    return points @ rule[:, :2].T + rule[:, 2]


def laid_over(rgba):
    """what lies over the picture behind it: its colour, its opacity on the display, its alpha"""
    colour, alpha = tone(np.maximum(rgba[..., :3], 0)), np.clip(rgba[..., 3], 0, 1)
    top = colour.max(-1)
    added = np.clip((top - alpha) / np.maximum(top, 1e-4), 0, 1)
    return colour / np.maximum(np.maximum(alpha, top), 1e-4)[..., None], np.clip(alpha * (1 - added) + added * np.maximum(alpha, enc(top)), 0, 1), alpha


def channels(colour, least=1e-3):
    """one channel of a picture that is grey"""
    return colour if np.ptp(colour, -1).max() > least else colour[..., :1]


class Material:
    def __init__(self, name, model, m, see_through, tracks, exact):
        self.name, self.m, self.see_through, self.tracks, self.exact = name, m, see_through, tracks, exact
        self.meshes = [me for me in model['meshes'] if me['material'] == m['name']]
        self.frames = max([len(x) for x in tracks.values()] or [1])
        self.moving = any(moves(x) for x in tracks.values())
        self.programs, self.grounds = {}, {}
        joined = lambda key, rest: np.concatenate([np.array(me[key] or [rest] * len(me['positions']), float) for me in self.meshes])
        self.second = all(me['uv1'] for me in self.meshes)
        self.uv = {'uv0': joined('uv0', (0, 0))}
        self.uv['uv1'] = self.uv['uv2'] = joined('uv1', None) if self.second else self.uv['uv0']
        if 'uv2' in self.program(0).inputs.values():
            third = [uv for uv, me in zip(remat.attribute(name, 5), model['meshes']) if me['material'] == m['name']]
            if all(third):
                self.uv['uv2'] = np.concatenate([np.array(uv, float) for uv in third])
        self.colours = joined('colors', WHITE)

    def note(self, text):
        text = self.m['name'] + ': ' + text
        if text not in NOTES.setdefault(self.name, []):
            NOTES[self.name].append(text)

    def program(self, frame):
        if frame not in self.programs:
            self.programs[frame] = Program(self.name, at_frame(self.m, self.tracks, frame))
        return self.programs[frame]

    def picture(self, e):
        return ms.image(self.m['maps'][e.v[0]], self.name)

    def ground(self, frame):
        """the first picture and its rule in a frame, and every read as a rule from the first one's coordinates, or as a colour"""
        if frame not in self.grounds:
            self.grounds[frame] = self.find_ground(self.program(frame))
        return self.grounds[frame]

    def find_ground(self, p):
        reads = p.pictures(p.all)
        if not reads:
            return None
        colour = {id(x) for t in p.rgb for x in parts(t)}
        veil = {id(x) for x in parts(p.a)} if self.exact and self.see_through else set()
        ways = {way for e, way, _ in reads if id(e) in veil}      # (two sets of coordinates, one of them makes the opacity: that one leads)
        behind = lambda e: len(ways) == 1 and len({way for _, way, _ in reads}) > 1 and id(e) not in veil
        rank = lambda e: min([i for i, word in enumerate(FIRST) if e.v[0].startswith(word)] or [9])
        reads.sort(key=lambda x: (behind(x[0]), id(x[0]) not in colour, rank(x[0]), x[0].v[0]))
        first, way, rule = reads[0]
        if abs(np.linalg.det(rule[:, :2])) < 1e-9:
            return None
        back, found = np.linalg.inv(rule[:, :2]), {}
        for e, own, other in reads:
            if not np.allclose(self.uv.get(own, self.uv['uv0']), self.uv[way], atol=2e-3):
                points = np.c_[self.uv[way], np.ones(len(self.uv[way]))]
                fit = np.linalg.lstsq(points, self.uv[own], rcond=None)[0]
                if np.abs(points @ fit - self.uv[own]).max() > .03:
                    at = through(other, self.uv[own])
                    found[id(e)] = ms.sample(self.picture(e), at[:, 0], at[:, 1], e.v[0].endswith('CLAMP')).mean(0)
                    self.note(e.v[0] + ' on its own coordinates: mean')
                    continue
                other = np.c_[other[:, :2] @ fit[:2].T, other[:, :2] @ fit[2] + other[:, 2]]
            turn = other[:, :2] @ back
            found[id(e)] = np.c_[turn, other[:, 2] - turn @ rule[:, 2]]
        return dict(first=first, way=way, rule=rule, found=found)

    def shine(self, p, trees, ground, h, v, u=None, w=None, colour=WHITE):
        """the program's outputs in the light (h, v) at points (u, w) of the first picture"""
        light, v = 2 * np.asarray(h, float) - 1, np.asarray(v, float)
        across, aside = np.sqrt(np.maximum(1 - light * light, 0)), np.sqrt(np.maximum(1 - v * v, 0))
        fixed = {'Normal': (0., 0., 1.), 'Np': (0., 0., 1.), 'L': (-across, 0., -light), 'Eye': (0., 1000 * aside, 1000 * v), 'WorldPosition': (0., 0., 0.),
                 'Tangent': (1., 0., 0., 1.), 'colour': colour}

        def leaf(n):
            name, c = p.kind(n)
            if name in fixed:
                c = 'xyzw'.index(c)
                return fixed[name][c] if c < len(fixed[name]) else 1.
            return .5 if name == 'VsOutPosition' else 0.
        seen, memo = {}, {}

        def look(e):
            key = e.v[0], id(e.a[0]), id(e.a[1])
            if key not in seen:
                image, rule = self.picture(e), ground['found'].get(id(e)) if ground else None
                if rule is None:      # (by the light, the normal: a table)
                    at = np.clip(value(e.a[0], leaf, look, memo), -1e4, 1e4)
                    seen[key] = ms.sample(image, *np.broadcast_arrays(at, .5 / image.shape[0]), True)
                elif rule.ndim == 1:
                    seen[key] = rule
                else:
                    seen[key] = ms.sample(image, rule[0, 0] * u + rule[0, 1] * w + rule[0, 2], rule[1, 0] * u + rule[1, 1] * w + rule[1, 2],
                                          e.v[0].endswith('CLAMP'))
            return seen[key][..., 'xyzw'.index(e.v[1])]
        return np.stack(np.broadcast_arrays(*[np.asarray(value(t, leaf, look, memo), float) for t in trees]), -1)

    def best_frame(self):
        """the frame of five that shows the most of it"""
        if not self.moving:
            return 0
        tries, line = sorted({0, self.frames // 4, self.frames // 2, 3 * self.frames // 4, self.frames - 1}), (np.arange(16) + .5) / 16
        shown = [self.shine(self.program(f), self.program(f).all, self.ground(f), *AT_LIGHT, line, line[::-1]) for f in tries]
        return tries[int(np.argmax([float(np.abs(np.clip(x, 0, 4)).mean()) for x in shown]))]

    def field(self, out, ground):
        """the part of the coordinates that the new picture covers: the points of its texels"""
        image, clamp = self.picture(ground['first']), ground['first'].v[0].endswith('CLAMP')
        rules = [q for q in ground['found'].values() if q.ndim == 2]
        width, height = [min(256, max(16, x)) for x in (image.shape[1], image.shape[0])]
        low, size, wrap = np.zeros(2), np.ones(2), (0, 0) if clamp else (1, 1)
        if clamp and len(rules) > 1 or not all(np.abs(q[:, :2] - np.rint(q[:, :2])).max() < 2e-3 for q in rules):      # (they do not repeat together)
            points = through(ground['rule'], self.uv[ground['way']])
            low, wrap, width, height = points.min(0), (0, 0), 256, 256
            size = np.maximum(points.max(0) - low, 1e-3)
            if size.max() > 6:
                self.note('its pictures repeat in different steps over %s units: one unit taken' % np.round(size, 1))
                low, size, wrap = np.zeros(2), np.ones(2), (1, 1)
        fit = lambda rule: np.c_[rule[:, :2] / size[:, None], (rule[:, 2] - low) / size]
        out.update(uv=fit(ground['rule']), wrap=wrap, uv1=ground['way'] != 'uv0' and self.second)
        if self.moving:
            all_ = [self.ground(f) for f in range(self.frames)]
            if any(np.abs(g['rule'] - ground['rule']).max() > 1e-4 for g in all_ if g):
                out['track'] = [fit((g or ground)['rule']) for g in all_]
            if any(np.abs(a - b).max() > 1e-3 for g in all_ if g for a, b in zip(g['found'].values(), ground['found'].values()) if a.shape == b.shape == (2, 3)):
                self.note("its pictures move against each other: only the first one's way is kept")
        return np.meshgrid(low[0] + size[0] * (np.arange(width) + .5) / width, low[1] + size[1] * (np.arange(height) + .5) / height)

    def spec(self):
        frame = self.best_frame()
        p, ground, out = self.program(frame), self.ground(frame), dict(F=None)
        baked = out['baked'] = dict(A=[], B=[], kA=0, kN=0, slope=None, size=(4, 4), step=1)
        if p.unknown:
            self.note('unknown inputs %s' % p.unknown)
        us, ws = self.field(out, ground) if ground else (np.zeros((1, 1)), np.zeros((1, 1)))
        rows, columns = us.shape
        # what the vertices' colours do: tried at 200 points
        draw, n = np.random.default_rng(5), 200
        x, y = draw.integers(0, columns, n), draw.integers(0, rows, n)
        u, w = us[y, x], ws[y, x]
        h, v = draw.uniform(.1, 1, n), draw.uniform(.1, 1, n)
        full, dark, clear = (self.shine(p, p.all, ground, h, v, u, w, c) for c in (WHITE, (.5, .5, .5, 1.), (1., 1., 1., .5)))
        counts = np.abs(full[:, :3] - dark[:, :3]).max() > 1e-3
        factor = counts and np.abs(dark[:, :3] - .5 * full[:, :3]).max() < 2e-2 * max(1, np.abs(full[:, :3]).max())
        fades = np.abs(full[:, 3] - clear[:, 3]).max() > 1e-3
        used = {p.kind(q.v)[1] for t in p.rgb for q in parts(t) if q.op == 's' and p.kind(q.v)[0] == 'colour'}
        tinted = counts and used != {'x'} and np.abs(self.colours[:, :3] - self.colours[:, :1]).max() > .03
        colour, palette = WHITE, None
        if counts and not factor:
            colour = tuple(self.colours.mean(0))[:3] + (1.,)
            if (ground or self.see_through) and not (self.exact and self.see_through):
                self.note('the vertex colour is no plain factor: its mean')
        if counts and (tinted or not factor) and not ground and not self.see_through:      # (no picture: the vertices' colours become one, their coordinates point into it)
            steps = 32 if tinted else 64
            palette, where = np.unique(np.rint(self.colours[:, :3] * steps) / steps, axis=0, return_inverse=True)
            wide = 8
            while wide < len(palette):
                wide *= 2
            assert wide <= 128, (self.name, self.m['name'], len(palette), 'vertex colours')
            factor = False
            out['palette'] = np.c_[(np.asarray(where).ravel() + .5) / wide, np.full(len(self.colours), .5)]
        elif tinted and not (self.exact and self.see_through):
            self.note('coloured vertices on a picture: only the strength of the red is kept')
        shown = lambda c: np.broadcast_to(self.shine(p, p.all, ground, *AT_LIGHT, us, ws, c), (rows, columns, 4))
        if self.see_through:
            return self.veil(out, ground, shown, colour, factor, fades)
        seen = shown(colour)
        alpha = np.clip(seen[..., 3], 0, 1)
        if factor:
            out['vc'] = True
        if ground and any(q.op == 'tex' and q.v[1] == 'w' for q in parts(p.a)):      # (leaves and the like: the picture's own alpha is the shape)
            starts = np.cumsum([0] + [len(me['positions']) for me in self.meshes])
            triangles = np.concatenate([np.array(me['triangles'], int) + start for me, start in zip(self.meshes, starts)])
            shares = draw.dirichlet((1, 1, 1), 3000)
            corners = through(ground['rule'], self.uv[ground['way']])[triangles[draw.integers(0, len(triangles), 3000)]]
            points = (corners * shares[:, :, None]).sum(1)
            share = float((np.broadcast_to(self.shine(p, [p.a], ground, *AT_LIGHT, points[:, 0], points[:, 1], colour), (3000, 1)) < .5).mean())
            if .02 < share < .98:
                out['alpha'] = alpha
                self.note('cut out where its alpha is under one half: %.2f of it%s' % (share, ', KIL' if p.kill else ''))
        if p.relief:
            relief = [x for slot, x in p.m['maps'].items() if 'NormalMap' in slot]
            if relief and ground:
                out['nrm'] = relief[0]
            elif relief:
                self.note('relief without a picture: left out')
        self.light(out, baked, frame, ground, colour, palette, tone(np.maximum(seen[..., :3], 0)), alpha, (x, y, u, w))
        return out

    def veil(self, out, ground, shown, colour, factor, fades):
        """a see-through material: all of it in the picture and the vertices"""
        if self.exact and np.ptp(self.colours, axis=0).max() > 4e-3:      # (the picture for the strongest of the vertices' colours, and for each of them what is left of it)
            tex, opacity, alpha = laid_over(shown(tuple(self.colours.max(0))))
            kinds, where = np.unique(np.rint(self.colours * 255) / 255, axis=0, return_inverse=True)
            shares = []
            for kind in kinds:
                other, own, _ = laid_over(shown(tuple(kind)))
                weight = (opacity * own)[..., None] + 1e-6
                left = (enc(other) * weight).sum((0, 1)) / np.maximum((enc(tex) * weight).sum((0, 1)), 1e-6)
                shares.append(np.r_[np.clip(left, 0, 1), np.clip(own.sum() / max(opacity.sum(), 1e-6), 0, 1)])
            out['shares'] = np.array(shares)[np.asarray(where).ravel()]
        else:
            tex, opacity, alpha = laid_over(shown(colour))
            light = float(alpha.max()) < .02 and factor      # (then the vertices' colour becomes the veil's alpha)
            if factor and not light:
                out['vc'] = True
            elif fades or light:
                out['va'] = True
            out['light'] = light
        if float(alpha.max()) < .02:
            self.note('light added to what is behind: as a veil of the same colour')
        out.update(blend='alpha', tex=channels(tex), alpha=opacity)
        if not ground:
            tex = out['tex']
            out.update(tex=np.broadcast_to(tex, (8, 8, tex.shape[2])).copy(), alpha=np.broadcast_to(opacity, (8, 8)).copy(), uv=PLAIN, wrap=(1, 1))
        return out

    def light(self, out, baked, frame, ground, colour, palette, body, alpha, points):
        """a solid material's picture, light tables and outline"""
        p, (x, y, u, w) = self.program(frame), points
        shown = lambda p, *a: enc(tone(self.shine(p, p.rgb, *a)))
        placing = re.compile('Translate|Rotate|Scale[UV]')
        frames = [frame]
        if self.moving and any(moves(samples) for (_, name), samples in self.tracks.items() if not placing.search(name)):
            frames = list(range(0, self.frames, 2))
        moving, line = len(frames) > 1, np.linspace(0, 1, 33)[:, None]

        def depends(h, v):
            seen = np.broadcast_to(shown(p, ground, h, v, u[None, :9], w[None, :9], colour), (33, 9, 3))
            return max(float(np.ptp(seen, 0).max()), 0) > 4e-3
        by_h, by_v = depends(line, .5) or p.relief, depends(.6, line)
        if ground:
            out['tex'] = channels(body, 2e-3)
        if palette is not None:
            dots = tuple(palette[:, i].reshape(-1, 1, 1) for i in range(3)) + (1.,)
            row = tone(np.broadcast_to(self.shine(p, p.rgb, None, *AT_LIGHT, None, None, dots), (len(palette), 1, 1, 3)))[:, 0, 0]
            wide = 8
            while wide < len(palette):
                wide *= 2
            row = np.concatenate([row, np.repeat(row[-1:], wide - len(palette), 0)])
            out.update(tex=np.repeat(np.repeat(row[None], 8, 0), 8, 1), uv=PLAIN, wrap=(0, 0))
            by_h = by_v = True
        if ground and not by_h and not by_v and not moving:
            return
        nh, nv = (32 if moving else 64) if by_h else 4, (16 if moving else 64) if by_v else 4
        hs, vs = np.meshgrid(np.linspace(0, 1, nh), np.linspace(0, 1, nv))
        baked.update(size=(nh, nv), step=2 if moving else 1)
        if ground:
            use = np.flatnonzero(np.ones(len(u), bool) if out.get('alpha') is None else alpha[y, x] > .3)[:160]
            inside = enc(out['tex'][y[use], x[use]])
        elif palette is not None:
            inside = enc(row[:len(palette)])
        for f in frames:
            q = self.program(f)
            if ground:
                seen = shown(q, self.ground(f), hs[None], vs[None], u[use][:, None, None], w[use][:, None, None], colour)
            elif palette is not None:
                seen = shown(q, None, hs[None], vs[None], None, None, dots)
            else:
                baked['B'].append(np.broadcast_to(shown(q, None, hs, vs, None, None, colour), (nv, nh, 3)))
                continue
            seen = np.broadcast_to(seen, (len(inside), nv, nh, 3))
            a, b = remat.parted(inside, seen)
            if a is None:
                mean = inside.mean(0)
                a = seen.mean(0) / np.maximum(mean, .02)
                b = np.maximum(seen.mean(0) - a * mean, 0)
            baked['A'].append(np.broadcast_to(a, (nv, nh, 3)).copy())
            baked['B'].append(np.broadcast_to(b, (nv, nh, 3)).copy())
        if baked['A']:
            baked['kA'] = remat.doubled(max(a.max() for a in baked['A']), 1.02)
            baked['A'] = [np.clip(a / 2 ** baked['kA'], 0, 1) for a in baked['A']]
            if out.get('nrm'):
                baked['slope'], baked['kN'] = remat.slope(baked['A'][0])
        on = self.m['switches']
        if p.edge and (on.get('NormalEdgeEnable') or on.get('OutLineIDEnable')):
            edge = np.broadcast_to(self.shine(p, p.edge, ground, .7, .4, u, w, colour), (len(u), 4))
            if edge[:, 3].mean() > .5:
                out['outline'] = dict(col=dec(enc(tone(np.maximum(edge[:, :3], 0)))).mean(0), fixed=True)


def see_through(name):
    """the materials that the model file marks as laid over"""
    with open(ROM + name + '/' + name + '.gfbmdl', 'rb') as f:
        root = gmm.FB.root(f.read())
    return {m.str(0) for m in root.vtables(6) if m.has(6) and m.sc(6, 'B') == 5}


def spec_of(name, motions=(), exact=False):
    """{material: what remat.rebuild wants} of a model played with these motions. exact: a see-through material with two sets of coordinates keeps those that make
    its opacity, and what each of its vertices' colours does is worked out for itself"""
    model, veils, tracks = ms.read(name), see_through(name), constants(motions)
    return {k: Material(name, model, model['materials'][k], k in veils, tracks.get(k, {}), exact).spec() for k in {me['material']: 0 for me in model['meshes']}}


def fit_meshes(spec, meshes):
    """what a material asks of the mesh: a place in the picture of its colours, the strength of a light as alpha"""
    done = {}
    for me in meshes:
        look, n = spec.get(me['material']) or {}, len(me['positions'])
        if look.get('palette') is not None:
            first = done.get(me['material'], 0)
            done[me['material']] = first + n
            me['uv0'] = [tuple(x) for x in look['palette'][first:first + n]]
        if look.get('light'):
            me['colors'] = [(1., 1., 1., float(enc(c[0]))) for c in me['colors']]
