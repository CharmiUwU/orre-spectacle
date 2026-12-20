"""dmxpack.py OUT.bin: EFFECTS' delivery (effects/deliver/keys/*.bin, placements-1/3/4.json) and Sword's entrance cameras
in one file for the game (host/gen8_dmxfx.inc reads it; 'DMXK' version 1, big-endian). Nothing here changes a value of EFFECTS': records and meshes are copied byte for byte; pictures
are stored ONCE for all keys (shared), each also at half size (the fallback when the game's heap has no room).

header (0x40)  'DMXK', u32 1, nkeys, key_off, ntex, tex_off, place_off, place_size, ncam, cam_off, file_size
key   (0x40)   char[32] name, u32 blob_off, blob_size, list_off (u16 global picture numbers, the key's order),
               u32 ntex, full_bytes, half_bytes, u32 cam_off (schedule), ncam (entries)
picture (0x20) u16 w, h, u8 gx_format, 3 pad, u32 full_off, full_size, u16 half_w, half_h, u32 half_off, half_size,
               u32 Sword id, u32 0
camera  (0x20) char[24] name, u32 rows, u32 data_off: per frame f32 eye xyz, target xyz, fov (degrees), roll (the
               entrance's); a Max Move's: three rows a frame (build_move_cams)
schedule(0x08) s16 from (script frame), u8 camera, u8 frame (0 the trainer's, 1 the giant's), s16 first camera frame, 0
blob           the key's MPTC v2 file without its pictures: header, sets, emitters, picture table (data_offset 0, the
               picture's global number at +0x14), mesh table, mesh data (offsets inside the blob)
place (DMPL v2) see below (key names as the placements' keys; 'entrance-gmax' -> blob of 'entrance')

DMPL v2: header 'DMPL', 2, nkeys, 16; key (0x30) char[32] name, u32 nsets, u32 set_off, u32 blob key index, u32 0
set (0x50)  char[48] pack, s16 start, end, stop (-1 none), u8 size (0 any, 62 giant target, 63 normal), u8 skip,
            u8 ntrack, u8 nscale, u16 group, u32 track_off, u32 scale_off, f32 turn xyz (degrees)
track(0x20) s16 from, to, u8 kind, u8 node, u8 who, u8 point, f32 offset xyz, s16 ref, u8 poke_scale, u8 glide,
            u8 size, 3 pad          kind 1 pokemon 2 freeze (release) 3 trainer 4 locator 5 ground 6 group 8 camera
            9 model; node 0 Origin 1 Waist 2 loc_upper 3 loc_lower 4 Head 5 RHand 6 loc_ob_ball 7 locator 8 other
scale(0x14) s16 from, to, f32 xyz, u8 size, 3 pad
"""
import hashlib
import json
import re
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
RUN = os.environ['ORRE_RUN']
EFF = os.path.join(RUN, 'effects', 'deliver')
sys.path.insert(0, os.path.join(HERE, 'fx'))
import scene  # noqa: E402  (Sword's camera reader, read-only romfs)
scene.SEQ = os.environ['ORRE_SEQ']   # (the clone sits one folder deeper)

GX_I4, GX_I8, GX_IA4, GX_IA8, GX_RGBA8 = 0, 1, 2, 3, 6
KINDS = {'pokemon': 1, 'release': 2, 'trainer': 3, 'locator': 4, 'ground': 5, 'group': 6, 'offset': 7, 'camera': 8,
         'model': 9}
NODES = {'Origin': 0, 'Waist': 1, 'loc_upper': 2, 'loc_lower': 3, 'Head': 4, 'RHand': 5, 'loc_ob_ball': 6, 'locator': 7}
CAMS = ['eg_ball/eg_ball01_pc_start_cam', 'eg_ball/eg_ball01_pc_loop_cam', 'eg_ball/eg_ball01_pc_end_cam',
        'eg_land/eg_land01_cam']
