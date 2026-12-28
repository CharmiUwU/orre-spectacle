#!/usr/bin/env python3
"""Stage Spectacle locally from the player's own inputs."""
from __future__ import annotations
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

if sys.version_info < (3, 11):
    sys.exit('Use Python 3.11 or later.')
sys.path.insert(0, str(Path(__file__).resolve().parent))
from tools import stages
from tools.common import CONVERTERS, ROOT, PINS, clone, copy_dir, files, input_digest, require, seal, sha, source, stop_with_us, verify, write_json

VERSION = '11n'

MODULES = ('engine','roster','effects','stadiums','z','max','ordinary','mega','bond','items','trainers')
HD = ('hd-xd','hd-pbr','hd-usum')
STOCK = ('stock-ash','stock-special','stock-regional','stock-mega')
LATER = ('stock-max','stock-later','stock-variants','stock-za')
HEADER_STAGES = ('move-tables','move-programs','newest-rush')
# The trainers of Pokemon Masters EX need the player's own models. Without them the complete edition keeps Michael and Wes.
OPTIONAL = {'trainers': 'masters'}
# Packs made by the private stages: {pack: {file or folder in the pack: (stage, its file or folder), or a list of them that come together}}
MADE = {
    'roster': {
        'pokemon-newest-3.bin': ('newest-rush','pokemon-newest.bin'),
        'pokemon-newest-forms-3.bin': ('newest-rush','pokemon-newest-forms.bin'),
        'pokemon-scale-11.txt': ('newest-roster','pokemon-scale.txt'),
        'names-2.tsv': ('newest-roster','names.tsv'),
        'portraits-newest-3.bin': ('newest-faces','portraits.bin'),
        'result-faces-1.bin': ('newest-faces','result-faces.bin'),
        'sleep-eyes-4.bin': ('newest-small','sleep-eyes.bin'),
        'substitute-1.pkx': ('newest-small','substitute.pkx'),
    },
    'effects': {
        'moves-fx-15.bin': ('attack-join','moves-fx.bin'),
        'moves-ptcl-15.bin': ('attack-join','moves-ptcl.bin'),
        'zfx-ordinary-12.bin': ('attack-join','zfx-ordinary.bin'),
    },
    'ordinary': {'moves-table-15.bin': ('attack-join','moves-table.bin')},
    'z': {'z-body-6.bin': ('z-newest','z-body.bin'), 'trainer-z5.bin': ('z-newest','trainer-z.bin')},
    'mega': {'mega-evolution-5.bin': ('z-newest','mega-evolution.bin')},
    'max': {'max-assets': ('11g-max','max-assets'), 'wideuse-2.bin': ('11g-max','wideuse-2.bin'),
            'dmax-cloud-1.bin': ('newest-small','dynamax-cloud.bin')},
    'trainers': {'masters': [('masters-models','trainers'),('masters-faces','trainers')], 'masters/hands.bin': ('masters-models','hands.bin'),
                 'masters/mouths.bin': ('masters-tracks','mouths.bin')},
}


def parts(pack):
    """[(file or folder in the pack, stage, its file or folder)]"""
    return [(name,*row) for name,rows in MADE.get(pack,{}).items() for row in (rows if isinstance(rows,list) else [rows])]


EXTRAS = HD + STOCK + LATER + ('headers',) + ('move-audio','theme','pbr-models','usum-models','z-body','sword-data','rooms','z-effects','gmax-models','max-forms','motion','switch-models','later-tables','za-models','previews','roster-tables','voices','battle-forms')
INPUTS = {
    'engine': tuple(sorted({'xd',*stages.games(HEADER_STAGES)})),
    **{pack:tuple(stages.games([stage for _,stage,_ in parts(pack)])) for pack in MADE},
    'stadiums': ('xd','usum','pbr-stages','sword','scarlet','za-base'),
    'bond': ('usum',), 'items': ('usum',), 'theme': ('theme',),
    **{key:('hd',) for key in HD}, **{key:('usum','colo') for key in STOCK},
    'stock-max': ('colo','sword'), 'stock-za': ('colo','za-base','za'),
    **{key:('colo','sword-base','scarlet-base','scarlet') for key in LATER[1:3]},
    # parts that other recipes use
    'previews': ('xd',), 'rooms': ('xd',), 'later-tables': (), 'roster-tables': ('colo',),
    'pbr-models': ('pbr',), 'usum-models': ('usum',), 'za-models': ('za',), 'gmax-models': ('sword',),
    'switch-models': ('sword-base','scarlet-base','scarlet','za-base'), 'battle-forms': ('scarlet-base','scarlet'),
    'voices': ('arceus','scarlet-base','scarlet','sword-base'), 'sword-data': ('sword',), 'motion': ('sword','scarlet'),
    'max-forms': ('sword','colo'), 'move-audio': ('usum','sword','scarlet','za'), 'z-effects': ('usum',), 'z-body': ('xd','usum','pbr'),
}
INPUTS['headers'] = INPUTS['engine']
DEPS = {'engine': ('roster',),'effects':('roster',),'stadiums':('roster',),'z':('effects',),
        'max':('effects',),'ordinary':('effects',),'mega':('roster',),'bond':('roster',),'trainers':('roster',)}


