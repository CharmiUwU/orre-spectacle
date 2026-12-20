#!/usr/bin/env python3
"""Stage Spectacle locally from the player's own inputs."""
from __future__ import annotations
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

if sys.version_info < (3, 11):
    sys.exit('Use Python 3.11 or later.')
sys.path.insert(0, str(Path(__file__).resolve().parent))
from tools.common import ROOT, PINS, copy_dir, files, git, require, seal, sha, source, verify, write_json

MODULES = ('engine','roster','effects','stadiums','z','max','ordinary','mega','bond','items')
HD = ('hd-xd','hd-pbr','hd-usum')
STOCK = ('stock-ash','stock-special','stock-regional','stock-mega')
LATER = ('stock-max','stock-later','stock-variants','stock-za')
HEADER_INPUTS = ('sword-data','rooms','motion','max-forms')
EXTRAS = HD + STOCK + LATER + ('headers',) + ('move-audio','theme','pbr-models','usum-models','z-body','sword-data','rooms','z-effects','gmax-models','max-forms','motion','switch-models','later-tables','za-models','previews','roster-tables','voices','battle-forms')
INPUTS = {
    **{key:('usum','colo') for key in STOCK}, 'headers': ('xd','colo','sword','scarlet'),
    'stock-max':('colo','sword'),
    **{k:('colo','sword-base','scarlet-base','scarlet') for k in LATER[1:3]},
    'stock-za':('colo','za-base','za'),
    'battle-forms':('scarlet-base','scarlet'),'voices':('arceus','scarlet-base','scarlet','sword-base'),'roster-tables':('colo',),'previews':('xd',),'za-models':('za',),'later-tables':(), 'switch-models':('sword-base','scarlet-base','scarlet','za-base'), 'pbr-models':('pbr',), 'usum-models':('usum',), 'engine': ('xd','sword'),
    'roster': ('colo','usum','pbr','sword-base','scarlet-base','scarlet','arceus','za-base','za'),
    'move-audio': ('usum','sword','scarlet','za'),
    'effects': ('usum',), 'stadiums': ('xd','usum','pbr-stages','sword','scarlet','za-base'),
    'motion': ('sword','scarlet'), 'max-forms': ('sword','colo'), 'gmax-models': ('sword',), 'z-effects': ('usum',), 'rooms': ('xd',), 'sword-data': ('sword',), 'z-body': ('xd','usum','pbr'), 'z': ('xd','usum','pbr'), 'max': ('sword','colo','xd'), 'ordinary': ('usum','sword','scarlet','za'), 'mega': ('usum',),
    'bond': ('usum',), 'items': ('usum',), 'theme': ('theme',), **{key:('hd',) for key in HD},
}
DEPS = {'engine': ('roster',),'effects':('roster',),'stadiums':('roster',),'z':('effects',),
        'max':('effects',),'ordinary':('effects',),'mega':('roster',),'bond':('roster',)}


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


def read_config(path):
    raw=json.loads(path.read_text())
    require(isinstance(raw,dict), 'Inputs must be a JSON object of local paths.')
    allowed=set(PINS)|{n for req in INPUTS.values() for n in req}|{'theme'}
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
    elif key=='hd' or key in PINS:
        require(path.is_dir(), f'{key} must be a directory')


def full_effects(packs):
    return 'effects' in packs and set(packs).intersection({'z','max','ordinary'})!={'z'}


def required_inputs(packs):
    inputs=set().union(*(INPUTS[k] for k in packs))
    if full_effects(packs):inputs.update(('sword','scarlet','scarlet-base','za'))
    return sorted(inputs)


def plan(packs):
    needed=required_inputs(packs)
    print('Packs:', ', '.join(packs), flush=True)
    print('Required inputs:', ', '.join(needed), flush=True)
    return needed


def settings(key, folder):
    metadata=json.loads((ROOT/'modules'/f'{key}.json').read_text())
    metadata['requires']=list(DEPS.get(key,()))
    if key=='effects' and (folder/'z-audio.bin').is_file():
        metadata['name']='Z effects, cameras and sound'
        metadata['settings'].pop('COLO_DYNAMAX_PTCL')
        metadata['settings']['COLO_DYNAMAX_FX']='@/z-audio.bin'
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


def input_digest(path):
    """Hash the filenames and contents of a supplied game, once per invocation."""
    if path.is_file():return sha(path)
    if not path.is_dir():raise ValueError('Expected a game folder')
    import concurrent.futures
    entries=[]
    for child in sorted(path.rglob('*')):
        if child.is_symlink():return None
        if child.is_file():entries.append(child)
    digest=hashlib.sha256()
    with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:
        for pos in range(0,len(entries),256):
            chunk=entries[pos:pos+256]
            for file,hexsum in zip(chunk,pool.map(sha,chunk)):
                digest.update(file.relative_to(path).as_posix().encode()+b'\0'+bytes.fromhex(hexsum))
    return digest.hexdigest()


