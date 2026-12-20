"""Render the selected XD rooms locally without loading a game or needing a window."""
import ctypes as ct
import hashlib
import json
import math
import os
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image

here=Path(__file__).resolve().parent
sys.path.insert(0,str(here.parents[1]))
from tools.common import require,sha
rooms=runpy.run_path(str(here.parent/'rooms/build.py'))
width,height=1280,720


def layer(values,indices,n,default):
    if values is None:return np.tile(default,(len(indices),1))
    values=np.asarray(values,dtype=np.float32)
    if len(values)==len(indices):return values
    if len(values)==n:return values[indices]
    return np.tile(default,(len(indices),1))


def scene(scenes):
    for sc in scenes:
        for model in sc.models:
            for me in model.meshes:
                if me.is_hidden or not len(me.vertices) or not len(me.faces):continue
                xyz=np.array(me.vertices,dtype=np.float32)*10
                if me.bone_weights is None and me.parent_bone_index is not None:
                    mat=np.array(model.bones[me.parent_bone_index].world_matrix,dtype=np.float32)
                    xyz=xyz@mat[:3,:3].T+mat[:3,3]
                index=np.array([i for f in me.faces for i in f],dtype=np.int32)
                require(len(index)>0 and index.min()>=0 and index.max()<len(xyz),'Room index out of bounds')
                triangles=[]
                start=0
                for face in me.faces:
                    triangles.extend((start,start+i,start+i+1) for i in range(1,len(face)-1))
                    start+=len(face)
                if not triangles:continue
                uv=layer(me.uv_layers[0].uvs if me.uv_layers else None,index,len(xyz),(0.,0.))
                rgba=layer(me.color_layers[0].colors if me.color_layers else None,index,len(xyz),(1.,1.,1.,1.))
                if rgba.shape[1]==3:rgba=np.c_[rgba,np.ones(len(rgba))]
                verts=np.c_[xyz[index],uv,rgba][np.asarray(triangles)]
                mat=me.material
                image=None
                wrap=(0,0)
                if mat:
                    tex=next((t for t in mat.texture_layers if t.image is not None and not t.is_bump),None)
                    if tex:
                        image=tex.image
                        wrap=tuple({'CLAMP':0,'MIRROR':2}.get(mode.name,1) for mode in (tex.wrap_s,tex.wrap_t))
                        verts[:,:,3:5]*=(tex.repeat_s or 1,tex.repeat_t or 1)
                    if not me.color_layers and mat.diffuse_color:verts[:,:,5:8]*=mat.diffuse_color[:3]
                    if mat.alpha is not None:verts[:,:,8]*=mat.alpha
                if image:
                    w,h,data=image.width,image.height,image.pixels
                else:w,h,data=1,1,b'\xff'*4
                require(0<w<=8192 and 0<h<=8192 and len(data)==4*w*h,'Bad texture size')
                # Some unused UV channels in the disc files use NaN as a sentinel.
                np.nan_to_num(verts[:,:,3:5],copy=False,nan=0.,posinf=0.,neginf=0.)
                require(verts.shape[2]==9 and np.isfinite(verts).all(),f'Invalid room mesh {verts.shape} {np.isfinite(verts).all()} {me.name} {np.shape(uv)} {np.shape(rgba)}')
                yield np.ascontiguousarray(verts,dtype=np.float32),data,w,h,*wrap


def camera(meshes,options):
    # Intersect vertical and horizontal rays with the room, then set the camera
    # back far enough to show the field without placing it through the wall.
    tri=np.concatenate([v[:,:,:3] for v,*_ in meshes])
    a=tri[:,0]
    e=tri[:,1]-a
    f=tri[:,2]-a
    def cast(origin,direction):
        p=np.cross(direction,f)
        det=(p*e).sum(axis=1)
        valid=np.abs(det)>1e-6
        det[~valid]=1
        t=np.subtract(origin,a)
        u=(t*p).sum(axis=1)/det
        q=np.cross(t,e)
        v=(q*direction).sum(axis=1)/det
        d=(q*f).sum(axis=1)/det
        return d[valid&(u>=-1e-6)&(v>=-1e-6)&(u+v<=1.000001)]
    heights=cast([0.,0.,0.],[0.,1.,0.])
    ground=heights[np.argmin(np.abs(heights))] if heights.size else 0.
    ceiling=(heights[heights>ground+6]-ground-6).min(initial=4000)
    radius=1200.
    for i in range(8):
        angle=i*math.pi/8
        dist=cast([0.,ground+14.,0.],[math.sin(angle),0.,math.cos(angle)])
        radius=min(radius,np.abs(dist).min(initial=4000))
    radius=max(40.,min(200.,radius*.42))
    h=min(ceiling*.45,radius*.2+4)*options.get('h',1.)
    d=radius*options.get('rad',1.)
    az=math.radians(options.get('az',35.))
    eye=np.array([math.sin(az)*d,ground+h,math.cos(az)*d])
    forward=np.array([0.,ground+h*options.get('look',.7),0.])-eye
    forward/=np.linalg.norm(forward)
    right=np.array([math.cos(az),0.,-math.sin(az)])
    up=np.cross(right,forward)
    focal=.5*height/math.tan(math.radians(options.get('fov',56.))*.5)
    return eye,np.stack([right,up,forward],axis=1),focal


