"""How high Ultra Sun's bodies are and how large its battle shows them (xd_zsize.inc).

The game does not show a Pokemon at its true size: beside a Snorlax a Pikachu would be a speck. The first piece of a model's settings (a/0/9/4,
the ninth file of a model, 96 bytes) holds its height in cm, for some the height the battle shows, and the box around the standing body. For
all others the battle's height is height^0.57, both in metres. A Z-Move's effects, ways and cameras are made for bodies of these sizes."""
from pathlib import Path
import struct
import sys

SPECIES = 807
HEADER = '''/* By National number: how high the 3DS's body of a Pokemon is (cm), and how large Ultra Sun's battle shows it, in thousandths of that
 * (made by builders/move-programs: do not edit; what for: zfx_shows, host/xd_zfx.inc) */
static const struct { u16 high, part; } zfx_sizes[%d]={
    %s
};
'''


def settings(rom, models, dex):
    """(height in cm or 0, height in battle in cm or 0, height of the box around the body)"""
    first, flags, second = rom.resolve_model_slot(dex, 0)[:3]
    d = models.get_entry(1 + 9 * (second if flags & 1 else first) + 8)
    pieces, start, end = struct.unpack_from('<HII', d, 2)
    if d[:2] != b'PC' or not pieces or end - start != 96:
        raise ValueError('The model settings of National number %d are not as expected. Check the revision of Ultra Sun.' % dex)
    height, shown = struct.unpack_from('<ii', d, start)
    box = struct.unpack_from('<6f', d, start + 16)
    return height, shown, box[4] - box[1]


def table(launcher, usum):
    """the header; launcher: the sources of the launcher, whose reader of 3DS files is used"""
    sys.path.append(str(Path(launcher) / 'scripts/3ds2pkx'))
    import rom3ds
    rows = [(0, 0)]
    with rom3ds.Rom3DS(str(usum)) as rom:
        models = rom.garc('/a/0/9/4')
        for dex in range(1, SPECIES + 1):
            height, shown, body = settings(rom, models, dex)
            height = (height or 100) * 0.01
            rows.append((round(body), round(1000 * ((shown * 0.01 or height ** 0.57) / height))))
    if not all(3 < high < 2000 and 100 < part < 3000 for high, part in rows[1:]):
        raise ValueError('A body of Ultra Sun has an impossible size. Check the revision of the game.')
    lines = [' '.join('{%d,%d},' % row for row in rows[k:k + 16]) for k in range(0, len(rows), 16)]
    return HEADER % (len(rows), '\n    '.join(lines))
