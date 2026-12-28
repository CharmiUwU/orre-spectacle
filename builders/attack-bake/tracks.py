"""The camera tracks of a script in the pack's form (three rows a tick), with the choice of conditions for the newer moves."""
import script
from camera_tracks import cameras, events

HOLDS = {'side': (1, 4), 'c6': (67,), 'c5': (65,), 'c12': (61,), 'c8': (101, 103), 'variant': (214,), 'c27': (214,)}
SIZES = ((2, 63), (3, 62))              # the kind of a track and the size of the target it is for: normal, giant


class Choice:
    """which camera commands of one script play; the values mean what attack-classic's choice.py says of them

    c0   1 and 7, else the first of 6, 4, 2 that the script has at all
    c23  173 where the script has it for this size of the target, else 170 for a normal target and 172 for a giant"""

    def __init__(self, records):
        kinds = {r.opts[0] for r in records}
        self.battle = (1, 7) if kinds & {1, 7} else next(((v,) for v in (6, 4, 2) if v in kinds), (1,))
        conditions = [script.cond(r) for r in records]
        self.sizes = {c['target_size'] for c in conditions if c.get('c23') == 173 and 'target_size' in c}

    def want(self, record, size, name=None):
        c = script.cond(record)
        view = 173 if size in self.sizes else 170 if size == 63 else 172
        return (c.get('c0', 0) in (0, *self.battle) and c.get('target_size', size) == size and c.get('c23', view) == view and
                all(c[k] in values for k, values in HOLDS.items() if k in c))


def tracks(key, parts):
    """[(name, rows, number of rows, kind)] of a key; parts: [(script, the tick it begins at)]"""
    out = []
    for kind, size in SIZES:
        found = [e for name, at in parts for e in events([(name, at)], size, Choice(script.load(name).records))]
        if found:
            rows, count = cameras._track(sorted(found, key=lambda e: e[0]))
            out.append(('%s@%d' % (key, size), rows, count, kind))
    return out