def render(draw,meshes,options):
    rgb=np.empty((height,width,3),np.uint8)
    rgb[:]=np.linspace(*options.get('sky',[[85,145,203],[207,232,248]]),height)[:,None,:]
    depth=np.zeros((height,width),np.float32)
    eye,matrix,focal=camera(meshes,options)
    for v,data,w,h,s,t in meshes:
        v[:,:,:3]=(v[:,:,:3]-eye)@matrix
        draw(rgb.ctypes.data,depth.ctypes.data,width,height,focal,v.ctypes.data,len(v),bytes(data),w,h,s,t)
    coverage=float(np.count_nonzero(depth))/depth.size
    require(coverage>.10,'Insufficient visible geometry')
    if 'exposure' in options:
        rgb=np.clip(rgb*options['exposure'],0,255).astype(np.uint8)
    return Image.fromarray(rgb),coverage


def init_raster(lib):
    draw=ct.CDLL(str(lib)).draw
    ptr,i=ct.c_void_p,ct.c_int
    draw.argtypes=[ptr,ptr,i,i,ct.c_float,ptr,i,ct.c_char_p,i,i,i,i]
    draw.restype=None
    return draw


def from_import(sc,options,path):
    draw=init_raster(os.environ['VENUE_RASTER'])
    picture,coverage=render(draw,list(scene([sc])),options)
    picture.save(path,quality=88,subsampling=0)
    print(f'Preview coverage {coverage:.1%}',flush=True)


def build(ctx,dest,selected=None):
    src=Path(ctx['launcher'])/'scripts/3ds2pkx'
    work=Path(ctx['work'])
    sys.path.insert(0,str(src))
    import make_models
    tools=work/'room-tools'
    tools.mkdir(exist_ok=True)
    os.environ['GAMECUBE_ADDON']=str(work/'pbr-tools/addon')
    addon=make_models.addon(json.loads((src/'downloads.json').read_text()),str(tools))
    sys.path[:0]=[str(src/'stubs'),str(addon)]
    sys.modules.pop('sitecustomize',None)
    import sitecustomize
    dest.mkdir(parents=True,exist_ok=True)
    settings=json.loads((here/'cameras.json').read_text())
    cache=work/'venue-pictures'
    cache.mkdir(exist_ok=True)
    sig=(sha(here/'triangles.c')+sha(Path(__file__))).encode()
    with tempfile.TemporaryDirectory(dir=work) as tmp:
        lib=Path(tmp)/'raster.dylib'
        subprocess.run(['clang','-O3','-std=c11','-dynamiclib',here/'triangles.c','-o',lib],check=True)
        draw=init_raster(lib)
        import hsd_survey
        own={**ctx,'packs':[]}
        for row,name,data in rooms['archives'](own):
            if selected and row not in selected:continue
            options=settings.get(str(row),{})
            key=hashlib.sha256(sig+data+json.dumps(options,sort_keys=True).encode()).hexdigest()
            preview=cache/(key+'.jpg')
            if not preview.exists():
                path=Path(tmp)/Path(name).name
                path.write_bytes(data)
                picture,coverage=render(draw,list(scene(hsd_survey.load(str(path)))),options)
                fresh=Path(tmp)/'frame.jpg'
                picture.save(fresh,quality=88,subsampling=0)
                os.replace(fresh,preview)
                path.unlink()
                print(f'Rendered arena {row} ({coverage:.1%})',flush=True)
            with Image.open(preview) as img:
                require(img.size==(width,height) and img.format=='JPEG','Invalid arena preview')
                img.verify()
            (dest/f'{row:02d}.jpg').write_bytes(preview.read_bytes())
    if not selected:
        expected=97 if 'stadiums' in ctx['packs'] else 44
        require(len(list(dest.glob('*.jpg')))==expected,'Incomplete arena previews')


if __name__=='__main__':
    ctx=json.loads(Path(sys.argv[1]).read_text())
    build(ctx,Path(ctx['out'])/'Previews',set(map(int,sys.argv[2:])))
