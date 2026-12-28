"""The pictures of the effect archives as the graphics chip would hand them out: (height, width, 4) bytes, the largest size."""
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import tempfile

import numpy as np

import archives
import extra

KINDS = {0x02: 'r8', 0x07: 'r5g6b5', 0x09: 'rg8', 0x0B: 'rgba8', 0x1A: 'bc1', 0x1B: 'bc2', 0x1C: 'bc3', 0x1D: 'bc4', 0x1E: 'bc5',
         0x20: 'bc7'}


def stored(bntx):
    """{name: picture as it is stored}"""
    out, at = {}, bntx.find(b'BRTI')
    while at >= 0:
        mips, fmt = struct.unpack_from('<H', bntx, at + 0x16)[0], struct.unpack_from('<I', bntx, at + 0x1C)[0]
        w, h = struct.unpack_from('<ii', bntx, at + 0x24)
        layout, size = struct.unpack_from('<i', bntx, at + 0x34)[0], struct.unpack_from('<I', bntx, at + 0x50)[0]
        name_at, levels = struct.unpack_from('<Q', bntx, at + 0x60)[0], struct.unpack_from('<Q', bntx, at + 0x70)[0]
        name = bntx[name_at + 2:name_at + 2 + struct.unpack_from('<H', bntx, name_at)[0]].decode('ascii', 'replace')
        start = struct.unpack_from('<%dQ' % max(1, mips), bntx, levels)
        out.setdefault(name, dict(name=name, kind=KINDS[fmt >> 8], numbers=fmt & 0xFF, w=w, h=h, block=layout & 7,
                                  channels=tuple(bntx[at + 0x58:at + 0x5C]),
                                  data=bntx[start[0]:start[1] if mips > 1 else start[0] + size]))
        at = bntx.find(b'BRTI', at + 4)
    return out


def texels(kind, w, h, block, data):
    """the stored order of the blocks undone and the blocks opened, by the decoder in TEXDEC"""
    with tempfile.TemporaryDirectory() as d:
        src, dst = Path(d) / 'in', Path(d) / 'out'
        src.write_bytes(data)
        subprocess.run([os.environ['TEXDEC'], kind, str(w), str(h), str(block), src, dst], check=True)
        return np.frombuffer(dst.read_bytes(), np.uint8).reshape(h, w, 4)


def decode(t):
    kind = t['kind']
    px = texels({'r5g6b5': 'rg8'}.get(kind, kind), t['w'], t['h'], t['block'], t['data']).astype(np.float32) / 255.0
    native = np.zeros_like(px)
    native[..., 3] = 1.0
    if kind in ('bc4', 'r8'):
        native[..., 0] = px[..., 0]
    elif kind == 'bc5':
        native[..., :2] = px[..., :2]
    elif kind == 'rg8':
        native[..., 0], native[..., 1] = px[..., 0], px[..., 3]
    elif kind == 'r5g6b5':
        v = (px[..., 0] * 255 + 0.5).astype(np.uint32) | ((px[..., 3] * 255 + 0.5).astype(np.uint32) << 8)
        native[..., 0], native[..., 1], native[..., 2] = (v & 31) / 31.0, ((v >> 5) & 63) / 63.0, (v >> 11) / 31.0
    else:
        native = px
    out = np.zeros_like(px)
    for c, source in enumerate(t['channels']):          # 0 zero, 1 one, 2 to 5 red, green, blue, alpha
        out[..., c] = 0.0 if source == 0 else 1.0 if source == 1 else native[..., source - 2]
    return (out * 255 + 0.5).astype(np.uint8)


def signed(t):
    """a picture of two channels whose numbers have a sign: red and green hold (byte - 128) / 127"""
    wide, high = (t['w'] + 3) // 4, (t['h'] + 3) // 4
    blocks = texels('rgba8', wide * 4, high, t['block'], t['data']).reshape(high * wide, 16)
    out = np.zeros((t['h'], t['w'], 4), np.uint8)
    out[..., 3] = 255
    for c in (0, 1):
        b = blocks[:, 8 * c:8 * c + 8]
        ends = b[:, :2].astype(np.int8).astype(float)
        first, last = (np.maximum(ends, -127) / 127).T
        steps = np.zeros((len(b), 8))
        steps[:, 0], steps[:, 1], steps[:, 7] = first, last, 1.0
        for i in range(2, 8):
            five = ((6 - i) * first + (i - 1) * last) / 5 if i < 6 else -1.0 if i == 6 else 1.0
            steps[:, i] = np.where(ends[:, 0] > ends[:, 1], ((8 - i) * first + (i - 1) * last) / 7, five)
        code = sum(b[:, 2 + i].astype(np.uint64) << np.uint64(8 * i) for i in range(6))
        index = np.stack([(code >> np.uint64(3 * k)) & np.uint64(7) for k in range(16)], 1).astype(int)
        v = np.take_along_axis(steps, index, 1).reshape(high, wide, 4, 4).transpose(0, 2, 1, 3).reshape(high * 4, wide * 4)
        out[..., c] = np.round(127 * v[:t['h'], :t['w']]) + 128
    return out


class Pictures:
    """the pictures of effect files by their number, kept in the folder `cache` once they are opened; every archive brings all its own"""

    def __init__(self, cache):
        self.cache = Path(cache)
        self.cache.mkdir(parents=True, exist_ok=True)

    def of(self, data, bntx):
        """{number: picture as it is stored} of one effect file"""
        have = stored(bntx) if bntx else {}
        return {number: have[name] for number, name in archives.pictures(data).items() if name in have}

    def open(self, number, t):
        sign = number == extra.SIGNED
        if not sign and t['numbers'] not in (1, 6):
            raise ValueError('%s: a picture with numbers of an unknown kind' % t['name'])
        words = repr((t['kind'], t['w'], t['h'], t['block'], t['channels'], sign)).encode()
        file = self.cache / (hashlib.sha1(words + t['data']).hexdigest() + '.npy')
        if not file.exists():
            rgba = signed(t) if sign else decode(t)
            with tempfile.NamedTemporaryFile(dir=self.cache, suffix='.new', delete=False) as stream:
                np.save(stream, rgba)
            os.replace(stream.name, file)
        return dict(number=number, srgb=t['numbers'] == 6, rgba=np.load(file))
