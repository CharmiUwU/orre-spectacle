"""What the first conversion left out: see-through parts whose picture runs, lights that face the camera, a picture under another.

They hang on the empty joints that carry them in Sword."""
import struct

import numpy as np

import colours
import new_parts
import replace
import running
import sword_clips
import swordfix
import texels
from giant import EDGE
from running import DOWN, INSTEAD, TIMES, Lies, Run
from source import UNIT

LATE = 0x60000000                      # (how such a material is drawn: after the solid ones, without setting the depth)
PLAIN = LATE | 0x2011                  # (one colour, one picture, no light of the game's)
OVER = .4                              # (of Sword's units: how far a part drawn over itself stands out)
FACES = 0x880                          # (a joint's flags: it turns to the camera)
STAR = 20                              # (of our units: the width of a light whose corners' third colour says 1)


def one_colour(giant, like, texture, rgb, blending=replace.SEE_THROUGH):
    """a see-through material of one colour (0..255) with a picture object: its place"""
    colour = new_parts.copy(giant, giant.u32(like + 12), 0x14, ())
    giant.data[colour + 4:colour + 8] = bytes(int(x) for x in rgb) + b'\xff'
    return _see_through(giant, texture, colour, PLAIN, blending)


def _see_through(giant, texture, colour, flags, blending):
    blending = giant.add(blending)
    at = giant.add(struct.pack('>6I', 0, flags, 0, 0, 0, 0))
    for pointer, to in ((8, texture), (12, colour), (20, blending)):
        giant.point(at + pointer, to)
    return at


# ---- parts whose picture runs ----

