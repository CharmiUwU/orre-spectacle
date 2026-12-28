"""A converted model standing in one frame of one of its motions: its points, parts and textures, and where its head, its face and its eyes are.

What can be set by hand for a look (frames.json):
    turn, pitch, yaw      how far the head is seen from the side and from above, and where it looks when that cannot be measured
    zoom, dx, dy          nearer, and moved by a share of the picture
    at, size              the middle of the picture on the model, and how much of the model it shows
    on: eyes, size, span  the eyes are the middle; span: the picture is this many times as wide as they are
    root                  the joint that carries the head
    eye, skip             the parts that count as eyes, the parts that are left out
    motion, frame         another motion than the idle one, another frame than its first
    right_turn            turn for the picture that looks the other way"""
import re

import hsd_read
import hsdpose
import look3d
from look3d import CULL_BACK, LIT, NO_DEPTH, XLU
from model import track_value
import numpy as np

import raster

# joints beside the face, and joints of the face although they hang from one of those
SIDE = re.compile('ear|horn|hair|feeler|antenn|tongue|mane|whisker|beard|leaf|flower|ribbon|crest|feather|wing|tail|neck|arm|hand|leg|foot|finger|hat|cap|'
                  'crown|gill|fin|spike|thorn|fire|flame|smoke|weapon|acce|bang|branch|tentac|vine|petal|scarf|cloth|collar|bell|string|rope|gem|needle|'
                  'seed|cloud|shell', re.I)
FACE = re.compile('jaw|lid|eye|brow|nose|nostril|mouth|beak|cheek|lip|tooth|teeth|fang|chin|snout|muzzle|face|mask|skull|head', re.I)
HEAD = re.compile(r'(.*_)?head(_?\d+|_[a-c])?', re.I)
LIGHT = dict(side=(-.42, .62, .68), amb=.50, dif=.62, sky=.06, rim=.16, pw=3.0, top=1.12)


class Reader(hsd_read.Reader):
    """keeps the second set of texture coordinates (Vertex.uvx), which the masks of some eyes and spots need, in the place of the vertex colours"""

    def vertex_layout(self, o):
        return [dict(a, attr=11, second=True) if a['attr'] == 14 else a for a in super().vertex_layout(o)]

    def make_vertex(self, me, index, envs, conv, mtx, pos, nrm, uv, col):
        if not col or 'second' not in col[0]:
            return super().make_vertex(me, index, envs, conv, mtx, pos, nrm, uv, col)
        second = self.component(col[0], col[1], 2)
        i = super().make_vertex(me, index.setdefault(second, {}), envs, conv, mtx, pos, nrm, uv, None)
        me.verts[i].uvx = second
        return i


hsd_read.Reader = Reader        # look3d opens every model with it


