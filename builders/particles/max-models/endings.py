"""Blend the Sword end cues inside XD's playback window without moving the hit."""
from survey import *
def endings(p,d):
 m=get(d,44,'I')[0];nk,ko=get(d,m+16,'II')
 touched=[];pulse_count=0
 for j in range(nk):
  off=m+ko+j*64;k=name(d,off,32)
  if k in ('return','return-switch'):
   # Only the background pulse on recall. Leave every action, switch,
   # entrance, size and camera key at the supplied times and amplitudes.
   ns,so=get(d,off+40,'II')
   for i in range(ns):
    target=m+so+32*i
    if get(d,target,'hhH') not in ((24,31,333),(78,85,333)):continue
    assert get(d,target+12,'4f')==struct.unpack('>4f',struct.pack('>4f',1.,.3,.8,.3))
    struct.pack_into('>4f',d,target+12,.38,.10,.31,.54)
    pulse_count+=1
  if not k.startswith(('gmax-','max-')) or k.endswith('-shock') or k not in p.keys:continue
  ns,so=get(d,off+40,'II')
  end=max((get(d,s+50,'h')[0] for pk,s in p.sets(k) if not d[s+55]),default=0)
  start=m+so
  rows=[bytearray(d[start+32*i:start+32*(i+1)]) for i in range(ns)]
  # In the source, white (or black) may still fill the screen on the final
  # in-move shot. The companion fade-back runs over Sword's next camera.
  # On the port it never plays. Bring the pair inside the last shot.
  for i,r in enumerate(rows):
   a,b,cmd,size=get(r,0,'hhHB')
   if cmd!=197 or a<end-42 or get(r,24,'f')[0]<.94 or a>=end-5:continue
   ret=next((x for x in rows[i+1:] if get(x,4,'HB')==(196,size)),None)
   if not ret or get(ret,2,'h')[0]<end:continue
   peak=max(a+2,min(b,end-max(5,min(12,(end-a)//2))))
   struct.pack_into('>h',r,2,peak)
   struct.pack_into('>f',r,24,.31 if get(r,12,'f')[0]>=.5 else .44)
   struct.pack_into('>hh',ret,0,peak,end-1)
   touched.append(k)
  if k in ('gmax-smite','gmax-finale','max-fairy'):
   for row in rows:
    a,b,c=get(row,0,'hhH')
    if c==337 and a==30:
     struct.pack_into('>hh',row,0,26,35)
     struct.pack_into('>f',row,12,.23)
    if c==337 and a==38:struct.pack_into('>hh',row,0,36,47)
    if c==337 and a==79:struct.pack_into('>f',row,12,.29)
   rows.sort(key=lambda row:get(row,0,'h')[0])
   d[start:start+32*ns]=b''.join(rows)
  if k in ('max-ghost','gmax-terror'):
   for row in rows:
    a,b,c=get(row,0,'hhH')
    if c==337 and a in (3,64):struct.pack_into('>f',row,12,.28 if a==3 else .36)
    if k=='max-ghost':
     if c==197 and a==253:struct.pack_into('>f',row,24,.42)
     if c==196 and a==281:struct.pack_into('>h',row,2,292)
     if c==337 and a==282:struct.pack_into('>f',row,12,.19)
   d[start:start+32*ns]=b''.join(rows)
  if k in ('max-rock','gmax-volcalith'):
   # Let the actual moving shadow carry the blackout as the rock drops.
   for row in rows:
    a,b,c=get(row,0,'hhH')
    if c==197 and a in (163,191):struct.pack_into('>f',row,24,.58 if a==163 else .48)
   d[start:start+32*ns]=b''.join(rows)
  if k=='gmax-oneblow':
   for row in rows:
    a,b,c=get(row,0,'hhH')
    if c==197 and a==217:struct.pack_into('>f',row,24,.34)
    if c==197 and a==244:struct.pack_into('>f',row,24,.23)
   d[start:start+32*ns]=b''.join(rows)
  if k=='gmax-fireball':
   # Keep the travel arc visible through both camera cuts.
   for row in rows:
    a,b,c=get(row,0,'hhH')
    if c==197 and a==104:struct.pack_into('>f',row,24,.29)
    if c==337 and a in (120,143,198):struct.pack_into('>f',row,12,.19)
   d[start:start+32*ns]=b''.join(rows)
  # Several Sword commands leave additive glare on until the next scene.
  # Recover at the last cue, before XD gives back its own battle camera.
  if k in ('max-grass','gmax-sweetness','gmax-tartness','gmax-rapidflow','gmax-stunshock','gmax-depletion'):
   row=next(x for x in reversed(rows) if get(x,4,'H')==(337,))
   if k=='gmax-depletion':
    # Both c332 off and c341 clear the same dim. Use the redundant c332
    # slot for the release while keeping every visibility and motion cue.
    tail=next(x for x in rows if get(x,0,'hhH')==(288,288,332))
    assert any(get(x,0,'hhH')==(289,289,341) for x in rows)
    struct.pack_into('>hh',row,0,223,269)
    struct.pack_into('>f',row,12,.36)
    tail[:]=row
    struct.pack_into('>hh',tail,0,269,end-1)
    row=tail
   struct.pack_into('>f',row,12,0.)
   if k in ('max-grass','gmax-sweetness','gmax-tartness'):struct.pack_into('>h',row,2,112)
   if k=='gmax-stunshock':struct.pack_into('>h',row,2,end-1)
   d[start:start+32*ns]=b''.join(rows)
  # The runtime exits this loop at the first future command. Keep all commands
  # in ascending time order, including on frames with model visibility cues.
  if k in touched:
   rows.sort(key=lambda r:get(r,0,'h')[0])
   d[start:start+32*ns]=b''.join(rows)
 assert pulse_count==4
 return touched
