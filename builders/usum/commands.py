from pathlib import Path
import json
HERE=Path(__file__).resolve().parent
def sz():
 z={int(c,16):n for c,n in json.loads((HERE/'widths.json').read_text()).items()}
 z.update({0x2b:72,0x80:20,0x83:20,0x50:72,0x3f:76,0x1b:4,0x10:28,0x18:76,0x93:80,0x9a:20,0x52:84,0xa2:8,0x70:16,0x57:20,0x88:44})
 return z
