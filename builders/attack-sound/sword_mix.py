"""Mixes what Sword's battle scripts play, at the level of the game's own mixer. Cries stay out: the game plays them itself.

Every sound record of a script starts its event at its tick, 60 a second. Reverb and the place in the room are left out."""
import functools
import os
from pathlib import Path
import runpy
import subprocess
import sys

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parents[1]), str(HERE.parent / 'max-audio'), str(HERE.parent / 'sword-data')]
import bseq
import mix
import wwise
from tools.common import require

LOAD_BANK = 162                         # the script command that loads a bank
ALWAYS = 'Battle_System_Flow'           # the bank that every battle has loaded
PEAK = .882
SOURCES = [Path(__file__), Path(mix.__file__), Path(wwise.__file__), Path(bseq.__file__)]


def prepare(sword, work):
    """finds the banks, the scripts, the bank reader and the decoder; the result is for start()"""
    setup = runpy.run_path(str(HERE.parent / 'max-audio/build.py'))['setup']
    setup(Path(sword), Path(work), Path(work) / 'mix')
    return dict(BANKDIR=wwise.BANKDIR, WWISER=wwise.WWISER, VGM=wwise.VGM), mix.sequence


def start(tools, sequence, folder):
    """once in every process that mixes; folder: for listed banks and decoded sounds"""
    for name, value in tools.items():
        setattr(wwise, name, value)
    mix.sequence = sequence
    own = Path(folder) / str(os.getpid())
    own.mkdir(exist_ok=True)
    wwise.WORK, wwise.XMLDIR = str(own), str(own / 'banks')


def script(name):
    return bseq.Bseq((mix.sequence / (name + '.bseq')).read_bytes(), name)


def banks(seq):
    return [mix.cstr(r.params) for r in seq.records if r.idx == LOAD_BANK]


def load(bank, objects=None):
    """the objects of a bank, listed once by the bank reader, which stays quiet"""
    listed = Path(wwise.XMLDIR) / (bank + '.xml')
    if not listed.exists():
        listed.parent.mkdir(exist_ok=True)
        subprocess.run([sys.executable, '-I', '-B', '-c', 'import sys; sys.path.insert(0, sys.argv.pop(1)); from wwiser import wcli; wcli.Cli().start()',
                        wwise.WWISER, '-d', 'xml', '-dn', listed.with_suffix(''), Path(wwise.BANKDIR) / (bank + '.bnk')], capture_output=True, check=True)
    return wwise.load(bank, objects)


@functools.lru_cache(1)
def buses():
    """the game's own mixer: the buses all sounds go through, with their levels"""
    return load('Init')


class Mixer(mix.Mixer):
    """plays the events of one script: it sees only the banks that the script loads"""

    def __init__(self, names=()):
        self.objs, self.loaded, self.cache = dict(buses()), {'Init'}, {}
        for name in names:
            self.bank(name)

    def bank(self, name):
        if name not in self.loaded:
            load(name, self.objs)
            self.loaded.add(name)

    def sound(self, event):
        """the samples of an event, 32 kHz, two channels"""
        if wwise.event(self.objs, event) is None:
            self.bank(ALWAYS)
        samples, about = self.event_audio(event)
        require(samples is not None, f'Sword has no sound for {event}: {about}')
        return samples


def side_mix(parts, side, conditions):
    """(samples, ticks) of a move for a user on one side (1 the player's, 2 the other)

    parts: [script, its first tick], played over each other; conditions: the values of the script's conditions, without the first two.
    Condition 0 is the kind of battle: one target (1) or not a raid (7); a script that has neither is written for another kind alone."""
    clips, ticks = [], 0
    for name, first in parts:
        seq = script(name)
        battle = next((v for v in (1, 7, 6, 4, 2) if any(r.opts[0] == v for r in seq.records)), 1)
        mixer = Mixer(banks(seq))
        for event in mix.script_events(seq, {0: battle, 1: side, **conditions})[0]:
            clips.append((int(round((event['frame'] + first) * mix.SR / mix.FPS)), mixer.sound(event['event'])))
        ticks = max(ticks, first + max(seq.frames, max(r.end for r in seq.records)))
    samples = np.zeros((max([int(round(ticks * mix.SR / mix.FPS))] + [at + len(x) for at, x in clips]), 2))
    for at, x in clips:
        samples[at:at + len(x)] += x
    return samples, ticks


def pcm(sides):
    """the mixes of a move as 16 bit samples: one gain for all, 1 unless the peak would be too high"""
    gain = min(1., PEAK / max(1.e-7, *[np.abs(x).max(initial=0) for x in sides]))
    return [np.clip(np.round(x * gain * 32767.), -32768, 32767).astype('<i2').tobytes() for x in sides]
