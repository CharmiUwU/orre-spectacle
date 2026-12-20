"""Adapt the author's Sword velocity-facing pillar model to the port's stage coordinates."""
import math
def change(pack,n,r,edits):
    if pack not in ('ew444_rock','ew444_shock','ew444_hit'):return
    if n.startswith('gloundpillar'):
        secondary=n.endswith('Copy1')
        # Pillars point along the mesh's Z axis. A live view-facing basis sent the
        # tips through the floor halfway into the effect. Anchor the local axes
        # to the stage and rotate the tip from +Z up to +Y.
        r.update(billboard=3,rot_axes=[1,1,1],rot_init=[-1.73,0.,-.25],rot_init_rand=[.34,math.tau,.50],
                 rot_add=[0.0]*3,rot_add_rand=[0.0]*3,rot_rev_rand=[0,0,0],
                 vel_all=2.8 if secondary else 1.8,
                 radius=[92.]*3 if secondary else [64.]*3,div_circle=[10 if secondary else 7,0],
                 size=[19.,21.,24.] if secondary else [25.,28.,42.],size_rand_pct=[28.,28.,27.])
        r['n_scale_keys']=7
        scale=[(.42,.45,.04,0.),(.89,.93,.89,.04),(1.04,1.08,1.04,.075),(.98,1.,.91,.16),(.94,.96,.78,.32),(.65,.7,.32,.53),(.03,.03,.01,.72)]
        r['curves'][128:156]=[q for knot in scale for q in knot]
        edits.append([pack,n,'stage-aligned rising stone with shorter settle'])
    if pack=='ew444_shock'and n in ('smok','glow') or pack=='ew444_hit' and n=='dust':
        alpha={'smok':.58,'glow':.63,'dust':.64}[n]
        r['color'][3]*=alpha
        r['curves'][32:64:4]=[x*alpha for x in r['curves'][32:64:4]]
        if n=='smok':
            r['size']=[x*.78 for x in r['size']]
            r['rate']=1.
        edits.append([pack,n,'thin dust at impact'])