def resolve(spec, data_only=False):
    wanted=set()
    for key in spec.split(','):
        key=key.strip().lower()
        if key=='all':
            wanted.update(MODULES)
        elif key=='stock-full':
            wanted.update(STOCK+LATER)
        elif key=='stock':
            wanted.update(STOCK)
        elif key=='hd':
            wanted.update(HD)
        elif key.isdigit() and int(key)<len(MODULES):
            wanted.add(MODULES[int(key)])
        else:
            require(key in INPUTS, f'Unknown pack {key!r}. See "list".')
            wanted.add(key)
    if not data_only:
        if wanted.intersection(MODULES):
            wanted.add('engine')
        while True:
            more={d for k in wanted for d in DEPS.get(k,())}-wanted
            if not more: break
            wanted.update(more)
    else:
        require('engine' not in wanted, 'Use build for the engine. Extract accepts individual data packs.')
    return [key for key in MODULES+EXTRAS if key in wanted]


def without_optional(packs, spec, paths):
    """The complete edition leaves out what needs an input the player does not have. A pack asked for by its name stays."""
    named={MODULES[int(k)] if k.isdigit() and int(k)<len(MODULES) else k for k in (x.strip().lower() for x in spec.split(','))}
    out=[k for k in packs if k in OPTIONAL and OPTIONAL[k] not in paths and k not in named]
    if 'trainers' in out:
        print('Trainers of Pokémon Masters EX: only with a folder of their models as the input "masters". Michael and Wes stay.',flush=True)
    return [k for k in packs if k not in out]


def read_config(path):
    raw=json.loads(path.read_text())
    require(isinstance(raw,dict), 'Inputs must be a JSON object of local paths.')
    allowed=set(PINS)|{n for req in INPUTS.values() for n in req}|{'theme','trainers'}
    require(set(raw)<=allowed, f'Unknown input names: {sorted(set(raw)-allowed)}')
    values={}
    for key,v in raw.items():
        if not v: continue
        require(isinstance(v,str),f'{key} must be a path')
        values[key]=(path.parent/Path(v).expanduser()).resolve()
    return values


def check_input(key, path):
    require(path.exists(),f'Missing {key} input: {path}')
    if key in ('xd','colo'):
        game_id={'xd':b'GXXE01','colo':b'GC6E01'}[key]
        require(path.is_file(),f'{key} needs a full US disc image')
        with path.open('rb') as fp: header=fp.read(0x440)
        require(header[:6]==game_id and header[28:32]==bytes.fromhex('c2339f3d') and
                path.stat().st_size==1459978240,f'Expected full {game_id.decode()} US disc image for {key}')
    elif key=='usum':
        require(path.is_file(),'usum must be a decrypted Ultra Sun .3ds file')
        with path.open('rb') as fp:
            fp.seek(0x100)
            require(fp.read(4)==b'NCSD','Expected a decrypted Ultra Sun .3ds image.')
            fp.seek(0x120)
            start=int.from_bytes(fp.read(4),'little')*512
            fp.seek(start+0x100)
            ncch=fp.read(0x90)
        require(len(ncch)==0x90 and ncch[:4]==b'NCCH' and ncch[80:96].rstrip(b'\0')==b'CTR-P-A2AA',
                'Wrong 3DS game. Expected Pokémon Ultra Sun (CTR-P-A2AA).')
        require(ncch[-1]&4, 'Ultra Sun must already be decrypted. No keys are accepted.')
    elif key in ('sword','arceus','scarlet','za'):
        folder='bin' if key in ('sword','arceus') else 'arc'
        require((path/folder).is_dir(), f'{key} needs an extracted RomFS root containing {folder}/')
    elif key=='pbr-stages':
        require(all((path/f'bf_{i:02d}.fsys').is_file() for i in range(11)),
                'pbr-stages needs the eleven PAL bf_00 through bf_10 FSYS archives')
    elif key=='sword-base':
        require((path/'bin/archive/pokemon').is_dir(),'sword-base requires Sword base RomFS')
    elif key in ('za-base','scarlet-base'):
        require(all((path/'arc'/f'data.{end}').is_file() for end in ('trpfd','trpfs')),
                key+' needs the base game RomFS containing arc/data.trpfd and data.trpfs')
    elif key=='pbr':
        require(path.is_dir() and all((path/n).is_file() for n in
                ('common.fsys','pkx_001.fsys','menu_face.fsys','menu_pokemon.fsys','mes_common.fsys')),
                'pbr needs the extracted PAL Battle Revolution files directory')
    elif key=='theme':
        require(path.is_file(),'theme must be a local audio file')
    elif key=='trainers':
        require(path.is_file(),'trainers must be a text file with a pair of trainers on each line')
    elif key=='masters':
        require(path.is_dir() and any(p.suffix.lower()=='.pmx' for p in path.glob('*/*')),
                'masters needs the folder that holds one folder with a .pmx file for each trainer')
    elif key=='hd' or key in PINS:
        require(path.is_dir(), f'{key} must be a directory')


