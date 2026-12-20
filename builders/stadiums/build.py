"""Recreate each venue independently, then assign its permanent arena ID."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import runpy
import sys
import subprocess
import tempfile

here=Path(__file__).resolve().parent
models=here.parent/'gmax-models'
sys.path[:0]=[str(here),str(here.parents[1]),str(models),str(here.parent/'motion')]
from tools.common import require,sha,source,write_json
from tools.gcdisc import Disc,Fsys
import stage_pack

def profile(row,folder):
    recipes=json.loads((here/'profiles.json').read_text())
    for name,tag in row['scripts'].items():
        change=recipes[tag]
        require(name==change['name'] and name.isidentifier(),'Invalid stadium profile name')
        lines=(here/(name+'.py')).read_text().splitlines(keepends=True)
        for start,count,new in reversed(change['edits']):
            lines[start:start+count]=[new]
        data=''.join(lines).encode()
        require(hashlib.sha256(data).hexdigest()==tag,'Invalid stadium converter revision')
        (folder/(name+'.py')).write_bytes(data)


def convert(row,folder):
    profile(row,folder)
    sys.path[:0]=[str(folder),os.environ['STAGE_CONVERTER']]
    sys.modules.pop('sitecustomize',None)
    import stage_rdat as encoder
    import stage_read as reader
    s=row['scene']
    src=s['source']
    name=s['name']
    if src[0]=='pbr':
        sys.path.insert(0,os.environ['PBR_TOOL'])
        import fsys
        archive=Path(os.environ['PBR_STAGES'])/(src[1]+'.fsys')
        out=folder/src[1]
        out.mkdir()
        for i,e in enumerate(fsys.entries(archive.read_bytes())):
            if e.type==2:(out/f'{i:02}-{e.id:08x}-t2.sdr').write_bytes(e.data())
        os.environ['ROM_PBR']=str(folder)
        import pbr_stage_read as pbr
        stage=pbr.read_pbr(src[1],name,**(s.get('pbr') or {}))
    elif src[0]=='usum':
        stage=reader.read_usum([int(a) for a in src[1:]],name,**({'uv_shift':s['uv_shift']} if 'uv_shift' in s else {}))
    elif src[0]=='sword':
        opts={k:s[k] for k in ('vertex_colours','uv_shift') if k in s}
        stage=reader.read_sword(src[1],src[2:] or None,name,**opts)
    elif src[0]=='trinity':
        stage=reader.read_source(src,name)
    elif src[0] in ('za','za-scene'):
        stage=reader.read_any(src,name)
    else:raise ValueError('Unknown arena source')
    # Capture the uncompressed room before serialization. The importer has
    # the UVs, colors and alpha layers available here for the gallery.
    original=encoder.compose_scene
    draw=runpy.run_path(str(here.parent/'previews/build.py'))['from_import']
    def capture(sc,*args,**kwargs):
        draw(sc,row['camera'],folder/'picture.jpg')
        return original(sc,*args,**kwargs)
    encoder.compose_scene=capture
    data,_=encoder.build(stage,s['fit'],os.environ['TEMPLATE'])
    (folder/'room.rdat').write_bytes(data)


def template(ctx,tools):
    disc=Disc(ctx['xd'])
    try:
        name,=[k for k in disc.files if k.lower().endswith('d4_dome_2_bf.fsys')]
        fs=Fsys(disc.read(name))
        for entry in fs.entries:
            if entry.type in (1,14):
                (tools/str(entry.type)).write_bytes(fs.extract(entry))
    finally:disc.f.close()


def build(ctx,dest,selected=None):
    work=Path(ctx['work'])
    scripts=Path(ctx['launcher'])/'scripts/3ds2pkx'
    sys.path.insert(0,str(scripts))
    import make_models
    addon=work/'pbr-tools'
    addon.mkdir(exist_ok=True)
    os.environ.pop('GAMECUBE_ADDON',None)
    os.environ['GAMECUBE_ADDON']=str(make_models.addon(json.loads((scripts/'downloads.json').read_text()),str(addon)))
    with tempfile.TemporaryDirectory(dir=work) as tmp:
        tools=Path(tmp)
        runpy.run_path(str(models/'build.py'))['compile_tools'](ctx,tools)
        bc=source('bcdec',work,ctx.get('bcdec'))
        subprocess.run(['clang','-std=c11','-O3','-I',bc,here/'texdec6.c','-o',tools/'texdec6'],check=True)
        template(ctx,tools)
        os.environ.update(ROM_ALOLA=ctx['usum'],SWORD_BIN=str(Path(ctx['sword'])/'bin'),
            ROM_ZA=ctx['za-base'],ROM_SCARLET=ctx['scarlet'],STAGE_CONVERTER=str(scripts),
            PBR_TOOL=str(Path(ctx['port'])/'tools/pbr2pkx'),LIGHT_DECODER=str(tools/'texdec6'),
            PBR_STAGES=ctx['pbr-stages'],TEMPLATE=str(tools/'1'))
        entries=json.loads((here/'venues.json').read_text())
        require([e['id'] for e in entries]==list(range(66,119)),'Wrong arena order')
        render=here.parent/'previews'
        raster=tools/'triangles.dylib'
        subprocess.run(['clang','-O3','-std=c11','-dynamiclib',render/'triangles.c','-o',raster],check=True)
        os.environ['VENUE_RASTER']=str(raster)
        cameras=json.loads((render/'cameras.json').read_text())
        previews=Path(ctx.get('out',dest))/'Previews'
        previews.mkdir(parents=True,exist_ok=True)
        version=sha(render/'triangles.c')+sha(render/'build.py')
        cache=work/'venues'
        cache.mkdir(exist_ok=True)
        if selected:entries=[r for r in entries if r['id'] in selected]
        def one(row):
            i=row['id']
            output=cache/(row['expected']+'.rdat')
            row['camera']=cameras.get(str(i),{})
            key=hashlib.sha256((version+row['expected']+json.dumps(row['camera'],sort_keys=True)).encode()).hexdigest()
            jpg=cache/(key+'.jpg')
            if output.exists() and jpg.exists():
                require(sha(output)==row['expected'],f'Changed cached arena {i}')
            else:
                with tempfile.TemporaryDirectory(dir=cache) as scratch:
                    folder=Path(scratch)
                    path=folder/'scene.json'
                    write_json(path,row)
                    with (cache/f'{i}.log').open('wb') as log:
                        status=subprocess.run([sys.executable,'-I','-B',Path(__file__).resolve(),path,'room'],
                                              stdout=log,stderr=subprocess.STDOUT,cwd=folder)
                    if status.returncode:
                        print('Failed arena',i,'see',cache/f'{i}.log',flush=True)
                        return None
                    source_file=folder/'room.rdat'
                    actual=sha(source_file)
                    if actual!=row['expected']:
                        print('Mismatch arena',i,source_file.stat().st_size,actual[:12],flush=True)
                        return None
                    if not output.exists():source_file.rename(output)
                    require(sha(output)==row['expected'],f'Changed cached arena {i}')
                    (folder/'picture.jpg').rename(jpg)
            from PIL import Image
            with Image.open(jpg) as image:
                require(image.format=='JPEG' and image.size==(1280,720),'Invalid venue preview')
                image.verify()
            (previews/f'{i:02d}.jpg').write_bytes(jpg.read_bytes())
            print('Verified arena',i,row['archive']['name'],flush=True)
            return dict(row['archive'],rdat=output,rel=tools/'14')
        with ThreadPoolExecutor(max_workers=2) as pool:
            stages=list(pool.map(one,entries))
        missing=[r['id'] for r,v in zip(entries,stages) if not v]
        require(not missing,f'Venues failed checks: {missing}. See the numbered logs in {cache}.')
        if selected:return
        dest.mkdir(parents=True,exist_ok=True)
        stage_pack.build(dict(stages=stages),dest/'stadiums-6.bin')


if __name__=='__main__':
    job=Path(sys.argv[1])
    ctx=json.loads(job.read_text())
    if sys.argv[2:]==['room']:convert(ctx,job.parent)
    else:build(ctx,Path(ctx['mods'])/'stadiums')
