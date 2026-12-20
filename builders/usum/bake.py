"""Bake the 27 SPBD particle resources of Mega Evolution / Primal Reversion into deliver/particles.bin ('MPTC' v1,
big-endian; layout in SPEC.md section 2). Reads the copies in work/spbd (taken from the owner's image by dump.py).

usage: bake.py [OUT]
"""
import glob
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import spbd   # noqa: E402

RESOURCES = list(range(1535, 1546)) + list(range(1404, 1420))
EMITTER_SIZE = 0x400
VERSION = 1


def gx_rgba8(rgba, w, h):
    """RGBA bytes (rows top-down) -> GX RGBA8: 4x4 tiles, each 32 bytes AR pairs then 32 bytes GB pairs."""
    out = bytearray()
    for ty in range(0, h, 4):
        for tx in range(0, w, 4):
            ar = bytearray()
            gb = bytearray()
            for y in range(ty, ty + 4):
                for x in range(tx, tx + 4):
                    o = (y * w + x) * 4
                    r, g, b, a = rgba[o:o + 4]
                    ar += bytes((a, r))
                    gb += bytes((g, b))
            out += ar + gb
    return bytes(out)


def gx_i8(rgba, w, h):
    """GX I8: 8x4 tiles of intensity (GX samples it as I,I,I,I: alpha = intensity, as the 3DS programs that read
    texture alpha from the red channel want)."""
    out = bytearray()
    for ty in range(0, h, 4):
        for tx in range(0, w, 8):
            for y in range(ty, ty + 4):
                for x in range(tx, tx + 8):
                    out.append(rgba[(y * w + x) * 4])
    return bytes(out)


def gx_ia8(rgba, w, h):
    """GX IA8: 4x4 tiles of (alpha, intensity) pairs."""
    out = bytearray()
    for ty in range(0, h, 4):
        for tx in range(0, w, 4):
            for y in range(ty, ty + 4):
                for x in range(tx, tx + 4):
                    o = (y * w + x) * 4
                    out += bytes((rgba[o + 3], rgba[o]))
    return bytes(out)


def pattern_mode(t):
    if t['pat_freq'] == 0:
        if t['pat_num'] > 1:
            return 3          # random cell
        return 1 if t['pat_anim'] else 0   # fit to life / none
    return 4 if t['pat_clamp'] else 2      # clamp / loop


PICA_WRAP = {0: 0, 1: 0, 2: 1, 3: 2}    # PICA clamp-edge, clamp-border, repeat, mirror -> GX clamp, repeat, mirror


def tex_combine(m):
    """Stage 0 colour combine of the 3DS program: 0 tex0, 1 tex0*tex1, 2 tex0+tex1, 3 tex0-tex1, 4 lerp."""
    src = m.get(0xC0, 0) & 0xFFF
    cmb = m.get(0xC2, 0) & 0xF
    if (src & 0xF0) != 0x40:
        return 0
    return {0: 0, 1: 1, 2: 2, 5: 3, 4: 4}.get(cmb, 1)


def tex_alpha_combine(m):
    """Stage 0 alpha combine: same codes as tex_combine."""
    src = (m.get(0xC0, 0) >> 16) & 0xFFF
    cmb = (m.get(0xC2, 0) >> 16) & 0xF
    if (src & 0xF0) != 0x40:
        return 0
    return {0: 0, 1: 1, 2: 2, 5: 3, 4: 4}.get(cmb, 1)


def alpha_mode(e):
    m = e['matc']
    red = ((m.get(0xC1, 0) >> 12) & 7) == 2       # stage 0 reads texture alpha from the red channel
    return (1 if e['alpha_combiner'] & 1 else 0) | (2 if red else 0)


def colour_source(e):
    """Which colour travels in the vertex (per particle): 0 colour 0, 1 colour 1 (the 3DS program then holds colour 0
    in a constant).  The texel combine of colour 0 / 1 is colour_combiner: 1 tex*C0, 2 tex*C0 + (1-tex)*C1,
    3 tex*C0 + C1."""
    rgb_src = e['matc'].get(0xC8, 0) & 0xFFF
    return 0 if (rgb_src & 0xF) == 0 or (rgb_src & 0xF0) == 0 else 1


def blend_of(e):
    v = e['matc'].get(0x101, 0)
    eq = v & 0xFF
    src, dst = (v >> 16) & 0xF, (v >> 20) & 0xF
    if eq == 2 or eq == 1:
        return 2                  # dst - src*a
    if src == 6 and dst == 1:
        return 1                  # additive
    if src == 6 and dst == 7:
        return 0                  # normal
    if src == 4 or dst == 2:
        return 3                  # multiply
    if dst == 3:
        return 4                  # screen
    return 0


