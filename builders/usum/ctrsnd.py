"""Readers for the 3DS (NW4C) sound archive pieces used by Pokemon Ultra Sun's sound effects:
CSEQ (sequence) data + disassembly, CBNK (bank) instruments, CWAR/CWAV waves (DSP-ADPCM / PCM8 / PCM16 / IMA).
Written for this job from public format notes (see PROGRESS.md credits)."""
import struct, json, sys
from bcsar import Bcsar

_A = None
_L = None

def archive():
    if _A is None:
        raise ValueError('Sound bank has not been loaded')
    return _A

def lists():
    return _L

def item_id(lst, idx):
    return lists()[str(lst)][idx]

def blocks(fd):
    nb = struct.unpack_from('<H', fd, 0x10)[0]
    out = {}
    for i in range(nb):
        bid, _, off, size = struct.unpack_from('<HHII', fd, 0x14 + 12 * i)
        out[bid] = (off, size)
    return out

# ---------------- CSEQ ----------------
class Seq:
    def __init__(self, fd):
        assert fd[:4] == b'CSEQ'
        b = blocks(fd)
        off, size = b[0x5000]
        self.data = fd[off + 8: off + size]
        self.labels = {}
        if 0x5001 in b:
            lo, ls = b[0x5001]
            base = lo + 8
            n = struct.unpack_from('<I', fd, base)[0]
            for i in range(n):
                t, _, o = struct.unpack_from('<HHi', fd, base + 4 + 8 * i)
                e = base + o
                t2, _, doff, nl = struct.unpack_from('<HHiI', fd, e)
                self.labels[fd[e + 12:e + 12 + nl].decode('ascii', 'replace')] = doff

def vlq(d, p):
    v = 0
    while True:
        b = d[p]; p += 1; v = (v << 7) | (b & 0x7f)
        if not b & 0x80: return v, p

NAMES = {0x80: 'wait', 0x81: 'prg', 0x88: 'opentrack', 0x89: 'jump', 0x8a: 'call',
         0xb0: 'timebase', 0xb1: 'env_hold', 0xb2: 'monophonic', 0xb3: 'velocity_range', 0xb4: 'biquad_type',
         0xb5: 'biquad_value', 0xb6: 'bank_select', 0xbd: 'mod_phase', 0xbe: 'mod_curve', 0xbf: 'front_bypass',
         0xc0: 'pan', 0xc1: 'volume', 0xc2: 'main_volume', 0xc3: 'transpose', 0xc4: 'pitch_bend',
         0xc5: 'bend_range', 0xc6: 'prio', 0xc7: 'notewait', 0xc8: 'tie', 0xc9: 'porta', 0xca: 'mod_depth',
         0xcb: 'mod_speed', 0xcc: 'mod_type', 0xcd: 'mod_range', 0xce: 'porta_sw', 0xcf: 'porta_time',
         0xd0: 'attack', 0xd1: 'decay', 0xd2: 'sustain', 0xd3: 'release', 0xd4: 'loop_start',
         0xd5: 'volume2', 0xd6: 'printvar', 0xd7: 'span', 0xd8: 'lpf_cutoff', 0xd9: 'fxsend_a', 0xda: 'fxsend_b',
         0xdb: 'mainsend', 0xdc: 'init_pan', 0xdd: 'mute', 0xde: 'fxsend_c', 0xdf: 'damper',
         0xe0: 'mod_delay', 0xe1: 'tempo', 0xe3: 'sweep_pitch', 0xe4: 'mod_period',
         0xfc: 'loop_end', 0xfd: 'ret', 0xfe: 'alloctrack', 0xff: 'fin'}
EXNAMES = {0x80: 'setvar', 0x81: 'addvar', 0x82: 'subvar', 0x83: 'mulvar', 0x84: 'divvar', 0x85: 'shiftvar',
           0x86: 'randvar', 0x87: 'andvar', 0x88: 'orvar', 0x89: 'xorvar', 0x8a: 'notvar', 0x8b: 'modvar',
           0x90: 'cmp_eq', 0x91: 'cmp_ge', 0x92: 'cmp_gt', 0x93: 'cmp_le', 0x94: 'cmp_lt', 0x95: 'cmp_ne',
           0xe0: 'userproc'}