class Look(look3d.Look):
    def __init__(self, data, eyes='', options=None):
        """data: the model file; eyes: a letter for each part, l r left and right eye, e an eye, anything else no eye"""
        super().__init__(data)
        self.options, self.masks = dict(options or {}), None
        self.hidden = None      # the points of a limb that is left out because it covers the eyes
        self.motion, self.time = self.options.get('motion', self.idle), self.options.get('frame', 0)
        self.points, self.normals, self.there = self.skin(self.motion, self.time)
        self.world = hsdpose.pose(self.m, self.m.animations[self.motion], self.time)
        self.solid = [self.alpha(me, k, self.motion, self.time) for me, k, _, _ in self.parts]
        self.eyes = eyes.ljust(len(self.parts), '.')
        self.left_out = set(self.options.get('skip', ()))
        self.shown = [alpha > .02 and i not in self.left_out for i, alpha in enumerate(self.solid)]
        self.find()

    def material(self, me):
        return self.m.materials[me.material] if me.material is not None else None

    def find(self):
        """the joint that carries the head, the points of the face and of the eyes, and the direction in which the head looks"""
        joints = self.m.joints
        n, names = len(joints), [j.name or '' for j in joints]
        self.main = self.J[np.arange(len(self.J)), self.W.argmax(1)]
        visible, eye = np.zeros(len(self.P), bool), np.zeros(len(self.P), bool)
        for i, (_, _, _, (a, b)) in enumerate(self.parts):
            if self.shown[i]:
                visible[a:b] = True
                if i in self.options['eye'] if 'eye' in self.options else self.eyes[i] in 'lre':
                    eye[a:b] = True
        self.visible = visible & self.there
        eye &= self.visible
        if not eye.any():       # no part is an eye: what the eyelids' joints carry
            eye = self.visible & np.array([bool(re.search('eye|lid|pupil', x, re.I)) for x in names])[self.main]
        self.eye, self.root = eye, None
        heads = [i for i, x in enumerate(names) if HEAD.fullmatch(x) and 'eff' not in x.lower()]
        if 'root' in self.options:
            self.root = names.index(self.options['root'])
        elif eye.any():
            carried = np.bincount(self.main[eye], minlength=n).astype(float)
            heads = [h for h in heads if not re.search('_[b-c]$', names[h], re.I)]

            def share(i):
                return carried[self.under(i)].sum()
            best = max(heads, key=lambda h: share(h) + 1e-3 * (names[h].lower() == 'head') - 1e-6 * len(self.above(h)), default=None)
            if best is not None and share(best) >= .3 * carried.sum():
                self.root = best
            else:
                i = int(carried.argmax())
                while share(i) < .85 * carried.sum() and joints[i].parent >= 0:
                    i = joints[i].parent
                self.root = i
        elif heads:
            self.root = min(heads, key=lambda h: (names[h].lower() != 'head', len(self.above(h))))
        self.named = self.root is not None and (self.root in heads or 'root' in self.options)
        if self.root is None:
            self.core, self.ahead = self.visible.copy(), np.array([0, 0, 1.])
            return
        head, keep, todo = self.under(self.root), np.zeros(n, bool), [self.root]
        while todo:
            i = todo.pop()
            keep[i] = True
            todo += [k for k in range(n) if joints[k].parent == i and (FACE.search(names[k]) or not SIDE.search(names[k]))]
        whole = head[self.main] & self.visible
        self.core = keep[self.main] & self.visible
        if (eye & head[self.main]).any():
            self.eye = eye & head[self.main]
        if self.core.sum() < 12:
            self.core = whole if whole.sum() >= 12 else self.visible.copy()
        ahead = self.world[self.root][:, :3] @ self.ib[self.root][:, :3] @ np.array([0, 0, 1.])
        self.ahead = ahead / max(1e-9, np.linalg.norm(ahead))

    def above(self, i):
        """a joint and all its parents"""
        line = [i]
        while self.m.joints[line[-1]].parent >= 0:
            line.append(self.m.joints[line[-1]].parent)
        return line

    def under(self, i):
        """mask over the joints: this one and all that hang from it (a joint always comes after its parent)"""
        out = np.zeros(len(self.m.joints), bool)
        out[i] = True
        for k, joint in enumerate(self.m.joints):
            out[k] |= joint.parent >= 0 and out[joint.parent]
        return out

    def first_texture(self, material):
        return next((x for x in material.textures if x.image is not None and x.flags & 15 == 0), None) if material else None

    def moved(self, me, k, x):
        """how far this frame moves one texture of a part: {0: across, 1: down}"""
        part = self._materials(me, k, self.motion)
        tracks = [t for one in part.texanims if one.aobj and one.tex_id == x.tex_id for t in one.aobj.tracks] if part else []
        return {t.kind - 2: track_value(t, self.time) for t in tracks if t.kind in (2, 3) and t.keys}

    def cut_outs(self):
        """{part: (coordinates of its first texture, [(mask, its coordinates, wrap)])}: parts whose further textures only take something away"""
        if self.masks is None:
            self.masks = {}
            for i, (me, k, _, (a, b)) in enumerate(self.parts):
                material = self.material(me)
                layers = [x for x in material.textures if x.image is not None and x.flags & 15 == 0] if material else []
                cut = [x for x in layers[1:] if x.flags >> 16 & 15 == 6 and x.flags >> 20 & 15 == 3]
                if not cut:
                    continue
                rows = []
                for x in cut:
                    uv = np.zeros((len(self.P), 2))
                    uv[a:b] = self.UV[a:b] if x.src == 4 else [v.uvx for v in me.verts]
                    rows.append((self.image(x), placed(uv, x, self.moved(me, k, x)), (x.wrap_s, x.wrap_t)))
                self.masks[i] = placed(self.UV, layers[0], self.moved(me, k, layers[0])), rows
        return self.masks

    def draw(self, view, size, fine=1, only=None, ids=None):
        """what the camera sees, size x size pixels, each the mean of fine x fine: colour times clearness, and clearness. view: (rotation, middle, side);
        only: these parts; ids: an array that gets the number of the part seen at each point"""
        rotation, middle, side = view
        w = size * fine
        scale, q = w / side, (self.points - middle) @ rotation.T
        normals = (self.normals @ rotation.T).astype(np.float32)
        xyz = np.stack([w / 2 + q[:, 0] * scale, w / 2 - q[:, 1] * scale, -q[:, 2] * scale], 1).astype(np.float32)
        lamp = np.array([-LIGHT['side'][0] if self.options.get('right') else LIGHT['side'][0], *LIGHT['side'][1:]], float)
        lamp /= np.linalg.norm(lamp)
        light = np.array([*lamp, *(LIGHT[k] for k in ('amb', 'dif', 'sky', 'rim', 'pw', 'top'))], np.float32)
        picture, depth, visible = np.zeros((w, w, 4), np.float32), np.full((w, w), 1e30, np.float32), self.there.astype(np.uint8)
        todo = []
        for i, (me, _, _, _) in enumerate(self.parts):
            alpha = self.solid[i]
            if i in self.left_out or alpha <= .004 or (only is not None and i not in only):
                continue
            material = self.material(me)
            render = material.rendermode if material else 0
            mode = (3 if render & NO_DEPTH else 2) if render & XLU else 1 if material and material.pe is not None else 0
            todo.append((1.5 if mode == 2 and alpha >= .99 else mode, i, mode, alpha))
        for _, i, mode, alpha in sorted(todo):
            me, k, triangles, _ = self.parts[i]
            material = self.material(me)
            x = self.first_texture(material)
            if material and material.pe is not None and mode in (2, 3) and material.pe[6] == 1:
                mode += 2
            if self.hidden is not None:
                triangles = triangles[~self.hidden[triangles].all(1)]
            layer = dict(triangles=triangles, xyz=xyz, normals=normals, visible=visible, light=light, alpha=alpha, mode=mode,
                         colour=[c / 255 for c in material.diffuse[:3]] if material else (1, 1, 1), cull=int(bool((me.pobj_flags or 0) & CULL_BACK)),
                         image_alpha=int(1 <= (x.flags >> 20 & 15 if x else 0) <= 5 or mode in (1, 3, 4, 5)),
                         lit=int(not material or bool(material.rendermode & LIT)))
            if x is not None:
                layer.update(uv=placed(self.UV, x, self.shift(me, k, self.motion, self.time)), image=self.image(x), wrap=(x.wrap_s, x.wrap_t))
            if i in self.cut_outs():
                cut_out(picture, depth, ids, i, layer, *self.cut_outs()[i])
            else:
                raster.draw(picture, depth, ids, i, **layer)
        return picture.reshape(size, fine, size, fine, 4).mean((1, 3)) if fine > 1 else picture


