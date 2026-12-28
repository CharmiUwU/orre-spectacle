"""Sword's own picture of a move, tick by tick, in Sword's own geometry: the user at the origin looking to +z, x to its left, y up, in
centimetres; the target GAP before it, looking back.

A camera command is (first tick, last tick, command, numbers). Commands: 47 a place in the field, 50 a place beside one Pokemon, 51 a
place beside one or in the field, 52 and 53 back to the battle's own view, 54 round what it looks at, 56 a turn to one Pokemon, 58 a roll."""
import math

GAP = 440.
TALL, WIDE = 150., 55.                  # an ordinary Pokemon
BATTLE = ((-256, 50, -245), (62, 75, 240), 30.)         # the battle's own view: eye, aim, lens
DOUBLE = ((-290, 180, -435), (43, 60, 220), 30.)        # the same in a double battle
HEIGHTS = {0: 0, 15: 75, 5: 75, 6: 115, 2: 105, 8: 105, 4: 140, 3: 95, 7: 120, 16: 0, 32: 0, 1: 75}     # of the points of a body


def curve(family, t):
    if family == 0:
        return 1-math.cos(t*math.pi/2)
    if family < 5:
        return t**(family+1)
    if family == 5:
        return 2.**(10*(t-1)) if t else 0.
    if family == 6:
        return 1-math.sqrt(max(0, 1-t*t))
    if family == 7:
        return t*t*(2.70158*t-1.70158)
    return t*t*(3-2*t)


def ease(code, t):
    """the scripts' easings: nine curves, each as start, end and both"""
    code = int(code)
    if code <= 0 or code > 33 or t <= 0 or t >= 1:
        return min(1, max(0, t))
    family, side = divmod(code-1, 3)
    if side == 0:
        return curve(family, t)
    if side == 1:
        return 1-curve(family, 1-t)
    return curve(family, 2*t)*.5 if t < .5 else 1-curve(family, 2-2*t)*.5


def beside(who, point, v):
    """a place counted from a point of the user (0) or the target (1)"""
    h = HEIGHTS.get(int(point), 75)
    return (-v[0], v[1]+h, GAP-v[2]) if who else (v[0], v[1]+h, v[2])


def field(v):
    """a place counted from the middle of the field"""
    return -v[0], v[1], GAP/2-v[2]


def step(pose, base, key, f, lens):
    """where a command has taken the camera by tick f. lens: what a lens of 0 is (0: as it was before)"""
    a, b, c, v = key
    eye, aim, fov = pose
    if c in (48, 58):
        return pose
    part = lambda e: ease(e, (f-a)/(b-a)) if f < b else 1.
    if c == 54:
        w = math.radians(v[0]*part(v[4]))
        d = [eye[i]-aim[i] for i in range(3)]
        return (aim[0]+d[0]*math.cos(w)+d[2]*math.sin(w), eye[1], aim[2]-d[0]*math.sin(w)+d[2]*math.cos(w)), aim, fov
    if c == 56:
        t, to = part(v[1]), beside(int(v[0]), 15, (0, 0, 0))
        return eye, tuple(aim[i]+(to[i]-aim[i])*t for i in range(3)), fov
    pick = lambda new, old, used: tuple(new[i] if used[i] else old[i] for i in range(3))
    if c in (52, 53):
        (to, look, wide), e = base, v[0]
    elif c == 50:
        used = v[15:21] if len(v) >= 21 else (1,)*6
        to = pick(beside(int(v[0]), v[1], v[2:5]), eye, used)
        look = pick(beside(int(v[0]), v[1], v[5:8]), aim, used[3:])
        wide, e = v[8] if v[8] > 1 else lens or fov, v[14]
    elif c == 47:
        wide, e = v[6] if v[6] > 1 else lens or fov, v[7]
        if v[8]:                                        # from where it is
            to = tuple(eye[i]+d for i, d in enumerate((-v[0], v[1], -v[2])))
            look = tuple(aim[i]+d for i, d in enumerate((-v[3], v[4], -v[5])))
        else:
            used = v[9:15] if len(v) >= 15 else (1,)*6
            to, look = pick(field(v[:3]), eye, used), pick(field(v[3:6]), aim, used[3:])
    else:
        at = field if int(v[0]) == 2 else lambda q: beside(int(v[0]), 0, q)
        to, look = at(v[1:4]), at(v[4:7])
        wide, e = v[7] if v[7] > 1 else lens or fov, v[10]
    t = part(e)
    return (tuple(eye[i]+(to[i]-eye[i])*t for i in range(3)), tuple(aim[i]+(look[i]-aim[i])*t for i in range(3)), fov+(wide-fov)*t)


def pose_at(keys, f, double, lens):
    """(eye, aim, lens) at tick f"""
    pose = base = DOUBLE if double else BATTLE
    begun = [k for k in keys if k[2] != 58 and k[0] <= f]
    for i, k in enumerate(begun):
        end = begun[i+1][0] if i+1 < len(begun) else f
        pose = step(pose, base, k, min(f, end), lens)
    return pose


def view(eye, aim, fov, aspect=16/9.):
    """where a point stands in the picture: -1 to 1 across and up, and how far away; None behind the lens"""
    z = [eye[i]-aim[i] for i in range(3)]
    n = math.sqrt(sum(a*a for a in z)) or 1
    z = [a/n for a in z]
    h = math.hypot(z[0], z[2]) or 1e-6
    x = [z[2]/h, 0, -z[0]/h]
    y = [z[1]*x[2], z[2]*x[0]-z[0]*x[2], -z[1]*x[0]]
    slope = math.tan(math.radians(fov)/2)

    def place(q):
        v = [q[i]-eye[i] for i in range(3)]
        d = -sum(v[i]*z[i] for i in range(3))
        if d < 5:
            return None
        return sum(v[i]*x[i] for i in range(3))/(d*slope*aspect), sum(v[i]*y[i] for i in range(3))/(d*slope), d
    return place


def seen(place, foot):
    """the share of a body in the picture, and its height there (1: the picture's own)"""
    points = [(foot[0]+WIDE*k*math.cos(a), foot[1]+TALL*y, foot[2]+WIDE*k*math.sin(a))
              for y, k in ((.02, .6), (.3, .9), (.55, .8), (.8, .55), (1, .25)) for a in (0, 1.57, 3.14, 4.71)]
    found = [q for q in map(place, points) if q]
    if not found:
        return 0., 0.
    inside = sum(1 for q in found if abs(q[0]) <= 1 and abs(q[1]) <= 1)
    return inside/len(points), (max(q[1] for q in found)-min(q[1] for q in found))/2
