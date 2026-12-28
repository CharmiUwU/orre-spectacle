"""A body map for every look.

Every .pkx has 17 animation sections, each with a table of 16 joints (origin, mouth, chest, tail, eyes, hands ...) on which
XD's moves put their effects. This module works the places out from the mesh and hangs small helper joints there: leaves
without mesh, without tracks, scale 1, with the model's own axes in the idle (as XD's own are). The tables then name the
helpers. Mesh, motions and skins stay as they are.

  Places          the rule: from the points a model of the games has itself where it has some (read from its files), else from
                  the mesh and the names of the bones
  from_sword      the mouth and the hands of a newer look whose Pokemon Sword has, too: Sword's own points, laid over the
                  newer body
  points.json     look -> point -> where, for what neither finds: a bone and an offset in its frame (cm, or the name of one
                  of Sword's effect points), or the name of another point of the look. Worked out on the bodies: the part
                  of the body that is at the muzzle in the moment of a shot; places by hand; and places for which two
                  answers are so near each other that the last bits would decide
  HINT            the looks on which the rule needs a hint
  SECTIONS, LEFT  where the maps of a look differ from section to section, as XD's own do: the left hand strikes; the horn,
                  the leek or the sting pecks; the flower opens
  FLY             and where a motion shows another mesh than the idle: birds with folded and with spread wings, ghosts that
                  leave their cup, a club
additional_1..5 are the centre of the head, the chest, the muzzle a shot leaves from (in section 12 that of the second
special), the top of the head or the horn, and the tongue. The helpers' names: pt_<point>.
"""
import collections
import json
import os
from pathlib import Path
import re
import struct

import numpy as np

from looks import LOOK
import overlay
from sources import archive

# the 16 entries of a body map and the point each takes. additional_1..4 are free on nearly all of XD's own models
ENTRIES = ('origin', 'mouth', 'chest', 'tail', 'eye_left', 'eye_right', 'hand_left', 'hand_right', 'additional_1',
           'additional_2', 'additional_3', 'additional_4', 'foot_left', 'foot_right', 'center', 'additional_5')
TAKES = {'additional_1': 'head', 'additional_2': 'chest', 'additional_3': 'shot', 'additional_4': 'top',
         'additional_5': 'tongue'}
# where XD's own maps differ from section to section, for the moves of XD that read them: look -> section -> entry ->
# point
SECTIONS = {
    'base/68': {13: {'additional_1': 'hand2_left', 'additional_2': 'hand2_right'}},  # Revenge: the second pair of hands
    'base/1': {0: {'additional_3': 'bulb'}, 1: {'tail': 'bulb'}},  # Solar Beam, Petal Dance
    'base/2': {0: {'additional_3': 'bulb'}, 3: {'tail': 'bulb'}},
    'base/102': {0: {'additional_3': 'mouth'}},
    'base/84': {7: {'mouth': 'hand_left'}},  # Peck, Fury Attack: Doduo's other head,
    'female/84': {7: {'mouth': 'hand_left'}},
    'base/15': {7: {'mouth': 'hand_right'}},  # Beedrill's sting,
    'mega/15-1': {7: {'mouth': 'hand_left'}},
}
# (Petal Dance: the flower)
for _k in 'base/44 female/44 base/45 female/45'.split(): SECTIONS[_k] = {3: {'tail': 'top'}}
for _k in """base/32 base/33 base/78 form/78-1 base/83 form/83-1 base/86 base/111 female/111 base/112 female/112
             base/118 female/118 base/127 mega/127-1 base/148 base/214 female/214 mega/214-1""".split():
    SECTIONS[_k] = {7: {'mouth': 'horn'}}  # and the tip of the horn (Farfetch'd: of the leek)
# birds (and Deoxys) whose spread wings are a mesh of their own, hidden or folded away at rest: the sections whose
# motion shows them; there the hands are their ends
FLY = {
    (1, 6, 8, 9, 10, 12, 13, 14): 'base/822',
    (1, 2, 3, 4, 5, 6, 7, 10, 12, 13, 14, 15): 'form/83-1 base/662 base/663 base/733',
    (1, 2, 3, 4, 5, 6, 7, 10, 12, 13, 15): 'base/17 base/18 base/397 female/397 base/398 female/398',
    (1, 2, 3, 4, 5, 6, 7, 12, 13, 14, 15): 'mega/18-1 mega/398-1 base/722 base/723 base/724',
    (1, 3, 5, 6, 10, 12, 13, 14): 'base/731',
    (1, 3, 5, 6, 12, 13, 14): 'form/724-1',
    (1, 6, 10, 12, 13, 14): 'base/16 base/396 female/396 base/661 base/931 form/931-1 form/931-2 form/931-3',
    (1, 6, 10, 12, 13): 'base/823 base/973',
    (1, 6, 12, 13, 14): 'base/519 base/580 base/821',
    (3, 5, 12): 'base/386',
}
for _s, _looks in FLY.items():
    for _k in _looks.split():
        for _i in _s:
            SECTIONS.setdefault(_k, {}).setdefault(_i, {}).update(hand_left='fly_left', hand_right='fly_right')
# (one wing alone, the left, strikes; for the right hand's part see LEFT)
for _k, _s in (('base/580', (2, 4, 7, 15)), ('base/822', (2, 3, 4, 5, 7, 15))):
    for _i in _s: SECTIONS[_k][_i] = {'hand_left': 'hand_right', 'hand_right': 'fly_left'}
# ghosts that leave their pot or cup as a mesh of their own: Polteageist comes out of the spout, Sinistea out of the
# cup and strikes with one big hand
_out = {'mouth': 'mouth2', 'additional_1': 'head2', 'additional_3': 'mouth2', 'additional_5': 'mouth2'}
SECTIONS['base/855'] = {i: dict(_out, eye_left='eye2_left', eye_right='eye2_right', hand_left='hand2_left',
                                hand_right='hand2_right') for i in (1, 6, 13)}
SECTIONS['base/854'] = {i: dict(_out, hand_left='mouth2', hand_right='mouth2') for i in (1, 6, 13)}
for _i in (2, 3, 4, 5, 7, 8, 9, 10, 12, 14, 15):
    SECTIONS['base/854'][_i] = dict.fromkeys(('hand_left', 'hand_right'), 'mouth' if _i in (8, 9, 10, 14)
                                             else 'hand2')
for _k in 'base/1017 form/1017-1 form/1017-2 form/1017-3'.split():
    # Ogerpon's club
    SECTIONS[_k] = {3: {'hand_right': 'club'}, 5: {'hand_right': 'club'}, 12: {'additional_3': 'club'}}
# attacks that show another mesh than the idle: Mega Barbaracle's four right hands become two large ones, Boltund's
# tail stands up, Koraidon's is a shorter one
SECTIONS['mega/689-1'] = {i: {'hand_right': 'hand2_right'} for i in (2, 3, 4, 5, 7, 15)}
SECTIONS['base/836'] = {i: {'tail': 'tail2'} for i in (1, 2, 3, 4, 5, 6, 7, 12, 13, 15)}
SECTIONS['base/1007'] = {i: {'tail': 'tail2'} for i in (3, 5)}
# XD's punches take `hand_right` of the blow's section for the hand that strikes; where the left one strikes, XD's own
# maps have the two hands changed over. Looks whose left hand strikes in the first blow (section 2 and all that play
# the same motion) and in the second (section 3)
LEFT = {
    2: """base/30 base/44 female/44 base/45 female/45 base/47 base/52 base/57 base/62 base/64 female/64 base/98
          base/99 base/107 base/112 female/112 base/120 base/142 base/212 female/212 base/248 base/256 female/256
          base/259 base/296 base/306 base/308 female/308 base/315 female/315 base/344 base/375 base/391 base/407
          female/407 base/454 female/454 base/466 base/486 base/571 base/572 base/574 base/593 female/593 base/623
          base/624 base/656 female/668 base/678 base/717 base/720 base/753 base/754 base/765 base/770 base/802
          base/818 base/856 base/857 base/861 base/875 base/889 base/894 form/52-2 form/892-1 mega/15-1 mega/212-1
          mega/282-1 mega/475-1""".split(),
    3: """base/64 female/64 base/146 base/217 female/217 base/288 base/297 base/425 base/531 base/624 base/643
          base/765 base/766 base/785 base/804 base/922 base/1015 form/74-1 form/146-1 form/800-1""".split(),
}
BLOWS = (2, 3, 4, 5, 7, 15)


# ---------------------------------------------------------------- matrices
def euler_matrix(r):
    """(..., 3) Euler angles, Rz Ry Rx -> (..., 3, 3)"""
    c, n = np.cos(r), np.sin(r)
    cx, cy, cz = c[..., 0], c[..., 1], c[..., 2]
    sx, sy, sz = n[..., 0], n[..., 1], n[..., 2]
    R = np.empty(r.shape[:-1] + (3, 3))
    R[..., 0, 0] = cz * cy
    R[..., 1, 0] = sz * cy
    R[..., 2, 0] = -sy
    R[..., 0, 1] = cz * sx * sy - cx * sz
    R[..., 1, 1] = sz * sx * sy + cx * cz
    R[..., 2, 1] = cy * sx
    R[..., 0, 2] = cz * cx * sy + sx * sz
    R[..., 1, 2] = sz * cx * sy - sx * cz
    R[..., 2, 2] = cy * cx
    return R


