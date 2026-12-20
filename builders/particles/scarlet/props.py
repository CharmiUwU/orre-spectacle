"""Import scene props from the supplied TRMDL data for the selected Scarlet scripts."""
import sys, json, traceback, struct
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from locate import *
import trinity
from fb import T
from place import read
class Archive:
    def __init__(self):
        self.sources={s:arc(s) for s in ['scarlet-upd','scarlet']}
        self.files={}
    def read(self,path):
        for s,db in self.sources.items():
            if db.has(path):
                data=db.read(path)
                if data:
                    self.files[path]=dict(sha256=hashlib.sha256(data).hexdigest(),source=s,bytes=len(data))
                    return data
