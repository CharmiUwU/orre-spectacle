/* Generations 8 and 9's held items the port adds (host/gen9_items.inc), after Legends: Z-A's Mega Stones (0x32C on), with
 * the items mechanic (M_ITEMS). Written by hand from Pokemon Showdown's data (data/items.ts; descriptions shortened to
 * the game's three lines). Their rows follow the Mega Stones' (host/gen6_items.h G9_ITEM_ROW). */
enum { G9_FIRST_ITEM = G9_FIRST_MEGA_ITEM + G9_MEGA_ITEMS, G9_HELD_ITEMS = 15 };
enum { G9_HOLD_HEAVY_DUTY_BOOTS = 200, G9_HOLD_BOOSTER_ENERGY, G9_HOLD_COVERT_CLOAK, G9_HOLD_LOADED_DICE, G9_HOLD_CLEAR_AMULET,
       G9_HOLD_MIRROR_HERB, G9_HOLD_PUNCHING_GLOVE, G9_HOLD_THROAT_SPRAY, G9_HOLD_EJECT_PACK, G9_HOLD_BLUNDER_POLICY,
       G9_HOLD_ROOM_SERVICE, G9_HOLD_UTILITY_UMBRELLA, G9_HOLD_ABILITY_SHIELD,
       G9_HOLD_RUSTED_SWORD, G9_HOLD_RUSTED_SHIELD };
/* Rusted Sword and Rusted Shield (forms job, 2026-12-14): Zacian and Zamazenta holding theirs are their Crowned forms
 * from the start (the bridge's start makes them so, as Showdown does at the battle's start: host/xd/harness.inc), and
 * the item can't be taken from them (host/gen6_abilities.inc g6_item_fixed). No Fling power: it can't be flung. */
enum { G9_RUSTED_SWORD = G9_FIRST_ITEM + 13, G9_RUSTED_SHIELD = G9_FIRST_ITEM + 14 };
/* item, row, hold effect, parameter, Fling power and effect, Natural Gift power and type, Pluck, price (as Showdown's
 * Fling power) */
#define G9_ITEM_ROWS \
    { G9_FIRST_ITEM + 0, G9_ITEM_ROW + 0, G9_HOLD_HEAVY_DUTY_BOOTS, 0, 80, 0, 0, 255, 0, 4000 },   /* Heavy-Duty Boots */ \
    { G9_FIRST_ITEM + 1, G9_ITEM_ROW + 1, G9_HOLD_BOOSTER_ENERGY, 0, 30, 0, 0, 255, 0, 4000 },   /* Booster Energy */ \
    { G9_FIRST_ITEM + 2, G9_ITEM_ROW + 2, G9_HOLD_COVERT_CLOAK, 0, 30, 0, 0, 255, 0, 4000 },   /* Covert Cloak */ \
    { G9_FIRST_ITEM + 3, G9_ITEM_ROW + 3, G9_HOLD_LOADED_DICE, 0, 30, 0, 0, 255, 0, 4000 },   /* Loaded Dice */ \
    { G9_FIRST_ITEM + 4, G9_ITEM_ROW + 4, G9_HOLD_CLEAR_AMULET, 0, 30, 0, 0, 255, 0, 4000 },   /* Clear Amulet */ \
    { G9_FIRST_ITEM + 5, G9_ITEM_ROW + 5, G9_HOLD_MIRROR_HERB, 0, 30, 0, 0, 255, 0, 4000 },   /* Mirror Herb */ \
    { G9_FIRST_ITEM + 6, G9_ITEM_ROW + 6, G9_HOLD_PUNCHING_GLOVE, 0, 30, 0, 0, 255, 0, 4000 },   /* Punching Glove */ \
    { G9_FIRST_ITEM + 7, G9_ITEM_ROW + 7, G9_HOLD_THROAT_SPRAY, 0, 30, 0, 0, 255, 0, 4000 },   /* Throat Spray */ \
    { G9_FIRST_ITEM + 8, G9_ITEM_ROW + 8, G9_HOLD_EJECT_PACK, 0, 50, 0, 0, 255, 0, 4000 },   /* Eject Pack */ \
    { G9_FIRST_ITEM + 9, G9_ITEM_ROW + 9, G9_HOLD_BLUNDER_POLICY, 0, 80, 0, 0, 255, 0, 4000 },   /* Blunder Policy */ \
    { G9_FIRST_ITEM + 10, G9_ITEM_ROW + 10, G9_HOLD_ROOM_SERVICE, 0, 100, 0, 0, 255, 0, 4000 },   /* Room Service */ \
    { G9_FIRST_ITEM + 11, G9_ITEM_ROW + 11, G9_HOLD_UTILITY_UMBRELLA, 0, 60, 0, 0, 255, 0, 4000 },   /* Utility Umbrella */ \
    { G9_FIRST_ITEM + 12, G9_ITEM_ROW + 12, G9_HOLD_ABILITY_SHIELD, 0, 30, 0, 0, 255, 0, 4000 },   /* Ability Shield */ \
    { G9_FIRST_ITEM + 13, G9_ITEM_ROW + 13, G9_HOLD_RUSTED_SWORD, 0, 0, 0, 0, 255, 0, 0 },   /* Rusted Sword */ \
    { G9_FIRST_ITEM + 14, G9_ITEM_ROW + 14, G9_HOLD_RUSTED_SHIELD, 0, 0, 0, 0, 255, 0, 0 },   /* Rusted Shield */
