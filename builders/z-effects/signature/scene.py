"""SESD stage, lighting and tint cues adapted to the visible XD arena."""
from megafx import EV_BACKDROP,EV_STAGE,EV_TINT

def scene_events(i,recs):
 events=[]
 for r in recs:
  s,e=r.first,r.last
  if r.command==0x7b:
   value=tuple(r.f(k) for k in range(3))+(min(.72,r.f(3)),)
   # The background is a complete replacement during the aerial charge.
   # Clear XD's arena before drawing the far-side skyline and actors.
   if i==967 and 206<=s<340:value=(.018,.05,.13,1.)
   events.append((s,e,EV_BACKDROP,0,0,0,0,value))
  elif r.command==0x7c:
   # In XD keep some light on the stadium even for black void shots.
   # A partially translucent backdrop also erases stale depth before redraw.
   visible,flag=r.i(0),r.i(1)
   events.append((s,e,EV_STAGE,1,flag,visible,0,()))
   value=(0.,0.,0.,0.) if visible else (.015,.02,.06,.70)
   events.append((s,e,EV_BACKDROP,0,0,0,0,value))
  elif r.command==0x16:
   value=tuple(r.f(k) for k in range(5,8))+(min(.77,r.f(8)),)
   events.append((s,e,EV_TINT,r.i(0),0,0,0,value))
 return events
