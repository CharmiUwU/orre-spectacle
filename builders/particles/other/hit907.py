"""Narrow XD adaptation for Fickle Beam's two smoke emitters, preserving source cues."""
import struct
def adjust(nm,r,data,tex_off):
 def tex(i):
  assert r['tex'][i]>=0
  return struct.unpack_from('>I',data,tex_off+32*r['tex'][i]+16)[0]
 if nm=='ew0907_bom' and r['name']=='smoke':
  assert r['mesh']>=0 and tex(0)==0xe2448eb2 and tex(1)==0xa33e2072
  # The host expands local distances by target height. Keep the fiery shells
  # concentrated behind the subject and let the outer rings span the frame.
  assert abs(r['vel_dir_scale']-.2)<1e-6 and r['vel_dir']==[0,-1,0]
  r['vel_dir_scale']=.035
  r['vel_all']=.034
  r['size']=[.84]*3
 elif nm=='ew0907_hit' and r['name']=='smoke01':
  assert r['mesh']==-1 and tex(0)==0x3af2d9dd and tex(1)==0x9efe787a
  # The source subtracts a scrolling flow map from a plume mask. The GX
  # intermediate can go negative before the opacity stage. Multiplying the
  # plume by inverse flow instead retains turbulence and all four soft edges.
  assert r['tex_ablend'][0]==2 and r['tex_ain'][1]==0
  r['tex_ablend'][0]=0
  r['tex_ain'][1]=3
  r['vel_dir_scale']=.012