def matrix_euler(m):
    """a 3x3 rotation -> Euler angles of the same rule"""
    y = float(np.arcsin(np.clip(-m[2, 0], -1, 1)))
    if abs(m[2, 0]) < .999999:
        return (float(np.arctan2(m[2, 1], m[2, 2])), y, float(np.arctan2(m[1, 0], m[0, 0])))
    return (float(np.arctan2(-m[1, 2], m[1, 1])), y, 0.0)


def _recip(x): return np.where(np.abs(x) < 1e-10, 0.0, 1.0 / np.where(np.abs(x) < 1e-10, 1.0, x))


# ---------------------------------------------------------------- the model as arrays
class Body:
    """the converter's plain model: joints, drawn points with their weights, and joint matrices as the game poses them
    (cm)"""
    def __init__(s, model, mesh=True):
        sk = model['skeleton']
        root = sk[0]['name']
        # (a name twice: the last, as the converter has it)
        s.names = [b['name'] for b in sk]
        last = {n: i for i, n in enumerate(s.names)}
        par = [last.get(b['parent'] or (root if i else ''), -1) for i, b in enumerate(sk)]
        s.parent = [-1 if p == i or i == 0 else p for i, p in enumerate(par)]
        s.comp = [bool(b.get('flags', 0) & 1) for b in sk]
        s.bs = np.array([b['scale'] for b in sk], float)
        s.br = np.array([b['rotation'] for b in sk], float)
        s.bt = np.array([b['translation'] for b in sk], float)
        s.order, seen = [], set()
        def walk(i):
            if i in seen: return
            if s.parent[i] >= 0 and s.parent[i] not in seen: walk(s.parent[i])
            if i not in seen:
                seen.add(i)
                s.order.append(i)
        for i in range(len(sk)): walk(i)
        L = np.zeros((len(sk), 4, 4))
        L[:, :3, :3] = euler_matrix(s.br) * s.bs[:, None, :]
        L[:, :3, 3] = s.bt
        L[:, 3, 3] = 1
        s.bind = np.zeros((len(sk), 4, 4))
        for i in s.order: s.bind[i] = L[i] if s.parent[i] < 0 else s.bind[s.parent[i]] @ L[i]
        s.inv = np.linalg.pinv(s.bind)
        if mesh: s._points(model)
        s.rest = s._rest(model)

    def _points(s, model):
        P, J, X, T, s.parts = [], [], [], [], []
        n = 0
        for mesh in model['meshes']:
            m = (model.get('materials') or {}).get(mesh['material']) or {}
            if m.get('skip') or not mesh['triangles'] or (mesh.get('skip') and not mesh.get('_appear')):
                continue
            v = np.asarray(mesh['positions'], float)
            k = len(v)
            idx = np.zeros((k, 4), np.int32)
            wt = np.zeros((k, 4))
            for i, ws in enumerate(mesh['weights']):
                for q, (b, w) in enumerate(sorted(ws, key=lambda x: -x[1])[:4]):
                    idx[i, q] = b
                    wt[i, q] = w
            wt /= np.maximum(wt.sum(1, keepdims=True), 1e-9)
            t = np.asarray(mesh['triangles'], np.int64).reshape(-1, 3)
            t = t[(t < k).all(1)]
            used = np.zeros(k, bool)
            used[t.ravel()] = True
            P.append(v)
            J.append(idx)
            X.append(wt)
            T.append(t + n)
            s.parts.append(dict(name=mesh['name'], material=mesh['material'], shape=mesh.get('shape'), a=n, b=n + k, used=used,
                                shown=bool(mesh.get('_idle', True)) if mesh.get('_appear') else True))
            n += k
        s.P = np.concatenate(P) if P else np.zeros((1, 3))
        s.J = np.concatenate(J) if J else np.zeros((1, 4), int)
        s.W = np.concatenate(X) if X else np.array([[1., 0, 0, 0]])
        s.T = np.concatenate(T) if T else np.zeros((0, 3), int)
        s.ok = np.zeros(len(s.P), bool)  # (the points the idle draws)
        for p in s.parts:
            if p['shown']: s.ok[p['a']:p['b']] = p['used']
        if not s.ok.any(): s.ok[:] = True

    def _rest(s, model):
        """the joint matrices as the idle begins"""
        import switch2pkx as S
        parsed, slots, _used = S._motions(model)
        idle = slots[0][1]
        return s.world(parsed[idle[0]], [0.0])[0] if idle and idle[0] in parsed else s.bind[:, :3]

    def world(s, mot, frames):
        """(F, J, 3, 4): baselib's rule (HSD_JObjMakeMatrix): the scale gathered down the parents stays on each
        joint's own axes; a joint with flag 1 has its scale over its parent's own (convert._uncompensated)"""
        F, B = len(frames), len(s.names)
        t = np.asarray(frames, float)
        S, R, T = (np.repeat(x[None], F, 0) for x in (s.bs, s.br, s.bt))
        at = {}
        for i, n in enumerate(s.names): at.setdefault(n, []).append(i)
        for name, mb in mot['bones'].items():
            for i in at.get(name, ()):
                for c, keys in enumerate(mb['tracks']):
                    if not keys: continue
                    x = np.array([k[0] for k in keys], float)
                    y = np.array([k[1] for k in keys], float)
                    if 3 <= c < 6 and not mb.get('is_axis_angle'): y = np.unwrap(y)
                    (S, R, T)[c // 3][:, i, c % 3] = np.interp(t, x, y)
        W = np.zeros((F, B, 3, 4))
        own = S.copy()
        acc = [None] * B
        Rm = euler_matrix(R)
        for i in s.order:
            p = s.parent[i]
            if p >= 0 and s.comp[i]:
                d = S[:, p]
                own[:, i] = np.where(np.abs(d) > 1e-4, S[:, i] / np.where(np.abs(d) > 1e-4, d, 1), S[:, i])
            ps = acc[p] if p >= 0 else None
            acc[i] = own[:, i] * ps if ps is not None else own[:, i]
            L = Rm[:, i] * own[:, i][:, None, :]
            if ps is not None:
                L = L * (ps[:, None, :] * _recip(ps)[:, :, None])
                G = W[:, p]
                W[:, i, :, :3] = G[:, :, :3] @ L
                W[:, i, :, 3] = np.einsum('fij,fj->fi', G[:, :, :3], T[:, i]) + G[:, :, 3]
            else:
                W[:, i, :, :3] = L
                W[:, i, :, 3] = T[:, i]
        return W

    def skin(s, W):
        """the drawn points posed by joint matrices W (J, 3, 4)"""
        M = np.einsum('jab,jbc->jac', W, s.inv)
        h = np.concatenate([s.P, np.ones((len(s.P), 1))], 1)
        out = np.zeros_like(s.P)
        for k in range(4): out += s.W[:, k:k + 1] * np.einsum('vab,vb->va', M[s.J[:, k]], h)
        return out


# ---------------------------------------------------------------- what the rule cannot know
# look -> which head is the main one (face), bones that carry something else than the Pokemon (leave), arms that are
# called feelers (feelers: their letter), points that Sword's own joints put in the wrong place (mesh: they come from
# the mesh instead)
HINT = {
    'base/597': {'mesh': 'foot'},
    'base/102': {'face': 'spine_c'}, 'base/103': {'face': 'head_a'},
    'base/886': {'face': 'head_a'}, 'base/887': {'face': 'head_a'},
    'base/455': {'chin': 'head', 'face': 'upper_jaw'},
    'base/85': {'face': 'head_a'}, 'female/85': {'face': 'head_a'},
    'base/415': {'face': 'head_c'}, 'female/415': {'face': 'head_c'},
    'base/961': {'face': 'head_c'}, 'base/1019': {'face': 'head_a'},
    'base/924': {'face': 'head_a'}, 'base/925': {'face': 'head_a'}, 'form/925-1': {'face': 'head_a'},
    'mega/115-1': {'leave': ['waist_b']},
    # (of the three Tatsugiri the one in the middle)
    'mega/978-1': {'face': 'head_c', 'leave': ['root_waist_a', 'root_waist_b']},
    'mega/978-2': {'face': 'head_b', 'leave': ['root_waist_a', 'root_waist_c']},
    'mega/978-3': {'face': 'head_a', 'leave': ['root_waist_b', 'root_waist_c']},
    'form/845-1': {'leave': ['waist_b', 'waist_c']}, 'form/845-2': {'leave': ['waist_b', 'waist_c']},
    'base/71': {'feelers': 'b'}, 'base/949': {'feelers': 'a'},
    'base/386': {'feelers': 'a'}, 'form/386-1': {'feelers': 'a'}, 'form/386-3': {'feelers': 'a'},
}


# ---------------------------------------------------------------- the rule
def plain(n):
    """a bone's name in the newer games' way: LForeArm -> left_fore_arm, Spine2 -> spine_2"""
    if n.startswith('Eff') or '_' in n or n.islower(): return n.lower()
    m = re.match(r'([LR])(?=[A-Z])', n)
    k = n[1:] if m else n
    return ({'L': 'left_', 'R': 'right_'}[m.group(1)] if m
            else '') + re.sub(r'(?<=[a-z0-9])(?=[A-Z])|(?<=[A-Za-z])(?=\d)', '_', k).lower()


SIDE = {'left': 1, 'right': -1}
NOT_TRUNK = (r'arm|hand|finger|thumb|index|middle|ring|pinky|claw|leg|foot|toe|thigh|wing|tail|feeler|hair|ear(_|'
             r'$)|horn|cloth|skirt|shoulder|teeth|tongue|jaw|lid|(^|_)fin|flower|leaf|mane|whisker|antenna|nose|'
             r'eye|tooth|beak|lip|crotch|head')
NOT_FRONT = (r'arm|hand|finger|thumb|index|middle|ring|pinky|claw|leg|foot|toe|thigh|wing|tail|feeler|hair|ear(_|'
             r'$)|horn|cloth|skirt|shoulder|tongue|lid|(^|_)fin|flower|leaf|mane|whisker|crotch|antenna')
LIMB = (r'arm|hand|finger|thumb|index|middle|ring|pinky|claw|leg|foot|toe|thigh|wing|tail|feeler|antenna|whisker|'
        r'tongue|(^|_)ear(_|$)')
TOE = r'toe|index|thumb|middle|ring|pinky|finger|nail|claw|heel'
HAND = r'^%s_((upper|lower|[a-e])_)?(hand|palm|finger|fingerbase|index|middle|ring|pinky|thumb)(_|$)'


class Places:
    """the places of one model. A place is (bone index, offset in cm in that bone's frame, how it was found). Head,
    mouth, limbs and tail are worked out in the bind pose (straight, both sides alike) and follow their bone; centre,
    chest, back and underside in the idle, on the bone below them"""
    def __init__(s, body, own=None, sure=False, face=None, leave=(), feelers='', chin='', mesh=''):
        b = s.b = body
        s.names = [plain(n) for n in b.names]
        s.kids = collections.defaultdict(list)
        for i, p in enumerate(b.parent): s.kids[p].append(i)
        s.off = own or {}
        s.sure = sure
        s.face, s.feelers, s.chin, s.mesh = face, feelers, chin, mesh
        s.joint = b.bind[:, :3, 3]
        s.out = {i for i, n in enumerate(b.names) if n.startswith('Eff')}
        s.ok = b.ok.copy()
        for p in b.parts:  # (glow, smoke and sparks round the body are no skin)
            if re.match(r'glow|aura|effect|eff_|smoke|lightning', p['material'].lower()):
                s.ok[p['a']:p['b']] = False
        if s.ok.sum() < .3 * b.ok.sum(): s.ok = b.ok.copy()
        if leave:  # (parts of the model that are not the Pokemon's body)
            s.out |= set(s.under([b.names.index(n) for n in leave if n in b.names]))
            s.ok &= s.weight(s.out) < .5
        s.main = b.J[np.arange(len(b.J)), b.W.argmax(1)]
        s.idle = b.skin(b.rest)
        s.lo, s.hi = s.idle[b.ok].min(0), s.idle[b.ok].max(0)
        s.H = float((s.hi - s.lo).max())
        s.blo, s.bhi = b.P[s.ok].min(0), b.P[s.ok].max(0)
        s.B = float((s.bhi - s.blo).max())
        s.count = np.zeros(len(b.names))
        for k in range(4): np.add.at(s.count, b.J[s.ok, k], b.W[s.ok, k])
        T = b.T[s.ok[b.T].all(1)]
        a = np.linalg.norm(np.cross(s.idle[T[:, 1]] - s.idle[T[:, 0]], s.idle[T[:, 2]] - s.idle[T[:, 0]]), axis=1)
        s.size = np.zeros(len(b.P))
        for k in range(3): np.add.at(s.size, T[:, k], a / 6)
        s.at = {}
        for i, n in enumerate(s.names): s.at.setdefault(n, i)

    # ---- bones and skin
    def find(s, rx):
        r = re.compile(rx)
        return [i for i, n in enumerate(s.names) if i not in s.out and r.search(n)]

    def under(s, roots, stop=None):
        out, st, rx = [], list(roots), re.compile(stop) if stop else None
        while st:
            i = st.pop()
            if i in out or (rx and i not in roots and rx.search(s.names[i])): continue
            out.append(i)
            st += s.kids[i]
        return out

    def up(s, i):
        out = [i]
        while s.b.parent[i] >= 0:
            i = s.b.parent[i]
            out.append(i)
        return out

    def roots(s, c): return [i for i in c if not any(j in c for j in s.up(i)[1:])]

    def weight(s, S):
        m = np.zeros(len(s.names) + 1)
        m[list(S)] = 1
        return (s.b.W * m[s.b.J]).sum(1)

    def skin(s, S, w=.5, least=3):
        """the drawn points that follow the bones S"""
        x = s.weight(S)
        for t in (w, w / 2):
            M = s.ok & (x >= t)
            if M.sum() >= least: return M
        return None

    def area(s, M, V):
        """the middle of the surface M"""
        T = s.b.T[M[s.b.T].all(1)]
        if not len(T): return V[M].mean(0)
        a, c, d = V[T[:, 0]], V[T[:, 1]], V[T[:, 2]]
        A = np.linalg.norm(np.cross(c - a, d - a), axis=1) + 1e-9
        return (((a + c + d) / 3) * A[:, None]).sum(0) / A.sum()

    def ray(s, p, axis, sign, M, V):
        """where the line through p along an axis leaves the surface M on that side (None: it does not meet it)"""
        T = s.b.T[M[s.b.T].all(1)]
        if not len(T): return None
        u, v = [k for k in range(3) if k != axis]
        q = V[:, [u, v]] - np.asarray(p)[[u, v]]
        a, c, d = q[T[:, 0]], q[T[:, 1]], q[T[:, 2]]
        A = c[:, 0] * d[:, 1] - c[:, 1] * d[:, 0]
        B = d[:, 0] * a[:, 1] - d[:, 1] * a[:, 0]
        C = a[:, 0] * c[:, 1] - a[:, 1] * c[:, 0]
        S = A + B + C
        g = ((A >= 0) & (B >= 0) & (C >= 0) | (A <= 0) & (B <= 0) & (C <= 0)) & (np.abs(S) > 1e-9)
        if not g.any(): return None
        z = (A * V[T[:, 0], axis] + B * V[T[:, 1], axis] + C * V[T[:, 2], axis])[g] / S[g]
        return float(z.max() if sign > 0 else z.min())

    def follow(s, p, V, M, k=12):
        """the bone that carries most of the skin round p"""
        i = np.nonzero(M)[0]
        d = np.sqrt(((V[i] - p) ** 2).sum(1))
        w = collections.Counter()
        for q in np.argsort(d)[:k]:
            for j, x in zip(s.b.J[i[q]], s.b.W[i[q]]):
                if x > 0: w[int(j)] += float(x) / (d[q] + .01 * s.H)
        return w.most_common(1)[0][0]

    # ---- places
    def in_bind(s, p, i, how): return i, (s.b.inv[i] @ np.append(p, 1))[:3], how
    def in_idle(s, p, i, how):
        m = s.b.rest[i]
        return i, np.linalg.pinv(m[:, :3]) @ (np.asarray(p) - m[:, 3]), how
    def posed(s, x, W): return W[x[0]][:, :3] @ x[1] + W[x[0]][:, 3]
    def bound(s, x): return (s.b.bind[x[0]] @ np.append(x[1], 1))[:3]

    def given(s, k):
        """a point the newer games give themselves (None: missing, or it hangs on the root)"""
        if k not in s.off: return None
        bone, _s, _r, t = s.off[k]
        i = s.at.get(plain(bone or 'origin'))
        return None if i is None or i in s.out or s.names[i] == 'origin' else (i,
                (s.b.bind[i] @ np.append(np.array(t, float) * 100, 1))[:3])

    def near(s, p, M=None):
        """how far p is from the skin, in the bind pose, as a share of the size"""
        return float(np.sqrt(((s.b.P[s.ok if M is None else M] - p) ** 2).sum(1)).min()) / s.B

    # ---- the head
    def eye_skins(s):
        """(left eye, right eye, both) as masks: by the material, or by the bone names"""
        n = len(s.b.P)
        L, R, E = np.zeros(n, bool), np.zeros(n, bool), np.zeros(n, bool)
        for p in s.b.parts:
            if not p['shown']: continue
            m = p['material'].lower()
            g = np.zeros(n, bool)
            g[p['a']:p['b']] = p['used']
            g &= s.ok
            if re.match(r'l_eye|left_eye|eye_l|leye', m): L |= g
            elif re.match(r'r_eye|right_eye|eye_r|reye', m): R |= g
            elif re.match(r'(tra_)?eye', m): E |= g
        return L, R, E

    def head_bone(s):
        """the bone of the face: the head the eyes sit on"""
        if s.face: return s.at[s.face.lower()]
        g = [x for x in (s.given('effeye01'), s.given('effeye02')) if x]
        c = [i for i in s.find(r'(^|_)head(_|$)') if 'sub' not in s.names[i]]
        if not g and c:
            L, R, E = s.eye_skins()
            M = L | R | E
            if M.any():
                w = collections.Counter()
                for k in range(4):
                    for j, x in zip(s.b.J[M, k], s.b.W[M, k]): w[int(j)] += float(x)
                g = [(j, None) for j, _x in w.most_common(1)]
        for i, _p in g:
            for j in s.up(i):
                if j in c: return j
        if g:  # (eyes on a body without a head)
            i = g[0][0]
            while re.search('eye|lid', s.names[i]) and s.b.parent[i] > 0: i = s.b.parent[i]
            return i
        if 'head' in s.at and s.at['head'] not in s.out: return s.at['head']
        return max(c, key=lambda i: (s.count[i] > 5, -abs(s.joint[i][0]) / s.B, s.joint[i][2])) if c else None

    def socket(s, M):
        """the bone that carries the eye M (the eye and lid bones are left out: they turn and blink)"""
        w = np.zeros(len(s.names))
        rx = 'eye|lid|pupil|iris|brow'
        for k in range(4): np.add.at(w, s.b.J[M, k], s.b.W[M, k])
        i = int(w.argmax())
        if w[s.still(i, rx)] + w[i] < .4 * w.sum():  # (a ring of small bones round the eye: what they all hang on)
            c = [set(s.up(int(j))) for j in np.nonzero(w > .04 * w.sum())[0]]
            u = set.intersection(*c) if c else set()
            if u: i = max(u, key=lambda j: len(s.up(j)))
        return s.still(i, rx)

    def still(s, i, rx='lid|brow'):
        while re.search(rx, s.names[i]) and s.b.parent[i] > 0: i = s.b.parent[i]
        return i

    def eyes(s, h, near=.05):
        """{'left': (place, how, bone), 'right': ...} in the bind pose; empty: no eyes"""
        L, R, E = s.eye_skins()
        out = {}
        # (more than one head: this one's eyes)
        if h is not None and (s.face or len(s.find(r'(^|_)head(_|$)')) > 1 and not s.given('effeye01')):
            w = s.weight(s.under([h])) > .5
            if (w & (L | R | E)).any(): L, R, E = L & w, R & w, E & w
        for side, M, k in (('left', L, 'effeye02'), ('right', R, 'effeye01')):
            g = s.given(k)
            p = g[1] if g and not s.face else None
            if M.any() and p is not None and s.near(p, M) < near:
                Q = M & (((s.b.P - p) ** 2).sum(1) < (1.5 * near * s.B) ** 2)
                out[side] = (p, 'own', s.socket(Q))
            elif M.any(): out[side] = (s.area(M, s.b.P), 'eye', s.socket(M))
            elif p is not None and s.near(p) < near:
                Q = E & (((s.b.P - p) ** 2).sum(1) < (1.5 * near * s.B) ** 2)
                i = s.still(g[0])
                out[side] = (p, 'own', s.socket(Q) if Q.any() and 'eye' not in s.names[i] else i)
        if not out and E.any():
            x = s.b.P[:, 0] > (0 if h is None or abs(s.joint[h][0]) < .02 * s.B else s.joint[h][0])
            A, B = E & x, E & ~x
            if A.any() and B.any():
                out = {'left': (s.area(A, s.b.P), 'eye', s.socket(A)),
                       'right': (s.area(B, s.b.P), 'eye', s.socket(B))}
            else: out['left'] = (s.area(E, s.b.P), 'one eye', s.socket(E))
        if out and len(out) == 1:
            k = 'left' if 'left' in out else 'right'
            out['right' if k == 'left' else 'left'] = out[k]
        if out and out['left'][0][0] < out['right'][0][0] - .02 * s.B:
            out = {'left': out['right'], 'right': out['left']}  # (Makuhita, Probopass: named the other way round)
        return out

    def head_skin(s, h):
        M = s.skin(s.under([h],
                           r'ear(_|$)|hair|horn|feeler|arm|shoulder|wing|cloth|skirt|tail|leg|foot|spine|mane|fin|neck|hips'),
                   .5, 9) if h is not None else None
        return s.ok if M is None else M

    def head_middle(s, h, c):
        g = s.given('effheadcenter01')
        if g and not s.face and s.near(g[1]) < .35:
            return s.in_bind(g[1], h if h is not None and g[0] in s.up(h)[1:]
                             and len(s.find(r'(^|_)head(_|$)')) == 1 else g[0], 'own')
        if h is None: return c[:2] + ('body',)
        v = s.b.P[s.head_skin(h)]
        return s.in_bind((v.min(0) + v.max(0)) / 2, h, 'head')

    def jaw(s, h):
        """the bones of the lower jaw"""
        if s.chin: return [s.at[s.chin]]
        n = s.names
        up = set(s.find(r'upper_?(jaw|beak|lip|mouth)'))
        low = [i for i in s.find(r'jaw|beak|lip(_|$)|mouth|chin') if i not in up
               and not re.search('root|lid', n[i])]
        if h is not None and (s.face or len(s.find(r'(^|_)head(_|$)')) > 1):
            k = set(s.under([h]))
            low = [i for i in low if i in k]
        return low

    NO_LIP, LIP_TOO = r'tongue|teeth|tooth|upper|feeler|hair|whisker', r'upper'
    def lips(s, low, P, gap=.5, wide=.25):
        """the opening between the skin of the lower jaw and the skin above it, at its foremost near the middle
        line"""
        b, B = s.b, s.B
        wl = s.weight(s.under(low, s.NO_LIP))
        hang = s.weight(s.under(low, s.LIP_TOO))
        l = s.ok & (wl >= .5)
        if l.sum() < 3: return None
        xm = np.median(P[l, 0])
        band = max(wide * np.ptp(P[l, 0]) / 2, .012 * B)
        T = b.T[s.ok[b.T].all(1)]
        E = np.unique(np.sort(np.concatenate([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]]), 1), axis=0)
        def line(e):
            return np.concatenate([P[e[:, 0]] * (1 - t) + P[e[:, 1]] * t
                                   for t in (0, .33, .67, 1)]) if len(e) else np.zeros((0, 3))
        A, U = line(E[(wl[E] >= .5).all(1)]), line(E[(hang[E] <= .3).all(1)])
        A = A[np.abs(A[:, 0] - xm) <= band]
        if not len(A): return None
        U = U[(np.abs(U[:, 0] - xm) <= 1.5 * band + .01 * B) & (U[:, 2] > A[:, 2].min() - .05 * B)
              & (U[:, 1] > A[:, 1].min() - .05 * B) & (U[:, 1] < A[:, 1].max() + .15 * B)]
        if not len(U): return None
        i, d = overlay.nearest(A, U, 0.0)
        k = int((A[:, 2] - gap * d).argmax())
        if d[k] > .5 * B: return None
        return (A[k] + U[i[k]]) / 2, float(d[k] / B)

    def straight(s, j):
        """the skin as the idle has it, seen from bone j in its bind pose: the head straight, the jaw as open as in
        the idle"""
        m = s.b.rest[j]
        return ((s.idle - m[:, 3]) @ np.linalg.pinv(m[:, :3]).T) @ s.b.bind[j][:3, :3].T + s.b.bind[j][:3, 3]

    def mouth(s, h, e, hm):
        low = s.jaw(h)
        j = h if h is not None else s.b.parent[low[0]] if low else None
        r = s.lips(low, s.straight(j)) if low else None
        if r: return s.in_bind(r[0], s.face_bone(j, e), 'lips')
        j = s.face_bone(h if h is not None else s.trunk_bone(), e)
        M = s.skin(s.under([j], r'arm|hand|leg|foot|wing|tail|hair|ear(_|$)|feeler|horn'), .4, 9)
        M = s.ok if M is None else M
        if e:
            a, c = e['left'][0], e['right'][0]
            m = (a + c) / 2
            g = np.linalg.norm(a - c)
            chin = max(m[1] - s.b.P[M, 1].min(), 0)
            m[1] -= min(.5 * g, .6 * chin) if g > .04 * s.B else .45 * chin
            how = 'below the eyes'
        else:
            m = s.bound(hm)
            how = 'face'
        z = s.ray(m, 2, 1, M, s.b.P)
        m = np.array([m[0], m[1], m[2] if z is None else z])
        return s.in_bind(m, j, how)

    def face_bone(s, j, e):
        """the bone the face moves with: j, or what both eyes sit on below it (a body whose face has a bone of its
        own)"""
        k = e['left'][2] if e else j
        return k if e and k == e['right'][2] and k != j and j in s.up(k) and 'head' not in s.names[
                j] and not re.search('jaw|beak|head|eye', s.names[k]) and s.count[j] < s.count[k] else j

    def tongue(s, h, m):
        c = [i for i in s.find(r'(^|_)tongue') if s.count[i] > 1 and (h is None or h in s.up(i))]
        if not c: return m
        i = max(c, key=lambda i: len(s.up(i)))
        M = s.skin([i])
        if M is None: return m
        v = s.b.P[M]
        q = np.linalg.norm(v - s.joint[s.b.parent[i]], axis=1)
        return s.in_bind(v[q >= np.quantile(q, .9)].mean(0), i, 'tongue')

    def top(s, h, hm):
        """the tip of a horn in the middle, else the top of the head"""
        c = [i for i in s.find(r'(^|_)horn') if s.count[i] > 2 and not re.search('left|right', s.names[i])
             and h is not None and h in s.up(i)]
        mid = s.bound(hm)[0]
        for i in s.roots(c) if c else []:  # (a horn at the side is a lock of hair, a knot, a spike of the mane)
            M = s.skin(s.under([i]))
            if M is None: continue
            v = s.b.P[M]
            q = np.linalg.norm(v - s.joint[i], axis=1)
            v = v[q >= np.quantile(q, .97)].mean(0)
            if abs(v[0] - mid) < .06 * s.B: return s.in_bind(v, i, 'horn')
        m = s.posed(hm, s.b.rest)
        M = s.head_skin(h)
        y = s.ray(m, 1, 1, M, s.idle)
        if y is None or y < m[1]:
            v = s.idle[M]
            q = np.hypot(v[:, 0] - m[0], v[:, 2] - m[2])
            m = v[np.where(q <= max(.15 * s.H, np.sort(q)[min(8, len(q) - 1)]), v[:, 1], -1e9).argmax()].copy()
        else: m[1] = y
        return s.in_idle(m, s.still(s.follow(m, s.idle, M), 'eye|lid|brow|lash|tongue|teeth|tooth'), 'top')

    # ---- the body, in the idle
    def trunk_bone(s):
        for n in ('waist', 'spine_01', 'spine', 'hips', 'body'):
            if n in s.at and s.at[n] not in s.out: return s.at[n]
        return min(1, len(s.names) - 1)

    def trunk(s, rx=NOT_TRUNK, tail=False, least=.1):
        """the skin of the body without limbs, head, tail, hair (with them when the rest is next to nothing); a body
        with neither arms nor legs keeps its tail"""
        if tail or not s.legs and not s.arms: rx = rx.replace('|tail', '')
        if not s.legs: rx = rx.replace('|leg|foot|toe', '')  # (a foot that is no limb: the hem of a slime)
        if s.headless: rx = rx.replace('|jaw', '').replace('|lip', '')
        for q in (rx, rx.replace('|head', ''), rx.replace('|head', '').replace('|feeler', ''), None):
            if q is None: return s.ok
            r = re.compile(q)
            k = np.array([not r.search(re.sub('(left|right)_', '', n)) for n in s.names])
            M = s.ok & k[s.main]
            if s.size[M].sum() >= least * s.size[s.ok].sum(): return M

    def middle(s):
        g = s.given('effcenter01')
        if g and s.near(g[1]) < .6:
            q = s.posed(s.in_bind(g[1], g[0], ''), s.b.rest)
            m = .02 * s.H
            if (q > s.lo + m).all() and (q < s.hi - m).all(): return s.in_bind(g[1], g[0], 'own')
        v = s.idle[s.trunk()]
        return s.in_idle((v.min(0) + v.max(0)) / 2, s.trunk_bone(), 'body')

    def chest(s, c, hm):
        """the front of the body at the height of its middle, a little nearer to the head (in the bind pose; without
        legs in the idle)"""
        x = s.front(c, hm, s.trunk(NOT_FRONT), s.legs)
        if s.legs:  # (it must not go up with the head)
            a, b = s.posed(x, s.b.rest), s.posed(c, s.b.rest)
            if a[1] - b[1] > .25 * (s.hi[1] - s.lo[1]) or a[2] < b[2] - .02 * s.H:
                x = s.front(c, hm, s.trunk(), False)
        return x

    def front(s, c, hm, M, bind):
        V, H, p, q = (s.b.P, s.B, s.bound(c), s.bound(hm)) if bind else (s.idle, s.H, s.posed(c, s.b.rest),
                s.posed(hm, s.b.rest))
        x, y = p[0], p[1] + .15 * (q[1] - p[1])
        z = s.ray((x, y, 0), 2, 1, M, V)
        if z is None or z < p[2] - .02 * H:  # (no skin before the middle there: the foremost near that height)
            v = V[M]
            k = None
            for r in (.03, .06, .1, .16, .3):
                g = (np.abs(v[:, 0] - x) < max(r, .04) * H) & (np.abs(v[:, 1] - y) < r * H)
                if g.sum() >= 3 and v[g, 2].max() > p[2] - .02 * H:
                    k = v[g][v[g, 2].argmax()]
                    break
            k = v[v[:, 2].argmax()] if k is None else k
            x, y, z = (x, y, k[2]) if abs(k[0] - x) + abs(k[1] - y) < .04 * H else k
        p = np.array([x, y, z])
        i = s.follow(p, V, M)
        return s.in_bind(p, i, 'front') if bind else s.in_idle(p, i, 'front')

    def back(s, c):
        V = s.idle
        p = s.posed(c, s.b.rest)
        H = s.H
        limbs = np.array([not re.search(LIMB, n) for n in s.names])
        all_ = s.ok & limbs[s.main]
        for M in (s.trunk(), all_, s.ok):  # (the skin of the body; with hair, shell, cloth; all of it)
            z = s.ray(p, 2, -1, M, V)
            if z is not None and z < p[2] - .02 * H:
                p[2] = z
                return s.in_idle(p, s.follow(p, V, M), 'back')
        for M in (s.trunk(), all_):  # (nothing straight behind: the rearmost near by)
            v = V[M]
            for x, y in ((.05, .08), (.08, .15), (.12, .25)):
                g = v[(np.abs(v[:, 0] - p[0]) < x * H) & (np.abs(v[:, 1] - p[1]) < y * H)]
                if len(g) and g[:, 2].min() < p[2] - .005 * H:
                    q = g[g[:, 2].argmin()]
                    return s.in_idle(q, s.follow(q, V, M), 'back')
        v = V[s.trunk()]
        q = v[v[:, 2].argmin()]
        return s.in_idle(q, s.follow(q, V, s.ok), 'back')

    def underside(s, c):
        """where a body without feet stands or is lowest: the lowest skin next to the middle; the end of a tail that
        hangs straight down"""
        V = s.idle
        p = s.posed(c, s.b.rest)
        M = s.trunk()
        T = s.trunk(tail=True)
        v = V[T]
        q = v[v[:, 1].argmin()]
        if p[1] - q[1] > np.hypot(q[0] - p[0], q[2] - p[2]) and q[1] < V[M, 1].min() - .05 * s.H:
            M = T
        v = V[M]
        lo, hi = v[:, 1].min(), v[:, 1].max()
        g = v[v[:, 1] <= lo + .06 * (hi - lo)]
        q = g[np.hypot(g[:, 0] - p[0], g[:, 2] - p[2]).argmin()].copy()
        return s.in_idle(q, s.follow(q, V, M), 'underside')

    # ---- limbs, in the bind pose
    def pairs(s, side, rx):
        """bones of one side by the letter of their pair: {'': [...], 'a': [...]}"""
        out = collections.defaultdict(list)
        for i in s.find(rx % side):
            if re.search('sub|roll|twist', s.names[i]) or s.weight(s.under([i]))[s.ok].sum() <= 2:
                continue
            m = re.search(r'(?:hand|arm|leg|foot|wing|fin)_([a-z])(?:_|$)', s.names[i])
            out['lower' if 'lower' in s.names[i] else m.group(1) if m else ''].append(i)
        return out

    def hand(s, side):
        c = [i for i in s.find(HAND % side) if s.weight(s.under([i]))[s.ok].sum() > 3]
        # (the fingers of a tail are no hand)
        w = [i for i in c if re.search('hand|palm', s.names[i])]
        c = w or c
        if c:
            g = collections.defaultdict(list)
            for i in s.roots(c):
                m = re.search(r'hand_([a-z])(_|$)|_([a-e])_', s.names[i])
                g['lower' if 'lower' in s.names[i] else m.group(1) or m.group(3) if m else ''].append(i)
            if len(g) > 1 and s.many:
                # (six legs called arms: the foremost)
                return s.palm(g[max(g, key=lambda k: s.joint[g[k][0]][2])], side)
            return s.palm(max(g.values(), key=lambda x: s.weight(s.under(x))[s.ok].sum()), side)
        for rx in (r'^%s_((upper|lower)_)?arm(_|$)', r'^%s_((upper|lower)_)?wing(_|$)',
                   r'^%s_(front_leg|foreleg|leg_a|foot_a)(_|$)',
                   r'^%s_(fin|flipper|tentacle)(_|$)') + ((r'^%s_feeler_' + s.feelers + r'(_|$)',) if s.feelers
                else ()):
            g = s.pairs(side, rx)
            if not g or ('leg_a' in rx and not s.find(r'^%s_(leg|foot)_b' % side)): continue
            if 'arm(' in rx and len(g) > 1 and s.many:
                return s.tip(g[max(g, key=lambda k: s.joint[g[k][0]][2])])
            return s.tip([i for k in g.values() for i in k])
        # (one hand in the middle)
        c = [i for i in s.find(r'^(hand|palm)(_|$)') if s.weight(s.under([i]))[s.ok].sum() > 3]
        return s.palm(s.roots(c), side) if c else None

    def foot(s, side):
        for rx in (r'^%s_foot(_[a-z])?(_0\d)?$', r'^%s_toe', r'^%s_leg'):
            g = s.pairs(side, rx)
            if g:
                return s.sole(min((s.roots(x) for x in g.values()), key=lambda x: s.joint[x[0]][2]))
        if s.many:  # (legs called arms: the hindmost)
            g = s.pairs(side, r'^%s_(hand|arm)(_|$)')
            if len(g) > 1:
                return s.sole(s.roots(g[min(g, key=lambda k: s.joint[g[k][0]][2])]))
        return None

    def palm(s, r, side):
        """the middle of the hand's skin, towards the palm; the sole of a fore paw that stands on the ground"""
        M = s.skin(s.under(r))
        if M is None: return None
        i = max(r, key=lambda i: ('hand' in s.names[i], s.count[i]))
        if 'hand' not in s.names[i] and s.b.parent[i] >= 0: i = s.b.parent[i]
        v = s.b.P[M]
        lo, hi = v.min(0), v.max(0)
        f = s.idle[M]
        if s.legs and (lo[1] < s.blo[1] + .05 * (s.bhi[1] - s.blo[1]) or f[:, 1].min() < s.lo[1]
                       + .03 * (s.hi[1] - s.lo[1])):
            return s.sole(r, i, 'fore paw')
        z = np.linalg.norm(hi - lo)
        p = s.area(M, s.b.P) + np.array([-.06 * SIDE[side] * z, -.08 * z, 0])
        k = s.follow(p, s.b.P, M)
        return s.in_bind(p, k if i in s.up(k) and stem(s.names[k]) == stem(s.names[i]) else i, 'palm')

    def tip(s, c):
        """the end of an arm without a hand, or of a wing"""
        r = s.roots(c)
        i = max(r, key=lambda i: s.weight(s.under([i]))[s.ok].sum())
        ch = [j for j in s.under([i]) if s.count[j] > 2] or [i]
        far = max(ch, key=lambda j: len(s.up(j)) + 1e-3 * np.linalg.norm(s.joint[j] - s.joint[i]))
        M = s.skin(s.under([far]))
        if M is None: return None
        v = s.b.P[M]
        q = np.linalg.norm(v - s.joint[i], axis=1)
        return s.in_bind(v[q >= np.quantile(q, .92)].mean(0), far, 'tip')

    def sole(s, r, bone=None, how='sole'):
        """the middle of the lowest part of a foot (the idle's lowest when the bind pose holds it another way)"""
        i = bone if bone is not None else r[0]
        M = s.skin(s.under(r))
        if M is None: return None
        v = s.b.P[M]
        lo, hi = v.min(0), v.max(0)
        g = v[:, 1] <= lo[1] + .15 * (hi[1] - lo[1])
        q = v[g]
        p = np.array([(q[:, 0].min() + q[:, 0].max()) / 2, lo[1], (q[:, 2].min() + q[:, 2].max()) / 2])
        f = s.idle[M]
        x = s.in_bind(p, i, how)
        y = s.posed(x, s.b.rest)
        low = f[:, 1].min()
        if y[1] < low - .02 * s.H or y[1] > low + .06 * s.H or np.sqrt(((f - y) ** 2).sum(1)).min() > .04 * s.H:
            q = f[f[:, 1] <= low + .12 * np.ptp(f[:, 1]) + 1e-6]
            p = np.median(q, 0)
            p[1] = low
            x = s.in_idle(p, i, how)
            y = p
        if bone is None:  # (a leg of many bones: the one that carries its lowest part, not a toe)
            k = s.carrier(np.nonzero(M)[0][f[:, 1] <= low + .12 * np.ptp(f[:, 1]) + 1e-6], TOE, r)
            if k != i and (not re.search('foot', s.names[i]) or stem(s.names[k]) == stem(s.names[i])):
                x = s.in_idle(y, k, how)
        return x

    def carrier(s, v, rx, roots):
        """the bone below the roots that carries most of the points v; from the bones named rx up to what they hang
        on"""
        k = set(s.under(roots))
        for r in (rx, rx + '|feeler|hair|cloth|fur|mane'):  # (fur only if one tuft alone is the foot)
            w = collections.Counter({roots[0]: 1e-9})
            for j, x in zip(s.b.J[v].ravel(), s.b.W[v].ravel()):
                j = int(j)
                if x <= 0 or j not in k: continue
                while re.search(r, s.names[j]) and j not in roots: j = s.b.parent[j]
                w[j] += float(x)
            i, x = w.most_common(1)[0]
            if x > .6 * sum(w.values()): break
        return i

    def tail(s, c):
        n = s.names
        t = [i for i in s.find(r'(^|_)tail') if s.count[i] > 1.5 and 'lod' not in n[i]]
        if t:
            depth = {i: len([j for j in s.up(i) if 'tail' in n[j]]) for i in t}
            ends = [i for i in t if not any(j in t for j in s.under([i])[1:])]
            mid = [i for i in ends if not re.search('left|right', n[i])]
            long = max(depth[i] for i in ends)
            # (two tails, or the middle one is only a stub)
            if not mid or max(depth[i] for i in mid) < .6 * long: mid = ends
            p = s.bound(c)
            i = max(mid, key=lambda i: (depth[i], round(float(np.linalg.norm(s.joint[i] - p)) / s.B, 2),
                                        'left' in n[i]))
            M = s.skin([i], .5)
            while M is None and s.b.parent[i] in t:
                # (the last bone may carry next to nothing)
                i = s.b.parent[i]
                M = s.skin([i], .5)
            if M is not None:
                a = s.joint[i]
                j = s.b.parent[i]
                o = s.joint[j] if j >= 0 and np.linalg.norm(a - s.joint[j]) > .01 * s.B else p
                d = a - o
                d = d / (np.linalg.norm(d) + 1e-9)
                v = s.b.P[M]
                q = (v - a) @ d
                return s.in_bind(v[q >= np.quantile(q, .95)].mean(0), i, 'tail')
        return s.back(c)

    # ---- all of them
    GAMES = dict(mouth=('effmouth01',), eye_left=('effeye02', 'effeye01'), eye_right=('effeye01', 'effeye02'),
                 hand_left=('effhand02', 'efffoot04'), hand_right=('effhand01', 'efffoot03'),
                 foot_left=('efffoot02', 'efffoot01'), foot_right=('efffoot01',), tail=('efftail01',),
                 head=('effheadcenter01',), center=('effcenter01',))

    def games(s):
        """the points Sword's models carry themselves (01 is the right one of a pair, 02 the left one; the fore paws
        are feet 03 and 04)"""
        out = {}
        for k, names in s.GAMES.items():
            for n in names:
                g = s.given(n)
                if g:
                    out[k] = s.in_bind(g[1], g[0], 'Sword')
                    break
        return out

    def all(s, more=None):
        """{point: place}; more: places that are known better than by the rule"""
        s.legs = any(s.pairs(d, r'^%s_(foot|leg|toe)(_|$)') for d in SIDE)
        s.arms = any(s.pairs(d, r'^%s_(hand|arm|wing)(_|$)') for d in SIDE)
        s.many = not s.legs and len({re.sub(r'.*?_([a-z])(_.*|$)', r'\1', s.names[i])
                                     for i in s.find(r'^left_arm_[a-z](_|$)')}) > 1
        known = {k: v for k, v in s.games().items() if k.split('_')[0] not in s.mesh} if s.sure else {}
        known.update(more or {})
        out = {}
        h = s.head_bone()
        s.headless = h is None or 'head' not in s.names[h]
        e = s.eyes(h)
        c = out['center'] = known.get('center') or s.middle()
        hm = out['head'] = known.get('head') or s.head_middle(h, c)
        m = out['mouth'] = known.get('mouth') or s.mouth(h, e, hm)
        j = h if h is not None else hm[0]
        for d in SIDE:
            if e:
                out['eye_' + d] = s.in_bind(e[d][0], e[d][2] if e[d][2] is not None else j, e[d][1])
            else:
                p = s.bound(hm) + np.array([.06 * SIDE[d] * s.B, 0, 0])
                z = s.ray(p, 2, 1, s.head_skin(h), s.b.P)
                p[2] = s.bound(m)[2] if z is None else z
                out['eye_' + d] = s.in_bind(p, j, 'none')
            out['hand_' + d], out['foot_' + d] = known.get('hand_' + d) or s.hand(d), known.get('foot_'
                    + d) or s.foot(d)
        for k in ('hand', 'foot'):
            a, b = out[k + '_left'], out[k + '_right']
            out[k + '_left'], out[k + '_right'] = a or b, b or a
        if out['hand_left'] is None: out['hand_left'] = out['hand_right'] = m[:2] + ('mouth',)
        if out['foot_left'] is None: out['foot_left'] = out['foot_right'] = s.underside(c)
        out['tail'] = known.get('tail') or s.tail(c)
        out['chest'] = s.chest(c, hm)
        out['top'] = s.top(h, hm)
        out['tongue'] = s.tongue(h, m)
        out['shot'] = s.shot(m)
        out.update({k: v for k, v in known.items() if k in out})
        a, b = s.bound(out['eye_left'])[0], s.bound(out['eye_right'])[0]
        for only in ((), ('mouth', 'chest')):  # (twice: settle() may bring them beside it again)
            if a - b > .02 * s.B or abs(a + b) < .02 * s.B:
                # (else one eye shows: a face that is not even)
                out['mouth'] = s.centred(out['mouth'], (a + b) / 2, s.head_skin(h))
            out['chest'] = s.centred(out['chest'], 0., s.ok)
            s.settle(out, only)
        if a - b > .02 * s.B and abs((a + b) / 2 - s.bound(hm)[0]) < .03 * s.B:
            out['top'] = s.crown(out['top'], (a + b) / 2, h, hm)
        for k in ('hand_left', 'hand_right'):
            if out[k][2].startswith('mouth'): out[k] = out['mouth'][:2] + ('mouth',)
        return out

    def shot(s, m):
        """the muzzle. The games start a shot at a point that stands still before the body; which part of the body is
        there shows only at the moment of the shot, and points.json has it from there where it is another. Here: the
        mouth, if it is about as near to that point in the idle as the nearest skin; else that skin"""
        if 'effrangeattack01' not in s.off: return m
        bone, _s, _r, t = s.off['effrangeattack01']
        i = s.at.get(plain(bone or 'origin'))
        if i is None or not np.any(t): return m  # (left at the root: the game did not set it)
        p = s.posed(s.in_bind((s.b.bind[i] @ np.append(np.array(t, float) * 100, 1))[:3], i, ''), s.b.rest)
        V = s.idle
        k = np.nonzero(s.ok)[0]
        d = np.sqrt(((V[k] - p) ** 2).sum(1))
        q = V[k[d.argmin()]]
        j = s.follow(q, V, s.ok)
        return m if np.linalg.norm(s.posed(m, s.b.rest)
                                   - p) < d.min() + .1 * s.H or re.search('foot|toe|leg|crotch',
                s.names[j]) else s.in_idle(q, j, 'before the shot')

    def centred(s, x, mid, M):
        """a point of the middle line which the rule put beside it, on a face or a body that is its own mirror image
        there (in the bind pose): back on the line"""
        p = s.bound(x)
        d = p[0] - mid
        r = np.array([mid - d, p[1], p[2]])
        B, V = s.B, s.b.P
        if abs(d) < .012 * B or x[2] == 'Sword' or s.near(r) > s.near(p) + .015: return x
        a, b = (s.ray((v, p[1], 0), 2, 1, M, V) for v in (mid, p[0]))
        q = np.array([mid, p[1], p[2]])
        if a is not None and b is not None and abs(a - b) < .15 * B: q[2] += a - b
        i = x[0]
        if abs(mid) < .02 * B and (re.search('left|right', s.names[i]) or abs(s.joint[i][0]) > .02 * B):
            i = s.follow(q, V, s.ok & np.array([not re.search('left|right', n) for n in s.names])[s.main])
        y = s.in_bind(q, i, x[2])
        g = lambda t: np.sqrt(((s.idle[s.ok] - s.posed(t, s.b.rest)) ** 2).sum(1).min()) / s.H
        return x if s.near(q) > s.near(p) + .03 or g(y) > g(x) + .03 else y

    def crown(s, x, mid, h, hm):
        """the top of a head that is its own mirror image, when it came out far beside the middle: the highest skin on
        the head's middle line"""
        if x[2] != 'top' or abs(s.bound(x)[0] - mid) < .08 * s.B: return x
        M = s.head_skin(h)
        c, m, v = s.posed(hm, s.b.rest), s.posed(x, s.b.rest), s.idle
        q = np.hypot(v[:, 0] - c[0], v[:, 2] - c[2])
        k = np.where(M & (np.abs(s.b.P[:, 0] - mid) < .03 * s.B) & (q < .25 * s.H), v[:, 1] - .5 * q, -1e9).argmax()
        return x if q[k] >= .25 * s.H or abs(s.b.P[k, 0] - mid) >= .03 * s.B or v[k,
                1] < m[1] - .04 * s.H else s.in_idle(v[k].copy(),
                                                     s.still(s.follow(v[k], v, M),
                    'eye|lid|brow|lash|tongue|teeth|tooth'), 'top')

    ON_SKIN = {'mouth': .06, 'chest': .05, 'tail': .05, 'eye_left': .06, 'eye_right': .06, 'hand_left': .05,
               'hand_right': .05, 'foot_left': .05, 'foot_right': .05, 'top': .05, 'tongue': .06}

    def settle(s, out, only=()):
        """in the idle every place lies inside the model's own box, and what belongs on the skin is on the skin"""
        V = s.idle[s.ok]
        for k, x in out.items():
            if only and k not in only: continue
            p = s.posed(x, s.b.rest)
            q = np.clip(p, s.lo, s.hi)
            if k in s.ON_SKIN and x[2] != 'Sword':
                d = np.sqrt(((V - q) ** 2).sum(1))
                i = d.argmin()
                if d[i] > s.ON_SKIN[k] * s.H: q = V[i]
            if np.abs(q - p).max() > 1e-6:
                d = np.linalg.norm(q - p) / s.H
                out[k] = s.in_idle(q, x[0], x[2] + (', moved %.2f' % d if d > .02 else ''))
        return out


