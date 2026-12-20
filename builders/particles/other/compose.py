def active(d):
 return sorted([c for c in d['events'] if c['selected']],key=lambda c:c['start'])
def refactor(name):
 if name.startswith('ATK'):return 0
 if name.startswith('DEF'):return 1
 return None
def triggers(q):
 return sorted(set(c['start'] for c in q if c['args'].get('Trigger')=='damage_trigger' and refactor(c['target'])==1))
def timeline(d,r,national=None,source='scarlet'):
 n=national or d['national']
 q=active(d)
 frames=d['frames']
 attacks=[c for c in q if c['command']=='Title/Battle/AttackMotion' and refactor(c['target'])==0]
 hits=triggers(q)
 bars=[c['start'] for c in q if c['command']=='Title/Battle/GaugeDamage']
 emit=[c for c in q if c['command']=='Particle/Emit']
 last=max([c['start'] for c in emit]+[0])
 # Status cures and field changes let the battle script resume at the
 # closing visual cue, with no target flinch. Keep the 905 charge distinct.
 if n==10905:
  hit=next(c['start'] for c in q if c['command']=='Particle/Stop')
  why='charge release'
 elif hits:hit=hits[0];why='first damage_trigger'
 elif bars:hit=bars[0];why='GaugeDamage'
 else:
  hit=next((c['start'] for c in emit if c['target'] in ('at_end','impact','snow','guard')),last)
  why='status effect emitter'
 hidden=[];hide={}
 for c in q:
  if c['command']!='Model/SetVisibility':continue
  who=refactor(c['target'])
  if who is None:continue
  if not c['args']['Visibility']:hide.setdefault(who,c['start'])
  elif who in hide:
   a=hide.pop(who)
   if c['start']>a:hidden.append(dict(who=who,**{'from':a,'to':c['start']}))
 for who,a in hide.items():
  if a<frames:hidden.append(dict(who=who,**{'from':a,'to':frames}))
 # A handful of effects move the battler without firing AttackMotion.
 # Use their first translation/animation key for the native XD motion.
 action=next((c['start'] for c in q if c['target']=='ATK' and (c['command']=='GameObject/SetTranslation' or c['command'].startswith('Animation/'))),0)
 start=attacks[0]['start'] if attacks else min(action,emit[0]['start'] if emit else 0)
 kind=r['category']
 spread=any(g['conditions'].get('TargetMulti')=='DEF02' for g in d['groups'])
 return dict(national=n,key=f'move-{n}',source=source,source_name=d['script'],frames=frames,hit=hit,hits=hits,
  user_motion=dict(frame=start,kind=kind),target_motion=dict(frame=hit if hits else -1,kind='damage' if hits else None),
  hide=hidden,spread=spread,notes=f'{why}. Original timeline at 60 Hz. XD motion category adapted to the battler.',
  source_attacks=[dict(frame=c['start'],end=c['end'],kind=c['args'].get('MotionType')) for c in attacks],
  source_gauge_damage=bars)
def source_pan(q,c):
 name=c['target']
 # Roll off the horizontal bias for center-screen and remote events.
 who=refactor(name)
 if who is None:
  for a in q:
   if a['start']>c['start']:break
   if a['target']==name and a['command'] in ('GameObject/SetTranslation','GameObject/AttachTransform'):
    via=refactor(a['args'].get('Target',''))
    if via is not None:who=via
 if who is None:
  s=name.lower()
  if 'hit' in s or 'impact' in s or s.startswith('df'):who=1
  elif 'charge' in s or s.startswith('at'):who=0
 return 0. if who is None else (-.16 if who==0 else .16)
