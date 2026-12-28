"""Where the camera stands for a portrait: the head close up, turned a little so that it looks to the picture's left as on the disc's own portraits, the
eyes well inside the game's circle. A view is (rotation, middle, side): what a square of side x side model units around the middle shows."""
import numpy as np

import raster

CLOUD = 164, 30, 54     # the red of the clouds over a Gigantamax form


def rotation(yaw, pitch, roll=0):
    a, t, g = np.radians([yaw, pitch, roll])
    ry = np.array([[np.cos(a), 0, -np.sin(a)], [0, 1, 0], [np.sin(a), 0, np.cos(a)]])
    rx = np.array([[1, 0, 0], [0, np.cos(t), -np.sin(t)], [0, np.sin(t), np.cos(t)]])
    rz = np.array([[np.cos(g), -np.sin(g), 0], [np.sin(g), np.cos(g), 0], [0, 0, 1]])
    return rz @ rx @ ry


def gaze(look):
    """(yaw, pitch) of the head in the model's space, 0 is straight ahead: from the two eyes, and from the head's joint where that agrees with them"""
    middle, yaw = [], 0.
    for side in 'lr':
        parts = [p for i, p in enumerate(look.parts) if look.shown[i] and look.eyes[i] == side]
        points = [look.points[a:b][look.eye[a:b]] for _, _, _, (a, b) in parts]
        middle.append(np.concatenate(points) if points else [])
    if len(middle[0]) and len(middle[1]):
        x = middle[0].mean(0) - middle[1].mean(0)
        y = float(np.degrees(np.arctan2(-x[2], x[0])))
        y = y - 180 if y > 120 else y + 180 if y < -120 else y
        if abs(y) <= 60 and np.hypot(x[0], x[2]) > .3 * abs(x[1]):
            yaw = y
    f = look.ahead
    side, up = float(np.degrees(np.arctan2(f[0], f[2]))), float(np.degrees(np.arcsin(np.clip(f[1], -1, 1))))
    return yaw, up if look.named and abs(side - yaw) < 25 and abs(up) < 50 else 0.


def outline(look, points, turned, w=112):
    """the outline of the triangles whose points are chosen: (w x w mask, its middle, its side)"""
    q = look.points @ turned.T
    lo, hi = q[points].min(0), q[points].max(0)
    side, c = 1.02 * float(max((hi - lo)[:2])) + 1e-6, (lo + hi) / 2
    scale = w / side
    xyz = np.stack([w / 2 + (q[:, 0] - c[0]) * scale, w / 2 - (q[:, 1] - c[1]) * scale, -q[:, 2] * scale], 1).astype(np.float32)
    visible, ids = (look.there & points).astype(np.uint8), np.full((w, w), -1, np.int32)
    picture, depth = np.zeros((w, w, 4), np.float32), np.full((w, w), 1e30, np.float32)
    light, normals = np.zeros(9, np.float32), np.zeros((len(q), 3), np.float32)
    for i, (_, _, triangles, _) in enumerate(look.parts):
        if look.shown[i]:
            raster.draw(picture, depth, ids, i, triangles, xyz, normals, visible, light)
    return ids >= 0, c, side


def bulk(mask, lo=.06, hi=.94):
    """((x0, x1), (y0, y1)): what holds most of a mask, so that thin horns, ears and whiskers do not count"""
    out = []
    for axis in (0, 1):
        n = mask.sum(axis).astype(float)
        c = np.cumsum(n) / max(1, n.sum())
        out.append((int(np.searchsorted(c, lo)), int(np.searchsorted(c, hi)) + 1))
    return out


