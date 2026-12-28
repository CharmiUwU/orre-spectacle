"""The games' own marks in their attack clips: beside each clip lies a list of events, and one of them is 'the blow lands, or
the shot leaves, now'."""
import os
from pathlib import Path

import gfpak
import sword
import trinity
import trpfs
from fb import T

NOW = 'pokemon_effectstart', 'pokemon_effect_start'
PLACE = {'scarlet': 'pokemon/data', 'za': 'ik_pokemon/data'}
SPARE = {'physical': 'special', 'special': 'physical', 'damage': 'roar', 'faint': 'damage', 'idle': 'land'}
FIRST = {'idle': 0, 'physical': 8, 'special': 12, 'damage': 16, 'faint': 17, 'roar': 2}       # the converter's numbers of its motions
BLOW, BLOW2, SHOT, SHOT2 = (8, 9, 12, 0), (9, 8, 12, 0), (12, 13, 8, 0), (13, 12, 8, 0)
SECTIONS = {1: SHOT, 2: BLOW, 3: BLOW2, 4: BLOW, 5: BLOW2, 6: SHOT, 7: BLOW, 12: SHOT2, 13: SHOT, 15: BLOW}
_open = {}


def _archive(model):
    """Sword's archive of a model, the update's where it has one"""
    for game in ('sword', 'sword-base'):
        path = Path(os.environ['ROM_' + game]) / 'bin/archive/pokemon' / (model + '.gfpak')
        if path.exists():
            return gfpak.GFPak(path)
    raise ValueError('Sword has no ' + model)


def _files(game):
    if game not in _open:
        _open[game] = trpfs.FS(os.path.join(os.environ['ROM_' + game], 'arc'))
    return _open[game]


class Clips:
    """one model's clips, under the names the converter uses"""
    def __init__(self, game, model):
        self.game, self.model, self.ending = game, model, '.tranm'
        if game == 'sword':
            self.files, self.folder, self.ending = _archive(model), f'bin/pokemon/{model}/anm/', '.gfbanm'
        elif game == 'arceus':
            self.files = gfpak.GFPak(Path(os.environ['ROM_arceus']) / 'bin/archive/pokemon' / (model + '.gfpak'))
            self.folder = f'bin/pokemon/{model[:6]}/{model}/anm/'
        else:
            self.files, self.folder = _files(game), f'{PLACE[game]}/{model[:6]}/{model}/'
        self.known = self.files.index if game in ('sword', 'arceus') else self.files.file_pack

    def has(self, name):
        return gfpak.fnv1a64(f'{self.folder}{self.model}_{name}{self.ending}') in self.known

    def names(self):
        """{kind: clips} as the converter picks them; a clip in several pieces is written a+b+c"""
        if self.game == 'sword':
            own = {k: [n for n in names if self.has(n)] for k, names in sword.BATTLE.items()}
            own = {k: names for k, names in own.items() if names}
            for kind in ('idle', 'physical', 'special', 'damage', 'faint'):
                if kind not in own and SPARE[kind] in own:
                    own[kind] = own[SPARE[kind]][:1]
            return own

        def fights(stance):
            return any(self.has(stance + n) for n in ('400_attack01', '410_attack02'))
        table = trinity.BATTLE
        if not fights('00') and not fights('20'):
            stance = next((p for p in ('10', '30') if fights(p)), None)
            if stance:
                table = {k: ['+'.join(stance + x[2:] for x in n.split('+')) for n in names if n.startswith('00')]
                         for k, names in table.items()}
        own = {}
        for kind, names in table.items():
            found = [n for n in names if all(self.has(x) for x in n.split('+')[:2])]
            if not found:
                found = [p + n for n in trinity.FALLBACK.get(kind, []) for p in trinity.PREFIXES if self.has(p + n)][:1]
            if found:
                own[kind] = found
        idle = own.get('idle')
        if idle and idle[0][:2].isdigit():
            stance = idle[0][:2]
            stances = {n[:2] for k in ('physical', 'special') for n in own.get(k, [])}
            if stance not in stances:
                stance = next((p for p in ('00', '20', '10', '30') if p in stances and any(n.startswith(p) for n in idle)), stance)
            own = {k: [n for n in names if n.startswith(stance)] or names for k, names in own.items()}
        return own

    def sections(self):
        """{attack section: its clip}"""
        at = {FIRST[kind] + i: n for kind, names in self.names().items() if kind in FIRST
              for i, n in enumerate(names[:{'idle': 2, 'physical': 4, 'special': 4}.get(kind, 1)])}
        return {s: next((at[i] for i in order if i in at), None) for s, order in SECTIONS.items()}

    def marks(self, clip):
        """(last frame, the frames of the marks) of a clip at 30 frames a second"""
        end, found = 0, set()
        for piece in clip.split('+'):
            data = self.files.read(f'{self.folder}{self.model}_{piece}{self.ending}')
            if not data:
                continue
            root = T.root(data)
            info = root.table(0)
            frames, step = info.sc(1, 'I'), (info.sc(2, 'I') or 30) / 30
            last, start = max(1, int((frames - 1) / step) + 1) - 1, end + (1 if end else 0)
            if self.game == 'sword':
                rows = [(e.str(0), e.sc(1, 'I'), e.vtables(3)) for e in (root.table(4).vtables(0) if root.has(4) else [])]
            else:
                data = self.files.read(f'{self.folder}{self.model}_{piece}.traef')
                rows = [(e.str(1), e.sc(2, 'I'), e.vtables(4)) for e in (T.root(data).vtables(0) if data else [])]
            for name, frame, given in rows:
                if name == 'Pokemon/EffectStart' or says_now(given):
                    found.add(round(start + frame / step, 2))
            end = start + last
        return end, sorted(found)


def says_now(given):
    """does an event's list of parameters set the trigger of the blow?"""
    texts = {}
    for p in given:
        value = p.table(2)
        texts[p.str(0)] = value.str(0) if value is not None and p.sc(1, 'B') == 4 else None
    return str(texts.get('ParameterName', texts.get('TriggerParticle'))).lower() in NOW
