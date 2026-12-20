"""Offline renderer for NW4C (3DS nw::snd) sequence sound effects, modelled on the NintendoWare sound library logic
(nw4r::snd as decompiled in doldecomp/ogws: MmlParser, SeqTrack, SeqPlayer, Channel, EnvGenerator, Lfo, Util,
BasicSound, SoundPlayer) plus the CTR additions (envelope hold, time-change prefix _t).

Model: a control step every sound frame (160 samples of the 3DS DSP at 32728 Hz = 4.889 ms). Per step: sounds
update (handle volume/fade), sequence ticks advance (tempo*timebase/60000 ticks per ms), channel parameters are
computed, the envelope advances and the channel's samples for the step are rendered with the envelope volume
ramped linearly from its value at the start of the step to the value after the update (as nw::snd does).
Output: float stereo at OUT_RATE."""
import math, struct, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ctrsnd

OUT_RATE = 32000
DSP_RATE = 32728.0
STEP_MS = 160 * 1000.0 / DSP_RATE

ATTACK_TABLE = [0.9992175, 0.9984326, 0.9976452, 0.9968553, 0.9960629, 0.9952679, 0.9944704, 0.9936704, 0.9928677,
    0.9920625, 0.9912546, 0.9904441, 0.9896309, 0.9888151, 0.9879965, 0.9871752, 0.9863512, 0.9855244, 0.9846949,
    0.9838625, 0.9830273, 0.9821893, 0.9813483, 0.9805045, 0.9796578, 0.9788081, 0.9779555, 0.9770999, 0.9762413,
    0.9753797, 0.9745150, 0.9736472, 0.9727763, 0.9719023, 0.9710251, 0.9701448, 0.9692612, 0.9683744, 0.9674844,
    0.9665910, 0.9656944, 0.9647944, 0.9638910, 0.9629842, 0.9620740, 0.9611604, 0.9602433, 0.9593226, 0.9583984,
    0.9574706, 0.9565392, 0.9556042, 0.9546655, 0.9537231, 0.9527769, 0.9518270, 0.9508732, 0.9499157, 0.9489542,
    0.9479888, 0.9470195, 0.9460462, 0.9450689, 0.9440875, 0.9431020, 0.9421124, 0.9411186, 0.9401206, 0.9391184,
    0.9381118, 0.9371009, 0.9360856, 0.9350659, 0.9340417, 0.9330131, 0.9319798, 0.9309420, 0.9298995, 0.9288523,
    0.9278004, 0.9267436, 0.9256821, 0.9246156, 0.9235442, 0.9224678, 0.9213864, 0.9202998, 0.9192081, 0.9181112,
    0.9170091, 0.9159016, 0.9147887, 0.9136703, 0.9125465, 0.9114171, 0.9102821, 0.9091414, 0.9079949, 0.9068427,
    0.9056845, 0.9045204, 0.9033502, 0.9021740, 0.9009916, 0.8998029, 0.8986080, 0.8974066, 0.8961988, 0.8949844,
    0.8900599, 0.8824622, 0.8759247, 0.8691861, 0.8636406, 0.8535788, 0.8430189, 0.8286135, 0.8149099, 0.8002172,
    0.7780663, 0.7554750, 0.7242125, 0.6828239, 0.6329169, 0.5592135, 0.4551411, 0.3298770, 0.0000000]
DB_SQUARE = [-723, -722, -721, -651, -601, -562, -530, -503, -480, -460, -442, -425, -410, -396, -383, -371, -360,
    -349, -339, -330, -321, -313, -305, -297, -289, -282, -276, -269, -263, -257, -251, -245, -239, -234, -229, -224,
    -219, -214, -210, -205, -201, -196, -192, -188, -184, -180, -176, -173, -169, -165, -162, -158, -155, -152, -149,
    -145, -142, -139, -136, -133, -130, -127, -125, -122, -119, -116, -114, -111, -109, -106, -103, -101, -99, -96,
    -94, -91, -89, -87, -85, -82, -80, -78, -76, -74, -72, -70, -68, -66, -64, -62, -60, -58, -56, -54, -52, -50, -49,
    -47, -45, -43, -42, -40, -38, -36, -35, -33, -31, -30, -28, -27, -25, -23, -22, -20, -19, -17, -16, -14, -13, -11,
    -10, -8, -7, -6, -4, -3, -1, 0]