def required_inputs(packs):
    return sorted(set().union(*(INPUTS[k] for k in packs)))


def plan(packs):
    needed=required_inputs(packs)
    print('Packs:', ', '.join(packs), flush=True)
    print('Required inputs:', ', '.join(needed), flush=True)
    return needed


def settings(key, folder):
    metadata=json.loads((ROOT/'modules'/f'{key}.json').read_text())
    metadata['requires']=list(DEPS.get(key,()))
    if key=='bond' and not (folder/'ash-theme.bin').exists():
        metadata['settings'].pop('XD_ASH_THEME',None)
    if key=='stadiums':
        arenas=json.loads((ROOT/'engine/exhibitions.json').read_text())['arenas']
        metadata['settings']['XD_HARNESS_ARENAS']=','.join(str(a['id']) for a in arenas)
    for name in metadata['settings'].values():
        if name.startswith('@/'):
            path=folder/name[2:]
            require(path.exists() and path.resolve().is_relative_to(folder),f'{key} did not produce {path.name}')
    write_json(folder/'pack.json',metadata)


def cache_key(key, paths, digests=None):
    roots=[ROOT/'builders'/key, ROOT/'tools', ROOT/'modules']
    if key in ('rooms','stadiums'):return None
    reusable=key in ('max-forms','motion','sword-data')
    if reusable:
        # Include transitive helpers. The same module works in different feature ZIPs.
        roots=[ROOT/'builders', ROOT/'tools',ROOT/'modules']
    if key=='roster-tables':roots.append(ROOT/'builders/later-tables')
    if key in ('bond','z-body','z-effects'): roots += [ROOT/'builders/usum',ROOT/'builders/theme']
    source_ids={p.relative_to(ROOT).as_posix():sha(p) for root in roots for k,p in files(root)
                if '__pycache__' not in k}
    source_ids['spectacle.py']=sha(Path(__file__))
    required=set(INPUTS[key])
    if key=='bond' and 'theme' in paths:required.add('theme')
    inputs={}
    if digests is None:digests={}
    for name in sorted(required):
        p=paths[name]
        if not reusable and not p.is_file():return None
        if p not in digests:
            if p.is_dir():print('Checking source files for',name,flush=True)
            digests[p]=input_digest(p)
        if digests[p] is None:return None
        inputs[name]=digests[p]
    return hashlib.sha256(json.dumps([key,source_ids,inputs,PINS],sort_keys=True).encode()).hexdigest()


def collect(key, target, made):
    """Put a pack together from finished stages."""
    for name,stage,rel in parts(key):
        src=made.path(stage)/rel
        require(src.exists(),f'{stage} did not produce {rel}')
        if src.is_dir():
            for inner,file in files(src):clone(file,target/name/inner)
        else:clone(src,target/name)


