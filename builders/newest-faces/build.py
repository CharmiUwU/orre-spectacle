"""The pictures of the new models, drawn from the models themselves: portraits, whole pictures and box icons as the packs take them (faces/), the same four
times as large for the game's sharp set (portraits.bin), and the hero's face on the result screen (result-faces.bin)."""
import functools
import hashlib
import json
from multiprocessing import get_context
import os
from pathlib import Path
import struct
import sys
import zipfile

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), *(str(HERE.parent / name) for name in ('newest-corrections', 'z-body')), str(HERE.parents[1])]
from tools.common import files, require, sha, write_json

import disc
import gx
import hero
import look3d
from pack import Pack
import portraits
import raster

KINDS = 'body', 'body-shiny', 'face', 'icon', 'icon-shiny'
PLACES = {'SPEC': ('SPEC', 'SPEC', 'SPEC', 'ICON', 'ICON'), 'FORM': ('FBOX', 'FBOX', 'FFAC', 'FBOX', 'FBOX'), 'LOOK': ('',) * 5}      # where a pack has it
BYTES = {'face': 14912, 'body': 16512, 'body-shiny': 16512}
MODELS = 'model.pkx', 'model-shiny.pkx'
FIRST = {'11g-roster': 'expansion-mega7-v2-bounds-ash3.bin', '11g-max': 'gigantamax-3.bin'}      # the first edition's packs
# looks that keep the first edition's model: drawn from that
KEPT = ('SPEC', 774, 0), ('SPEC', 775, 0), ('FORM', 684, 1), ('FORM', 884, 3), ('FORM', 887, 1)
# portraits set by hand: of both Primals, and of three Megas from the first edition's models; the Gigantamax forms whose portraits show the first edition's model
PRIMALS = (404, 1), (405, 1)
BY_HAND = (*PRIMALS, (766, 2), (1058, 2), (1058, 3))
FIRST_GIANTS = 9, 595, 914, 921, 922, 964
LETTERS = 'bcdefghijklmnopqrstuvwxyz', 'ex', 'qu'       # Unown's forms 1 to 27, as the disc calls them
DEOXYS = {'form/386-1': 'atk', 'form/386-2': 'def', 'form/386-3': 'sp'}
DRAWING = ('newest-faces', ('raster.c', 'raster.py', 'look.py', 'framing.py', 'gx.py', 'portraits.py')), \
    ('newest-corrections', ('hsdpose.py', 'look3d.py', 'softdraw.c')), ('z-body', ('hsd_read.py', 'model.py', 'measure.py'))
COUNTS = {'index.json': 4852, 'extra/index.json': 2724, 'more/index.json': 40}
SHARP = 4845
# the files of 11n. Some models were corrected after its pictures had been drawn, so those pictures come out a little different
KNOWN = {'faces': '29925f0833a36dfd8c007ad2fda39d1c13261d046a0cb22b560c36da818a7419',
         'portraits.bin': 'a523a0ea8f2560962750c10edf11150b0de9175c8152ed7e5211eaa97fb04c2b',
         'result-faces.bin': 'c51fe5c052e48b9fb157b4badb1f76e3aa3aae696a33abf020d07573a5dabc3d'}


@functools.cache
def table(name):
    return json.loads((HERE / name).read_text(encoding='utf8'))


def settings(look):
    """what is set by hand for a look; a female one is seen as the male one is"""
    frames = table('frames.json')
    own = frames.get(look, frames.get(look.replace('female/', 'base/'), {}))
    return frames[own] if isinstance(own, str) else own


def part(folder, code, job):
    """all files of one look in one archive, named after everything they depend on; an archive that is there is used as it is"""
    look, how, models, both_ways = job
    try:
        models = [m if isinstance(m, bytes) else m.read_bytes() for m in models]
        eyes, options = table('eyes.json').get(look, ''), settings(look)
        digest = hashlib.sha256(json.dumps([code, how, both_ways, eyes, options], sort_keys=True).encode())
        for m in models:
            digest.update(hashlib.sha256(m).digest())
        path = folder / (digest.hexdigest()[:24] + '.zip')
        if not path.is_file():
            new = path.with_suffix('.%d' % os.getpid())
            with zipfile.ZipFile(new, 'w') as out:
                for name, data in portraits.draw(how, models, eyes, options, both_ways).items():
                    out.writestr(name, data)
            os.replace(new, path)
        return look, path
    except Exception as error:
        raise RuntimeError(f'No pictures of {look}: {error!r}') from error


def take(path, name):
    with zipfile.ZipFile(path) as file:
        return file.read(name)


