"""Sword's effect archives: the one effect file in each, and which archive holds which picture."""
import os
from pathlib import Path
import sys

sys.path.append(str(Path(__file__).resolve().parents[1] / 'gmax-models'))
import gfpak  # noqa: E402
import vfxb  # noqa: E402


def folder():
    return Path(os.environ['ORRE_SWORD']) / 'bin/archive/battle/effect'


def effect(pack):
    """the VFXB of an effect archive"""
    p = gfpak.GFPak(str(folder() / (pack + '.gfpak')))
    found = [d for i in range(len(p.hashes)) if (d := p.read_index(i))[:4] == b'VFXB']
    if len(found) != 1:
        raise ValueError('The effect archive %s holds %d effect files.' % (pack, len(found)))
    return found[0]


def pictures(d):
    """{picture id: name} of an effect file"""
    return {k: name for s in vfxb.top_sections(d)[1] if s.magic == 'GRTF'
            for t in s.children() if t.magic == 'GTNT' for k, name in vfxb.gtnt(t).items()}