def build_data(key, ctx, paths, digests=None, made=None):
    target=Path(ctx['mods'])/key
    if key in MADE and made is not None:
        collect(key,target,made)
        settings(key,target)
        seal(target)
        return
    work=Path(ctx['work'])
    script=ROOT/'builders'/key/'build.py'
    require(script.is_file(), f'No verified ROM recipe yet for {key}. Nothing was installed.')
    token=cache_key(key,paths,digests)
    cache=work/'cache'/key/str(token)
    if token and cache.is_dir():
        verify(cache)
        print('Reused verified',key,flush=True)
        copy_dir(cache,target)
        return
    invoke(script,ctx)
    if key in MODULES: settings(key,target)
    seal(target)
    if token:
        cache.parent.mkdir(parents=True,exist_ok=True)
        with tempfile.TemporaryDirectory(dir=cache.parent) as tmp:
            ready=Path(tmp)/key
            copy_dir(target,ready)
            ready.rename(cache)


def invoke(script,ctx):
    with tempfile.TemporaryDirectory(dir=ctx['work']) as tmp:
        job=Path(tmp)/'job.json'
        write_json(job,ctx)
        CONVERTERS.run(script,job)


def wanted_stages(packs):
    """The private stages behind a selection, in building order."""
    names=[stage for pack in packs for _,stage,_ in parts(pack)]
    if {'engine','headers'}.intersection(packs):names.extend(HEADER_STAGES)
    return stages.needed(dict.fromkeys(names))


def missing_recipes(packs):
    needed=set(packs)-set(HD)-set(STOCK)-set(LATER)-set(MADE)-{'engine','headers'}
    if set(LATER).intersection(packs):needed.update(('stock-later','later-tables'))
    if 'stock-max' in packs:needed.add('gmax-models')
    if set(LATER[1:]).intersection(packs):needed.add('switch-models')
    if 'stock-za' in packs:needed.add('za-models')
    behind=wanted_stages(packs)
    for name in behind:
        if name in stages.FIRST:needed.update(stages.FIRST[name][0])
        else:needed.add(name)
    if 'move-audio' in packs or '11g-effects' in behind:
        needed.update(('ordinary','effects','z-effects','z-body','particles','move-audio','max-audio','gmax-models','motion'))
        if not (ROOT/'builders/regular-audio/switch.py').is_file():
            needed.add('regular-audio')
    if '11g-roster' in behind:
        needed.update(('roster-core','later-tables','roster-tables','voices','pbr-models',
                       'usum-models','switch-models','za-models','battle-forms','stock'))
    if set(STOCK).intersection(packs):needed.add('stock')
    if {'engine','headers'}.intersection(packs):needed.add('rooms')
    if set(packs).intersection({'engine','stadiums'}):needed.add('previews')
    return sorted(k for k in needed if not (ROOT/'builders'/k/'build.py').is_file())


def generate_headers(ctx,paths,digests,made):
    """Collect the tables the game is compiled with. They are read from the player's games and stay on this Mac."""
    from tools.engine import GENERATED
    generated=Path(ctx['generated'])
    generated.mkdir(exist_ok=True,parents=True)
    build_data('rooms',ctx,paths,digests)
    shutil.copyfile(Path(ctx['mods'])/'rooms/gmm_rooms.inc',generated/'gmm_rooms.inc')
    for stage in HEADER_STAGES:
        folder=made.path(stage)
        for name,place in json.loads((folder/'places.json').read_text()).items():
            require(GENERATED.get(name)==place,f'{stage} made an unknown table {name}')
            require(not (generated/name).exists(),'Two recipes provided '+name)
            shutil.copyfile(folder/name,generated/name)
    names={x.name for x in generated.iterdir()}
    require(names==set(GENERATED),'Unexpected engine inputs '+str(sorted(names^set(GENERATED))))


