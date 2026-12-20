"""NintendoWare VFX binary (VFXB, version 0x16 = 22, Sword/Shield) reader.

Section header (0x20 bytes, little-endian, all offsets relative to the section start):
  char magic[4], u32 size, u32 child_off, u32 next_off, u32 attr_off, u32 bin_off, u32 pad, u16 child_count, u16 0
Emitter field order follows KillzXGaming's EffectLibrary (EFT2/EmitterStructs/Emitter.cs, read on the web,
view-only) with its version gates evaluated for 22; every field used is checked against the 372 files
(tools/survey.py). Field names are EffectLibrary's unless marked (mine)."""
import struct

NONE = 0xFFFFFFFF


class Sec:
    __slots__ = ('d', 'off', 'magic', 'size', 'child', 'next', 'attr', 'bin', 'count')

    def __init__(self, d, off):
        self.d, self.off = d, off
        self.magic = d[off:off + 4].decode('latin1')
        (self.size, self.child, self.next, self.attr, self.bin, _pad, self.count, _u) = \
            struct.unpack_from('<IIIIIIHH', d, off + 4)

    def children(self):
        out = []
        if self.child != NONE and self.count:
            s = Sec(self.d, self.off + self.child)
            out.append(s)
            while s.next != NONE and len(out) < self.count:
                s = Sec(self.d, s.off + s.next)
                out.append(s)
        return out

    def attrs(self):
        out = []
        if self.attr != NONE:
            s = Sec(self.d, self.off + self.attr)
            out.append(s)
            while s.next != NONE:
                s = Sec(self.d, s.off + s.next)
                out.append(s)
        return out

    def body(self, end=None):
        a = self.off + self.bin
        if end is None:
            end = self.off + (self.attr if self.attr != NONE else self.size)
        return self.d[a:end]


def top_sections(d):
    assert d[:4] == b'VFXB', 'not VFXB'
    ver, = struct.unpack_from('<H', d, 0x0A)
    first, = struct.unpack_from('<H', d, 0x16)
    out = []
    s = Sec(d, first)
    out.append(s)
    while s.next != NONE:
        s = Sec(d, s.off + s.next)
        out.append(s)
    return ver, out


class R:
    """little-endian cursor"""

    def __init__(self, b, p=0):
        self.b, self.p = b, p

    def u8(self):
        v = self.b[self.p]; self.p += 1; return v

    def u32(self):
        v, = struct.unpack_from('<I', self.b, self.p); self.p += 4; return v

    def s32(self):
        v, = struct.unpack_from('<i', self.b, self.p); self.p += 4; return v

    def u64(self):
        v, = struct.unpack_from('<Q', self.b, self.p); self.p += 8; return v

    def f(self):
        v, = struct.unpack_from('<f', self.b, self.p); self.p += 4; return v

    def fs(self, n):
        v = struct.unpack_from('<%df' % n, self.b, self.p); self.p += 4 * n; return list(v)

    def bs(self, n):
        v = list(self.b[self.p:self.p + n]); self.p += n; return v

    def s(self, n):
        v = self.b[self.p:self.p + n].split(b'\0')[0].decode('latin1'); self.p += n; return v


def keytable(r):
    return [r.fs(4) for _ in range(8)]  # x, y, z, time


def tex_pat(r):
    return {'num': r.f(), 'freq': r.f(), 'num_rand': r.f(), 'pad': r.f(), 'table': [r.s32() for _ in range(32)]}


def tex_scroll(r):
    k = ['scroll_add', 'scroll', 'scroll_rand', 'scale_add', 'scale', 'scale_rand']
    o = {n: r.fs(2) for n in k}
    o['rot_add'], o['rot'], o['rot_rand'], o['rot_type'] = r.fs(4)
    o['uv_scale'] = r.fs(2)
    o['uv_div'] = r.fs(2)
    return o


EMITTER_SIZE = 0xAC0  # v22, checked: every emitter's binary block is exactly this long