# the entrance's shots (scene.sword_camera's, from scripts/eg_ball01.txt: c61 at 0, 51, 81 on the trainer, c59 at 449)
ENTRANCE_CAMS = [(0, 0, 0, 0), (51, 1, 0, 0), (81, 2, 0, 0), (449, 3, 1, 0)]
# the faint's shots (scripts/eg_down_ball.txt: c59 at 0, 31, 61, 117 in the giant's frame) and its sets left out: from
# 217 on XD's own faint (its recall into the ball, the trainer's recall motion) stands for Sword's collapse, shine, recall
# beam and trainer cut-in (eg_down_scale_down02_shine, ee600, ee620; eg_down_cam_05)
DOWN_CAMS = ['eg_down/eg_down_cam_01', 'eg_down/eg_down_cam_02', 'eg_down/eg_down_cam_03', 'eg_down/eg_down_cam_04']
DOWN_SCHED = [(0, 4, 1, 0), (31, 5, 1, 0), (61, 6, 1, 0), (117, 7, 1, 0)]
DOWN_HANDOVER = 217
# the faint's third burst (exp01 at 62, to 218 in Sword) ends at the cut to eg_down_cam_04 (117): its smoke has no
# erosion here (Sword's custom shader thins it; not drawn by the converted sets), so it stayed opaque and filled
# cam_04's whole shot of the shrink, and the battle camera's first frames after it (STAND-IN until the erosion is drawn)
DOWN_SMOKE_CUT = (62, 117)
SWITCH_SCHED = [(0, 7, 1, 0)]   # eg_down_switch: eg_down_cam_04 from its 0 (scripts/eg_down_switch.txt c59)
SWITCH_HANDOVER = 80           # (its collapse from 80 on: XD's own recall)
CAMS = CAMS + DOWN_CAMS


def load_cam(name):
    """scene._load_cam, but the eg_down shots read here: their .gfbcam is 164 bytes (no roll field: target at 0x2C, eye
    at 0x44, fov at 0x60) or 168; their .gfbcama: eye and target per frame where animated (cam_04), else the one shot
    held (scene's search takes a short track of non-numbers for cam_02's and cam_03's eye)"""
    g = open(os.path.join(scene.CAM_DIR, name + '.gfbcam'), 'rb').read()
    if not name.startswith('eg_down/'):
        return scene._load_cam(name)
    o = 0 if len(g) == 164 else 4   # (the 168-byte form has a roll at 0x28: eg_down_cam_02's 0, 03's 0)
    tgt0 = np.array(struct.unpack_from('<3f', g, 0x2C + o))
    eye0 = np.array(struct.unpack_from('<3f', g, 0x44 + o))
    fov0 = struct.unpack_from('<f', g, 0x60 + o)[0]
    d = open(os.path.join(scene.CAM_DIR, name + '.gfbcama'), 'rb').read()
    cam = {'roll': np.array([0.0]), 'tgt': tgt0[None], 'eye': eye0[None], 'fov': np.array([fov0])}
    for i in range(0, len(d) - 16, 4):
        n = struct.unpack_from('<I', d, i)[0]
        if not 2 <= n <= 5000 or i + 4 + 12 * n > len(d):
            continue
        v = np.frombuffer(d, '<f4', 3 * n, i + 4).reshape(-1, 3)
        if not np.all(np.isfinite(v)) or np.abs(v).max() > 1e6:
            continue
        for k, w in (('tgt', tgt0), ('eye', eye0)):
            if len(cam[k]) == 1 and np.all(np.abs(v[0] - w) < 1e-2):
                cam[k] = v.astype(np.float64)
    return cam


def al(n, a=32):
    return (n + a - 1) // a * a


