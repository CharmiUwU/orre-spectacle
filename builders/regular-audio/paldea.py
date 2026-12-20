"""Schedule the local Switch sound layers on the 60 Hz playback timeline."""
import numpy as np
import bank
RATE=32000
def active(d):
 return sorted([c for c in d['events'] if c['selected']],key=lambda c:c['start'])
def refactor(name):
 if name.startswith('ATK'):return 0
 if name.startswith('DEF'):return 1
 return None
def source_pan(q,c):
 name=c['target']
 # Roll off the horizontal bias for center-screen and remote events.
 who=refactor(name)
 if who is None:
  for a in q:
   if a['start']>c['start']:break
   if a['target']==name and a['command'] in ('GameObject/SetTranslation','GameObject/AttachTransform'):
    via=refactor(a['args'].get('Target',''))
    if via is not None:who=via
 if who is None:
  s=name.lower()
  if 'hit' in s or 'impact' in s or s.startswith('df'):who=1
  elif 'charge' in s or s.startswith('at'):who=0
 return 0. if who is None else (-.16 if who==0 else .16)
def mix(d,game='scarlet-upd'):
 q=active(d)
 n=round(d['frames']*RATE/60)
 audio=np.zeros((2,n,2),np.float32)
 log=[];unplayed=[]
 for c in q:
  if not c['command'].startswith('Audio/') or c['args'].get('SkipOnly'):continue
  name=c['args']['EventName']
  layers=bank.decode(name,game)
  if not layers:
   unplayed.append([name,c['start']]);continue
  pan=source_pan(q,c)
  for data in layers:
   y=data['samples'];g=10**(data['gain_db']/20)
   a=round((c['start']/60+data['delay_ms']/1000)*RATE)
   if a>=n:
    unplayed.append([name,c['start']]);continue
   length=min(n-a,len(y))
   for side in range(2):
    bias=(-pan if side else pan)
    scale=np.sqrt(np.array([1-bias,1+bias],np.float32))
    audio[side,a:a+length]+=g*y[:length]*scale
   meta={k:v for k,v in data.items() if k!='samples'}
   log.append(dict(**meta,tick=c['start'],owner=c['target'],pan=pan,sample=a,length=length,source_length=len(y)))
 peak=float(np.abs(audio).max())
 assert peak>1.e-5,(d['script'],unplayed)
 # Rebalance each whole cue once so its layers retain their relative gains.
 gain=min(.88/peak,2.)
 audio*=gain
 fade=min(n,round(.018*RATE))
 audio[:,-fade:]*=np.linspace(1,0,fade)[None,:,None]
 return np.rint(audio*32767).astype('<i2')
