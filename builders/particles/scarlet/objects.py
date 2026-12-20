"""Join selected scene nodes to their particle components from the source .trsot templates."""
from collections import defaultdict
from pathlib import Path
import re, json
catalog=json.load(open('work/catalog.json'))
packed={q['path']:k for k,q in catalog['files'].items()}

def events(k):
    return json.load(open('../scarletseq/deliver/events/'+str(k)+'.json'))

def get_map(k):
    nodes=defaultdict(list)
    for ext, info in catalog['keys'][str(k)]['templates'].items():
        if not ext.endswith('.trsot'):continue
        name=Path(info['path']).name
        raw=(Path('work/tr')/name).read_bytes()
        tokens=[q.decode() for q in re.findall(rb'[ -~]{2,}',raw)]
        for i,token in enumerate(tokens):
            if token in packed:
                try:
                    j=tokens.index('trinity_SceneObject',i+1)
                except ValueError:
                    print(name,'no SceneObject for',token)
                    continue
                nodes[tokens[j-1]].append((ext,packed[token]))
    return nodes

if __name__=='__main__':
    for k,v in catalog['keys'].items():
        nodes=get_map(k)
        p=events(k); used={x['target'] for x in p['events'] if x['selected'] and x['command']=='Particle/Emit'}
        misses=sorted(used-set(nodes))
        conflicts={a:n for a,n in nodes.items() if a in used and len(set(t[1] for t in n))>1}
        if misses or conflicts:print(k,misses,conflicts,'nodes',list(nodes) if misses else '')
