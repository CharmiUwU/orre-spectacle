"""Leaves pictures.npz beside a look whose row asks for it (`pictures`): its see-through pictures as they were before they were rounded to 16 bits a texel, each under the
digest of what is stored."""
import hashlib
from pathlib import Path

import numpy as np

import finish
from looks import LOOK


def install():
    import switch2pkx
    encoder = switch2pkx.C.shared.texture_encoder
    steps, encode, pair = finish.steps, encoder.encode_rgb5a3, switch2pkx.convert_pair
    before, kept = {}, {}

    def texels(data, width, height):
        return np.frombuffer(bytes(data), np.uint8)[:width * height * 4].reshape(height, width, 4)

    def rounded(tex, steady=False):
        size = tex['width'], tex['height']
        raw = texels(tex['rgba'], *size).copy()
        steps(tex, steady)
        new = texels(tex['rgba'], *size)
        before[new.tobytes()] = raw
        before[new[::-1].tobytes()] = raw[::-1]      # (the encoder is given it upside down)

    def encoded(pixels, width, height):
        out = encode(pixels, width, height)
        new = texels(pixels, width, height)
        kept[hashlib.md5(bytes(out)).hexdigest()] = before.get(new.tobytes(), new)
        return out

    def with_pictures(model, shiny, name, out_dir, *a, **k):
        pair(model, shiny, name, out_dir, *a, **k)
        if LOOK.get('pictures'):
            np.savez_compressed(Path(out_dir, 'pictures.npz'), **kept)
        before.clear()                               # (the next look's are drawn while it is read)
        kept.clear()

    finish.steps, encoder.encode_rgb5a3, switch2pkx.convert_pair = rounded, encoded, with_pictures
    for key, function in list(encoder._ENCODERS.items()):
        if function is encode:
            encoder._ENCODERS[key] = encoded
