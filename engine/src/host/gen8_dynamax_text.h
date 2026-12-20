/* Original short battle notifications for Spectacle. */
enum { M8D_FIRST = 0x5000, M8D_BROKEN = M8D_FIRST, M8D_BLOCKED, M8D_SUN, M8D_RAIN, M8D_SAND, M8D_HAIL,
       M8D_FIRE_SURROUNDS, M8D_ROCKS_SURROUND, M8D_VINES, M8D_VORTEX, M8D_STEEL_FLOATS, M8D_STEEL_GONE,
       M8D_WILDFIRE_HURTS, M8D_VOLCALITH_HURTS, M8D_VINE_LASH_HURTS, M8D_CANNONADE_HURTS, M8D_STEEL_BITES,
       M8D_QUICKSAND, M8D_FIERY_VORTEX, M8D_GRAVITY, M8D_AURORA_VEIL, M8D_CRIT, M8D_HEALED, M8D_CURED, M8D_PP,
       M8D_TORMENT, M8D_CANT_ESCAPE, M8D_BERRY, M8D_ROCKS_FLOAT, M8D_HAZARDS_GONE, M8D_FAILED, M8D_DROWSY, M8D_LOVE, M8D_TRAP_HURTS, M8D_NO_EFFECT,
       M8D_PILL, M8D_PILL_ON, M8D_PILL_R, M8D_PILL_R_ON, M8D_LAST,
       M8D_MAX_NAME = 0x5100, M8D_MAX_GUARD_NAME = M8D_MAX_NAME + 19, M8D_GMAX_NAME = 0x5140 };
#define G8_DYNAMAX_MESSAGES \
    { M8D_BROKEN, "{10} took a hit{00}through its shield!" }, \
    { M8D_BLOCKED, "Dynamax stopped the move!" }, \
    { M8D_SUN, "Sunlight fills the field." }, \
    { M8D_RAIN, "Rain falls on the field." }, \
    { M8D_SAND, "Sand sweeps the field." }, \
    { M8D_HAIL, "Hail falls on the field." }, \
    { M8D_FIRE_SURROUNDS, "Fire encircles the other team!" }, \
    { M8D_ROCKS_SURROUND, "Rocks close in on the other team!" }, \
    { M8D_VINES, "Vines bind the other team!" }, \
    { M8D_VORTEX, "A current surrounds the other team!" }, \
    { M8D_STEEL_FLOATS, "Metal spikes cover the far side!" }, \
    { M8D_STEEL_GONE, "The steel around {1e}{00}fell away." }, \
    { M8D_WILDFIRE_HURTS, "Flames scorch {0f}!" }, \
    { M8D_VOLCALITH_HURTS, "Falling rocks strike {0f}!" }, \
    { M8D_VINE_LASH_HURTS, "Vines squeeze {0f}!" }, \
    { M8D_CANNONADE_HURTS, "A whirlpool batters {0f}!" }, \
    { M8D_STEEL_BITES, "Steel cuts into {1e}!" }, \
    { M8D_QUICKSAND, "Quicksand grips the other team!" }, \
    { M8D_FIERY_VORTEX, "Flames trap the other team!" }, \
    { M8D_GRAVITY, "Gravity grew stronger." }, \
    { M8D_AURORA_VEIL, "A shimmering veil shields{00}the team of {1e}!" }, \
    { M8D_CRIT, "{1e} focuses!" }, \
    { M8D_HEALED, "{1e} recovered HP." }, \
    { M8D_CURED, "{1e} feels better." }, \
    { M8D_PP, "{28} lost two PP." }, \
    { M8D_TORMENT, "{1e} is tormented!" }, \
    { M8D_CANT_ESCAPE, "{1e} is trapped." }, \
    { M8D_BERRY, "{1e} found a {29}." }, \
    { M8D_ROCKS_FLOAT, "Rocks hover over the other team!" }, \
    { M8D_HAZARDS_GONE, "The hazards around {1e}{00}cleared." }, \
    { M8D_FAILED, "The move failed." }, \
    { M8D_DROWSY, "{1e} looks sleepy." }, \
    { M8D_LOVE, "{1e} is infatuated." }, \
    { M8D_NO_EFFECT, "No effect on {1e}." }, \
    { M8D_TRAP_HURTS, "The trap hurts {0f}!" }, \
    { M8D_PILL, "{07:03}DYNAMAX" }, \
    { M8D_PILL_ON, "{07:03}DYNAMAX" }, \
    { M8D_PILL_R, "{07:03}R: DYNAMAX" }, \
    { M8D_PILL_R_ON, "{07:03}R: DYNAMAX" },
