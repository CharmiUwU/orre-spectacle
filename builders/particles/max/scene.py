"""Schematic stage for whole-script previews (tools/play.py key KEY).

Sword places effects on bones of the trainer, the Pokemon, the ball locator and the ground under the Pokemon;
this preview cannot load those models, so each anchor is a fixed point of a schematic stage (Sword units, 1 = 1 cm,
trainers 826.3 apart as the script puts them). Everything here is PREVIEW-ONLY; the game places the sets on its
own models (SPEC section 4 lists the placement commands for GAME).
"""
import json
import os
import re

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
SEQ = os.environ['ORRE_SEQ']

GIANT_FROM = 450            # eg_ball01: the Pokemon is put back giant (poke_scale/offset records at f447..450)
GIANT_H = 1500.0            # PREVIEW GUESS: giant height
NORMAL_H = 120.0
GIANT_Z = -1200.0           # PREVIEW GUESS: giant stands this far behind the trainer
POKE_Z = -400.0
HAND = np.array([-35.0, 105.0, 15.0])
BALL_R = 3.8                # the aura03/04 dome meshes are modelled on a Poke Ball of radius 3.8 (Sword units)
GIANT_BALL_R = 40.0         # PREVIEW GUESS: radius of the giant ball held overhead (reference still: about
                            # the trainer's shoulder width)
BALL_GROW = (245, 280)      # PREVIEW GUESS: the ball grows while ball_transform01 plays (its c104 ramp 245-273)
ROMFS = os.environ['ORRE_SWORD']+''
CAM_DIR = os.path.join(ROMFS, 'bin', 'battle', 'waza', 'camera')


def ball_scale(f):
    a, b = BALL_GROW
    g = GIANT_BALL_R / BALL_R
    if f <= a:
        return 1.0
    if f >= b:
        return g
    return 1.0 + (g - 1.0) * (f - a) / (b - a)


def ball_centre(f):
    """PREVIEW GUESS: the ball rests on the raised right hand"""
    return HAND + np.array([0.0, BALL_R * ball_scale(f), 0.0])


def ball_phase(f, key):
    return key.startswith('entrance') and 200 <= f < GIANT_FROM


# ------------------------------------------------------------------ Sword's own camera animations (.gfbcam/.gfbcama)
# Read from the owner's romfs (read-only). gfbcam: f32 roll @0x28, target xyz @0x30, eye xyz @0x48, aspect @0x60,
# fovy (radians) @0x64, far @0x68, near @0x6C. gfbcama: four per-frame arrays, each u32 count + data: roll f32[n],
# target vec3[n], eye vec3[n], fovy f32[n] (found by their counts; the target is always 5 units in front of the
# eye). Frame rate 60. Roll sign: GUESS.
_cams = {}


def _load_cam(name):
    if name in _cams:
        return _cams[name]
    import struct
    base = os.path.join(CAM_DIR, name)
    g = open(base + '.gfbcam', 'rb').read()
    roll0 = struct.unpack_from('<f', g, 0x28)[0]
    tgt0 = np.array(struct.unpack_from('<3f', g, 0x30))
    eye0 = np.array(struct.unpack_from('<3f', g, 0x48))
    fov0 = struct.unpack_from('<f', g, 0x64)[0]
    d = open(base + '.gfbcama', 'rb').read()
    cam = {'roll': np.array([roll0]), 'tgt': tgt0[None], 'eye': eye0[None], 'fov': np.array([fov0])}
    want3 = {'tgt': tgt0, 'eye': eye0}
    want1 = {'roll': roll0, 'fov': fov0}
    found = set()
    i = 0
    while i + 8 <= len(d):
        n = struct.unpack_from('<I', d, i)[0]
        hit = None
        if 2 <= n <= 5000:
            if i + 4 + 12 * n <= len(d):
                v = np.array(struct.unpack_from('<3f', d, i + 4))
                for k, w in want3.items():
                    if k not in found and np.all(np.abs(v - w) < 1e-3):
                        hit = (k, np.frombuffer(d, '<f4', 3 * n, i + 4).reshape(-1, 3), 12 * n)
                        break
            if hit is None and i + 4 + 4 * n <= len(d):
                v = struct.unpack_from('<f', d, i + 4)[0]
                for k, w in want1.items():
                    if k not in found and abs(v - w) < 1e-4:
                        hit = (k, np.frombuffer(d, '<f4', n, i + 4), 4 * n)
                        break
        if hit:
            cam[hit[0]] = hit[1]
            found.add(hit[0])
            i += 4 + hit[2]
        else:
            i += 4
    _cams[name] = cam
    return cam