def stem(name):
    """a bone's name without its number in a chain"""
    return re.sub(r'_?\d+$', '', name)


# ---------------------------------------------------------------- what a look's own files say
def sword_own(b):
    """the effect points of a Sword skeleton (its Eff joints), written as the newer games write theirs: name -> [bone,
    scale, turn, place in metres]"""
    out = {}
    for i, n in enumerate(b.names):
        p = b.parent[i]
        if n.startswith('Eff') and p >= 0:
            out['effrangeattack01' if n == 'EffShoot01_01' else n.lower().replace('_', '')] = [b.names[p],
                    (1, 1, 1), (0, 0, 0), ((b.inv[p] @ np.append(b.bind[i][:3, 3], 1))[:3] / 100).tolist()]
    return out


def locators(fs, folder, mid):
    """the same of a newer model: a small .trskl of points beside it. Legends: Arceus names it
    (locators/<model>_eff.trskl); Scarlet's and Z-A's have no known name, but they lie in the model's own pack and are
    the only small files there that speak of eff_ points"""
    from fb import T
    found = []
    d = fs.read(folder + 'locators/' + mid + '_eff.trskl')
    if d: found = [d]
    elif hasattr(fs, '_pack'):
        import subprocess, tempfile, trpfs
        from gfpak import fnv1a64
        for h, t in fs._pack(fs.file_pack[fnv1a64(folder + mid + '.trmdl')]).items():
            kind, size, d = t.sc(1, 'b'), t.sc(3, 'Q'), bytes(t.vbytes(4))
            if not 200 <= size <= 9000: continue
            if kind not in (-1, 0) and size != len(d):
                with tempfile.TemporaryDirectory() as q:
                    open(q + '/in', 'wb').write(d)
                    subprocess.run([trpfs.OOZ, q + '/in', q + '/out', str(size)], check=True,
                                   stderr=subprocess.DEVNULL)
                    d = open(q + '/out', 'rb').read()
            if any(w in d for w in (b'eff_mouth', b'EffMouth', b'eff_center', b'EffCenter', b'eff_attack')):
                found.append(d)
    out = {}
    for d in sorted(found, key=len):
        for e in T.root(d).vtables(1):
            x = e.table(1)
            out.setdefault(e.str(0).lower().replace('_', ''),
                           [e.str(6), x.scs(0, '3f', (1, 1, 1)), x.scs(1, '3f', (0, 0, 0)),
                            x.scs(2, '3f', (0, 0, 0))])
    return out