def facts(path):
    return json.loads(take(path, 'facts'))


def numbers(key):
    return tuple(map(int, key.split(':'))) if ':' in key else (int(key), 0)


def rows():
    """[(tag, species, form, look)] of all rows that show a new model"""
    return sorted((tag, *numbers(key), look) for tag in ('SPEC', 'LOOK', 'FORM') for key, look in table('rows.json')[tag].items())


def first_pack(ctx, stage):
    path = Path(ctx['stages'][stage]) / FIRST[stage]
    require(path.is_file(), f'{path.name} is missing: {stage} has to be built first')
    return Pack(path)


def first_edition(pack):
    """({(tag, species, form): [model, shiny model]} of the looks that are drawn from it, {(part, species, form, kind): size of the picture it has}, the small
    faces that the looks which keep their model have there)"""
    models, sizes, faces = {}, {}, {}
    wanted = {*KEPT, *(('FORM', *row) for row in BY_HAND if row not in PRIMALS)}
    for tag in ('SPEC', 'FORM'):
        for row, form, _, pieces in pack.models(tag):
            if (tag, row, form) in wanted:
                models[tag, row, form] = pieces[:2]
            if tag == 'SPEC':
                sizes.update({('SPEC', row, 0, kind): len(piece) for kind, piece in zip(KINDS, pieces[2:5])})
                faces[tag, row, 0] = pieces[4]
    for row, form, _, face in pack.faces():
        sizes['FFAC', row, form, 'face'], faces['FORM', row, form] = len(face), face
    for row, form, bodies, _, icons in pack.boxes():
        sizes.update({('FBOX', row, form, kind): len(piece) for kind, piece in zip(KINDS[:2] + KINDS[3:], bodies + icons)})
    for row, _, icons in pack.icons():
        sizes.update({('ICON', row, 0, kind): len(piece) for kind, piece in zip(KINDS[3:], icons)})
    return models, sizes, {key: faces[key] for key in KEPT if key in faces}


def giants(ctx):
    """{(species, form): both models}"""
    older = {(row, form): pieces for row, form, _, pieces in first_pack(ctx, '11g-max').models('FORM')}
    folder = Path(ctx['stages']['newest-giants'])
    return {key: older[key][:2] if key[0] in FIRST_GIANTS else [folder / ('%d-%d' % key) / m for m in MODELS] for key in older}


def everything(ctx, pictures, older, species):
    """the list of looks to draw: (name, how, both models, does its portrait on the disc also look to the right?)"""
    tree = Path(ctx['stages']['newest-corrections']) / 'tree'
    wide = {look for tag, row, _, look in rows() if tag == 'LOOK' and pictures.faces[species[row][0]][0] == 84}
    jobs = [(look, 'look', [tree / look / m for m in MODELS], look in wide) for look in sorted({row[3] for row in rows()})]
    for k, letter in enumerate(letters(), 1):
        look = f'form/201-{k}'
        jobs.append((look, 'letter', [tree / look / m for m in MODELS], pictures.faces['face201' + letter][0] == 84))
    jobs += [('giant/%d-%d' % key, 'giant', models, False) for key, models in giants(ctx).items()]
    primals = Path(ctx['stages']['newest-primals'])
    jobs += [('by-hand/%d-%d' % row, 'by hand', [primals / ('%d-%d' % row) / m for m in MODELS] if row in PRIMALS else older['FORM', *row], False)
             for row in BY_HAND]
    jobs += [('kept/%s-%d-%d' % key, 'face', older[key], False) for key in KEPT]
    jobs.append(('shadow-lugia', 'shadow', [pictures.member('pkx_darklugia.fsys')], False))
    missing = sorted({job[0] for job in jobs for m in job[2] if not isinstance(m, bytes) and not m.is_file()})
    require(not missing, f'{len(missing)} looks have no model, the first ones: ' + ', '.join(missing[:8]))
    return jobs


def letters():
    return [*LETTERS[0], *LETTERS[1:]]


def draw_all(ctx, jobs):
    """{look: its archive}"""
    code = hashlib.sha256(''.join(sha(HERE.parent / folder / name) for folder, names in DRAWING for name in names).encode()).hexdigest()
    tools, looks, made = Path(ctx['parts']) / code[:16], Path(ctx['parts']) / 'looks', {}
    library = raster.prepare(tools)
    raster.load(library)
    look3d.prepare(tools)
    looks.mkdir(exist_ok=True)
    print(len(jobs), 'looks to draw', flush=True)
    with get_context('spawn').Pool(int(ctx['jobs']), raster.load, (library,)) as pool:
        for look, path in pool.imap_unordered(functools.partial(part, looks, code), jobs, chunksize=4):
            made[look] = path
            if len(made) % 300 == 0:
                print(len(made), 'looks drawn', flush=True)
    for path in set(looks.iterdir()) - set(made.values()):      # from an earlier version of a model or of this builder
        path.unlink()
    return made


