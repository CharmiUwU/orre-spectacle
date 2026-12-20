"""measure.py: a battle model's drawn size in its idle motion, offline (read-only on the model bytes).
The model is skinned on sampled frames of its idle motion (the motion ModelSequence plays first: the first motion of
the first section, as host/packlooks.c pkx_measure finds it), every vertex of every shown mesh through the joints'
matrices of that frame (HSD's rule: sum of weight * World_j * inv_bind_j * position; rigid meshes by their joint),
with the bundled HSD reader."""
import struct, sys, math, os
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hsd_read
from model import mat_srt, mat_mul, J_ROTX, J_ROTZ, J_TRAX, J_TRAZ, J_SCAX, J_SCAZ
import model as M


def be32(b, o): return struct.unpack_from('>I', b, o)[0]
def a32(x): return (x + 31) & ~31


def layout(p):
    """'xd' or 'colo'"""
    if len(p) >= 0x84 and struct.unpack_from('>H', p, 0x1A)[0] == 0xC and be32(p, 0x10) <= 64:
        return 'xd'
    return 'colo'


def split(p):
    """(archive bytes, size class, idle motion index, section bytes list, header)"""
    if layout(p) == 'xd':
        dat_n, gpt, count, cls = be32(p, 0), be32(p, 8), be32(p, 0x10), struct.unpack_from('>i', p, 0x14)[0]
        slots = 0x84
        dat = a32(0x84 + count * 0xD0) + a32(gpt)
        xd = True
    else:
        dat_n, gpt, count, cls = be32(p, 0), be32(p, 4), be32(p, 8), struct.unpack_from('>i', p, 0xC)[0]
        dat = 0x40
        slots = 0x40 + a32(dat_n) + a32(gpt)
        xd = False
    idle = None
    c = be32(p, slots + 4)
    for k in range(min(c, 8)):
        m = slots + 0x8C + k * 8
        if (be32(p, m) != 0) == xd:
            idle = be32(p, m + 4)
            break
    return p[dat:dat + dat_n], cls, idle


def anim_end(anim):
    e = 0.0
    for a in anim.joints.values():
        if a: e = max(e, a.end)
    return e


def pose(model, anim, frame):
    out = []
    for i, x in enumerate(model.joints):
        s, r, p = list(x.scale), list(x.rot), list(x.pos)
        a = anim.joints.get(i) if anim else None
        if a:
            f = min(frame, a.end)
            for tr in a.tracks:
                k = tr.kind
                if not tr.keys: continue
                v = M.track_value(tr, f)
                if J_ROTX <= k <= J_ROTZ: r[k - J_ROTX] = v
                elif J_TRAX <= k <= J_TRAZ: p[k - J_TRAX] = v
                elif J_SCAX <= k <= J_SCAZ: s[k - J_SCAX] = v
        l = mat_srt(s, r, p)
        out.append(l if x.parent < 0 else mat_mul(out[x.parent], l))
    return np.array(out, dtype=np.float64).reshape(-1, 3, 4)


