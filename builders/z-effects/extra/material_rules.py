"""Ultra Sun model conversions extending the owner's existing Mega shader compiler."""
from common import *
from megafx import CA, CC, KA, REG0
from megafx import make_temp as _temp, skeleton as _skeleton, Tev as _Tev, write_material as _write_material

def make_temp(tev, s, o, alpha, reg):
    if not alpha and o[0].startswith('t') and o[1]=='r':
        inv=o[2]
        c=(12,15,9,15,0,0,0,reg) if inv else (15,15,15,9,0,0,0,reg)
        a=(7,7,7,CA['A0' if reg==REG0 else 'A1'],0,0,0,reg)
        tev.stage(int(o[0][1]),'rgbr',12,28,c,a)
        return
    if not (alpha and o[0] == 'k' and o[2]):
        return _temp(tev, s, o, alpha, reg)
    # GX konst cannot simultaneously source 1.0 and an arbitrary channel.
    # Store one in the requested temporary, then evaluate temp*(1 - K).
    k = tev.konst_reg(tev.konst_of[s])
    z = CA['ZERO']
    one = CA['A0' if reg == REG0 else 'A1']
    c = (15,15,15, CC['C0' if reg == REG0 else 'C1'], 0,0,0,reg)
    tev.stage(255, 'rgba', 12, 0, c, (z,z,z, CA['KONST'], 0,0,0,reg))
    tev.stage(255, 'rgba', 12, KA[o[1]] + k, c, (one,z,CA['KONST'],z, 0,0,0,reg))

class ZTev(_Tev):
    def konst_reg(self, constant):
        if self.konst == [0,1,3,4] and constant == 5:
            # The ground and fissure shaders use K5.a after four RGB slots.
            # The sentinel is only legal for that final alpha selection.
            return 4
        return super().konst_reg(constant)

# A number of props rely entirely on the second PICA lighting input.
# Preserve their source normals, material constants and the actual
# geometry by evaluating the missing lighting contribution at vertices.
_read_model=gfmodel.read_gfmodel
def read_model(data):
    gf=_read_model(data)
    for mesh in gf['meshes']:
        for sm in mesh['submeshes']:
            tag=sm['name']
            if tag not in ('handMT','hand_MT','tamaMT') or sm.get('has_color') or not sm.get('normals'):continue
            m=next(a for a in gf['materials'] if a['name']==tag)
            if m['fsh'] not in ('handMT_Manual','hand_MT_Manual','tamaMT_Manual'):continue
            white=any(t['name']=='fxmt_3_white_a.tga' for t in m['tex_coords'])
            if tag=='tamaMT' and not white:continue
            first,last=m['constants'][0],m['constants'][2]
            sm['colors']=[];sm['has_color']=True
            for x,y,z in sm['normals']:
                diff=max(0.,min(1.,.39*x+.83*y-.39*z))
                rim=(1.-min(1.,abs(z)))**4
                spec=max(0.,min(1.,.31*x+.46*y-.83*z))**11
                if tag=='tamaMT':
                    lum=.25+.63*diff+.12*rim
                    rgb=(lum,lum,lum)
                else:
                    # Pale glove or ice, per the 3DS shader's base and highlight.
                    rgb=tuple((.56+.35*diff)*first[k]+(.21*diff+.14*rim)*last[k]+.28*spec+.03 for k in range(3))
                sm['colors'].append((*rgb,1.))
    return gf
gfmodel.read_gfmodel=read_model