# ---------------------------------------------------------------- what Sword knows of a look of the newer games
# Sword gives every model a mouth, eyes, hands, feet and a tail of its own. Where it has the same Pokemon, its body is laid
# over the newer one; the mouth and the hands are taken from it, and a tail where the rule has none. Looks on which places
# of the rule stay (the bodies differ there, or a point came to lie on the wrong part), and looks on which more is taken
STAYS = {
    'mega/384-1': 'mouth hand tail', 'mega/530-1': 'mouth hand tail', 'base/854': 'mouth hand tail',
    'base/870': 'mouth hand tail', 'base/443': 'mouth', 'form/845-2': 'mouth', 'mega/531-1': 'mouth',
    'mega/623-1': 'mouth', 'base/596': 'hand', 'base/867': 'hand', 'base/893': 'hand', 'form/893-1': 'hand',
}
MORE = {
    'base/5': 'tail', 'base/80': 'tail', 'base/259': 'tail', 'base/260': 'tail', 'base/435': 'tail', 'base/545': 'tail',
    'base/587': 'tail', 'base/90': 'foot', 'base/91': 'foot', 'base/544': 'foot', 'base/764': 'foot',
    'base/858': 'foot', 'base/610': 'eye', 'base/649': 'eye', 'form/649-1': 'eye', 'form/649-2': 'eye',
    'form/649-3': 'eye', 'form/649-4': 'eye', 'base/875': 'eye',
}
# the bone such a point goes with, where it is not the one the rule has (a rider's mouth is the horse's)
BONE = {'form/898-1': {'mouth': 'head_a'}, 'form/898-2': {'mouth': 'head_a'}, 'base/80': {'tail': 'feeler_a'}}


