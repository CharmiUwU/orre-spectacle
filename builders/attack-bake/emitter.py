"""One emitter of an effect archive as the record of 0xBE0 bytes that the game reads.

The first edition's record (builders/particles/scarlet/rec.py), and in the bytes it left empty what the source says besides:
flags, how far the picture behind is bent, lengths in cm, and nothing that the source has switched off."""
import importlib.util
from pathlib import Path


def first_edition(path):
    """a module of the first edition's converters under a name of its own"""
    path = Path(__file__).resolve().parents[1] / 'particles' / path
    spec = importlib.util.spec_from_file_location('first_' + path.stem, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


rec = first_edition('scarlet/rec.py')
rec.SCHEMA.append(('tail', 'b', 4))
rec.LAYOUT, rec.REC_SIZE = rec.layout()
SIZE, TRACKS, pack = rec.REC_SIZE, rec.ANIM_TARGETS, rec.pack


def build(e, parent, mesh, pictures, srgb, unit):
    """srgb: which of its three pictures hold sRGB colours; unit: a length of the source in cm"""
    r = rec.build(e, parent, mesh, pictures)
    rs, inf, pd, sh, sc, cb, st, em, ta = (e[k] for k in ('render', 'info', 'particle', 'shader', 'scale', 'combiner', 'static',
                                                          'emission', 'tex_anim'))
    flag = sh['custom_flag'] & 0xFFFF
    r['pad0'] = flag - 0x10000 if flag & 0x8000 else flag
    r['pad1'] = [0x80 | (0 if rs['blend_enable'] else 1) | (2 if rs['alpha_test'] else 0) | sum(4 << s for s in range(3) if srgb[s]) |
                 (0 if inf['is_particle_draw'] else 0x20) | (0x40 if pd['texture_common_random'] else 0),
                 (sh['custom_index'] + 1) & 0xFF, sh['custom_switch'] & 0xFF]
    r['tail'] = [
        pd['offset_type'],
        sum(1 << s for s in range(3) if ta[s]['crossfade']) | (8 if sc['link_fovy'] else 0) | (16 if sc['by_camera_near'] else 0) |
        (32 if sc['by_camera_far'] else 0) | (64 if pd['connect_scale_zoffset'] else 0) | (128 if pd['avoid_z_fighting'] else 0),
        pd['primitive_scale_type'],
        (1 if cb['distortion_by_camera_dist'] else 0) | (2 if cb['apply_alpha'] else 0) | (4 if inf['interpolate_emission'] else 0) |
        (8 if em['world_oriented_velocity'] else 0) | (16 if any(st['scale_limit_dist']) else 0) |
        sum(0x20 << s for s in range(3) if e['samplers'][s]['mip_limit'])]
    for k in ('near_alpha', 'far_alpha'):       # lengths of the world, which the size of the set does not touch
        r[k] = [unit * v for v in r[k]]
    r['soft_dist'] *= unit
    if not pd['connect_scale_zoffset']:         # (else a plain factor)
        r['offset'] *= unit
    r['distortion'] = list(st['coefficient'])
    uv = list(r['uv'])
    for s in range(3):                          # what is switched off still holds old numbers
        o = 20 * s
        if not ta[s]['scroll']:
            uv[o:o + 6] = [0.0] * 6
        if not ta[s]['scale']:
            uv[o + 6:o + 12] = [1.0, 1.0] + [0.0] * 4
        if not ta[s]['rotate']:
            uv[o + 12:o + 15] = [0.0] * 3
    r['uv'] = uv
    for k in range(3):
        if not r['rot_axes'][k]:
            for w in ('rot_init', 'rot_init_rand', 'rot_add', 'rot_add_rand'):
                r[w] = [0.0 if i == k else v for i, v in enumerate(r[w])]
    return r
