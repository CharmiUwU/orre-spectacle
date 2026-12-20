"""Z-specific conversions extending the owner's existing Mega shader compiler."""
import struct, math, megafx, gfmodel, gfmotion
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

def write_material(mat):
    fire_impact(mat)
    eve_stage(mat)
    tev = mat['tev']
    forest_floor(mat)
    ring_floor(mat)
    if mat['m']['name']=='handMT' and not mat['units']:
        # Shadow hands carry only painted vertex lighting. Recreate the
        # dark-violet gradient instead of adding the fallback light twice.
        tev.konst=[0,2];tev.stages=[]
        pal=bytes.fromhex('692085ff')
        mat['konst']=[row[:8]+pal+row[12:] for row in mat['konst']]
        tev.stage(255,'rgba',12,0,(15,15,15,14,0,0,0,0),(7,7,7,6,0,0,0,0))
        tev.stage(255,'rgba',13,0,(0,14,10,15,0,0,0,0),(7,7,7,6,0,0,0,0))
    if mat['m']['name']=='Comb3_nor' and any('string201' in u['name'] for _,u in mat['units']):
        # The original silk shader mixes a moving flow into a pale base.
        # An unlit fragment buffer would otherwise produce black stripes.
        tev.konst=[3,4];tev.stages=[]
        tev.stage(255,'rgba',12,0,(15,15,15,14,0,0,0,0),(7,7,7,6,0,0,0,0))
        tev.stage(0,'rgba',13,0,(0,14,8,15,0,0,0,0),(7,7,7,6,0,0,0,0))
        tev.stage(1,'rgba',12,0,(0,14,8,15,0,0,0,0),(7,7,7,6,0,0,0,0))
    if mat['m']['name']=='tiki_giant_m':
        # The final PICA layer reads fragment lighting. A literal white
        # fallback erased the whole guardian. Use the original amber and
        # gold palette, texture mask and baked vertex illumination.
        tev.konst=[0,2];tev.stages=[]
        tev.stage(0,'rgba',12,28,(15,8,14,15,0,0,0,0),(7,7,7,4,0,0,0,0))
        tev.stage(255,'rgba',13,28,(0,14,10,15,0,0,0,0),(7,7,7,0,0,0,0,0))
    if any(s[3] == 32 for s in tev.stages):
        assert tev.konst == [0,1,3,4] and tev.stages[-1][3] == 32
        assert all(s[3] not in (29,32) and s[2] != 29 for s in tev.stages[:-1])
        assert mat['m']['name'] in ('Comb4_jiware','kazan_zimen_MT','shadow_MT','shadow_add_MT','last_dorm_MT')
        # Pack the final alpha track in the otherwise unused K1.a channel.
        mat['konst'] = [row[:7]+row[23:24]+row[8:] for row in mat['konst']]
        tev.stages[-1][3] = 29
    return _write_material(mat)

def forest_floor(mat):
    """Recover the albedo of the forest path and the attack double.
    The 3DS shader mixes extra texture inputs from fragment lighting."""
    m=mat['m']
    if m['name']=='fxmt_ez_2_726_bg_kg01':
        # PICA source times destination colour equals GX destination
        # times source colour. Alpha blending here would paint a gray
        # plane over the entire grass and dirt floor of the forest.
        assert (m['blend_src'],m['blend_dst'])==(4,0)
        m.update(blend_src=0,blend_dst=2)
        return
    ground=m['name']=='fxmt_ez_2_726_bg_jime01'
    double=any('pm0819_11_Body1.' in u['name'] for _,u in mat['units'])
    if not (ground or double):return
    tev=mat['tev']
    tev.konst=[1] if ground else []
    tev.stages=[]
    if ground:
        # Shade the first texture with K1 and a small contribution from
        # the moss layer, avoiding a white input from constant vertex alpha.
        tev.stage(0,'rgba',12,0,(15,8,14,15,0,0,0,0),(7,7,7,6,0,0,0,0))
        tev.stage(1,'rgba',12,0,(15,8,13,0,0,0,3,0),(7,7,7,6,0,0,0,0))
    else:
        tev.stage(0,'rgba',12,0,(15,15,15,8,0,0,0,0),(7,7,7,6,0,0,0,0))

def ring_floor(mat):
    name=mat['m']['name']
    if name not in ('ez_2_tora_BG_ground00_m','ez_2_tora_BG_ground01_m'):return
    # The unlit gray wrestling mat takes its warm reflected light from
    # the animated ring. Tint it without losing the original canvas grain.
    tev=mat['tev']
    tev.stages=[];tev.konst=[0]
    mat['konst']=[bytes.fromhex('bb6865ff')+row[4:] for row in mat['konst']]
    tev.stage(0,'rgba',12,0,(15,8,14,15,0,0,0,0),(7,7,7,6,0,0,0,0))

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
        if batch['bone'] == 255:
            # Unassigned rigid vertices use a 0xff sentinel, no skin palette.
            assert part['name'] == 'ez_2_tiki_BG_hahen'
            batch['bone'] = 0
        assert batch['bone'] < part['nbones']
        assert batch['count'] <= 65535
    return part
megafx.bake_part = bake_part

def fire_impact(mat):
    # The native dome shader depends on 3DS lighting and fragment buffer
    # feedback. Recover its moving flow pattern with the original red and
    # gold material constants. 5/8 coverage keeps the target legible.
    m=mat['m']
    if m['name']!='bomMT1' or m['fsh']!='bomMT1_Manual':return
    tev=mat['tev']
    m.update(blend_enabled=True,blend_src=6,blend_dst=7,depth_write=False,alpha_test=False)
    tev.konst=[0,1];tev.stages=[]
    tev.stage(255,'rgba',12,3,(15,15,15,14,0,0,0,0),(7,7,7,6,0,0,0,0))
    tev.stage(0,'rgba',13,3,(0,14,8,15,0,0,0,0),(7,7,7,6,0,0,0,0))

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

def eve_stage(mat):
    """Keep the three authored sky layers and scroll animation. A lit-white
    fallback vertex formerly saturated the entire sky on this unlit mesh."""
    m=mat['m']
    tag=m['name']
    if tag not in ('bg_eevee_MT','cloud','backdrop1','shine'):return
    if not any('bg_ez_2_eie' in unit['name'].lower() for _,unit in mat['units']):return
    tev=mat['tev']
    if tag=='bg_eevee_MT':
        # Cinematic indigo sky with moving lavender and violet nebulae.
        tev.konst=[0,1,2];tev.stages=[]
        for j in range(3):
            tev.stage(j,'rgba',12+j,28,(15,8,14,15 if not j else 0,0,0,0,0),(7,7,7,4,0,0,0,0))
        pal=bytes.fromhex('342978ff 7e619bff 744f8bff')
        mat['konst']=[pal+row[len(pal):] for row in mat['konst']]
    else:
        # Leave subtle silhouettes, light moving clouds and stars visible.
        scale={'cloud':'796db0ff','backdrop1':'755896ff','shine':'746aabff'}[tag]
        idx=len(tev.konst)
        tev.konst.append(5)
        mat['konst']=[row[:20]+bytes.fromhex(scale) for row in mat['konst']]
        tev.stage(255,'rgba',12+idx,28,(15,0,14,15,0,0,0,0),(7,7,7,0,0,0,0,0))