def decode(d, p):
    """One command at p -> (dict, next p). Prefixes: a0 random(s16 min,max), a1 variable(u8),
    a2 if, a3 time(+s16 ticks), a4 time-random(+s16,s16), a5 time-variable(+u8)."""
    start = p
    c = d[p]; p += 1
    pre = []
    while c in (0xa0, 0xa1, 0xa2, 0xa3, 0xa4, 0xa5):
        pre.append(c); c = d[p]; p += 1
    argmode = 'a0' if 0xa0 in pre else ('a1' if 0xa1 in pre else None)
    cmd = dict(at=start, op=c, pre=pre)
    def readarg(kind):
        nonlocal p
        if argmode == 'a0':
            lo, hi = struct.unpack_from('>hh', d, p); p += 4; return ('rnd', lo, hi)
        if argmode == 'a1':
            v = d[p]; p += 1; return ('var', v)
        if kind == 'u8': v = d[p]; p += 1; return v
        if kind == 's8': v = struct.unpack_from('b', d, p)[0]; p += 1; return v
        if kind == 's16': v = struct.unpack_from('>h', d, p)[0]; p += 2; return v
        if kind == 'vlq':
            v, p = vlq(d, p); return v
    if c < 0x80:
        cmd['name'] = 'note'; cmd['key'] = c; cmd['vel'] = d[p]; p += 1
        cmd['len'] = readarg('vlq')
    elif c in (0x80, 0x81):
        cmd['name'] = NAMES[c]; cmd['arg'] = readarg('vlq')
    elif c == 0x88:
        cmd['name'] = 'opentrack'; cmd['track'] = d[p]; cmd['target'] = int.from_bytes(d[p + 1:p + 4], 'big'); p += 4
    elif c in (0x89, 0x8a):
        cmd['name'] = NAMES[c]; cmd['target'] = int.from_bytes(d[p:p + 3], 'big'); p += 3
    elif 0xb0 <= c <= 0xdf:
        cmd['name'] = NAMES.get(c, 'op%02x' % c)
        cmd['arg'] = readarg('s8' if c in (0xc3, 0xc4) else 'u8')
    elif 0xe0 <= c <= 0xef:
        cmd['name'] = NAMES.get(c, 'op%02x' % c); cmd['arg'] = readarg('s16')
    elif c == 0xfe:
        cmd['name'] = 'alloctrack'; cmd['arg'] = struct.unpack_from('>H', d, p)[0]; p += 2
    elif c == 0xf0:
        e = d[p]; p += 1
        cmd['name'] = EXNAMES.get(e, 'ex%02x' % e)
        if e & 0xf0 in (0x80, 0x90):
            cmd['var'] = d[p]; p += 1; cmd['arg'] = readarg('s16')
        elif e & 0xf0 == 0xe0:
            cmd['arg'] = readarg('s16')
        else:
            raise ValueError('unknown ext %02x at %x' % (e, start))
    elif c in (0xfc, 0xfd, 0xff) or 0x90 <= c <= 0x9f:
        cmd['name'] = NAMES.get(c, 'op%02x' % c)
    else:
        raise ValueError('unknown op %02x at %x' % (c, start))
    if 0xa3 in pre:
        cmd['time'] = struct.unpack_from('>h', d, p)[0]; p += 2
    if 0xa4 in pre:
        cmd['time'] = ('rnd',) + struct.unpack_from('>hh', d, p); p += 4
    if 0xa5 in pre:
        cmd['time'] = ('var', d[p]); p += 1
    return cmd, p

def disasm(d, starts=(0,)):
    """Linear listing of every reachable command (follows opentrack/jump/call)."""
    seen = {}; todo = list(starts)
    while todo:
        p = todo.pop()
        while p < len(d) and p not in seen:
            c, q = decode(d, p); seen[p] = c
            if c['name'] in ('opentrack', 'call'): todo.append(c['target'])
            if c['name'] == 'jump':
                todo.append(c['target'])
                if not c['pre']: break
            if c['name'] in ('fin', 'ret') and not c['pre']: break
            p = q
    return [seen[k] for k in sorted(seen)]

def fmt(c):
    s = '%04x ' % c['at']
    pre = ''.join({0xa0: 'r', 0xa1: 'v', 0xa2: 'if', 0xa3: 't', 0xa4: 'tr', 0xa5: 'tv'}[x] + '_' for x in c['pre'])
    if c['name'] == 'note':
        s += '%snote key=%d vel=%d len=%s' % (pre, c['key'], c['vel'], c['len'])
    else:
        s += pre + c['name']
        for k in ('track', 'target', 'var', 'arg', 'time'):
            if k in c: s += ' %s=%s' % (k, ('0x%x' % c[k]) if k == 'target' else c[k])
    return s