def cache_key(key, paths, packs=(), digests=None):
    roots=[ROOT/'builders'/key, ROOT/'tools', ROOT/'modules']
    if key in ('rooms','stadiums'):return None
    full=key=='effects' and full_effects(packs)
    reusable=full or key in ('roster','max-forms','max','motion','ordinary','sword-data')
    if reusable:
        # Include transitive helpers. The same module works in different feature ZIPs.
        roots=[ROOT/'builders', ROOT/'tools',ROOT/'modules']
    elif key=='effects':
        roots.extend(ROOT/'builders'/name for name in ('usum','z-effects','z-body','z'))
    if key=='roster-tables':roots.append(ROOT/'builders/later-tables')
    if key in ('bond','mega','z','z-body','z-effects'): roots += [ROOT/'builders/usum',ROOT/'builders/theme']
    source_ids={p.relative_to(ROOT).as_posix():sha(p) for root in roots for k,p in files(root)
                if '__pycache__' not in k}
    source_ids['spectacle.py']=sha(Path(__file__))
    required=set(INPUTS[key])
    if full:required.update(required_inputs(['effects']))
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


def build_data(key, ctx, paths, digests=None):
    target=Path(ctx['mods'])/key
    work=Path(ctx['work'])
    script=ROOT/'builders'/key/'build.py'
    require(script.is_file(), f'No verified ROM recipe yet for {key}. Nothing was installed.')
    token=cache_key(key,paths,ctx.get('packs',()),digests)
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
        subprocess.run([sys.executable,'-I','-B',script,job],check=True,cwd=ROOT)


def missing_recipes(packs):
    needed=set(packs)-set(HD)-set(STOCK)-set(LATER)-{'engine','headers'}
    if set(LATER).intersection(packs):needed.update(('stock-later','later-tables'))
    if 'stock-max' in packs:needed.add('gmax-models')
    if set(LATER[1:]).intersection(packs):needed.add('switch-models')
    if 'stock-za' in packs:needed.add('za-models')
    if {'engine','headers'}.intersection(packs):needed.update(HEADER_INPUTS)
    if 'move-audio' in packs or full_effects(packs):
        needed.update(('ordinary','effects','z-effects','max-audio','gmax-models','motion'))
        if not (ROOT/'builders/regular-audio/switch.py').is_file():
            needed.add('regular-audio')
    if 'effects' in packs:needed.update(('z-effects','z-body'))
    if full_effects(packs):needed.update(('particles','move-audio'))
    if 'roster' in packs:
        needed.update(('roster-core','later-tables','roster-tables','voices','pbr-models',
                       'usum-models','switch-models','za-models','battle-forms','stock'))
    if set(STOCK).intersection(packs):needed.add('stock')
    if set(packs).intersection({'engine','stadiums'}):needed.add('previews')
    return sorted(k for k in needed if not (ROOT/'builders'/k/'build.py').is_file())


def generate_headers(ctx,paths,digests=None):
    from tools.engine import GENERATED
    generated=Path(ctx['generated'])
    generated.mkdir(exist_ok=True,parents=True)
    for key in HEADER_INPUTS:
        folder=Path(ctx['mods'])/key
        if not folder.exists():
            build_data(key,ctx,paths,digests)
        else:verify(folder)
        for name in GENERATED:
            src=folder/name
            if src.exists():
                require(not (generated/name).exists(),'Two recipes provided '+name)
                shutil.copyfile(src,generated/name)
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
    needed=plan(packs)
    if getattr(args,'with_cries',False):
        require(args.packs=='stock-full','Adding cries requires --packs stock-full.')
        needed.append('arceus')
        print('Additional required input: arceus',flush=True)
    pending=missing_recipes(packs)
    if pending:print('Unfinished converters:',', '.join(pending),flush=True)
    if args.cmd=='plan': return
    require(not pending,'Selection needs unfinished converters. No files were installed.')
    path=args.inputs.resolve(strict=True)
    paths=read_config(path)
    if 'bond' in packs and 'theme' in paths: check_input('theme',paths['theme'])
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
        if 'max' in packs:
            build_data('max-forms',ctx,paths,digests)
        for key in packs:
            if key=='max-forms' and 'max' in packs:continue
            if key in ('headers','engine','previews')+STOCK+LATER:continue
            if key in HD:
                from tools.textures import prepare
                prepare(paths['hd'],locations['textures'],key[3:])
            else:build_data(key,ctx,paths,digests)
        if set(STOCK).intersection(packs):
            invoke(ROOT/'builders/stock/build.py',ctx)
        if set(LATER).intersection(packs):
            invoke(ROOT/'builders/stock-later/build.py',ctx)
        if {'engine','headers'}.intersection(packs):
            generate_headers(ctx,paths,digests)
        if set(packs).intersection({'previews','stadiums','engine'}):
            invoke(ROOT/'builders/previews/build.py',ctx)
        if 'engine' in packs:
            from tools.engine import assemble
            assemble(ctx)
        write_json(stage/'selection.json',{'version':'11g','packs':packs,'with_cries':ctx['with_cries'],'pins':{k:p for k,(_,p) in PINS.items()}})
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
    try:run(parser.parse_args())
    except (ValueError, OSError, subprocess.CalledProcessError) as e:
        parser.error(str(e))


if __name__=='__main__':main()