def write_material(mat):
    m=mat['m'];tag=m['name'];tev=mat['tev']
    if tag in ('handMT','hand_MT'):
        tev.konst=[];tev.stages=[]
        tev.stage(255,'rgba',12,0,(15,15,15,10,0,0,0,0),(7,7,7,6,0,0,0,0))
    if tag=='tamaMT' and any('white_a.' in u['name'] for _,u in mat['units']):
        # Preserve each bomb's flashing red/steel animated K0 in addition
        # to a dark blue edge and the broad specular highlight.
        tev.konst=[4,0];tev.stages=[]
        tev.stage(255,'rgba',12,0,(15,15,15,14,0,0,3,0),(7,7,7,6,0,0,0,0))
        tev.stage(255,'rgba',13,0,(15,14,10,0,0,0,0,0),(7,7,7,6,0,0,0,0))
    if tag=='aura_enbMT':
        # Keep the animated spectral edge, but let the original violet
        # field and portals remain visible through it.
        mat['konst']=[bytes.fromhex('06493500')+row[4:] for row in mat['konst']]
    if any(s[3] == 32 for s in tev.stages):
        assert tev.konst == [0,1,3,4] and tev.stages[-1][3] == 32
        assert all(s[3] not in (29,32) and s[2] != 29 for s in tev.stages[:-1])
        assert mat['m']['name'] in ('Comb4_jiware','kazan_zimen_MT','shadow_MT','shadow_add_MT','last_dorm_MT')
        # Pack the final alpha track in the otherwise unused K1.a channel.
        mat['konst'] = [row[:7]+row[23:24]+row[8:] for row in mat['konst']]
        tev.stages[-1][3] = 29
    return _write_material(mat)

def skeleton(bones):
    # The light gates' locator-only meshes use zero bind scale as a hide key.
    # Invert the non-degenerate frame. The original zero scale is retained
    # during posing, so hidden dummies stay hidden until explicitly animated.
    return _skeleton([dict(b,scale=tuple(v or 1. for v in b['scale'])) for b in bones])

megafx.Tev = ZTev
megafx.skeleton = skeleton
megafx.make_temp = make_temp
megafx.write_material = write_material

from megafx import bake_part as _bake_part
def bake_part(*args,**kwargs):
    part = _bake_part(*args,**kwargs)
    for batch in part['batches']:
        assert batch['bone'] < part['nbones']
        assert batch['count'] <= 65535
    return part
megafx.bake_part = bake_part

from megafx import operand_input as _operand_input, emit_stage as _emit_stage, REG1
def operand_input(op,alpha,ctx):
    src,comp,inv=op
    # The existing GX swap table 3 maps red to alpha. Read that alpha as
    # colour for single-channel masks instead of treating the map as RGB.
    if not inv and not alpha and comp=='r' and src.startswith('t'):
        unit=int(src[1])
        if ctx['tex'] in (None,unit) and ctx['swap'] in (None,'rgbr'):
            ctx['tex']=unit
            ctx['swap']='rgbr'
            return CC['TEXA']
        return None
    return _operand_input(op,alpha,ctx)

def emit_stage(tev,s,colour,alpha,cop,aop,cscale,ascale):
    if cop!=9 and aop!=9:
        return _emit_stage(tev,s,colour,alpha,cop,aop,cscale,ascale)
    # PICA ADD_MULT (9) clamps the sum before multiplying. A spare colour
    # or alpha register preserves PREV when the multiplier reads PREV.
    _emit_stage(tev,s,colour[:2] if cop==9 else colour,alpha[:2] if aop==9 else alpha,
                2 if cop==9 else cop,2 if aop==9 else aop,1 if cop==9 else cscale,1 if aop==9 else ascale)
    if cop==9:tev.stages[-1][4]=tev.stages[-1][4][:-1]+(REG1,)
    if aop==9:tev.stages[-1][5]=tev.stages[-1][5][:-1]+(REG1,)
    _emit_stage(tev,s,[('reg1','rgb',0),colour[2]] if cop==9 else [('prev','rgb',0)],
                [('reg1','a',0),alpha[2]] if aop==9 else [('prev','a',0)],int(cop==9),int(aop==9),
                cscale if cop==9 else 1,ascale if aop==9 else 1)
megafx.operand_input=operand_input
megafx.emit_stage=emit_stage
