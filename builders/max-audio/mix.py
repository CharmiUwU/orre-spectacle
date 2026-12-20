"""A Sword battle script's sounds -> one mix (no cry), with the event list.

Model (what is honoured, what is not -- also in SCRIPTS.md section 5):
- script frames are 60 a second; a sound event (c157 post event / c168 post on a sound slot) starts its event's
  Play actions at frame/60 s (+ the action's delay, none in these banks);
- record conditions: a record plays only if each of its non-zero conditions equals the context's value for that
  condition (context keys by condition index; a condition the context does not name never matches);
- each Play action -> its sound (every eg* event is one Play of one embedded Vorbis sound; containers are expanded
  by wwise.voices and reported if they ever appear);
- level = sum in dB of the Volume / MakeUpGain props on the sound, its actor-mixers and buses (Wwise adds dB);
  ranged (random) modifiers are not applied (none in these banks); RTPC-driven bus volumes (game volume settings)
  taken as 0 dB; 3D distance attenuation not applied (see SCRIPTS.md); aux sends (reverb) not rendered;
- a mono sound is placed centre, -3.01 dB in each channel (constant-power); stereo sounds keep their channels;
- resampled from the sound's rate to the output rate with an FFT (band-limited) resampler.
"""
import os, sys, wave, struct
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bseq import Bseq
from pathlib import Path
sequence=None

def cstr(data):
    return data.split(b'\0',1)[0].decode('latin1')

import wwise

SR = 32000
FPS = 60
EVENT_CMDS = (157, 168)
CRY_CMDS = (180, 179, 170)


def read_wav(path):
    with wave.open(path) as w:
        n, ch, sr, sw = w.getnframes(), w.getnchannels(), w.getframerate(), w.getsampwidth()
        a = np.frombuffer(w.readframes(n), dtype='<i2').astype(np.float64) / 32768.0
    return a.reshape(-1, ch), sr


def resample(x, sr_in, sr_out):
    if sr_in == sr_out:
        return x
    n = x.shape[0]
    pad = 1024
    xp = np.concatenate([x, np.zeros((pad, x.shape[1]))])
    m = int(round((n + pad) * sr_out / sr_in))
    X = np.fft.rfft(xp, axis=0)
    k = m // 2 + 1
    Y = np.zeros((k, x.shape[1]), dtype=complex)
    kk = min(k, X.shape[0])
    Y[:kk] = X[:kk]
    y = np.fft.irfft(Y, n=m, axis=0) * (m / (n + pad))
    return y[:int(round(n * sr_out / sr_in))]


def to_stereo(x):
    if x.shape[1] == 1:
        g = 10 ** (-3.0103 / 20)
        return np.repeat(x, 2, axis=1) * g
    return x[:, :2]


def matches(rec, ctx):
    for k, v in enumerate(rec.opts):
        if v and ctx.get(k) != v:
            return False
    return True


class Mixer:
    def __init__(self, banks=()):
        self.objs = wwise.load('Init')
        self.loaded = {'Init'}
        for b in banks:
            self.bank(b)
        self.cache = {}

    def bank(self, name):
        if name not in self.loaded:
            wwise.load(name, self.objs)
            self.loaded.add(name)

    def event_audio(self, name):
        """(stereo float array at SR, info) of one event, or (None, info)"""
        if name in self.cache:
            return self.cache[name]
        ev = wwise.event(self.objs, name)
        info = {'event': name, 'id': wwise.fnv1(name)}
        if ev is None:
            info['error'] = 'event not found in the loaded banks'
            self.cache[name] = (None, info)
            return self.cache[name]
        parts, vinfo = [], []
        for a in ev['actions']:
            if 'Play' not in a.get('type', ''):
                vinfo.append({'action': a.get('type'), 'target': a.get('target')})
                continue
            delay_ms = float(a['props'].get('DelayTime', 0) or 0)
            for v in a.get('voices', []):
                if 'sound' not in v:
                    vinfo.append({'unhandled': v})
                    continue
                bank = self.objs[v['sound']]['bank']
                wav = wwise.decode(bank, v['source'])
                if wav is None:
                    vinfo.append({'sound': v['sound'], 'error': 'decode failed', 'stream': v['stream']})
                    continue
                x, sr = read_wav(wav)
                db = v['props'].get('Volume', 0.0) + v['props'].get('MakeUpGain', 0.0)
                cents = v['props'].get('Pitch', 0.0)
                if cents:
                    sr = sr * 2 ** (cents / 1200.0)   # played faster/slower = read at another rate
                y = to_stereo(resample(x, sr, SR)) * 10 ** (db / 20)
                parts.append((int(round(delay_ms * SR / 1000)), y))
                vinfo.append({'sound': v['sound'], 'wem': v['source'], 'bank': bank, 'wav': os.path.basename(wav),
                              'rate': read_wav(wav)[1], 'channels': x.shape[1], 'seconds': round(x.shape[0] / read_wav(wav)[1], 4),
                              'gain_db': db, 'pitch_cents': cents, 'lpf': v['props'].get('LPF', 0), 'hpf': v['props'].get('HPF', 0),
                              'ranged': v['ranged'], 'random_of': v.get('random_of'), 'bus': v['bus'], 'is3d': v['is3d'],
                              'aux_sends': len(v['aux']), 'rtpc': [r[0] for r in v['rtpc']]})
        if not parts:
            self.cache[name] = (None, dict(info, voices=vinfo))
            return self.cache[name]
        n = max(d + y.shape[0] for d, y in parts)
        out = np.zeros((n, 2))
        for d, y in parts:
            out[d:d + y.shape[0]] += y
        info['voices'] = vinfo
        self.cache[name] = (out, info)
        return self.cache[name]


def script_events(b, ctx):
    ev, cries, skipped = [], [], []
    for r in b.records:
        if r.idx in EVENT_CMDS:
            name = cstr(r.params[:128])
            if not matches(r, ctx):
                skipped.append({'frame': r.start, 'event': name, 'conditions': {k: v for k, v in enumerate(r.opts) if v}})
                continue
            ev.append({'frame': r.start, 'event': name, 'cmd': r.idx, 'group': r.group})
        elif r.idx in CRY_CMDS and matches(r, ctx):
            w = struct.unpack_from('<2i', r.params, 0)
            cries.append({'frame': r.start, 'cmd': r.idx, 'group': r.group, 'params': list(w)})
    return ev, cries, skipped


def render(script, ctx, mixer, banks_extra=()):
    b = Bseq((sequence/(script+'.bseq')).read_bytes(),script+'.bseq')
    for r in b.records:
        if r.idx == 162:
            mixer.bank(cstr(r.params))
    for x in banks_extra:
        mixer.bank(x)
    ev, cries, skipped = script_events(b, ctx)
    clips = []
    for e in ev:
        if e['event'].lower().startswith('stop_'):
            e['note'] = 'stop event (not a sound): ' + ('stops the cry' if 'voice' in e['event'].lower() else 'stop')
            continue
        y, info = mixer.event_audio(e['event'])
        e['resolved'] = info
        if y is None:
            continue
        start = int(round(e['frame'] * SR / FPS))
        clips.append((start, y))
        e['seconds'] = round(y.shape[0] / SR, 4)
        e['peak'] = float(np.abs(y).max())
    n = max([int(round(b.frames * SR / FPS))] + [s + y.shape[0] for s, y in clips])
    mix = np.zeros((n, 2))
    for s, y in clips:
        mix[s:s + y.shape[0]] += y
    return b, mix, ev, cries, skipped
