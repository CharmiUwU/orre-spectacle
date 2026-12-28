/* From Pokemon Showdown's data (@pkmn/dex, MIT). The abilities past generation 7 that
 * host/gen9_abilities.inc plays, by the game's number (Showdown's + 1), and their text (names at 0x3000 + the
 * number, one-line descriptions at 0x3400 + it). Every other later ability stays its stand-in. */
enum { AB9_FIRST = 235, AB9_END = 322,
       AB9_INTREPID_SWORD = 235,
       AB9_DAUNTLESS_SHIELD = 236,
       AB9_LIBERO = 237,
       AB9_COTTON_DOWN = 239,
       AB9_MIRROR_ARMOR = 241,
       AB9_GULP_MISSILE = 242,
       AB9_STALWART = 243,
       AB9_STEAM_ENGINE = 244,
       AB9_PUNK_ROCK = 245,
       AB9_SAND_SPIT = 246,
       AB9_ICE_SCALES = 247,
       AB9_ICE_FACE = 249,
       AB9_GORILLA_TACTICS = 256,
       AB9_HUNGER_SWITCH = 259,
       AB9_QUICK_DRAW = 260,
       AB9_UNSEEN_FIST = 261,
       AB9_SEED_SOWER = 270,
       AB9_THERMAL_EXCHANGE = 271,
       AB9_PURIFYING_SALT = 273,
       AB9_WIND_RIDER = 275,
       AB9_ZERO_TO_HERO = 279,
       AB9_PROTOSYNTHESIS = 282,
       AB9_QUARK_DRIVE = 283,
       AB9_GOOD_AS_GOLD = 284,
       AB9_TABLETS_OF_RUIN = 285,
       AB9_SWORD_OF_RUIN = 286,
       AB9_VESSEL_OF_RUIN = 287,
       AB9_BEADS_OF_RUIN = 288,
       AB9_ORICHALCUM_PULSE = 289,
       AB9_HADRON_ENGINE = 290,
       AB9_OPPORTUNIST = 291,
       AB9_SHARPNESS = 293,
       AB9_SUPREME_OVERLORD = 294,
       AB9_TOXIC_DEBRIS = 296,
       AB9_ARMOR_TAIL = 297,
       AB9_TERA_SHIFT = 308,
       AB9_TERA_SHELL = 309,
       AB9_TERAFORM_ZERO = 310,
       AB9_PIERCING_DRILL = 312,
       AB9_DRAGONIZE = 313,
       AB9_EELEVATE = 314,
       AB9_MEGA_SOL = 316,
       AB9_FIRE_MANE = 317,
       AB9_SPICY_SPRAY = 319,
       AB9_AURA_GUARD = 320,
       AB9_SPECIAL_ORDER = 321 };