class Still(Body):
    """a model without its motions"""
    def _rest(s, model): return None


def sword_models(number):
    """[(name, file)] of the models Sword has with this number (pm0025), without the giant ones"""
    folders = {game: os.environ['ROM_' + game] for game in ('sword', 'sword-base')}
    found = {p.stem for f in folders.values() for p in Path(f, 'bin/archive/pokemon').glob(number + '_*.gfpak')}
    return [(name, archive(name, folders)) for name in sorted(found) if '_81_' not in name]


def sword_model(name, path):
    import gfpak
    import sword
    return sword.read_model(gfpak.GFPak(path).read('bin/pokemon/%s/mdl/%s.gfbmdl' % (name, name)))


def sword_body(name, path):
    """(the points of all meshes, {effect point: where it is}) of a Sword model in its bind pose"""
    model = sword_model(name, path)
    b = Still(model, mesh=False)
    return (np.concatenate([np.asarray(m['positions'], float)[:, :3] for m in model['meshes']]),
            {n.lower(): m[:3, 3] for n, m in zip(b.names, b.bind) if n.startswith('Eff')})


def from_sword(look, number, q, given):
    """{point: place} on the body of q, from the Sword model that fits it best; given: the look's places from
    points.json"""
    P, best = q.b.P[q.b.ok].astype(np.float32).astype(float), None
    for name, path in sword_models(number):
        Q, points = sword_body(name, path)
        fit, left = overlay.lay(Q, P)
        score = left[0] + left[2] + .3 * (left[1] + left[3])
        if best is None or score < best[0]: best = score, Q, points, fit, left
    if best is None: return {}
    _score, Q, points, fit, left = best
    alike = max(round(x, 4) for x in left[:2]) <= .004
    rule, out = q.all(given), {}
    for k, names in q.GAMES.items():
        part, how, i = k.split('_')[0], rule[k][2].split(',')[0], rule[k][0]
        n = next((n for n in names if n in points), None)
        if part in ('head', 'center') or n is None or part == 'eye' and n != names[0]: continue
        if alike: p, apart = fit[0] * fit[1] @ points[n] + fit[2], left[0]
        else: p, apart = overlay.patch(points[n], Q, P, fit)
        if round(apart, 4) > (.0105 if part == 'hand' and how != 'mouth' else .02): continue
        p = p.round(4)
        if part in ('hand', 'foot', 'tail'):
            # (the rule's bone, if the point is at its skin; else the bone of the skin round the point)
            M = q.skin(q.under([i])) if how in ('palm', 'tip', 'fore paw', 'sole', 'tail') else None
            if M is None or np.sqrt(((q.b.P[M] - p) ** 2).sum(1)).min() > .05 * q.B: i = q.follow(p, q.b.P, q.ok)
        if k in BONE.get(look, {}): i = q.b.names.index(BONE[look][k])
        out[k] = q.in_bind(p, i, 'sword')
    stays, more = STAYS.get(look, '').split(), MORE.get(look, '').split()
    eyes = [k for k in ('eye_left', 'eye_right') if k in out and rule[k][2] in ('eye', 'own')]
    if 'mouth' in out and len(eyes) == 2 and 'eye' not in more:
        # (the two may hold their heads a little differently: the eyes, which the mesh shows, tell how much)
        d = np.array([q.bound(rule[k]) - q.bound(out[k]) for k in eyes])
        m = d.mean(0)
        moved, apart = np.linalg.norm(m) / q.B, np.linalg.norm(d[0] - d[1]) / q.B
        if moved > .12 or apart > .08: del out['mouth']  # (another face)
        elif moved > .01 and apart < .04: out['mouth'] = q.in_bind(q.bound(out['mouth']) + m, out['mouth'][0], 'sword')
    take = [p for p in ('mouth', 'hand', *more) if p not in stays]
    if rule['tail'][2].split(',')[0] == 'back' and 'tail' not in stays: take.append('tail')
    return {k: x for k, x in out.items() if k.split('_')[0] in take}


