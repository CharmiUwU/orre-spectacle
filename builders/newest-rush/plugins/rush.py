"""The rush of Legends: Z-A as the second blow of a look.

The game shows its physical moves with two motions of a model: attack01, a blow on the spot, and attack03, a rush at the target in
three parts. The middle part is the way to the target, one pose held for as long as that takes. The first and the last part meet
without it, and the rush then strikes at frame 20 as the games' other blows do."""
import ground
import points
import trinity

START, WAY, END = '420_attack03_start', '421_attack03_loop', '422_attack03_end'
WINDS = 'pm0384_00_00', 'pm0384_51_00'          # (Rayquaza: its body winds on in the middle part, without it the others do not meet)
TWO = 'pm0130_51_00', 'pm0766_00_00'            # (Mega Gyarados, Carbink: they have a second blow, the rush takes its place)


def install():
    # (The rest of the conversion is not kept, but it reaches into the rush. Let go limp, Arctibax turns a leg on two more axes in its faint,
    #  and every motion then gets tracks for them. A marker for a shot far out changes the measure by which halfturn.py chooses its joints.)
    ground.table('ground_looks.json')['base/997'] = {'limp': False}
    points.change({'mega/3-1': {'shot': 'mouth'}, 'base/406': {'shot2': None}})
    load = trinity.load_motions

    def with_rush(read, model_id, table):
        motions, report = load(read, model_id, table)
        if 'physical' in table:
            parts = (START, WAY, END) if model_id in WINDS else (START, END)
            for stance in dict.fromkeys(name[:2] for name, _ in motions.get('physical', [])):
                own = [name for name, _ in motions['physical'] if name[:2] == stance]
                if not own[0].endswith('attack01') or len(own) > 1 and model_id not in TWO:
                    continue
                clips = [read(f'{model_id}_{stance}{part}.tranm') for part in parts]
                if all(clips):
                    motions['physical'] = [row for row in motions['physical'] if row[0] not in own[1:]]
                    rush = trinity.chain([trinity.read_motion(clip, unit=trinity.CM) for clip in clips])
                    motions['physical'].append(('+'.join(stance + part for part in parts), rush))
        return motions, report
    trinity.load_motions = with_rush
