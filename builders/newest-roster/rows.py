"""Which look belongs to which row of the packs. A row is (part, number, form): ('SPEC', 413, 0) or ('FORM', 6, 1)."""
import json
from pathlib import Path

from tools.common import require

BUILDERS = Path(__file__).resolve().parents[1]
PARTS = 'SPEC', 'LOOK', 'FORM'
GAMES = 'scarlet', 'za', 'arceus', 'sword'
MODELS = 'model.pkx', 'model-shiny.pkx'
UNOWN, LETTERS = 201, range(1, 28)      # from B to Z, then ! and ?
GIANT = 112                             # (the form number of a giant with a look of its own; 113 for the second one of a species)


def _read(name):
    return json.loads((BUILDERS / name).read_text(encoding='utf8'))


def _row(text):
    tag, row, form = f'{text}:0'.split(':')[:3]
    return tag, int(row), int(form)


class Rows:
    def __init__(self):
        own, pictured, looks = map(_read, ('newest-roster/rows.json', 'newest-faces/rows.json', 'newest-tree/looks.json'))
        self.folder = {_row(f'{tag}:{row}'): folder for rows in (pictured, own['more']) for tag in PARTS
                       for row, folder in rows.get(tag, {}).items()}
        self.folder.update({('FORM', UNOWN, n): f'form/{UNOWN}-{n}' for n in LETTERS})
        self.kept = {_row(row): folder for row, folder in own['kept'].items()}
        self.hits, self.settle = own['hits'], own['settle']
        # where a look's clips are; the looks from Ultra Sun have no marks in theirs
        self.clips = {row['sub']: [row['game'], row['model']] for row in looks if row['game'] in GAMES}
        self.clips.update({f'form/{UNOWN}-{n}': ['arceus', f'pm{UNOWN:04d}_{11 + n}_00'] for n in LETTERS})
        self.look = {}                                              # row -> name of its look

    def number(self, row):
        """(number in the National Pokedex, form, is it a female's look?) of a row's look"""
        kind, number = (self.folder.get(row) or self.kept[row]).split('/')
        national, _, form = number.partition('-')
        return int(national), int(form or 0), int(kind == 'female')

    def looks(self, roster, giants, tree, primals, own_giants):
        """{name: what is to be done to a look}. Its models are two files, or the pieces of the pack that it keeps"""
        looks = {}

        def files(folder):
            paths = [str(folder / name) for name in MODELS]
            require(all(Path(path).is_file() for path in paths), f'No models in {folder}')
            return paths
        for row, folder in self.folder.items():
            self.look[row] = folder
            if folder not in looks:
                looks[folder] = dict(models=files(tree / folder), hits=self.hits.get(folder, {}), clips=self.clips.get(folder))
                if folder in self.settle:
                    looks[folder]['settle'] = self.settle[folder]
        for tag in PARTS:
            for number, form, _, pieces in roster.models(tag):
                row = tag, number, form
                if row not in self.folder:
                    require(row in self.kept, f'No look for {tag} {number}:{form}')
                    self.look[row] = name = '%s:%d:%d' % row
                    own = primals / f'{number}-{form}'
                    looks[name] = dict(models=files(own) if tag == 'FORM' and own.is_dir() else pieces[:2], hits=self.hits.get(name, {}), clips=None)
        for number, form, _, _ in giants.models('FORM', False):
            self.look['FORM', number, form] = name = f'giant {number}:{form}'
            looks[name] = dict(models=files(own_giants / f'{number}-{form}'), giant=True)
        require(set(looks) >= {*self.hits, *self.settle}, 'rows.json changes a look that is in no row')
        return looks

    def more(self, tag, roster):
        """rows that the first edition's pack does not have, without Unown's letters and the giants"""
        there = {(tag, number, form) for number, form, _, _ in roster.models(tag, False)}
        return sorted(row for row in self.folder if row[0] == tag and row not in there and row[1] != UNOWN)
