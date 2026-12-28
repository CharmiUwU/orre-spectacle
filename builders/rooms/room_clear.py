"""How far an arena is clear around the middle of its field, per direction and height band, in XD units.

Every triangle is sampled on a barycentric grid; only points higher than 3 units (0.3 m) count."""
import sys
import threading
import numpy as np
import hsd_survey

# The importer walks the scene by recursion: an arena needs a deep stack, which only a new thread gets.
sys.setrecursionlimit(200000)
threading.stack_size(512 * 1024 * 1024)
BANDS = [3, 15, 30, 50, 80, 120, 200]      # band k: heights BANDS[k]..BANDS[k+1]
NS = 72                                    # directions, 5 degrees each


def points(path):
    """the sampled points of all triangles, in pieces"""
    for sc in hsd_survey.load(path):
        for m in sc.models:
            for me in m.meshes:
                if getattr(me, 'is_hidden', False): continue
                v = np.array(me.vertices, dtype=float) * 10.0   # metres; an XD unit is 0.1 m
                if not len(v): continue
                if me.bone_weights is None and me.parent_bone_index is not None:
                    W = np.array(m.bones[me.parent_bone_index].world_matrix, dtype=float)
                    v = (np.c_[v, np.ones(len(v))] @ W.T)[:, :3]
                tris = []
                for f in me.faces:
                    for i in range(1, len(f) - 1): tris.append((f[0], f[i], f[i + 1]))
                if not tris: continue
                t = np.array(tris)
                a, b, c = v[t[:, 0]], v[t[:, 1]], v[t[:, 2]]
                yield np.vstack([a,b,c])
                lengths=np.maximum(np.linalg.norm(b-a,axis=1),np.linalg.norm(c-a,axis=1))
                # A whole triangle above or below the field cannot affect a band.
                lo=np.minimum(np.minimum(a[:,1],b[:,1]),c[:,1])
                hi=np.maximum(np.maximum(a[:,1],b[:,1]),c[:,1])
                indexes=np.nonzero((lengths>3.0)&(hi>=2.9999)&(lo<=200.0001))[0]
                divisions=np.minimum(lengths[indexes]/3.0,300).astype(int)+1
                for n in np.unique(divisions):
                    u,w=np.meshgrid(np.linspace(0,1,n+1),np.linspace(0,1,n+1))
                    selected=(u+w)<=1
                    u,w=u[selected,None],w[selected,None]
                    edges=indexes[divisions==n]
                    step=max(1,100000//len(u))
                    for offset in range(0,len(edges),step):
                        group=edges[offset:offset+step]
                        origin=a[group,None,:]
                        yield (origin+u*(b[group,None,:]-origin)+w*(c[group,None,:]-origin)).reshape(-1,3)


def profile(chunks):
    """[directions, bands]: the distance of the nearest point, 999 where there is none"""
    result=np.full((NS,len(BANDS)-1),999.0)
    for p in chunks:
        p=p[(p[:,1]>=BANDS[0]) & (p[:,1]<BANDS[-1])]
        if not len(p): continue
        radius=np.hypot(p[:,0],p[:,2])
        angle=((np.degrees(np.arctan2(p[:,2],p[:,0]))%360)//(360/NS)).astype(int)
        band=np.searchsorted(BANDS,p[:,1],side='right')-1
        ok=angle<NS
        np.minimum.at(result,(angle[ok],band[ok]),radius[ok])
    return result
