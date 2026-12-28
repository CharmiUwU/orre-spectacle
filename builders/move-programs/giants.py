"""gen8_dmxaura_data.inc: when the Max Moves' scripts take a giant's clouds, storm, lightning and light away, and how large each light is."""
from collections import Counter
import re

from fb import T
from gfpak import GFPak
from scripts import MAX_ORDER

SWITCH = 38         # words: who, parts, on, at once


def events(scripts):
    """[(keys, text)]: the moves with the same script side by side"""
    texts = {}
    for key in MAX_ORDER:
        rows = ['%d:%d/%d%s%s' % (r.a, r.whole(0), r.whole(1), '+' if r.whole(2) else '-', '!' if r.whole(3) else '')
                for r in scripts.load(scripts.maxes[key]) if r.c == SWITCH]
        if rows:
            texts.setdefault(' '.join(dict.fromkeys(rows)), []).append(key)
    return [(keys, text) for text, keys in texts.items()]


def lights(sword):
    """(usual size, {size: national numbers}) in hundredths, from the settings each Pokemon has as a giant"""
    sizes = {}
    for path in (sword / 'bin/archive/gpokemon').glob('pm????_00.gfpak'):
        pack = GFPak(path)
        data = next(d for d in map(pack.read_index, range(len(pack.hashes))) if d[:4] != b'BNSH')
        size = T.root(data).sc(11, 'f')
        if size:
            sizes[int(re.match(r'pm(\d{4})', path.name)[1])] = round(size * 100)
    usual = Counter(sizes.values()).most_common(1)[0][0]
    groups = {}
    for n in sorted(sizes):
        if sizes[n] != usual:
            groups.setdefault(sizes[n], []).append(n)
    return usual, groups


def table(scripts, sword):
    """the header's text, how many kinds of scripts it has and how many giants with a light of another size than usual"""
    says = events(scripts)
    usual, groups = lights(sword)
    lines = ["/* Command 38 of the Max Moves' scripts: tick:who/parts, + on or - off, ! at once (who: 0 the user, 1 the target; parts: 0 all,",
             ' * 1 the clouds, 2 the storm, 4 the lightning, 8 the light). */',
             'static const struct { const char *keys, *says; } dxa_scripts[] = {',
             *('    { " %s ",\n      "%s" },' % (' '.join(keys), text) for keys, text in says), '};',
             "/* the light's size by national number, where it is not %d */" % usual,
             'static const char dxa_lights[] =',
             *('    "%d:%s;"' % (size, ','.join(map(str, groups[size]))) for size in sorted(groups))]
    return '\n'.join(lines) + ';\n', len(says), sum(map(len, groups.values()))
