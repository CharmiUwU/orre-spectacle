"""Adjustments to Scarlet source records for the ordinary GX renderer.

The placement uses cm. The shapes themselves retain the source's metres.
"""
import math
def gx_adjust(p):
    # GX does not inherit a parent particle's size on its child instance.
    # In particular the hammer prop is authored in centimetres and attached
    # to a .01-scale control particle, while the surrounding set is in metres.
    for rec in p.records:
        if rec['parent']>=0 and rec['inherit'][1]:
            factor=rec['inherit_rate'][1]
            parent=p.records[rec['parent']]
            rec['size']=[a*(1.+factor*(b-1.)) for a,b in zip(rec['size'],parent['size'])]
    if p.name=='ew0835_beam':
        # The beam is authored centered around Y=0 with pivot.y=2. A mesh
        # particle in GX has no pivot, so rebake this exact centering here.
        for i in {r['mesh'] for r in p.records if r['name'].startswith(('beam_core_', 'beam_aura_')) and r['mesh']>=0}:
            m=p.meshes[i]
            m['pos'][:,1]=(m['pos'][:,1]+1.)*.625
    elif p.name=='ew0876_at_beam':
        # Align +Y onto the beam hook's +Z before applying its distance.
        # These cylinders have em_rot.y=pi and use billboard 3.
        for rec in p.records:
            if rec['mesh']>=0:
                rec['rot_axes'][0]=1
                rec['rot_init'][0]=-math.pi*.5
                # The dormant 8 degree/frame X spin must remain dormant
                # after enabling X to map the beam's longitudinal axis.
                rec['rot_add'][0]=0.
                rec['rot_add_rand'][0]=0.
                rec['rot_init_rand'][0]=0.
    if p.name in ('ew0861_spin_lop','ew0905_bullet02','ew0892_charge','ew0902_chasen'):
        # The native scripts Fade these infinite-life particles. The
        # converted flag was off, retaining opaque disks after impact.
        for rec in p.records:
            if rec['infinite_life'] and not rec['fade_alpha']:
                rec['fade_alpha']=1
                rec['fade_time']=max(4,rec['fade_time'])
    if p.name.startswith('ew0834_'):
        for rec in p.records:
            # Preserve hue separation inside the foam at display gamma.
            # Original HDR values were saturating before GX alpha blending.
            alpha,width = {
                'ew0834_charge_core':(.50,.84), 'ew0834_start_under':(.70,.86),
                'ew0834_charge':(.63,.9), 'ew0834_move_wave':(.67,.75),
                'ew0834_jump':(.47,.78), 'ew0834_hit':(.55,.78),
                'ew0834_water_around':(.65,.85)
            }[p.name]
            if rec['name']=='grow2_add':alpha,width=.19,.65
            if rec['name'] in ('water','water_front','splash_add','sprash_L'):
                rec['rate']=max(1.,rec['rate']*.54)
                alpha*=.67
            if rec['name']=='grain_around':rec['rate']*=.65
            rec['color_scale']=min(rec['color_scale'],1.35 if rec['mesh']<0 else 1.65)
            rec['em_color0'][3]*=alpha
            rec['size']=[width*v for v in rec['size']]
    if p.name.startswith('ew0861_'):
        for rec in p.records:
            if rec['name'].startswith(('spin_b','spin_f','up_wind')):
                rec['em_color0'][3]*=.6
                rec['color_scale']=min(rec['color_scale'],1.6)
            if rec['name'].startswith('icepillar'):
                rec['size']=[.81*x for x in rec['size']]
    for rec in p.records:
        # These parent nodes spawn their own child particles. The source never
        # draws geometry for the control point itself.
        if rec['mesh']<0 and all(i<0 for i in rec['tex']) and rec['child_count']:
            rec['size']=[0.,0.,0.]
            rec['em_color0'][3]=0.
    # Scarlet's camera-distance fades are in metres. The guest renderer
    # compares those distances in unscaled scene cm.
    for rec in p.records:
        if rec['far_on']:
            rec['far_alpha']=[100.*v for v in sorted(rec['far_alpha'])]
        if rec['near_on']:
            rec['near_alpha']=[100.*v for v in sorted(rec['near_alpha'])]
        if rec['shader_type']==2 and rec['tex'][1]>=0 and p.textures[rec['tex'][1]]['name']=='cpt_4_circle0001_m':
            # The second sampler is a two-channel UV vector, never colour.
            # GX uses the original particle's smoke/albedo and flow masks
            # while treating the unimplemented offset lookup as neutral.
            rec['shader_type']=0
            rec['tex_cin'][1]=1;rec['tex_ain'][1]=2
            rec['custom']=0
            rec['em_color0'][3]*=.74
    if p.name in ('ew0902_chawan','ew0902_chasen'):
        for rec in p.records:
            # The prop follows the small caster as it pours, not the
            # opponent's scale. Preserve its +40 degree 180..184 tilt.
            def animate(slot,kind,keys):
                curve=[float(kind),0.,len(keys),0.]
                for f,v in keys:curve.extend([*v,float(f)])
                start=slot*36
                rec['anim'][start:start+36]=curve+[0.]*(36-len(curve))
            if rec['mesh']<0:continue
            assert rec['anim'][0]<0
            animate(0,1,[(0,[0,0,0]),(167,[0,0,0]),(171,[40,0,0])])
            x,y,z=rec['em_trans'];a=math.radians(40)
            animate(1,2,[(0,[x,y,z]),(167,[x,y,z]),(171,[x,y*math.cos(a)-z*math.sin(a),y*math.sin(a)+z*math.cos(a)])])
    if p.name in ('ew0902_hit','ew0902_matcha_stream'):
        for rec in p.records:
            if rec['name'] in ('kemuri01','kemuri02','Emitter1'):
                rec['tex_ablend'][0]=0
                rec['tex_ain'][1]=2;rec['tex_cin'][1]=1
                rec['em_color0'][3]*=.72
                rec['size']=[v*.74 for v in rec['size']]
    if p.name=='ew0893_hammer':
        for rec in p.records:
            if rec['parent']>=0 and rec['blend']==1:rec['em_color0'][3]*=.34
    if p.name=='ew0856_table':
        for rec in p.records:
            if rec['name'] in ('table','shari01','shari02','shari03','neta01','neta02','neta03'):
                rec['custom']=0;rec['cull']=0
                rec['alpha_threshold']=.025
                rec['tex_ain']=[2,2,2];rec['tex_ablend']=[0,0];rec['alpha_proc']=0
                rec['color_scale']=1.0
    if p.name in ('ew0876_charge','ew0876_muzzle','ew0876_df_hit','ew0876_hit_bom'):
        for rec in p.records:
            rec['em_color0'][3]*=.58
            rec['color_scale']=min(1.4,rec['color_scale'])
            rec['size']=[v*.78 for v in rec['size']]
    if p.name=='ew0835_beam':
        for rec in p.records:
            if rec['name'].startswith(('beam_core_','beam_aura_')):
                rec['size'][0]*=.76;rec['size'][2]*=.76
                rec['color_scale']=min(1.45,rec['color_scale'])
    if p.name in ('ew0915_bullet','ew0890_muzzle','ew0890_hit'):
        for rec in p.records:
            if rec['shader_type']==1 and rec['mesh']<0:
                rec['em_color0'][3]*=.22
                rec['size']=[x*.64 for x in rec['size']]
    # Projection volumes describe the region where the source shader paints
    # the floor. For GX keep the textured horizontal footprint of the same
    # volume. Its side walls have degenerate UVs.
    for mesh in p.meshes:
        if mesh['name']!='cpm_decal01':continue
        tri=mesh['idx'].reshape(-1,3)
        mesh['idx']=tri[(mesh['pos'][tri,1] > .49).all(1)].ravel()
        assert len(mesh['idx'])==6
        mesh['pos'][:,1]=.002
        mesh['nrm'][:]=[0,1,0]
        for r in p.records:
            if r['mesh']>=0 and p.meshes[r['mesh']] is mesh:
                r['cull']=0;r['depth_test']=1;r['depth_write']=0
    if p.name=='ew0869_aura':
        for r in p.records:
            if r['name'].startswith('noiseScrol'):
                # The red charge's UV vector cannot act as opaque colour.
                # Use its second sampler for smoke coverage, with scrolling
                # noise on the colour channel and the original particle life.
                r['custom']=r['shader_type']=r['alpha_proc']=0
                r['tex_cin']=[1,0,0];r['tex_ain']=[2,0,2]
                r['tex_ablend']=[0,0]
                r['em_color0'][3]*=.88
                r['blend']=0 if r['name'].endswith('_dist') else 1
    if p.name in ('ew0891_fire','ew0915_start','ew0915_bullet'):
        for r in p.records:
            if r['name'] in ('fire_blue02','line_under'):
                # Retain scrolling flame detail inside the outer fire mask.
                r['tex_ablend']=[0,0];r['tex_ain']=[0,2,0]
                r['em_color0'][3]*=.8
                r['color_scale']=min(1.48,r['color_scale'])
    if p.name=='ew0915_angry':
        for r in p.records:
            if 'lineSmk' in r['name']:
                r['shader_type']=r['custom']=0
                r['tex_cin']=[1,0,0];r['tex_ain']=[2,0,2]
                r['tex_ablend']=[0,0];r['em_color0'][3]*=.52
    if p.name=='ew0883_snow':
        for r in p.records:
            # Frame the snowfall around the caster. Use just the soft source
            # snow mask for coverage, without the two scrolling breakup maps.
            r['radius']=[2.5,2.7,2.5]
            r['size']=[.092]*3
            r['tex_ain']=[0,2,2];r['tex_ablend']=[0,0]
            r['depth_write']=0;r['alpha_threshold']=.04
            r['uv'][0:8]=[0.,0.,0.,0.,0.,0.,1.,1.]
            r['alpha_proc']=0;r['curves'][39]=.13
            r['em_trans'][1]=1.85 if r['name'].endswith('1') else 1.35
    if p.name in ('ew0878_hit','ew0878_bom','ew0878_impact','ew0878_nigiyakasi'):
        for r in p.records:
            if r['name'].startswith(('frash_loop','Fire_under','line_pre','glow','Bom_many','maguma_storm','bom_center')):
                r['em_color0'][3]*=.54
                r['color_scale']=min(1.3,r['color_scale'])
    if p.name in ('ew0904_hit_09','ew0904_hit_10','ew0904_hit_11','ew0904_hit_05'):
        for r in p.records:
            if 'smoke' in r['name'].lower() or 'kemuri' in r['name'].lower():
                r['em_color0'][3]*=.68
