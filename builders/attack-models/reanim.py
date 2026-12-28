"""The motions of the move models, by the skeleton's own rule for scales.

A joint of a model may have Maya's segment scale compensation: it does not take over the scale of its parent,
    world = parent's world . T . 1 / (parent's scale) . R . S       (without it: parent's world . T . R . S)
The first conversion multiplies all scales down a chain; where a motion scales a joint in its middle, what hangs behind it grew to spikes.
The frames that a model holds are found again among those of its motions (some models hold them at the script's own speeds) and are worked out anew."""
import functools
import glob
import os
import struct

import numpy as np

import gmm

ROM = gmm.ROM
POINT_ONE = np.eye(4)[:3].reshape(12)


def model(name):
    with open(ROM + name + '/' + name + '.gfbmdl', 'rb') as f:
        return f.read()


@functools.lru_cache(None)
def motion(name):
    with open(ROM + 'anm/' + name + '.gfbanm', 'rb') as f:
        return gmm.sword.read_motion(f.read(), fps_out=60)


def locals_(skeleton, motion, k):
    """scale and local matrix of every joint in frame k (motion None: at rest)"""
    scales, matrices = [], []
    for bone in skeleton:
        moved = motion['bones'].get(bone['name']) if motion else None
        tracks = moved['tracks'] if moved else [[]] * 9
        at = lambda c, rest: tracks[c][min(k, len(tracks[c]) - 1)][1] if tracks[c] else rest
        scale = [at(i, bone['scale'][i]) for i in range(3)]
        scales.append(scale)
        matrices.append(gmm.srt(scale, [at(3 + i, bone['rotation'][i]) for i in range(3)], [at(6 + i, bone['translation'][i]) for i in range(3)]))
    return scales, matrices


def world(skeleton, scales, matrices, compensate):
    """the joints in the model's space. The reader calls the flag of the compensation 'visible'"""
    out = [None] * len(skeleton)
    for i, bone in enumerate(skeleton):
        parent = bone['parent_index']
        if not (0 <= parent < len(skeleton) and parent != i and out[parent] is not None):
            out[i] = matrices[i]
            continue
        local = matrices[i]
        if compensate and bone['visible']:
            local = local.copy()
            back = np.array([1 / x if abs(x) > 1e-6 else 0. for x in scales[parent]])
            local[:3, :3] = back[:, None] * local[:3, :3]
        out[i] = out[parent] @ local
    return out


def used_bones(name, source):
    """the joints whose matrices a model holds, in that order: (joint, whether its meshes are skinned)"""
    root = gmm.FB.root(model(name))
    meshes = root.vtables(8)
    skinned = {i: any(a.sc(0, 'I') == 11 for a in meshes[group.sc(1, 'I')].vtables(1)) for i, group in enumerate(root.vtables(7))}
    used = {}
    for mesh in source['meshes']:
        on = skinned.get(int(mesh['name'].rsplit('_', 1)[1]), False)
        for weights in mesh['weights']:
            for bone, _ in sorted(weights, key=lambda x: -x[1])[:4]:
                used.setdefault((bone, on), len(used))
    return list(used)