class Reflecting(Look):
    """a model of the disc with pictures that lie on it like a reflection: their coordinates are the way the surface faces, seen from the camera"""

    def __init__(self, data, eyes='', options=None):
        super().__init__(data, eyes, options)
        self.mirrors = []
        for me, _, _, span in self.parts:
            for x in self.material(me).textures:
                if x.image is not None and x.flags & 15 == 1:
                    x.flags &= ~15
                    self.mirrors.append(span)

    def draw(self, view, size, **settings):
        faces = self.normals @ view[0].T
        for a, b in self.mirrors:
            self.UV[a:b, 0], self.UV[a:b, 1] = .5 + .5 * faces[a:b, 0], .5 - .5 * faces[a:b, 1]
        return super().draw(view, size, **settings)


def placed(uv, x, moved):
    """a texture's coordinates as its scale, its place and this frame's movement set them"""
    across, down = [repeat / size if abs(size) > 1e-9 else 0 for repeat, size in ((x.repeat_s, x.scale[0]), (x.repeat_t, x.scale[1]))]
    turned = (1 / down if down else 0) if x.wrap_t == 2 else 0
    return np.stack([(uv[:, 0] - moved.get(0, x.trans[0])) * across, (uv[:, 1] - moved.get(1, x.trans[1]) - turned) * down], 1).astype(np.float32)


