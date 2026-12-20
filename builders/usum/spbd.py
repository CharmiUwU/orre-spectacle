"""Reader for the 3DS NintendoWare eft particle resources ('SPBD', binary version 0x33) that Pokemon Ultra Sun keeps in
GARC /a/0/8/7 (the battle effect archive). One file = one emitter set.

Layout worked out on the 27 files the Mega Evolution / Primal Reversion scripts use, with the field ORDER of the Wii U
eft (binary version 0x28) as aboood40091's PtclConvert documents it; the 3DS build drops some fields, packs the PICA200
render state per emitter in a 'MATC' block, and keeps the textures in PICA tiled formats. Offsets: see SPEC.md.
Little-endian. Every field read here is named; fields not understood are kept raw under 'raw_*'.
"""
import math
import struct
import sys

import gftexture   # noqa: E402  (PICA texture decoder, read only)
from gfmodel import _read_pica_commands   # noqa: E402

# eft texture format enum (as Switch-Toolbox's PTCL reader lists it) -> gftexture's PICA format constant
EFT_TEX = {18: gftexture.FMT_ETC1A4, 19: gftexture.FMT_ETC1, 20: gftexture.FMT_HILO8, 21: gftexture.FMT_L4,
           22: gftexture.FMT_A4, 23: gftexture.FMT_L8, 24: gftexture.FMT_A8, 25: gftexture.FMT_LA4,
           26: gftexture.FMT_LA8, 27: gftexture.FMT_RGBA5551, 28: gftexture.FMT_RGBA4, 29: gftexture.FMT_RGBA8,
           30: gftexture.FMT_RGB8, 31: gftexture.FMT_RGB565}
EFT_TEX_NAME = {18: 'ETC1A4', 19: 'ETC1', 20: 'HILO8', 21: 'L4', 22: 'A4', 23: 'L8', 24: 'A8', 25: 'LA4', 26: 'LA8',
                27: 'RGB5A1', 28: 'RGBA4', 29: 'RGBA8', 30: 'RGB8', 31: 'RGB565'}
BAM = 2 * math.pi / 4294967296.0
STAGE_REGS = (0xC0, 0xC8, 0xD0, 0xD8, 0xF0, 0xF8)


def _f(d, o, n=1):
    v = struct.unpack_from('<%df' % n, d, o)
    return v[0] if n == 1 else list(v)


def _i(d, o, n=1):
    v = struct.unpack_from('<%di' % n, d, o)
    return v[0] if n == 1 else list(v)


def _u(d, o, n=1):
    v = struct.unpack_from('<%dI' % n, d, o)
    return v[0] if n == 1 else list(v)


def _wbytes(d, o, n):
    """n bytes stored in 32-bit words whose byte order the 3DS build reversed (u8 fields of the big-endian layout)."""
    out = bytearray()
    for w in range(o, o + n, 4):
        out += d[w:w + 4][::-1]
    return bytes(out[:n])


def cstr(d, o):
    return d[o:d.index(b'\0', o)].decode('latin1')


def read_texres(d, o, texblock):
    w, h = struct.unpack_from('<2H', d, o)
    if not w or not h:
        return None
    fmt = _u(d, o + 0x6C)
    size = _u(d, o + 0x70)
    pos = _u(d, o + 0x74)
    raw = d[texblock + pos: texblock + pos + size]
    return dict(width=w, height=h, format=fmt, format_name=EFT_TEX_NAME.get(fmt, str(fmt)), size=size, pos=pos,
                wrap_raw=_u(d, o + 0x10), raw=raw, key=(texblock + pos, w, h, fmt))


def decode_texture(t):
    """RGBA bytes, rows top to bottom (PICA textures are stored bottom-up; gftexture returns them top-down)."""
    return gftexture.decode_pica_texture(t['raw'], t['width'], t['height'], EFT_TEX[t['format']])


