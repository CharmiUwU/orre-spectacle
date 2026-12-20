"""Run the pinned port's PBR converter on the owner's already extracted files."""
import json
import os
from pathlib import Path
import sys

# The converter installs its own headless Blender module adapters on import.
# Some Homebrew Python builds initialize a different sitecustomize first.
sys.modules.pop('sitecustomize',None)


def convert(ctx, dest, numbers):
    src=Path(ctx['port'])/'tools/pbr2pkx'
    sys.path.insert(0,str(src))
    import make_models
    if not Path(ctx['pbr']).is_dir():
        raise ValueError('Choose the extracted PAL Battle Revolution files directory.')
    work=Path(ctx['work'])/'pbr-tools'
    work.mkdir(exist_ok=True)
    pins=json.loads((src/'downloads.json').read_text())
    os.environ['GAMECUBE_ADDON']=str(make_models.addon(pins,str(work)))
    os.environ['PBR2PKX_JOBS']='2'
    os.environ.pop('PBR2PKX_GAMECUBE_DISC', None)
    from hashlib import sha256
    from pathlib import Path as File
    if ctx.get('numbers'):
        build=dest
    else:
        # Reuse finished models after an interruption only with the same source files.
        sys.path.insert(0,str(File(__file__).resolve().parents[2]))
        from tools.common import files, sha, copy_dir, git
        key=sha256(sha(File(__file__)).encode()+git(ctx['port'],'rev-parse','HEAD').encode())
        for name,path in files(File(ctx['pbr'])):
            key.update(name.encode()+b'\0'+sha(path).encode())
        build=work/('models-'+key.hexdigest())
    sys.argv=['make_pack.py','--by-number','--keep',ctx['pbr'],str(build),'Battle Revolution',*map(str,numbers)]
    import make_pack
    make_pack.main()
    if any(not (build/str(n)/filename).is_file() for n in numbers for filename in ('model.pkx','model-shiny.pkx','pokemon.json')):
        raise ValueError('The Battle Revolution conversion is incomplete.')

    if build!=dest: copy_dir(build,dest)


if __name__=='__main__':
    ctx=json.loads(Path(sys.argv[1]).read_text())
    convert(ctx,Path(ctx.get('destination',Path(ctx['mods'])/'pbr-models')),ctx.get('numbers',range(1,494)))