# ------------------------------------------------------------------ pictures
def decode(b, w, h, fmt):
    """GX bytes -> uint8 (h, w, 4) rgba (I8: i,i,i,i; IA8: i,i,i,a)"""
    if fmt == GX_I8:
        i = b.reshape(h // 4, w // 8, 4, 8).transpose(0, 2, 1, 3).reshape(h, w)
        return np.stack([i, i, i, i], -1)
    if fmt == GX_IA8:
        t = b.reshape(h // 4, w // 4, 4, 4, 2).transpose(0, 2, 1, 3, 4).reshape(h, w, 2)
        return np.stack([t[..., 1], t[..., 1], t[..., 1], t[..., 0]], -1)
    t = b.reshape(h // 4, w // 4, 2, 4, 4, 2)
    ar = t[:, :, 0].transpose(0, 2, 1, 3, 4).reshape(h, w, 2)
    gb = t[:, :, 1].transpose(0, 2, 1, 3, 4).reshape(h, w, 2)
    return np.stack([ar[..., 1], gb[..., 0], gb[..., 1], ar[..., 0]], -1)


def encode(img, fmt):
    h, w = img.shape[:2]
    out = bytearray()
    if fmt == GX_I8:
        for ty in range(0, h, 4):
            for tx in range(0, w, 8):
                out += img[ty:ty + 4, tx:tx + 8, 0].tobytes()
    elif fmt == GX_IA8:
        for ty in range(0, h, 4):
            for tx in range(0, w, 4):
                blk = img[ty:ty + 4, tx:tx + 4]
                out += np.stack([blk[..., 3], blk[..., 0]], -1).tobytes()
    elif fmt == GX_I4:
        for ty in range(0, h, 8):
            for tx in range(0, w, 8):
                blk = (img[ty:ty + 8, tx:tx + 8, 0] // 17).astype(np.uint8)
                out += (blk[:, 0::2] << 4 | blk[:, 1::2]).tobytes()
    elif fmt == GX_IA4:
        for ty in range(0, h, 4):
            for tx in range(0, w, 8):
                blk = img[ty:ty + 4, tx:tx + 8]
                out += ((blk[..., 3] // 17) << 4 | (blk[..., 0] // 17)).astype(np.uint8).tobytes()
    else:
        for ty in range(0, h, 4):
            for tx in range(0, w, 4):
                blk = img[ty:ty + 4, tx:tx + 4]
                out += np.stack([blk[..., 3], blk[..., 0]], -1).tobytes()
                out += np.stack([blk[..., 1], blk[..., 2]], -1).tobytes()
    return bytes(out)


def lossless(img, fmt):
    """the smallest GX format that holds these texels EXACTLY (as GX samples them) -> (fmt, note)"""
    r, g, b, a = (img[..., k].astype(np.int32) for k in range(4))
    h, w = img.shape[:2]
    grey = np.array_equal(r, g) and np.array_equal(r, b)
    if not grey:
        return GX_RGBA8, None
    i_is_a = np.array_equal(r, a)
    q = lambda x: not np.any(x % 17)  # noqa: E731  (4-bit values expand as v * 17)
    if i_is_a:
        if q(r) and w % 8 == 0 and h % 8 == 0:
            return GX_I4, 'I4'
        return GX_I8, 'I8'
    if q(r) and q(a) and w % 8 == 0 and h % 4 == 0:
        return GX_IA4, 'IA4'
    return GX_IA8, 'IA8'


def tile_ok(w, h, fmt):
    tw, th = {GX_I4: (8, 8), GX_I8: (8, 4), GX_IA4: (8, 4), GX_IA8: (4, 4), GX_RGBA8: (4, 4)}[fmt]
    return w % tw == 0 and h % th == 0


def half(img, fmt):
    """half size (box filter), or None when it would break the format's tiles or is already small"""
    h, w = img.shape[:2]
    if w < 16 or h < 16:
        return None
    x = img.astype(np.float32)
    x = (x[0::2, 0::2] + x[1::2, 0::2] + x[0::2, 1::2] + x[1::2, 1::2]) / 4
    y = np.clip(np.round(x), 0, 255).astype(np.uint8)
    if fmt in (GX_I4, GX_IA4):   # (4-bit: the halved texels are stored at 8 bits)
        fmt = GX_I8 if fmt == GX_I4 else GX_IA8
    if not tile_ok(w // 2, h // 2, fmt):
        return None
    return y, fmt


# ------------------------------------------------------------------ placements (preview rules: effects/tools/play.py run_key)
def cond_ok_static(cond, key):
    """the script switches the preview never plays (play.py run_key + scene.choose), target size left to the game"""
    if key.startswith('entrance'):
        return cond.get('side', 1) == 1
    if cond.get('side', 1) != 1:
        return False
    for k, v in cond.items():
        if k in ('side', 'target_size', 'land', 'variant'):
            continue
        if k == 'c23':
            if v != 172:
                return False
            continue
        return False
    return True


def track_ok(cond, key):
    if key.startswith(('entrance', 'return')):
        return cond.get('side', 1) == 1
    return cond_ok_static(cond, key)


def resolve_track(s, key):
    """scene.Placement's states, each entry the whole state it leaves (dict(st, ...) as there)"""
    st = {'kind': 5, 'node': 0, 'who': 0, 'point': 0, 'offset': [0.0, 0.0, 0.0], 'poke': 0, 'ref': -1}
    out = []
    for t in s['track']:
        if not track_ok(t['conditions'], key):
            continue
        k = t['kind']
        node = t['node'] or ''
        new = dict(st)
        if k == 'release':
            new['kind'] = 2
        elif k == 'pokemon':
            w = int(t['side_param'] or 0)
            new.update(kind=1, node=NODES.get(node, 1), who=1 if w == 1 else 0, offset=[0.0, 0.0, 0.0], poke=1)
        elif k == 'model':
            new.update(kind=9, node=8, who=1, ref=int(t['ref']) if isinstance(t['ref'], int) else -1,
                       offset=[0.0, 0.0, 0.0], poke=0)
        elif k == 'trainer':
            new.update(kind=3, node=NODES.get(node, 5), offset=[0.0, 0.0, 0.0], poke=0)
        elif k == 'locator':
            new.update(kind=4, node=NODES.get(node, 6), offset=[0.0, 0.0, 0.0], poke=0)
        elif k == 'ground':
            pt = int(node.split()[1]) if node.startswith('point ') else 0
            new.update(kind=5, node=0, who=int(t['side_param'] or 0), point=pt, offset=list(t['offset'] or [0, 0, 0]),
                       poke=0)
        elif k == 'offset':
            new['offset'] = list(t['offset'] or [0, 0, 0])
        elif k == 'camera':
            new.update(kind=8, offset=list(t['offset'] or [0, 0, 0]), poke=0)
        elif k == 'group':
            new.update(kind=6, ref=int(t['ref']) if isinstance(t['ref'], int) else -1, offset=[0.0, 0.0, 0.0])
        glide = 1 if (k == 'ground' and t['to'] > t['from']) else 0
        size = int(t['conditions'].get('target_size', 0) or 0)
        out.append((t['from'], t['to'], new, glide, size))
        if k != 'release':
            st = new
    if not out:
        out.append((s['start'], s['start'], st, 0, 0))
    return out


def build_place(keys_order):
    by_key = {}
    for f in ('placements-1.json', 'placements-3.json', 'placements-4.json'):
        for k, e in json.load(open(os.path.join(EFF, f)))['keys'].items():
            by_key[k] = e
    names = sorted(by_key)
    head = struct.pack('>4sIII', b'DMPL', 2, len(names), 16)
    tab = bytearray()
    body = bytearray()
    base = 16 + 0x30 * len(names)
    stats = {}
    for k in names:
        sets = by_key[k]['sets']
        blob_key = 'entrance' if k == 'entrance-gmax' else k
        set_off = base + len(body)
        sblob = bytearray(0x50 * len(sets))
        extra = bytearray()
        chosen = []
        for i, s in enumerate(sets):
            cond = s['conditions'] or {}
            skip = 0 if cond_ok_static(cond, k) else 1
            if (k == 'return-faint' and s['start'] >= DOWN_HANDOVER) or (k == 'return-switch' and s['start'] >= SWITCH_HANDOVER):
                skip = 1
            if not skip and any(c.startswith('c') for c in cond):
                if any(c2['group'] != s['group'] and c2['pack'] == s['pack'] and
                       (c2['start'], c2['end']) == (s['start'], s['end']) for c2 in chosen):
                    skip = 1
            if not skip:
                chosen.append(s)
            tr = resolve_track(s, k)[:255]
            sc = [x for x in s['scale'] if x['xyz'] is not None and track_ok(x['conditions'], k)][:255]
            t_off = set_off + len(sblob) + len(extra)
            for a, b, st, glide, size in tr:
                o = st['offset']
                extra += struct.pack('>hhBBBBfffhBBB3x', a, b, st['kind'], st['node'], st['who'] & 0xFF, st['point'],
                                     float(o[0]), float(o[1]), float(o[2]), st['ref'], st['poke'], glide, size)
            s_off = set_off + len(sblob) + len(extra)
            for x in sc:
                extra += struct.pack('>hhfffB3x', x['from'], x['to'], *[float(v) for v in x['xyz']],
                                     int(x['conditions'].get('target_size', 0) or 0))
            rot = s.get('rotate_deg') or [0.0, 0.0, 0.0]
            stop = s['stop'] if s['stop'] is not None else -1
            size = int(cond.get('target_size', 0) or 0)
            end = s['end']
            if k == 'return-faint' and 'eg_down_finish_exp01' in s['pack'] and s['start'] >= DOWN_SMOKE_CUT[0]:
                end = min(end, DOWN_SMOKE_CUT[1])
            struct.pack_into('>48shhhBBBBHIIfff', sblob, 0x50 * i, s['pack'].encode()[:47], s['start'], end, stop,
                             size, skip, len(tr), len(sc), s['group'] & 0xFFFF, t_off, s_off, *[float(v) for v in rot])
        body += sblob + extra
        tab += struct.pack('>32sIIII', k.encode()[:31], len(sets), set_off, keys_order.index(blob_key), 0)
        stats[k] = {'sets': len(sets), 'played_by_preview_rules': len(chosen)}
    return head + bytes(tab) + bytes(body), stats


# ------------------------------------------------------------------ cameras
def build_cams():
    out = []
    for n in CAMS:
        c = load_cam(n)
        L = len(c['eye'])
        rows = []
        for k in range(L):
            e = c['eye'][k]
            t = c['tgt'][min(k, len(c['tgt']) - 1)]
            fov = float(np.degrees(c['fov'][min(k, len(c['fov']) - 1)]))
            roll = float(c['roll'][min(k, len(c['roll']) - 1)])
            rows.append(struct.pack('>8f', *[float(x) for x in e], *[float(x) for x in t], fov, roll))
        out.append((n.split('/')[-1], b''.join(rows), L))
    return out


def script_shakes(key, script):
    """the script's c57 camera_shake records that play in this variant: (from, to, x, y, period); fields LIKELY (x and
    y in Sword units in the camera's own axes, the period in frames: '20 10 8', '70 30 3', '0 6 12')"""
    out = []
    for line in open(os.path.join(scene.SEQ, 'scripts', script + '.txt')):
        m = re.match(r'\s*(\d+)-(\d+)\s+g\d+\s+(.*?)\s*c57\s+camera_shake\(L\)\s+(.*)$', line)
        if not m:
            continue
        cond = {}
        for kv in m.group(3).split(','):
            if '=' in kv:
                a, v = kv.strip().split('=')
                try:
                    cond[a] = int(v)
                except ValueError:
                    cond[a] = v
        prm = scene.parse_params(m.group(4))
        if len(prm) < 3 or any(isinstance(x, str) for x in prm[:3]) or not scene.choose(cond, key):
            continue
        out.append((int(m.group(1)), int(m.group(2)), float(prm[0]), float(prm[1]), max(1.0, float(prm[2]))))
    return out


def build_move_cams(names):
    """Sword's Max / G-Max Move shots, from each key's script (c50 camera keys as scene.script_camera reads them; c57
    shakes): per key two tracks, a normal-size target (63) and a giant one (62). Each key is kept in its own Pokemon's
    frame ('who' 0 the user, 1 the target; +z its forward, toward the other; a point id's height on it) so the game
    places it on the real Pokemon at their real places and sizes. Three rows of 8 f32 per frame:
      A eye xyz, A target xyz, fov (degrees), t
      B eye xyz, B target xyz, A who * 64 + point, B who * 64 + point
      shake: camera right, camera up (Sword units), 0 x 6
    the shot = A + t (B - A) in the world (A the key before, B the one ramping in, as scene.script_camera).
    -> [(name, rows, row count, key, kind)]"""
    out = []
    recs = json.load(open(os.path.join(scene.SEQ, 'EFFECTS.json')))['keys']
    for key in names:
        if not key.startswith(('max-', 'gmax-')) or key not in recs:
            continue
        script = recs[key]['script']
        for kind, size in ((2, 63), (3, 62)):
            scene.TARGET_SIZE[0] = size
            scene._script_cams.pop(script, None)
            if scene.script_camera(key, script, 0) is None:
                continue
            keys = scene._script_cams[script]
            shakes = script_shakes(key, script)
            L = max([b for a, b, _ in keys] + [b for a, b, *_ in shakes] + [1]) + 1
            rows = []

            def code(prm):
                return float(int(prm[0]) * 64 + int(prm[1]))
            for f in range(L):
                _, _, fov, _ = scene.script_camera(key, script, f)
                j = max([i for i, (a, b, _) in enumerate(keys) if a <= f] or [-1])
                if j < 0:
                    A = B = keys[0][2]; t = 0.0
                else:
                    a, b, prm = keys[j]
                    if b <= a or f >= b or j == 0:
                        A = B = prm; t = 0.0 if (b <= a or f >= b) else 0.0
                    else:
                        A = keys[j - 1][2]; B = prm; t = (f - a) / (b - a)
                sx = sy = 0.0
                for a, b, ax, ay, per in shakes:
                    if a <= f <= b:
                        fade = min(1.0, (b - f) / max(1.0, (b - a) / 3.0))
                        ph = 2 * np.pi * (f - a) / per
                        sx += ax * np.sin(ph) * fade
                        sy += ay * np.sin(ph * 1.37 + 1.1) * fade
                rows.append(struct.pack('>8f', *[float(x) for x in A[2:8]], float(fov), float(t)))
                rows.append(struct.pack('>8f', *[float(x) for x in B[2:8]], code(A), code(B)))
                rows.append(struct.pack('>8f', float(sx), float(sy), 0, 0, 0, 0, 0, 0))
            out.append(('%s@%d' % (key, size), b''.join(rows), 3 * L, key, kind))
        scene.TARGET_SIZE[0] = 63
    return out


# ------------------------------------------------------------------ keys
def read_key(path):
    d = open(path, 'rb').read()
    (mg, ver, nsets, sets_off, nrec, rec_off, ntex, tex_off, nmesh, mesh_off, rsz, flags, total,
     data_off) = struct.unpack_from('>4sIIIIIIIIIIIII', d, 0)
    assert mg == b'MPTC' and ver == 2
    return d, dict(nsets=nsets, sets_off=sets_off, nrec=nrec, rec_off=rec_off, ntex=ntex, tex_off=tex_off,
                   nmesh=nmesh, mesh_off=mesh_off, rsz=rsz, flags=flags)


def main(out):
    files = sorted(f[:-4] for f in os.listdir(os.path.join(EFF, 'keys')) if f.endswith('.bin'))
    pics = []          # global pictures: dict
    pic_ix = {}        # digest -> index
    keys = []
    report = {'keys': {}, 'pictures': {}}
    for name in files:
        d, h = read_key(os.path.join(EFF, 'keys', name + '.bin'))
        tlist = []
        before = 0
        for i in range(h['ntex']):
            w, hh, fmt, _, _, _, off, n, tid = struct.unpack_from('>HHBBBBIII', d, h['tex_off'] + 0x20 * i)
            raw = d[off:off + n]
            before += n
            dig = hashlib.sha1(struct.pack('>HHB', w, hh, fmt) + raw).hexdigest()
            if dig not in pic_ix:
                img = decode(np.frombuffer(raw, np.uint8), w, hh, fmt)
                f2, note = lossless(img, fmt)
                if f2 == fmt or not tile_ok(w, hh, f2) or (fmt == GX_I8 and f2 == GX_IA8):
                    f2, note = fmt, None
                full = encode(img, f2) if f2 != fmt else raw
                if f2 != fmt:   # (checked: the new bytes decode to the same texels GX would sample)
                    assert len(full) < len(raw)
                hv = half(img, f2)
                pic_ix[dig] = len(pics)
                pics.append(dict(w=w, h=hh, fmt=f2, src_fmt=fmt, full=full, src_size=n, id=tid,
                                 half=(encode(hv[0], hv[1]), hv[0].shape[1], hv[0].shape[0], hv[1]) if hv else None,
                                 note=note))
            tlist.append(pic_ix[dig])
        keys.append(dict(name=name, d=d, h=h, tlist=tlist, before=before))
    # blobs (pictures out, global numbers in)
    for k in keys:
        d, h = k['d'], k['h']
        head = bytearray(d[:0x40])
        sets = d[h['sets_off']:h['sets_off'] + 0x40 * h['nsets']]
        recs = d[h['rec_off']:h['rec_off'] + h['rsz'] * h['nrec']]
        o_sets = 0x40
        o_recs = al(o_sets + len(sets))
        o_tex = al(o_recs + len(recs))
        o_mesh = al(o_tex + 0x20 * h['ntex'])
        o_data = al(o_mesh + 0x20 * h['nmesh'])
        tex = bytearray()
        for i in range(h['ntex']):
            ent = bytearray(d[h['tex_off'] + 0x20 * i:h['tex_off'] + 0x20 * (i + 1)])
            p = pics[k['tlist'][i]]
            struct.pack_into('>HHB', ent, 0, p['w'], p['h'], p['fmt'])
            struct.pack_into('>II', ent, 8, 0, len(p['full']))
            struct.pack_into('>I', ent, 0x14, k['tlist'][i])
            tex += ent
        meshes = bytearray()
        mdata = bytearray()
        for i in range(h['nmesh']):
            n, ni, o_v, o_c, o_i, has_col, mid = struct.unpack_from('>IIIIIII', d, h['mesh_off'] + 0x20 * i)
            parts = []
            for off, size in ((o_v, n * 40), (o_c, n * 4), (o_i, ni * 2)):
                parts.append(o_data + len(mdata))
                mdata += d[off:off + size]
                mdata += b'\0' * (al(len(mdata)) - len(mdata))
            meshes += struct.pack('>IIIIIII4x', n, ni, parts[0], parts[1], parts[2], has_col, mid)
        size = o_data + len(mdata)
        struct.pack_into('>IIIIIIIIIII', head, 0x0C, o_sets, h['nrec'], o_recs, h['ntex'], o_tex, h['nmesh'], o_mesh,
                         h['rsz'], h['flags'], size, o_data)
        struct.pack_into('>I', head, 0x08, h['nsets'])
        blob = bytearray(size)
        blob[:0x40] = head
        blob[o_sets:o_sets + len(sets)] = sets
        blob[o_recs:o_recs + len(recs)] = recs
        blob[o_tex:o_tex + len(tex)] = tex
        blob[o_mesh:o_mesh + len(meshes)] = meshes
        blob[o_data:o_data + len(mdata)] = mdata
        k['blob'] = bytes(blob)
        k['full'] = sum(al(len(pics[t]['full'])) for t in k['tlist'])
        k['half'] = sum(al(len(pics[t]['half'][0]) if pics[t]['half'] else len(pics[t]['full'])) for t in k['tlist'])
    order = [k['name'] for k in keys]
    place, place_stats = build_place(order)
    cams = build_cams()
    mcams = build_move_cams(order)
    for n, rows, L, key, kind in mcams:
        cams.append((n, rows, L))
    move_sched = {}
    for i, (n, rows, L, key, kind) in enumerate(mcams):
        move_sched.setdefault(key, []).append((0, len(CAMS) + i, kind, 0))
    # layout
    nk, nt, nc = len(keys), len(pics), len(cams)
    off = 0x40
    key_off = off; off += 0x40 * nk
    tex_off = off; off += 0x20 * nt
    cam_off = off; off += 0x20 * nc
    off = al(off)
    chunks = []

    def put(b):
        nonlocal off
        at = off
        chunks.append((at, b))
        off = al(off + len(b))
        return at

    place_at = put(place)
    cam_data = [put(c[1]) for c in cams]
    for k in keys:
        k['blob_at'] = put(k['blob'])
        k['list_at'] = put(struct.pack('>%dH' % len(k['tlist']), *k['tlist']))
        sched = ENTRANCE_CAMS if k['name'] == 'entrance' else DOWN_SCHED if k['name'] == 'return-faint' else SWITCH_SCHED if k['name'] == 'return-switch' else move_sched.get(k['name'], [])
        k['cam_at'] = put(b''.join(struct.pack('>hBBhh', a, c, fr, c0, 0) for a, c, fr, c0 in sched)) if sched else 0
        k['ncam'] = len(sched)
    for p in pics:
        p['full_at'] = put(p['full'])
        p['half_at'] = put(p['half'][0]) if p['half'] else 0
    total = off
    buf = bytearray(total)
    struct.pack_into('>4sIIIIIIIIII', buf, 0, b'DMXK', 1, nk, key_off, nt, tex_off, place_at, len(place), nc, cam_off,
                     total)
    for i, k in enumerate(keys):
        struct.pack_into('>32sIIIIIIII', buf, key_off + 0x40 * i, k['name'].encode()[:31], k['blob_at'], len(k['blob']),
                         k['list_at'], len(k['tlist']), k['full'], k['half'], k['cam_at'], k['ncam'])
    for i, p in enumerate(pics):
        hb = p['half']
        struct.pack_into('>HHB3xIIHHIII', buf, tex_off + 0x20 * i, p['w'], p['h'], p['fmt'], p['full_at'],
                         len(p['full']), hb[1] if hb else p['w'], hb[2] if hb else p['h'],
                         p['half_at'] if hb else p['full_at'], len(hb[0]) if hb else len(p['full']), p['id'])
        if hb and hb[3] != p['fmt']:   # (a 4-bit picture's half is 8-bit: its format in the spare byte)
            buf[tex_off + 0x20 * i + 5] = hb[3]
    for i, c in enumerate(cams):
        struct.pack_into('>24sII', buf, cam_off + 0x20 * i, c[0].encode()[:23], c[2], cam_data[i])
    for at, b in chunks:
        buf[at:at + len(b)] = b
    open(out + '.tmp', 'wb').write(buf)
    os.replace(out + '.tmp', out)
    # report: bytes per key before (EFFECTS' key file's pictures) and after (this file's, borrowed at play time)
    for k in keys:
        report['keys'][k['name']] = {'pictures': len(k['tlist']), 'picture_bytes_before': k['before'],
                                     'picture_bytes_after': k['full'], 'half_size_bytes': k['half'],
                                     'records_meshes_bytes': len(k['blob'])}
    notes = {}
    for p in pics:
        if p['note']:
            notes[p['note']] = notes.get(p['note'], 0) + 1
    report['pictures'] = {'stored_once': nt, 'bytes_full': sum(len(p['full']) for p in pics),
                          'bytes_source_formats': sum(p['src_size'] for p in pics),
                          'bytes_half': sum(len(p['half'][0]) for p in pics if p['half']),
                          'lossless_format_changes': notes,
                          'key_files_total_bytes': sum(len(k['d']) for k in keys)}
    report['file_bytes'] = total
    report['placements'] = place_stats
    json.dump(report, open(out + '.json.tmp', 'w'), indent=1)
    os.replace(out + '.json.tmp', out + '.json')
    print('%s: %d bytes, %d keys, %d pictures (%d bytes, %d half), %d cameras' % (
        out, total, nk, nt, report['pictures']['bytes_full'], report['pictures']['bytes_half'], nc))
    print('lossless changes:', notes, 'source bytes', report['pictures']['bytes_source_formats'])


if __name__ == '__main__':
    main(sys.argv[1])
