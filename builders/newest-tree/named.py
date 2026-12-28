"""What single models need on top of the general rules of the skins, each by (model, material) or by model.

The rules read what the games' files say. These are the places where one alpha, one light or one picture has to stand for
something the games draw with more passes, found by comparing each look with its own menu icon."""

# ---- colours ----
# eyes whose colour map is another part's picture, which their layers cover: Sandshrew's is its own mask, Sandslash's and
# Diglett's the body's. Everywhere else the picture counts: the red gems of Misdreavus under a white layer, every pupil
COVER = {('pm0027_00_00', 'eye'), ('pm0028_00_00', 'eye'), ('pm0050_00_00', 'eye'),
         ('pm0851_00_00', 'body_b_01'), ('pm0851_00_00', 'body_b_02'), ('pm0850_00_00', 'body_01')}      # (the water bubbles of Dewpider and Araquanid)
# brighter by this, as the picture on the menu: a mist the games light up, a veil, a body (two numbers: the normal look's, the shiny's)
LIFT = {('pm0442_00_00', 'body_b_00'): 1.8, ('pm0442_00_00', 'body_b_03'): 1.8, ('pm1036_00_00', 'body_b_01'): 1.3, ('pm0488_00_00', 'eff_body_c'): .8, ('pm0872_00_00', 'body_c'): .7,
        ('pm0772_51_00', 'body_c'): (1.3, 1.0),                       # (Mega Diancie's veils and lining: nearly white)
        ('pm0850_00_00', 'body_01'): .88, ('pm0851_00_00', 'body_b_02'): .88,      # (the water balls: they stand in the light, ROUND, which adds a tenth)
        ('pm1067_00_00', 'body_00'): .85,                             # (Nacli's brown rock and salt)
        ('pm0701_11_00', 'body_a_02'): (1.45, 1.0), ('pm0701_11_00', 'body_b'): (1.45, 1.0)}      # (Furfrou's white fur: the normal one's alone)
# the same white in materials that hold other colours too, each of the nine trims under other names: by the layer's own colour, the normal look's alone
WHITE = {'pm0701_%d_00' % k: ((.558, .578, .527), 1.45) for k in range(12, 21)}
# a grey picture that is meant to darken the layer over it: the lava of Mega Heatran's belly
UNDER = {('pm0485_51_00', 'magma')}
# snow the game shows white though its colour says grey; the ice of Baxcalibur's head and blade
ICON = {('pm0582_00_00', 'body_00'): 1.45, ('pm0583_00_00', 'body_01'): 1.45, ('pm0584_00_00', 'body_b'): 1.45, ('pm1055_00_00', 'body_b_01'): 1.9}
# metal ice under a strong reflection picture of its own, Vanilluxe's cone: how much of its colour and of its inner blue shows
PROBE = (0.30, 1.75)
# steel of Legends: Arceus, dark on the menu icon, pale grey when it is lit like paint: Trash Cloak Burmy's wires
STEEL = {('pm0412_13_00', 'body_d')}
# a flat metal part that would mirror one dark band alone: Perrserker's coin, the spoons round Mega Alakazam
MATT = {('pm0943_00_31', 'body_a_01'), ('pm0065_51_00', 'body_b_01'),
        ('pm1071_00_00', 'body_a'), ('pm1071_00_00', 'body_b_00'), ('pm1071_00_00', 'body_b_01')}      # (... Glimmora's petals: blue, no lavender sheen)

# ---- light ----
# flames written brighter than white, toned as a camera would: the rest burn right as they are
FLAME = {'pm0146_00_00': 1.6}
FLAME_RARE = {'pm0078_00_00'}                                        # (the shiny's alone, a pale violet that its icon shows deeper, dark to light: the light the file gives, squared)
# red light four times brighter than white, as a camera shows it: orange. Moltres, the normal one's
BURN = {'pm0146_00_00'}
# what the battle idle switches off, or pulses, but the Pokemon is known by: the red and blue tips of Magnezone's magnets;
# Coalossal's coals, whose pulse has its mean at two fifths
HOLD = {('pm0462_00_00', 'body_b_01'): {'EmissionIntensityLayer1': 1.0, 'EmissionIntensityLayer2': 1.0},      # (once, and in place of their white ground: ONCE)
        ('pm0935_00_00', 'body_b_00'): {'EmissionIntensityLayer1': 1.0, 'EmissionIntensityLayer3': 1.0},
        ('pm0935_00_00', 'body_b_01'): {'EmissionIntensityLayer1': 1.0, 'EmissionIntensityLayer2': 1.0},
        ('pm0935_00_00', 'body_b_02'): {'EmissionIntensityLayer2': 1.0, 'EmissionIntensityLayer3': 1.0},
        ('pm1071_00_00', 'l_eye'): {'EmissionIntensityLayer1': 20.0}, ('pm1071_00_00', 'r_eye'): {'EmissionIntensityLayer1': 20.0}}      # (Glimmora's eyes: pale yellow)
