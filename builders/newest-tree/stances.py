"""Which of its motions a look fights with: one stance only, a second attack and a roar in slots of their own."""
import struct

# the clips for the hit (motion 4) and the roar (7) hold Suicune's right ribbon in the pose the model was built in, a straight stick
STIFF = {'pm0245_00_00': (['right_tail_%02d' % k for k in range(4, 23)], (4, 7))}


def one_set(motions):
    """keep one motion set (ground, air or water), so a model never mixes two stances: the first idle's, or, when no attack
    is in that one, the set that has both (Noctowl waits on the ground and fights in the air: its battle clips are all there)"""
    idle = motions.get('idle')
    if not idle or not idle[0][0][:2].isdigit():
        return motions
    p = idle[0][0][:2]
    fights = {m[0][:2] for k in ('physical', 'special') for m in motions.get(k, [])}
    if p not in fights:
        p = next((q for q in ('00', '20', '10', '30') if q in fights and any(m[0].startswith(q) for m in idle)), p)
    return {k: ([m for m in v if m[0].startswith(p)] or v) for k, v in motions.items()}


def _other_sets():
    """the '10' motion set (swimmers) and '30', only for a model whose '00' or '20' set has no attack"""
    import trinity
    load_motions = trinity.load_motions

    def pick(read, model_id, table):
        def full(p):
            return any(read('%s_%s%s.tranm' % (model_id, p, n)) for n in ('400_attack01', '410_attack02'))
        if table is trinity.BATTLE and not full('00') and not full('20'):
            for p in ('10', '30'):
                if full(p):
                    # the same clip names, in the set this model really has
                    table = {k: [n.replace('00', p, 1) if '+' not in n else '+'.join(p + x[2:] for x in n.split('+'))
                                 for n in names if n.startswith('00')] for k, names in table.items()}
                    break
        return load_motions(read, model_id, table)
    trinity.load_motions = pick


def _slots():
    """slots 2, 4, 7 and 15 the first physical attack, 3 and 5 the second; 1, 6 and 13 the first special one (the engine plays
    1 for specials), 12 the second; 14 (an idle before) the roar. Without a second motion the first stays"""
    import convert as C
    import switch2pkx as S
    S.KIND_INDEX['roar'] = [2]
    S.KIND_NAME[2] = 'roar'
    hit, hit2, cast, cast2, roar = [8, 9, 12, 0], [9, 8, 12, 0], [12, 13, 8, 0], [13, 12, 8, 0], [2, 12, 8, 0]
    want = {1: cast, 2: hit, 3: hit2, 4: hit, 5: hit2, 6: cast, 7: hit, 12: cast2, 13: cast, 14: roar, 15: hit}
    C.SLOTS[:] = [(k, [want[i]] if i in want else c) for i, (k, c) in enumerate(C.SLOTS)]
    motions = S._motions
    S._motions = lambda model: motions(dict(model, motions=one_set(model['motions'])))


def _nodes(u, at, child, out):
    """a tree's nodes in the order of the joints. child: where a node names its first child; the next one stands behind it"""
    while at:
        out.append(at)
        _nodes(u, u(at + child), child, out)
        at = u(at + child + 4)
    return out


def loosen(data, model_id):
    """a finished model whose stiff joints keep the idle's movement: in those motions they point to the idle's tracks"""
    if model_id not in STIFF:
        return data
    names, motions = STIFF[model_id]
    data = bytearray(data)
    size, pointers = struct.unpack_from('>2I', data, 0x44)

    def u(at):
        return struct.unpack_from('>I', data, 0x60 + at)[0]
    body = u(u(u(size + 4 * pointers)))                              # (the scene's first model: its joints, its motions)
    joints = [data[0x60 + u(j):].split(b'\0', 1)[0].decode() if u(j) else '' for j in _nodes(u, u(body), 8, [])]
    clips = u(body + 4)
    idle = _nodes(u, u(clips), 0, [])
    for motion in motions:
        for name, node, still in zip(joints, _nodes(u, u(clips + 4 * motion), 0, []), idle):
            if name in names:
                struct.pack_into('>I', data, 0x60 + u(node + 8) + 8, u(u(still + 8) + 8))
    return bytes(data)


def install():
    _other_sets()
    _slots()