enum { M9A_NAME = 0x3000, M9A_DOC = 0x3400 };
/* { number, "Showdown name", played } */
#define G9_ABILITY_IDS \
    { 235, "Intrepid Sword", 1 }, \
    { 236, "Dauntless Shield", 1 }, \
    { 237, "Libero", 1 }, \
    { 239, "Cotton Down", 1 }, \
    { 241, "Mirror Armor", 1 }, \
    { 242, "Gulp Missile", 1 }, \
    { 243, "Stalwart", 1 }, \
    { 244, "Steam Engine", 1 }, \
    { 245, "Punk Rock", 1 }, \
    { 246, "Sand Spit", 1 }, \
    { 247, "Ice Scales", 1 }, \
    { 249, "Ice Face", 1 }, \
    { 256, "Gorilla Tactics", 1 }, \
    { 259, "Hunger Switch", 1 }, \
    { 260, "Quick Draw", 1 }, \
    { 261, "Unseen Fist", 1 }, \
    { 270, "Seed Sower", 1 }, \
    { 271, "Thermal Exchange", 1 }, \
    { 273, "Purifying Salt", 1 }, \
    { 275, "Wind Rider", 1 }, \
    { 279, "Zero to Hero", 1 }, \
    { 282, "Protosynthesis", 1 }, \
    { 283, "Quark Drive", 1 }, \
    { 284, "Good as Gold", 1 }, \
    { 285, "Tablets of Ruin", 1 }, \
    { 286, "Sword of Ruin", 1 }, \
    { 287, "Vessel of Ruin", 1 }, \
    { 288, "Beads of Ruin", 1 }, \
    { 289, "Orichalcum Pulse", 1 }, \
    { 290, "Hadron Engine", 1 }, \
    { 291, "Opportunist", 1 }, \
    { 293, "Sharpness", 1 }, \
    { 294, "Supreme Overlord", 1 }, \
    { 296, "Toxic Debris", 1 }, \
    { 297, "Armor Tail", 1 }, \
    { 308, "Tera Shift", 1 }, \
    { 309, "Tera Shell", 1 }, \
    { 310, "Teraform Zero", 1 }, \
    { 312, "Piercing Drill", 1 }, \
    { 313, "Dragonize", 1 }, \
    { 314, "Eelevate", 1 }, \
    { 316, "Mega Sol", 1 }, \
    { 317, "Fire Mane", 1 }, \
    { 319, "Spicy Spray", 1 }, \
    { 320, "Aura Guard", 1 }, \
    { 321, "Special Order", 1 }, \