VOLUME_MIN_DB = -90.4
LFO_SIN = [0, 6, 12, 19, 25, 31, 37, 43, 49, 54, 60, 65, 71, 76, 81, 85, 90, 94, 98, 102, 106, 109, 112, 115, 117,
           120, 122, 123, 125, 126, 126, 127, 127]

def calc_release(r):
    if r == 127: return 65535.0
    if r == 126: return 24.0
    if r < 50: return (r * 2 + 1) / 128.0 / 5.0
    return 60.0 / (126 - r) / 5.0

def db2ratio(db):
    db = max(VOLUME_MIN_DB, min(6.0, db))
    if db <= VOLUME_MIN_DB: return 0.0
    return 10.0 ** (int(db * 10) / 200.0)   # table is indexed in 0.1 dB steps

def pan_ratio(pan):
    """PAN_CURVE_SQRT (mode dual, no 0 dB centre): table[i] = sqrt(1 - i/256)"""
    p = (max(-1.0, min(1.0, pan)) + 1.0) / 2.0
    i = int(p * 256 + 0.5)
    return math.sqrt(max(0.0, 1.0 - i / 256.0))

ATTACK, DECAY, SUSTAIN, RELEASE = range(4)
class Env:
    def __init__(self, a, d, s, h, r):
        self.attack = ATTACK_TABLE[a]; self.decay = calc_release(d); self.sustain = s
        self.hold_ms = (h + 1) * (h + 1) / 4.0   # CTR hold (guess, see PROGRESS.md)
        self.release = calc_release(r)
        self.value = VOLUME_MIN_DB * 10; self.status = ATTACK; self.held = 0.0
    def get(self):
        if self.status == ATTACK and self.attack == 0.0: return 0.0
        return self.value / 10.0
    def update(self, ms):
        if self.status == ATTACK:
            n = ms
            while n > 0:
                k = min(1.0, n)
                self.value *= self.attack ** k; n -= k
                if self.value > -(1.0 / 32.0):
                    self.value = 0.0; self.status = 'hold'; break
            if self.status != 'hold': return
            ms = n
        if self.status == 'hold':
            self.held += ms
            if self.held < self.hold_ms: return
            ms = self.held - self.hold_ms; self.status = DECAY
        if self.status == DECAY:
            target = DB_SQUARE[self.sustain]
            self.value -= self.decay * ms
            if self.value <= target: self.value = target; self.status = SUSTAIN
        elif self.status == RELEASE:
            self.value -= self.release * ms

class Lfo:
    def __init__(self): self.depth = 0.0; self.range = 1; self.speed = 6.25; self.delay = 0; self.counter = 0.0; self.dcount = 0.0
    def update(self, ms):
        if self.dcount < self.delay:
            if self.dcount + ms <= self.delay: self.dcount += ms; return
            ms -= self.delay - self.dcount; self.dcount = self.delay
        self.counter += self.speed * ms / 1000.0; self.counter -= int(self.counter)
    def value(self):
        if self.depth == 0.0 or self.dcount < self.delay: return 0.0
        idx = int(4 * 32 * self.counter)
        if idx < 32: s = LFO_SIN[idx]
        elif idx < 64: s = LFO_SIN[32 - (idx - 32)]
        elif idx < 96: s = -LFO_SIN[idx - 64]
        else: s = -LFO_SIN[32 - (idx - 96)]
        return s / 127.0 * self.depth * self.range