class Skin:
    """numpy arrays for fast skinning of every shown mesh"""
    def __init__(self, model):
        self.rig_j, self.rig_p = [], []
        sk_p, sk_j, sk_w = [], [], []
        self.tris = []   # (mesh vertex base, tris array) for silhouettes
        base = 0
        allp = []
        for me in model.meshes:
            if model.joints[me.joint].hidden or not me.verts:
                continue
            if me.rigid:
                for v in me.verts:
                    self.rig_j.append(me.joint); self.rig_p.append(v.pos)
            else:
                for v in me.verts:
                    ws = list(v.weights)[:6]
                    js = [j for j, w in ws] + [0] * (6 - len(ws))
                    wv = [w for j, w in ws] + [0.0] * (6 - len(ws))
                    sk_p.append(v.pos); sk_j.append(js); sk_w.append(wv)
        self.rig_j = np.array(self.rig_j, dtype=np.int64); self.rig_p = np.array(self.rig_p, dtype=np.float64).reshape(-1, 3)
        self.sk_p = np.array(sk_p, dtype=np.float64).reshape(-1, 3); self.sk_j = np.array(sk_j, dtype=np.int64).reshape(-1, 6)
        self.sk_w = np.array(sk_w, dtype=np.float64).reshape(-1, 6)
        ib = []
        for j in model.joints:
            ib.append(j.inv_bind if j.inv_bind else [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0])
        self.ib = np.array(ib, dtype=np.float64).reshape(-1, 3, 4)
        self.n = len(self.rig_p) + len(self.sk_p)

    def points(self, W):
        # a joint scaled to (almost) nothing hides what it carries (as the game's own measure, megafx mfx_jscale): its
        # vertices are left out (rigid), or its weights (skinned; a vertex with none left is left out)
        js = np.sqrt((W[:, :, 0] ** 2).sum(1))
        alive = js > 1e-3 * max(1e-9, float(np.median(js[js > 0])) if (js > 0).any() else 1.0)
        out = []
        if len(self.rig_p):
            m = W[self.rig_j]
            pr = np.einsum('vij,vj->vi', m[:, :, :3], self.rig_p) + m[:, :, 3]
            out.append(pr[alive[self.rig_j]])
        if len(self.sk_p):
            # S_j = W_j @ IB_j (affine 3x4)
            S = np.empty_like(W)
            S[:, :, :3] = W[:, :, :3] @ self.ib[:, :, :3]
            S[:, :, 3] = np.einsum('jik,jk->ji', W[:, :, :3], self.ib[:, :, 3]) + W[:, :, 3]
            acc = np.zeros((len(self.sk_p), 3)); wsum = np.zeros(len(self.sk_p))
            for k in range(6):
                w = self.sk_w[:, k] * alive[self.sk_j[:, k]]
                if not w.any(): continue
                m = S[self.sk_j[:, k]]
                acc += w[:, None] * (np.einsum('vij,vj->vi', m[:, :, :3], self.sk_p) + m[:, :, 3])
                wsum += w
            ok = wsum > 0.5
            out.append(acc[ok] / wsum[ok][:, None])
        return np.concatenate(out) if out else np.zeros((0, 3))


def measure(pkx, frames=12, keep_points=False):
    arc, cls, idle = split(pkx)
    r = hsd_read.Reader(arc)
    model = r.read(True)
    res = {'size_class': cls, 'idle': idle, 'joints': len(model.joints), 'anims': len(model.animations)}
    anim = model.animations[idle] if idle is not None and idle < len(model.animations) else None
    sk = Skin(model)
    res['verts'] = sk.n
    end = anim_end(anim) if anim else 0.0
    res['idle_end'] = end
    nf = frames if end > 0 else 1
    boxes = []
    pts_keep = None
    for i in range(nf):
        f = end * i / nf
        W = pose(model, anim, f)
        P = sk.points(W)
        if not len(P):
            continue
        boxes.append(list(P.min(0)) + list(P.max(0)) + [float(np.percentile(P[:, 1], 99.5)), float(np.percentile(P[:, 1], 0.5))])
        if keep_points and i == 0:
            pts_keep = P
    b = np.array(boxes)
    if len(b):
        res['box_frames'] = b[:, :6].round(4).tolist()
        med = np.median(b, axis=0)
        res['top'] = float(med[4]); res['bottom'] = float(med[1])
        res['top_max'] = float(b[:, 4].max()); res['bottom_min'] = float(b[:, 1].min())
        res['x'] = float(med[3] - med[0]); res['z'] = float(med[5] - med[2])
        res['top995'] = float(med[6]); res['bottom005'] = float(med[7])
    # the file's own idle box (bound_box), first frame and median over the set
    if anim is not None and getattr(anim, 'bounds', None):
        bb = np.array(anim.bounds)
        res['file_box0'] = [round(float(v), 4) for v in bb[0]]
        res['file_top_med'] = float(np.median(bb[:, 4])); res['file_bottom_med'] = float(np.median(bb[:, 1]))
    res['warnings'] = r.warnings[:6]
    if keep_points:
        return res, model, sk, anim
    return res


if __name__ == '__main__':
    import json
    p = open(sys.argv[1], 'rb').read()
    print(json.dumps(measure(p), indent=1)[:3000])
