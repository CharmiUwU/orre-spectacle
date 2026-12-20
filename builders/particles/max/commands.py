"""EFFECTS.json: for every delivered key, the particle effects (c95) and models (c120) its script starts, with frames,
group, the effect commands of the same group/frame, and what each particle pack holds.
Run: nice -n 10 <venv python> -I -B tools/effects.py"""
import os, sys, re, json, collections, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.environ['ORRE_MODELS'])
from bseq import Bseq
import gfpak
import show

R = os.environ['ORRE_SWORD']+'/bin/'
EFFECT_CMDS = {96, 98, 99, 101, 102, 104, 105, 106, 108, 109, 110, 113, 115}
MODEL_CMDS = {121, 122, 124, 128, 129, 139}


def cond(r):
    return {show.COND.get(k, 'c%d' % k): v for k, v in enumerate(r.opts) if v}