def hidden(name, skeleton, used, frames):
    """(frames, matrices): what a motion hides by its table of visible parts"""
    with open(ROM + 'anm/' + name + '.gfbanm', 'rb') as f:
        root = gmm.FB.root(f.read())
    out = np.zeros((frames, len(used)), bool)
    if not root.has(3):
        return out
    for part in root.table(3).vtables(0):
        track, kind, off = part.table(2), part.sc(1, 'B'), np.zeros(frames, bool)
        if kind == 1:
            off[:] = not track.sc(0, 'B')
        elif kind in (3, 4):
            bits = track.vsc(1, 'H')
            for i, tick in enumerate(track.vsc(0, 'H' if kind == 3 else 'B')):
                off[tick:] = not (bits[i // 16] >> (i % 16) & 1)
        for j, (bone, _) in enumerate(used):
            while 0 <= bone < len(skeleton):
                if skeleton[bone]['name'] == part.str(0):
                    out[:, j] |= off
                    break
                parent = skeleton[bone]['parent_index']
                bone = parent if parent != bone else -1
    return out


def rows(matrices):
    return np.array([m[:3, :4].reshape(12) for m in matrices])


def between(values, at):
    """values at (frame, share of the way to the next one)"""
    frame, share = at
    return values[frame] * (1 - share) + values[min(frame + 1, len(values) - 1)] * share


def redo(name, row, low, only=None, seen=None):
    """A model's low part with its motion by the right rule, or None: the motion was not found again. row: its entry in the table; only: the
    motions to look among (else all with the model's name); seen: takes the joints' ways, for the joints that lend a place (proxy)"""
    count, frames = row[2:4]
    L = struct.unpack_from('>12I', low, 0)
    old = np.frombuffer(low, '>f4', 12 * count * frames, L[3]).reshape(frames, count, 12).astype(float)
    joint = np.frombuffer(low, '>f4', 12 * frames, L[4]).reshape(frames, 12).astype(float)
    source = gmm.sword.read_model(model(name))
    skeleton, used = source['skeleton'], used_bones(name, source)
    assert len(used) == count, (name, len(used), count)
    first_rest = [np.linalg.inv(m) for m in gmm.world(skeleton, [gmm.srt(b['scale'], b['rotation'], b['translation']) for b in skeleton])]
    rest = [np.linalg.inv(m) for m in world(skeleton, *locals_(skeleton, None, 0), True)]
    held = lambda joints, back: rows([joints[b] @ back[b] if on else joints[b] for b, on in used])
    if not only:
        word = name.replace('fxm_', '').split('_')[0]
        only = {os.path.basename(p)[:-7] for p in glob.glob(ROM + 'anm/*' + word + '*.gfbanm')}
    best = None
    for candidate in [None] + sorted(only, key=lambda x: (x != name, not x.startswith(name), x)):
        source = motion(candidate) if candidate else None
        length = source['frames'] + 1 if source else 1
        off = []
        for k in (0, frames // 2, frames - 1):
            now = held(world(skeleton, *locals_(skeleton, source, min(k, length - 1)), False), first_rest)
            off.append(np.abs(now - old[k]).max() / (1 + np.abs(old[k]).max()))
        off = off[0] if length != frames else max(off)
        if best is None or off < best[0] - (1e-9 if best[2] > 1 or length <= 1 else -1e-9):      # (as good: one that moves before one at rest)
            best = off, candidate, length
    off, found, length = best
    if off > 2e-3:
        return None
    source = motion(found) if found else None
    before, after = [], []
    for k in range(length):
        scales, matrices = locals_(skeleton, source, k)
        before.append(world(skeleton, scales, matrices, False))
        after.append(world(skeleton, scales, matrices, True))
    was, new = (np.array([held(w, back) for w in joints]) for joints, back in ((before, first_rest), (after, rest)))
    if length == frames and np.abs(was - old).max() <= 2e-3 * (1 + np.abs(old).max()):
        at = [(k, 0.) for k in range(length)]
    else:      # (between two frames of the source where the script plays it slower or faster)
        weight = (1 / (1 + np.abs(was).max((0, 2))))[None, :, None]
        line = (was * weight).reshape(length, -1)
        steps = np.diff(line, axis=0)
        square = (steps * steps).sum(1)
        at, last = [], 0.
        for k in range(frames):
            goal = (old[k] * weight[0]).reshape(-1)
            share = np.clip(((goal - line[:-1]) * steps).sum(1) / np.maximum(square, 1e-12), 0, 1) if length > 1 else np.zeros(1)
            near = line[:-1] + share[:, None] * steps if length > 1 else line
            q = int((np.abs(near - goal).max(1) + 1e-6 * np.abs(np.arange(len(near)) + share - last)).argmin())
            at.append((q, float(share[q])))
            last = q + share[q]
        if max(np.abs((between(was, q) - old[k]) * weight[0]).max() for k, q in enumerate(at)) > .06:
            return None
    ways = [np.array([rows(w) for w in joints]) for joints in (before, after)]
    new = np.array([between(new, q) for q in at])
    if np.abs(joint - POINT_ONE).max() > 1e-6:
        there = next((b for b in range(len(skeleton)) if follows(ways[0][:, b], at, joint)), None)
        if there is not None:
            joint = np.array([between(ways[1][:, there], q) for q in at])
    if seen is not None:
        seen.setdefault(name, []).append((skeleton, ways, at))
    if found:
        new = np.where(hidden(found, skeleton, used, length)[[int(round(q[0] + q[1])) for q in at]][:, :, None], 0., new)
    out = bytearray(low)
    out[L[3]:L[3] + 48 * count * frames] = new.astype('>f4').tobytes()
    out[L[4]:L[4] + 48 * frames] = joint.astype('>f4').tobytes()
    return bytes(out)


def follows(way, at, goal):
    return np.abs(np.array([between(way, q) for q in at]) - goal).max() <= .02 * (1 + np.abs(goal).max())


def proxy(name, joint, row, low, seen):
    """the same for a joint that a set of particles hangs on: it has no mesh of its own"""
    frames = row[3]
    L = struct.unpack_from('>12I', low, 0)
    goal = np.frombuffer(low, '>f4', 12 * frames, L[4]).reshape(frames, 12).astype(float)
    for skeleton, ways, at in seen.get(name, ()):
        there = [i for i, bone in enumerate(skeleton) if bone['name'] == joint]
        if len(at) == frames and there and follows(ways[0][:, there[0]], at, goal):
            out = bytearray(low)
            out[L[4]:L[4] + 48 * frames] = np.array([between(ways[1][:, there[0]], q) for q in at]).astype('>f4').tobytes()
            return bytes(out)
    return None


def every(sec, first=0, names=None, seen=None):
    """all models of a section from number `first` on; names: the source's, where they are not the section's own ('-': leave it as it is)"""
    seen = {} if seen is None else seen
    names = names or [sec.name(i).split('@')[0] for i in range(sec.nm)]
    for joints in (False, True):      # (first the bodies, then the joints that hang on them)
        for i in range(first, sec.nm):
            name, _, joint = names[i].partition('/')
            if joints != (sec.models[i][1] == 0) or joints and not joint or not os.path.exists(ROM + name + '/' + name + '.gfbmdl'):
                continue
            new = proxy(name, joint, sec.models[i], sec.lowpart[i], seen) if joints else redo(name, sec.models[i], sec.lowpart[i], seen=seen)
            if new:
                sec.lowpart[i] = new
