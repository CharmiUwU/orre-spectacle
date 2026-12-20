"""Render 19 Max, 33 G-Max and five transition sounds on both sides from Sword."""
from pathlib import Path
import argparse
import sys
import struct
import shutil
from tempfile import TemporaryDirectory
import numpy as np

here=Path(__file__).resolve().parent
sys.path[:0]=[str(here),str(here.parent/'sword-data'),str(here.parents[1])]
import mix, wwise
from tools.common import require, PINS, source


TYPES = [('max-guard', 'eg743', 'Max Guard'), ('max-fire', 'eg757', 'Max Flare'), ('max-bug', 'eg758', 'Max Flutterby'),
         ('max-electric', 'eg759', 'Max Lightning'), ('max-normal', 'eg760', 'Max Strike'),
         ('max-fighting', 'eg761', 'Max Knuckle'), ('max-ghost', 'eg762', 'Max Phantasm'),
         ('max-ice', 'eg763', 'Max Hailstorm'), ('max-poison', 'eg764', 'Max Ooze'), ('max-water', 'eg765', 'Max Geyser'),
         ('max-flying', 'eg766', 'Max Airstream'), ('max-fairy', 'eg767', 'Max Starfall'),
         ('max-dragon', 'eg768', 'Max Wyrmwind'), ('max-psychic', 'eg769', 'Max Mindstorm'),
         ('max-rock', 'eg770', 'Max Rockfall'), ('max-ground', 'eg771', 'Max Quake'), ('max-dark', 'eg772', 'Max Darkness'),
         ('max-grass', 'eg773', 'Max Overgrowth'), ('max-steel', 'eg774', 'Max Steelspike')]
GMAX = [('wildfire', 'eg757_0006', 'Charizard'), ('fireball', 'eg757_0815', 'Cinderace'),
        ('centiferno', 'eg757_0851', 'Centiskorch'), ('befuddle', 'eg758_0012', 'Butterfree'),
        ('voltcrash', 'eg759_0025', 'Pikachu'), ('stunshock', 'eg759_0849', 'Toxtricity'),
        ('goldrush', 'eg760_0052', 'Meowth'), ('cuddle', 'eg760_0133', 'Eevee'), ('replenish', 'eg760_0143', 'Snorlax'),
        ('chistrike', 'eg761_0068', 'Machamp'), ('terror', 'eg762_0094', 'Gengar'), ('resonance', 'eg763_0131', 'Lapras'),
        ('malodor', 'eg764_0569', 'Garbodor'), ('cannonade', 'eg765_0009', 'Blastoise'),
        ('foamburst', 'eg765_0099', 'Kingler'), ('hydrosnipe', 'eg765_0818', 'Inteleon'),
        ('stonesurge', 'eg765_0834', 'Drednaw'), ('rapidflow', 'eg765_0892', 'Urshifu Rapid Strike'),
        ('windrage', 'eg766_0823', 'Corviknight'), ('smite', 'eg767_0858', 'Hatterene'),
        ('finale', 'eg767_0869', 'Alcremie'), ('depletion', 'eg768_0884', 'Duraludon'),
        ('gravitas', 'eg769_0826', 'Orbeetle'), ('volcalith', 'eg770_0839', 'Coalossal'),
        ('sandblast', 'eg771_0844', 'Sandaconda'), ('snooze', 'eg772_0861', 'Grimmsnarl'),
        ('oneblow', 'eg772_0892', 'Urshifu Single Strike'), ('vinelash', 'eg773_0003', 'Venusaur'),
        ('drumsolo', 'eg773_0812', 'Rillaboom'), ('tartness', 'eg773_0841', 'Flapple'),
        ('sweetness', 'eg773_0842', 'Appletun'), ('meltdown', 'eg774_0809', 'Melmetal'),
        ('steelsurge', 'eg774_0879', 'Copperajah')]

# context: condition index -> value. 1 = side of the acting Pokemon (1 own/player, 2 opponent); 9 landing class 123
# (the commonest path, cameras eg_land01); 27 variant 226 (first one); 25 (stadium with audience) left out.
CTX_ENTRANCE = {9: 123, 27: 226}
ENTRANCE_CRY_FRAME = 736   # GUESS: no cry command in eg_ball01; f736 = the heavy 113-frame camera shake (20,0,4)
                           # of the landing-class-123 roar shot (f736-849); class 127 shakes from f818.
SUGGESTED_CRY_GAIN = 1.6   # = megafx2's accepted COLO_MEGA_CRY_GAIN (x the send-out cry), see TIMELINE notes