def angles(look, o):
    """(where the head looks, how far it is seen from the side, how far from above) as set by hand or measured"""
    yaw, up = gaze(look)
    yaw = o.get('yaw', yaw)
    # how far the snout reaches in front of the eyes, against the head's width: a long one is seen more from the side
    a = np.radians(yaw)
    ahead, across = np.array([np.sin(a), 0, np.cos(a)]), np.array([np.cos(a), 0, -np.sin(a)])
    head = look.points[look.core]
    wide = float(np.ptp(head @ across))
    long = float((head @ ahead).max() - (look.points[look.eye] @ ahead).mean()) if look.eye.any() else float(np.ptp(head @ ahead)) * .5
    turn = o.get('turn', 30 + 22 * float(np.clip((long / max(wide, 1e-6) - .45) / .8, 0, 1)))
    return yaw, turn, o.get('pitch', float(np.clip(6 + .5 * up, -10, 14)))


def pinned(look, o):
    """is the middle of the picture set by hand?"""
    return 'at' in o or o.get('on') == 'eyes' and look.eye.any()


def framed(look, o):
    """the view that the settings o and the look's measures give; right: the same looking the other way"""
    yaw, turn, pitch = angles(look, o)
    way = -1 if o.get('right') else 1
    turned = rotation(yaw + way * turn, pitch, 0)
    q = look.points @ turned.T
    whole = max((q[look.visible].max(0) - q[look.visible].min(0))[:2])
    mask, middle, size = outline(look, look.core, turned)
    (x0, x1), (y0, y1) = bulk(mask)
    n = mask.shape[0]
    px = size / n
    side = 1.24 * max((x1 - x0) * px, (y1 - y0) * px)
    c = np.array([middle[0] + ((x0 + x1) / 2 - n / 2) * px, middle[1] - ((y0 + y1) / 2 - n / 2) * px, middle[2]])
    eyes = look.eye.any()
    if eyes:
        lo, hi = q[look.eye].min(0), q[look.eye].max(0)
        between, (w, h) = (lo + hi) / 2, (hi - lo)[:2]
    if o.get('on') == 'eyes' and eyes:
        c, side = between, o.get('size') or o['span'] * max(w, 1.5 * h)
    elif 'at' in o:
        c, side = np.array(o['at'], float) @ turned.T, o['size']
    elif eyes:
        low = max(1.9 * w, 3.0 * h, .09 * whole)
        if look.named:
            side = min(max(side, low), max(low, 11 * h))
        else:
            side = min(max(low * 1.25, .30 * whole), 1.05 * whole)
            c = between.copy()
            c[1] -= .06 * side
        for k, (off, free) in enumerate(((0., .20), (.06, .12))):       # the eyes stay a little above the middle
            c[k] = float(np.clip(c[k], between[k] - (off + free) * side, between[k] - (off - free) * side))
    if not pinned(look, o):
        side = min(side, 1.06 * whole)
    side /= o.get('zoom', 1)
    c = c + np.array([way * o.get('dx', 0) * side, o.get('dy', 0) * side, 0])
    return turned, c @ turned, side


def limbs(look):
    """the points an arm, a leg, a tail or a wing carries: joints beside the head's own line"""
    if look.root is None:
        return np.zeros(len(look.points), bool)
    beside = ~look.under(look.root)
    beside[look.above(look.root)] = False
    return beside[look.main]


def eyes_seen(look, view, w=72):
    """(points where an eye is seen, points where one would be seen if nothing were in front), or None without an eye part"""
    eyes = [i for i in range(len(look.parts)) if look.eyes[i] in 'lre' and look.shown[i]]
    if not eyes:
        return None
    all_parts, alone = np.full((w, w), -1, np.int32), np.full((w, w), -1, np.int32)
    look.draw(view, w, ids=all_parts)
    look.draw(view, w, only=eyes, ids=alone)
    return int((np.isin(alone, eyes) & np.isin(all_parts, eyes)).sum()), int(np.isin(alone, eyes).sum())