def emitter(b):
    """decode one EMTR binary block (v22)"""
    r = R(b)
    e = {}
    e['flag'], e['random_seed'], _, _ = r.u32(), r.u32(), r.u32(), r.u32()
    e['name'] = r.s(64)
    # ---- EmitterStatic (0x700 bytes)
    st = e['static'] = {}
    st['flags'] = [r.u32() for _ in range(4)]
    st['num_color0_keys'], st['num_alpha0_keys'], st['num_color1_keys'], st['num_alpha1_keys'] = \
        r.u32(), r.u32(), r.u32(), r.u32()
    st['num_scale_keys'], st['num_param_keys'], st['unk1'], st['unk2'] = r.u32(), r.u32(), r.u32(), r.u32()
    st['loop_rate'] = r.fs(5)       # color0, alpha0, color1, alpha1, scale
    st['loop_random'] = r.fs(5)
    st['unk3'], st['unk4'] = r.f(), r.f()
    st['gravity_dir'] = r.fs(3)
    st['gravity_scale'] = r.f()
    st['air_res'] = r.f()
    st['val_74'], st['val_78'], st['val_7c'] = r.f(), r.f(), r.f()
    st['center'] = r.fs(2)
    st['offset'], _ = r.f(), r.f()
    st['amplitude'] = r.fs(2)
    st['cycle'] = r.fs(2)
    st['phase_rnd'] = r.fs(2)
    st['phase_init'] = r.fs(2)
    st['coefficient'] = r.fs(2)
    st['val_b8'], st['val_bc'] = r.f(), r.f()
    st['tex_pat'] = [tex_pat(r) for _ in range(3)]
    st['tex_scroll'] = [tex_scroll(r) for _ in range(3)]
    st['color_scale'] = r.f()
    st['val_364'] = r.fs(3)
    st['color0'], st['alpha0'], st['color1'], st['alpha1'] = keytable(r), keytable(r), keytable(r), keytable(r)
    st['soft_edge'] = r.fs(2)
    st['fresnel_alpha'] = r.fs(2)
    st['near_dist_alpha'] = r.fs(2)
    st['far_dist_alpha'] = r.fs(2)
    st['decal'] = r.fs(2)
    st['alpha_threshold'], _ = r.f(), r.f()
    st['add_vel_to_scale'], st['soft_particle_dist'], st['soft_particle_volume'], _ = r.fs(4)
    st['scale_anim'] = keytable(r)
    st['param_anim'] = keytable(r)
    st['rotate_init'] = r.fs(4)[:3]
    st['rotate_init_rand'] = r.fs(4)[:3]
    ra = r.fs(4)
    st['rotate_add'], st['rotate_regist'] = ra[:3], ra[3]
    st['rotate_add_rand'] = r.fs(4)[:3]
    st['scale_limit_dist'] = r.fs(2)
    r.fs(2)
    assert r.p == 0x50 + 0x700, hex(r.p)
    # ---- EmitterInfo
    inf = e['info'] = {}
    (inf['is_particle_draw'], inf['sort_type'], inf['calc_type'], inf['follow_type'], inf['is_fade_emit'],
     inf['is_fade_alpha_fade'], inf['is_scale_fade'], inf['random_seed_type'], inf['update_matrix_by_emit'],
     inf['test_always'], inf['interpolate_emission'], inf['is_alpha_fade_in'], inf['is_scale_fade_in'],
     _, _, _) = r.bs(16)
    inf['random_seed'], inf['draw_path'] = r.u32(), r.u32()
    inf['alpha_fade_time'], inf['fade_in_time'] = r.s32(), r.s32()
    inf['trans'] = r.fs(3); inf['trans_rand'] = r.fs(3)
    inf['rotate'] = r.fs(3); inf['rotate_rand'] = r.fs(3)
    inf['scale'] = r.fs(3)
    inf['color0'] = r.fs(4); inf['color1'] = r.fs(4)
    inf['emission_range'] = r.fs(3)  # near, far, ratio far
    # ---- EmitterInheritance (child emitters)
    inh = e['inherit'] = {}
    (inh['velocity'], inh['scale'], inh['rotate'], inh['color_scale'], inh['color0'], inh['color1'],
     inh['alpha0'], inh['alpha1'], inh['draw_path'], inh['pre_draw'], inh['alpha0_each_frame'],
     inh['alpha1_each_frame'], inh['enable_emitter_particle'], _, _, _) = r.bs(16)
    inh['velocity_rate'], inh['scale_rate'] = r.f(), r.f()
    # ---- Emission
    em = e['emission'] = {}
    em['one_time'], em['world_gravity'], em['emit_dist'], em['world_oriented_velocity'] = r.bs(4)
    em['start'], em['timing'], em['duration'] = r.s32(), r.s32(), r.s32()
    em['rate'], em['rate_random'] = r.f(), r.f()
    em['interval'] = r.s32()
    em['interval_random'], em['position_random'], em['gravity_scale'] = r.f(), r.f(), r.f()
    em['gravity_dir'] = r.fs(3)
    em['dist_unit'], em['dist_min'], em['dist_max'], em['dist_marg'] = r.fs(4)
    em['dist_particles_max'] = r.s32()
    # ---- EmitterShapeInfo
    sh = e['shape'] = {}
    (sh['volume_type'], sh['sweep_start_random'], sh['arc_type'], sh['latitude_enabled'], sh['tbl_index'],
     sh['tbl_index64'], sh['latitude_dir'], sh['gpu_emitter']) = r.bs(8)
    sh['sweep_longitude'], sh['sweep_latitude'], sh['sweep_start'], sh['surface_pos_rand'] = r.fs(4)
    sh['caliber'], sh['line_center'], sh['line_length'] = r.fs(3)
    sh['radius'] = r.fs(3)
    sh['form_scale'] = r.fs(3)
    sh['prim_emit_type'] = r.s32()
    sh['primitive_index'] = r.u64()
    sh['num_divide_circle'], sh['num_divide_circle_rand'], sh['num_divide_line'], sh['num_divide_line_rand'] = \
        r.s32(), r.s32(), r.s32(), r.s32()
    sh['on_another_binary'] = r.bs(4)[0]
    r.u32()
    # ---- EmitterRenderState
    rs = e['render'] = {}
    (rs['blend_enable'], rs['depth_test'], rs['depth_func'], rs['depth_mask'], rs['alpha_test'], rs['alpha_func'],
     rs['blend_type'], rs['display_side']) = r.bs(8)
    rs['alpha_threshold'] = r.f()
    r.u32()
    # ---- ParticleData
    pd = e['particle'] = {}
    (pd['infinite_life'], pd['is_triming'], pd['billboard'], pd['rot_type'], pd['offset_type'], pd['rot_rev_rand_x'],
     pd['rot_rev_rand_y'], pd['rot_rev_rand_z'], pd['is_rotate_x'], pd['is_rotate_y'], pd['is_rotate_z'],
     pd['primitive_scale_type'], pd['texture_common_random'], pd['connect_scale_zoffset'], pd['avoid_z_fighting'],
     pd['val_f']) = r.bs(16)
    pd['life'], pd['life_random'] = r.s32(), r.s32()
    pd['momentum_random'] = r.f()
    pd['primitive_vertex_flags'] = r.u32()
    pd['primitive_id'], pd['primitive_ex_id'] = r.u64(), r.u64()
    lp = r.bs(12)
    pd['loop'] = lp[:5]          # color0, alpha0, color1, alpha1, scale
    pd['loop_random'] = lp[5:10]
    pd['prim_flag'] = lp[10:12]
    pd['loop_rate_frames'] = [r.s32() for _ in range(5)]
    # ---- EmitterCombiner (v < 36)
    cb = e['combiner'] = {}
    (cb['color_process'], cb['alpha_process'], cb['tex1_color_blend'], cb['tex2_color_blend'],
     cb['prim_color_blend'], cb['tex1_alpha_blend'], cb['tex2_alpha_blend'], cb['prim_alpha_blend'],
     cb['tex_color0_input'], cb['tex_color1_input'], cb['tex_color2_input'], cb['tex_alpha0_input'],
     cb['tex_alpha1_input'], cb['tex_alpha2_input'], cb['prim_color_input'], cb['prim_alpha_input'],
     cb['shader_type'], cb['apply_alpha'], cb['distortion_by_camera_dist'], _) = r.bs(20)
    r.u32()
    # ---- ShaderRefInfo
    sr = e['shader'] = {}
    sr['type'], sr['v2'], sr['v3'], sr['v4'] = r.bs(4)
    sr['shader_index'], sr['compute_index'], sr['user1'], sr['user2'], sr['custom_index'] = \
        [r.s32() for _ in range(5)]
    sr['custom_flag'], sr['custom_switch'] = r.u64(), r.u64()
    sr['extra2'], sr['v34'] = r.s32(), r.s32()
    sr['user_define1'], sr['user_define2'] = r.bs(16), r.bs(16)
    e['action_index'] = r.u32()
    # ---- ParticleVelocityInfo
    v = e['velocity'] = {}
    v['all_direction'], v['dir_scale'] = r.f(), r.f()
    v['dir'] = r.fs(3)
    v['dir_angle'], v['xz_diffusion'] = r.f(), r.f()
    v['diffusion'] = r.fs(3)
    v['vel_random'], v['em_vel_inherit'] = r.f(), r.f()
    # ---- ParticleColor
    pc = e['color'] = {}
    (pc['soft'], pc['fresnel'], pc['near_alpha'], pc['far_alpha'], pc['decal'], _, _, _) = r.bs(8)
    pc['color0_type'], pc['color1_type'], pc['alpha0_type'], pc['alpha1_type'] = r.bs(4)
    pc['color0'] = r.fs(3); pc['alpha0'] = r.f()
    pc['color1'] = r.fs(3); pc['alpha1'] = r.f()
    # ---- ParticleScale
    sc = e['scale'] = {}
    sc['scale'] = r.fs(3); sc['scale_rand'] = r.fs(3)
    (sc['by_camera_near'], sc['by_camera_far'], sc['add_scale_y'], sc['link_fovy']) = r.bs(4)
    sc['min'], sc['max'] = r.f(), r.f()
    # ---- ParticleFlucInfo
    fl = e['fluc'] = {}
    (fl['alpha'], fl['scale'], fl['scale_y'], fl['wave_type'], fl['phase_rand_x'], fl['phase_rand_y'], _, _) = r.bs(8)
    r.u32()
    # ---- samplers 0..2
    e['samplers'] = []
    for _ in range(3):
        t = {'texture_id': r.u64()}
        t['wrap_u'], t['wrap_v'], t['filter'], t['sphere_map'] = r.bs(4)
        t['max_lod'], t['lod_bias'] = r.f(), r.f()
        t['mip_limit'], t['density_fixed_u'], t['density_fixed_v'], t['square_rgb'] = r.bs(4)
        t['on_another_binary'] = r.bs(4)[0]
        r.u32()
        e['samplers'].append(t)
    e['tex_anim'] = []
    for _ in range(3):
        a = r.bs(12)
        r.u32()
        e['tex_anim'].append({'pattern_type': a[0], 'scroll': a[1], 'rotate': a[2], 'scale': a[3], 'repeat': a[4],
                              'inv_rand_u': a[5], 'inv_rand_v': a[6], 'pat_loop_random': a[7], 'uv_channel': a[8],
                              'crossfade': a[9]})
    e['reserved'] = r.bs(64)
    assert r.p == EMITTER_SIZE, hex(r.p)
    return e


