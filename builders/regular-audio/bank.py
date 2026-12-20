"""Read PM_SKILLS media from the user-supplied Wwise bank and matching Switch streams."""
import sys,struct,subprocess,tempfile,wave,hashlib
import numpy as np
from pathlib import Path
from functools import lru_cache
import shutil
import bnk
VGM=shutil.which('vgmstream-cli')
roots={}
def u(d,p=0):return struct.unpack_from('<I',d,p)[0]
def f(d,p=0):return struct.unpack_from('<f',d,p)[0]
@lru_cache(2)
def bank(game):
 path=roots[game]/'audio/wwise/bin/Switch'
 raw=(path/'PM_SKILLS.bnk').read_bytes(); h=bnk.hirc(raw)
 streams={}
 for p in sorted(path.glob('*.pck'),key=lambda p:p.name!='Stream.pck'):
  for key,record in bnk.pck(p).items():
   streams[key]=(p,record)
 return raw,h,bnk.media(raw),streams
def wav32(wem):
 with tempfile.TemporaryDirectory() as tmp:
  a,b=[Path(tmp)/f'a.{x}' for x in ['wem','wav']]
  a.write_bytes(wem)
  subprocess.run([str(VGM),'-i','-o',str(b),str(a)],check=True,capture_output=True)
  with wave.open(str(b),'rb') as w:
   ch,sz,rate,n=w.getparams()[:4]
   assert sz==2
   pcm=np.frombuffer(w.readframes(n),'<i2').reshape(-1,ch).astype('f')/32768.
   if ch==4:pcm=pcm[:,:1] # first-order ambisonic W
   if pcm.shape[1]==1:pcm=pcm.repeat(2,axis=1)
   if rate!=32000:
    # 48 kHz source -> 32 kHz with a 63-tap low-pass and 2x sampling; no delay
    if rate==48000:
     x=np.arange(-31,32)
     c=np.sinc(x/3)*np.kaiser(63,7)
     c=c*(2/c.sum())
     src=np.zeros((2*n,2),dtype='f');src[::2]=pcm
     pcm=np.stack([np.convolve(src[:,i],c,'same')[::3] for i in range(2)],axis=1).astype('f')
    else:
     xx=np.arange(round(n*32000/rate))*rate/32000
     pcm=np.stack([np.interp(xx,np.arange(n),pcm[:,i]) for i in range(2)],axis=1).astype('f')
   return pcm,ch,rate
def props(b,p):
 n=b[p]
 if len(b)<p+1+5*n:return {}
 return {key:p+1+n+i*4 for i,key in enumerate(b[p+1:p+n+1])}
def gain(b,p):
 prop=props(b,p)
 return sum(f(b,prop[k]) for k in (0,6) if k in prop)
def sound_meta(h,s):
 _,x=h[s];par=u(x,23);g=gain(x,28)
 if par in h and h[par][0] in (5,6,7):
  y=h[par][1];g+=gain(y,14)
 return u(x,5),g
def child(h,t):
 if t not in h:return None
 k,x=h[t]
 if k==2:return t
 if k in (5,6):
  return default_sound(h,t)
 return None
@lru_cache(96)
def wem_pcm(media_id,game):
 raw,h,emb,streams=bank(game)
 if media_id in streams:
  p,(off,length)=streams[media_id]
  with p.open('rb') as reader:reader.seek(off);wem=reader.read(length)
  file=p.name
 elif media_id in emb:
  off,length=emb[media_id];wem=raw[off:off+length];file='PM_SKILLS.bnk'
 else:raise KeyError((game,media_id))
 samples,ch,rate=wav32(wem)
 return dict(media_id=media_id,samples=samples,file=file,sha256=hashlib.sha256(wem).hexdigest(),channels=ch,rate=rate)
def decode(event_name,game='scarlet-upd'):
 """All play actions in an event, with delay_ms and gain_db separate. Empty for missing/non-play events."""
 _,h,_,_=bank(game)
 ev=h.get(bnk.fnv1_32(event_name))
 if not ev or ev[0]!=4:return []
 b=ev[1];out=[]
 for aid in struct.unpack_from('<%dI'%b[0],b,1):
  k,a=h[aid]
  if k!=3 or a[1]!=4:continue
  target=u(a,2);sound=child(h,target)
  if sound is None:continue
  media_id,g=sound_meta(h,sound)
  p=props(a,7);delay=u(a,p[15]) if 15 in p else 0
  out.append(dict(**wem_pcm(media_id,game),gain_db=g,delay_ms=delay,event=event_name,action=aid,target=target,sound=sound))
 return out

def default_sound(objs, target, depth=0):
    """the sound a container plays by default"""
    if depth > 6 or target not in objs: return None
    kind, b = objs[target]
    if kind == 2:
        return target
    if kind == 6:   # switch container: its default switch's node
        nfx = b[1]
        # (NodeBaseParams vary; find the children list: a count followed by that many known ids)
        for p in range(20, min(len(b) - 8, 200)):
            n = struct.unpack_from('<I', b, p)[0]
            if 0 < n < 64 and p + 4 + 4 * n <= len(b) and all(i in objs for i in struct.unpack_from('<%dI' % n, b, p + 4)):
                kids = struct.unpack_from('<%dI' % n, b, p + 4)
                dflt = struct.unpack_from('<I', b, p - 5)[0]   # (ulDefaultSwitch, then bIsContinuousValidation)
                q = p + 4 + 4 * n
                m = struct.unpack_from('<I', b, q)[0]; q += 4
                for _ in range(min(m, 256)):
                    sid, c = struct.unpack_from('<II', b, q); ids = struct.unpack_from('<%dI' % c, b, q + 8); q += 8 + 4 * c
                    if sid == dflt and ids:
                        return default_sound(objs, ids[0], depth + 1)
                return default_sound(objs, kids[0], depth + 1)
        return None
    if kind == 5:   # random/sequence: its first child
        for p in range(20, min(len(b) - 8, 300)):
            n = struct.unpack_from('<I', b, p)[0]
            if 0 < n < 64 and p + 4 + 4 * n <= len(b) and all(i in objs for i in struct.unpack_from('<%dI' % n, b, p + 4)):
                return default_sound(objs, struct.unpack_from('<I', b, p + 4)[0], depth + 1)
    return None


