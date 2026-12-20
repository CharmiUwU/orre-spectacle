"""Shared paths, source readers and timing data. No writes to the original source or ROM directories."""
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from parsez import *
import megafx, rom3ds, gfmodel, gfmotion, bake, spbd
import importlib.util
spec=importlib.util.spec_from_file_location('mgseq',MSRC/'sesd.py')
mgseq=importlib.util.module_from_spec(spec);spec.loader.exec_module(mgseq)
mgseq.SIZES.update(sz())
W=HERE/'work'
ROM=Path(os.environ['ORRE_CARTRIDGE'])
def records(i):
 return mgseq.parse(read(i))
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
def asset(i):
 return (W/'resources'/('%04d.bin'%i)).read_bytes()
INTROS={nat+10000:i-1 for nat,i in MAPPING.items() if i>=966}
ALL={**MAPPING,**INTROS}
BUILDS={929,*INTROS.values()}
def seqs():
 return list(dict.fromkeys(ALL.values()))
