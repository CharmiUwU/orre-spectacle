"""The packs of the newest battle models, the table of their sizes and the list of names.

A row of the first edition's pack gets the two models of a folder of the corrected tree. Which folder, says
builders/newest-faces/rows.json; rows.json here has the rows that are missing there ("more"), what is right for single looks (a hit
set by hand, a faint that has to be laid down) and the looks that are not in the tree ("kept"): both Primals have a stage of their own, the
others stay as the first edition has them.

    <dest>/pokemon-newest.bin           species, the looks of the game's own Pokemon, pictures, cries, and all that is no model
    <dest>/pokemon-newest-forms.bin     forms, the giants with a look of their own, Unown's letters
    <dest>/pokemon-scale.txt            how large each look is drawn, and its body as a giant
    <dest>/names.tsv                    the names that moves, species and the rest are looked up by"""
from concurrent.futures import ProcessPoolExecutor, as_completed
import json
import multiprocessing
import os
from pathlib import Path
import runpy
import struct
import sys
import tempfile

HERE = Path(__file__).resolve().parent
BUILDERS = HERE.parent
SEARCH = [str(HERE), *(str(BUILDERS / name) for name in ('newest-faces', 'z-body', 'gmax-models', 'motion')), str(HERE.parents[1])]
sys.path[:0] = SEARCH

import cries
from pack import FACTS, Pack, Writer
from pictures import Pictures
from rows import LETTERS, UNOWN, Rows
import sizes
from tools.common import require, sha

GAMES = 'scarlet', 'za', 'arceus', 'sword', 'sword-base'
PICTURES = 'body', 'body-shiny', 'face', 'face-shiny'
NAMES = {b's\tBONSLY\t413\n': b's\tBONSLY\t466\n', b's\tMUNCHLAX\t414\n': b's\tMUNCHLAX\t474\n'}       # (they led to other species)
LARGEST = 4095 << 20                    # (the engine counts the bytes of a pack with 32 bits)
COUNTS = {'pokemon-newest.bin': {'SPEC': 759, 'LOOK': 386, 'CRYS': 720, 'FFAC': 900, 'FBOX': 381, 'ICON': 759},
          'pokemon-newest-forms.bin': {'FORM': 444, 'FFAC': 35, 'FBOX': 35}}
LINES = 3087                            # of the size table


def start(search):
    """a worker: the modules of this folder and the shared ones"""
    sys.path[:0] = search


def finish_looks(ctx, pool, looks):
    """{name of a look: the file that says what becomes of its models}"""
    from finish import finish
    running = {pool.submit(finish, look, ctx['parts']): name for name, look in looks.items()}
    parts = {}
    for n, job in enumerate(as_completed(running), 1):
        parts[running[job]] = job.result()
        if n % 200 == 0 or n == len(running):
            print('Finished', n, 'of', len(running), 'looks', flush=True)
    return parts


def write_roster(path, ctx, roster, rows, models, pictures):
    """the main pack: everything the first edition's has except the forms"""
    forms = {row[1:] for row in rows.look if row[0] == 'FORM'}
    out = Writer(path, roster.head, len(roster.parts) - 1)
    for tag in roster.parts:
        if tag in ('SPEC', 'LOOK'):
            with out.part(tag):
                for number, _, head, pieces in roster.models(tag):
                    drawn = [pictures.picture(tag, number, 0, kind, old) for kind, old in zip(PICTURES, pieces[2:])]
                    out.row(head, models((tag, number, 0)) + drawn)
                for row in rows.more(tag, roster):
                    out.row(struct.pack('>2H', *row[1:]), models(row))
        elif tag == 'FFAC':
            pictures.write_faces(out, roster, forms)
        elif tag == 'FBOX':
            pictures.write_boxes(out, roster, forms)
        elif tag == 'ICON':
            pictures.write_icons(out, roster)
        elif tag == 'CRYS':
            cries.write(out, roster, ctx)
        elif tag != 'FORM':
            out.whole(tag, roster.part(tag))
    out.close()


