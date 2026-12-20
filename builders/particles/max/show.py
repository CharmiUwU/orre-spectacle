"""Print a Sword .bseq battle script as text.

  python3 -I -B show.py NAME [NAME ...] [--out DIR]
One line per record: start-end frame (60 per second), group, conditions, command (cNNN + my name for it), params
(strings as text, 4-byte words as int or float). Command names are mine (no names exist in the files): see
SCRIPTS.md section 4 for the evidence and how sure each is (V verified, L likely, G guess, ? unknown).
"""
import os, re, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bseq import Bseq

NAMES = {
    0: 'span?', 2: 'poke_offset(L)', 5: 'poke_reset?', 7: 'poke_scale_set?', 8: 'poke_scale(L)', 9: 'poke_rotate?',
    14: 'poke_visible(L)', 15: 'shadow?', 16: 'shadow2?', 18: 'poke_?18', 19: 'poke_motion(L)', 20: 'poke_land_param(L)',
    23: '?23', 24: 'poke_motion_speed?', 28: 'poke_color(L)', 38: 'poke_?38', 39: 'poke_?39', 40: 'poke_?40',
    41: 'poke_offset2?', 47: 'camera_?47', 48: 'camera_?48', 50: 'camera_key(L)', 52: 'camera_ease?',
    53: 'end?', 57: 'camera_shake(L)', 58: 'camera_?58', 59: 'camera_anim(V)', 60: 'camera_anim2(V)',
    61: 'camera_anim_node(V)', 64: 'camera_release?', 95: 'effect(V)', 96: 'effect_stop(L)', 98: 'effect_offset?',
    99: 'effect_place?', 101: 'effect_follow_node(L)', 102: 'effect_node(L)', 104: 'effect_scale(L)',
    105: 'effect_rotate(L)', 106: 'effect_?106', 108: 'effect_?108', 109: 'effect_?109', 110: 'effect_attach_poke(L)',
    113: 'effect_attach_trainer(L)', 115: 'effect_offset2?', 120: 'model_load(V)', 121: 'model_?121',
    122: 'model_?122', 124: 'model_pos(L)', 128: 'model_scale?', 129: 'model_rot(L)', 139: 'model_node(L)',
    144: 'material_color(V)', 145: 'material_float(V)', 146: 'material_flag(V)', 148: 'anim_config(V)',
    151: 'motion(V)', 157: 'SOUND_EVENT(V)', 161: 'sound_rtpc(L)', 162: 'sound_bank(V)', 166: 'sound_slot(L)',
    168: 'SOUND_SLOT_EVENT(L)', 170: 'voice_named(L)', 176: 'sound_slot_pos?', 177: 'sound_slot_attach?',
    179: 'cry2?', 180: 'CRY(L)', 194: 'stadium_monitor(V)', 196: 'fade_?196', 197: 'screen_fade(L)',
    225: 'rumble_play?', 226: 'rumble_load?', 228: 'trainer_pos(L)', 229: 'trainer_?229', 231: 'trainer_?231',
    233: 'trainer_rot(L)', 234: 'trainer_visible?', 236: 'trainer_?236', 238: 'trainer_motion(V)',
    239: 'trainer_material(V)', 282: 'camera_lock?', 288: 'length?', 332: 'bg_?332', 333: 'bg_color?',
    334: 'bg_?334', 335: 'bg_?335', 336: 'bg_?336', 337: 'bg_?337', 340: 'bg_begin?', 341: 'bg_end?',
    347: 'grade_on?', 348: 'color_grade(L)', 349: 'grade_?349', 350: 'grade_?350', 368: 'dof_on?', 369: 'dof(L)',
}

COND = {1: 'side', 4: 'target_size', 9: 'land', 25: 'stadium', 27: 'variant', 30: 'trainer'}


def words(p):
    out = []
    for i in range(0, len(p) - 3, 4):
        u = struct.unpack_from('<I', p, i)[0]
        f = struct.unpack_from('<f', p, i)[0]
        if u == 0:
            out.append('0')
        elif 0x00800000 <= (u & 0x7fffffff) < 0x7f800000 and 1e-5 < abs(f) < 1e7 and not (u < 0x01000000):
            out.append('%.6g' % f)
        elif u > 0x7fffffff:
            out.append(str(u - (1 << 32)))
        else:
            out.append(str(u))
    return out


def fmt(p):
    """strings as "text" (from a 4-aligned start to the next 4-aligned offset after their NUL), other 4-byte words
    as numbers; runs of 4 or more zero words written 0*N"""
    toks, i = [], 0
    while i + 4 <= len(p):
        m = re.match(rb'[\x20-\x7e]{3,}\x00', p[i:])
        if m:
            s = m.group(0)[:-1].decode()
            toks.append('"%s"' % s)
            i += len(s) + 1
            i += (-i) % 4
            continue
        toks.append(words(p[i:i + 4])[0])
        i += 4
    out, k = [], 0
    while k < len(toks):
        if toks[k] == '0':
            j = k
            while j < len(toks) and toks[j] == '0':
                j += 1
            out.append('0*%d' % (j - k) if j - k >= 4 else ' '.join(['0'] * (j - k)))
            k = j
        else:
            out.append(toks[k])
            k += 1
    return ' '.join(out)


def show(b, out):
    out.write('# %s  frames %d (%.2f s at 60 fps)  records %d\n' % (b.name, b.frames, b.frames / 60, len(b.records)))
    for r in b.records:
        c = ['%s=%d' % (COND.get(k, 'c%d' % k), v) for k, v in enumerate(r.opts) if v]
        out.write('%5d-%-5d g%-3d %-28s c%-3d %-24s %s\n' % (r.start, r.end, r.group, ','.join(c), r.idx,
                                                         NAMES.get(r.idx, ''), fmt(r.params)))


