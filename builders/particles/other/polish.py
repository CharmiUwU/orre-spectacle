"""Adapt specific effects to the host renderer. All input records are owner supplied."""
from pathlib import Path
import sys,struct,math
sys.path.insert(0,str(Path(__file__).resolve().parent))
import rec,hit907
def adapt(data):
 data=bytearray(data)
 (magic,ver,nsets,sets_off,nrec,rec_off,ntex,tex_off,nmesh,mesh_off,rsz)=struct.unpack_from('>4s10I',data,0)
 assert magic==b'MPTC' and ver==2 and rsz==rec.REC_SIZE
 changes=[]
 for k in range(nsets):
  nm,first,count=struct.unpack_from('>48sHH',data,sets_off+0x40*k);nm=nm.split(b'\0')[0].decode()
  if nm not in ('ew0851_00_bom','ew0906_poke_only_2_bullet','ew0920_bullet','ew0920_end','ew0907_bom','ew0907_hit'):continue
  for i in range(first,first+count):
   off=rec_off+i*rsz;original=data[off:off+rsz]
   r=rec.unpack(original);assert rec.pack(r)==original
   hit907.adjust(nm,r,data,tex_off)
   if nm=='ew0851_00_bom' and r['name']=='hit_smoke':
    # The second slot is a 2-channel vector mask (B=0, A=1). The fixed GX combiner
    # uses its luminance as a matte. Leaving its RGB active produces red/green smoke.
    assert struct.unpack_from('>I',data,tex_off+32*r['tex'][1]+16)[0]==0xa33e2072
    r['tex_cin'][1]=1;r['tex_ain'][1]=1;r['tex_gamma'][1]=0
    r['curves'][32:35]=[1.8]*3
   if nm=='ew0906_poke_only_2_bullet' and r['name'].startswith('fragment_'):
    # Preserve the rain of iridescent facets, adapting fragment scale and
    # spacing to the XD frustum. Its velocity is local +Z after emitter tilt.
    assert r['emit_step']==19 and abs(r['em_rot'][0]+math.pi*.5)<.0001
    r['emit_step']=10
    r['size']=[.285]*3
    r['radius']=[.7,.05,.7]
    # Slot 1 is a monochrome glimmer over the prismatic base. The host
    # skips the distortion slot, so keep the tint even at dark texels.
    r['shader_type']=0
    r['tex_cin'][0]=0
    r['tex_ain'][0]=2
    r['color_scale']=1.2 if r['name']=='fragment_ab' else 1.75
   if nm=='ew0906_poke_only_2_bullet' and r['name']=='line_add':
    r['billboard']=5
    r['blend']=1
    r['size']=[.14,1.55,.14]
    r['emit_step']=14
   if nm in ('ew0920_bullet','ew0920_end') and r['mesh']>=0:
    # The Z-A source emitter's tip reaches 2.0 m in the one metre beam.
    # Make it meet the attacker's exact 1.0 m impact endpoint in XD.
    r['size'][1]=1.04
    if r['name']=='core_04':
     r['color'][3]=.55
     r['curves'][32:35]=[.55]*3
     r['curves'][36:39]=[.5]*3
    if r['name']=='tubu':
     r['color'][3]=.45

   if nm in ('ew0920_bullet','ew0920_end') and r['mesh']>=0 and r['rot_axes']==[1,1,0]:
    # The cylinder points up local Y then tilts X+90 to align to +Z.
    # This port uses Rz Ry Rx. Rz*Rx(+90) == Rx(+90)*Ry, preserving the
    # source's axial roll without swinging a field-length cylinder sideways.
    assert r['billboard']==3 and abs(r['rot_init'][0]-math.pi*.5)<.0001
    for t in ('rot_axes','rot_rev_rand','rot_init','rot_init_rand','rot_add','rot_add_rand'):
     r[t][1],r[t][2]=r[t][2],r[t][1]
   new=rec.pack(r)
   if new!=original:
    changes.append((nm,r['name']))
    data[off:off+rsz]=new
 return bytes(data),changes
def place(s):
 if s['pack']=='ew0906_poke_only_2_bullet':
  # Aim directly at the target and arrive with the hit at +28. A one metre
  # longitudinal scale spans the field gap using the tagged beam flag.
  s['group']=0x4005;s['rotate_deg']=[0,0,0];s['scale'][0]['xyz']=[74,74,100/(.26*28)]
 if s['pack'] in ('ew0920_bullet','ew0920_end'):
  s['scale'][0]['xyz']=[31,31,96]
 if s['pack']=='ew0888_charge':
  s['scale'][0]['xyz']=[57,57,57]