def hermite(x, i, f):
    xm1 = x[i - 1]; x0 = x[i]; x1 = x[i + 1]; x2 = x[i + 2]
    c = (x1 - xm1) * 0.5
    v = x0 - x1
    w = c + v
    a = w + v + (x2 - x0) * 0.5
    b = w + a
    return ((a * f - b) * f + c) * f + x0

class Channel:
    def __init__(self, wave, info, key, velocity, length, track):
        self.wave = wave; self.track = track
        w = np.asarray(wave.channels[0], dtype=np.float64) / 32768.0
        self.loop = bool(wave.loops); self.ls = wave.loop_start; self.le = wave.loop_end
        # padded copy for interpolation (looping: wrap; one-shot: zeros)
        if self.loop:
            ext = np.concatenate([w[:self.le], w[self.ls:self.le], w[self.ls:self.ls + 8]])
        else:
            ext = np.concatenate([w[:self.le], np.zeros(8)])
        self.buf = np.concatenate([np.zeros(1), ext])   # index +1 so that i-1 is valid at 0
        self.pos = 0.0
        self.key = key; self.okey = info['key']; self.tune = info['pitch']
        self.init_volume = (velocity / 127.0) ** 2 * (info['volume'] / 127.0)
        self.init_pan = (info['pan'] - 64) / 63.0 + track.init_pan / 63.0
        a, d, s, h, r = info['adshr']
        if track.attack != 255: a = track.attack
        if track.decay != 255: d = track.decay
        if track.sustain != 255: s = track.sustain
        if track.release != 255: r = track.release
        self.env = Env(a, d, s, h, r)
        self.lfo = Lfo()
        self.length = length    # ticks, -1 = infinite
        self.active = True
        self.sweep_pitch = 0.0; self.sweep_len = 0; self.sweep_count = 0
    def release(self):
        if self.env.status != RELEASE: self.env.status = RELEASE
    def sweep_value(self):
        if self.sweep_pitch == 0.0 or self.sweep_count >= self.sweep_len: return 0.0
        return self.sweep_pitch * (self.sweep_len - self.sweep_count) / self.sweep_len
    def render(self, n, user_volume, user_pitch_semi, user_pitch_ratio, user_pan, lfo_target, user_volume_end=None):
        """render n output samples -> (L, R) arrays; advances envelope/LFO by the step"""
        lfo_v = self.lfo.value()
        ve_init = db2ratio(self.env.get())
        if lfo_target == 1: ve_init *= db2ratio(6.0 * lfo_v)
        if self.env.status == RELEASE and ve_init == 0.0:
            self.active = False; return None
        semi = self.key - self.okey + self.sweep_value() + user_pitch_semi + (lfo_v if lfo_target == 0 else 0.0)
        ratio = 2.0 ** (semi / 12.0) * self.tune * user_pitch_ratio
        pan = self.init_pan + user_pan + (lfo_v if lfo_target == 2 else 0.0)
        ms = n * 1000.0 / OUT_RATE
        self.lfo.update(ms); self.env.update(ms)
        ve_t = db2ratio(self.env.get())
        if lfo_target == 1: ve_t *= db2ratio(6.0 * self.lfo.value())
        step = self.wave.rate * ratio / OUT_RATE
        out = np.zeros(n)
        pos = self.pos + np.arange(n) * step
        if self.loop:
            L = self.le - self.ls
            over = pos >= self.le
            pos = np.where(over, self.ls + np.mod(pos - self.ls, L), pos)
        else:
            valid = pos < self.le
            if not valid.any():
                self.active = False; return None
        b = self.buf
        def interp(pp):
            pp = np.maximum(pp, 0.0)
            if self.loop:
                pp = np.where(pp >= self.le, self.ls + np.mod(pp - self.ls, self.le - self.ls), pp)
            i = np.floor(pp).astype(np.int64); f = pp - i
            ii = np.minimum(i + 1, len(b) - 3)
            xm1 = b[ii - 1]; x0 = b[ii]; x1 = b[ii + 1]; x2 = b[ii + 2]
            c = (x1 - xm1) * 0.5; v = x0 - x1; w = c + v; a = w + v + (x2 - x0) * 0.5; bb = w + a
            return ((a * f - bb) * f + c) * f + x0
        if step <= 1.0:
            out = interp(pos)
        else:
            # pitch above the output rate: average k sub-samples over the input span each output sample consumes
            # (a box anti-alias filter standing in for the DSP's polyphase filters, which narrow as the ratio grows)
            k = int(math.ceil(step))
            pos0 = self.pos + np.arange(n) * step
            out = np.zeros(n)
            for j in range(k):
                out += interp(pos0 + (j + 0.5 - k / 2.0) * step / k)
            out /= k
        if not self.loop:
            out = np.where(pos < self.le, out, 0.0)
        npos = self.pos + n * step
        if self.loop and npos >= self.le:
            npos = self.ls + math.fmod(npos - self.ls, self.le - self.ls)
        self.pos = npos
        if not self.loop and self.pos >= self.le:
            self.active = False
        env = ve_init + (ve_t - ve_init) * (np.arange(n) / n)
        if user_volume_end is None or user_volume_end == user_volume:
            g = self.init_volume * user_volume
        else:   # sound-level volume ramped across the step like the envelope
            g = self.init_volume * (user_volume + (user_volume_end - user_volume) * (np.arange(n) / n))
        sig = out * env * g
        return sig * pan_ratio(pan), sig * pan_ratio(-pan)

