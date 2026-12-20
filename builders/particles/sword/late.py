"""Reconcile one-tick locator lifetimes with the portable emitter release rules."""
def change(pack,n,r,edits):
    if (pack,n) in [('ew450_df_hit','root_empty'),('ew402_seed','null'),('ew508_smoke','spark_cips_pos')]:
        # The host advances a parent's age and removes expired particles
        # before stepping any children. Its first child birth requires life >= 2.
        r['life']={'root_empty':6,'null':22,'spark_cips_pos':2}[n]
        r['color'][3]=0.
        r['alpha_type'][0]=0
        r['depth_write']=0
        edits.append([pack,n,'retain invisible locator through child release',r['life']])
    if pack=='ew450_df_hit':
        if n in ('hit_ring','hit_cross'):
            r['size']=[v*.76 for v in r['size']]
            r['color'][3]*=.64
            r['curves'][32:64:4]=[v*.64 for v in r['curves'][32:64:4]]
            edits.append([pack,n,'temper overlap from 20 bite marks'])
        if n=='tubu':
            r['rate']=3.
            edits.append([pack,n,'limit trailing particles'])
    if pack=='ew402_seed' and 'smoke' in n:
        r['size']=[v*.74 for v in r['size']]
        r['color'][3]*=.51
        r['curves'][32:64:4]=[v*.51 for v in r['curves'][32:64:4]]
        edits.append([pack,n,'keep the descending seeds and target visible through dust'])
    if pack=='ew694_aurora' and n.startswith('Emitter1'):
        # Sword spans a full side of the arena. In our singles shot move the
        # curtain over the caster and allow its original lateral pan.
        ix=['Emitter1','Emitter1_Copy1','Emitter1_Copy1_Copy1'].index(n)
        r.update(em_trans=[[-22.,-12.,-32.],[-15.,-9.,-31.],[-26.,-10.,-30.]][ix],
                 vel_dir_scale=[.18,.14,.26][ix],size=[.52,.32,.38],color_scale=1.3,
                 depth_write=0,depth_test=1,cull=0)
        if ix==0:r['rate']=1.
        r['color'][3]*=.48
        r['curves'][32:64:4]=[v*.48 for v in r['curves'][32:64:4]]
        edits.append([pack,n,'pan the layered aurora in front of the caster'])
    if pack=='ew694_at_light' and n=='glow':
        r['color'][3]*=.68
        r['curves'][32:64:4]=[v*.68 for v in r['curves'][32:64:4]]
        edits.append([pack,n,'moderate floor lighting'])
    if pack in ('ew390_hit','ew482_ground_Poison','ew661_1_at_start01') and n=='kem01_nor':
        r['emit_start']={'ew390_hit':48,'ew482_ground_Poison':28,'ew661_1_at_start01':18}[pack]
        r['color'][3]*=.5
        r['curves'][32:64:4]=[v*.5 for v in r['curves'][32:64:4]]
        edits.append([pack,n,'mist when bubble bursts',r['emit_start']])
    if (pack,n) in [('ew520_df_hit','leaf'),('ew520_df_hit','leaf_Copy1'),('ew614_arrow_rain','grass_fly'),
                    ('ew614_at_under_hex','glow_many_add'),('ew614_at_under_hex','hex_start'),('ew799_df_hit','tubu'),
                    ('ew662_df_bullet01','02_stripe01_add_Copy1'),('ew662_df_bullet01','02_srash01_or_nor_stay_Copy1'),('ew662_df_bullet01','tubu')]:
        r['emit_start']={'ew520_df_hit':18,'ew614_arrow_rain':14,'ew614_at_under_hex':24,
                         'ew799_df_hit':6,'ew662_df_bullet01':12}[pack]
        if n=='grass_fly':r['rate']=2.
        if pack=='ew614_at_under_hex':
            r['color'][3]*=.55
            r['curves'][32:64:4]=[v*.55 for v in r['curves'][32:64:4]]
        edits.append([pack,n,'release debris on last live parent tick',r['emit_start']])
    if pack in ('ew616_blk_rocks','ew616_blk_rocks_scr','ew616_cam_upline'):
        scale=.44 if pack=='ew616_cam_upline' else .32
        alpha=.32 if pack=='ew616_blk_rocks_scr'else .39
        r['size']=[v*scale for v in r['size']]
        r['color'][3]*=alpha
        r['curves'][32:64:4]=[v*alpha for v in r['curves'][32:64:4]]
        r['depth_write']=0
        r['rate']=max(1.,r['rate']*.56)
        edits.append([pack,n,'keep dark foreground rocks clear of the lens'])
    if pack=='ew614_at_arrow':
        r['size']=[v*.61 for v in r['size']]
        if n not in ('kona','hex_fly','tubu_fly'):
            r['color'][3]*=.55
            r['curves'][32:64:4]=[v*.55 for v in r['curves'][32:64:4]]
        edits.append([pack,n,'separate projectile rain from luminous launch'])
    if pack=='ew614_muzzle_under':
        r['size']=[v*.64 for v in r['size']]
        r['rate']=max(1.,r['rate']*.53)
        edits.append([pack,n,'fit charge ring to caster'])
