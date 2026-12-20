"""Adapt the authored Dragon Ascent camera offsets to the flight shot."""
def positions(pk,at):
    # Keep key times, the windup, the chase into the distance and inbound flight.
    # The source uses a screen-sized sky. GX's solid dome and near plane otherwise
    # occlude the projectile during both its ascent and descent.
    if pk=='ew620_bullet01':
        return [(-76.,-68.,465.),(48.,64.,730.)],[.81,.25]
    if pk in ('ew620_sun_flash','ew620_flashA'):
        return [(31.,41.,470.)],[.48,.86]
    if pk=='ew620_at_arrow':
        return [(31.,41.,470.)],[]
    if pk=='ew620_bullet02' and at==158:
        return [(31.,41.,470.),(-52.,-34.,355.)],[]
    if pk=='ew620_bullet02' and at==200:
        return [(0.,465.,240.),(0.,0.,35.)],[.72,1.07]
    return None
def placement(s):
    if s['conditions'].get('side')==2:return
    a=s['start']
    q=positions(s['pack'],a)
    if q:
        offsets,scales=q
        assert len(offsets)==len(s['track']) and len(scales)==len(s['scale'])
        for t,v in zip(s['track'],offsets):
            if a<200:t.update(kind='camera',node=None,side_param=None,ref=None)
            t['offset']=list(v)
        for t,v in zip(s['scale'],scales):t['xyz']=[v]*3
        s['anchor']={k:s['track'][0][k]for k in ('kind','node','offset','side_param','ref')}
def change(pk,n,r,edits):
    if pk in ('ew620_bullet01','ew620_flashA','ew620_sun_flash','ew620_at_arrow'):
        r.update(depth_test=0,depth_write=0)
        if pk=='ew620_at_arrow':r['size']=[v*.47 for v in r['size']]
        edits.append([pk,n,'allow sky effects in front of the stadium dome'])
    if pk=='ew620_bullet02':
        r['size']=[x*.69 for x in r['size']]
        if r['mesh']>=0 or n in ('core','core_add'):
            r['depth_test']=0
            r['depth_write']=0
        edits.append([pk,n,'reduce passing projectile for close camera'])
    if pk in ('ew620_guntai_hit','ew620_big_hit'):
        r['size']=[x*.79 for x in r['size']]
        r['color'][3]*=.72
        r['curves'][32:64:4]=[v*.72 for v in r['curves'][32:64:4]]
        edits.append([pk,n,'taper final splash'])