class Track:
    def __init__(self, player, no):
        self.player = player; self.no = no; self.opened = False
        self.pc = 0; self.wait = 0; self.note_wait = True; self.note_finish_wait = False; self.tie = False
        self.prg = 0; self.volume = 127.0; self.volume2 = 127.0; self.pan = 0.0; self.init_pan = 0
        self.pitch_bend = 0.0; self.bend_range = 2; self.transpose = 0
        self.attack = self.decay = self.sustain = self.release = 255
        self.lfo_depth = 0.0; self.lfo_speed = 6.25; self.lfo_range = 1; self.lfo_delay = 0; self.lfo_target = 0
        self.sweep_pitch = 0.0; self.porta = False; self.porta_key = 60; self.porta_time = 0
        self.mute = False; self.damper = False
        self.channels = []
        self.stack = []
        self.moves = {}   # param -> (start, target, ticks_total, ticks_done)
        self.vars = [-1] * 16
    def close(self):
        for ch in self.channels: ch.release()
        self.opened = False
    def update_lengths(self):
        for ch in self.channels:
            if ch.length > 0: ch.length -= 1
            if ch.length == 0 and ch.env.status != RELEASE and not self.damper: ch.release()
            if ch.sweep_count < ch.sweep_len: ch.sweep_count += 1
    def step_moves(self):
        done = []
        for k, (a, b, tot, n) in self.moves.items():
            n += 1
            setattr(self, k, a + (b - a) * min(1.0, n / tot))
            if n >= tot: done.append(k)
            else: self.moves[k] = (a, b, tot, n)
        for k in done: del self.moves[k]
    def parse_tick(self):
        if not self.opened: return 0
        self.step_moves()
        if self.note_finish_wait:
            if any(ch.active for ch in self.channels): return 1
            self.note_finish_wait = False
        if self.wait > 0:
            self.wait -= 1
            if self.wait > 0: return 1
        while self.wait == 0 and not self.note_finish_wait:
            if self.exec_one() == 'fin': return -1
        return 1
    def argval(self, v):
        if isinstance(v, tuple):
            if v[0] == 'rnd':   # deterministic: middle of the range (the game draws a random value)
                return (v[1] + v[2]) // 2
            if v[0] == 'var':
                return self.player.vars[v[1]] if v[1] < 16 else self.vars[v[1] - 16 - 16] if False else -1
        return v
    def exec_one(self):
        d = self.player.data
        c, nxt = ctrsnd.decode(d, self.pc)
        self.pc = nxt
        self.player.log.append((self.player.tick, self.no, c))
        name = c['name']
        if 0xa2 in c['pre'] and not self.player.cmp_flag.get(self.no, True):
            return None
        if name == 'note':
            ln = self.argval(c['len'])
            key = max(0, min(127, c['key'] + self.transpose))
            if not self.mute: self.note_on(key, c['vel'], ln if ln > 0 else -1)
            if self.note_wait:
                self.wait = ln
                if ln == 0: self.note_finish_wait = True
            return None
        arg = self.argval(c.get('arg'))
        t = c.get('time')
        if isinstance(t, tuple): t = (t[1] + t[2]) // 2 if t[0] == 'rnd' else 0
        def setp(attr, value):
            if t:
                self.moves[attr] = (getattr(self, attr), float(value), t, 0)
            else:
                self.moves.pop(attr, None); setattr(self, attr, value)
        if name == 'wait': self.wait = arg
        elif name == 'prg': self.prg = arg
        elif name == 'opentrack':
            tr = self.player.tracks.get(c['track'])
            if tr is not None and tr is not self:
                tr.close(); tr.pc = c['target']; tr.opened = True
        elif name == 'jump': self.pc = c['target']
        elif name == 'call':
            if len(self.stack) < 3: self.stack.append((self.pc, None)); self.pc = c['target']
        elif name == 'ret':
            if self.stack: self.pc = self.stack.pop()[0]
        elif name == 'loop_start':
            if len(self.stack) < 3: self.stack.append((self.pc, arg))
        elif name == 'loop_end':
            if self.stack:
                pc, cnt = self.stack[-1]
                if cnt != 0:
                    cnt -= 1
                    if cnt == 0: self.stack.pop()
                    else: self.stack[-1] = (pc, cnt); self.pc = pc
                else: self.pc = pc
        elif name == 'fin': return 'fin'
        elif name == 'alloctrack': pass
        elif name == 'tempo': self.player.tempo = arg
        elif name == 'timebase': self.player.timebase = arg
        elif name == 'volume': setp('volume', arg)
        elif name == 'volume2': setp('volume2', arg)
        elif name == 'main_volume': self.player.main_volume = arg
        elif name == 'pan': setp('pan', arg - 64)
        elif name == 'init_pan': self.init_pan = arg - 64
        elif name == 'transpose': self.transpose = arg
        elif name == 'pitch_bend': setp('pitch_bend', arg)
        elif name == 'bend_range': self.bend_range = arg
        elif name == 'notewait': self.note_wait = bool(arg)
        elif name == 'tie':
            self.tie = bool(arg)
            for ch in self.channels: ch.release()
            self.channels = []
        elif name == 'mod_depth': self.lfo_depth = (arg & 0xff) / 128.0
        elif name == 'mod_speed': self.lfo_speed = (arg & 0xff) * (100.0 / 256.0)
        elif name == 'mod_type': self.lfo_target = arg
        elif name == 'mod_range': self.lfo_range = arg
        elif name == 'mod_delay': self.lfo_delay = arg * 5
        elif name == 'sweep_pitch': self.sweep_pitch = arg / 32.0
        elif name == 'attack': self.attack = arg
        elif name == 'decay': self.decay = arg
        elif name == 'sustain': self.sustain = arg
        elif name == 'release': self.release = arg
        elif name == 'porta': self.porta_key = arg + self.transpose; self.porta = True
        elif name == 'porta_sw': self.porta = arg != 0
        elif name == 'porta_time': self.porta_time = arg
        elif name == 'damper': self.damper = (arg & 0xff) >= 64
        elif name in ('setvar', 'addvar', 'subvar', 'mulvar', 'randvar'):
            v = c['var']; cur = self.player.vars[v] if v < 16 else -1
            a2 = arg
            if name == 'setvar': cur = a2
            elif name == 'addvar': cur += a2
            elif name == 'subvar': cur -= a2
            elif name == 'mulvar': cur *= a2
            elif name == 'randvar': cur = a2 // 2
            if v < 16: self.player.vars[v] = cur
        elif name.startswith('cmp_'):
            v = c['var']; cur = self.player.vars[v] if v < 16 else -1
            self.player.cmp_flag[self.no] = {'cmp_eq': cur == arg, 'cmp_ge': cur >= arg, 'cmp_gt': cur > arg,
                                             'cmp_le': cur <= arg, 'cmp_lt': cur < arg, 'cmp_ne': cur != arg}[name]
        else:
            self.player.unhandled.add(name)
        return None
    def note_on(self, key, vel, length):
        bank = self.player.bank
        info = bank.region(self.prg, key, vel)
        if info is None: return
        wave = self.player.wave(info['wave'])
        if self.tie and self.channels:
            ch = self.channels[-1]; ch.key = key; ch.init_volume = (vel / 127.0) ** 2
        else:
            ch = Channel(wave, info, key, vel, length, self)
            self.channels.append(ch)
            self.player.channel_log.append(dict(tick=self.player.tick, track=self.no, key=key, vel=vel,
                                                length=length, adshr=info['adshr']))
        sweep = self.sweep_pitch + ((self.porta_key - key) if self.porta else 0.0)
        if self.porta_time == 0:
            ch.sweep_pitch = sweep; ch.sweep_len = length; ch.sweep_count = 0
        else:
            tt = self.porta_time ** 2 * abs(sweep); tt = int(tt) >> 5; tt = (tt << 2) + tt
            ch.sweep_pitch = sweep; ch.sweep_len = tt; ch.sweep_count = 0   # auto-update in ms units (approx.)
        self.porta_key = key

