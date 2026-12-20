"""One emitter of Sword's VFXB -> the flat record that MPTC v2 stores (tools/bake.py writes it, tools/play.py plays
it). Every value is copied from the VFXB field named beside it; the only conversions are listed in SPEC.md
section 3 (enum renumbering, missing-texture handling, emitter animation parsing, field blocks).

SCHEMA is the single source of the binary layout: (name, kind, count). kinds: f = f32, i = s32, b = u8, h = s16.
Records are big-endian, fixed size, in this order; offsets are printed by `rec.py --layout` into SPEC.md.
"""
import struct
import sys

NONE64 = 2 ** 64 - 1

SCHEMA = [
    # identity
    ('name', 's', 32),
    ('parent', 'h', 1),            # index (in the set) of the parent emitter, -1 = top level
    ('first_child', 'h', 1),       # index of the first child emitter, -1 none
    ('child_count', 'h', 1),
    ('mesh', 'h', 1),              # mesh table index, -1 = quad
    ('tex', 'h', 3),               # texture table index per slot, -1 = slot unused
    ('pad0', 'h', 1),
    # bytes (enums, flags)
    ('billboard', 'b', 1),         # 0 camera, 1 camera "complex", 2 Y-axis, 3 polygon XY, 4 polygon XZ,
                                   # 5 velocity-look, 6 velocity-look polygon, 7 Y-axis (parallel)
    ('follow', 'b', 1),            # 0 SRT (particles move with the emitter), 1 none (stay where born), 2 position
    ('volume', 'b', 1),            # 0..15, see SPEC
    ('blend', 'b', 1),             # 0 normal 1 add 2 sub 3 mult 4 screen 5 premultiplied (see out_mode)
    ('out_mode', 'b', 1),          # for blend 5: 0 rgb*a with a (normal), 1 rgb*a with a=0 (add), 2 -rgb (sub)
    ('depth_test', 'b', 1),
    ('depth_write', 'b', 1),
    ('cull', 'b', 1),              # display_side raw: 0 both, 1 front, 2 back (GUESS names)
    ('color_proc', 'b', 1),        # 0 C0 | 1 T*C0 | 2 T*(C0-C1)+C1 | 3 T*C0+C1
    ('alpha_proc', 'b', 1),        # 0 T*A0 | 1 T*A0*A1 | 2 sat(2(T+A0-1)) | 3 sat((T-A0)*A1) | 4 sat(4(T-A0))*A1
    ('tex_cblend', 'b', 2),        # tex1, tex2 colour blend into the running value: 0 mul 1 add 2 sub
    ('tex_ablend', 'b', 2),        # same for alpha
    ('tex_cin', 'b', 3),           # colour input per slot: 0 rgb 1 one 2 rrr 3 aaa 4 1-aaa
    ('tex_ain', 'b', 3),           # alpha input per slot: 0 a 1 r 2 one 3 1-a
    ('prim_cblend', 'b', 1), ('prim_ablend', 'b', 1), ('prim_cin', 'b', 1), ('prim_ain', 'b', 1),
    ('shader_type', 'b', 1),       # 0 normal, 1 refraction, 2 distortion (tex0 rg offsets tex1/tex2 uv)
    ('color_type', 'b', 2),        # colour 0/1: 0 constant, 2 key curve over life, 3 random key at birth
    ('alpha_type', 'b', 2),        # alpha 0/1: 0 constant, 2 key curve over life
    ('n_color_keys', 'b', 2), ('n_alpha_keys', 'b', 2), ('n_scale_keys', 'b', 1), ('n_param_keys', 'b', 1),
    ('curve_loop', 'b', 5),        # colour0 alpha0 colour1 alpha1 scale: 1 = repeats every curve_period frames
    ('curve_loop_rand', 'b', 5),
    ('one_time', 'b', 1),          # 1 emits only during [start, start+duration)
    ('infinite_life', 'b', 1),
    ('rot_axes', 'b', 3),          # rotate about x / y / z
    ('rot_rev_rand', 'b', 3),      # random sign of the rotation speed per axis
    ('rot_type', 'b', 1),
    ('arc_type', 'b', 1), ('sweep_start_random', 'b', 1), ('latitude_dir', 'b', 1), ('prim_emit', 'b', 1),
    ('world_gravity', 'b', 1), ('fade_emit', 'b', 1), ('fade_alpha', 'b', 1), ('fade_in_alpha', 'b', 1),
    ('fade_in_scale', 'b', 1), ('add_scale_y', 'b', 1), ('draw_path', 'b', 1), ('sort', 'b', 1),
    ('fluc', 'b', 4),              # on alpha, on scale x, on scale y, wave type (8 sine 16 saw 32 rect GUESS)
    ('inherit', 'b', 8),           # child: velocity, scale, rotate, colour scale, colour0, colour1, alpha0, alpha1
    ('wrap', 'b', 6),              # per slot u, v: 0 mirror 1 repeat 2 clamp 3 mirror-once
    ('square_rgb', 'b', 3),        # sampler squares rgb (texture stored with gamma 2)
    ('pat_type', 'b', 3),          # 0 none 1 fit life 2 clamp 3 loop 4 random
    ('uv_repeat', 'b', 3),         # 0 1x1, 1 2x1, 2 1x2, 3 2x2
    ('inv_rand', 'b', 6),          # per slot: random flip u, v
    ('uv_channel', 'b', 3), ('sphere_map', 'b', 3), ('pat_loop_rand', 'b', 3),
    ('custom', 'b', 1),            # Sword custom shader index (0/1); 1 = soft fresnel edge factors (see SPEC)
    ('stripe', 'b', 1),            # 0 none, 2 EP02, 3 EP03 (ribbon through the particle's history)
    ('fresnel_on', 'b', 1),        # colour.fresnel (0 off, 1/2 on): alpha *= smoothstep on |N.V| (SPEC 3.6)
    ('near_on', 'b', 1), ('far_on', 'b', 1),   # camera-distance fades
    ('soft_on', 'b', 1),           # soft particle (depth fade against the scene; the GX player cannot: ignore)
    ('tex_gamma', 'b', 3),         # baked file only: 1 = colour input of this slot goes through x*(2-x)
    ('pad1', 'b', 3),
    # ints
    ('emit_start', 'i', 1), ('emit_duration', 'i', 1), ('emit_step', 'i', 1),   # step = interval + 1 frames
    ('life', 'i', 1), ('life_rand_pct', 'i', 1),
    ('fade_time', 'i', 1), ('fade_in_time', 'i', 1),
    ('div_circle', 'i', 2), ('div_line', 'i', 2),
    ('curve_period', 'i', 5),
    ('tex_pat_num', 'i', 3), ('tex_pat_period', 'i', 3), ('tex_pat_rand', 'i', 3),
    ('tex_pat_table', 'b', 96),    # 3 x 32 cell numbers
    # floats
    ('rate', 'f', 1), ('pos_rand', 'f', 1),
    ('em_trans', 'f', 3), ('em_trans_rand', 'f', 3), ('em_rot', 'f', 3), ('em_rot_rand', 'f', 3),
    ('em_scale', 'f', 3), ('em_color0', 'f', 4), ('em_color1', 'f', 4),
    ('radius', 'f', 3), ('form_scale', 'f', 3), ('sweep_start', 'f', 1), ('sweep_long', 'f', 1),
    ('sweep_lat', 'f', 1), ('caliber', 'f', 1), ('surface_rand', 'f', 1), ('line_center', 'f', 1),
    ('line_length', 'f', 1),
    ('vel_all', 'f', 1), ('vel_dir_scale', 'f', 1), ('vel_dir', 'f', 3), ('vel_dir_angle', 'f', 1),
    ('vel_xz', 'f', 1), ('vel_diffusion', 'f', 3), ('vel_rand_pct', 'f', 1), ('vel_inherit', 'f', 1),
    ('momentum_rand', 'f', 1),
    ('gravity', 'f', 3), ('air_res', 'f', 1),
    ('size', 'f', 3), ('size_rand_pct', 'f', 3), ('add_vel_to_scale', 'f', 1), ('pivot', 'f', 2),
    ('rot_init', 'f', 3), ('rot_init_rand', 'f', 3), ('rot_add', 'f', 3), ('rot_add_rand', 'f', 3),
    ('rot_regist', 'f', 1),
    ('color', 'f', 8),             # constant colour 0 rgba, colour 1 rgba (linear light)
    ('color_scale', 'f', 1), ('alpha_threshold', 'f', 1), ('offset', 'f', 1),
    ('fresnel', 'f', 2), ('soft_edge', 'f', 2), ('near_alpha', 'f', 2), ('far_alpha', 'f', 2),
    ('soft_dist', 'f', 1),
    ('fluc_amp', 'f', 2), ('fluc_cycle', 'f', 2), ('fluc_phase_rand', 'f', 2), ('fluc_phase', 'f', 2),
    ('inherit_rate', 'f', 2),      # velocity, scale
    ('curves', 'f', 6 * 8 * 4),    # colour0, alpha0, colour1, alpha1, scale, param: 8 keys of (x, y, z, t)
    ('uv', 'f', 3 * 20),           # per slot: scroll[2] scroll_add[2] scroll_rand[2] scale[2] scale_add[2]
                                   # scale_rand[2] rot rot_add rot_rand 0, div[2], 0 0
    ('distortion', 'f', 2),        # shader_type 2 strength (u, v) GUESS: CSDP/cbuffer not decoded, 0.1 used
    # fields
    ('f_rand', 'f', 4),            # FRND: vel x y z, interval frames (as float)  (law: GUESS)
    ('f_spin', 'f', 3),            # FSPN: radians/frame, axis (0 x 1 y 2 z), outward speed
    ('f_conv', 'f', 4),            # FCOV: position x y z, ratio per frame
    # emitter animations (EA*): 8 tracks of target, loop, key count, loop frames, then 8 keys (x, y, z, t)
    ('anim', 'f', 8 * 36),
    # stripe
    ('stripe_par', 'f', 8),        # history length, ... (raw EP02/EP03 floats 5..12; meaning see SPEC)
]