#define G9_ITEM_TEXTS \
    { G6_ITEM_NAME(G9_ITEM_ROW + 0), "HEAVY-DUTY BOOTS" }, { G6_ITEM_DOC(G9_ITEM_ROW + 0), "Boots that keep the holder{00}safe from traps and{00}hazards set on the field." }, \
    { G6_ITEM_NAME(G9_ITEM_ROW + 1), "BOOSTER ENERGY" }, { G6_ITEM_DOC(G9_ITEM_ROW + 1), "Energy that sets off{00}PROTOSYNTHESIS or{00}QUARK DRIVE. Used once." }, \
    { G6_ITEM_NAME(G9_ITEM_ROW + 2), "COVERT CLOAK" }, { G6_ITEM_DOC(G9_ITEM_ROW + 2), "A hooded cloak that keeps{00}off the added effects{00}of other POKéMON's moves." }, \
    { G6_ITEM_NAME(G9_ITEM_ROW + 3), "LOADED DICE" }, { G6_ITEM_DOC(G9_ITEM_ROW + 3), "Dice that make the holder's{00}moves that hit more than{00}once hit more times." }, \
    { G6_ITEM_NAME(G9_ITEM_ROW + 4), "CLEAR AMULET" }, { G6_ITEM_DOC(G9_ITEM_ROW + 4), "An amulet that keeps other{00}POKéMON from lowering{00}the holder's stats." }, \
    { G6_ITEM_NAME(G9_ITEM_ROW + 5), "MIRROR HERB" }, { G6_ITEM_DOC(G9_ITEM_ROW + 5), "An herb that copies a foe's{00}stat rises once,{00}then is used up." }, \
    { G6_ITEM_NAME(G9_ITEM_ROW + 6), "PUNCHING GLOVE" }, { G6_ITEM_DOC(G9_ITEM_ROW + 6), "A glove that powers up{00}punching moves and keeps{00}them from making contact." }, \
    { G6_ITEM_NAME(G9_ITEM_ROW + 7), "THROAT SPRAY" }, { G6_ITEM_DOC(G9_ITEM_ROW + 7), "A spray that raises SP. ATK{00}after the holder uses a{00}sound move. Used once." }, \
    { G6_ITEM_NAME(G9_ITEM_ROW + 8), "EJECT PACK" }, { G6_ITEM_DOC(G9_ITEM_ROW + 8), "A pack that switches the{00}holder out when its stats{00}are lowered. Used once." }, \
    { G6_ITEM_NAME(G9_ITEM_ROW + 9), "BLUNDER POLICY" }, { G6_ITEM_DOC(G9_ITEM_ROW + 9), "Sharply raises SPEED if{00}the holder's move misses.{00}Used once." }, \
    { G6_ITEM_NAME(G9_ITEM_ROW + 10), "ROOM SERVICE" }, { G6_ITEM_DOC(G9_ITEM_ROW + 10), "Lowers the holder's SPEED{00}when TRICK ROOM takes{00}effect. Used once." }, \
    { G6_ITEM_NAME(G9_ITEM_ROW + 11), "UTILITY UMBRELLA" }, { G6_ITEM_DOC(G9_ITEM_ROW + 11), "An umbrella that keeps off{00}the effects of rain and{00}harsh sunlight." }, \
    { G6_ITEM_NAME(G9_ITEM_ROW + 12), "ABILITY SHIELD" }, { G6_ITEM_DOC(G9_ITEM_ROW + 12), "A shield that keeps the{00}holder's ABILITY from being{00}changed or ignored." }, \
    { G6_ITEM_NAME(G9_ITEM_ROW + 13), "RUSTED SWORD" }, { G6_ITEM_DOC(G9_ITEM_ROW + 13), "A rusty sword that{00}turns ZACIAN into its{00}Crowned Sword form." }, \
    { G6_ITEM_NAME(G9_ITEM_ROW + 14), "RUSTED SHIELD" }, { G6_ITEM_DOC(G9_ITEM_ROW + 14), "A rusty shield that{00}turns ZAMAZENTA into its{00}Crowned Shield form." },
/* the launcher's list (notes/make_gen9_items.py reads these): number, Showdown's name, description */
/* item 0x32C "Heavy-Duty Boots" "Boots that keep the holder safe from traps and hazards set on the field." */
/* item 0x32D "Booster Energy" "Energy that sets off PROTOSYNTHESIS or QUARK DRIVE. Used once." */
/* item 0x32E "Covert Cloak" "A hooded cloak that keeps off the added effects of other Pokémon's moves." */
/* item 0x32F "Loaded Dice" "Dice that make the holder's moves that hit more than once hit more times." */
/* item 0x330 "Clear Amulet" "An amulet that keeps other Pokémon from lowering the holder's stats." */
/* item 0x331 "Mirror Herb" "An herb that copies a foe's stat rises once, then is used up." */
/* item 0x332 "Punching Glove" "A glove that powers up punching moves and keeps them from making contact." */
/* item 0x333 "Throat Spray" "A spray that raises SP. ATK after the holder uses a sound move. Used once." */
/* item 0x334 "Eject Pack" "A pack that switches the holder out when its stats are lowered. Used once." */
/* item 0x335 "Blunder Policy" "Sharply raises SPEED if the holder's move misses. Used once." */
/* item 0x336 "Room Service" "Lowers the holder's SPEED when TRICK ROOM takes effect. Used once." */
/* item 0x337 "Utility Umbrella" "An umbrella that keeps off the effects of rain and harsh sunlight." */
/* item 0x338 "Ability Shield" "A shield that keeps the holder's ABILITY from being changed or ignored." */
/* item 0x339 "Rusted Sword" "A rusty sword that turns ZACIAN into its Crowned Sword form." */
/* item 0x33A "Rusted Shield" "A rusty shield that turns ZAMAZENTA into its Crowned Shield form." */