#define G9_ABILITY_TEXTS \
    { M9A_NAME + 235, "INTREPID SWORD" }, { M9A_DOC + 235, "Ups ATTACK as it comes out." }, \
    { M9A_NAME + 236, "DAUNTLESS SHIELD" }, { M9A_DOC + 236, "Ups DEFENSE as it comes out." }, \
    { M9A_NAME + 237, "LIBERO" }, { M9A_DOC + 237, "Turns to the type of its move." }, \
    { M9A_NAME + 239, "COTTON DOWN" }, { M9A_DOC + 239, "A hit lowers all others SPEED." }, \
    { M9A_NAME + 241, "MIRROR ARMOR" }, { M9A_DOC + 241, "Turns stat drops on the foe." }, \
    { M9A_NAME + 242, "GULP MISSILE" }, { M9A_DOC + 242, "Surf or Dive catches prey." }, \
    { M9A_NAME + 243, "STALWART" }, { M9A_DOC + 243, "Moves can't be drawn off." }, \
    { M9A_NAME + 244, "STEAM ENGINE" }, { M9A_DOC + 244, "FIRE or WATER hits up SPEED." }, \
    { M9A_NAME + 245, "PUNK ROCK" }, { M9A_DOC + 245, "Ups sound moves; takes less." }, \
    { M9A_NAME + 246, "SAND SPIT" }, { M9A_DOC + 246, "Being hit stirs a sandstorm." }, \
    { M9A_NAME + 247, "ICE SCALES" }, { M9A_DOC + 247, "Halves special damage." }, \
    { M9A_NAME + 249, "ICE FACE" }, { M9A_DOC + 249, "Takes a physical hit for it." }, \
    { M9A_NAME + 256, "GORILLA TACTICS" }, { M9A_DOC + 256, "Ups ATTACK; one move only." }, \
    { M9A_NAME + 259, "HUNGER SWITCH" }, { M9A_DOC + 259, "Alternates its mode each turn." }, \
    { M9A_NAME + 260, "QUICK DRAW" }, { M9A_DOC + 260, "Sometimes moves first." }, \
    { M9A_NAME + 261, "UNSEEN FIST" }, { M9A_DOC + 261, "Contact moves pass PROTECT." }, \
    { M9A_NAME + 270, "SEED SOWER" }, { M9A_DOC + 270, "Being hit sets Grassy Terrain." }, \
    { M9A_NAME + 271, "THERMAL EXCHANGE" }, { M9A_DOC + 271, "FIRE ups ATTACK, no burns." }, \
    { M9A_NAME + 273, "PURIFYING SALT" }, { M9A_DOC + 273, "No status; halves GHOST hits." }, \
    { M9A_NAME + 275, "WIND RIDER" }, { M9A_DOC + 275, "Wind moves only up ATTACK." }, \
    { M9A_NAME + 279, "ZERO TO HERO" }, { M9A_DOC + 279, "Hero Form once it switches out" }, \
    { M9A_NAME + 282, "PROTOSYNTHESIS" }, { M9A_DOC + 282, "Sun ups its best stat." }, \
    { M9A_NAME + 283, "QUARK DRIVE" }, { M9A_DOC + 283, "Electric Terrain ups best stat." }, \
    { M9A_NAME + 284, "GOOD AS GOLD" }, { M9A_DOC + 284, "No status moves affect it." }, \
    { M9A_NAME + 285, "TABLETS OF RUIN" }, { M9A_DOC + 285, "Lowers others' ATTACK." }, \
    { M9A_NAME + 286, "SWORD OF RUIN" }, { M9A_DOC + 286, "Lowers others' DEFENSE." }, \
    { M9A_NAME + 287, "VESSEL OF RUIN" }, { M9A_DOC + 287, "Lowers others' SP. ATK." }, \
    { M9A_NAME + 288, "BEADS OF RUIN" }, { M9A_DOC + 288, "Lowers others' SP. DEF." }, \
    { M9A_NAME + 289, "ORICHALCUM PULSE" }, { M9A_DOC + 289, "Brings sun; ups ATTACK in it." }, \
    { M9A_NAME + 290, "HADRON ENGINE" }, { M9A_DOC + 290, "Electric Terrain; ups SP. ATK." }, \
    { M9A_NAME + 291, "OPPORTUNIST" }, { M9A_DOC + 291, "Copies a foe's stat rises." }, \
    { M9A_NAME + 293, "SHARPNESS" }, { M9A_DOC + 293, "Ups slicing moves." }, \
    { M9A_NAME + 294, "SUPREME OVERLORD" }, { M9A_DOC + 294, "Ups power per fainted ally." }, \
    { M9A_NAME + 296, "TOXIC DEBRIS" }, { M9A_DOC + 296, "Physical hits lay Toxic Spikes." }, \
    { M9A_NAME + 297, "ARMOR TAIL" }, { M9A_DOC + 297, "Blocks foes' priority moves." }, \
    { M9A_NAME + 308, "TERA SHIFT" }, { M9A_DOC + 308, "Changes form as it comes out." }, \
    { M9A_NAME + 309, "TERA SHELL" }, { M9A_DOC + 309, "Full HP makes hits resisted." }, \
    { M9A_NAME + 310, "TERAFORM ZERO" }, { M9A_DOC + 310, "Clears weather and terrain." }, \
    { M9A_NAME + 312, "PIERCING DRILL" }, { M9A_DOC + 312, "Contact goes past PROTECT." }, \
    { M9A_NAME + 313, "DRAGONIZE" }, { M9A_DOC + 313, "NORMAL moves turn DRAGON." }, \
    { M9A_NAME + 314, "EELEVATE" }, { M9A_DOC + 314, "Floats; a knockout ups a stat." }, \
    { M9A_NAME + 316, "MEGA SOL" }, { M9A_DOC + 316, "Its moves act as in the sun." }, \
    { M9A_NAME + 317, "FIRE MANE" }, { M9A_DOC + 317, "Ups the power of FIRE moves." }, \
    { M9A_NAME + 319, "SPICY SPRAY" }, { M9A_DOC + 319, "A hit burns the attacker." }, \
    { M9A_NAME + 320, "AURA GUARD" }, { M9A_DOC + 320, "Halves damage from contact." }, \
    { M9A_NAME + 321, "SPECIAL ORDER" }, { M9A_DOC + 321, "Ups SP. ATK as it comes out." }, \

