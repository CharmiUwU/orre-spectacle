"""A finished battle model in numbers: its parts, its skin in any frame of a motion, what of it is shown, and a picture of it drawn off-screen."""
import ctypes
import os
from pathlib import Path
import subprocess
import numpy as np
import hsd_read
import hsdpose
import measure
import model as MM

XLU, NO_DEPTH = 1 << 30, 1 << 29
LIT = 4
CULL_BACK = 0x8000
FAINT = 10
_draw = []


def prepare(folder):
    """compile the rasteriser once, for every process that draws"""
    lib = Path(folder) / 'softdraw.so'
    if not lib.exists():
        new = lib.with_name('softdraw-%d.so' % os.getpid())
        subprocess.run(['cc', '-O3', '-shared', '-fPIC', '-o', new, Path(__file__).resolve().with_name('softdraw.c'), '-lm'], check=True)
        os.replace(new, lib)
    os.environ['SOFTDRAW'] = str(lib)


def drawer():
    if not _draw:
        _draw.append(ctypes.CDLL(os.environ['SOFTDRAW']))
    return _draw[0]


def _p(a, t):
    return a.ctypes.data_as(ctypes.POINTER(t))


def motion(b, section=FAINT):
    """which of a model file's motions a section plays"""
    s = 0x40 + measure.a32(measure.be32(b, 0)) + measure.a32(measure.be32(b, 4))
    return measure.be32(b, s + 0xD0 * section + 0x90)