KIND = {'f': 'f', 'i': 'i', 'b': 'B', 'h': 'h', 's': 's'}


def layout():
    out, off = [], 0
    for n, k, c in SCHEMA:
        sz = {'f': 4, 'i': 4, 'b': 1, 'h': 2, 's': 1}[k] * c
        al = {'f': 4, 'i': 4, 'b': 1, 'h': 2, 's': 1}[k]
        off = (off + al - 1) // al * al
        out.append((n, k, c, off))
        off += sz
    size = (off + 31) // 32 * 32
    return out, size


LAYOUT, REC_SIZE = layout()

ANIM_TARGETS = ['EAES', 'EAER', 'EAET', 'EATR', 'EASL', 'EASS', 'EAC0', 'EAC1', 'EAA0', 'EAPL', 'EAOV', 'EADV',
                'EAGV']


def pack(r):
    b = bytearray(REC_SIZE)
    for n, k, c, off in LAYOUT:
        v = r.get(n)
        if k == 's':
            s = (v or '').encode('latin1')[:c - 1]
            b[off:off + len(s)] = s
            continue
        if v is None:
            v = [0] * c
        if not isinstance(v, (list, tuple)):
            v = [v]
        v = list(v)
        assert len(v) == c, (n, len(v), c)
        if k in 'ihb':
            v = [int(x) for x in v]
        struct.pack_into('>%d%s' % (c, KIND[k]), b, off, *v)
    return bytes(b)