def pack_emitter(e, texidx, keya_off):
    b = bytearray(EMITTER_SIZE)
    def put(fmt, off, *v):
        struct.pack_into('>' + fmt, b, off, *v)
    nm = e['name'].encode('ascii', 'replace')[:31]
    b[0:len(nm)] = nm
    flags = 0
    td = e['texdata']
    if pattern_mode(td[0]):
        flags |= 0x10
    if e['tex'][1] and pattern_mode(td[1]):
        flags |= 0x20
    put('8B', 0x20, e['billboard'], e['rot_type'], e['follow_type'], e['volume'], blend_of(e), e['zbuf'],
        tex_combine(e['matc']), colour_source(e))
    put('2B', 0x28, alpha_mode(e), flags)
    put('2hH', 0x2A, texidx[0], texidx[1], e['colour_combiner'])
    put('4i', 0x30, e['emit_start'], e['emit_end'], e['interval'], e['interval_rand'])
    put('f2if', 0x40, e['emit_rate'], e['life'], e['life_rand'], e['alpha_add_in_fade'])
    put('15f', 0x50, *(e['scale'] + e['rot'] + e['trans'] + e['rot_rand'] + e['trans_rand']))
    put('3f', 0x8C, *e['radius'])
    put('4f', 0x98, e['sweep_start'], e['sweep_len'], e['caliber'], e['latitude'])
    put('6f', 0xA8, *(e['latitude_dir'] + e['form_scale']))
    put('2f', 0xC0, e['figure_vel'], e['dir_vel'])
    put('3f', 0xC8, *e['dir'])
    put('2f', 0xD4, e['dir_angle'], e['vel_rand'])
    put('3f', 0xDC, *e['spread'])
    put('2f', 0xE8, e['xz_diffusion'], e['pos_rand'])
    put('4f', 0xF0, *(e['gravity'] + [e['air_resist']]))
    put('3f', 0x100, e['base_scale'][0], e['base_scale'][1], e['scale_rand'])
    put('6f', 0x10C, *(e['scale_key'][0] + e['scale_key'][1] + e['scale_key'][2]))
    put('2i', 0x124, *[max(0, min(100, s)) for s in e['scale_section']])
    put('3f', 0x12C, *e['alpha_key'])
    put('2i', 0x138, *[max(0, min(100, s)) for s in e['alpha_section']])
    put('4B', 0x140, e['colour_type'][0], e['colour_type'][1], e['colour_repeat_rand'][0] & 0xFF,
        e['colour_repeat_rand'][1] & 0xFF)
    put('24f', 0x144, *[c for k in range(2) for j in range(3) for c in e['colour'][k][j]])
    put('6i', 0x1A4, *[e['colour_section'][k][j] for k in range(2) for j in range(3)])
    put('2i', 0x1BC, *e['colour_repeat'])
    put('f', 0x1C4, e['colour_scale'])
    put('6f', 0x1C8, *(e['em_colour0'][:3] + e['em_colour1'][:3]))
    put('2f', 0x1E0, e['em_alpha'], e['dynamics_random'])
    put('2I', 0x1E8, len(e['keya']), keya_off)
    field = e.get('field_flag', 0) & 0x35
    fl = e.get('fluct')
    if fl:
        field |= 0x100
    put('I', 0x1F0, field)
    # extension
    put('12f', 0x200, *(e['rot_init'] + e['rot_init_rand'] + e['rot_vel'] + e['rot_vel_rand']))
    put('4f', 0x230, e['rot_decay'], e['rot_basis'][0], e['rot_basis'][1], e['to_camera'])
    m = e['matc']
    for t in range(2):
        o = 0x240 + 0x40 * t
        d = td[t]
        wrap = m.get(0x83 if t == 0 else 0x93, 0)
        put('4B', o, max(1, d['div_x']), max(1, d['div_y']), pattern_mode(d), d['pat_use'])
        put('H2B', o + 4, d['pat_freq'], d['addressing'], d['uv_anim'])
        put('2f', o + 8, *d['uv_scale_tex'])
        put('5f', o + 0x10, *(d['uv_scroll'] + d['uv_scale'] + [d['uv_rot']]))
        put('4B', o + 0x24, PICA_WRAP[(wrap >> 12) & 7], PICA_WRAP[(wrap >> 8) & 7], d['pat_rand'],
            1 if (wrap & 6) == 0 else 0)
        b[o + 0x2C:o + 0x3C] = bytes(d['pat_table'][:16])
        q = 0x348 + 0x30 * t
        put('10f', q, *(d['uv_scroll_init'] + d['uv_scroll_init_rand'] + d['uv_scale_init'] + d['uv_scale_init_rand']
                        + [d['uv_rot_init'], d['uv_rot_init_rand']]))
    put('B', 0x3E0, tex_alpha_combine(m))
    put('2I', 0x2C0, m.get(0x101, 0), m.get(0x104, 0))
    regs = []
    for base in spbd.STAGE_REGS:
        regs += [m.get(base + k, 0) for k in range(5)]
    put('30I', 0x2C8, *regs)
    put('2I', 0x340, m.get(0xE0, 0), m.get(0xFD, 0))
    fr = e.get('field_random')
    if fr:
        put('i3f', 0x3A8, fr['blank'], *fr['vel'])
    fs = e.get('field_spin')
    if fs:
        put('fif', 0x3B8, fs['rot'], fs['axis'], fs['outer'])
    fc = e.get('field_convergence')
    if fc:
        put('4f', 0x3C4, *(fc['pos'] + [fc['ratio']]))
    if fl:
        put('2fI', 0x3D4, fl['scale'], fl['freq'], (1 if fl['phase_rand'] else 0) | (2 if fl['alpha'] else 0) |
            (4 if fl['size'] else 0))
    return bytes(b)


