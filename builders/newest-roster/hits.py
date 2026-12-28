"""When each attack of a model winds up and when its blow lands, in frames at 30 a second.

The games mark the moment in their own clips. Where a clip has no mark, or the motion is not that clip, it is read off the
movement: the burst that reaches the motion's top speed, then the farthest reach right after it."""
import struct

import numpy as np

import hsd_read
import measure
from motions import poses

ATTACKS = 1, 2, 3, 4, 5, 6, 7, 12, 13, 15
BLOWS = {2, 3, 4, 5, 7, 15}             # sections of physical attacks; the others shoot
SMOOTH = .25, .5, .25
# decided by eye: this one is marked while it still crouches, the spines of that one are out a frame after its mark
BY_EYE = {('sword', 'pm0506_00', 'ba20_buturi01'): 18, ('arceus', 'pm0268_00_00', 'rangeattack01'): 16}
KINDS = (('rangeattack01', 'shot'), ('rangeattack02', 'second shot'), ('attack01', 'blow'), ('attack02', 'second blow'),
         ('buturi01', 'blow'), ('buturi02', 'second blow'), ('tokusyu01', 'shot'), ('tokusyu02', 'second shot'))


def layout(blob):
    """(place of the first section, how many, is it XD's own kind of file)"""
    if struct.unpack_from('>H', blob, 0x1A)[0] == 0xC and measure.be32(blob, 0x10) == 17:
        return 0x84, 17, True
    return 0x40 + measure.a32(measure.be32(blob, 0)) + measure.a32(measure.be32(blob, 4)), measure.be32(blob, 8), False


def motion_of(blob, section):
    return measure.be32(blob, layout(blob)[0] + section * 0xD0 + 0x90)


def attacks(blob):
    """{motion: the attack sections that play it}"""
    first, count, xd = layout(blob)
    out = {}
    for s in ATTACKS:
        at = first + s * 0xD0
        if s < count and measure.be32(blob, at + 4) and measure.be32(blob, at + 0x8C) == int(xd):
            out.setdefault(measure.be32(blob, at + 0x90), []).append(s)
    return out


def carriers(model):
    """the joints that carry skin"""
    skin = measure.Skin(model)
    used = {int(j) for j in skin.rig_j}
    if len(skin.sk_j):
        used |= {int(j) for j in np.unique(skin.sk_j[skin.sk_w > .05])}
    return sorted(used) if len(used) >= 4 else list(range(len(model.joints)))