def write_forms(path, roster, giants, rows, models, pictures):
    """the add-on pack: the forms, then the giants of the first edition, then Unown's letters"""
    order = [('FORM', number, form) for number, form, _, _ in roster.models('FORM', False)] + rows.more('FORM', roster)
    order += [('FORM', number, form) for number, form, _, _ in giants.models('FORM', False)]
    order += [('FORM', UNOWN, n) for n in LETTERS]
    out = Writer(path, giants.head, len(giants.parts))
    for tag in giants.parts:
        if tag == 'FORM':
            with out.part(tag):
                for row in order:
                    out.row(struct.pack('>2H', *row[1:]), models(row))
        elif tag == 'FFAC':
            pictures.write_faces(out, giants)
        else:
            out.whole(tag, giants.part(tag))
    out.close()


def write_names(old, dest):
    names = old.read_bytes()
    for was, now in NAMES.items():
        require(names.count(was) == 1, 'names.tsv is not the one of the first edition')
        names = names.replace(was, now)
    dest.write_bytes(names)


def check(dest):
    """the packs read back: every row is there and has its models"""
    for name, counts in COUNTS.items():
        require((dest / name).stat().st_size <= LARGEST, f'{name} is too large')
        pack = Pack(dest / name)
        for tag, count in counts.items():
            require(tag in pack.parts and pack.count(tag) == count, f'{name}: part {tag} does not have its {count} rows')
        for tag in counts.keys() & {'SPEC', 'LOOK', 'FORM'}:
            for number, form, _, pieces in pack.models(tag):
                for model in pieces[:2]:
                    require(len(model) > 0x40 and model[:4] == model[0x40:0x44], f'{name}: {tag} {number}:{form} has no model')
    lines = (dest / 'pokemon-scale.txt').read_text(encoding='utf8').count('\n')
    require(lines == LINES, f'pokemon-scale.txt has {lines} lines, not {LINES}')
    other = [name for name, known in json.loads((HERE / 'sums.json').read_text()).items() if sha(dest / name) != known]
    print('Not the same bytes as in 11n: ' + ', '.join(other) if other else 'All four files are the same as in 11n', flush=True)


def build(ctx, dest):
    stages = {name: Path(folder) for name, folder in ctx['stages'].items()}
    os.environ.update({'ROM_' + game: ctx[game] for game in GAMES}, SWORD_BIN=str(Path(ctx['sword']) / 'bin'))
    os.environ.update(dict.fromkeys(('OMP_NUM_THREADS', 'OPENBLAS_NUM_THREADS', 'VECLIB_MAXIMUM_THREADS'), '1'))
    roster, giants = Pack(stages['11g-roster'] / 'expansion-mega7-v2-bounds-ash3.bin'), Pack(stages['11g-max'] / 'gigantamax-3.bin')
    rows = Rows()
    looks = rows.looks(roster, giants, stages['newest-corrections'] / 'tree', stages['newest-primals'], stages['newest-giants'])
    pictures = Pictures(stages['newest-faces'] / 'faces', lambda number, form: ('FORM', number, form) in rows.folder)
    species = {number: head[8 + FACTS:][:2 * struct.unpack_from('>H', head, 4)[0]].decode('utf-16-be').title()
               for number, _, head, _ in roster.models('SPEC', False)}
    dest.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ctx['work'], prefix='roster-') as tools:
        runpy.run_path(str(BUILDERS / 'gmax-models/build.py'))['compile_tools'](ctx, Path(tools))
        from finish import finished, stand                  # (modules that look for the games and the tools when they are loaded)
        with ProcessPoolExecutor(max_workers=int(ctx['jobs']), mp_context=multiprocessing.get_context('spawn'),
                                 initializer=start, initargs=(SEARCH,)) as pool:
            parts = finish_looks(ctx, pool, looks)
            table = sizes.table(pool, rows, {name: stand(part) for name, part in parts.items()}, species)
    (dest / 'pokemon-scale.txt').write_text(table, encoding='utf8')

    def models(row):
        name = rows.look[row]
        return finished(looks[name], parts[name])
    print('Writing the packs', flush=True)
    write_roster(dest / 'pokemon-newest.bin', ctx, roster, rows, models, pictures)
    write_forms(dest / 'pokemon-newest-forms.bin', roster, giants, rows, models, pictures)
    write_names(stages['11g-roster'] / 'names.tsv', dest / 'names.tsv')
    check(dest)


if __name__ == '__main__':
    context = json.loads(Path(sys.argv[1]).read_text(encoding='utf8'))
    build(context, Path(context['dest']))