def sides(q, places):
    """Sword's left and right by number are now and then the other way round"""
    for k in ('eye', 'hand', 'foot'):
        a, b = places[k + '_left'], places[k + '_right']
        if (a[2].lower().startswith('sword') and b[2].lower().startswith('sword')
                and (q.bound(a) - q.bound(b))[0] / q.B < -.005
                and (q.posed(a, q.b.rest) - q.posed(b, q.b.rest))[0] / q.H < -.03):
            places[k + '_left'], places[k + '_right'] = b, a
    return places


# ---------------------------------------------------------------- the places of a look, and the helper joints
GIVEN = {}  # (points.json)
CHANGED = {}


def change(rows):
    """places that win over the rule and points.json: look -> point -> [bone, [x, y, z]], the name of another point of
    the look, or None (the look has no such point)"""
    for look, row in rows.items(): CHANGED.setdefault(look, {}).update(row)


def named(row, b, name):
    """a row of points.json with the offsets of the effect points it names. They are Sword's: b's own, or those of its
    model of this name"""
    names = {k: v for k, v in row.items() if v and not isinstance(v, str) and isinstance(v[1], str)}
    if not names: return row
    own = sword_own(b if name is None else Still(sword_model(name, dict(sword_models(name[:6]))[name]), mesh=False))
    return {**row, **{k: [v[0], [round(100 * x, 3) + 0. for x in own[v[1]][3]]] for k, v in names.items()}}


