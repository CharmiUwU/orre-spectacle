"""The converter's two picture formats, written with less loss at the same size, for the looks of the newer games: CMPR's block
colours searched for, not cut off (skin3 cmpr: Helioptile's grey head got a reddish patch, Electrode's white half blotches),
RGB5A3 rounded, and what is all but solid in its 5-bit form (a pink band round Malamar's arms)."""
import os
import struct
import subprocess
import tempfile

import numpy as np

ON = {'newer': False}                 # (whether the look being made is from one of the newer games)


def install(encoder, textures, exe):
    """encoder: the add-on's texture_encoder; textures: the converter's own; exe: skin3"""
    old, old_a = encoder.encode_cmpr, encoder.encode_rgb5a3

    def encode_cmpr(pixels, width, height):
        px = bytes(pixels)
        if not ON['newer'] or min(width, height) < 4 or len(px) < width * height * 4:
            return old(pixels, width, height)
        with tempfile.TemporaryDirectory() as d:
            a, b = os.path.join(d, 'in'), os.path.join(d, 'out')
            with open(a, 'wb') as f:
                f.write(struct.pack('<2I', width, height))
                f.write(px[:width * height * 4])
            subprocess.run([exe, 'cmpr', a, b], check=True)
            with open(b, 'rb') as f:
                r = f.read()
        n = struct.unpack_from('<I', r)[0]
        out = bytearray(r[4 + 4 * n:])
        tw = (width + 7) // 8
        for k in struct.unpack_from('<%dI' % n, r, 4):               # (blocks with clear texels: the converter's own way)
            out[k * 8:k * 8 + 8] = textures._encode_block(textures._pixels_edge(px, width, height, k // 4 % tw * 8 + (k & 1) * 4, k // 4 // tw * 8 + (k >> 1 & 1) * 4))
        return bytes(out)

    def encode_rgb5a3(pixels, width, height):
        if not ON['newer']:
            return old_a(pixels, width, height)
        q = np.frombuffer(bytes(pixels), np.uint8).reshape(-1, 4).astype(np.int32)
        a = (q[:, 3] * 7 + 127) // 255
        c4, c5 = (q[:, :3] * 15 + 127) // 255 * 17, (q[:, :3] * 31 + 127) // 255
        full = a >= 7
        o = np.empty((len(q), 4), np.uint8)
        o[:, :3] = np.where(full[:, None], c5 << 3 | c5 >> 2, c4)
        o[:, 3] = np.where(full, 255, a << 5 | a << 2 | a >> 1)
        return old_a(o.tobytes(), width, height)
    encoder.encode_cmpr, encoder.encode_rgb5a3 = encode_cmpr, encode_rgb5a3
    for k, v in list(encoder._ENCODERS.items()):
        if v is old:
            encoder._ENCODERS[k] = encode_cmpr
        elif v is old_a:
            encoder._ENCODERS[k] = encode_rgb5a3