def unpack(b):
    r = {}
    for n, k, c, off in LAYOUT:
        if k == 's':
            r[n] = b[off:off + c].split(b'\0')[0].decode('latin1')
            continue
        v = struct.unpack_from('>%d%s' % (c, KIND[k]), b, off)
        r[n] = v[0] if c == 1 else list(v)
    return r


def fit_curve(keys):
    """Best 8 original keyframes by total squared XYZ interpolation error.

    Keep both endpoints, avoid changing source times, and break ties by
    maximum local error. Dynamic programming also covers longer tracks.
    """
    n = len(keys)
    if n <= 8:
        return keys

    def cost(i, j):
        a, b = keys[i], keys[j]
        errors=[]
        for k in range(i + 1, j):
            v=keys[k]
            t=(v[3]-a[3]) / (b[3]-a[3]) if b[3]!=a[3] else 1.0
            errors.append(sum((v[p] - (a[p]+t*(b[p]-a[p])))**2 for p in range(3)))
        return sum(errors), max(errors, default=0.0)

    paths = {0:(0.0, 0.0, [0])}
    for steps in range(1, 8):
        options = {}
        for j in range(steps, n-7+steps):
            for i, (total, peak, prev) in paths.items():
                if i >= j:
                    continue
                e, m = cost(i,j)
                choice = (total+e, max(peak,m), prev+[j])
                if j not in options or choice < options[j]:
                    options[j] = choice
        paths = options
    return [keys[i] for i in paths[n-1][2]]