def best(look):
    """the framed view, or near it the one that shows the eyes when something covers them; a limb that still covers them is left out"""
    o = look.options
    view = framed(look, o)
    if 'turn' in o or pinned(look, o):
        return view
    first = eyes_seen(look, view)
    if not first or first[1] < 6 or first[0] >= .72 * first[1]:
        return view
    (_, turn, pitch), found = angles(look, o), []
    for dt in (0, -10, 10, -20, 18):
        for dp in (0, -10, 10, -20):
            other = framed(look, dict(o, turn=turn + dt, pitch=pitch + dp))
            seen = eyes_seen(look, other)
            if seen[1]:
                found.append((seen[0] / max(1, first[1]) * .5 + seen[0] / seen[1] - .012 * abs(dt) - .012 * abs(dp), other, seen))
    top = max(found, key=lambda x: x[0])
    _, other, seen = top if top[0] > found[0][0] + .12 else found[0]
    if seen[0] < .6 * seen[1]:
        turned, middle, side = other
        q, c = look.points @ turned.T, middle @ turned.T
        front = q[:, 2] > (look.points[look.eye] @ turned.T)[:, 2].max() - 1e-6
        near = np.hypot(q[:, 0] - c[0], q[:, 1] - c[1]) < 1.2 * side
        look.hidden = limbs(look) & look.visible & front & near
        if eyes_seen(look, other)[0] - seen[0] < .25 * seen[1]:
            look.hidden = None
    return other


def whole(look, margin=.05):
    """the square around the whole Pokemon, turned to the picture's left"""
    turned = rotation(28, 10)
    mask, c, size = outline(look, look.visible, turned, 160)
    n = mask.shape[0]
    ys, xs = np.nonzero(mask)
    px = size / n
    x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
    side = max(x1 - x0, y1 - y0) * px / (1 - 2 * margin)
    return turned, np.array([c[0] + ((x0 + x1) / 2 - n / 2) * px, c[1] - ((y0 + y1) / 2 - n / 2) * px, c[2]]) @ turned, side


def is_cloud(look, part):
    """the clouds over a Gigantamax form have a texture of four rows, all of one red"""
    x = look.first_texture(look.material(part[0]))
    image = look.image(x) if x else None
    return image is not None and image.shape[0] == 4 and abs(image[:, :, :3].mean((0, 1)) - CLOUD).max() < 24


def giant(look):
    """a Gigantamax form, without its clouds. Where no place is set by hand, the points that effects start from tell where the face is"""
    look.left_out |= {i for i, part in enumerate(look.parts) if is_cloud(look, part)}
    o = dict(look.options)
    if 'at' not in o:
        place = {joint.name: look.world[i][:, 3] for i, joint in enumerate(look.m.joints)}
        one, two = place['EffEye01'], place.get('EffEye02')
        across, eye = (np.array([1., 0, 0]), one) if two is None else (two - one, (one + two) / 2)
        o.setdefault('yaw', round(float(np.degrees(np.arctan2(-across[2], across[0]))), 1))
        o.setdefault('size', round(1.5 * float(np.linalg.norm(place['EffOverHead01'] - place['EffMouth01'])), 2))
        o.setdefault('turn', 25)
        o.setdefault('pitch', 2)
        o['at'] = [round(float(x), 2) for x in (place['EffHeadCenter01'] + eye) / 2]
    o['at'] = [x + d for x, d in zip(o['at'], o.pop('move', (0, 0, 0)))]
    return framed(look, dict(o, size=o['size'] / o.pop('zoom', 1)))


def round_whole(look, room=.045):
    """the whole of a letter inside the game's circle: the smallest circle around it as the settings turn it, and a little room"""
    turned = framed(look, look.options)[0]
    q = look.points[look.visible] @ turned.T
    flat = q[:, :2]
    c = (flat.min(0) + flat.max(0)) / 2
    for i in range(4000):
        d = flat - c
        c = c + d[int((d ** 2).sum(1).argmax())] * (1 / (i + 2))
    r = float(np.sqrt(((flat - c) ** 2).sum(1).max()))
    return turned, np.array([c[0], c[1], float(q[:, 2].mean())]) @ turned, r * 2 / (1 - room)
