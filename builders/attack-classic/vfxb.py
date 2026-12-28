"""The reader of Sword's effect archives (builders/particles/sword/vfxb.py) with every archive's pictures whole."""
import importlib.util
from pathlib import Path
import struct

_spec = importlib.util.spec_from_file_location(
    'first_vfxb', Path(__file__).resolve().parents[1] / 'particles/sword/vfxb.py')
_first = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_first)
NONE, Sec, gtnt, top_sections = _first.NONE, _first.Sec, _first.gtnt, _first.top_sections


def __getattr__(name):
    return getattr(_first, name)


def load(d):
    """sets, emitters and pictures of an archive. The section of the pictures counts its size without its own header, so
    the picture file tells its own length here; two archives (ew199_decal, ew234_color_fill) have a section without any."""
    out = _first.load(d)
    out['bntx'] = None
    for s in top_sections(d)[1]:
        if s.magic == 'GRTF' and s.bin != NONE:
            a = s.off + s.bin
            if d[a:a + 4] != b'BNTX':
                raise ValueError('An effect archive without its picture file.')
            out['bntx'] = d[a:a + struct.unpack_from('<I', d, a + 0x1C)[0]]
    return out
