"""Build a development CPKM from verified converter outputs. No launcher state is touched."""
import json
from pathlib import Path
import shutil
import runpy
import subprocess
import sys
import tempfile

here=Path(__file__).resolve().parent
sys.path.insert(0,str(here.parents[1]))
from tools.common import verify,require,sha,copy_dir,write_json

INPUTS=('later-tables','roster-tables','pbr-models','usum-models','switch-models','za-models','battle-forms','voices')


def link(source,dest):
    require(source.is_file() and not dest.exists(),'Bad inventory for '+str(dest))
    dest.parent.mkdir(exist_ok=True,parents=True)
    dest.symlink_to(source)


def library(ctx,root,mods):
    src=Path(ctx['launcher'])/'src'
    lib=root/'src'
    lib.mkdir()
    for file in src.glob('*.js'):shutil.copyfile(file,lib/file.name)
    generated=mods/'later-tables'
    for file in generated.glob('*.js'):shutil.copyfile(file,lib/file.name)
    copy_dir(generated/'generations',lib/'generations')
    db=lib/'generations/gen9.json'
    gen=json.loads(db.read_text())
    for key in ('808','809'):
        require(gen['species'][key].get('ownSpeciesRow'),'Missing redirect row')
        del gen['species'][key]
    write_json(db,gen)
    shutil.copyfile(here/'wide.json',lib/'generations/gen9-abilities.json')
    patch=json.loads((here/'launcher.json').read_text())
    file=lib/'pokemon-packs.js'
    require(sha(file)==patch['base'],'Unexpected upstream pack compiler')
    lines=file.read_text().splitlines(keepends=True)
    for at,count,text in reversed(patch['edits']):lines[at:at+count]=[text]
    file.write_text(''.join(lines))
    require(sha(file)==patch['expected'],'Pack compiler patch mismatch')
    return lib


def models(ctx,root,mods):
    # Assemble an isolated, disposable lookup tree. All links point to verified
    # inputs and are removed before sealing the final bundle.
    base=mods/'usum-models/models'
    switch=mods/'switch-models'
    forms=root/'forms-b'
    variants=root/'forms-overlay-all'
    later=root/'models-all'
    for folder in (forms,variants):
        for f in base.rglob('*'):
            if f.is_file() and f.name!='forms.json':link(f,folder/f.relative_to(base))
        for f in base.glob('*/forms/forms.json'):
            out=folder/f.relative_to(base)
            out.parent.mkdir(exist_ok=True,parents=True)
            shutil.copyfile(f,out)
    for d in (later,variants):
        for f in (switch/d.name).rglob('*'):
            if f.is_file():
                dest=d/f.relative_to(switch/d.name)
                if dest.is_symlink():dest.unlink()
                link(f,dest)
    for f in (mods/'voices').rglob('cry.wav'):
        dst=root/f.relative_to(mods/'voices')
        if dst.is_symlink():dst.unlink()
        link(f,dst)
    for part in ('switch-models','za-models','battle-forms'):
        source=mods/part/'forms-b'
        for f in source.rglob('*'):
            if f.is_file():
                out=forms/f.relative_to(source)
                if out.is_symlink():out.unlink()
                link(f,out)
    for record in json.loads((here/'forms.json').read_text()):
        num=record.pop('national')
        path=forms/str(num)/'forms/forms.json'
        require((path.parent/record['folder']/'model.pkx').is_file(),f'Missing form for {num}')
        rows=json.loads(path.read_text()) if path.exists() else []
        require(not any(x['form']==record['form'] and not x.get('female') for x in rows),'Duplicate form')
        rows.append(dict(record,female=False))
        write_json(path,rows)
    fresh=root/'reveal'
    fresh.mkdir()
    runpy.run_path(str(here.parent/'stock/build.py'))['reveal'](ctx,base,fresh)
    return dict(reveal=str(fresh),usum=str(base),pbr=str(mods/'pbr-models'),models=str(later),forms=str(forms),variants=str(variants))


def build(ctx,dest):
    mods=Path(ctx['mods'])
    for component in INPUTS:verify(mods/component)
    dest.mkdir(parents=True,exist_ok=False)
    with tempfile.TemporaryDirectory(dir=ctx['work']) as tmp:
        root=Path(tmp)
        lib=library(ctx,root,mods)
        paths=models(ctx,root,mods)
        file=root/'base.cpkm'
        job=root/'assembly.json'
        write_json(job,dict(paths,lib=str(lib),colo=ctx['colo'],output=str(file)))
        subprocess.run(['node','--max-old-space-size=8192',here/'compile.cjs',job],check=True)
        with file.open('rb') as f:require(f.read(4)==b'CPKM','Bad roster archive')
        moves=runpy.run_path(str(here/'moves.py'))
        final=dest/'expansion-mega7-v2-bounds-ash3.bin'
        moves['extend'](file,final)
        with final.open('rb') as complete:
            entries=moves['read_chunks'](complete)
            for key,count in [('MOVE',494),('SPEC',759),('LOOK',384),('FORM',377),('FFAC',406),('FBOX',272)]:
                complete.seek(entries[key.encode()][0])
                actual=int.from_bytes(complete.read(4),'big')
                require(actual==count,f'Incomplete {key} section ({actual} vs {count})')
    for key in ('names.tsv','pokemon-scale-5.txt'):
        shutil.copyfile(mods/'roster-tables'/key,dest/key)


if __name__=='__main__':
    ctx=json.loads(Path(sys.argv[1]).read_text())
    build(ctx,Path(ctx['mods'])/'roster-core')
