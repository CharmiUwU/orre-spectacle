"""Synthesize partner-move cues directly into the XD stereo layout. No sample inputs."""
from collections import Counter
from pathlib import Path
from hashlib import sha256
import json
import os
import sys
import wave
import numpy as np

RATE = 32000
TAU = 2*np.pi
SEED = 0x41554400


def sample(tick):
    return round(tick * RATE / 60)


def curve(value, x):
    """A scalar or evenly spaced knots over the voice lifetime."""
    if np.isscalar(value):
        return value
    return np.interp(x, np.linspace(0, 1, len(value)), value)


def edge(t):
    return np.sin(.25 * TAU * np.clip(t, 0, 1)) ** 2


def rms(a):
    return float(np.sqrt(np.mean(np.square(a))))


class Scene:
    """Each voice is scheduled relative to the current visual cue at 60 Hz."""
    def __init__(self, number, timeline):
        self.n = number
        self.timeline = timeline
        self.seed = SEED + number
        self.rng = np.random.default_rng(self.seed)
        self.u = self.rng.uniform
        self.length = sample(timeline['frames'])
        self.mix = np.zeros((self.length, 2), dtype=np.float64)
        self.events = []

    def cue(self, tick, pan):
        self.tick = tick
        self.pan = pan
        owner = ('ATK' if pan < -.08 else 'DEF' if pan > .08 else 'FIELD')
        self.events.append(dict(event=len(self.events), tick=tick, sample=sample(tick),
                                owner=owner, pan=pan, rate=RATE, channels=2,
                                delay_ms=0, length=0, source_length=0, voices=Counter()))

    def _add(self, kind, data, start, att, gate, pan, wob, gain):
        """Unsigned power panning. All rise times are milliseconds."""
        count = len(data)
        t = np.arange(count) / RATE
        x = t / t[-1]
        env = edge(t * 1000 / att) * edge((t[-1]-t) / min(.012, t[-1]*.24))
        if np.isscalar(gate):
            env *= np.exp(-gate*x)
        else:
            env *= curve(gate, x)
        if wob:
            rate, depth = wob
            env *= 1. - depth*.5*(1. - np.cos(TAU*rate*t))
        data *= env * gain
        pos = curve(self.pan if pan is None else pan, x)
        at = sample(self.tick+start)
        end = min(at+count, self.length)
        assert self.events[-1]['sample'] <= at < end
        self.mix[at:end,0] += (data*np.sqrt(1.-pos))[:end-at]
        self.mix[at:end,1] += (data*np.sqrt(1.+pos))[:end-at]
        rec = self.events[-1]
        rec['voices'][kind] += 1
        rec['source_length'] = max(rec['source_length'], at+count-rec['sample'])
        rec['length'] = max(rec['length'], end-rec['sample'])

    def tone(self, start, dur, hz, gain, gate=3., pan=None, *, att=2., wob=None,
             fm=None, bend=None, phase=0., partials=None):
        """Gliding oscillator with optional pitch vibrato, FM or harmonic weighting."""
        t = np.arange(sample(dur))/RATE
        x = t/t[-1]
        freq = curve(hz, x)
        if bend:
            rate, frac = bend
            freq = freq*(1.+frac*np.sin(TAU*rate*t))
        if np.isscalar(freq):
            ph = TAU*freq*t
        else:
            ph = TAU/RATE*(np.cumsum(freq)-freq)
        if fm:
            mf, index = fm
            ph += np.sin(TAU*mf*t)*curve(index, x)
        ph += phase
        data = np.sin(ph)
        if partials:
            for ratio, amp in partials:
                data += amp*np.sin(ratio*ph)
        self._add('oscillator', data, start, att, gate, pan, wob, gain)

    def air(self, start, dur, low, high, gain, gate=3., pan=None, *, att=2., wob=None, gust=0):
        """Aperiodic band noise. Gusts move its amplitude independently of its envelope."""
        n = sample(dur)
        m = 1 << (n-1).bit_length()
        f = np.fft.rfftfreq(m, 1./RATE)
        w = 1/np.sqrt((1+(low/np.maximum(f,1))**6)*(1+(f/high)**8))
        w[0] = 0.
        spectrum = self.rng.standard_normal(len(f)) + 1j*self.rng.standard_normal(len(f))
        data = np.fft.irfft(spectrum*w, n=m)[:n]
        data *= .57 / (rms(data)+1e-10)
        if gust:
            x = np.linspace(0, 1, n)
            data *= curve(self.u(.30,1.45, max(4, round(dur*gust/60))), x)
        self._add('band noise', data, start, att, gate, pan, wob, gain)

    def bell(self, start, dur, hz, gain, pan=None, kind='glass', att=1.5):
        """Damped inharmonic modes of differently struck objects."""
        profiles = {
            'glass': [(1,1,3.2), (2.68,.27,5.6), (4.06,.14,8), (1.006,.18,3.6)],
            'chime': [(1,1,3.5), (2.011,.43,4.8), (3.97,.14,6.1)],
            'metal': [(1,1,4), (1.48,.58,3), (2.21,.51,7), (3.63,.35,9), (5.21,.24,11)],
            'wood': [(1,1,5), (1.88,.45,7), (3.36,.38,9), (4.72,.11,8)],
        }
        for ratio, volume, decay in profiles[kind]:
            if ratio*hz < 11400:
                self.tone(start,dur,hz*ratio,gain*volume,decay,pan,att=att,phase=self.u(-.42,.42))

    def drops(self, start, dur, n, hz, gain, span=.36):
        """Droplets ring faster as the air cavities shrink."""
        for i in range(n):
            t = start+self.u(0,dur)
            f = hz*2**self.u(-.7,1.35)
            p = self.pan+self.u(-span,span)
            d = self.u(2.2,6.4)*min(1.,840/f)
            self.tone(t,d,[f*.78,f*1.18,f*1.27,f*1.37],gain*self.u(.28,1.),5,p,
                      att=.8,partials=[(2,.15)])
            self.air(t,1.6,1100,6800,gain*.23,5,p,att=.3)

    def grit(self, start, dur, n, hz, gain, span=.27):
        """An uneven flurry of short snaps with tiny resonant bodies."""
        for _ in range(n):
            t, f = start+self.u(0,dur), hz*self.u(.6,1.45)
            p, g = self.pan+self.u(-span,span), gain*self.u(.17,1.)
            self.air(t,self.u(.4,2.),f*.4,min(f*3.5,10400),g,5,p,att=.16)
            self.tone(t,self.u(.40,1.75),[f,f*.66],g*.62,4,p,att=.21)

    def swoop(self, start, dur, hz, gain, pan, split=.42):
        """Doppler pass with a small airflow reflection on the opposite side."""
        path = [0,.06,.29,.78,1,.42,.13,.05,0]
        self.air(start,dur,hz*.4,hz*1.75,gain,path,pan,gust=22)
        self.air(start,dur,hz*1.9,min(9500,hz*6),gain*split,
                 [0,.09,.54,1,.64,.1,.03,0],np.multiply(pan,-.57),gust=35)
        self.tone(start,dur,[hz*1.25,hz*1.21,hz*.87,hz*.39],gain*.29,
                  path,pan,bend=(17,.024))

    def weight(self, start, dur, hz, gain, punch=.55):
        """Pitch-dropping body with a short skin attack."""
        self.tone(start, dur, [hz*2.45,hz*1.25,hz,hz*.94,hz*.8,hz*.72,hz*.7],
                  gain, 4.5, self.pan*.57, att=1.4, partials=[(2.08,.29),(3.1,.12)])
        self.air(start,dur*.7,90,490,gain*.86,4.,att=.9)
        self.air(start,min(5.,dur*.51),490,3900,gain*punch,4.8,att=.47)

    def master(self, target, room):
        """Asymmetric early reflections stay subordinate to the direct impact."""
        y = self.mix.copy()
        soft = (self.mix[2:]+2*self.mix[1:-1]+self.mix[:-2])*.25
        for ms,a,b in [(15,.061,.125),(26,.114,.045),(42,.036,.079),(69,.061,.027),
                       (95,.028,.046),(134,.026,.016),(179,.009,.015)]:
            d = round(ms*RATE/1000)
            y[d:]+=soft[:len(y)-d,::-1]*(np.array([a,b])*room)
        # Suppress subsonic excursions without pre-ringing. One-pole DC blocker.
        nfft = 1 << (len(y)+4096-1).bit_length()
        omega = TAU*np.fft.rfftfreq(nfft)
        z = np.exp(-1j*omega)
        hp = (1-z)/(1-np.exp(-TAU*25/RATE)*z)
        y = np.fft.irfft(np.fft.rfft(y,n=nfft,axis=0)*hp[:,None],n=nfft,axis=0)[:len(y)]
        y[:self.events[0]['sample']] = 0.
        tail = min(sample(6),len(y))
        y[-tail:] *= edge(np.linspace(1,0,tail))[:,None]
        gain = target/rms(y)
        y *= gain
        # Smooth knee only on transient tops. Preserve shared stereo gain.
        peak = np.max(np.abs(y),axis=1)
        loud = peak>.57
        y[loud] *= ((.57+.285*np.tanh((peak[loud]-.57)/.285))/peak[loud])[:,None]
        return np.rint(y*32767).astype('<i2'), gain

    def render(self, target=.104, room=1.):
        assert all(e['length'] > 0 for e in self.events)
        self.pcm, _ = self.master(target, room)