def curves(at):
    """(speed of the fastest tenth of the joints, how far forward the front twentieth is, both over the body's size; do the
    fast ones go forward or down as a blow does, 1, or back and up, -1)"""
    size, n = float((at[0].max(0) - at[0].min(0)).max()) or 1.0, at.shape[1]
    step = np.diff(at, axis=0)
    length = np.linalg.norm(step, axis=2)
    fast = np.argsort(length, 1)[:, -max(1, n // 10):]
    speed = np.take_along_axis(length, fast, 1).mean(1)
    way = np.take_along_axis(step, fast[:, :, None], 1).mean(1)
    way = (way[:, 2] - .8 * way[:, 1]) / np.maximum(speed, 1e-9)
    front = np.sort(at[:, :, 2], 1)[:, -max(1, n // 20):].mean(1) / size
    return np.r_[0, speed / size], front - front[0], np.r_[0, np.clip(way, -1, 1)]


def movement(speed, front, way, shoots):
    """(begin, hit) as the movement shows them"""
    n = len(speed)
    usual = [.25, .4, 1, 1, .45, .2] if shoots else [.35, .5, 1, 1, .72, .45]       # (nearly all clips strike at frames 16 to 24)
    rest = int(.22 * (n - 1)), int(.45 * (n - 1))
    if n < 6:
        return rest
    quick = np.convolve(speed, SMOOTH, 'same')
    ahead = np.convolve(way * speed, SMOOTH, 'same') / np.maximum(quick, 1e-9)
    last = max(4, int(.85 * n))
    if quick[2:last].max() < 1e-4:
        return rest
    reach = np.array([front[t:t + 5].max() for t in range(n)])
    reach = (reach - front.min()) / max(1e-6, front.max() - front.min())
    score = quick * (.75 + .25 * ahead) * (.8 + .2 * reach) * np.interp(np.arange(n, dtype=float), [0, 6, 14, 26, 40, 60], usual)
    score[:2] = score[last:] = 0
    if shoots and n > 40:                   # what it shoots leaves in this part, or at the usual frame if nothing moves then
        score[:12] = score[31:] = 0
        if score.max() < .06 * quick[2:last].max():
            return 14, 20
    top = int(score.argmax())
    while top + 1 < last and quick[top + 1] > quick[top]:
        top += 1
    ahead = front[top:min(n, top + 5)]
    hit = top + int(ahead.argmax())
    if ahead.max() - front[top] < .03:
        hit = min(top + 1, n - 1)
    begin = top
    while begin > 0 and quick[begin - 1] > .25 * quick[top]:
        begin -= 1
    return begin, hit


def begins(speed, hit, shoots):
    """where the movement that ends in the hit begins: back from its quickest part until it was a quarter as quick"""
    quick = np.convolve(speed, SMOOTH, 'same')
    n = len(quick)
    a, b = max(1, hit - 8), min(n - 1, hit + 2)
    top = begin = a + int(quick[a:b + 1].argmax())
    if shoots and quick[top] < .06 * quick[2:max(4, int(.85 * n))].max():
        return max(1, hit - 6)
    while begin > 1 and quick[begin - 1] > .25 * quick[top]:
        begin -= 1
    return max(1, hit - 12, min(begin, hit - 3))


def marked(game, model, clip, n, marks):
    """the hit of a clip by the game's mark, or by where that game always has it; None if neither says"""
    name = clip.split('+')[0]
    for (g, m, c), frame in BY_EYE.items():
        if g == game and m == model and c in name:
            return frame
    kind = next((kind for word, kind in KINDS if word in name.lower()), None)
    first = int(marks[0] + .5) if marks else None
    if game == 'arceus':                    # clips were cut to length and the marks left where they had been; the one long clip is right
        if n > 70 and marks:
            return first
        if kind:
            return {'blow': 15, 'second blow': 20, 'shot': 15, 'second shot': 20}[kind]
    if marks:
        if game == 'za' and kind == 'blow' and first < 19:      # (an old mark: these land at 20 as all the others)
            return 20
        return first if 0 < first < n else None
    if game == 'sword' or not kind:
        return None
    if kind == 'blow':
        usual = 15 if game == 'scarlet' and n < 58 else 20
    elif kind == 'second blow':
        usual = 25 if n > 70 else 20
    else:
        usual = 23 if n > 78 else 20
    return usual if usual < n else None


def find(blob, clips=None):
    """{motion: [wind-up, hit, sections]} of a model; clips: the clips it was converted from"""
    archive, _, idle = measure.split(blob)
    model = hsd_read.Reader(archive).read(True)
    used, names, out = carriers(model), clips.sections() if clips else {}, {}
    for motion, sections in attacks(blob).items():
        if motion == idle or motion >= len(model.animations):
            continue
        shown = model.animations[motion]
        speed, front, way = curves(poses(model, shown, np.arange(0, shown.end() + .01, 1))[:, used][:, :, :, 3])
        shoots, last = not BLOWS.intersection(sections), len(speed) - 1
        begin, hit = movement(speed, front, way, shoots)
        clip = {names[s] for s in sections if names.get(s)}
        if len(clip) == 1:
            clip, = clip
            frames, marks = clips.marks(clip)
            mark = marked(clips.game, clips.model, clip, last, marks) if frames == last else None
            if mark is not None and mark != hit:
                if begin > mark - 3 or mark > hit + 3:          # (else it is still the same movement and begins where it began)
                    begin = begins(np.round(speed, 3), mark, shoots)
                hit = mark
        out[motion] = [max(1, begin), hit, sections]
    return out


def write(blob, found):
    """the model with the two moments in its attack sections"""
    first, count, xd = layout(blob)
    out = bytearray(blob)
    for s in range(count):
        at = first + s * 0xD0
        kind, motions = struct.unpack_from('>2I', blob, at)
        row = found.get(measure.be32(blob, at + 0x90))
        if kind != 4 or not motions or not row or s not in row[2]:
            continue
        begin, hit = (2 * max(1, x) for x in row[:2])           # (the game counts 60 a second)
        begin = min(begin, hit - 1)
        struct.pack_into('>2f' if xd else '>2I', out, at + 0x10, *((begin / 60, hit / 60) if xd else (begin, hit)))
    return bytes(out)
