"""Validate a local copy of Orre's existing custom texture directories."""
from pathlib import Path
import json
import re
import struct
from tools.common import require, copy_dir

COUNTS = {'xd': 12029, 'pbr': 4964, 'usum': 5587}


def prepare(hd, target, game):
    root = hd / (game + '-upscale-4x')
    require(root.is_dir() and not root.is_symlink(), f'Expected a local directory {root}')
    count = 0
    for path in root.iterdir():
        require(path.is_file() and not path.is_symlink(), f'Invalid texture entry {path.name}')
        if path.name == '.release':
            meta = json.loads(path.read_text())
            require(set(meta) <= {'sha256','patch'} and 'sha256' in meta and
                    all(re.fullmatch('[a-f0-9]{64}', v) for v in meta.values()), 'Invalid release marker')
            continue
        match = re.fullmatch(r'tex1_(\d+)x(\d+)_[a-zA-Z0-9_]+\.png', path.name)
        require(match, f'Unexpected texture filename {path.name}')
        with path.open('rb') as fp:
            header = fp.read(24)
            fp.seek(-12, 2)
            end = fp.read()
        require(header[:16] == bytes.fromhex('89504e470d0a1a0a0000000d49484452') and
                end == bytes.fromhex('0000000049454e44ae426082') and
                min(struct.unpack('>II', header[16:])) > 0, f'Invalid PNG structure {path.name}')
        count += 1
    require(count == COUNTS[game], f'Expected {COUNTS[game]} textures for {game}, found {count}')
    copy_dir(root, target / f'orre-{game}-4x')
    print(f'Prepared {count} textures for {game}', flush=True)