#define G8_DYNAMAX_NAME_TEXTS \
    { M8D_MAX_NAME + 0, "MAX STRIKE" }, { M8D_MAX_NAME + 1, "MAX KNUCKLE" }, { M8D_MAX_NAME + 2, "MAX AIRSTREAM" }, \
    { M8D_MAX_NAME + 3, "MAX OOZE" }, { M8D_MAX_NAME + 4, "MAX QUAKE" }, { M8D_MAX_NAME + 5, "MAX ROCKFALL" }, \
    { M8D_MAX_NAME + 6, "MAX FLUTTERBY" }, { M8D_MAX_NAME + 7, "MAX PHANTASM" }, { M8D_MAX_NAME + 8, "MAX STEELSPIKE" }, \
    { M8D_MAX_NAME + 10, "MAX FLARE" }, { M8D_MAX_NAME + 11, "MAX GEYSER" }, { M8D_MAX_NAME + 12, "MAX OVERGROWTH" }, \
    { M8D_MAX_NAME + 13, "MAX LIGHTNING" }, { M8D_MAX_NAME + 14, "MAX MINDSTORM" }, { M8D_MAX_NAME + 15, "MAX HAILSTORM" }, \
    { M8D_MAX_NAME + 16, "MAX WYRMWIND" }, { M8D_MAX_NAME + 17, "MAX DARKNESS" }, { M8D_MAX_NAME + 18, "MAX STARFALL" }, \
    { M8D_MAX_GUARD_NAME, "MAX GUARD" }, \
    { M8D_GMAX_NAME + 0, "G-MAX WILDFIRE" }, { M8D_GMAX_NAME + 1, "G-MAX BEFUDDLE" }, { M8D_GMAX_NAME + 2, "G-MAX VOLT CRASH" }, \
    { M8D_GMAX_NAME + 3, "G-MAX GOLD RUSH" }, { M8D_GMAX_NAME + 4, "G-MAX CHI STRIKE" }, { M8D_GMAX_NAME + 5, "G-MAX TERROR" }, \
    { M8D_GMAX_NAME + 6, "G-MAX RESONANCE" }, { M8D_GMAX_NAME + 7, "G-MAX CUDDLE" }, { M8D_GMAX_NAME + 8, "G-MAX REPLENISH" }, \
    { M8D_GMAX_NAME + 9, "G-MAX MALODOR" }, { M8D_GMAX_NAME + 10, "G-MAX STONESURGE" }, { M8D_GMAX_NAME + 11, "G-MAX WIND RAGE" }, \
    { M8D_GMAX_NAME + 12, "G-MAX STUN SHOCK" }, { M8D_GMAX_NAME + 13, "G-MAX FINALE" }, { M8D_GMAX_NAME + 14, "G-MAX DEPLETION" }, \
    { M8D_GMAX_NAME + 15, "G-MAX GRAVITAS" }, { M8D_GMAX_NAME + 16, "G-MAX VOLCALITH" }, { M8D_GMAX_NAME + 17, "G-MAX SANDBLAST" }, \
    { M8D_GMAX_NAME + 18, "G-MAX SNOOZE" }, { M8D_GMAX_NAME + 19, "G-MAX TARTNESS" }, { M8D_GMAX_NAME + 20, "G-MAX SWEETNESS" }, \
    { M8D_GMAX_NAME + 21, "G-MAX SMITE" }, { M8D_GMAX_NAME + 22, "G-MAX STEELSURGE" }, { M8D_GMAX_NAME + 23, "G-MAX MELTDOWN" }, \
    { M8D_GMAX_NAME + 24, "G-MAX FOAM BURST" }, { M8D_GMAX_NAME + 25, "G-MAX CENTIFERNO" }, { M8D_GMAX_NAME + 26, "G-MAX VINE LASH" }, \
    { M8D_GMAX_NAME + 27, "G-MAX CANNONADE" }, { M8D_GMAX_NAME + 28, "G-MAX DRUM SOLO" }, { M8D_GMAX_NAME + 29, "G-MAX FIREBALL" }, \
    { M8D_GMAX_NAME + 30, "G-MAX HYDROSNIPE" }, { M8D_GMAX_NAME + 31, "G-MAX ONE BLOW" }, { M8D_GMAX_NAME + 32, "G-MAX RAPID FLOW" },