# how much brighter than its numbers a glowing body is on its own menu icon, cut at white channel by channel: Golett's and
# Golurk's lights pale yellow, Xerneas's antlers
LIGHT = {'pm0622_00_00': 1.55, 'pm0623_00_00': 1.5, 'pm0768_00_00': 1.6, 'pm0882_11_00': 1.6, 'pm0882_12_00': 1.6, 'pm1067_00_00': 1.3,
         'pm0475_51_00': 1.4, 'pm0736_11_00': 1.2, 'pm0736_12_00': 1.2, 'pm0736_13_00': 1.2, 'pm0736_14_00': 1.2}
# the same for eyes that are lamps, all of them their own glow: as bright as on their menu icon, and drawn without the light, BARE.
# Golett and Golurk by their bodies' factor; Nacli's line: orange and yellow
LAMP = {'pm0622_00_00': 1.55, 'pm0623_00_00': 1.5, 'pm1067_00_00': 1.67, 'pm1068_00_00': 1.72, 'pm1069_00_00': 1.67}
# its glow is its own colour over again, and its menu icon shows it once: by how much the glow takes the colour's place.
# Chi-Yu's fins and body, orange and not yellow; Espathra's feathers; the tips of Magnezone's magnets
ONCE = {'pm1101_00_00': .5, 'pm1031_00_00': 1.0, 'pm0462_00_00': 1.0}
# how much of an eye's glow stands for its colour, where the two differ: Duskull's, pink under red
SHARE = {('pm0355_00_00', 'eye'): .5}
# drawn without the light, though they share their picture with a lit part: Bellibolt's orb
BARE = {('pm0329_00_00', 'body_02'),                                  # (Vibrava's wings, thin plates, darker below: light passes through them)
        ('pm1045_00_00', 'body_b_00_part'), ('pm1071_00_00', 'l_eye'), ('pm1071_00_00', 'r_eye')}      # (... and Glimmora's eyes)
# Minior's core: its marks shine a little more than the skin round them, just past the bound for a part of light: squares stood out
SHADED = {'pm0824_12_00'}

# ---- see-through parts ----
# a see-through skin round a face. The games refract it; here one alpha has to do: how much it covers, and whether only its far
# inside is drawn, so that it does not lie over the face it holds
SHELL = {('pm0577_00_00', 'body_b'): (1.1, 'front'), ('pm0578_00_00', 'body_b'): (1.1, 'front'), ('pm0579_00_00', 'body_b'): (1.1, 'front'),
         ('pm0850_00_00', 'body_01'): (.60, 'front'), ('pm0851_00_00', 'body_b_02'): (.60, 'front'),
         ('pm1014_00_00', 'body_b_00'): (1.0, 'front'), ('pm1045_00_00', 'body_b_01'): (1.0, 'front'),      # (a pale core in a glowing shell: Crocalor's egg, Bellibolt's orb)
         ('pm0442_00_00', 'body_b_00'): (1.0, 'front'), ('pm0442_00_00', 'body_b_03'): (1.0, 'front'),
         ('pm0049_00_00', 'l_eye_b'): (1.0, 'front'),                  # (Venomoth's eyeballs, a black ball in the middle of each: white all round it from everywhere)
         ('pm1038_12_00', 'body_b_00_part'): (.6,),                    # (Palafin's goggles: its eyes are seen through them)
         ('pm1070_00_00', 'body_02'): (1.0, 'front'), ('pm1071_00_00', 'body_b_01'): (1.0, 'front')}      # (Glimmet's eyes shine through its face nine times over)
