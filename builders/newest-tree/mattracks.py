"""What a motion does to its materials: the material tracks of Scarlet, Legends: Arceus and Legends: Z-A."""
from fb import T


def _keys(k):
    return sorted((z.sc(0, 'f', 0.0), z.sc(1, 'f', 0.0)) for z in k.vtables(0))


def tracks(d):
    """{material: {parameter: [(frame, value) of each channel]}}, frames, frames a second. The tables are those of the colour
    variants (variants.colour_variants): shape track, its materials, their parameters, the channels"""
    r = T.root(d)
    cfg = r.table(0)
    frames, fps = cfg.sc(1, 'I') or 1, cfg.sc(2, 'I') or 30
    out = {}
    for t in r.vtables(1):
        x = t.table(4) if t.has(4) else None
        if x is None or not x.has(2):
            continue
        for m in x.vtables(2):
            for p in (m.vtables(1) if m.has(1) else []):             # (single numbers: EmissionIntensityLayer4 ...)
                c = p.table(1)
                k = c if c is not None and c.has(0) else None
                try:
                    out.setdefault(m.str(0), {})[p.str(0)] = [_keys(k) if k is not None else []]
                except Exception:
                    pass
            for p in (m.vtables(2) if m.has(2) else []):
                c = p.table(1)
                ch = []
                for q in range(4):
                    k = c.table(q) if c is not None and c.has(q) else None
                    ch.append(_keys(k) if k is not None and k.has(0) else [])
                out.setdefault(m.str(0), {})[p.str(0)] = ch
    return out, frames, fps


def at(ch, f, default=0.0):
    """a channel's value at a frame, straight between its keys"""
    if not ch:
        return default
    a = [k for k in ch if k[0] <= f]
    b = [k for k in ch if k[0] > f]
    if not a:
        return b[0][1]
    if not b:
        return a[-1][1]
    (x, y), (u, v) = a[-1], b[0]
    return y + (v - y) * (f - x) / (u - x)