def bake(out_path):
    sets = []
    for res in RESOURCES:
        r = spbd.read_spbd(open(os.path.join(HERE, '..', 'work', 'spbd', '%04d.bin' % res), 'rb').read())
        assert len(r['sets']) == 1
        sets.append((res, r['sets'][0]))
    textures = []        # (key, w, h, wrap_s, wrap_t, rgba)
    tex_index = {}
    emitters = []        # (emitter dict, (t0, t1))
    for res, s in sets:
        for e in s['emitters']:
            idx = []
            for k in range(2):
                t = e['tex'][k]
                if not t:
                    idx.append(-1)
                    continue
                key = t['key'][1:] + (bytes(t['raw']),)
                red = bool(alpha_mode(e) & 2)
                if key not in tex_index:
                    tex_index[key] = len(textures)
                    textures.append([t, bytes(spbd.decode_texture(t)), res, e['name'], k, red])
                textures[tex_index[key]][5] &= red
                idx.append(tex_index[key])
            emitters.append((e, idx))
    # layout
    hdr_size = 0x20
    sets_off = hdr_size
    em_off = sets_off + 0x40 * len(sets)
    keya_off = em_off + EMITTER_SIZE * len(emitters)
    keya_blob = bytearray()
    keya_pos = []
    for e, _ in emitters:
        keya_pos.append(keya_off + len(keya_blob) if e['keya'] else 0)
        for k in e['keya']:
            keya_blob += struct.pack('>4I', k['target'], k['interp'], k['loop'], len(k['keys']))
            for fr, v in k['keys']:
                keya_blob += struct.pack('>2f', fr, v)
    tex_off = (keya_off + len(keya_blob) + 31) & ~31
    data_off = (tex_off + 0x10 * len(textures) + 31) & ~31
    out = bytearray()
    out += struct.pack('>4sI6I', b'MPTC', VERSION, len(sets), sets_off, len(emitters), em_off, len(textures),
                       tex_off)
    first = 0
    for res, s in sets:
        n = len(s['emitters'])
        nm = s['name'].encode()[:47]
        out += struct.pack('>I2H2I', res, first, n, 0, 0) + nm + bytes(48 - len(nm))
        first += n
    for i, (e, idx) in enumerate(emitters):
        out += pack_emitter(e, idx, keya_pos[i])
    out += keya_blob
    out += bytes(tex_off - len(out))
    blobs = []
    p = data_off
    for t, rgba, res, ename, k, red in textures:
        w, h = t['width'], t['height']
        grey = all(rgba[i] == rgba[i + 1] == rgba[i + 2] for i in range(0, len(rgba), 4))
        opaque = all(rgba[i] == 255 for i in range(3, len(rgba), 4))
        if grey and opaque and red:
            fmt, blob = 1, gx_i8(rgba, w, h)
        elif grey:
            fmt, blob = 3, gx_ia8(rgba, w, h)
        else:
            fmt, blob = 6, gx_rgba8(rgba, w, h)
        # wrap / filter live in the emitter's texture slot (the same picture may be used with other wraps)
        out += struct.pack('>2HI4BI', w, h, fmt, 0, 0, 0, 0, p)
        blobs.append(blob)
        p += (len(blob) + 31) & ~31
    out += bytes(data_off - len(out))
    for blob in blobs:
        out += blob + bytes(((len(blob) + 31) & ~31) - len(blob))
    tmp = out_path + '.tmp'
    open(tmp, 'wb').write(out)
    os.replace(tmp, out_path)
    return dict(sets=len(sets), emitters=len(emitters), textures=len(textures), bytes=len(out))


if __name__ == '__main__':
    path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, '..', 'deliver', 'particles.bin')
    print(bake(path))
