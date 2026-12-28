"""The sounds of a scene: its script's own sound commands, played by the synthesiser of builders/usum and brought to the loudness of the Z-Moves."""
from pathlib import Path
import sys

sys.path.append(str(Path(__file__).resolve().parents[1] / 'effects'))
import zaudio

CAMERA = 0x22                       # (where it is heard from)
SOUNDS = range(0x60, 0x70)


def load(cartridge):
    """the cartridge's sound archive into the synthesiser; once in a process"""
    zaudio.load_audio(cartridge.rom, cartridge.path)


def samples(scene):
    """16-bit stereo at 32 kHz, as long as the scene"""
    events = [dict(off=r.at, start=r.first, end=r.last, group=r.group & 0xFFFF, cmd='%02x' % r.command, args=zaudio.mix._fmt_params(r.params))
              for r in scene.records if r.command == CAMERA or r.command in SOUNDS]
    return zaudio.bake((scene.length, events))[2]
