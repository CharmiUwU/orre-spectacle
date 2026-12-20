"""Keep Thousand Waves in the charging shot until the defender is shown."""
def positions(pk,start):
    if pk=='ew615_bullet' and start==58:
        return 8,[(0.,3.,465.),(0.,3.,465.),(0.,3.,465.)],[.32,.60,.87]
    if pk=='ew615_bullet' and start==196:
        return 5,[(0.,350.,255.),(0.,57.,0.)],[]
    if pk=='ew615_wave':
        return 5,[(0.,50.,0.)],[.88]
    return None
def placement(s):
    if s['conditions'].get('side')==2:return
    q=positions(s['pack'],s['start'])
    if not q:return
    tag,offsets,scales=q
    assert len(offsets)==len(s['track']) and len(scales)==len(s['scale'])
    for t,v in zip(s['track'],offsets):
        if tag==8:t.update(kind='camera',node=None,side_param=None,ref=None)
        else:t.update(kind='ground',node='point 0',side_param=1,ref=None)
        t['offset']=list(v)
    for t,v in zip(s['scale'],scales):t['xyz']=[v]*3
    s['anchor']={k:s['track'][0][k]for k in ('kind','node','offset','side_param','ref')}