# ---------------- CBNK ----------------
def _ref(d, at):
    t, _, o = struct.unpack_from('<HHi', d, at); return t, o
class Bank:
    """Instruments: list (per program) of key regions -> velocity regions -> info dict."""
    def __init__(self, fd):
        assert fd[:4] == b'CBNK'
        b = blocks(fd)
        base = b[0x5800][0] + 8
        t, o = _ref(fd, base)          # wave id table (0x0100)
        wt = base + o
        n = struct.unpack_from('<I', fd, wt)[0]
        self.waves = [struct.unpack_from('<II', fd, wt + 4 + 8 * i) for i in range(n)]  # (war item id, wave index)
        t, o = _ref(fd, base + 8)      # instrument ref table (0x0101)
        it = base + o
        n = struct.unpack_from('<I', fd, it)[0]
        self.instruments = []
        for i in range(n):
            t, o = _ref(fd, it + 4 + 8 * i)
            if t != 0x5900 or o < 0: self.instruments.append(None); continue
            self.instruments.append(self._regions(fd, it + o, 'key'))
    def _regions(self, fd, at, level):
        """at -> a reference to a 'direct'/'range'/'index' table; returns [(lo, hi, child)]"""
        t, o = _ref(fd, at)
        tb = at + o
        child_level = 'vel' if level == 'key' else 'info'
        out = []
        if t == 0x6000:   # direct: one ref to child
            out.append((0, 127, self._child(fd, tb, child_level)))
        elif t == 0x6001: # range table: u32 count, u8 upper bounds (padded to 4), then refs
            n = struct.unpack_from('<I', fd, tb)[0]
            ub = list(fd[tb + 4: tb + 4 + n]); rp = tb + 4 + ((n + 3) & ~3)
            lo = 0
            for k in range(n):
                out.append((lo, ub[k], self._child(fd, rp + 8 * k, child_level, tb))); lo = ub[k] + 1
        elif t == 0x6002: # index table: u8 min, u8 max, pad, then refs for each key
            mn, mx = fd[tb], fd[tb + 1]; rp = tb + 4
            for k in range(mx - mn + 1):
                out.append((mn + k, mn + k, self._child(fd, rp + 8 * k, child_level, tb)))
        else:
            raise ValueError('region table type %x' % t)
        return out
    def _child(self, fd, at, level, base=None):
        """offsets in range/index tables are relative to the table start (base); a direct ref is its own base"""
        t, o = _ref(fd, at)
        if o < 0 or t == 0x5903 or t == 0: return None
        e = (at if base is None else base) + o
        if level == 'vel':     # key region (0x5901): holds a region table of velocity regions
            assert t == 0x5901, hex(t)
            return self._regions(fd, e, 'vel')
        assert t == 0x5902, hex(t)
        return self._velinfo(fd, e)
    def _velinfo(self, fd, e):
        wave_idx, flags = struct.unpack_from('<II', fd, e)
        p = e + 8
        v = dict(wave=wave_idx, flags=flags, key=60, volume=127, pan=64, span=0, pitch=1.0,
                 ignore_note_off=0, key_group=0, interp=0, adshr=(127, 127, 127, 0, 127))
        if flags & 1: v['key'] = struct.unpack_from('<I', fd, p)[0]; p += 4
        if flags & 2: v['volume'] = struct.unpack_from('<I', fd, p)[0]; p += 4
        if flags & 4: v['pan'], v['span'] = struct.unpack_from('<Bb', fd, p); p += 4
        if flags & 8: v['pitch'] = struct.unpack_from('<f', fd, p)[0]; p += 4
        if flags & 0x10: v['ignore_note_off'], v['key_group'], v['interp'] = struct.unpack_from('<BBB', fd, p); p += 4
        if flags & 0x200:
            ro = struct.unpack_from('<I', fd, p)[0]; p += 4
            t, o = _ref(fd, e + ro)
            a = e + ro + o
            v['adshr'] = tuple(fd[a:a + 5])
        other = flags & ~0x21f
        if other: v['unparsed_flags'] = other
        return v
    def region(self, prg, key, vel):
        ins = self.instruments[prg] if prg < len(self.instruments) else None
        if ins is None: return None
        for lo, hi, vels in ins:
            if lo <= key <= hi and vels:
                for vlo, vhi, info in vels:
                    if vlo <= vel <= vhi: return info
        return None