def run(args):
    if args.cmd=='list':
        if (ROOT/'selection.txt').exists():
            print('Preview selection:',(ROOT/'selection.txt').read_text().strip())
            return
        for i,key in enumerate(MODULES):
            print(f'{i:02d}  {key:10}  ' + ('XD Game source' if key=='engine' else json.loads((ROOT/'modules'/f'{key}.json').read_text())['name']))
        print('Additional selections:',', '.join(EXTRAS))
        return
    if args.cmd=='verify':
        print('Verified',verify(args.folder.resolve(strict=True)),'files.')
        return
    packs=resolve(args.packs,args.cmd=='extract')
    path=args.inputs.resolve(strict=True) if args.cmd!='plan' else None
    paths=read_config(path) if path else {}
    packs=without_optional(packs,args.packs,paths)
    needed=plan(packs)
    if getattr(args,'with_cries',False):
        require(args.packs=='stock-full','Adding cries requires --packs stock-full.')
        needed.append('arceus')
        print('Additional required input: arceus',flush=True)
    pending=missing_recipes(packs)
    if pending:print('Unfinished converters:',', '.join(pending),flush=True)
    if args.cmd=='plan': return
    require(not pending,'Selection needs unfinished converters. No files were installed.')
    if 'bond' in packs and 'theme' in paths: check_input('theme',paths['theme'])
    if 'trainers' in packs: check_input('trainers',paths.setdefault('trainers',stages.TRAINERS))
    out=args.out.absolute()
    require(not out.exists() and not out.is_symlink(),'Choose a new output folder. Existing files are never overwritten.')
    out=out.resolve()
    work=args.work.resolve()
    require(not (out.is_relative_to(work) or work.is_relative_to(out)), 'Keep output and work folders separate.')
    require(not (out.is_relative_to(ROOT) or work.is_relative_to(ROOT)), 'Keep local builds outside the installer source.')
    missing=sorted(set(needed)-set(paths))
    require(not missing, 'Missing required input(s): '+', '.join(missing))
    for k in needed:
        check_input(k,paths[k])
        if paths[k].is_dir():
            require(not (work.is_relative_to(paths[k]) or out.is_relative_to(paths[k])),f'Keep builds outside {k}')
    work.mkdir(parents=True,exist_ok=True)
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent,prefix='.spectacle-') as tmp:
        stage=Path(tmp)/'Spectacle'
        stage.mkdir()
        locations={'work':work,'out':stage,'mods':stage/'mods','stock':stage/'Stock/mods/pokemon',
                   'textures':stage/'Stock/custom-textures','generated':stage/'engine/generated'}
        if set(packs)-set(HD)-{'theme'}:
            locations['launcher']=source('launcher',work,paths.get('launcher'))
        if set(packs).intersection({'engine','roster','headers','stadiums','pbr-models','z','z-body','sword-data'}):
            locations['port']=source('port',work,paths.get('port'))
        ctx={k:str(v) for k,v in {**paths,**locations}.items()}
        ctx['packs']=packs
        ctx['with_cries']=getattr(args,'with_cries',False)
        digests={}
        made=stages.Stages(paths,work,getattr(args,'jobs',None),digests=digests)
        made.prepare(wanted_stages(packs))
        for key in packs:
            if key in ('headers','engine','previews')+STOCK+LATER:continue
            if key in HD:
                from tools.textures import prepare
                prepare(paths['hd'],locations['textures'],key[3:])
            else:build_data(key,ctx,paths,digests,made)
        if set(STOCK).intersection(packs):
            invoke(ROOT/'builders/stock/build.py',ctx)
        if set(LATER).intersection(packs):
            invoke(ROOT/'builders/stock-later/build.py',ctx)
        if {'engine','headers'}.intersection(packs):
            generate_headers(ctx,paths,digests,made)
        if set(packs).intersection({'previews','stadiums','engine'}):
            invoke(ROOT/'builders/previews/build.py',ctx)
        if 'trainers' in packs:
            shutil.copyfile(paths['trainers'],stage/'Trainers.txt')
        if 'engine' in packs:
            from tools.engine import assemble
            assemble(ctx)
        write_json(stage/'selection.json',{'version':VERSION,'packs':packs,'with_cries':ctx['with_cries'],'pins':{k:p for k,(_,p) in PINS.items()}})
        seal(stage)
        count=verify(stage)
        require(not out.exists() and not out.is_symlink(), 'Destination already exists')
        stage.rename(out)
        print(f'Verified {count} files in {out}')


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    sub=parser.add_subparsers(dest='cmd',required=True)
    sub.add_parser('list')
    sub.add_parser('verify').add_argument('folder', type=Path)
    for cmd in ('plan','extract','build'):
        p=sub.add_parser(cmd)
        selection=ROOT/'selection.txt'
        default=selection.read_text().strip() if cmd!='extract' and selection.is_file() else None
        p.add_argument('--packs',required=not default,default=default,help='Comma-separated names or numbers')
        if cmd!='plan':
            for k in ('inputs','out','work'):
                p.add_argument('--'+k,type=Path,required=True)
            p.add_argument('--jobs',type=int,help='Conversions at once. The default leaves four cores free.')
    stop_with_us()
    try:run(parser.parse_args())
    except (ValueError, OSError, subprocess.CalledProcessError) as e:
        parser.error(str(e))
    except KeyboardInterrupt:
        sys.exit('\nStopped. Finished parts are kept in the work folder. Run the same command to go on.')


if __name__=='__main__':main()
