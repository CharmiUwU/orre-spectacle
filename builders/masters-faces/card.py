"""faces.bin: the two portraits of a trainer as the game takes them, each as a small picture of 256 colours in the disc's own form and as a sharp one."""
import struct

import numpy as np

from portrait import H, TIMES, W

HERO, COLOURS = 6, 250                              # the hero the file is for (a trainer of the list), and how many colours are looked for
ROWS = 152                                          # of the small picture as it is stored
START = 128                                         # where the first picture begins


def palette(colours):
    """RGBA from 0 to 255 -> 16-bit colours: solid ones of 5 bits each, the others of 4 with 3 bits of clearness"""
    a = np.clip(np.round(colours[:, 3] / 255 * 7), 0, 7).astype(int)
    solid = colours[:, 3] >= 242
    five, four = (np.clip(np.round(colours[:, :3] / 255 * top), 0, top).astype(int) for top in (31, 15))
    codes = np.where(solid, 0x8000 | five[:, 0] << 10 | five[:, 1] << 5 | five[:, 2], a << 12 | four[:, 0] << 8 | four[:, 1] << 4 | four[:, 2])
    return np.where(~solid & (a == 0), 0, codes).astype(np.uint16)


def shown(codes):
    """16-bit colours -> RGBA from 0 to 255"""
    v = codes.astype(int)
    solid = v >= 0x8000
    parts = [np.where(solid, (v >> five & 31) * 255 / 31, (v >> four & 15) * 17) for five, four in ((10, 8), (5, 4), (0, 0))]
    return np.stack([*parts, np.where(solid, 255, (v >> 12 & 7) * 255 / 7)], 1)


def weighed(colours):
    """colours as they are seen, and their clearness a little stronger"""
    return np.concatenate([colours[:, :3] * colours[:, 3:] / 255, colours[:, 3:] * 1.2], 1)


def nearest(points, middles):
    """for each point the number of the nearest middle"""
    found = []
    for i in range(0, len(points), 512):
        far = 0
        for k in range(4):
            far = far + (points[i:i + 512, k, None] - middles[None, :, k]) ** 2
        found.append(far.argmin(1))
    return np.concatenate(found)


def few_colours(sharp):
    """the small picture: its pixels, and its colours, which are the middles of groups that look alike"""
    im = sharp.astype(float)
    small = np.concatenate([im[..., :3] * (im[..., 3:] / 255), im[..., 3:]], 2).reshape(H, TIMES, W, TIMES, 4).mean((1, 3))
    a = small[..., 3:]
    points = weighed(np.concatenate([np.where(a > 0, small[..., :3] * 255 / np.maximum(a, 1e-6), 0), a], 2).reshape(-1, 4))
    rng = np.random.default_rng(1)
    middles = points[rng.choice(len(points), 1)]
    far = ((points - middles[0]) ** 2).sum(1)
    while len(middles) < COLOURS:                   # each new one far from those there are
        one = points[int(rng.choice(len(points), p=far / far.sum()))]
        middles = np.vstack([middles, one])
        far = np.minimum(far, ((points - one) ** 2).sum(1))
    for _ in range(8):
        near = nearest(points, middles)
        count = np.maximum(np.bincount(near, minlength=COLOURS), 1)
        middles = np.stack([np.bincount(near, points[:, k], COLOURS) / count for k in range(4)], 1)
    a = middles[:, 3:] / 1.2
    codes = np.unique(np.concatenate([[0], palette(np.concatenate([np.where(a > .5, middles[:, :3] * 255 / np.maximum(a, .5), 0), a], 1))])).astype(np.uint16)
    return nearest(points, weighed(shown(codes))).reshape(H, W), codes


def texture(sharp):
    """the small picture in the game's form: a header, the pixels in tiles of 8 x 4, the colours"""
    pixels, codes = few_colours(sharp)
    header = bytearray(128)
    struct.pack_into('>2H2B', header, 0, W, H, 8, 1)                    # 8 bits a pixel, one picture
    struct.pack_into('>2I', header, 8, 1, 3)                            # numbers of colours that are of 16 bits
    struct.pack_into('>2I', header, 24, 2, 2)                           # smoothed when it is drawn larger or smaller
    struct.pack_into('>I', header, 40, len(header))                     # where the pixels begin
    struct.pack_into('>I', header, 72, len(header) + ROWS * W)          # where the colours begin
    full, colours = np.zeros((ROWS, W), np.uint8), np.zeros(256, '>u2')
    full[:H], colours[:len(codes)] = pixels, codes
    return bytes(header) + full.reshape(ROWS // 4, 4, W // 8, 8).transpose(0, 2, 1, 3).tobytes() + colours.tobytes()


def card(right, left):
    """the file: a row for each portrait (who, looks to the left, the small picture's place and size, the sharp one's size and place), then the pictures"""
    rows, body = [], b''
    for looks_left, sharp in enumerate((right, left)):
        small = texture(sharp)
        at = START + len(body)
        rows.append(struct.pack('>8I', HERO, looks_left, at, len(small), sharp.shape[1], sharp.shape[0], at + len(small), 0))
        body += small + sharp.tobytes()
    return (b'WFAC' + struct.pack('>2I', 1, len(rows)) + b''.join(rows)).ljust(START, b'\0') + body