def sword_camera(key, f):
    """-> (eye, target, fovy degrees, roll radians) in the preview's frame, or None"""
    if not key.startswith('entrance'):
        return None
    if f < 51:
        name, k, off = 'eg_ball/eg_ball01_pc_start_cam', f, np.zeros(3)
    elif f < 81:
        name, k, off = 'eg_ball/eg_ball01_pc_loop_cam', f - 51, np.zeros(3)
    elif f < 449:
        name, k, off = 'eg_ball/eg_ball01_pc_end_cam', f - 81, np.zeros(3)
    else:  # landing camera, PREVIEW GUESS: in the giant's frame
        name, k, off = 'eg_land/eg_land01_cam', f - 449, np.array([0.0, 0.0, GIANT_Z])
    c = _load_cam(name)
    k = min(k, len(c['eye']) - 1)
    return c['eye'][k] + off, c['tgt'][k] + off, float(np.degrees(c['fov'][min(k, len(c['fov']) - 1)])), \
        float(c['roll'][min(k, len(c['roll']) - 1)])


GROWTH = [(450, 0.01), (522, 0.085), (534, 0.13), (584, 0.3), (599, 0.46), (649, 0.8), (660, 1.0)]  # eg_ball01 c8


def growth(f):
    """the giant's scale during eg_ball01 (script c8 records, SCRIPTS.md); 1 elsewhere"""
    if f <= GROWTH[0][0]:
        return GROWTH[0][1]
    for (a, va), (b, vb) in zip(GROWTH, GROWTH[1:]):
        if f <= b:
            return va + (vb - va) * (f - a) / (b - a)
    return 1.0


def poke_h(f, key):
    if key.startswith('entrance') and f >= GIANT_FROM:
        return max(NORMAL_H * 0.25, GIANT_H * growth(f))
    return GIANT_H if key.startswith(('max', 'gmax', 'return')) else NORMAL_H


def anchor(name, f, key):
    giant = (key.startswith('entrance') and f >= GIANT_FROM) or key.startswith(('max', 'gmax', 'return'))
    z = GIANT_Z if giant else POKE_Z
    H = poke_h(f, key)
    pts = {'Waist': 0.45, 'loc_upper': 0.7, 'loc_lower': 0.25, 'Origin': 0.0, 'Head': 0.9, 'ground': 0.0}
    if name in ('RHand', 'loc_ob_ball'):
        return HAND.copy()
    if ball_phase(f, key) and name in ('Waist', 'loc_upper', 'loc_lower'):
        return ball_centre(f)   # PREVIEW GUESS: the 'Pokemon' nodes are the ball's while it is thrown
    return np.array([0.0, pts.get(name, 0.5) * H, z])


# ------------------------------------------------------------------ move stage (Max / G-Max Move previews)
# PREVIEW GUESSES: the user (a giant) stands at z = +700 facing -z, the target at z = -700 facing +z; script
# offsets and cameras are in the 'who' Pokemon's own frame (+z = its forward), as eg757's camera keys suggest
# (the camera of the user's charge sits 2,000 in front of it looking back). Point ids -> height fractions.
MOVE_USER_Z, MOVE_TARGET_Z = 700.0, -700.0
POINT_H = {0: 0.0, 15: 0.0, 32: 0.0, 2: 0.5, 5: 0.5, 30: 0.5, 31: 0.5, 34: 0.5, 6: 0.7, 7: 0.5, 8: 0.9}
TARGET_SIZE = [63]          # 63 normal-size target, 62 giant target (cond target_size)


def who_frame(who):
    if who == 1:
        return np.array([0.0, 0.0, MOVE_TARGET_Z]), np.eye(3)
    return np.array([0.0, 0.0, MOVE_USER_Z]), np.diag([-1.0, 1.0, -1.0])


def who_h(who, key):
    if who == 1:
        return GIANT_H if TARGET_SIZE[0] == 62 else NORMAL_H
    return GIANT_H if key.startswith(('max', 'gmax')) else NORMAL_H