#define G9_SLICING_MOVES 15, 75, 163, 210, 314, 332, 348, 400, 403, 404, 427, 440, 533, 534, 548, 669
#define G9_WIND_MOVES 16, 18, 59, 177, 196, 201, 239, 257, 314, 366, 542, 572, 584
enum { M9A_FIRST = 0x3800, M9A_RUIN_ATK = M9A_FIRST, M9A_RUIN_DEF, M9A_RUIN_SPA, M9A_RUIN_SPD, M9A_ORICHALCUM, M9A_HADRON, M9A_PROTOSYNTHESIS, M9A_QUARK_DRIVE, M9A_BOOSTER, M9A_PARADOX_ENDS, M9A_OVERLORD, M9A_SAND_SPIT, M9A_SEED_SOWER, M9A_TOXIC_DEBRIS, M9A_MIRROR_ARMOR, M9A_COTTON_DOWN, M9A_QUICK_DRAW, M9A_UNSEEN, M9A_TERA_SHELL, M9A_TERAFORM_ZERO, M9A_ZERO_TO_HERO, M9A_ICE_FACE, M9A_ICE_FACE_BACK, M9A_LAST };
#define G9_ABILITY_MESSAGES \
    { M9A_RUIN_ATK, "{1e}'s {1c}{00}drains ATTACK on all sides!" }, \
    { M9A_RUIN_DEF, "{1e}'s {1c}{00}drains DEFENSE on all sides!" }, \
    { M9A_RUIN_SPA, "{1e}'s {1c}{00}drains SP. ATK on all sides!" }, \
    { M9A_RUIN_SPD, "{1e}'s {1c}{00}drains SP. DEF on all sides!" }, \
    { M9A_ORICHALCUM, "{1e} calls up{00}blazing sunlight!" }, \
    { M9A_HADRON, "{1e} floods the field{00}with ELECTRIC TERRAIN!" }, \
    { M9A_PROTOSYNTHESIS, "The fierce sun stirs up{00}{1e}'s PROTOSYNTHESIS!" }, \
    { M9A_QUARK_DRIVE, "The ELECTRIC TERRAIN starts up{00}{1e}'s QUARK DRIVE!" }, \
    { M9A_BOOSTER, "{1e}'s BOOSTER ENERGY{00}activated its {1c}!" }, \
    { M9A_PARADOX_ENDS, "{1e}'s {1c}{00}dies down again." }, \
    { M9A_OVERLORD, "{1e} draws power{00}from its defeated allies!" }, \
    { M9A_SAND_SPIT, "{1e}'s {1c}{00}fills the air with sand!" }, \
    { M9A_SEED_SOWER, "{1e}'s {1c}{00}grew GRASSY TERRAIN!" }, \
    { M9A_TOXIC_DEBRIS, "{1e}'s {1c}{00}scattered poison spikes!" }, \
    { M9A_MIRROR_ARMOR, "{1e}'s {1c}{00}reflected the stat drop!" }, \
    { M9A_COTTON_DOWN, "{1e}'s {1c}{00}scattered cotton all around!" }, \
    { M9A_QUICK_DRAW, "{1e}'s {1c}{00}let it move first!" }, \
    { M9A_UNSEEN, "{1e}'s {1c}{00}got past the protection!" }, \
    { M9A_TERA_SHELL, "{1e}'s shell shines{00}and dulls every attack!" }, \
    { M9A_TERAFORM_ZERO, "{1e}'s {1c}{00}calmed the weather and terrain!" }, \
    { M9A_ZERO_TO_HERO, "{1e} comes back{00}as a hero!" }, \
    { M9A_ICE_FACE, "{1e}'s {1c}{00}took the hit!" }, \
    { M9A_ICE_FACE_BACK, "{1e}'s {1c}{00}was restored by the hail!" }, \