def put(places, row):
    """a look's places with those of a row over them, new ones behind them in the row's order"""
    for k, v in row.items():
        if v is None: places.pop(k, None)
        else: places[k] = None if isinstance(v, str) else (v[0], [float(x) for x in v[1]])
    for k, v in row.items():
        if isinstance(v, str): places[k] = places[v]
    return places


def find(model, look):
    """{point: (bone name, offset)}"""
    if not GIVEN: GIVEN.update(json.loads(Path(__file__).with_name('points.json').read_text(encoding='utf8')))
    b = Body(model)
    sword = any(n.startswith('Eff') for n in b.names)
    row = named(GIVEN.get(look, {}), b, None if sword else model['_pt_src'][2][:9])
    q = Places(b, sword_own(b) if sword else locators(*model['_pt_src']), sure=sword, **HINT.get(look, {}))
    given = {k: (b.names.index(v[0]), np.array(v[1], float), 'given') for k, v in row.items() if v and not isinstance(v, str)}
    known = given if sword else {**from_sword(look, model['_pt_src'][2][:6], q, given), **given}
    found = {k: (b.names[i], [round(float(x), 3) for x in off]) for k, (i, off, _how) in sides(q, q.all(known)).items()}
    return put(put(found, row), CHANGED.get(look, {}))