def who_point(who, point, key, local=(0.0, 0.0, 0.0)):
    o, R = who_frame(who)
    h = POINT_H.get(int(point) if point is not None else 0, 0.5) * who_h(who, key)
    return o + R @ (np.asarray(local, float) + np.array([0.0, h, 0.0]))


def choose(cond, key):
    """does a record with these script conditions play in the preview? (side 1, one variant of each choice)"""
    if cond.get('side', 1) != 1:
        return False
    if 'target_size' in cond and cond['target_size'] != TARGET_SIZE[0]:
        return False
    for k, v in cond.items():
        if k in ('side', 'target_size', 'land', 'variant'):
            continue
        if k == 'c23':
            if v != 172:
                return False
            continue
        return False   # other script switches (c5 Max Guard wall, ...) not shown
    return True


_script_cams = {}


def script_camera(key, script, f):
    """eye, target, fovy from the script's c50 camera keys (moves), or None"""
    if script not in _script_cams:
        keys = []
        for line in open(os.path.join(SEQ, 'scripts', script + '.txt')):
            m = re.match(r'\s*(\d+)-(\d+)\s+g\d+\s+(.*?)\s*c50\s+camera_key\(L\)\s+(.*)$', line)
            if not m:
                continue
            cond = {}
            for kv in m.group(3).split(','):
                if '=' in kv:
                    k, v = kv.strip().split('=')
                    try:
                        cond[k] = int(v)
                    except ValueError:
                        cond[k] = v
            prm = parse_params(m.group(4))
            if any(isinstance(x, str) for x in prm[:9]) or not choose(cond, key):
                continue
            keys.append((int(m.group(1)), int(m.group(2)), prm))
        _script_cams[script] = sorted(keys, key=lambda k: k[0])
    keys = _script_cams[script]
    if not keys:
        return None
    cur = None
    for a, b, prm in keys:
        if a > f:
            break
        who, point = int(prm[0]), int(prm[1])
        eye = who_point(who, point, key, prm[2:5])
        tgt = who_point(who, point, key, prm[5:8])
        new = np.r_[eye, tgt, prm[8]]
        if cur is None or b <= a or f >= b:
            cur = new
        else:
            t = (f - a) / (b - a)
            cur = cur * (1 - t) + new * t
    if cur is None:
        a, b, prm = keys[0]
        who, point = int(prm[0]), int(prm[1])
        cur = np.r_[who_point(who, point, key, prm[2:5]), who_point(who, point, key, prm[5:8]), prm[8]]
    return cur[:3], cur[3:6], float(cur[6]), 0.0


def parse_params(s):
    out = []
    for tok in s.split():
        m = re.match(r'^0\*(\d+)$', tok)
        if m:
            out += [0.0] * int(m.group(1))
        elif tok.startswith('"'):
            out.append(tok.strip('"'))
        else:
            try:
                out.append(float(tok))
            except ValueError:
                out.append(tok)
    return out


def stops(script):
    """{group: [frames of c96]}"""
    out = {}
    p = os.path.join(SEQ, 'scripts', script + '.txt')
    for line in open(p):
        m = re.match(r'\s*(\d+)-(\d+)\s+g(\d+).*\bc96\s', line)
        if m:
            out.setdefault(int(m.group(3)), []).append(int(m.group(1)))
    return out


# ------------------------------------------------------------------ the script text (sequence/scripts/<script>.txt)
_lines = {}


def script_lines(script):
    """every command line of a script: dict(a, b, group, cond, cmd, name, params)"""
    if script in _lines:
        return _lines[script]
    out = []
    for line in open(os.path.join(SEQ, 'scripts', script + '.txt')):
        m = re.match(r'\s*(\d+)-(\d+)\s+g(\d+)\s+(.*?)\s*\b(c\d+)\s(.*)$', line.rstrip('\n'))
        if not m:
            continue
        cond = {}
        for kv in m.group(4).replace(' ', ',').split(','):
            if '=' in kv:
                k, v = kv.split('=', 1)
                try:
                    cond[k] = int(v)
                except ValueError:
                    cond[k] = v
        rest = m.group(6).strip()
        parts = rest.split(None, 1)
        # a name starts with a letter, '_' or '?'; parameters start with a digit, '-' or a quoted string
        if parts and re.match(r'^[A-Za-z_?]', parts[0]):
            name, params = parts[0], (parts[1] if len(parts) > 1 else '')
        else:
            name, params = '', rest
        out.append({'a': int(m.group(1)), 'b': int(m.group(2)), 'group': int(m.group(3)), 'cond': cond,
                    'cmd': m.group(5), 'name': name, 'params': params})
    _lines[script] = out
    return out