def _anim(attrs):
    """EA* attribute blocks -> 8 tracks of 36 floats: target id (-1 = unused), loop, nkeys, loop frames, then 8
    keys (x, y, z, t in emitter frames)."""
    out = []
    for i, mg in enumerate(ANIM_TARGETS):
        for blk in attrs.get(mg, []):
            flags, nk, loop = struct.unpack_from('<III', blk, 0)
            enable, looping = flags & 0xFF, (flags >> 8) & 0xFF
            assert 12 + 16 * nk <= len(blk), (mg, nk, len(blk))
            keys = [struct.unpack_from('<4f', blk, 12 + 16 * k) for k in range(nk)]
            if not enable:
                continue
            keys = fit_curve(keys)
            tr = [float(i), float(looping), float(len(keys)), float(loop)]
            for k in range(8):
                tr += list(keys[k]) if k < len(keys) else [0.0, 0.0, 0.0, 0.0]
            out.append(tr)
    assert len(out) <= 8, len(out)
    flat = []
    for tr in out:
        flat += tr
    while len(flat) < 8 * 36:
        flat += [-1.0] + [0.0] * 35
    return flat


def build(e, parent_idx, mesh_idx, tex_idx, children=(-1, 0)):
    st, inf, em, sh, pd, cb, vel = e['static'], e['info'], e['emission'], e['shape'], e['particle'], \
        e['combiner'], e['velocity']
    pc, sc, fl, rs = e['color'], e['scale'], e['fluc'], e['render']
    r = {'name': e['name'], 'parent': parent_idx, 'first_child': children[0], 'child_count': children[1],
         'mesh': mesh_idx, 'tex': tex_idx}
    r['billboard'] = pd['billboard']
    r['follow'] = inf['follow_type']
    r['volume'] = sh['volume_type']
    r['blend'] = rs['blend_type'] if rs['blend_enable'] else 0
    sw = e['shader']['custom_switch']
    r['out_mode'] = {4: 1, 8: 2}.get(sw, 0)
    r['depth_test'], r['depth_write'], r['cull'] = rs['depth_test'], rs['depth_mask'], rs['display_side']
    r['color_proc'], r['alpha_proc'] = cb['color_process'], cb['alpha_process']
    r['tex_cblend'] = [cb['tex1_color_blend'], cb['tex2_color_blend']]
    r['tex_ablend'] = [cb['tex1_alpha_blend'], cb['tex2_alpha_blend']]
    r['tex_cin'] = [cb['tex_color0_input'], cb['tex_color1_input'], cb['tex_color2_input']]
    r['tex_ain'] = [cb['tex_alpha0_input'], cb['tex_alpha1_input'], cb['tex_alpha2_input']]
    r['prim_cblend'], r['prim_ablend'] = cb['prim_color_blend'], cb['prim_alpha_blend']
    r['prim_cin'], r['prim_ain'] = cb['prim_color_input'], cb['prim_alpha_input']
    r['shader_type'] = cb['shader_type']
    r['color_type'] = [pc['color0_type'], pc['color1_type']]
    r['alpha_type'] = [pc['alpha0_type'], pc['alpha1_type']]
    r['n_color_keys'] = [st['num_color0_keys'], st['num_color1_keys']]
    r['n_alpha_keys'] = [st['num_alpha0_keys'], st['num_alpha1_keys']]
    r['n_scale_keys'], r['n_param_keys'] = st['num_scale_keys'], st['num_param_keys']
    r['curve_loop'], r['curve_loop_rand'] = pd['loop'], pd['loop_random']
    r['curve_period'] = pd['loop_rate_frames']
    r['one_time'], r['infinite_life'] = em['one_time'], pd['infinite_life']
    r['rot_axes'] = [pd['is_rotate_x'], pd['is_rotate_y'], pd['is_rotate_z']]
    r['rot_rev_rand'] = [pd['rot_rev_rand_x'], pd['rot_rev_rand_y'], pd['rot_rev_rand_z']]
    r['rot_type'] = pd['rot_type']
    r['arc_type'], r['sweep_start_random'] = sh['arc_type'], sh['sweep_start_random']
    r['latitude_dir'], r['prim_emit'] = sh['latitude_dir'], sh['prim_emit_type']
    r['world_gravity'] = em['world_gravity']
    r['fade_emit'], r['fade_alpha'] = inf['is_fade_emit'], inf['is_fade_alpha_fade']
    r['fade_in_alpha'], r['fade_in_scale'] = inf['is_alpha_fade_in'], inf['is_scale_fade_in']
    r['add_scale_y'], r['draw_path'], r['sort'] = sc['add_scale_y'], inf['draw_path'], inf['sort_type']
    r['fluc'] = [fl['alpha'], fl['scale'], fl['scale_y'], fl['wave_type']]
    ih = e['inherit']
    r['inherit'] = [ih['velocity'], ih['scale'], ih['rotate'], ih['color_scale'], ih['color0'], ih['color1'],
                    ih['alpha0'], ih['alpha1']]
    r['inherit_rate'] = [ih['velocity_rate'], ih['scale_rate']]
    sm, ta = e['samplers'], e['tex_anim']
    r['wrap'] = [x for s in sm for x in (s['wrap_u'], s['wrap_v'])]
    r['square_rgb'] = [s['square_rgb'] for s in sm]
    r['pat_type'] = [a['pattern_type'] for a in ta]
    r['uv_repeat'] = [a['repeat'] for a in ta]
    r['inv_rand'] = [x for a in ta for x in (a['inv_rand_u'], a['inv_rand_v'])]
    r['uv_channel'] = [a['uv_channel'] for a in ta]
    r['sphere_map'] = [s['sphere_map'] for s in sm]
    r['pat_loop_rand'] = [a['pat_loop_random'] for a in ta]
    r['custom'] = e['shader']['custom_index'] if e['shader']['custom_index'] >= 0 else 0
    r['fresnel_on'], r['near_on'], r['far_on'], r['soft_on'] = pc['fresnel'], pc['near_alpha'], pc['far_alpha'], \
        pc['soft']
    r['near_alpha'], r['far_alpha'], r['soft_dist'] = st['near_dist_alpha'], st['far_dist_alpha'], \
        st['soft_particle_dist']
    r['stripe'] = 2 if 'EP02' in e['attrs'] else 3 if 'EP03' in e['attrs'] else 0
    r['emit_start'], r['emit_duration'], r['emit_step'] = em['start'], em['duration'], em['interval'] + 1
    r['life'], r['life_rand_pct'] = pd['life'], pd['life_random']
    r['fade_time'], r['fade_in_time'] = inf['alpha_fade_time'], inf['fade_in_time']
    r['div_circle'] = [sh['num_divide_circle'], sh['num_divide_circle_rand']]
    r['div_line'] = [sh['num_divide_line'], sh['num_divide_line_rand']]
    tp = st['tex_pat']
    r['tex_pat_num'] = [int(p['num']) for p in tp]
    r['tex_pat_period'] = [max(1, int(p['freq'])) for p in tp]
    r['tex_pat_rand'] = [int(p['num_rand']) for p in tp]
    r['tex_pat_table'] = [min(255, max(0, x)) for p in tp for x in p['table']]
    r['rate'], r['pos_rand'] = em['rate'], em['position_random']
    r['em_trans'], r['em_trans_rand'] = inf['trans'], inf['trans_rand']
    r['em_rot'], r['em_rot_rand'], r['em_scale'] = inf['rotate'], inf['rotate_rand'], inf['scale']
    r['em_color0'], r['em_color1'] = inf['color0'], inf['color1']
    r['radius'], r['form_scale'] = sh['radius'], sh['form_scale']
    r['sweep_start'], r['sweep_long'], r['sweep_lat'] = sh['sweep_start'], sh['sweep_longitude'], sh['sweep_latitude']
    r['caliber'], r['surface_rand'] = sh['caliber'], sh['surface_pos_rand']
    r['line_center'], r['line_length'] = sh['line_center'], sh['line_length']
    r['vel_all'], r['vel_dir_scale'], r['vel_dir'] = vel['all_direction'], vel['dir_scale'], vel['dir']
    r['vel_dir_angle'], r['vel_xz'], r['vel_diffusion'] = vel['dir_angle'], vel['xz_diffusion'], vel['diffusion']
    r['vel_rand_pct'], r['vel_inherit'] = vel['vel_random'], vel['em_vel_inherit']
    r['momentum_rand'] = pd['momentum_random']
    g = em['gravity_dir']
    r['gravity'] = [g[0] * em['gravity_scale'], g[1] * em['gravity_scale'], g[2] * em['gravity_scale']]
    r['air_res'] = st['air_res']
    r['size'], r['size_rand_pct'] = sc['scale'], sc['scale_rand']
    r['add_vel_to_scale'], r['pivot'] = st['add_vel_to_scale'], st['center']
    r['rot_init'], r['rot_init_rand'] = st['rotate_init'], st['rotate_init_rand']
    r['rot_add'], r['rot_add_rand'], r['rot_regist'] = st['rotate_add'], st['rotate_add_rand'], st['rotate_regist']
    r['color'] = list(pc['color0']) + [pc['alpha0']] + list(pc['color1']) + [pc['alpha1']]
    r['color_scale'], r['alpha_threshold'], r['offset'] = st['color_scale'], rs['alpha_threshold'], st['offset']
    r['fresnel'], r['soft_edge'] = st['fresnel_alpha'], st['soft_edge']
    r['fluc_amp'], r['fluc_cycle'] = st['amplitude'], st['cycle']
    r['fluc_phase_rand'], r['fluc_phase'] = st['phase_rnd'], st['phase_init']
    cv = []
    for k in ('color0', 'alpha0', 'color1', 'alpha1', 'scale_anim', 'param_anim'):
        for key in st[k]:
            cv += list(key)
    r['curves'] = cv
    uv = []
    for ts in st['tex_scroll']:
        uv += list(ts['scroll']) + list(ts['scroll_add']) + list(ts['scroll_rand']) + list(ts['scale']) + \
            list(ts['scale_add']) + list(ts['scale_rand']) + [ts['rot'], ts['rot_add'], ts['rot_rand'], 0.0] + \
            list(ts['uv_div']) + [0.0, 0.0]
    r['uv'] = uv
    r['distortion'] = [0.1, 0.1]
    a = e['attrs']
    fr = [0.0] * 4
    if 'FRND' in a:
        b = a['FRND'][0]
        x, y, z = struct.unpack_from('<3f', b, 4)
        fr = [x, y, z, float(struct.unpack_from('<I', b, 16)[0])]
    r['f_rand'] = fr
    fs = [0.0] * 3
    if 'FSPN' in a:
        b = a['FSPN'][0]
        fs = [struct.unpack_from('<f', b, 0)[0], float(struct.unpack_from('<I', b, 4)[0]),
              struct.unpack_from('<f', b, 8)[0]]
    r['f_spin'] = fs
    fc = [0.0] * 4
    if 'FCOV' in a:
        fc = list(struct.unpack_from('<4f', a['FCOV'][0], 0))
        fc = [fc[0], fc[1], fc[2], struct.unpack_from('<f', a['FCOV'][0], 16)[0]]
    r['f_conv'] = fc
    r['anim'] = _anim(a)
    sp = [0.0] * 8
    for k in ('EP02', 'EP03'):
        if k in a:
            b = a[k][0]
            fl_ = struct.unpack_from('<%df' % (len(b) // 4), b)
            sp = (list(fl_[5:13]) + [0.0] * 8)[:8]
    r['stripe_par'] = sp
    return r