class Look:
    """a model file opened (its bytes, or the path of the file)"""
    def __init__(self, src):
        b = src if isinstance(src, (bytes, bytearray)) else Path(src).read_bytes()
        self.pkx = b
        archive, _size, self.idle = measure.split(b)
        reader = hsd_read.Reader(archive)
        m = self.m = reader.read(True)
        self.materials = {i: o for o, i in reader.mat_at.items()}  # where each lies in the archive
        self.parts, self.tex, self.box = [], {}, None
        P, J, W, R, N, UV = [], [], [], [], [], []
        n, count = 0, {}
        for me in m.meshes:
            k = count.get(me.joint, 0)
            count[me.joint] = k + 1
            if m.joints[me.joint].hidden or not me.verts:
                continue
            for v in me.verts:
                ws = [] if me.rigid else list(v.weights or [])[:6]
                if not ws:
                    ws = [(me.joint, 1.0)]
                P.append(v.pos)
                J.append([j for j, _ in ws] + [0] * (6 - len(ws)))
                W.append([w for _, w in ws] + [0.] * (6 - len(ws)))
                R.append(bool(me.rigid) or not v.weights)
                N.append(v.nrm or (0, 1, 0))
                UV.append(v.uv or (0, 0))
            self.parts.append((me, k, np.array(me.tris, np.int32).reshape(-1, 3) + n, (n, n + len(me.verts))))
            n += len(me.verts)
        self.P = np.array(P, float).reshape(-1, 3)
        self.J = np.array(J, int).reshape(-1, 6)
        self.W = np.array(W, float).reshape(-1, 6)
        self.R = np.array(R, bool)
        self.N = np.array(N, float).reshape(-1, 3)
        self.UV = np.array(UV, np.float32).reshape(-1, 2)
        self.ib = np.array([j.inv_bind if j.inv_bind else [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0] for j in m.joints], float).reshape(-1, 3, 4)

    def end(self, i):
        return measure.anim_end(self.m.animations[i])

    def skin(self, i, f):
        """places and normals of every vertex at a frame of motion i, and which of them stand anywhere"""
        G = hsdpose.pose(self.m, self.m.animations[i] if i is not None else None, f)
        S = np.empty_like(G)
        S[:, :, :3] = G[:, :, :3] @ self.ib[:, :, :3]
        S[:, :, 3] = np.einsum('jik,jk->ji', G[:, :, :3], self.ib[:, :, 3]) + G[:, :, 3]
        out = np.zeros((len(self.P), 3))
        nn = np.zeros_like(out)
        ws = np.zeros(len(self.P))
        js = np.sqrt((G[:, :, 0] ** 2).sum(1))
        med = float(np.median(js[js > 0])) if (js > 0).any() else 1
        alive = js > 1e-3 * med
        for k in range(6):
            w = self.W[:, k] * alive[self.J[:, k]]
            if not w.any():
                continue
            m = np.where(self.R[:, None, None], G[self.J[:, k]], S[self.J[:, k]])
            out += w[:, None] * (np.einsum('vij,vj->vi', m[:, :, :3], self.P) + m[:, :, 3])
            nn += w[:, None] * np.einsum('vij,vj->vi', m[:, :, :3], self.N)
            ws += w
        ok = ws > .5
        out[ok] /= ws[ok][:, None]
        nn /= np.maximum(np.linalg.norm(nn, axis=1), 1e-9)[:, None]
        return out, nn, ok

    def _materials(self, me, k, i):
        anim = self.m.animations[i] if i is not None else None
        m = anim.materials.get(me.joint) if anim else None
        return m[k] if m and k < len(m) else None

    def alpha(self, me, k, i, f):
        """how solid a part is at a frame (the file keeps the track's value taken from 1), 0 when it is hidden"""
        a = self.m.materials[me.material].alpha if me.material is not None else 1.0
        m = self._materials(me, k, i)
        if m and m.aobj:
            for t in m.aobj.tracks:
                if t.kind == 10 and t.keys:
                    a = 1.0 - MM.track_value(t, f)
        return a

    def shift(self, me, k, i, f):
        """how far a part's picture is moved at a frame"""
        out = {}
        m = self._materials(me, k, i)
        for ta in m.texanims if m else ():
            for t in ta.aobj.tracks if ta.aobj else ():
                if t.kind in (2, 3) and t.keys:
                    out[t.kind - 2] = MM.track_value(t, f)
        return out

    def image(self, x):
        """a texture's picture as RGBA bytes, or None"""
        key = (x.image, x.tlut)
        if key not in self.tex:
            im = self.m.images[x.image]
            t = self.m.tluts[x.tlut] if x.tlut is not None else None
            out = np.zeros((im.height, im.width, 4), np.uint8)
            d = np.frombuffer(im.data, np.uint8)
            td = np.frombuffer(t.data if t else b'\0\0', np.uint8)
            u8 = ctypes.c_uint8
            ok = drawer().decode(im.format, im.width, im.height, _p(d, u8), ctypes.c_long(len(d)), t.format if t else 0, _p(td, u8), t.count if t else 0, _p(out, u8))
            self.tex[key] = out if ok else None
        return self.tex[key]

    def frame(self, i, f, size=200, yaw=35, box=None, bg=(60, 70, 85), ss=2, pitch=8, part=None):
        """a picture (size x size, RGBA) of a frame of motion i"""
        p, n, ok = self.skin(i, f)
        if box is None:
            if self.box is None:
                q, _n, o = self.skin(self.idle, 0)
                vis = np.zeros(len(q), bool)
                for me, k, _T, (a, b) in self.parts:
                    if self.alpha(me, k, self.idle, 0) > .02:
                        vis[a:b] = True
                q = q[o & vis] if (o & vis).any() else q
                self.box = (q.min(0), q.max(0))
            box = self.box
        lo, hi = box
        c = (lo + hi) / 2
        W = size * ss
        sc = W * .42 / max(1e-6, float(max(hi - lo)))
        a, t = np.radians(yaw), np.radians(pitch)
        ry = np.array([[np.cos(a), 0, -np.sin(a)], [0, 1, 0], [np.sin(a), 0, np.cos(a)]])
        rx = np.array([[1, 0, 0], [0, np.cos(t), -np.sin(t)], [0, np.sin(t), np.cos(t)]])
        r = rx @ ry
        q = (p - c) @ r.T
        nv = n @ r.T
        xyz = np.stack([W / 2 + q[:, 0] * sc, W * .56 - q[:, 1] * sc, -q[:, 2] * sc], 1).astype(np.float32)
        light = np.array([-.35, .75, .56])
        lit = np.clip(.62 + .5 * np.clip(nv @ light, -.4, 1), 0, 1.15).astype(np.float32)
        vis = ok.astype(np.uint8)
        img = np.zeros((W, W, 4), np.uint8)
        img[:] = tuple(bg) + (255,)
        zb = np.full((W, W), 1e30, np.float32)
        todo = []
        for ix, (me, k, T, _range) in enumerate(self.parts):
            if part is not None and ix not in part:
                continue
            al = self.alpha(me, k, i, f)
            if al <= .004:
                continue
            mt = self.m.materials[me.material] if me.material is not None else None
            rm = mt.rendermode if mt else 0
            tx = next((x for x in mt.textures if x.image is not None and (x.flags & 15) == 0), None) if mt else None
            im = self.image(tx) if tx else None
            blend = ((tx.flags >> 20) & 15) if tx else 0
            # The console's order: solid parts, then see-through parts that write depth, then those that write none.
            # A solid part that writes no depth comes first of all, so whatever is solid lies over it.
            no_depth = mt is not None and mt.pe is not None and mt.pe[0] & 0x10 and not mt.pe[0] & 0x20
            mode = 3 if (rm & XLU and rm & NO_DEPTH) or no_depth else 2 if rm & XLU else 1 if mt and mt.pe is not None else 0
            order = -1 if no_depth and not rm & XLU else 1.5 if rm & XLU and not rm & NO_DEPTH else mode
            todo.append((order, me, T, mt, tx, im, al, mode, k, blend))
        for _order, me, T, mt, tx, im, al, mode, k, blend in sorted(todo, key=lambda x: x[0]):
            uv = self.UV
            if tx is not None:
                sh = self.shift(me, k, i, f)
                tu, tv = sh.get(0, tx.trans[0]), sh.get(1, tx.trans[1])
                su, sv = [(rp / x if abs(x) > 1e-9 else 0) for rp, x in ((tx.repeat_s, tx.scale[0]), (tx.repeat_t, tx.scale[1]))]
                uv = np.stack([(uv[:, 0] - tu) * su, (uv[:, 1] - tv - ((1 / sv if sv else 0) if tx.wrap_t == 2 else 0)) * sv], 1).astype(np.float32)
            lt = lit if (not mt or mt.rendermode & LIT) else np.ones_like(lit)
            if mt and mt.pe is not None and mode in (2, 3) and mt.pe[6] == 1:
                mode = 5 if mode == 3 else 4
            col = np.array([x / 255 for x in (mt.diffuse[:3] if mt else (255, 255, 255))], np.float32)
            T = np.ascontiguousarray(T, np.int32)
            u8, fl = ctypes.c_uint8, ctypes.c_float
            drawer().draw(W, W, _p(img, u8), _p(zb, fl), len(T), _p(T, ctypes.c_int), _p(xyz, fl), _p(uv, fl), _p(lt, fl), _p(vis, u8),
                          _p(im, u8) if im is not None else None, im.shape[1] if im is not None else 0, im.shape[0] if im is not None else 0,
                          tx.wrap_s if tx else 0, tx.wrap_t if tx else 0, _p(col, fl), fl(al), mode, 1 if (me.pobj_flags or 0) & CULL_BACK else 0,
                          1 if (blend in (1, 2, 3, 4, 5) or mode in (1, 3, 4, 5)) else 0)
        if ss > 1:
            img = img.reshape(size, ss, size, ss, 4).mean((1, 3)).astype(np.uint8)
        return img