def compatible(c1, c2):
    return all(c2.get(k, v) == v for k, v in c1.items())


def model_groups(script):
    """groups that load a move model (c120) in this script"""
    return set(L['group'] for L in script_lines(script) if L['cmd'] == 'c120')


PLACE_CMDS = ('c99', 'c98', 'c101', 'c102', 'c103', 'c110', 'c113')


def group_commands(script, prec):
    """all commands of the record's group inside its frames whose conditions agree with the record's"""
    a, b = prec['frames']
    cond = prec.get('conditions') or {}
    return [L for L in script_lines(script) if L['group'] == prec['group'] and a <= L['a'] <= b and
            compatible(L['cond'], cond) and L['cmd'] != 'c95']


REG = {}   # (key, group) -> Placement of the set playing in that group (for c103 'at group N')


def effect_cmd(L):
    n = int(L['cmd'][1:])
    return 96 <= n <= 119


def wanted(cond, key):
    if key.startswith(('entrance', 'return')):
        return cond.get('side', 1) == 1
    return choose(cond, key)


class Placement:
    """one particle record + its group's commands in the script -> matrix(frame) and effect scale.
    Placement commands form a track: each sets the anchor from its first frame; a c99 with a frame range moves the
    set from where it was to the new point over that range (LIKELY)."""

    def __init__(self, prec, key, script=None):
        self.key = key
        self.start, self.end = prec['frames']
        self.group = prec['group']
        self.scale_keys = []   # (frame_from, frame_to, scale xyz)
        self.rot = np.zeros(3)
        self.track = []        # (a, b, state)
        cmds = group_commands(script, prec) if script else \
            [dict(a=c['frames'][0], b=c['frames'][1], cond={}, cmd=c['cmd'], params=c['params'])
             for c in prec['same_group_commands']]
        st = {'anchor': 'ground', 'offset': np.zeros(3), 'who': 0, 'point': 0, 'poke_scale': False, 'ref': None}
        for c in cmds:
            if not effect_cmd(c) or not wanted(c['cond'], key):
                continue
            prm = parse_params(c['params'])
            nm = c['cmd']
            nums = [x for x in prm if not isinstance(x, str)]
            strs = [x for x in prm if isinstance(x, str)]
            new = None
            if nm == 'c110':
                w = nums[0] if nums else 0
                if w == -1:
                    new = None   # LIKELY: -1 = stop following; the preview's Pokemon do not move, so nothing changes
                elif w > 1 and script and int(w) in model_groups(script):
                    new = dict(st, anchor='model', ref=int(w), node=strs[0] if strs else None, who=1,
                               offset=np.zeros(3), poke_scale=False)   # a joint of the model in group w
                else:
                    new = dict(st, anchor=strs[0] if strs else 'Waist', who=1 if w == 1 else 0,
                               offset=np.zeros(3), poke_scale=True)
            elif nm == 'c113':
                new = dict(st, anchor=strs[0] if strs else 'RHand', offset=np.zeros(3), poke_scale=False)
            elif nm in ('c101', 'c102'):
                new = dict(st, anchor=strs[0] if strs else 'loc_ob_ball', offset=np.zeros(3), poke_scale=False)
            elif nm == 'c99':
                new = dict(st, anchor='ground', offset=np.array(nums[2:5], float) if len(nums) >= 5 else np.zeros(3),
                           who=int(nums[0]) if nums else 0, point=int(nums[1]) if len(nums) > 1 else 0,
                           poke_scale=False)
            elif nm == 'c98':   # effect_offset: an offset on the current anchor; with none yet, camera space (LIKELY)
                o = np.array(nums[:3], float) if len(nums) >= 3 else np.zeros(3)
                if self.track:
                    new = dict(st, offset=o)
                else:
                    new = dict(st, anchor='camera', offset=o)
            elif nm == 'c103':
                new = dict(st, anchor='group', ref=int(nums[0]) if nums else None, offset=np.zeros(3))
            elif nm == 'c104':
                if len(nums) >= 3 and not any(isinstance(x, str) for x in prm[:3]):
                    self.scale_keys.append((c['a'], c['b'], np.array(nums[:3], float)))
            elif nm == 'c105':
                self.rot = np.radians(np.array(nums[:3], float))
            if new is not None:
                self.track.append((c['a'], c['b'], new))
                st = new
        if not self.track:
            self.track.append((self.start, self.start, st))
        REG[(key, self.group)] = self
        self._frozen = None

    # compatibility with the older single-anchor code
    @property
    def anchor(self):
        return self.track[0][2]['anchor']

    def scale(self, f):
        s = np.ones(3)
        for a, b, v in self.scale_keys:
            if f >= b:
                s = v
            elif f >= a:
                t = (f - a) / max(1, b - a)
                s = s * (1 - t) + v * t
        return s

    def state_pos(self, st, f, cam):
        """world position and frame rotation of one anchor state"""
        k = self.key
        if st['anchor'] == 'camera':
            if cam is None:
                return np.zeros(3), np.eye(3)
            o = st['offset']
            return cam.pos + cam.right * o[0] + cam.up * o[1] + cam.fwd * o[2], \
                np.c_[cam.right, cam.up, -cam.fwd]
        if st['anchor'] == 'group':
            other = REG.get((k, st['ref']))
            if other is not None and other is not self:
                return other.pose(f, cam)[:2]
            return who_point(1, 0, k), who_frame(1)[1]
        if st['anchor'] == 'model':
            return who_point(1, 2, k), who_frame(1)[1]   # PREVIEW GUESS: a joint of a move's model ~ the target
        if k.startswith(('entrance', 'return')):
            return anchor(st['anchor'], f, k) + st['offset'], np.eye(3)
        if st['anchor'] == 'ground':
            return who_point(st['who'], st['point'], k, st['offset']), who_frame(st['who'])[1]
        frac = {'Waist': 0.45, 'loc_upper': 0.7, 'loc_lower': 0.25, 'Origin': 0.0, 'Head': 0.9}
        o, R = who_frame(st['who'])
        return o + R @ (st['offset'] + np.array([0.0, frac.get(st['anchor'], 0.5) * who_h(st['who'], k), 0.0])), R

    def position(self, f, cam=None):
        return self.pose(f, cam)[0]

    def pose(self, f, cam=None):
        prev = None
        cur = None
        for a, b, st in self.track:
            if a > f and cur is not None:
                break
            if st['anchor'] == 'frozen':
                if cur is not None:
                    cur = (cur[0], cur[1], cur[2])
                continue
            p, R = self.state_pos(st, f, cam)
            if cur is not None and b > a and f < b and st['anchor'] == 'ground':
                t = (f - a) / (b - a)
                p = cur[0] * (1 - t) + p * t
            cur = (p, R, st)
        return cur

    def matrix(self, f, cam=None):
        import play
        s = self.scale(f)
        p, R, st = self.pose(f, cam)
        an = st['anchor']
        if st['poke_scale'] and ball_phase(f, self.key) and an in ('Waist', 'loc_upper', 'loc_lower'):
            s = s * ball_scale(f)  # effects on the ball's nodes take the ball's scale (aura03 dome = ball size)
        elif st['poke_scale'] and an in ('loc_upper', 'loc_lower') and self.key.startswith('entrance') \
                and f >= GIANT_FROM:
            s = s * (poke_h(f, self.key) / NORMAL_H)  # PREVIEW GUESS: effects on the growing giant's nodes take
            # its scale relative to a normal-size Pokemon (c8 growth 0.01 -> 1.0 of a GIANT_H giant)
        elif st['poke_scale'] and self.key.startswith('return') and an in ('loc_upper', 'loc_lower') and \
                poke_h(f, self.key) > NORMAL_H:
            s = s * 120.0  # PREVIEW GUESS: effects on the giant's bones take the giant's scale
        elif st['poke_scale'] and not self.key.startswith(('entrance', 'return')) and \
                who_h(st['who'], self.key) > NORMAL_H:
            s = s * (GIANT_H / NORMAL_H)   # PREVIEW GUESS (as in the entrance's giant phase)
        m = play.srt(s, self.rot, np.zeros(3))
        m[:3, :3] = R @ m[:3, :3]
        m[:3, 3] = p
        return m


def key_records(key):
    d = json.load(open(os.path.join(SEQ, 'EFFECTS.json')))
    k = d['keys'][key]
    return k['script'], k['particles']
