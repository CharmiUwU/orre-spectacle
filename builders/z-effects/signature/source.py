"""Copy only the needed Ultra Sun SESD bytes from the owner's local GARC."""
from pathlib import Path
import sys,hashlib
sys.path.insert(0,str(Path(__file__).resolve().parent))
from common import *
if __name__=='__main__':
 folder=W/'sesd'
 folder.mkdir(parents=True,exist_ok=True)
 with rom3ds.Rom3DS(str(ROM)) as rom:
  archive=rom.garc('/a/0/8/8')
  checksums={}
  for i in range(929,1012):
   data=archive.get_entry(i)
   assert data[:4]==b'SESD'
   checksums[i]=hashlib.sha256(data).hexdigest()
   (folder/('%04d.bin'%i)).write_bytes(data)
 (W/'sesd.json').write_text(json.dumps(checksums,indent=2)+'\n')
