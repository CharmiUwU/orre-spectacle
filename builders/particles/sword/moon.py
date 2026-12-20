"""Keep Moonblast's ring, rising helix and light shaft above the caster's feet."""
def change(pack,n,r,edits):
    if pack!='ew585_charge_under':return
    if n=='light':
        # The bottom of the tall, scrolling light texture leaked under
        # the caster's feet on GX. Reuse this move's soft radial texture.
        r.update(size=[225.,395.,225.],pivot=[0.,0.],em_trans=[0.,174.,0.],
                 tex=[4,-1,-1],billboard=2,depth_write=0,depth_test=1)
        r['color'][3]*=.63
        r['curves'][32:64:4]=[x*.63 for x in r['curves'][32:64:4]]
        edits.append([pack,n,'feathered shaft above feet'])
    if n=='up_line':
        r.update(size=[1.24,1.92,1.24],depth_write=0,depth_test=1,color_scale=.82)
        r['color'][3]=.33
        r['n_alpha_keys'][0]=5
        r['alpha_type'][0]=2
        r['curves'][32:52]=[x for when,v in [(0.,0.),(.19,.33),(.58,.29),(.84,.17),(1.,0.)] for x in (v,v,v,when)]
        edits.append([pack,n,'translucent charge helix'])