class Lists:
    """the small pictures: a file each, and the lists that say which row of a pack they belong to"""

    def __init__(self, folder, made):
        self.folder, self.made, self.lists = folder, made, {name: [] for name in COUNTS}

    def add(self, name, tag, species, form, kind, place, look, today, why=None):
        path = self.made[look]
        known, data = facts(path), take(path, kind)
        file = Path(name).parent / f'{tag}-{species}-{form}-{kind}.bin'
        row = dict(tag=tag, id=species, form=form, kind=kind, file=file.name, bytes=len(data), chunk=place, look=look, today=today)
        if why:
            row['why'] = why
        if kind.startswith('icon'):
            row.update(w=known['size'][0], h=known['size'][1], format='CI8, RGB5A3 palette')
        else:
            side = portraits.FACE if kind == 'face' else portraits.BODY
            row.update(w=side, h=side * (1 + (kind == 'face')), format='RGBA8')
        if kind in known['names'] and (tag != 'LOOK' or kind == 'face'):
            row['hd'] = ('face/' if kind == 'face' else 'box/') + known['names'][kind]
        (self.folder / file).parent.mkdir(parents=True, exist_ok=True)
        (self.folder / file).write_bytes(data)
        self.lists[name].append(row)

    def fill(self, sizes, kept):
        apart, added = [{numbers(key) for key in table('rows.json')[name]} for name in ('APART', 'ADDED')]
        for tag, species, form, look in rows():
            for kind, place in zip(KINDS, PLACES[tag]):
                today, special = sizes.get((place, species, form, kind), 0), tag == 'FORM' and (species, form)
                if special in apart:
                    self.add('extra/index.json', tag, species, form, kind, place, look, today, 'Mega converted apart: only with its new model')
                elif tag == 'LOOK':
                    self.add('extra/index.json', tag, species, form, kind, place, look, today, 'the engine takes this one from the disc')
                elif today or special in added:
                    self.add('index.json', tag, species, form, kind, place, look, today)
                else:
                    self.add('extra/index.json', tag, species, form, kind, place, look, today, "no picture in today's pack")
        for key in KEPT:
            if key not in kept:
                self.add('extra/index.json', *key, 'face', 'FFAC', 'kept/%s-%d-%d' % key, 0, "keeps today's model: drawn from it")
        for look in self.made:
            kind, _, key = look.partition('/')
            if kind in ('giant', 'by-hand'):
                self.add('more/index.json', 'FORM', *map(int, key.split('-')), 'face', 'FFAC', look, BYTES['face'], 'takes the place of every other one')

    def close(self):
        for name, found in self.lists.items():
            found.sort(key=lambda row: (row['tag'], row['id'], row['form'], row['kind']))
            write_json(self.folder / name, found)


def sharp(made, pictures, species, kept):
    """{name of a sharp picture: (the archive that has it, its name there)}: under the names of the packs' small pictures and of the disc's own"""
    out = {}

    def add(name, look, kind):
        out.setdefault(name, (made[look], 'sharp-' + kind))
    for tag, row, _, look in rows():
        names = facts(made[look])['names']
        add(names['face'], look, 'face')
        if tag == 'LOOK':
            face, normal, shiny = species[row]
            add(pictures.faces[face][2], look, 'both' if pictures.faces[face][0] == 84 else 'face')
            add(pictures.icons[normal][2], look, 'icon')
            add(pictures.icons[shiny][2], look, 'icon-shiny')
        else:
            add(names['icon'], look, 'icon')
            add(names['icon-shiny'], look, 'icon-shiny')
    own = [(f'form/201-{k}', 'face201' + letter, 'unknown_' + letter) for k, letter in enumerate(letters(), 1)]
    own += [(look, 'face410' + end, 'deoxys_' + end) for look, end in DEOXYS.items()]
    for look, face, icon in own:
        add(pictures.faces[face][2], look, 'both' if pictures.faces[face][0] == 84 else 'face')
        add(pictures.icons[icon][2], look, 'icon')
        add(pictures.icons[icon + '_c'][2], look, 'icon-shiny')
    add(pictures.faces['face249dark'][2], 'shadow-lugia', 'face')
    add(pictures.icons['darklugia'][2], 'shadow-lugia', 'icon')
    for look, path in made.items():
        if look.startswith(('giant/', 'by-hand/')):
            add(facts(path)['names']['face'], look, 'face')
    for key in KEPT:
        look = 'kept/%s-%d-%d' % key
        add(gx.face_name(kept[key]) if key in kept else facts(made[look])['names']['face'], look, 'face')
    return out


