"""depth_spread.py: keeps parallel faces of a converted stage far enough apart for the battle camera's depth buffer.

WHY (flicker job, 2026-12-13): XD's battle camera draws with near 0.1 m / far 32768 m and the port keeps depth as
zw / w with zw in float32, about 24 bits: one depth step at a distance d from the camera is d^2 / (near * 2^24) metres
along the view ray (1 mm at 40 m, 3 mm at 70 m, 24 mm at 200 m). A Scarlet town is built of stacks of cards a centimetre
apart (wall, lit-window card, glass, window frame; paint layers on the plaza floor): at 50 m and more the stack's
members win and lose the depth test pixel by pixel, differently in every frame as the camera moves: windows and floor
pictures flicker.

WHAT: a face that lies in front of a parallel face of another connected piece, nearer than `factor` depth steps (seen
from the worst of the battle's eye points), is moved forward along its normal until it is that far in front; what lies
in front of it follows. A whole connected piece of one material moves as one rigid body, so no card tilts and no seam
opens inside a layer. The step asked grows with the square of the distance: on the screen a move is at most about
factor * 0.0011 pixels per metre of distance (0.45 px at 40 m, 2.3 px at 200 m for factor 10), seen from the side.

  spread(meshes, opt, log) -> report        meshes: [{'name', 'material', 'mode', 'vertices' (list, changed in place),
                                                      'faces', 'cull_back', 'cull_front'}]
  opt = {'factor': 10, 'near': 0.1, 'bits': 24, 'search': 0.06, 'max_push': 0.8, 'skip': [name parts],
         'eyes': [[x, y, z], ...] (default: EYES)}
Nothing is added or removed: the archive's size does not change.

Not moved, and listed in the report: pairs that cross each other (one in front here, behind there: no rigid move
separates them), and pieces whose faces that need a move point in different directions (a whole building)."""
import math, collections

def _eyes():
    out = [(0.0, 1.6, 0.0), (0.0, 6.0, 0.0), (0.0, 14.0, 0.0)]
    for r, hs in ((10.0, (1.0, 3.0)), (20.0, (1.0, 2.5, 10.0)), (27.0, (1.5, 12.0))):
        for h in hs:
            for q in range(8):
                a = 2 * math.pi * (q + 0.5 * (r == 20.0)) / 8
                out.append((r * math.cos(a), h, r * math.sin(a)))
    return out
EYES = _eyes()

def _sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def _cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def _dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]

PRIORITY = {'opaque': 0, 'test': 1, 'blend': 2, 'top': 2, 'add': 3}
COS_PAR = math.cos(math.radians(10.0))
TIE = 0.0003   # metres: nearer than this two faces count as lying in one plane


