"""Build Battle Bond, including the local cry and its animated material channels."""
import sys, json, struct
from pathlib import Path
sys.path[:0] = [str(Path(__file__).resolve().parents[1]/'usum'), str(Path(__file__).resolve().parents[2])]
from effects import setup, sound

ctx = json.loads(Path(sys.argv[1]).read_text())
out, dest = setup(ctx, 'bond')
ROM = ctx['usum']
sound(ROM, out, {913:'ash'})
import megafx, rom3ds, bake, spbd, gfmodel, bakefix
import sesd as mgseq
from commands import sz
from bakefix import _write_material
mgseq.SIZES.update(sz())
def read_matc(d,o):
 assert d[o:o+4]==b'MATC'
 n1,n2=struct.unpack_from('<II',d,o+4)
 return {reg:val for reg,val,mask in gfmodel._read_pica_commands(d,o+12,n1+n2)}
spbd.read_matc=read_matc
def write_bond_material(mat):
    tev=mat['tev']
    print('material',mat['m']['name'],tev.konst,flush=True)
    if any(s[3] == 32 for s in tev.stages):
        assert tev.konst==[0,1,3,4] and tev.stages[-1][3]==32
        assert all(s[3] not in (29,32) and s[2]!=29 for s in tev.stages[:-1])
        # This shader also needs K5.a when all four GX registers are
        # occupied. The unused K1.a can carry the original animated alpha.
        mat['konst']=[row[:7]+row[23:24]+row[8:] for row in mat['konst']]
        tev.stages[-1][3]=29
    return _write_material(mat)
megafx.write_material=write_bond_material
raw=out/'spbd';raw.mkdir(exist_ok=True)
bake.HERE=str(out.parent/'tools')
seq=(out/'0913.bin').read_bytes()
length,recs=mgseq.parse(seq)
assert length==199 and len(recs)==132
bake.RESOURCES=sorted(set(r.i(0) for r in recs if r.command==0x32))
assert bake.RESOURCES==list(range(1420,1427))
with rom3ds.Rom3DS(str(ROM)) as rom:
    assert rom.garc('/a/0/8/8').get_entry(913)==seq
    g=rom.garc('/a/0/8/7')
    for entry in bake.RESOURCES:
        data=g.get_entry(entry)
        (raw/f'{entry:04d}.bin').write_bytes(data)
        print(entry,len(data),flush=True)
ptc=out/'ash.mptc'
print(bake.bake(str(ptc)),flush=True)
megafx.SCRIPTED=(('Battle Bond',913),)
megafx.SCRIPT_POKEMON=((658,2),)
megafx.SOUND_FILES=('ash.wav',)
megafx.FORM_CRIES=((658,2),)
# Script 913's 6f asks for its normal cry at 127. Ultra Sun shares
# that voice across the forms, so include that waveform if no F02.
import cries
original_labels=cries.build_cry_map
def labels(rom):
    table=original_labels(rom)
    base=cries.cry_label(rom,table,658)
    if base:
        table.setdefault(base+'_F02',table[base])
        print('voice',base,'entry',table[base+'_F02'])
    return table
cries.build_cry_map=labels
megafx.TURNED=('_gamen_wind','_bg','_ball')
megafx.sesd.script=lambda r,n:(length,recs)
megafx.ui_pictures=lambda rom:[]
blob,warnings=megafx.make(str(ROM),str(out),str(ptc))
print('warnings',warnings)
h=struct.unpack_from('>16I',blob)
assert h[2]==4 and h[6]==1 and h[10]==2
assert struct.unpack_from('>6H',blob,h[7])==(0,4,108,398,108,260)
# Versioned integrity check of the script and GPU payload in the loader.
stamp=2166136261
for b in blob[:h[12]]:stamp=((stamp^b)*16777619)&0xffffffff
print(f'geometry 0x{stamp:08x}, bytes {h[12]} file {len(blob)}')
(dest/'ash-bond-1.bin').write_bytes(blob)
print('bytes',len(blob),'header',struct.unpack_from('>16I',blob))

if ctx.get('theme'):
    from builders.theme.build import convert
    convert(Path(ctx['theme']), dest/'ash-theme.bin')
