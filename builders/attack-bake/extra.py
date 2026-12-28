"""What an emitter says beyond its record of fixed size: a list of named blocks of 32-bit numbers behind every key's meshes.

    section    u32 for every record: where its list stands, counted from the start of the file (0: it has none)
    list       { four letters, u32 count, count numbers } ..., then a zero

The blocks of the source's particle fields and stripes go in whole. EMIT holds the single values without a place in the record,
SHPE the corners of the mesh that particles are born on."""
import struct

HELD = ('EAES', 'EAER', 'EAET', 'EATR', 'EASL', 'EASS', 'EAC0', 'EAC1', 'EAA0', 'EAPL', 'EAOV', 'EADV', 'EAGV')
KEYS = 8                                # the record has room for so many key frames of such a track
SIGNED = 0xA33E2072                     # the only picture whose numbers have a sign: how far the view behind it is pushed


def bits(v):
    return struct.unpack('>I', struct.pack('>f', v))[0]


def whole(v):
    """a number that the reader takes for a float although the source holds an integer"""
    return struct.unpack('<i', struct.pack('<f', v))[0]


def emit(e, unit):
    """the 45 numbers of EMIT; unit: a length of the source in cm"""
    em, inf, vel, sh, ih, pd, sc, st, fl = (e[k] for k in ('emission', 'info', 'velocity', 'shape', 'inherit', 'particle', 'scale',
                                                           'static', 'fluc'))
    down = em['gravity_dir'] if list(em['gravity_dir']) != list(st['gravity_dir']) else st['gravity_dir']
    pictures = sum((1 << s if x['mip_limit'] else 0) | (8 << s if x['density_fixed_u'] else 0) | (64 << s if x['density_fixed_v'] else 0) |
                   (512 << s if x['texture_id'] == SIGNED else 0) for s, x in enumerate(e['samplers']))
    words = [
        em['emit_dist'], bits(em['dist_unit']), bits(em['dist_min']), bits(em['dist_max']), bits(em['dist_marg']),        # 0
        em['dist_particles_max'], inf['is_scale_fade'], inf['update_matrix_by_emit'], em['world_oriented_velocity'],      # 5
        bits(vel['em_vel_inherit']), inf['calc_type'], inf['random_seed_type'], inf['random_seed'], inf['sort_type'],     # 9
        sh['tbl_index'], sh['tbl_index64'], bits(sh['surface_pos_rand']),                                                 # 14
        ih['enable_emitter_particle'], ih['pre_draw'], ih['draw_path'], ih['alpha0_each_frame'], ih['alpha1_each_frame'], # 17
        pd['is_triming'], bits(sc['min']), bits(sc['max']),                                                               # 22
        bits(unit * st['scale_limit_dist'][0]), bits(unit * st['scale_limit_dist'][1]),                                   # 25
        bits(float(whole(em['rate_random']))), bits(float(whole(em['interval_random']))),                                 # 27
        em['timing'], sh['latitude_enabled'], sh['gpu_emitter'], em['interval'], fl['phase_rand_x'], fl['phase_rand_y'],  # 29
        bits(em['gravity_scale']), bits(down[0]), bits(down[1]), bits(down[2]),                                           # 35
        bits(unit), *e['programs'], pictures, e['shader']['custom_switch'], e['shader']['custom_flag']]                   # 39
    return [x & 0xFFFFFFFF for x in words]


def corners(e, meshes):
    """SHPE for an emitter whose particles are born on a mesh: count, then place and normal of every corner, as the source has them"""
    sh = e['shape']
    if sh['volume_type'] != 15:
        return []
    m = meshes[sh['primitive_index']]
    n = len(m['pos'])
    normals = m['nrm'] if m.get('nrm') is not None else [(0.0, 0.0, 0.0)] * n
    return [('SHPE', [n] + [bits(float(x)) for a, b in zip(m['pos'], normals) for x in (*a[:3], *b[:3])])]


def blocks(e, meshes, unit):
    """the list of one emitter: [(four letters, numbers)]"""
    out = []
    for tag, parts in e['attrs'].items():
        for b in parts:
            if tag in HELD and struct.unpack_from('<I', b, 4)[0] <= KEYS:
                continue                # the record holds the whole track
            b = bytes(b) + b'\0' * (-len(b) % 4)
            out.append((tag, list(struct.unpack('<%dI' % (len(b) // 4), b))))
    return out + corners(e, meshes) + [('EMIT', emit(e, unit))]


def section(lists, base):
    """the lists of all records, to stand at `base`"""
    body, where = bytearray(), []
    for blocks_ in lists:
        where.append(base + 4 * len(lists) + len(body))
        for tag, words in blocks_:
            body += tag.encode('latin1') + struct.pack('>I%dI' % len(words), len(words), *words)
        body += bytes(4)
    out = struct.pack('>%dI' % len(where), *where) + bytes(body)
    return out + bytes(-len(out) % 32)


def read(d):
    """[{four letters: (where its numbers stand, how many)}] by record; None for a file without the section"""
    at, size = struct.unpack_from('>II', d, 0x38)
    if not at:
        return None
    out = []
    for i in range(struct.unpack_from('>I', d, 0x10)[0]):
        p, found = struct.unpack_from('>I', d, at + 4 * i)[0], {}
        while p and d[p:p + 4] != bytes(4):
            n = struct.unpack_from('>I', d, p + 4)[0]
            if p + 8 + 4 * n > at + size:
                raise ValueError('a list of blocks leaves its section')
            found.setdefault(bytes(d[p:p + 4]).decode('latin1'), (p + 8, n))
            p += 8 + 4 * n
        out.append(found)
    return out


def moved(d, base):
    """the section of the file d for another place in it"""
    at, size = struct.unpack_from('>II', d, 0x38)
    s = bytearray(d[at:at + size])
    for i in range(struct.unpack_from('>I', d, 0x10)[0]):
        p = struct.unpack_from('>I', s, 4 * i)[0]
        if p:
            struct.pack_into('>I', s, 4 * i, p - at + base)
    return bytes(s)
