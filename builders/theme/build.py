"""Create local Battle Bond audio for the 32 kHz game mixer."""
from pathlib import Path
import hashlib
import json
import struct
import subprocess
import sys

RATE = 32000
ORIGINAL = 'fc70c394ff6178f4da885415639d33717cee8897f762589fa8e5c6ae37254a6c'


def convert(track, dest):
    with track.open('rb') as stream:
        skip = 17600 if hashlib.file_digest(stream, 'sha256').hexdigest() == ORIGINAL else 0
    audio = subprocess.check_output([
        'ffmpeg', '-nostdin', '-v', 'error', '-protocol_whitelist', 'file,pipe',
        '-f', 'mp3', '-i', track, '-map', '0:a:0', '-t', '601',
        '-ac', '2', '-ar', str(RATE), '-f', 's16le', 'pipe:1'])
    frames, remainder = divmod(len(audio), 4)
    if remainder or not RATE <= frames <= 600 * RATE:
        raise ValueError('Choose an MP3 between one second and ten minutes long.')
    dest.parent.mkdir(parents=True, exist_ok=True)
    with dest.open('xb') as target:
        target.write(struct.pack('<4sIII', b'ASH1', RATE, frames, skip))
        target.write(audio)


if __name__ == '__main__':
    ctx = json.loads(Path(sys.argv[1]).read_text())
    convert(Path(ctx['theme']), Path(ctx['mods'])/'theme/ash-theme.bin')