class SeqSound:
    """One playing sound effect (sound archive sequence sound)."""
    def __init__(self, lst, idx, volume=1.0, pitch_semi=0.0, pan=0.0, name=None, pitch_ratio=1.0, tempo_ratio=1.0):
        s = ctrsnd.sound(lst, idx)
        self.id = s['id']; self.info = s['info']; self.seq = s['seq']; self.bank = s['banks'][0]
        self.data = self.seq.data
        self.name = name or '%d-%x' % (lst, idx)
        self.archive_volume = self.info['vol'] / 127.0
        self.player_id = self.info['player']; self.priority = self.info.get('prio_player', 64)
        self.tempo = 120; self.timebase = 48; self.main_volume = 127
        self.vars = [-1] * 16; self.cmp_flag = {}
        self.tracks = {}
        flags = self.info['tracks']
        for i in range(16):
            if flags >> i & 1: self.tracks[i] = Track(self, i)
        t0 = self.tracks[0]; t0.pc = self.info.get('start', 0); t0.opened = True
        self.tick = 0; self.tick_frac = 0.0
        self.waves = {}
        self.log = []; self.channel_log = []; self.unhandled = set()
        self.finished = False    # sequence finished (all tracks closed)
        self.dead = False        # sound fully stopped
        self.handle_volume = volume; self.pitch_ratio = 2.0 ** (pitch_semi / 12.0) * pitch_ratio; self.pan = pan
        self.tempo_ratio = tempo_ratio
        self.actor_volume = 1.0; self.atten = 1.0
        self.fade = 1.0; self.stop_from = None; self.stop_frames = 0; self.stop_done = 0
        self.last_gain = None
    def gain(self):
        return self.handle_volume * self.actor_volume * self.atten * self.fade
    def stop(self, frames):
        """nw::snd BasicSound::Stop(fadeFrames): fade from the current fade value to 0 over frames*fade, then shutdown"""
        if frames <= 0: self.stop_now(); return
        self.stop_from = self.fade; self.stop_frames = max(1, int(frames * self.fade)); self.stop_done = 0
    def game_frame(self):
        """one SoundArchivePlayer::Update (one game frame)"""
        if self.stop_from is not None and not self.dead:
            self.stop_done += 1
            self.fade = self.stop_from * max(0.0, 1.0 - self.stop_done / self.stop_frames)
            if self.stop_done >= self.stop_frames: self.stop_now()
    def wave(self, i):
        if i not in self.waves: self.waves[i] = ctrsnd.wave_of(self.bank, i)[0]
        return self.waves[i]
    def tick_per_ms(self):
        return self.tempo * self.timebase / 60000.0 * self.tempo_ratio
    def update_ticks(self, ms):
        if self.finished: return
        tpm = self.tick_per_ms()
        rest = ms
        nxt = self.tick_frac / tpm
        while nxt < rest:
            rest -= nxt
            active = False
            for i in sorted(self.tracks):
                tr = self.tracks[i]
                tr.update_lengths()
                if tr.parse_tick() < 0: tr.close()
                if tr.opened: active = True
            self.tick += 1
            if not active:
                self.finished = True
                for tr in self.tracks.values(): tr.close()
                return
            tpm = self.tick_per_ms(); nxt = 1.0 / tpm
        nxt -= rest
        self.tick_frac = nxt * tpm
    def channels(self):
        for tr in self.tracks.values():
            for ch in tr.channels:
                if ch.active: yield tr, ch
    def stop_now(self):
        for tr in self.tracks.values():
            for ch in tr.channels: ch.active = False
        self.dead = True; self.finished = True
    def render_step(self, n):
        ms = n * 1000.0 / OUT_RATE
        self.update_ticks(ms)
        L = np.zeros(n); R = np.zeros(n)
        any_ch = False
        main = self.main_volume / 127.0
        for tr, ch in list(self.channels()):
            vol = (tr.volume / 127.0) ** 2 * (tr.volume2 / 127.0) ** 2 * main * main
            vol *= self.archive_volume
            pitch = tr.pitch_bend / 128.0 * tr.bend_range
            pan = max(-1.0, min(1.0, tr.pan / 63.0)) + self.pan
            ch.lfo.depth = tr.lfo_depth; ch.lfo.speed = tr.lfo_speed; ch.lfo.range = tr.lfo_range; ch.lfo.delay = tr.lfo_delay
            g1 = self.gain(); g0 = self.last_gain if self.last_gain is not None else g1
            r = ch.render(n, vol * g0, pitch, self.pitch_ratio, pan, tr.lfo_target, vol * g1)
            if r is not None:
                L += r[0]; R += r[1]; any_ch = True
        self.last_gain = self.gain()
        for tr in self.tracks.values():
            tr.channels = [c for c in tr.channels if c.active]
        if self.finished and not any(True for _ in self.channels()):
            self.dead = True
        return L, R

def render_alone(lst, idx, max_s=30.0, **kw):
    """the sound played alone, no script changes -> (L, R, sound)"""
    s = SeqSound(lst, idx, **kw)
    outL = []; outR = []
    acc = 0.0; t = 0
    while not s.dead and t < max_s * OUT_RATE:
        acc += STEP_MS * OUT_RATE / 1000.0
        n = int(acc); acc -= n
        L, R = s.render_step(n)
        outL.append(L); outR.append(R); t += n
    return np.concatenate(outL), np.concatenate(outR), s

def write_wav(path, L, R, rate=OUT_RATE, gain=1.0):
    x = np.stack([L, R], axis=1) * gain * 32767.0
    clip = int(np.sum(np.abs(x) > 32767))
    x = np.clip(np.round(x), -32768, 32767).astype('<i2')
    body = x.tobytes()
    tmp = path + '.tmp'
    with open(tmp, 'wb') as f:
        f.write(b'RIFF' + struct.pack('<I', 36 + len(body)) + b'WAVEfmt ' +
                struct.pack('<IHHIIHH', 16, 1, 2, rate, rate * 4, 4, 16) + b'data' + struct.pack('<I', len(body)) + body)
    os.replace(tmp, path)
    return clip