def read_texdata(d, o):
    """TextureEmitterData (0x78 bytes): pattern animation and UV animation of one texture slot."""
    b = d[o:o + 8]
    freq, use = struct.unpack_from('<2h', d, o + 8)
    return dict(pat_anim=b[0], pat_rand=b[1], pat_clamp=b[2], div_x=b[3], div_y=b[4], pat_num=b[5],
                raw_flags=b[6:8].hex(), pat_freq=freq, pat_use=use, pat_table=list(d[o + 0xC:o + 0x2C]),
                addressing=_u(d, o + 0x2C), uv_scale_tex=_f(d, o + 0x30, 2), uv_anim=_u(d, o + 0x38),
                uv_scroll=_f(d, o + 0x3C, 2), uv_scroll_init=_f(d, o + 0x44, 2), uv_scroll_init_rand=_f(d, o + 0x4C, 2),
                uv_scale=_f(d, o + 0x54, 2), uv_scale_init=_f(d, o + 0x5C, 2), uv_scale_init_rand=_f(d, o + 0x64, 2),
                uv_rot=_f(d, o + 0x6C), uv_rot_init=_f(d, o + 0x70), uv_rot_init_rand=_f(d, o + 0x74))


def read_matc(d, o):
    if d[o:o + 4] != b'MATC':
        raise ValueError('no MATC at %x' % o)
    regs = {}
    for reg, val, _mask in _read_pica_commands(d, o + 12, (0x194 - 12) // 4):
        regs[reg] = val
    return regs


def read_keya(d, o, size):
    """Emitter key-frame animations: list of dict(target, interp, loop, keys=[(frame, value)])."""
    if not size:
        return []
    assert d[o:o + 4] == b'KEYA', d[o:o + 4]
    n = _u(d, o + 4)
    p = o + 8
    out = []
    for _ in range(n):
        num, interp, target, loop, nxt = _u(d, p, 5)
        keys = [tuple(_f(d, p + 0x14 + 8 * k, 2)) for k in range(num)]
        out.append(dict(target=target, interp=interp, loop=loop, keys=keys))
        p += nxt
    return out


def read_emitter(d, o, hdr):
    e = dict(offset=o)
    e['type'], e['flag'], e['seed'] = _u(d, o, 3)
    e['user_f'] = _f(d, o + 0x14, 8)
    e['callback'] = _i(d, o + 0x34)
    e['name'] = cstr(d, hdr['names'] + _u(d, o + 0x38))
    e['tex'] = [read_texres(d, o + 0x40, hdr['texblock']), read_texres(d, o + 0xBC, hdr['texblock'])]
    anim_pos, anim_size = _u(d, o + 0x13C, 2)
    e['keya'] = read_keya(d, hdr['keya'] + anim_pos, anim_size) if anim_size else []
    e['prim_index'] = _i(d, o + 0x14C)
    e['raw_154'] = _u(d, o + 0x154)
    e['matc_pos'] = _u(d, o + 0x158)
    e['raw_15c_188'] = d[o + 0x15C:o + 0x18C].hex()
    e['shader_bits'] = d[o + 0x188:o + 0x18C].hex()
    e['vtx_mode'] = _u(d, o + 0x164)
    e['rot_type'], e['follow_type'], e['colour_combiner'], e['alpha_combiner'] = _u(d, o + 0x18C, 4)
    e['draw_path'], e['display_side'] = _u(d, o + 0x19C, 2)
    e['dynamics_random'] = _f(d, o + 0x1A4)
    e['mtx_srt'] = _f(d, o + 0x1A8, 12)
    e['mtx_rt'] = _f(d, o + 0x1D8, 12)
    e['scale'] = _f(d, o + 0x208, 3)
    e['rot'] = _f(d, o + 0x214, 3)
    e['trans'] = _f(d, o + 0x220, 3)
    e['rot_rand'] = _f(d, o + 0x22C, 3)
    e['trans_rand'] = _f(d, o + 0x238, 3)
    e['blend'] = _u(d, o + 0x244)          # 0 normal 1 add 2 sub (matches MATC)
    e['raw_248'] = _u(d, o + 0x248)
    e['zbuf'] = _u(d, o + 0x24C)
    e['volume'] = _u(d, o + 0x250)
    e['radius'] = _f(d, o + 0x254, 3)
    e['sweep_start'] = _i(d, o + 0x260) * BAM
    sp = _u(d, o + 0x264)
    e['sweep_len'] = 2 * math.pi if sp == 0xFFFFFFFF else sp * BAM
    e['raw_268'] = _u(d, o + 0x268)
    e['caliber'] = _f(d, o + 0x26C)
    e['latitude'] = _f(d, o + 0x270)
    e['latitude_dir'] = _f(d, o + 0x274, 3)
    e['line_center'] = _f(d, o + 0x280)
    e['form_scale'] = _f(d, o + 0x284, 3)
    e['em_colour0'] = _f(d, o + 0x290, 4)
    e['em_colour1'] = _f(d, o + 0x2A0, 4)
    e['em_alpha'] = _f(d, o + 0x2B0)
    e['dist_unit'], e['dist_max'], e['dist_min'], e['dist_margin'] = _f(d, o + 0x2B4, 4)
    e['emit_rate'] = _f(d, o + 0x2C4)
    e['emit_start'], e['emit_end'], e['interval'], e['interval_rand'] = _i(d, o + 0x2C8, 4)
    e['figure_vel'], e['dir_vel'], e['vel_rand'] = _f(d, o + 0x2D8, 3)
    e['dir'] = _f(d, o + 0x2E4, 3)
    e['dir_angle'] = _f(d, o + 0x2F0)
    e['spread'] = _f(d, o + 0x2F4, 3)
    e['air_resist'] = _f(d, o + 0x300)
    e['gravity'] = _f(d, o + 0x304, 3)
    e['xz_diffusion'] = _f(d, o + 0x310)
    e['pos_rand'] = _f(d, o + 0x314)
    e['raw_318'] = _u(d, o + 0x318)
    e['life'], e['life_rand'] = _i(d, o + 0x31C, 2)
    e['mesh'] = _u(d, o + 0x324)
    e['billboard'] = _u(d, o + 0x328)
    e['rot_basis'] = _f(d, o + 0x32C, 2)
    e['to_camera'] = _f(d, o + 0x334)
    e['texdata'] = [read_texdata(d, o + 0x338), read_texdata(d, o + 0x3B0)]
    e['colour_type'] = _u(d, o + 0x428, 2)
    e['colour'] = [[_f(d, o + 0x430 + 0x30 * k + 0x10 * j, 4) for j in range(3)] for k in range(2)]
    e['colour_section'] = [[_i(d, o + 0x490 + 8 * j + 4 * k) for j in range(3)] for k in range(2)]
    e['colour_repeat'] = _i(d, o + 0x4A8, 2)
    e['colour_repeat_rand'] = _i(d, o + 0x4B0, 2)
    e['colour_scale'] = _f(d, o + 0x4B8)
    a0, d21, d32 = _f(d, o + 0x4BC, 3)
    e['alpha_key'] = [a0, a0 + d21, a0 + d21 + d32]
    e['alpha_section'] = _i(d, o + 0x4C8, 2)
    e['tex1_colour_blend'], e['tex1_alpha_blend'] = _u(d, o + 0x4D0, 2)    # GUESS of which two of the four
    e['scale_section'] = _i(d, o + 0x4D8, 2)
    e['scale_rand'] = _f(d, o + 0x4E0)
    e['base_scale'] = _f(d, o + 0x4E4, 2)
    s0 = _f(d, o + 0x4EC, 2)
    s21 = _f(d, o + 0x4F4, 2)
    s32 = _f(d, o + 0x4FC, 2)
    s1 = [s0[0] + s21[0], s0[1] + s21[1]]
    e['scale_key'] = [s0, s1, [s1[0] + s32[0], s1[1] + s32[1]]]
    e['raw_504'] = _u(d, o + 0x504)
    e['rot_init'] = _f(d, o + 0x508, 3)
    e['rot_init_rand'] = _f(d, o + 0x514, 3)
    e['rot_vel'] = _f(d, o + 0x520, 3)
    e['rot_vel_rand'] = _f(d, o + 0x52C, 3)
    e['rot_decay'] = _f(d, o + 0x538)
    e['alpha_add_in_fade'] = _f(d, o + 0x53C)
    e['raw_540'] = _u(d, o + 0x540)
    e['raw_544'] = _u(d, o + 0x544)
    e['size'] = 0x548
    if e['type'] == 1:
        e['child_flag'] = _u(d, o + 0x548)
        e['field_flag'], e['fluct_flag'] = struct.unpack_from('<2H', d, o + 0x54C)
        e['raw_550_554'] = d[o + 0x550:o + 0x558].hex()
        fluct_off, end = _u(d, o + 0x558, 2)
        e['size'] = end
        p = o + 0x560
        ff = e['field_flag']
        if ff & 1:      # random: interval, velocity add
            e['field_random'] = dict(blank=_i(d, p), vel=_f(d, p + 4, 3)); p += 0x10
        if ff & 2:
            e['field_magnet'] = d[p:p + 0x14].hex(); p += 0x14    # not used by these effects
        if ff & 4:      # spin: angle per frame (BAM), axis, outward speed
            e['field_spin'] = dict(rot=_i(d, p) * BAM, axis=_i(d, p + 4), outer=_f(d, p + 8)); p += 0xC
        if ff & 8:
            e['field_collision'] = d[p:p + 0xC].hex(); p += 0xC   # not used
        if ff & 0x10:   # convergence: (type), target position, ratio
            e['field_convergence'] = dict(type=_i(d, p), pos=_f(d, p + 4, 3), ratio=_f(d, p + 0x10)); p += 0x14
        if ff & 0x20:
            e['field_posadd'] = _f(d, p, 3); p += 0xC
        if fluct_off and e['fluct_flag'] & 1:
            q = o + fluct_off
            e['fluct'] = dict(scale=_f(d, q), freq=_f(d, q + 4), phase_rand=_u(d, q + 8),
                              alpha=bool(e['fluct_flag'] & 2), size=bool(e['fluct_flag'] & 4))
        e['field_end'] = p - o
    e['matc'] = read_matc(d, hdr['matc'] + e['matc_pos'])
    return e


def read_spbd(d):
    if d[:4] != b'SPBD':
        raise ValueError('not SPBD')
    ver, nsets, _pad, names, texblock, texsize, shd, shdsize, keya, keyasize, prim, primsize, _tt, _u1, emsize, matc, \
        matcsize = struct.unpack_from('<17I', d, 4)
    hdr = dict(version=ver, names=names, texblock=texblock, keya=keya, matc=matc)
    sets = []
    for s in range(nsets):
        _ud, _date, npos, _ptr, n, tbl, _x = struct.unpack_from('<7I', d, 0x48 + 0x1C * s)
        ems = [read_emitter(d, _u(d, tbl + 8 * i), hdr) for i in range(n)]
        sets.append(dict(name=cstr(d, names + npos), emitters=ems))
    return dict(header=hdr, sets=sets)


if __name__ == '__main__':
    import json
    d = open(sys.argv[1], 'rb').read()
    r = read_spbd(d)
    for s in r['sets']:
        print('SET', s['name'])
        for e in s['emitters']:
            e = dict(e)
            e['tex'] = [None if t is None else {k: v for k, v in t.items() if k not in ('raw', 'key')} for t in e['tex']]
            e['matc'] = {'%x' % k: '%08x' % v for k, v in e['matc'].items() if k in (0x101, 0x104) or 0xC0 <= k <= 0xFD}
            print(json.dumps(e, default=str)[:6000])