SOLID = {('pm0442_00_00', 'body_b_00'), ('pm0442_00_00', 'body_b_03'), ('pm1070_00_00', 'body_02'), ('pm1071_00_00', 'body_b_01'), ('pm1130_13_00', 'body_b_01_part'),
         ('pm0945_00_00', 'body_b'), ('pm1036_00_00', 'body_b_01'),      # (Snom's ice, Veluza's fins)
         ('pm0577_00_00', 'body_b'), ('pm0578_00_00', 'body_b'), ('pm0579_00_00', 'body_b'), ('pm0850_00_00', 'body_01'), ('pm0851_00_00', 'body_b_02'),
         ('pm1014_00_00', 'body_b_00'), ('pm1045_00_00', 'body_b_01'), ('pm0049_00_00', 'l_eye_b'), ('pm1038_12_00', 'body_b_00'),
         ('pm1111_00_00', 'body_b_02')}                               # (Toedscruel's pink domes)
# a clear glow that always lies before one dark thing: solid, in the colour it has over that. Cosmoem's nebula over the blue, or
# the shiny's red, inside its shell; Glastrier's ice over its grey eye, alone and under Calyrex: kept as a solid picture, it showed
# the steps of its clearness. The second one's eye is a face of the body, of this grey in the body's picture
OVER = {('pm0872_00_00', 'body_c'): ('pm0872_00_00_body_b', 'BaseColorLayer1'),
        ('pm0984_00_00', 'body_b_01'): ('l_eye', 'BaseColorLayer1'), ('pm0986_12_00', 'body_a_01'): ((.716, .716, .716), None)}
# a light that always lies on one colour: added to that, not to the usual ground. Zygarde's white hexagon was yellow, as its green has no blue
GROUND = {('pm0770_12_00', 'eff_eye'): ('body_a', 'BaseColorLayer2')}
# a jelly whose far inside is drawn solid, and that has arms: one before the body hid the face behind it. Drawn as the first part of
# all and written into no depth, so that whatever the jelly holds is seen through it from everywhere, and the ground through none of
# it. Reuniclus
FIRST = {('pm0579_00_00', 'body_b')}
# a clear skin of the very colours of what it lies on: solid, cut off where its own picture says it ends. How clear it may be there. Toedscool's cap
CLIP = {('pm1110_00_00', 'body_01'): .1}
# a dome on a body: its inside is never seen
DOME = ('pm1111_00_00', 'body_b_02')
# a glass drawn round everything else, clear but for its shine: here it hid what it holds, Cosmoem's clouds and stars
GONE = {('pm0872_00_00', 'body_b_00')}
# light added to what is behind it, white on any bright ground: laid over it in its own colour instead. Cresselia's veils
LAID = {('pm0488_00_00', 'eff_body_c')}
# a clear skin round a body: Malamar's, Solosis's jelly. Its far inside is drawn solid in its own colour, behind what it holds, and its
# near side thin over it: nothing of the ground shows through it, and what it holds stays in sight. behind: whose colour lies under the
# near side, so that it covers as much of it as in the games
FAR = {('pm0726_00_00', 'body_02'): {'behind': ('body_00', 'BaseColorLayer2')}, ('pm0727_00_00', 'body_a_02'): {'behind': ('body_a_00', 'BaseColorLayer2')}}
# drawn in its own colour, without the light: a bubble seen from inside, the skin that shows round Malamar's rim
FLAT = {('pm0850_00_00', 'body_01'), ('pm0851_00_00', 'body_b_02')} | LAID
# a ball of which only the far inside is drawn, lit as its near side would be (sheets.turned_round). Without any light the two water
# balls were a flat plate behind the head
ROUND = {('pm0850_00_00', 'body_01'), ('pm0851_00_00', 'body_b_02')}
# a see-through part whose picture is all but solid is kept as a solid one, whose colours have no steps: it needs no pattern, which
# shows close to the eye. The eyes of Minior's cores; it would hold for more looks, but there is nothing to be seen on them
STEADY = {'pm0824_12_00'}
# a Sword model's glass kept closed: Nihilego's bell
CLOSED = ('pm0875_00',)