def rounds(triangles, xyz, cull):
    """the triangles in groups of which none covers another, in the order in which they are drawn"""
    p = xyz[:, :2].astype(float)[triangles]
    area = (p[:, 1, 0] - p[:, 0, 0]) * (p[:, 2, 1] - p[:, 0, 1]) - (p[:, 2, 0] - p[:, 0, 0]) * (p[:, 1, 1] - p[:, 0, 1])
    keep = np.flatnonzero((area > 1e-6) | ((area < -1e-6) & (not cull)))
    p = p[keep]
    p[area[keep] < 0] = p[area[keep] < 0][:, ::-1]
    edge = np.roll(p, -1, 1) - p
    out = np.stack([edge[:, :, 1], -edge[:, :, 0]], 2)
    out /= np.linalg.norm(out, axis=2, keepdims=True) + 1e-12
    d = np.einsum('iek,jvk->iejv', out, p, optimize=True) - np.einsum('iek,iek->ie', out, p)[:, :, None, None]
    apart = (d >= -.02).all(3).any(1)
    over, group = ~(apart | apart.T), np.zeros(len(keep), int)
    for q in range(len(keep)):
        if over[q, :q].any():
            group[q] = group[:q][over[q, :q]].max() + 1
    return [triangles[keep[group == i]] for i in range(group.max() + 1)] if len(keep) else []


def cut_out(picture, depth, ids, part, layer, uv, masks):
    """a part whose further textures cut something out of it: each round of its nearest points is drawn by itself, multiplied, then laid over the picture"""
    clear = layer['mode'] == 3
    plain = dict(layer, uv=None, image=None, wrap=(0, 0), colour=(1, 1, 1), alpha=1.0, mode=0, image_alpha=0, lit=0)
    for triangles in rounds(layer['triangles'], layer['xyz'], layer['cull']) if clear else [layer['triangles']]:
        near = depth.copy()
        raster.draw(np.zeros_like(picture), near, None, part, **dict(plain, triangles=triangles))
        near = np.where(near < depth, np.nextafter(near, np.float32(np.inf)), -np.inf).astype(np.float32)

        def sheet(**settings):
            out = np.zeros_like(picture)
            raster.draw(out, near.copy(), None, part, **dict(layer, triangles=triangles, mode=2, **settings))
            return out
        drawn = sheet(uv=uv)
        for image, places, wrap in masks:
            drawn *= sheet(uv=places, image=image, wrap=wrap, colour=(1, 1, 1), alpha=1.0, image_alpha=1, lit=0)[:, :, 3:4]
        a = drawn[:, :, 3:4]
        picture[:] = drawn + picture * (1 - a)
        a = a[:, :, 0]
        if ids is not None:
            ids[a >= .5] = part
        if not clear:
            depth[a > .004] = near[a > .004]
