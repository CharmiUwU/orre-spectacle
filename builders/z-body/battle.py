"""Ultra Sun battle resources and sequence branch selection."""
import rom3ds, gfmodel, gfmotion, sesd
from commands import sz
sesd.SIZES.update(sz())
rom=None
def records(i):
    seq=rom.garc('/a/0/8/8').get_entry(i)
    return sesd.parse(seq[:-4] if seq.endswith(b'\xff'*4) else seq)
def asset(i):
    return rom.garc('/a/0/8/7').get_entry(i)
MAPPING={0:929, **{622+n:948+n//2 for n in range(36)}, 658:967,702:969,701:971,703:973,695:975,696:977,697:979,700:981,698:983,699:985,719:987,726:989,728:993,727:997,725:1003,724:1007,723:1011}
def selected(i):
 length,recs=records(i)
 # Prefer near side and the standard format on branches. Unidentified subsets are reported separately.
 # In these Z scripts branch 60 carries shiny ('rare') colourways
 # of the theatrical doubles. Select the ordinary 61 materials.
 recs=[r for r in recs if (r.group>>16) not in (21,80,60)]
 # A single-frame create can be a persistent object ended by destroy (47/34).
 # Keep it through all assigned motions. UI plates are filtered at the bake.
 for k,r in enumerate(recs):
  if r.command not in (0x32,0x45) or r.first!=r.last:continue
  stop=(0x32,0x34) if r.command==0x32 else (0x45,0x47)
  end=next((q.first for q in recs[k+1:] if q.command in stop and q.group&65535==r.group&65535),length)
  if end>r.first:r.last=end-1
 return length,recs