def sets():
    s = [dict(key='entrance', script='eg_ball01', what='Dynamax entrance (generic trainer)', ctx=CTX_ENTRANCE,
              cry=('guess', ENTRANCE_CRY_FRAME)),
         dict(key='entrance-gmax', script='eg_ball01', what='Gigantamax entrance = the same script (no separate one in Sword)',
              ctx=CTX_ENTRANCE, cry=('guess', ENTRANCE_CRY_FRAME), same_as='entrance'),
         dict(key='return', script='eg_down_timeout', what='Dynamax ends after three turns', ctx={}),
         dict(key='return-switch', script='eg_down_switch', what='Dynamax ends by switching out (shrink + recall beam)', ctx={}),
         dict(key='return-faint', script='eg_down_ball', what='Dynamaxed Pokemon faints', ctx={})]
    for k, sc, nm in TYPES:
        s.append(dict(key=k, script=sc, what=nm, ctx={}))
    for k, sc, nm in TYPES[1:]:
        s.append(dict(key=k + '-shock', script=sc + '_shock', what=nm + ' (_shock variant: extra final blow; when used: unknown)', ctx={}))
    for k, sc, sp in GMAX:
        s.append(dict(key='gmax-' + k, script=sc, what='G-Max ' + k + ' (' + sp + ')', ctx={}))
        s.append(dict(key='gmax-' + k + '-shock', script=sc + '_shock', what='G-Max ' + k + ' (' + sp + ') _shock variant', ctx={}))
    for k, sc in (('gmax-cannonade-turn', 'eg765_0009_turn'), ('gmax-volcalith-turn', 'eg770_0839_turn'),
                  ('gmax-vinelash-turn', 'eg773_0003_turn'), ('gmax-resonance-only', 'eg763_0131_only'),
                  ('gmax-gravitas-only', 'eg769_0826_only')):
        s.append(dict(key=k, script=sc, what=sc, ctx={}))
    return s


def cry_cmd(b, ctx):
    for r in b.records:
        if r.idx == 180 and mix.matches(r, ctx):
            return r.start
    return None


def effective_end(b, ctx):
    e = 0
    for r in b.records:
        if mix.matches(r, ctx):
            e = max(e, r.end, r.start)
    return e


def setup(sword, work, dest):
    require(not dest.exists() and not dest.is_symlink(),'Choose a fresh output')
    require(not dest.is_relative_to(sword) and not work.is_relative_to(sword),'Keep game inputs separate')
    bank=sword/'bin/sound/NX64/wwise/bank'
    mix.sequence=sword/'bin/battle/waza/sequence'
    require((bank/'Init.bnk').is_file() and (mix.sequence/'eg_ball01.bseq').is_file(),'Missing updated Sword RomFS')
    wwise.BANKDIR=str(bank)
    wwise.VGM=shutil.which('vgmstream-cli')
    require(wwise.VGM,'Install vgmstream-cli first')
    PINS['wwiser']=('https://github.com/bnnm/wwiser.git','9412b38be555cc16c37e455f8393539de4013548')
    wwise.WWISER=str(source('wwiser',work))


def build(sword, work, dest):
    setup(sword,work,dest)
    with TemporaryDirectory(dir=work) as tmp:
        wwise.WORK=tmp
        wwise.XMLDIR=str(Path(tmp)/'banks')
        mixer=mix.Mixer()
        peak=0.
        rows=[]
        for shot in sets():
            name=shot['script']
            key=shot['key']
            if not (mix.sequence/(name+'.bseq')).exists():
                require(key.endswith(('-shock','-turn','-only')),f'Missing Max sequence {name}')
                continue
            for side in (0,1):
                opts={**shot['ctx'],1:side+1}
                seq,samples,events,*_=mix.render(name,opts,mixer)
                peak=max(peak,float(np.abs(samples).max()))
                # Include every variant in the shared gain calculation.
                if key.endswith(('-shock','-turn','-only')):continue
                cry=cry_cmd(seq,opts)
                if cry is None and shot.get('cry'):cry=shot['cry'][1]
                require(len(samples.shape)==2 and samples.shape[1]==2 and np.isfinite(samples).all(),
                        'Bad stereo samples for '+key)
                rows.append((key,side,effective_end(seq,opts),cry,samples))
            print('Rendered',key,flush=True)
        require(len(rows)==114 and peak>0,'Incomplete Max audio')
        gain=min(1.,10**(-1/20)/peak)
        start=(32+48*len(rows)+31)&~31
        staged=Path(tmp)/'max-audio.bin'
        with staged.open('xb') as f:
            f.write(struct.pack('>4sIIII12x',b'DMFX',1,len(rows),32,start))
            f.seek(start)
            table=[]
            for key,side,ticks,cry,arr in rows:
                table.append(struct.pack('>24sBBHIIIHHI',key.encode('ascii'),side,2,ticks,32000,
                                         f.tell(),len(arr),65535 if cry is None else cry,
                                         0 if cry is None else int(SUGGESTED_CRY_GAIN*1000),0))
                f.write(np.clip(np.round((arr*gain)*32767.),-32768,32767).astype('<i2').tobytes())
                f.write(bytes(-f.tell()%32))
            f.seek(32)
            f.write(b''.join(table))
        dest.parent.mkdir(parents=True,exist_ok=True)
        with staged.open('rb') as src, dest.open('xb') as out:shutil.copyfileobj(src,out)
        print('Built',len(rows),'tracks')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for arg in ('sword','work','out'):parser.add_argument('--'+arg,type=Path,required=True)
    args=parser.parse_args()
    build(args.sword.resolve(),args.work.resolve(),args.out.absolute())
