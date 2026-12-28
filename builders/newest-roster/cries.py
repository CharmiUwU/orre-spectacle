"""Nine cries the first edition left out because they are long: from the game's own sound bank to the pack's plain samples."""
import array
from pathlib import Path
import runpy
import shutil
import struct
import subprocess
import tempfile
import wave

from tools.common import require

VOICES = Path(__file__).resolve().parents[1] / 'voices'
# row of the pack -> the cry's number in the bank of the base game
CRIES = {1010: 91456408, 1014: 1067163386, 1019: 924223036, 1030: 972480533, 1036: 651096598, 1048: 235535291, 1055: 740156491,
         1078: 309166846, 1087: 254211410}
LONGEST = 192000                        # samples the game takes


def cries(ctx):
    """rows for the part CRYS"""
    decoder = shutil.which('vgmstream-cli')
    require(decoder, 'Install vgmstream-cli to convert the cries.')
    bank = runpy.run_path(str(VOICES / 'build.py'))['sources'](Path(ctx['scarlet-base']) / 'audio/wwise/bin/Switch')
    rows = []
    with tempfile.TemporaryDirectory(dir=ctx['work']) as tmp:
        packed, plain = Path(tmp) / 'cry.wem', Path(tmp) / 'cry.wav'
        for row, code in sorted(CRIES.items()):
            require(code in bank, f'Scarlet has no cry {code}')
            archive, start, size = bank[code]
            with archive.open('rb') as file:
                file.seek(start)
                packed.write_bytes(file.read(size))
            subprocess.run([decoder, '-o', plain, packed], check=True, stdout=subprocess.DEVNULL)
            with wave.open(str(plain), 'rb') as cry:
                require((cry.getnchannels(), cry.getsampwidth()) == (1, 2) and 0 < cry.getnframes() <= LONGEST, f'Unexpected cry {code}')
                rate, samples = cry.getframerate(), array.array('h', cry.readframes(cry.getnframes()))
            samples.byteswap()
            rows.append(struct.pack('>2H2I', row, 0, rate, len(samples)) + samples.tobytes() + bytes(-2 * len(samples) % 4))
    return rows


def write(out, pack, ctx):
    more = cries(ctx)
    old = pack.part('CRYS')
    with out.part('CRYS'):
        out.file.write(old[4:])
        out.fill()
        out.rows = pack.count('CRYS')
        for row in more:
            out.row(row)
