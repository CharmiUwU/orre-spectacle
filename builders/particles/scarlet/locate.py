"""Open the supplied Scarlet data in patch-first order."""
import hashlib,sys,re,json,os
from pathlib import Path
builders=Path(__file__).resolve().parents[2]
sys.path.extend(str(builders/f) for f in ('motion','gmax-models'))
import trpfs
ids=json.loads((builders/'motion/selectors.json').read_text())['scarlet']
plan=[dict(national=n,name=str(n)) for n in ids if n<10000 and n not in (860,907,906,851,865)]
assert len(plan)==71
if os.environ.get('ORRE_RESERVE'):
 plan=[dict(national=n,name=str(n)) for n in (829,858,862,863,867,868,880,882,896,897,898,899,900,912,913)]
def arc(a):
 return trpfs.FS(Path(os.environ[{'scarlet-upd':'ORRE_SCARLET','scarlet':'ORRE_SCARLET_BASE'}[a]])/'arc')
def paths(d):
 return sorted(set(x.decode() for x in re.findall(rb'[a-zA-Z0-9_./\-]+\.ptcl',d)))
sys.path.append(os.environ['ORRE_SCRIPTS'])
