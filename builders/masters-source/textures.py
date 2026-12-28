"""The pictures beside a trainer's file."""
import io
from pathlib import Path
import zlib

from PIL import Image


def texture_file(root, name):
    """the file a model names, or None; the names' case differs from the folders'"""
    at = Path(root)
    for part in name.replace('\\', '/').split('/'):
        at = next((inside for inside in at.iterdir() if inside.name.lower() == part.lower()), None) if at.is_dir() else None
        if at is None:
            return None
    return at


def open_texture(path):
    """A picture with its clearness. Two files of the collection carry a colour profile whose checksum is wrong while the picture itself is
    whole: such a side note is left out, all else is read and checked as usual."""
    try:
        return Image.open(path).convert('RGBA')
    except (OSError, SyntaxError):
        try:
            return Image.open(io.BytesIO(without_notes(Path(path).read_bytes()))).convert('RGBA')
        except (OSError, SyntaxError) as error:
            raise ValueError(f'the picture "{Path(path).name}" is damaged.') from error


def without_notes(raw):
    """a .png without the side notes that are not whole"""
    out, at = bytearray(raw[:8]), 8
    while at + 12 <= len(raw):
        end = at + 12 + int.from_bytes(raw[at:at + 4], 'big')
        sound = end <= len(raw) and zlib.crc32(raw[at + 4:end - 4]) == int.from_bytes(raw[end - 4:end], 'big')
        if sound or not raw[at + 4] & 32:           # (a small first letter: nobody needs it to read the picture)
            out += raw[at:end]
        at = end
    return bytes(out)
