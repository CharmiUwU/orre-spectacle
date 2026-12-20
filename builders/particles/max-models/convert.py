"""Build the model, material, movement and fade passes on the new Sword effects."""
from pathlib import Path
import os
import subprocess
import sys

here=Path(__file__).resolve().parent
root=Path(os.environ['ORRE_RUN'])
for script,args in [('gmm',['max-6.bin']),('pack7',['max-6.bin','max-7.bin']),('revise',['max-8.bin'])]:
    subprocess.run([sys.executable,'-I','-B',here/(script+'.py'),*(root/p for p in args)],check=True,cwd=root)
