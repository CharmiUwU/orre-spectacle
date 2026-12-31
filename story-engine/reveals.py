"""Build each Mega's one-shot reveal using its own model and native motion."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import re
import runpy
import struct
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
BUILDERS = HERE.parent / 'builders'
sys.path.insert(0, str(HERE.parent))
from tools.common import require, source

COLOURS = ('model.pkx', 'model-shiny.pkx')


def targets(host):
    # Three Hoenn Megas use the newer Z-A models in the full roster.
    forms = {f"forms-b/{r['national']}/forms/{r['folder']}": (r['national'], r['form'], r['name'])
             for r in json.loads((BUILDERS/'roster-core/forms.json').read_text())}
    entries = {}
    header = (host/'gen6_megas.h').read_text()
    for n, form, name in re.findall(r'\{ (\d+), [^,]+, (\d+), 0, .*?"(MEGA [^"]+)"', header):
        forms[f'forms-b/{n}/forms/'+name.lower().replace(' ', '-')] = (int(n), int(form), name)
        entries[int(n), int(form)] = ('usum', name, {})
    require(len(entries) == 48, 'Unexpected original Mega list')
    for group in ('switch', 'za'):
        for row in json.loads((BUILDERS/(group+'-models')/'targets.json').read_text()):
            if '/forms/mega-' not in row['sub']:
                continue
            n, form, name = forms[row['sub']]
            entries[n, form] = (group, name, row)
    require(len(entries) == 97 and sum(x[0]=='usum' for x in entries.values()) == 45,
            'Unexpected Mega form list')
    # Some models appear twice in the portrait table. Only the specific
    # holder's row is selected in battle (Meowstic-F, Droopy and Stretchy).
    header = (host/'gen9_megas2.h').read_text()
    newer = re.findall(r'\{ (\d+), [^,]+, (\d+), 0, .*?"MEGA [^"]+"', header)
    table = header.split('g9_megas2_holder[G9_MEGAS2] = {', 1)[1].split('};', 1)[0]
    rows = re.findall(r'\{ (\d+), (?:0xFF|[01]) \}', table)
    require(len(rows) == len(newer) == 23, 'Unexpected Mega holder mapping')
    holders = {(int(n), int(f)): int(row) for (n, f), row in zip(newer, rows, strict=True)}
    return [dict(n=n, form=f, name=name, group=g, row=row, key=f'{n}-{f}',
                 holder=holders.get((n, f)))
            for (n, f), (g, name, row) in sorted(entries.items())]


def attach(parsed, actions, used, report, clip):
    mot = parsed[7]
    require(mot['bones'] and mot['frames'] > 1 and not mot['loop'], 'Missing reveal motion')
    require(actions[14] == (4, None) and 7 not in used, 'Reveal slot already occupied')
    report.update(clip=clip, frames=mot['frames'], index=len(used), bones=len(mot['bones']))
    actions[14] = (4, [7])
    return parsed, actions, used+[7]


def worker(ctx, jobs, directory):
    # Each process has its own exporter hooks (the different revisions are incompatible).
    sys.path.append(str(Path(ctx['launcher'])/'scripts/3ds2pkx'))
    sys.modules.pop('sitecustomize', None)
    info = {}
    group = jobs[0]['group']
    if group == 'usum':
        import convert, rom3ds
        select = convert._select_battle_motions

        def extended(raw):
            return attach(*select(raw), info, 'battle_motions[7]')

        convert._select_battle_motions = extended
        with rom3ds.Rom3DS(ctx['usum']) as rom:
            for job in jobs:
                dest = directory/job['key']
                dest.mkdir()
                data = rom.read_pokemon_slot(job['n'], job['form'])
                label = str(job['n'])+'_'+job['name'].lower().replace(' ', '-')
                pair = convert.convert_pair(data, label, label+'_rare', log=lambda *a: None, bake=False)
                for name, blob in zip(COLOURS, pair, strict=True):
                    (dest/name).write_bytes(blob)
                (dest/'motion.json').write_text(json.dumps(info))
        return

    builder = runpy.run_path(str(BUILDERS/(group+'-models')/'build.py'))
    import switch2pkx, trinity
    trinity.BATTLE['roar'] = [p+'300_roar01' for p in trinity.PREFIXES]
    if any(j['n'] in (678, 691) for j in jobs):
        import reveal_pose
        reveal_pose.install()
    select = switch2pkx._motions

    def extended(model):
        parsed, actions, used = select(model)
        motions = model['motions']
        prefix = motions['idle'][0][0][:2]
        options = motions['roar']
        name, motion = next((r for r in options if r[0].startswith(prefix)), options[0])
        parsed[7] = dict(motion, loop=False)
        return attach(parsed, actions, used, info, name)

    switch2pkx._motions = extended
    if group == 'switch':
        builder['prepare'](ctx, jobs[0]['row']['pass_no'])
        import run_trinity
        fs = run_trinity.fs_for('za-base')
    try:
        for job in jobs:
            dest = directory/job['key']
            dest.mkdir()
            if group == 'switch':
                builder['convert'](job['row'], fs, dest)
            else:
                builder['convert'](ctx, job['row'], dest)
            (dest/'motion.json').write_text(json.dumps(info))
    finally:
        if group == 'switch':
            fs.f.close()


def convert(ctx, entries, scratch):
    models = scratch/'models'
    models.mkdir()
    work = Path(ctx['work'])
    ctx['launcher'] = str(source('launcher', work))
    scripts = Path(ctx['launcher'])/'scripts/3ds2pkx'
    sys.path.append(str(scripts))
    import make_models
    tools = work/'pbr-tools'
    tools.mkdir(exist_ok=True)
    os.environ.pop('GAMECUBE_ADDON', None)
    os.environ['GAMECUBE_ADDON'] = str(make_models.addon(
        json.loads((scripts/'downloads.json').read_text()), str(tools)))
    runpy.run_path(str(BUILDERS/'gmax-models/build.py'))['compile_tools'](ctx, scratch)
    os.environ['SKIN_ART'] = str(scratch/'skinbake_art')
    subprocess.run(['clang', '-std=c11', '-O3', BUILDERS/'za-models/skinbake_art.c',
                    '-o', os.environ['SKIN_ART']], check=True)
    batches = {}
    for t in entries:
        group = t['group']
        key = (group, t['key'] if group == 'za' else t['row'].get('pass_no'))
        batches.setdefault(key, []).append(t)
    chunks = [jobs[i:i+5] for jobs in batches.values() for i in range(0, len(jobs), 5)]

    def run(pair):
        i, jobs = pair
        data = scratch/f'batch-{i}.json'
        data.write_text(json.dumps([ctx, jobs]))
        subprocess.run([sys.executable, '-I', '-B', Path(__file__).resolve(), data, models],
                       check=True, env=dict(os.environ, OPENBLAS_NUM_THREADS='1'))
        return len(jobs)

    count = 0
    with ThreadPoolExecutor(max_workers=4) as pool:
        for n in pool.map(run, enumerate(chunks)):
            count += n
            print(f'Converted {count}/{len(entries)} Mega reveals', flush=True)
    return models


if __name__ == '__main__':
    worker(*json.loads(Path(sys.argv[1]).read_text()), Path(sys.argv[2]))


def sections(blob):
    dat, gpt, count = struct.unpack_from('>3I', blob)
    start = 64 + ((dat+31) & ~31) + ((gpt+31) & ~31)
    require(count == 17 and start + count*208 + 20 == len(blob), 'Invalid PKX action table')
    return [blob[start+i*208:start+(i+1)*208] for i in range(count)]


def validate(old, new, motion, key=None):
    before, after = sections(old), sections(new)
    require(old[12:24] == new[12:24] and old[-20:] == new[-20:],
            'Incompatible Mega model header or shiny map')
    changed = [i for i in range(17) if before[i] != after[i]]
    if key == (691, 1) and changed != [14]:
        # The early kit interchanged Dragalge's attack clips and used a short
        # fallback faint. Accept only the two known tables around slot 14.
        def digest(table):
            return hashlib.sha256(b''.join(table[:14]+table[15:])).hexdigest()
        require(digest(before) == '6111a45891ffd45a87b3a5562929486aeb171491f55b5546068745330fc0f585' and
                digest(after) == '74d74050b03bdcfa444007f04774edd0a58758fd9beb59027e4effc10619b405',
                'Unexpected Dragalge timing')
    else:
        require(changed == [14], 'Another action changed')
    require(struct.unpack_from('>II', before[14], 140) == (1, 0) and
            struct.unpack_from('>II', after[14]) == (4, 1) and
            struct.unpack_from('>III', after[14], 136) == (1, 0, motion['index']) and
            motion['index'] == 5 and motion['bones'] and motion['frames'] > 1,
            'Expected one new non-looping animation in slot 14')


def chunks(data):
    require(data[:16] == struct.pack('>4sIII', b'CPKM', 2, 16, 0), 'Unexpected roster version')
    off, result = 16, {}
    for _ in range(16):
        tag, size = struct.unpack_from('>4sI', data, off)
        off += 8
        require(tag not in result and not size % 4 and off+size <= len(data), 'Invalid roster chunk')
        result[tag] = (off, off+size)
        off += size
    require(off == len(data) and {b'FFAC', b'FORM'} <= result.keys(), 'Incomplete roster')
    return result


def lookup(data, bounds, entries):
    # The game IDs of some alternate forms differ from their holders' IDs.
    # The portrait table is keyed by the exact species/form pair used by FORM.
    wanted = {(t['name'].upper(), t['form']): t for t in entries}
    start, end = bounds
    pos, found = start+4, {}
    for _ in range(struct.unpack_from('>I', data, start)[0]):
        species, form, length, _pad = struct.unpack_from('>4H', data, pos)
        pos += 8
        require(length <= 32, 'Invalid form name')
        name = data[pos:pos+length*2].decode('utf-16-be').rstrip('\0').upper()
        pos += (length*2+3) & ~3
        pos += 4 + ((struct.unpack_from('>I', data, pos)[0]+3) & ~3)
        task = wanted.get((name, form))
        if task and task.get('holder') in (None, species):
            found[species, form] = wanted.pop((name, form))
    require(pos == end and not wanted and len(found) == len(entries), 'Mega model mapping mismatch')
    return found


def rebuild(src, dest, entries, models):
    import mmap
    audit = []
    with src.open('rb') as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as data, dest.open('xb') as out:
        parts = chunks(data)
        forms = lookup(data, parts[b'FFAC'], entries)
        start, end = parts[b'FORM']

        def copy(begin, stop):
            for i in range(begin, stop, 4 << 20):
                out.write(data[i:min(i+(4 << 20), stop)])

        count = struct.unpack_from('>I', data, start)[0]
        pos, prev = start + 4, 0
        for _ in range(count):
            key = struct.unpack_from('>HH', data, pos)
            pos += 4
            task = forms.pop(key, None)
            if task:
                folder = models/task['key']
                motion = json.loads((folder/'motion.json').read_text())
                audit.append(dict(national=task['n'], form=key[1], name=task['name'],
                                  species=key[0], source=task['group'], **motion))
            for filename in COLOURS:
                n = struct.unpack_from('>I', data, pos)[0]
                following = pos+4+((n+3) & ~3)
                require(following <= end, 'Truncated form')
                if task:
                    new = (folder/filename).read_bytes()
                    validate(data[pos+4:pos+4+n], new, motion, (task['n'], task['form']))
                    copy(prev, pos)
                    out.write(struct.pack('>I', len(new)))
                    out.write(new)
                    out.write(bytes(-len(new) % 4))
                    prev = following
                pos = following
        require(not forms and pos == end and len(audit) == len(entries), 'Missing Mega models')
        copy(prev, end)
        size = out.tell()-start
        copy(end, len(data))
        out.seek(start-4)
        out.write(struct.pack('>I', size))
    return audit


def prepare(host, kit, out, inputs, work):
    source_files = json.loads(inputs.read_text())
    ctx = {'work': str(work)}
    for key in ('usum', 'za-base', 'za'):
        require(source_files.get(key), 'Missing input: '+key)
        path = (inputs.parent/Path(source_files[key]).expanduser()).resolve()
        require(path.is_file() if key == 'usum' else (path/'arc/data.trpfs').is_file(),
                'Check the game path for '+key)
        ctx[key] = str(path)
    entries = targets(host)
    roster = kit/'mods/roster/expansion-mega7-v2-bounds-ash3.bin'
    work.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=work) as scratch:
        models = convert(ctx, entries, Path(scratch))
        report = rebuild(roster, out/'mega-roster.bin', entries, models)
    (out/'mega-reveals.json').write_text(json.dumps(report, indent=2)+'\n')