def hung(giant, n, ticks, down=0, across=0, steps=None, halved=0):
    """see-through parts of one colour whose picture runs; both of their sides are seen. steps: how many steps the picture takes
    in a round, None for an even run. halved: how often the height of the picture is halved"""
    source = giant.source
    look, a = source.info.look(n), source.plain.rgba(n, 'Col0Tex')
    opacity, rgb = a[:, :, 3].astype(float), a[:, :, :3][a[:, :, 3] > 0].astype(float)
    for _ in range(halved):
        opacity = opacity.reshape(opacity.shape[0] // 2, 2, opacity.shape[1]).mean(1)
    tint = running.glowing(np.tile(colours.linear(rgb.mean(0) / 255.), (2, 2, 1)))[0, 0, :3]
    like, (h, w) = giant.place(giant.pairs[0]), opacity.shape
    entry = new_parts.new_picture(giant, texels.ia4(opacity, 15), w, h, texels.IA4)
    lies = Lies((1, 1), (0, 0), tuple(EDGE[x] for x in look['wc']))
    texture = running.picture_object(giant, giant.u32(like + 8), entry, lies, (4, 4))
    material, place = one_colour(giant, like, texture, tint), new_parts.plain_placing(look['C'])
    for mesh in source.meshes:
        if mesh.material == n:
            new_parts.hang(giant, giant.joint(mesh.joint), [new_parts.add_mesh(giant, mesh.given, material, place, True)])
    what, by = (running.ACROSS, across * look['C'][0]) if across else (DOWN, -down * look['C'][1])
    if steps:
        return [Run(texture, what, ticks, [(k * ticks // steps, k / steps * by) for k in range(steps)], False)]
    return [Run(texture, what, ticks, [(0, 0 * by), (ticks, by)])]


# ---- lights that face the camera ----

def lights(giant, n, ticks, core):
    """Sword draws a star into a mask, turned to the camera, and lets a ball of one colour (`core`) show through it. Here the star
    itself has that colour, as far before the middle of the ball as the ball is thick, on the empty joint at that place, which
    the game turns to the camera. Its picture steps on when Sword's does"""
    source, joints, rest = giant.source, giant.model.joints, giant.rest()
    star, ball = (next(m.given for m in source.meshes if m.material == q) for q in (n, core))
    mask, like = source.plain.rgba(n, 'Mask0Texture')[:, :, 0], giant.place(giant.pairs[0])
    entry = new_parts.new_picture(giant, texels.i4(mask), mask.shape[1], mask.shape[0], 0)
    texture = running.picture_object(giant, giant.u32(like + 8), entry, Lies((1, 1), (0, 0), (1, 0)), (0, 4))
    tint = np.round(colours.display(np.array(source.info.mats[core]['colours']['BaseColor0'][:3], float)) * 255)
    material = one_colour(giant, like, texture, tint)

    def carriers(mesh):
        return [source.joints[max(w, key=lambda q: q[1])[0]] for w in mesh['weights']]
    corners, uv = np.array(star['colors'], float), np.array(star['uv0'], float)[:, :2]
    (points, on), (ball_points, ball_on) = ((np.array(m['positions'], float)[:, :3] * UNIT, carriers(m)) for m in (star, ball))
    for name in dict.fromkeys(on):
        own = [k for k, x in enumerate(on) if x == name]
        round_it = ball_points[[k for k, x in enumerate(ball_on) if x == name]]
        middle, thick = points[own].mean(0), np.linalg.norm(round_it - round_it.mean(0), axis=1).max()
        joint = next(k for k, j in enumerate(joints) if j.parent >= 0 and joints[j.parent].name == name
                     and not any(i.parent == k for i in joints) and not giant.u32(giant.joint_at[k] + 0x10)
                     and np.linalg.norm(rest[k][:, 3] - middle) < .02
                     and np.abs(np.linalg.norm(rest[k][:, :3], axis=0) - 1).max() < 1e-3)
        own.sort(key=lambda k: (corners[k, 0], -corners[k, 1]))        # (left top, left bottom, right top, right bottom: a strip)
        wide = corners[own[0], 2] * STAR
        flat = [((corners[k, 0] - .5) * wide, (corners[k, 1] - .5) * wide, thick) for k in own]
        lists = [giant.add(np.asarray(x, '>f4').tobytes(), 32) for x in (flat, np.tile([0., 0., 1.], (4, 1)), uv[own])]
        rows = (new_parts.POSITION, 3, 1, 12), (new_parts.NORMAL, 3, 0, 12), (new_parts.UV, 3, 1, 8)
        stored = new_parts.layout(giant, [row + (at,) for row, at in zip(rows, lists)])
        strip = struct.pack('>BH', new_parts.STRIP, 4) + b''.join(struct.pack('>3H', k, k, k) for k in range(4))
        drawn = giant.add(strip + bytes(-len(strip) % 32), 32)
        polygons = giant.add(struct.pack('>3I2H2I', 0, 0, 0, 0, 1, 0, 0))
        giant.point(polygons + 8, stored)
        giant.point(polygons + 0x10, drawn)
        new_parts.hang(giant, joint, [new_parts.add_part(giant, material, polygons)], FACES)
    track, steps = swordfix.tracks(sword_clips.content(source.name, sword_clips.ALWAYS))[0][n, 'transU'], {}
    for frame, place in track:                           # (it only climbs: each place from the frame that reaches it)
        steps.setdefault(place, frame)
    return [Run(texture, running.ACROSS, ticks, [(frame * ticks / track[-1][0], 0 - place) for place, frame in steps.items()], False)]


# ---- a picture that shows through a still one ----

def _uncovered(giant, n, part, first, second, shows):
    """where the running picture shows through, the part's own whole picture gets the still one's colour alone (it had a standing
    copy of the running one mixed in, which would show twice); the shape's shading stays"""
    look, box, old = giant.source.info.look(n), giant.fit(part)[0], giant.look.picture(part.texture.image)[:, :, :3].astype(float)
    h, w = old.shape[:2]
    u, v = np.meshgrid(colours.across(box, w), colours.down(box, h))
    share = shows(u, v)[:, :, None]
    still, run = (colours.layer(a[:, :, :3].astype(np.float32), look, which, u.ravel(), v.ravel()).reshape(h, w, 3) / 255
                  for a, which in ((second, 'L'), (first, 'C')))
    alone, both = (running.glowing(colours.linear(rgb))[:, :, :3].astype(float) for rgb in (still, run * share + still * (1 - share)))
    form = np.clip((old.sum(2) + 8) / (both.sum(2) + 8), .85, 1.15)[:, :, None]
    new = np.concatenate([(alone * form).clip(0, 255).round().astype(np.uint8), np.full((h, w, 1), 255, np.uint8)], 2)
    replace.blocks(giant, part.texture.image, new, share[:, :, 0] > .004)


def _still_shade(giant, n, part, first, second, shows, lo, hi, share):
    """(the shape's shading in that stretch of the picture, how much brighter the running picture has to be under it), out of the
    whole picture there was"""
    look, box = giant.source.info.look(n), giant.fit(part)[0]
    old = giant.look.picture(part.texture.image)[:, :, :3].astype(float)
    (h, w), (rows, columns) = old.shape[:2], share.shape
    top, bottom = int(round(lo * h)), int(round(hi * h))
    u, v = np.meshgrid(colours.across(box, w), colours.down(box, h)[top:bottom])
    q = shows(u, v)[:, :, None]
    still, run = (colours.layer(a[:, :, :3].astype(np.float32), look, which, u.ravel(), v.ravel()).reshape(u.shape + (3,))
                  for a, which in ((second, 'L'), (first, 'C')))
    shade = (old[top:bottom].sum(2) + 1) / ((run * q + still * (1 - q)).sum(2) + 1)
    shade = shade.reshape(rows, 2, columns, 2).mean((1, 3))
    most = min(float(np.percentile(shade[share > .02], 99.5)), 250 / float(first[:, :, :3].max()))
    return np.round(np.clip(shade / most, 0, 1) * 255).astype(np.uint8), most


def through(giant, n, ticks, down, shaded=False):
    """a picture that runs beneath a still one which is clear in a small place only: the triangles of that place are drawn once
    more over themselves, see-through, with the running picture and one that says how much of it shows. The part itself stays as
    it is, as sharp as before. shaded: the game's light falls on the part, so its shading lies still on the running picture"""
    source, look, (part,) = giant.source, giant.source.info.look(n), giant.made_of(n)
    mesh, t, box, place = part.source, part.texture, giant.fit(part)[0], new_parts.placing(giant, part)
    first, second = running.picture(source, n, 'Col0Tex', 1024 if shaded else 512), running.picture(source, n, 'LyCol0Tex', 512)
    clear = 1 - second[:, :, 3:].astype(np.float32) / 255

    def shows(u, v):
        return colours.layer(clear, look, 'L', u.ravel(), v.ravel())[:, 0].reshape(u.shape)
    inside = np.array([(p, q, 12 - p - q) for p in range(13) for q in range(13 - p)], float) / 12
    u, v = (np.einsum('kc,tc->tk', inside, mesh.uv[mesh.triangles][:, :, k]) for k in (0, 1))
    keep = mesh.triangles[shows(u, v).max(1) > .02]
    used, numbers = np.unique(keep, return_inverse=True)
    normals = np.array(mesh.given['normals'], float)[used, :3]
    normals /= np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-9)
    piece = dict(mesh.given, positions=np.array(mesh.given['positions'], float)[used, :3] + normals * OVER, normals=normals,
                 uv0=mesh.uv[used], weights=[mesh.given['weights'][k] for k in used], triangles=numbers.reshape(-1, 3))
    # the stretch of the picture, up and down, that holds the place, in whole tiles
    image = giant.model.images[t.image]
    y = (place(mesh.uv[used])[:, 1] - t.trans[1]) * t.repeat_t / t.scale[1]
    cell = np.floor((y.min() + y.max()) / 2)
    lo = max(0, np.floor((y.min() - cell) * image.width / 2 / 8 - .5) * 16 / image.width)
    hi = min(1, np.ceil((y.max() - cell) * image.width / 2 / 8 + .5) * 16 / image.width)
    w, h = image.width // 2, max(8, -(-int(round((hi - lo) * image.height / 2)) // 8) * 8)
    hi = lo + h * 2 / image.height
    share = shows(*np.meshgrid(colours.across(box, w), box[2] * (lo + (np.arange(h) + .5) / h * (hi - lo)) + box[3]))
    lies = Lies((t.scale[0] / t.repeat_s, t.scale[1] / t.repeat_t * (hi - lo)),
                (t.trans[0], t.trans[1] + (cell + lo) * t.scale[1] / t.repeat_t), (t.wrap_s, 0))
    mask, items = new_parts.new_picture(giant, texels.ia4(share * 255, 15), w, h, texels.IA4, True), []
    if shaded:
        shade, most = _still_shade(giant, n, part, first, second, shows, lo, hi, share)
        items = [(new_parts.new_picture(giant, texels.i8(shade), w, h, texels.I8, True), lies, TIMES)]
        run = running.raised(first[:, :, :3], most)
    else:
        run = running.glowing(running.linear(first))
        _uncovered(giant, n, part, first, second, shows)
    run, like = running.add(giant, run), giant.place(part)
    texture = running.picture_object(giant, giant.u32(like + 8), mask, lies, (5, 4))
    material = _see_through(giant, texture, giant.u32(like + 12), giant.u32(like + 4) & 0xFFFF | LATE, replace.SEE_THROUGH)
    lies = running.laid(giant, part, look['C'], look['wc'])
    texture = running.behind(giant, material, [(run, lies, INSTEAD)] + items)[0]
    new_parts.hang(giant, giant.joint(mesh.joint), [new_parts.add_mesh(giant, piece, material, place)])
    return running.rounds(texture, lies, ticks, 0, down)
