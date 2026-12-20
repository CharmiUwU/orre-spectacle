"""Compile later species, variants and Z-A forms from selected Switch RomFS inputs."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import runpy
from concurrent.futures import ThreadPoolExecutor

here=Path(__file__).resolve().parent
support=here.parent/'gmax-models'
shared=runpy.run_path(str(support/'build.py'))
sys.path[:0]=[str(here),str(here.parent/'motion')]
from tools.common import PINS,files,copy_dir,require,seal,verify,sha,write_json

ART=('model.pkx','model-shiny.pkx','face.png','face-shiny.png','body.png','body-shiny.png')


def prepare(ctx,revision):
    sys.path.append(str(Path(ctx['launcher'])/'scripts/3ds2pkx'))
    sys.modules.pop('sitecustomize',None)
    os.environ['SKIN_SIZE']='auto'
    if 'sword-base' in ctx:os.environ['SWORD_BIN']=str(Path(ctx['sword-base'])/'bin')
    for key in ('scarlet-base','scarlet','za-base'):
        if key in ctx:os.environ['ROM_'+key]=ctx[key]
    if revision==4:
        # The published generation table selected the earlier neutral Melmetal.
        os.environ['FIXES4_LIFT']='off'
    import variants
    if revision>=3:
        variants._normalised_paths()
        variants._form_colours()
    if revision>=4:
        import final4_build,fixes4
        final4_build._sword_hidden()
        fixes4.install()
        fixes4.install_sword()
    if revision:
        import skinbake
        skinbake.install(log=lambda *a:None)


def convert(t,fs,dest):
    import switch2pkx
    game=t['game']
    mid=t['model']
    if game=='sword-base':
        import run_sword,sword
        pak=Path(os.environ['SWORD_BIN'])/'archive/pokemon'/(mid+'.gfpak')
        model=sword.load(str(pak),mid)
        model['materials']=run_sword.materials(model)
        rare=sword.load(str(pak),mid,shiny=True)
        shiny={k:dict(rare['texture_data'].get(k+'_rare') or rare['texture_data'].get(k) or v,name=k+'_rare')
               for k,v in model['texture_data'].items()}
    else:
        import run_trinity,trinity
        folder,layout=run_trinity.where('za' if game=='za-base' else 'scarlet',mid)
        model=trinity.load(fs,folder,mid,256,layout=layout,colour_variant=t['variant'])
        model['materials']=run_trinity.materials(model['materials_raw'],model['material_textures'])
        run_trinity.see_through(model,fs,folder,layout)
        shiny={}
        for material,key in model['material_textures'].items():
            rare=model['shiny_material_textures'].get(material)
            src=model['shiny_texture_data'].get(rare) or model['texture_data'][key]
            shiny[key]=dict(src,name=src['name'] if 'rare' in src['name'] else src['name']+'_rare')
    require(model['meshes'],'Empty model '+mid)
    for size in (256,128):
        _,info=switch2pkx.convert_pair(model,shiny,mid[:24],str(dest),size,log=lambda *a:None)
        if max(info['bytes'],info['shiny_bytes'])<=8<<20:break
    require(all((dest/n).is_file() for n in ART),'Incomplete conversion '+mid)


def worker(ctx,rows):
    prepare(ctx,rows[0]['pass_no'])
    import run_trinity
    key=rows[0]['game']
    fs=None if key=='sword-base' else run_trinity.fs_for(key)
    try:
        for t in rows:
            cache=Path(t['cache'])
            try:
                with tempfile.TemporaryDirectory(dir=cache.parent) as tmp:
                    output=Path(tmp)/'result'
                    output.mkdir()
                    convert(t,fs,output)
                    seal(output)
                    output.rename(cache)
                print('Converted',t['sub'],flush=True)
            except Exception as exc:
                print('Failed',t['sub'],type(exc).__name__,str(exc)[:220],flush=True)
    finally:
        if fs:fs.f.close()


def build(ctx,dest):
    work=Path(ctx['work'])
    sys.path.append(str(Path(ctx['launcher'])/'scripts/3ds2pkx'))
    import make_models
    tools=work/'pbr-tools'
    tools.mkdir(exist_ok=True)
    os.environ.pop('GAMECUBE_ADDON',None)
    os.environ['GAMECUBE_ADDON']=str(make_models.addon(json.loads((Path(ctx['launcher'])/'scripts/3ds2pkx/downloads.json').read_text()),str(tools)))
    targets=json.loads((here/'targets.json').read_text())
    require(len({r['sub'] for r in targets})==311,'Wrong model count')
    if 'model_sets' in ctx:
        subset=set(ctx['model_sets'])
        require(subset and subset.issubset({'models-all','forms-b','forms-overlay-all'}),'Unknown model set')
        targets=[r for r in targets if r['sub'].split('/')[0] in subset]
        require(targets,'Empty model set')
        # Orre limits one stock model to 8 MiB. Use the compact unbaked
        # Malamar conversion in that mode, preserving the full game model.
        if 'stock-za' in ctx['packs']:
            for t in targets:
                if t['sub']=='forms-b/687/forms/mega-malamar':t['pass_no']=0
    cache=work/'switch-models'
    cache.mkdir(exist_ok=True)
    sig=hashlib.sha256(json.dumps(PINS,sort_keys=True).encode())
    for tree in (here,support,here.parent/'motion'):
        for name,p in files(tree):
            if '__pycache__' not in name:sig.update(sha(p).encode())
    groups={}
    for key in ('scarlet-base','scarlet','za-base','sword-base'):
        if not any(t['game']==key for t in targets):continue
        stamp=sig.copy()
        if key!='sword-base':
            for suffix in ('trpfd','trpfs'):stamp.update(sha(Path(ctx[key])/'arc'/('data.'+suffix)).encode())
        for t in targets:
            if t['game']!=key:continue
            token=stamp.copy()
            token.update(json.dumps(t,sort_keys=True).encode())
            if key=='sword-base':
                token.update(sha(Path(ctx[key])/'bin/archive/pokemon'/(t['model']+'.gfpak')).encode())
            location=cache/token.hexdigest()
            t['cache']=str(location)
            if location.exists():verify(location)
            else:groups.setdefault((key,t['pass_no']),[]).append(t)
    with tempfile.TemporaryDirectory(dir=work) as tmp:
        shared['compile_tools'](ctx,Path(tmp))
        batches=[rows[i:i+15] for rows in groups.values() for i in range(0,len(rows),15)]
        def launch(pair):
            index,rows=pair
            job=Path(tmp)/f'{index}.json'
            write_json(job,dict(ctx=ctx,rows=rows))
            subprocess.run([sys.executable,'-I','-B',Path(__file__).resolve(),job,'batch'],check=True)
        with ThreadPoolExecutor(max_workers=2) as pool:list(pool.map(launch,enumerate(batches)))
    missing=[r['sub'] for r in targets if not Path(r['cache']).exists()]
    require(not missing,f'Incomplete conversions {missing[:12]}')
    for t in targets:
        output=dest/t['sub']
        require(output.resolve().is_relative_to(dest),'Invalid destination')
        copy_dir(Path(t['cache']),output)
        (output/'SHA256SUMS').unlink()


if __name__=='__main__':
    job=json.loads(Path(sys.argv[1]).read_text())
    if sys.argv[2:]==['batch']:worker(**job)
    else:build(job,Path(job['mods'])/'switch-models')
