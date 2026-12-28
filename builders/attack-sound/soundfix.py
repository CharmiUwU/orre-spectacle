"""Level and endings of the finished sound file of the moves. Only samples change; the list, the lengths and all other sounds stay as they are.

Level: Sword's moves and common effects lie about 8 dB under the moves of the other games and under the game's own sounds. They all get
one gain, so that Sword's differences between its moves stay. Where the peak of a move would pass -1 dBFS its gain is smaller, the same
for both sides and all parts of the move.

Endings: a mix that stops at its script's last tick while it is still loud was cut there, which is heard as chopped off. It gets a fade
of 15 ticks. A sound that sets in during these ticks keeps its onset: the fade then starts after it."""
from collections import defaultdict
from pathlib import Path

import numpy as np

from movefiles import RATE, SWORD, read_sounds, read_table, text
from tools.common import clone, require

TICK = RATE / 60
GAIN = 8.                               # dB
CEILING = 10 ** (-1 / 20)
FADE = 15                               # ticks
Z_EARLY = (RATE + 29) // 30 + 160       # the game stops the sound of a Z-Move this many samples early


def response(b, a, w):
    """how strongly a filter of second order passes the frequencies w"""
    z = np.exp(-1j * w)
    return np.abs((b[0] + b[1] * z + b[2] * z * z) / (a[0] + a[1] * z + a[2] * z * z))


def weighted(x):
    """the samples as the ear weights them (K-weighting of ITU-R BS.1770, worked out for 32 kHz)"""
    n = 1 << int(np.ceil(np.log2(len(x) + 4096)))
    w = 2 * np.pi * np.arange(n // 2 + 1) / n
    f, G, Q = 1681.974450955533, 3.999843853973347, 0.7071752369554196
    K = np.tan(np.pi * f / RATE)
    H = 10 ** (G / 20)
    B = H ** 0.4996667741545416
    d = 1 + K / Q + K * K
    h = response([(H + B * K / Q + K * K) / d, 2 * (K * K - H) / d, (H - B * K / Q + K * K) / d], [1, 2 * (K * K - 1) / d, (1 - K / Q + K * K) / d], w)
    f, Q = 38.13547087602444, 0.5003270373238773
    K = np.tan(np.pi * f / RATE)
    d = 1 + K / Q + K * K
    h = h * response([1, -2, 1], [1, 2 * (K * K - 1) / d, (1 - K / Q + K * K) / d], w)
    return np.fft.irfft(np.fft.rfft(x, n, axis=0) * h[:, None], n, axis=0)[:len(x)]


def lufs(power):
    return -0.691 + 10 * np.log10(np.maximum(power, 1e-15))


def loudness(k):
    """(gated loudness, loudest 400 ms) of weighted samples, LUFS"""
    total = np.concatenate([[0], np.cumsum((k * k).sum(1))])
    window = min(12800, len(k))
    start = np.arange(0, len(k) - window + 1, 320)
    blocks = (total[start + window] - total[start]) / window
    gated = blocks[::10]
    gated = gated[lufs(gated) > -70]
    if not len(gated):
        return -120., float(lufs(blocks.max()))
    return float(lufs(gated[lufs(gated) > lufs(gated.mean()) - 10].mean())), float(lufs(blocks.max()))


def ending(x, end):
    """(first sample, ticks) of the fade that a mix needs, None if it needs none; end: the last sample that is heard"""
    part = lambda first, last: slice(max(0, end - int(first * TICK)), end - int(last * TICK))       # ticks before the end
    if end < 40 * TICK or lufs(float((x[part(6, 3)] ** 2).sum(1).mean())) < -40:
        return None
    k = weighted(x)
    level = lambda span: lufs((k[span] ** 2).sum(1).mean())
    last, before, top = level(part(6, 3)), level(part(18, 15)), loudness(k)[1]
    if last <= -31 or top - last >= 15 or before - last >= 8:       # quiet, or dying away by itself
        return None
    power = (k[:end] ** 2).sum(1)
    count = int(end // 533)
    ticks = power[end - count * 533:end].reshape(count, 533).mean(1)
    onset = None
    for i in range(count - 1 - FADE - 2, count - 6):
        if lufs(ticks[i:i + 3].mean()) - lufs(ticks[i - 5:i].mean()) >= 6 and lufs(ticks[i:i + 3].mean()) > top - 10:
            onset = i
    fade = FADE if onset is None else max(8, min(FADE, count - onset - 4))
    return end - int(fade * TICK), fade


def fix(source, out, table):
    """writes the sound file `source` with the right level and endings to `out`; table: says which game each move is from"""
    rows = {text(r[2]): r for r in read_table(table)[0]}
    runs = {}                                       # (offset, count) of samples: who plays them, both sides may share them
    for key, side, _, ticks, _, offset, count, *_ in read_sounds(source):
        runs.setdefault((offset, count), []).append((text(key), side, ticks))
    order = sorted(runs)
    require(all(a[0] + 4 * a[1] <= b[0] for a, b in zip(order, order[1:])), 'Two sounds overlap')
    sword = lambda key: key.startswith('common-') or key in rows and rows[key][7] == SWORD
    family = lambda key: 'move-%d' % (rows[key][0] % 10000) if key in rows else key         # a move and its other forms

    with open(source, 'rb') as stream:
        def read(run):
            stream.seek(run[0])
            return np.frombuffer(stream.read(4 * run[1]), '<i2').reshape(-1, 2).astype(np.float32) / 32768

        peak, loud, fades = defaultdict(float), {True: [], False: []}, {}
        for run, users in runs.items():
            key, side, ticks = users[0]
            require(len({sword(k) for k, _, _ in users}) == 1, f'{key} shares its sound with a move of another game')
            x = read(run)
            if key in rows and side == 0:
                loud[sword(key)].append(loudness(weighted(x))[0])
            if sword(key):
                for k, _, _ in users:
                    peak[family(k)] = max(peak[family(k)], float(np.abs(x).max()))
            if abs(run[1] - round(ticks * TICK)) <= 1:          # a longer one has a tail of its own after the script
                fade = ending(x, run[1] - (Z_EARLY if key.startswith('z-') else 0))
                if fade:
                    fades[run] = fade
        require(np.median(loud[False]) - np.median(loud[True]) >= 4, "Sword's moves are as loud as the others already")
        gains = {run: min(GAIN, *[20 * np.log10(CEILING / peak[family(k)]) for k, _, _ in users]) for run, users in runs.items() if sword(users[0][0])}
        gains = {run: gain for run, gain in gains.items() if abs(gain) >= .05}

        clone(Path(source), Path(out))
        with open(out, 'r+b') as target:
            for run in runs:
                if run not in gains and run not in fades:
                    continue
                y = read(run).astype(np.float64) * 10 ** (gains.get(run, 0.) / 20)
                if run in fades:
                    start, ticks = fades[run]
                    end = start + int(ticks * TICK)
                    y[start:end] *= (np.cos(np.linspace(0, np.pi / 2, end - start)) ** 2)[:, None]
                    y[end:] = 0
                y = np.rint(y * 32768)
                require(np.abs(y).max() <= 32767, f'{runs[run][0][0]} would clip')
                target.seek(run[0])
                target.write(y.astype('<i2').tobytes())
    print(f"Level: {len(gains)} of Sword's sounds louder. Endings: {len({key for run in fades for key, _, _ in runs[run]})} moves fade out", flush=True)