def spread(meshes, opt, log=print):
    F = float(opt.get('factor', 2.0)); NEAR = float(opt.get('near', 0.01)); BITS = int(opt.get('bits', 24))
    SEARCH = float(opt.get('search', 0.06)); MAXPUSH = float(opt.get('max_push', 0.8)); skip = opt.get('skip') or []
    TMAX = float(opt.get('max_tau', 12.0))   # the most a piece is moved by, in units of the room asked at the place
    LYING = float(opt.get('lying', 0.5))   # a piece is moved only if at least this share of its area lies on or behind other pieces
    INFLATE = float(opt.get('inflate', 0.1))   # the most a piece with faces looking different ways is grown or shrunk by
    LIMIT = float(opt.get('limit_m', 260.0))   # pieces whose nearest point is farther from the centre than this are never moved
    eyes = [tuple(e) for e in (opt.get('eyes') or EYES)]
    K = F / (NEAR * 2 ** BITS)
    REACH = max(math.sqrt(e[0] * e[0] + e[2] * e[2]) for e in eyes)

    def need(p, n):   # the gap along the normal n that `factor` depth steps come to at p, from the worst eye
        worst = 0.0
        for e in eyes:
            v = (p[0] - e[0], p[1] - e[1], p[2] - e[2])
            w = math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]) * abs(v[0] * n[0] + v[1] * n[1] + v[2] * n[2])
            if w > worst: worst = w
        return K * worst

    # --- pieces: connected faces of one material (meshes that share a vertex list, a layer and its `_top` copy, are one) ---
    seen_lists = {}; parent = []; owner = []   # per vertex node: (mesh index, vertex index)
    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]; x = parent[x]
        return x
    node_of = {}; by_place = {}
    use = []
    for mi, me in enumerate(meshes):
        if me['name'] == 'sky_dome' or any(s in me['name'] or s in me.get('material', '') for s in skip): continue
        if id(me['vertices']) in seen_lists: continue   # (the `_top` copy of a layer: the same vertices, moved with it)
        seen_lists[id(me['vertices'])] = mi; use.append(mi)
        for vi, p in enumerate(me['vertices']):
            node_of[(mi, vi)] = len(parent); parent.append(len(parent)); owner.append((mi, vi))
            key = (me.get('material', ''), round(p[0] * 5000), round(p[1] * 5000), round(p[2] * 5000))   # 0.2 mm
            if key in by_place: parent[find(node_of[(mi, vi)])] = find(by_place[key])
            else: by_place[key] = node_of[(mi, vi)]
        for f in me['faces']:
            a = find(node_of[(mi, f[0])])
            for v in f[1:]:
                b = find(node_of[(mi, v)])
                if a != b: parent[b] = a
    # --- triangles and a grid over them ---
    CELL = 2.0
    tris = []   # (piece, a, b, c, n, area, mesh index)
    grid = collections.defaultdict(list)
    for mi in use:
        me = meshes[mi]; V = me['vertices']
        for f in me['faces']:
            a, b, c = V[f[0]], V[f[1]], V[f[2]]
            n = _cross(_sub(b, a), _sub(c, a)); l = math.sqrt(_dot(n, n))
            if l < 1e-10: continue
            n = (n[0] / l, n[1] / l, n[2] / l)
            o = ((a[0] + b[0] + c[0]) / 3, (a[1] + b[1] + c[1]) / 3, (a[2] + b[2] + c[2]) / 3)
            if me.get('cull_front') and not me.get('cull_back'): n = (-n[0], -n[1], -n[2])   # (its seen side is the other one)
            elif not me.get('cull_back') and n[0] * (0.0 - o[0]) + n[1] * (3.0 - o[1]) + n[2] * (0.0 - o[2]) < 0.0:
                n = (-n[0], -n[1], -n[2])   # (seen from both sides: the side toward the middle of the field counts)
            d = math.sqrt(o[0] * o[0] + o[2] * o[2])
            reach = min(1.0, SEARCH + 3.0 * K * (d + REACH) ** 2)
            ti = len(tris); tris.append((find(node_of[(mi, f[0])]), a, b, c, n, l / 2, mi, reach))
            lo = [math.floor((min(a[k], b[k], c[k]) - reach) / CELL) for k in range(3)]
            hi = [math.floor((max(a[k], b[k], c[k]) + reach) / CELL) for k in range(3)]
            if (hi[0] - lo[0] + 1) * (hi[1] - lo[1] + 1) * (hi[2] - lo[2] + 1) > 200000: continue   # (a far shell)
            for i in range(lo[0], hi[0] + 1):
                for j in range(lo[1], hi[1] + 1):
                    for k in range(lo[2], hi[2] + 1): grid[(i, j, k)].append(ti)

    def hit(o, dr, a, b, c):   # signed distance along dr from o to the triangle's plane point under o; None = beside it
        e1, e2 = _sub(b, a), _sub(c, a); p = _cross(dr, e2); det = _dot(e1, p)
        if abs(det) < 1e-14: return None
        inv = 1.0 / det; s = _sub(o, a); u = _dot(s, p) * inv
        if u < 0.0 or u > 1.0: return None
        q = _cross(s, e1); v = _dot(dr, q) * inv
        if v < 0.0 or u + v > 1.0: return None
        return _dot(e2, q) * inv

    # --- pairs: for a sample point of piece A, piece B's parallel face at signed distance t along A's normal (t < 0: B behind) ---
    pair = collections.defaultdict(lambda: {'front': [], 'back': []})   # (A, B) A < B -> samples as seen from A: B behind / B in front
    two_sided = {mi: not (meshes[mi].get('cull_back') or meshes[mi].get('cull_front')) for mi in use}
    samples = 0; lying = collections.Counter()   # piece -> the area of it that has a parallel face of another piece close in front of or behind it
    for ti, (pa, a, b, c, n, area, mi, reach) in enumerate(tris):
        if area < 1e-4: continue
        o = ((a[0] + b[0] + c[0]) / 3, (a[1] + b[1] + c[1]) / 3, (a[2] + b[2] + c[2]) / 3)
        pts = (o, tuple(o[k] + 0.8 * (a[k] - o[k]) for k in range(3)), tuple(o[k] + 0.8 * (b[k] - o[k]) for k in range(3)), tuple(o[k] + 0.8 * (c[k] - o[k]) for k in range(3)))
        for s in pts:
            cell = grid.get((math.floor(s[0] / CELL), math.floor(s[1] / CELL), math.floor(s[2] / CELL)))
            if not cell: continue
            nd = None
            for tj in cell:
                pb, a2, b2, c2, n2, area2, mj, reach2 = tris[tj]
                if pb == pa: continue
                dn = _dot(n, n2)
                if dn < COS_PAR: continue
                pd = (s[0] - a2[0]) * n2[0] + (s[1] - a2[1]) * n2[1] + (s[2] - a2[2]) * n2[2]
                if abs(pd) > reach + 0.01: continue
                t = hit(s, n, a2, b2, c2)
                if t is None or abs(t) > reach: continue
                if nd is None: nd = need(s, n); samples += 1; lying[pa] += area / 4.0
                key, flip = ((pa, pb), False) if pa < pb else ((pb, pa), True)
                # as seen from A: t < 0 = B behind A (A is the front one) with gap -t; t > 0 = B in front of A
                rec = (abs(t), nd, area / 4.0, n, mi, mj)
                if abs(t) <= TIE: pair[key].setdefault('tie', []).append(rec + (flip,))
                elif (t < 0) != flip: pair[key]['front'].append(rec)   # the pair's first piece is the front one here
                else: pair[key]['back'].append(rec)
    # --- every pair gets ONE order (front, behind); crossing pairs are left alone ---
    # Moves are counted in units of the room asked at the place (tau): a piece with tau = 2 is moved, at each of its
    # corners, by twice the room asked there. So the near end of a long card moves by millimetres and its far end by
    # centimetres, and a pair's rule is the same number all along it: tau[front] - tau[behind] >= 1 - gap / asked.
    piece_area = collections.Counter(); piece_mode = {}; piece_mesh = {}; piece_far = {}
    for (p, a, b, c, n, area, mi, reach) in tris:
        piece_area[p] += area; piece_mode[p] = meshes[mi]['mode']; piece_mesh.setdefault(p, mi)
        d = math.sqrt(a[0] * a[0] + a[2] * a[2])
        if d < piece_far.get(p, 1e9): piece_far[p] = d
    edges = []   # (front piece, behind piece, D = worst (1 - gap / asked) over the pair's samples, lacking area)
    normals = collections.defaultdict(list)   # piece -> [(normal of a paired face, weight)]
    crossing = []; ties = 0; tied = []   # tied: pairs of pieces that keep their places relative to each other
    for (pa, pb), rec in pair.items():
        fa = sum(r[2] for r in rec['front']); ba = sum(r[2] for r in rec['back']); tie = rec.get('tie', [])
        if fa >= ba and fa > 0: front, behind, recs, minor = pa, pb, rec['front'], rec['back']
        elif ba > 0: front, behind, recs, minor = pb, pa, rec['back'], rec['front']
        else:
            # in one plane everywhere: the see-through one, else the smaller one, is the picture laid on the other
            ka = (PRIORITY.get(piece_mode[pa], 0), -piece_area[pa]); kb = (PRIORITY.get(piece_mode[pb], 0), -piece_area[pb])
            if ka == kb: continue
            front, behind, recs, minor = (pa, pb, [], []) if ka > kb else (pb, pa, [], [])
        allr = list(recs) + [(0.0, r[1], r[2], r[3], r[4], r[5]) for r in tie]   # (samples in one plane: gap 0)
        if tie: ties += 1
        if not allr: continue
        for r in allr + list(minor):
            normals[front].append((r[3], r[2])); normals[behind].append((r[3], r[2]))
        D = max(1.0 - r[0] / r[1] for r in allr)   # (negative: room to spare; still a rule: a neighbour may be moved toward it)
        if minor:
            # somewhere the other piece is the front one (a frame whose foot runs behind the wall it lies on). A move of
            # one against the other must leave room there too; if no move does, the two keep their places relative to
            # each other (moved apart, the hidden part would come through: seen in the third trial as a hairline).
            D2 = max(1.0 - r[0] / r[1] for r in minor)
            if D + D2 > 0.0:
                worst = [r for r in allr + list(minor) if r[0] < r[1]]
                if worst: crossing.append((pa, pb, sum(r[2] for r in worst), min(r[0] for r in worst), max(r[1] for r in worst)))
                tied.append((front, behind))
                continue
            edges.append((behind, front, D2, 0.0))
        edges.append((front, behind, D, sum(r[2] for r in allr if r[0] < r[1])))
    # --- seams: two pieces that meet edge to edge in one plane without lying on each other (a wall panel and the pier
    #     beside it) keep their places relative to each other: moved apart, the backdrop shows through the seam (seen in
    #     the fourth trial: a panel under a window went back 8 mm, the pier beside it stayed, and a grey hairline showed
    #     between them). The panel's corners lie along the pier's edge, not on its corners, so a corner of one piece on
    #     the rim of a face of the other counts, at two places or more. ---
    SEAM = 0.0003
    spots = {}   # (piece, place) -> (point, normal)
    for (p, a, b, c, n, area, mi, reach) in tris:
        for v in (a, b, c): spots.setdefault((p, round(v[0] * 5000), round(v[1] * 5000), round(v[2] * 5000)), (v, n))
    meet = collections.defaultdict(set); seam_normal = {}
    for (p, kx, ky, kz), (v, n) in spots.items():
        cell = grid.get((math.floor(v[0] / CELL), math.floor(v[1] / CELL), math.floor(v[2] / CELL)))
        if not cell: continue
        for tj in cell:
            q, a2, b2, c2, n2 = tris[tj][:5]
            if q == p or _dot(n, n2) < COS_PAR: continue
            w = (v[0] - a2[0], v[1] - a2[1], v[2] - a2[2])
            if abs(w[0] * n2[0] + w[1] * n2[1] + w[2] * n2[2]) > SEAM: continue
            e1, e2 = _sub(b2, a2), _sub(c2, a2)
            d11 = _dot(e1, e1); d12 = _dot(e1, e2); d22 = _dot(e2, e2); den = d11 * d22 - d12 * d12
            if den < 1e-16: continue
            w1 = _dot(w, e1); w2 = _dot(w, e2)
            sb = (d22 * w1 - d12 * w2) / den; tb = (d11 * w2 - d12 * w1) / den; rb = 1.0 - sb - tb
            e3 = _sub(c2, b2); twice = math.sqrt(den)
            # distances from the point to the three edges (negative: outside)
            ds = (sb * twice / math.sqrt(d22), tb * twice / math.sqrt(d11), rb * twice / math.sqrt(_dot(e3, e3) or 1e-18))
            if -SEAM <= min(ds) <= SEAM:
                key = (p, q) if p < q else (q, p)
                meet[key].add((kx, ky, kz)); seam_normal.setdefault(p, n); seam_normal.setdefault(q, n2)
    seams = 0
    for (pa, pb), where in meet.items():
        if len(where) < 2 or (pa, pb) in pair: continue
        if pa not in normals and pb not in normals: continue   # (neither lies on anything: neither moves)
        for p in (pa, pb):
            if p not in normals: normals[p].append((seam_normal[p], 1e-6))
        tied.append((pa, pb)); seams += 1
    if opt.get('debug_pairs'):
        agg = collections.defaultdict(lambda: [0, 0.0, 0.0, 0.0, -9.0])
        for f, b, D, la in edges:
            mf = meshes[piece_mesh[f]].get('material', '').split('/')[-1]; mb = meshes[piece_mesh[b]].get('material', '').split('/')[-1]
            if D > 0.02 and (opt['debug_pairs'] in mf or opt['debug_pairs'] in mb):
                g = agg[(mf, piece_mode[f], mb, piece_mode[b])]; g[0] += 1; g[1] += piece_area[f]; g[2] += piece_area[b]; g[3] += la; g[4] = max(g[4], D)
        for k, g in sorted(agg.items(), key=lambda kv: -kv[1][3])[:30]:
            log('  FRONT %-40s %-6s (%.1f m2 a piece)  BEHIND %-40s %-6s (%.1f m2 a piece)  pairs %d lacking %.1f m2 worst D %.2f' % (k[0][-40:], k[1], g[1] / g[0], k[2][-40:], k[3], g[2] / g[0], g[0], g[3], g[4]))
    if opt.get('measure_only'):
        lack = [e for e in edges if e[2] > 0.02]
        worst = collections.Counter()
        return {'pairs': len(pair), 'pairs_lacking_room': len(lack), 'lacking_m2': round(sum(e[3] for e in lack), 1),
                'lacking_m2_nearer_than_150m': round(sum(e[3] for e in lack if piece_far[e[0]] < 150.0), 1),
                'crossing_pairs': len(crossing), 'crossing_lacking_m2': round(sum(c[2] for c in crossing), 1),
                'worst': sorted(({'front': meshes[piece_mesh[e[0]]].get('material', '').split('/')[-1], 'behind': meshes[piece_mesh[e[1]]].get('material', '').split('/')[-1],
                                  'lack_of_asked': round(e[2], 2), 'lacking_m2': round(e[3], 2), 'nearest_m': round(piece_far[e[0]], 1)} for e in lack), key=lambda r: -r['lacking_m2'])[:40]}
    # --- how a piece may move: a piece whose paired faces all look one way moves along that way; one whose paired
    #     faces look different ways (a frame round a corner, a box) is grown or shrunk along its own face normals;
    #     a piece seen from both sides with faces looking different ways, and one beyond the limit, stays ---
    axis = {}; fixed = {}; bound = {}
    for p, ns in normals.items():
        if piece_far[p] > LIMIT: fixed[p] = 'beyond the limit'; bound[p] = 0.0; continue
        m = [sum(n[k] * w for n, w in ns) for k in range(3)]; l = math.sqrt(_dot(m, m))
        if l > 1e-9:
            m = (m[0] / l, m[1] / l, m[2] / l)
            if min(_dot(m, n) for n, _w in ns) >= math.cos(math.radians(25.0)): axis[p] = m; bound[p] = TMAX; continue
        if two_sided[piece_mesh[p]] or INFLATE <= 0.0: fixed[p] = 'faces point apart'; bound[p] = 0.0; continue
        axis[p] = None; bound[p] = TMAX
    # --- tau[front] - tau[behind] >= D for every pair. A pair that lacks room is opened by moving its two pieces
    #     apart, each by a share that falls with its weight (its area squared; a see-through or cut-out piece counts
    #     lighter): the small card moves, the wall or the floor it lies on or behind stays (a wall moved forward
    #     shows a dark seam beside it: seen in the first trial, 2026-12-13). Repeated until every pair has room. ---
    LIGHT = {'opaque': 1.0, 'test': 0.25, 'blend': 0.05, 'top': 0.05, 'add': 0.05}
    # A piece that lies on (or behind) other pieces over most of its area is what should move: glass, frames, cards,
    # paint, the slab under the floor. A piece that only touches others along its rim (a wall round a window, the
    # square's floor) is a base, what the rest lies on: moved, it leaves a hairline along its seams with its
    # neighbours (seen in the second trial). A base counts a million times heavier: it moves only against another base.
    base = {p for p in bound if lying[p] < LYING * piece_area[p]}
    # (Where two bases, or a piece caught between two bases, still lack room after that, the bases are let go in two
    #  steps: a thousand times heavier, then by their area alone.)
    # Tied pieces move as one: one number for the group, as heavy as its pieces together, a base if one of them is.
    grp = {p: p for p in bound}
    def gfind(x):
        while grp[x] != x:
            grp[x] = grp[grp[x]]; x = grp[x]
        return x
    for a_, b_ in tied:
        if a_ in grp and b_ in grp:
            ra, rb = gfind(a_), gfind(b_)
            if ra != rb: grp[rb] = ra
    members = collections.defaultdict(list)
    for p in bound: members[gfind(p)].append(p)
    gbound = {g: min(bound[p] for p in ms) for g, ms in members.items()}
    garea = {g: sum(piece_area[p] for p in ms) for g, ms in members.items()}
    glight = {g: max(LIGHT.get(piece_mode[p], 1.0) for p in ms) for g, ms in members.items()}
    gbase = {g for g, ms in members.items() if any(p in base for p in ms)}
    gedges = sorted(((gfind(f), gfind(b), D, a_) for f, b, D, a_ in edges if gfind(f) != gfind(b)), key=lambda e: -e[2])
    tg = {g: 0.0 for g in members}
    sweeps = 0; done = False
    for base_weight, most in opt.get('base_steps', ((1e-6, 300), (1e-3, 250), (1.0, 250))):
        inv = {g: (0.0 if gbound[g] <= 0.0 else (base_weight if g in gbase else 1.0) / (glight[g] * (garea[g] + 0.01) ** 2)) for g in members}
        for _sweep in range(most):
            sweeps += 1; worst = 0.0
            for f, b, D, _a in gedges:
                viol = tg[b] + D - tg[f]
                if viol <= 1e-4: continue
                if viol > worst: worst = viol
                wf = inv[f] if tg[f] < gbound[f] - 1e-9 else 0.0
                wb = inv[b] if tg[b] > -gbound[b] + 1e-9 else 0.0
                if wf + wb <= 0.0: continue
                tg[f] = min(gbound[f], tg[f] + viol * wf / (wf + wb)); tg[b] = max(-gbound[b], tg[b] - viol * wb / (wf + wb))
            if worst < 0.01: done = True; break
        if done: break
    t = {p: tg[gfind(p)] for p in bound}
    for p in t:
        if abs(t[p]) < 0.01: t[p] = 0.0   # (a hundredth of the room asked: not worth a move)
    left = [(f, b, t[b] + D - t[f], a) for f, b, D, a in edges if t[b] + D - t[f] > 0.03]
    if opt.get('debug_left'):
        Dof = {(f, b): D for f, b, D, _a in edges}
        for f, b, v, a_ in sorted(left, key=lambda x: -x[3])[:int(opt['debug_left'])]:
            log('  LEFT %-28s area %8.2f %s t %6.2f bound %4.1f | %-28s area %8.2f %s t %6.2f bound %4.1f | D %5.2f lack %5.2f m2 %6.1f  %s %s' % (
                meshes[piece_mesh[f]].get('material', '')[-28:], piece_area[f], 'BASE' if f in base else 'lies', t[f], bound[f],
                meshes[piece_mesh[b]].get('material', '')[-28:], piece_area[b], 'BASE' if b in base else 'lies', t[b], bound[b], Dof[(f, b)], v, a_, 'grow' if axis.get(f, 0) is None else '', 'grow' if axis.get(b, 0) is None else ''))
    # --- move ---
    corner = collections.defaultdict(list)   # (piece, place) -> the normals of a grown piece's faces round that place
    def placekey(p, v): return (p, round(v[0] * 5000), round(v[1] * 5000), round(v[2] * 5000))
    for (p, a, b_, c, n, area, mi, reach) in tris:
        if axis.get(p, 0) is None and abs(t.get(p, 0.0)) > 1e-6:
            for v in (a, b_, c):
                lst = corner[placekey(p, v)]
                if all(_dot(n, m) < 0.99 for m in lst): lst.append(n)
    def solve3(ns, ts):   # the least move v with n . v = t for the faces round a corner
        A = [[0.02 if i == j else 0.0 for j in range(3)] for i in range(3)]; r = [0.0, 0.0, 0.0]
        for n, tp in zip(ns, ts):
            for i in range(3):
                r[i] += n[i] * tp
                for j in range(3): A[i][j] += n[i] * n[j]
        det = (A[0][0] * (A[1][1] * A[2][2] - A[1][2] * A[2][1]) - A[0][1] * (A[1][0] * A[2][2] - A[1][2] * A[2][0]) + A[0][2] * (A[1][0] * A[2][1] - A[1][1] * A[2][0]))
        if abs(det) < 1e-12: return (0.0, 0.0, 0.0)
        out = []
        for k in range(3):
            M = [[r[i] if j == k else A[i][j] for j in range(3)] for i in range(3)]
            out.append((M[0][0] * (M[1][1] * M[2][2] - M[1][2] * M[2][1]) - M[0][1] * (M[1][0] * M[2][2] - M[1][2] * M[2][0]) + M[0][2] * (M[1][0] * M[2][1] - M[1][1] * M[2][0])) / det)
        return tuple(out)
    place = {}; grown = set(); clipped = set(); piece_moves = collections.defaultdict(list)
    for node, (mi, vi) in enumerate(owner):
        p = find(node); tp = t.get(p, 0.0)
        if abs(tp) <= 1e-6: continue
        v = meshes[mi]['vertices'][vi]; d = axis[p]
        if d is None:
            ns = corner.get(placekey(p, v), ()); mv = solve3(ns, [tp * need(v, n) for n in ns]); grown.add(p); cap = INFLATE
        else:
            k = tp * need(v, d); mv = (d[0] * k, d[1] * k, d[2] * k); cap = MAXPUSH
        l = math.sqrt(mv[0] * mv[0] + mv[1] * mv[1] + mv[2] * mv[2])
        if l > cap: mv = tuple(x * cap / l for x in mv); l = cap; clipped.add(p)
        place[(mi, vi)] = (v[0] + mv[0], v[1] + mv[1], v[2] + mv[2]); piece_moves[p].append(l if tp > 0 else -l)
    for (mi, vi), v in place.items(): meshes[mi]['vertices'][vi] = v
    def mname(p):
        me = meshes[piece_mesh[p]]
        return me.get('material', '').split('/')[-1] or me['name']
    by_material = collections.defaultdict(list)
    for p, mv in piece_moves.items(): by_material[(mname(p), piece_mode[p])].append((mv, piece_area[p], piece_far[p], t[p]))
    still = collections.defaultdict(lambda: [0, 0.0, 0.0, 1e9, set()])
    def why(p): return fixed.get(p, 'at its bound' if abs(abs(t[p]) - bound[p]) < 1e-6 else 'held')
    for f, b, v, a in left:
        s_ = still[(mname(f), mname(b))]
        s_[0] += 1; s_[1] += a; s_[2] = max(s_[2], v); s_[3] = min(s_[3], piece_far[f]); s_[4].add(why(f)); s_[4].add(why(b))
    cross = collections.defaultdict(lambda: [0, 0.0, 1e9, 0.0])
    for pa, pb, area, gmin, nmax in crossing:
        c_ = cross[(mname(pa), mname(pb))]; c_[0] += 1; c_[1] += area; c_[2] = min(c_[2], gmin); c_[3] = max(c_[3], nmax)
    allmoves = [abs(x) for mv in piece_moves.values() for x in mv]
    def mm3(v):
        xs = sorted(x for mv, _a, _d, _t in v for x in mv)
        return [round(1000 * xs[0], 2), round(1000 * xs[len(xs) // 2], 2), round(1000 * xs[-1], 2)]
    rep = {'opt': {'factor': F, 'near': NEAR, 'bits': BITS, 'search': SEARCH, 'max_push': MAXPUSH, 'inflate': INFLATE, 'lying': LYING, 'max_tau': TMAX, 'limit_m': LIMIT, 'skip': skip, 'eyes': len(eyes)},
           'pieces': len(piece_area), 'pairs': len(pair), 'pairs_lacking_room_before': sum(1 for e in edges if e[2] > 0.02), 'pairs_lacking_room_after': len(left),
           'lacking_m2_before': round(sum(e[3] for e in edges if e[2] > 0.02), 1), 'lacking_m2_after': round(sum(x[3] for x in left), 1),
           'samples_with_a_neighbour': samples, 'pairs_in_one_plane': ties, 'seams_kept': seams, 'sweeps': sweeps,
           'pieces_moved': len(piece_moves), 'tied_groups': sum(1 for ms in members.values() if len(ms) > 1), 'largest_group_m2': round(max(garea.values(), default=0.0), 1), 'bases': len(base), 'bases_moved': sum(1 for p in piece_moves if p in base), 'of_them_grown_or_shrunk': len(grown), 'of_them_cut_at_the_cap': len(clipped), 'vertices_moved': len(place),
           'largest_move_mm': round(1000 * max(allmoves, default=0.0), 2),
           'moved': sorted(({'material': k[0], 'mode': k[1], 'pieces': len(v), 'area_m2': round(sum(x[1] for x in v), 1), 'nearest_m': round(min(x[2] for x in v), 1),
                             'tau': [round(min(x[3] for x in v), 2), round(max(x[3] for x in v), 2)], 'move_mm': mm3(v)}
                            for k, v in by_material.items()), key=lambda r: -r['area_m2']),
           'still_lacking': sorted(({'front': k[0], 'behind': k[1], 'pairs': v[0], 'lacking_m2': round(v[1], 2), 'worst_lack_of_asked': round(v[2], 2),
                                     'nearest_m': round(v[3], 1), 'why': sorted(v[4])} for k, v in still.items()), key=lambda r: -r['lacking_m2']),
           'crossing': sorted(({'a': k[0], 'b': k[1], 'pairs': v[0], 'lacking_m2': round(v[1], 2), 'least_gap_mm': round(v[2] * 1000, 3), 'asked_mm': round(v[3] * 1000, 2)}
                               for k, v in cross.items()), key=lambda r: -r['lacking_m2'])}
    log('depth_spread: %d pieces, %d pairs lacking room (%.0f m2) -> %d (%.0f m2); %d pieces moved (largest %.1f mm), %d crossing pairs' % (
        rep['pieces'], rep['pairs_lacking_room_before'], rep['lacking_m2_before'], rep['pairs_lacking_room_after'], rep['lacking_m2_after'], rep['pieces_moved'], rep['largest_move_mm'], len(crossing)))
    return rep
