"""The body of a look over its idle motion, in its own units: what it needs to stand as a giant."""
import numpy as np

import hits
import measure
from body import Body
from motions import poses

TRUNK = 'waist', 'hips', 'hip', 'spine', 'spine1', 'body'
PLACES = 8, 1, 2                        # of the 16 joints that effects are hung on: the head, or what comes next to it
BUMPS = .25                             # what moves less than this share of the height against the waist is trunk, not a wing
BEATS = .03                             # wings that come this much lower than the trunk does
NO_DEPTH = 1 << 29                      # how a part is drawn: it hides nothing behind it


def median(values):
    return float(np.median(values))


def rounded(row):
    return [round(float(x), 3) for x in row]


def is_puff(model, mesh):
    """a piece of the red cloud, which the giants carry as part of the model: its picture is 4 x 4"""
    material = model.materials[mesh.material] if mesh.material is not None else None
    images = [model.images[t.image] for t in (material.textures if material else []) if t.image is not None]
    return any((image.width, image.height) == (4, 4) for image in images)


def is_glow(model, mesh):
    """a part on a joint of its own that lies over a giant's skin or flies round it as light: no body"""
    drawn = model.materials[mesh.material].rendermode if mesh.material is not None else 0
    return bool(drawn & NO_DEPTH) and mesh.joint != model.meshes[0].joint


def first_joints(model):
    """{name in small letters: the first joint of this name}"""
    found = {}
    for j, joint in enumerate(model.joints):
        found.setdefault((joint.name or '').lower(), j)
    return found


def _over(body, blob, shots, giant):
    model, idle = body.model, body.idle
    end = body.end(idle) if idle is not None else 0.0
    frames = [end * k / shots for k in range(shots)] if end > 0 else [0.0]
    world = poses(model, model.animations[idle] if idle is not None else None, frames)
    seen, solid = np.zeros(len(body.places), bool), np.ones(len(body.places), bool)
    for mesh, k, faces, (first, last) in body.parts:
        if giant and is_glow(model, mesh):
            solid[first:last] = False
        elif not (giant and is_puff(model, mesh)) and len(faces) and body.alpha(mesh, k, idle, 0) > .02:
            seen[np.unique(faces)] = True
    carriers = np.unique(body.joints[solid][body.weights[solid] > .05])
    boxes, cores, heights, sure = [], [], [], np.ones(len(body.places), bool)
    for frame, joints in zip(frames, world):
        skin, ok = body.skin(idle, frame)
        heights.append(skin[:, 1])
        sure &= ok
        size = np.sqrt((joints[:, :, 0] ** 2).sum(1))
        alive = size > 1e-3 * max(1e-9, float(np.median(size[size > 0])) if (size > 0).any() else 1.0)
        low = joints[[j for j in carriers if alive[j]]][:, 1, 3]
        shown = ok & seen
        shown = skin[shown] if shown.any() else skin
        a, b = shown.min(0), shown.max(0)
        boxes.append((a[0], b[0], a[1], b[1], a[2], b[2], low.min(), low.max()))
        a, b = np.percentile(shown, [4, 96], axis=0)
        cores.append((a[0], b[0], a[1], b[1], a[2], b[2]))
    return dict(frames=[rounded(x) for x in boxes], core=[rounded(x) for x in cores], trunk=_trunk(model, world, np.array(heights), sure & seen),
                **_places(model, blob, world))


def _trunk(model, world, heights, shown):
    """the parts that go up and down with the waist: {its joint, how high that is in each frame, the lowest point of the trunk}"""
    names = first_joints(model)
    waist = next((names[n] for n in TRUNK if n in names), None)
    if waist is None or shown.sum() <= 20:
        return {}
    heights, middle = heights[:, shown], world[:, waist, 1, 3]
    moves = np.ptp(heights - middle[:, None], axis=0)
    trunk = moves < BUMPS * median(heights.max(1) - heights.min(1))
    if trunk.sum() <= 20:
        return {}
    return dict(joint=waist, y=rounded(middle), low=rounded(heights[:, trunk].min(1)))


def _places(model, blob, world):
    """the joints that effects are hung on, and where some of them are on average"""
    first = hits.layout(blob)[0]
    joints = [measure.be32(blob, first + 0x4C + 4 * k) for k in range(16)]
    joints = [j - (1 << 32) if j >> 31 else j for j in joints]
    at = {str(k): rounded(world[:, joints[k], :, 3].mean(0)) for k in PLACES if 0 <= joints[k] < len(model.joints)}
    return dict(map=joints, at=at)


def stand(blob, giant=False):
    """ten pictures of the idle motion; thirty for one whose wings beat below its trunk (the lowest beat is short)"""
    body = Body(blob)
    found = _over(body, blob, 10, giant)
    if found['trunk']:
        def falls(heights):
            return median(heights) - min(heights)
        low = [f[2] for f in found['frames']]
        height = median([f[3] - f[2] for f in found['frames']])
        if falls(low) - falls(found['trunk']['low']) > BEATS * height:
            found = _over(body, blob, 30, giant)
    model, idle = body.model, body.idle
    start = poses(model, model.animations[idle] if idle is not None else None, [0.0])[0]
    found['joints'] = {name: [j, *rounded(start[j][:3, 3])] for name, j in first_joints(model).items() if name}
    return found