# ---------------- CWAR / CWAV ----------------
def war_wave(fd, idx):
    assert fd[:4] == b'CWAR'
    b = blocks(fd)
    info = b[0x6800][0] + 8; filb = b[0x6801][0] + 8
    n = struct.unpack_from('<I', fd, info)[0]
    t, _, off, size = struct.unpack_from('<HHII', fd, info + 4 + 12 * idx)
    return fd[filb + off: filb + off + size]

def _adpcm(raw, n, coefs, ps, h1, h2):
    out = [0] * n; at = 0; k = 0
    while k < n:
        hdr = raw[at]; scale = 1 << (hdr & 15); pred = (hdr >> 4) & 7
        c1, c2 = coefs[pred * 2], coefs[pred * 2 + 1]
        for j in range(min(14, n - k)):
            b = raw[at + 1 + (j >> 1)]
            nib = (b & 15) if (j & 1) else (b >> 4)
            if nib >= 8: nib -= 16
            v = (nib * scale * 2048 + c1 * h1 + c2 * h2 + 1024) >> 11
            v = -32768 if v < -32768 else (32767 if v > 32767 else v)
            h2, h1 = h1, v; out[k + j] = v
        k += 14; at += 8
    return out

def _ima(raw, n, pred, idx):
    STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107,
            118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876,
            963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358,
            5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086,
            29794, 32767]
    IDX = [-1, -1, -1, -1, 2, 4, 6, 8]
    out = []
    for i in range(n):
        b = raw[i >> 1]; nib = (b >> 4) if (i & 1) else (b & 15)
        st = STEP[idx]; diff = st >> 3
        if nib & 1: diff += st >> 2
        if nib & 2: diff += st >> 1
        if nib & 4: diff += st
        pred = pred - diff if nib & 8 else pred + diff
        pred = max(-32768, min(32767, pred))
        idx = max(0, min(88, idx + IDX[nib & 7])); out.append(pred)
    return out

class Wave:
    """CWAV: encoding, rate, loop, per-channel samples (python int lists)."""
    def __init__(self, cw):
        assert cw[:4] == b'CWAV', cw[:4]
        b = blocks(cw)
        info = b[0x7000][0] + 8; data = b[0x7001][0] + 8
        self.enc, self.loops = cw[info], cw[info + 1]
        self.rate, self.loop_start, self.loop_end = struct.unpack_from('<III', cw, info + 4)
        # channel info reference table
        ct = info + 0x14
        nch = struct.unpack_from('<I', cw, ct)[0]
        self.channels = []; self.adpcm = []
        n = self.loop_end   # frame count (end of wave) per CWAV docs
        for c in range(nch):
            t, o = _ref(cw, ct + 4 + 8 * c)
            ch = ct + o
            st, _, soff = struct.unpack_from('<HHi', cw, ch)
            t2, o2 = _ref(cw, ch + 8)
            raw = cw[data + soff:]
            if self.enc == 2:
                a = ch + o2
                coefs = struct.unpack_from('<16h', cw, a)
                ps, h1, h2, lps, lh1, lh2 = struct.unpack_from('<Hhhhhh', cw, a + 32)
                self.adpcm.append(dict(coefs=coefs, ps=ps, h1=h1, h2=h2, loop_ps=lps, loop_h1=lh1, loop_h2=lh2))
                self.channels.append(_adpcm(raw, n, coefs, ps, h1, h2))
            elif self.enc == 1:
                self.channels.append(list(struct.unpack_from('<%dh' % n, raw, 0)))
            elif self.enc == 0:
                self.channels.append([v * 256 for v in struct.unpack_from('<%db' % n, raw, 0)])
            elif self.enc == 3:
                a = ch + o2
                pred, idx = struct.unpack_from('<hB', cw, a)
                self.channels.append(_ima(raw, n, pred, idx))
            else:
                raise ValueError('enc %d' % self.enc)

def sound(lst, idx):
    """-> dict with archive sound entry, Seq, [Bank]"""
    a = archive()
    sid = item_id(lst, idx)
    s = a.sounds[sid & 0xffffff]
    seq = Seq(a.file_data(s['file']))
    banks = [Bank(a.file_data(a.banks[x & 0xffffff]['file'])) for x in s.get('banks', [])]
    return dict(id=sid, info=s, seq=seq, banks=banks)

def wave_of(bank, wave_idx):
    a = archive()
    war_id, widx = bank.waves[wave_idx]
    war = a.wars[war_id & 0xffffff]
    return Wave(war_wave(a.file_data(war['file']), widx)), war_id, widx