def gtnt(sec):
    """texture id -> name"""
    b = sec.d
    p = sec.off + sec.bin
    # GTNT reports the payload size, excluding the 0x20-byte header.
    # Its final texture ID was previously skipped on all Sword archives.
    end = min(len(b), p + sec.size)
    out = {}
    while p + 16 <= end:
        tid, nxt, n = struct.unpack_from('<QII', b, p)
        if n == 0 and nxt == 0:
            break
        out[tid] = b[p + 16:p + 16 + n].split(b'\0')[0].decode('latin1')
        if nxt == 0:
            break
        p += nxt
    return out


def load(d):
    """{'version', 'sets': [{'name', 'emitters': [{..., 'children': [...], 'attrs': {magic: bytes}}]}],
        'textures': {id: name}, 'bntx': bytes or None, 'sections': [magic...]}"""
    ver, tops = top_sections(d)
    out = {'version': ver, 'sets': [], 'textures': {}, 'bntx': None, 'sections': [s.magic for s in tops],
           'prim_sections': {}}

    def emtr(s):
        a = s.off + s.bin
        b = d[a:a + EMITTER_SIZE]
        end = s.off + (s.attr if s.attr != NONE else s.size)
        e = emitter(b)
        e['_bin_len'] = end - a
        e['attrs'] = {}
        for at in s.attrs():
            e['attrs'].setdefault(at.magic, []).append(d[at.off + at.bin:at.off + at.size])
        e['children'] = [emtr(c) for c in s.children()]
        return e

    for s in tops:
        if s.magic == 'ESTA':
            for es in s.children():
                bb = es.body()
                st = {'name': bb[16:80].split(b'\0')[0].decode('latin1'), 'raw': bb,
                      'emitters': [emtr(c) for c in es.children()]}
                out['sets'].append(st)
        elif s.magic == 'GRTF':
            for c in s.children():
                if c.magic == 'GTNT':
                    out['textures'].update(gtnt(c))
            out['bntx'] = d[s.off + s.bin:s.off + s.size]
        else:
            out['prim_sections'][s.magic] = s
    return out