# ---- shapes ----
# the outline round Heat Rotom is a shell turned inside out; the two level strips in which it bends round the oven's handle stood before
# the window as a thin red line, seen from below across its eyes. No outline is ever drawn by them while the door is shut; the other
# shell, for the open door, keeps its own
STRIPS = {('pm0479_12_00', 'body_b'): 'aura_a'}
# whose shut or narrowed lids the eye itself stands through by a millimetre or two, a dark speck or bright splinters above each: the eye
# is sunk by so many centimetres, along the way it looks. Wugtrio, Solgaleo, Lunala, Shelgon, Primarina, Cinderace; Dusk Lycanroc,
# Cranidos, Mega Absol, Mega Rayquaza
TUCK = {'pm1034_00_00': .15, 'pm0873_00_00': .3, 'pm0874_00_00': .25, 'pm0372_00_00': .25, 'pm0849_00_00': .15, 'pm0956_00_00': .2,
        'pm0829_13_00': .12, 'pm0408_00_00': .2, 'pm0359_51_00': .1, 'pm0384_51_00': .16}
# small things that float inside a cloud, which is solid here: brought to its surface. Cosmog's stars
OUT = {('pm0871_00_00', 'eff_star'): 'body_01', ('pm1130_13_00', 'body_b_02'): 6.4}      # (a number: so far away from the body's axis. The marks in Stellar Terapagos's jewels)
# parts to take out of a see-through material of their own: Terapagos's jewels, solid colours beside its shell's glass; Palafin's goggles
PART = {('pm1130_13_00', 'body_b_01'): 'jewel', ('pm1045_00_00', 'body_b_00'): 'ball_a', ('pm1038_12_00', 'body_b_00'): 'bubble'}
# thin sails that shine through, whose shade is nearly as bright as their light: lit from both sides like a wing. Amaura, Aurorus
SAIL = {('pm0739_00_00', 'body_a_01'), ('pm0740_00_00', 'body_b_00'),
        ('pm0772_51_00', 'body_c')}                                   # (Mega Diancie's veils and the lining of its skirt)
# a dark crystal whose cut edges alone catch the light: how much of its inner colour they show. Stellar Terapagos's hexagons
GLEAM = {('pm1130_13_00', 'body_a'): 1.0}
# Sword's Anorith: its pupils lie inside clear eyeballs, of which only the far inside is drawn: (the clear front, the back)
EYEBALLS = {'pm0347_00': ('BodyAParasVco01', 'BodyAParasVco00')}

# ---- the light on an eye ----
# an eye all but flat, whose clear coat's own light filled its upper half: none on its menu icon. Flapple's; Bronzor's, plain yellow round
# their slit; Dolliv's: the light ran into the white pupil, a keyhole
NOSPOT = {'pm0967_00_00', 'pm0436_00_00', 'pm1040_00_00'}
# whose clear coat is so strongly curved that the light was a dot of a few texels: so many times as wide. Teddiursa's, a plain round one on its icon
SPREAD = {'pm0216_00_00': 3.0}
# whose light takes a twentieth of the iris or more off its edge at rest: Dusclops, Golduck, Tyrogue, Tsareena, Azelf, Rhyperior and
# Brionne; Quaquaval's kin, Zacian, Ogerpon, Scream Tail, Sobble, Wattrel ...
RIMMED = {'pm0356_00_00', 'pm0055_00_00', 'pm0236_00_00', 'pm0814_00_00', 'pm0482_00_00', 'pm0464_00_00', 'pm0848_00_00',
          'pm1017_00_00', 'pm0938_11_00', 'pm0938_12_00', 'pm1120_11_00', 'pm1120_12_00', 'pm1120_13_00', 'pm1120_14_00',
          'pm1086_00_00', 'pm0951_00_00', 'pm1061_00_00', 'pm1031_00_00', 'pm0464_01_00', 'pm0956_00_00', 'pm1036_00_00'}
# Croagunk and eighteen others: an iris or a slit on a bright, all but flat ground. A clear coat is flat there and domed over the iris
# alone, so its light is found on the iris; on the ground it became a white patch along the lid that no menu icon has
ON_IRIS = {'pm0453_00_00', 'pm0453_01_00', 'pm0145_00_31', 'pm0944_00_00', 'pm0641_12_00', 'pm0642_12_00', 'pm0645_12_00',
           'pm0646_12_00', 'pm0815_00_00', 'pm1004_11_00', 'pm1004_12_00', 'pm0977_00_00', 'pm0988_11_00', 'pm0988_12_00',
           'pm0405_00_00', 'pm0405_01_00', 'pm0483_12_00', 'pm1084_00_00', 'pm0262_00_00', 'pm0392_00_00'}