def helpers(model, places):
    """(the joints to add, {point: number of its joint among them}). One joint for places that fall together"""
    names = [b['name'] for b in model['skeleton']]
    last = {n: i for i, n in enumerate(names)}
    b = Body(model, mesh=False)
    add, at, have = [], {}, {}
    headless = not any('head' in n.lower() and 'skin' not in n.lower() for n in names)
    for k, (bone, off) in places.items():
        key = (bone,) + tuple(round(v, 2) for v in off)
        if key not in have:
            # (the bone's turn in the idle)
            m = b.rest[last[bone]][:, :3]
            m = m / np.maximum(np.linalg.norm(m, axis=0), 1e-9)
            u, _s, v = np.linalg.svd(m)
            r = u @ v
            if np.linalg.det(r) < 0: r = np.eye(3)
            n = 'pt_' + (k.replace('head', 'brow') if headless else k)
            while n in last: n += '_'
            have[key] = len(add)
            add.append(dict(name=n, parent=bone, scale=(1.0, 1.0, 1.0), rotation=matrix_euler(r.T),
                            translation=tuple(off), flags=0))
        at[k] = have[key]
    return add, at


def maps(at, look, clips):
    """the 17 body maps: {section: {entry: joint among the helpers}}; clips: the motion each section plays"""
    plain_ = {e: at[TAKES.get(e, e)] for e in ENTRIES if TAKES.get(e, e) in at}
    out = []
    left = {clips[k] for k, looks in LEFT.items() if look in looks}
    for i in range(17):
        m = dict(plain_)
        if i in BLOWS and clips[i] in left: m['hand_left'], m['hand_right'] = m['hand_right'], m['hand_left']
        # (the second special, where it leaves from another place)
        if i == 12 and 'shot2' in at: m['additional_3'] = at['shot2']
        out.append(dict(m, **{e: at[p] for e, p in SECTIONS.get(look, {}).get(i, {}).items() if p in at}))
    return out


def sections_at(b):
    """(offset of the first animation section, how many) in a .pkx of Colosseum's layout"""
    u = lambda o: struct.unpack_from('>I', b, o)[0]
    up = lambda x: x + 31 & ~31
    return 0x40 + up(u(0)) + up(u(4)), u(8)


def install():
    import switch2pkx as S
    import trinity
    load, pair, build = trinity.load, S.convert_pair, S.build
    def load_from(fs, folder, model_id, *a, **k):
        model = load(fs, folder, model_id, *a, **k)
        model['_pt_src'] = (fs, folder, model_id)
        return model
    def convert_pair(model, *a, **k):
        model['_places'] = find(model, LOOK['sub'])  # (on the body as it comes from the files, before others change it)
        return pair(model, *a, **k)
    def with_points(model, name, textures, max_texture=256, log=print, portraits=None, reuse=None):
        look = LOOK['sub']
        if '_pt' not in model:  # (kept: the shiny look takes the same joints)
            model['_pt'] = helpers(model, model['_places'])
        add, at = model['_pt']
        n = len(model['skeleton'])
        out, made = build(dict(model, skeleton=list(model['skeleton']) + [dict(b) for b in add]), name, textures,
                          max_texture, log, portraits=portraits, reuse=reuse)
        pos = made['skel'][1]
        b = bytearray(out)
        o, count = sections_at(b)
        if count != 17: raise ValueError('%d animation sections' % count)
        clips = [struct.unpack_from('>i', b, o + 0xD0 * i + 0x90)[0] for i in range(17)]
        for i, m in enumerate(maps(at, look, clips)):
            for e, j in m.items():
                struct.pack_into('>i', b, o + 0xD0 * i + 0x4C + 4 * ENTRIES.index(e), pos[n + j])
        return bytes(b), made
    trinity.load, S.convert_pair, S.build = load_from, convert_pair, with_points