def write_sharp(path, found):
    """'HDTX', the number of pictures, for each its place, size and name (little-endian), then the pictures, each at a multiple of 16"""
    names, places = sorted(found), []
    at = 8 + sum(14 + len(name) for name in names) + 15 & ~15
    for name in names:
        with zipfile.ZipFile(found[name][0]) as file:
            size = file.getinfo(found[name][1]).file_size
        places.append((at, size))
        at += size + 15 & ~15
    with open(path, 'wb') as out:
        out.write(b'HDTX' + struct.pack('<I', len(names)))
        for name, (place, size) in zip(names, places):
            out.write(struct.pack('<QIH', place, size, len(name)) + name.encode())
        for name, (place, _) in zip(names, places):
            out.seek(place)
            out.write(take(*found[name]))
        out.truncate(at)


def check(dest):
    """read everything again: numbers, sizes, forms, and that no picture is nearly empty"""
    for name, count in COUNTS.items():
        folder = (dest / 'faces' / name).parent
        found = json.loads((dest / 'faces' / name).read_text(encoding='utf8'))
        require(len(found) == count, f'faces/{name} has {len(found)} rows, it should have {count}')
        for row in found:
            data, size = (folder / row['file']).read_bytes(), (row['h'], row['w'])
            if row['kind'].startswith('icon'):
                _, pixels = gx.split_colours(data, *size[::-1])
                good = max(size) == portraits.ICON and int(pixels.max()) < struct.unpack_from('>H', data)[0] <= 256 and (pixels > 0).mean() > .08
            else:
                im = gx.decode(data)
                shown = [half[:, :, :3].max(2) > 24 for half in (im[:42], im[42:])] if row['kind'] == 'face' else [im[:, :, 3] > 0]
                good = im.shape[:2] == size and len(data) == BYTES[row['kind']] and min(half.mean() for half in shown) >= .12
            require(good and len(data) == row['bytes'], f'faces/{row["file"]} is not as it should be')
    with open(dest / 'portraits.bin', 'rb') as file:
        magic, count = struct.unpack('<4sI', file.read(8))
        require(magic == b'HDTX' and count == SHARP, f'portraits.bin has {count} pictures, it should have {SHARP}')
        listed = []
        for _ in range(count):
            place, size, length = struct.unpack('<QIH', file.read(14))
            listed.append((file.read(length).decode(), place))
        require([name for name, _ in listed] == sorted({name for name, _ in listed}), 'portraits.bin is out of order')
        for name, place in listed:
            file.seek(place)
            w, h = map(int, name.split('_')[1].split('x'))
            require(file.read(24)[12:] == b'IHDR' + struct.pack('>2I', w * 4, h * 4), f'{name} in portraits.bin has another size')
    require((dest / 'result-faces.bin').stat().st_size == 3902208, 'result-faces.bin has another size')


def digest(folder):
    """one sum for all the small pictures"""
    total = hashlib.sha256()
    for name, path in files(folder):
        if name.endswith('.bin'):
            total.update(f'{sha(path)}  {name}\n'.encode())
    return total.hexdigest()


def compare(dest):
    """one line for each result: is it what edition 11n has?"""
    for name, known in KNOWN.items():
        own = digest(dest / name) if (dest / name).is_dir() else sha(dest / name)
        print(name, 'is the same as in 11n' if own == known else 'differs from 11n', flush=True)


def build(ctx, dest):
    pictures = disc.Pictures(ctx['xd'])
    species = pictures.species()
    require(len(species) == 386, "Only the pictures of %d species were found on XD's disc" % len(species))
    older, sizes, kept = first_edition(first_pack(ctx, '11g-roster'))
    made = draw_all(ctx, everything(ctx, pictures, older, species))
    dest.mkdir(parents=True, exist_ok=True)
    print('Writing the pictures', flush=True)
    lists = Lists(dest / 'faces', made)
    lists.fill(sizes, kept)
    lists.close()
    write_sharp(dest / 'portraits.bin', sharp(made, pictures, species, kept))
    (dest / 'result-faces.bin').write_bytes(hero.build(pictures))
    check(dest)
    compare(dest)


if __name__ == '__main__':
    ctx = json.loads(Path(sys.argv[1]).read_text(encoding='utf8'))
    build(ctx, Path(ctx['dest']))
