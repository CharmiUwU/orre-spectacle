"""A hurt motion that is not a fall.

Sword has no faint for Roggenrola, Kabuto and Wishiwashi's School Form; the reader gives them the hurt clip for it, the very
same object. The ground module makes a new faint and puts it in the place of every motion that is this object, so the hurt
motion became the fall too: hit, they fell over and lay there until the next idle. Here the faint gets a copy of the clip
before the model comes to that module. All other looks have no such pair and pass as they are.
"""


def apart(motions):
    """the model's motions, or a copy in which the faint is a clip of its own where it was the same object as another
    kind's"""
    other = {id(m) for k, v in motions.items() if k != 'faint' for _n, m in v}
    faint = motions.get('faint') or []
    if not any(id(m) in other for _n, m in faint): return motions
    return dict(motions, faint=[(n, dict(m) if id(m) in other else m) for n, m in faint])


def install():
    import switch2pkx as S
    pair = S.convert_pair
    def convert_pair(model, *a, **k):
        own = apart(model['motions'])
        return pair(model if own is model['motions'] else dict(model, motions=own), *a, **k)
    S.convert_pair = convert_pair
