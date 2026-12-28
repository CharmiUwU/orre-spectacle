"""Which part of a finished model is which part of the source's model. The converter keeps no names for them, so they are told by
their number of triangles, by what does not change when a mesh is moved or turned, and by their places in the picture."""
import numpy as np

import hsd_read
import measure
from model import track_value

STEPS = np.linspace(0, 1, 17)


def fingerprint(points, triangles, picture):
    """how far the corners lie from their middle, and where they lie in the picture, each as 17 quantiles"""
    corners = points[triangles.reshape(-1)]
    away = np.linalg.norm(corners - corners.mean(0), axis=1)
    places = picture[triangles.reshape(-1)] if len(picture) else np.zeros((1, 2))
    return np.quantile(away, STEPS) / max(away.max(), 1e-9), np.concatenate([np.quantile(places[:, i] % 1, STEPS) for i in (0, 1)])


def seen(model, mesh, part, idle):
    """how much of a part is seen at the start of the wait (the game takes a track's value from 1)"""
    tracks = model.animations[idle].materials.get(mesh.joint) or []
    if part < len(tracks) and tracks[part].aobj:
        for track in tracks[part].aobj.tracks:
            if track.kind == 10 and track.keys:
                return 1.0 - track_value(track, 0)
    return model.materials[mesh.material].alpha if mesh.material is not None else 1.0


def parts_of(data):
    """[(joint, part), triangles, seen, fingerprint] of every part of a finished model that can be drawn"""
    archive, _, idle = measure.split(data)
    model = hsd_read.Reader(archive).read(True)
    found, count = [], {}
    for mesh in model.meshes:
        part = count.get(mesh.joint, 0)
        count[mesh.joint] = part + 1
        if model.joints[mesh.joint].hidden or not mesh.verts:
            continue
        triangles = np.array(mesh.tris, int).reshape(-1, 3)
        points = np.array([v.pos for v in mesh.verts], float)
        picture = np.array([v.uv or (0, 0) for v in mesh.verts], np.float32)
        found.append(((mesh.joint, part), len(triangles), seen(model, mesh, part, idle), fingerprint(points, triangles, picture)))
    return found


def match(data, source):
    """[(joint, part), name in the source, its material, seen, sure]: `sure` is how much worse the next other name fits"""
    ours, theirs = parts_of(data), []
    for mesh in source.meshes():
        triangles = np.array(mesh['triangles'], int).reshape(-1, 3)
        if len(triangles):
            theirs.append((mesh['shape'], mesh['material'], len(triangles),
                           fingerprint(np.array(mesh['positions'], float), triangles, np.array(mesh['uv0'], float).reshape(-1, 2))))
    pairs = []
    for i, (_, count, alpha, (form, picture)) in enumerate(ours):
        for k, (name, _, other, (their_form, their_picture)) in enumerate(theirs):
            fewer = abs(count - other) / max(count, other)
            if fewer > .12:
                continue
            shown = source.rest.get(name)
            pairs.append((fewer * 4 + float(np.abs(form - their_form).max()) * 3 + min(float(np.abs(picture - their_picture).max()), .3) * .3
                          + (.05 if shown is not None and shown != (alpha > .5) else 0), i, k))
    taken, used = {}, set()
    for cost, i, k in sorted(pairs):
        if i not in taken and k not in used:
            taken[i] = cost, k
            used.add(k)
    out = []
    for i, (cost, k) in sorted(taken.items()):
        name = theirs[k][0]
        others = [c for c, a, b in pairs if a == i and b != k and theirs[b][0] != name]
        out.append((ours[i][0], name, theirs[k][1], ours[i][2], round(min(others or [9]) - cost, 3)))
    return out
