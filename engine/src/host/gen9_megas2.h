/* from Pokemon Showdown's data (@pkmn/dex 0.11.2, MIT) */
/* The Legends: Z-A update's and Mega Dimension's Mega Evolutions, as host/gen6_megas.h's rows (G6Mega): its
 * Pokemon (National number), its stone (the port's number), its form (the pack's form number), Primal 0, base stats, types,
 * ability (the port's number), weight (hg) and name. host/gen6_mega.inc plays them after Terapagos's forms. */
enum { G9_FIRST_MEGA2_ITEM = 0x33B, G9_MEGA2_ITEMS = 19, G9_MEGAS2 = 23 };
static const G6Mega g9_megas2[G9_MEGAS2] = {
    { 26, 0x33B, 2, 0, { 60, 135, 95, 90, 95, 110 }, { 13, 13 }, 227, 380, "MEGA RAICHU X" },   /* Raichu-Mega-X, Raichunite X, Electric Surge */
    { 26, 0x33C, 3, 0, { 60, 100, 55, 160, 80, 130 }, { 13, 13 }, 99, 260, "MEGA RAICHU Y" },   /* Raichu-Mega-Y, Raichunite Y, No Guard */
    { 358, 0x33D, 1, 0, { 75, 50, 110, 135, 120, 65 }, { 14, 8 }, 26, 80, "MEGA CHIMECHO" },   /* Chimecho-Mega, Chimechite, Levitate */
    { 359, 0x33E, 2, 0, { 65, 154, 60, 75, 60, 151 }, { 17, 7 }, 293, 490, "MEGA ABSOL Z" },   /* Absol-Mega-Z, Absolite Z, Sharpness */
    { 398, 0x33F, 1, 0, { 85, 140, 100, 60, 90, 110 }, { 1, 2 }, 127, 500, "MEGA STARAPTOR" },   /* Staraptor-Mega, Staraptite, Contrary */
    { 445, 0x340, 2, 0, { 108, 130, 85, 141, 85, 151 }, { 16, 16 }, 26, 990, "MEGA GARCHOMP Z" },   /* Garchomp-Mega-Z, Garchompite Z, Levitate */
    { 448, 0x341, 2, 0, { 70, 100, 70, 164, 70, 151 }, { 1, 8 }, 320, 494, "MEGA LUCARIO Z" },   /* Lucario-Mega-Z, Lucarionite Z, Aura Guard */
    { 485, 0x342, 1, 0, { 91, 120, 106, 175, 141, 67 }, { 10, 8 }, 196, 5700, "MEGA HEATRAN" },   /* Heatran-Mega, Heatranite, Water Compaction */
    { 491, 0x343, 1, 0, { 70, 120, 130, 165, 130, 85 }, { 17, 17 }, 123, 2400, "MEGA DARKRAI" },   /* Darkrai-Mega, Darkranite, Bad Dreams */
    { 623, 0x344, 1, 0, { 89, 159, 105, 70, 105, 55 }, { 4, 7 }, 261, 3300, "MEGA GOLURK" },   /* Golurk-Mega, Golurkite, Unseen Fist */
    { 678, 0x345, 1, 0, { 74, 48, 76, 143, 101, 124 }, { 14, 14 }, 36, 101, "MEGA MEOWSTIC" },   /* Meowstic-M-Mega, Meowsticite, Trace */
    { 678, 0x345, 2, 0, { 74, 48, 76, 143, 101, 124 }, { 14, 14 }, 36, 101, "MEGA MEOWSTIC" },   /* Meowstic-F-Mega, Meowsticite, Trace */
    { 740, 0x346, 1, 0, { 97, 157, 122, 62, 107, 33 }, { 1, 15 }, 89, 2528, "MEGA CRABOMINABLE" },   /* Crabominable-Mega, Crabominite, Iron Fist */
    { 768, 0x347, 1, 0, { 75, 150, 175, 70, 120, 40 }, { 6, 8 }, 182, 1480, "MEGA GOLISOPOD" },   /* Golisopod-Mega, Golisopite, Tough Claws */
    { 801, 0x348, 2, 0, { 80, 125, 115, 170, 115, 95 }, { 8, 18 }, 221, 2481, "MEGA MAGEARNA" },   /* Magearna-Mega, Magearnite, Soul-Heart */
    { 801, 0x348, 3, 0, { 80, 125, 115, 170, 115, 95 }, { 8, 18 }, 221, 2481, "MEGA MAGEARNA" },   /* Magearna-Original-Mega, Magearnite, Soul-Heart */
    { 807, 0x349, 1, 0, { 88, 157, 75, 147, 80, 153 }, { 13, 13 }, 10, 445, "MEGA ZERAORA" },   /* Zeraora-Mega, Zeraorite, Volt Absorb */
    { 952, 0x34A, 1, 0, { 65, 138, 85, 138, 85, 75 }, { 12, 10 }, 319, 220, "MEGA SCOVILLAIN" },   /* Scovillain-Mega, Scovillainite, Spicy Spray */
    { 970, 0x34B, 1, 0, { 83, 90, 105, 150, 96, 101 }, { 5, 3 }, 91, 770, "MEGA GLIMMORA" },   /* Glimmora-Mega, Glimmoranite, Adaptability */
    { 978, 0x34C, 1, 0, { 68, 65, 90, 135, 125, 92 }, { 16, 11 }, 321, 240, "MEGA TATSUGIRI" },   /* Tatsugiri-Curly-Mega, Tatsugirinite, Special Order */
    { 978, 0x34C, 2, 0, { 68, 65, 90, 135, 125, 92 }, { 16, 11 }, 321, 240, "MEGA TATSUGIRI" },   /* Tatsugiri-Droopy-Mega, Tatsugirinite, Special Order */
    { 978, 0x34C, 3, 0, { 68, 65, 90, 135, 125, 92 }, { 16, 11 }, 321, 240, "MEGA TATSUGIRI" },   /* Tatsugiri-Stretchy-Mega, Tatsugirinite, Special Order */
    { 998, 0x34D, 1, 0, { 115, 175, 117, 105, 101, 87 }, { 16, 15 }, 271, 3150, "MEGA BAXCALIBUR" },   /* Baxcalibur-Mega, Baxcalibrite, Thermal Exchange */
};
/* whose each is (Showdown's megaStone: by the holder's species): the row in the rules' numbers (host/mechanics.c
 * colo_rules_species), and the look it must have (host/pokemonlook.c colo_pokemon_look_form, its form number) or 0xFF any */
static const struct { u16 row; u8 look; } g9_megas2_holder[G9_MEGAS2] = {
    { 26, 0xFF },   /* Raichu-Mega-X: Raichu (table row 26) */
    { 26, 0xFF },   /* Raichu-Mega-Y: Raichu (table row 26) */
    { 411, 0xFF },   /* Chimecho-Mega: Chimecho (table row 411) */
    { 376, 0xFF },   /* Absol-Mega-Z: Absol (table row 376) */
    { 424, 0xFF },   /* Staraptor-Mega: Staraptor (table row 426) */
    { 471, 0xFF },   /* Garchomp-Mega-Z: Garchomp (table row 473) */
    { 474, 0xFF },   /* Lucario-Mega-Z: Lucario (table row 476) */
    { 511, 0xFF },   /* Heatran-Mega: Heatran (table row 513) */
    { 517, 0xFF },   /* Darkrai-Mega: Darkrai (table row 519) */
    { 649, 0xFF },   /* Golurk-Mega: Golurk (table row 651) */
    { 704, 0xFF },   /* Meowstic-M-Mega: Meowstic (table row 706) */
    { 766, 0xFF },   /* Meowstic-F-Mega: Meowstic-F (table row 768) */
    { 810, 0xFF },   /* Crabominable-Mega: Crabominable (table row 812) */
    { 838, 0xFF },   /* Golisopod-Mega: Golisopod (table row 840) */
    { 871, 0 },   /* Magearna-Mega: Magearna (table row 873), look 0 (not the Original Color) */
    { 871, 1 },   /* Magearna-Original-Mega: Magearna-Original (table row 873), look 1 (original-color) */
    { 877, 0xFF },   /* Zeraora-Mega: Zeraora (table row 879) */
    { 1032, 0xFF },   /* Scovillain-Mega: Scovillain (table row 1034) */
    { 1050, 0xFF },   /* Glimmora-Mega: Glimmora (table row 1052) */
    { 1058, 0xFF },   /* Tatsugiri-Curly-Mega: Tatsugiri (table row 1060) */
    { 1164, 0xFF },   /* Tatsugiri-Droopy-Mega: Tatsugiri-Droopy (table row 1166) */
    { 1165, 0xFF },   /* Tatsugiri-Stretchy-Mega: Tatsugiri-Stretchy (table row 1167) */
    { 1078, 0xFF },   /* Baxcalibur-Mega: Baxcalibur (table row 1080) */
};
/* the stones, from G9_FIRST_MEGA2_ITEM: name, then the Pokemon it is for (National number) */
static const struct { const char* name; u16 national; } g9_mega2_items[G9_MEGA2_ITEMS] = {
    { "RAICHUNITE X", 26 },   /* 0x33B (XD 873) */
    { "RAICHUNITE Y", 26 },   /* 0x33C (XD 874) */
    { "CHIMECHITE", 358 },   /* 0x33D (XD 875) */
    { "ABSOLITE Z", 359 },   /* 0x33E (XD 876) */
    { "STARAPTITE", 398 },   /* 0x33F (XD 877) */
    { "GARCHOMPITE Z", 445 },   /* 0x340 (XD 878) */
    { "LUCARIONITE Z", 448 },   /* 0x341 (XD 879) */
    { "HEATRANITE", 485 },   /* 0x342 (XD 880) */
    { "DARKRANITE", 491 },   /* 0x343 (XD 881) */
    { "GOLURKITE", 623 },   /* 0x344 (XD 882) */
    { "MEOWSTICITE", 678 },   /* 0x345 (XD 883) */
    { "CRABOMINITE", 740 },   /* 0x346 (XD 884) */
    { "GOLISOPITE", 768 },   /* 0x347 (XD 885) */
    { "MAGEARNITE", 801 },   /* 0x348 (XD 886) */
    { "ZERAORITE", 807 },   /* 0x349 (XD 887) */
    { "SCOVILLAINITE", 952 },   /* 0x34A (XD 888) */
    { "GLIMMORANITE", 970 },   /* 0x34B (XD 889) */
    { "TATSUGIRINITE", 978 },   /* 0x34C (XD 890) */
    { "BAXCALIBRITE", 998 },   /* 0x34D (XD 891) */
};
/* their item rows (G4Item), G9_MEGA2_ROW on (host/gen6_items.h) */
#define G9_MEGA2_ITEM_ROWS \
    { 0x33B, G9_MEGA2_ROW + 0, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Raichunite X */ \
    { 0x33C, G9_MEGA2_ROW + 1, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Raichunite Y */ \
    { 0x33D, G9_MEGA2_ROW + 2, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Chimechite */ \
    { 0x33E, G9_MEGA2_ROW + 3, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Absolite Z */ \
    { 0x33F, G9_MEGA2_ROW + 4, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Staraptite */ \
    { 0x340, G9_MEGA2_ROW + 5, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Garchompite Z */ \
    { 0x341, G9_MEGA2_ROW + 6, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Lucarionite Z */ \
    { 0x342, G9_MEGA2_ROW + 7, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Heatranite */ \
    { 0x343, G9_MEGA2_ROW + 8, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Darkranite */ \
    { 0x344, G9_MEGA2_ROW + 9, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Golurkite */ \
    { 0x345, G9_MEGA2_ROW + 10, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Meowsticite */ \
    { 0x346, G9_MEGA2_ROW + 11, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Crabominite */ \
    { 0x347, G9_MEGA2_ROW + 12, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Golisopite */ \
    { 0x348, G9_MEGA2_ROW + 13, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Magearnite */ \
    { 0x349, G9_MEGA2_ROW + 14, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Zeraorite */ \
    { 0x34A, G9_MEGA2_ROW + 15, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Scovillainite */ \
    { 0x34B, G9_MEGA2_ROW + 16, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Glimmoranite */ \
    { 0x34C, G9_MEGA2_ROW + 17, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Tatsugirinite */ \
    { 0x34D, G9_MEGA2_ROW + 18, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Baxcalibrite */ \

/* the forms' names, as the battle says them (host/gen6_mega_text.h M9M2_NAME) */
#define G9_MEGA2_NAME_TEXTS \
    { M9M2_NAME + 0, "MEGA RAICHU X" }, \
    { M9M2_NAME + 1, "MEGA RAICHU Y" }, \
    { M9M2_NAME + 2, "MEGA CHIMECHO" }, \
    { M9M2_NAME + 3, "MEGA ABSOL Z" }, \
    { M9M2_NAME + 4, "MEGA STARAPTOR" }, \
    { M9M2_NAME + 5, "MEGA GARCHOMP Z" }, \
    { M9M2_NAME + 6, "MEGA LUCARIO Z" }, \
    { M9M2_NAME + 7, "MEGA HEATRAN" }, \
    { M9M2_NAME + 8, "MEGA DARKRAI" }, \
    { M9M2_NAME + 9, "MEGA GOLURK" }, \
    { M9M2_NAME + 10, "MEGA MEOWSTIC" }, \
    { M9M2_NAME + 11, "MEGA MEOWSTIC" }, \
    { M9M2_NAME + 12, "MEGA CRABOMINABLE" }, \
    { M9M2_NAME + 13, "MEGA GOLISOPOD" }, \
    { M9M2_NAME + 14, "MEGA MAGEARNA" }, \
    { M9M2_NAME + 15, "MEGA MAGEARNA" }, \
    { M9M2_NAME + 16, "MEGA ZERAORA" }, \
    { M9M2_NAME + 17, "MEGA SCOVILLAIN" }, \
    { M9M2_NAME + 18, "MEGA GLIMMORA" }, \
    { M9M2_NAME + 19, "MEGA TATSUGIRI" }, \
    { M9M2_NAME + 20, "MEGA TATSUGIRI" }, \
    { M9M2_NAME + 21, "MEGA TATSUGIRI" }, \
    { M9M2_NAME + 22, "MEGA BAXCALIBUR" }, \

/* the stones' names (the update's own spelling, as Showdown's) and descriptions (as the first 26 stones') */
#define G9_MEGA2_ITEM_TEXTS \
    { G6_ITEM_NAME(G9_MEGA2_ROW + 0), "RAICHUNITE X" }, { G6_ITEM_DOC(G9_MEGA2_ROW + 0), "One of the mysterious Mega Stones.{00}Held by Raichu, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA2_ROW + 1), "RAICHUNITE Y" }, { G6_ITEM_DOC(G9_MEGA2_ROW + 1), "One of the mysterious Mega Stones.{00}Held by Raichu, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA2_ROW + 2), "CHIMECHITE" }, { G6_ITEM_DOC(G9_MEGA2_ROW + 2), "One of the mysterious Mega Stones.{00}Held by Chimecho, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA2_ROW + 3), "ABSOLITE Z" }, { G6_ITEM_DOC(G9_MEGA2_ROW + 3), "One of the mysterious Mega Stones.{00}Held by Absol, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA2_ROW + 4), "STARAPTITE" }, { G6_ITEM_DOC(G9_MEGA2_ROW + 4), "One of the mysterious Mega Stones.{00}Held by Staraptor, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA2_ROW + 5), "GARCHOMPITE Z" }, { G6_ITEM_DOC(G9_MEGA2_ROW + 5), "One of the mysterious Mega Stones.{00}Held by Garchomp, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA2_ROW + 6), "LUCARIONITE Z" }, { G6_ITEM_DOC(G9_MEGA2_ROW + 6), "One of the mysterious Mega Stones.{00}Held by Lucario, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA2_ROW + 7), "HEATRANITE" }, { G6_ITEM_DOC(G9_MEGA2_ROW + 7), "One of the mysterious Mega Stones.{00}Held by Heatran, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA2_ROW + 8), "DARKRANITE" }, { G6_ITEM_DOC(G9_MEGA2_ROW + 8), "One of the mysterious Mega Stones.{00}Held by Darkrai, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA2_ROW + 9), "GOLURKITE" }, { G6_ITEM_DOC(G9_MEGA2_ROW + 9), "One of the mysterious Mega Stones.{00}Held by Golurk, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA2_ROW + 10), "MEOWSTICITE" }, { G6_ITEM_DOC(G9_MEGA2_ROW + 10), "One of the mysterious Mega Stones.{00}Held by Meowstic, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA2_ROW + 11), "CRABOMINITE" }, { G6_ITEM_DOC(G9_MEGA2_ROW + 11), "One of the mysterious Mega Stones.{00}Held by Crabominable, it lets it{00}Mega Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA2_ROW + 12), "GOLISOPITE" }, { G6_ITEM_DOC(G9_MEGA2_ROW + 12), "One of the mysterious Mega Stones.{00}Held by Golisopod, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA2_ROW + 13), "MAGEARNITE" }, { G6_ITEM_DOC(G9_MEGA2_ROW + 13), "One of the mysterious Mega Stones.{00}Held by Magearna, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA2_ROW + 14), "ZERAORITE" }, { G6_ITEM_DOC(G9_MEGA2_ROW + 14), "One of the mysterious Mega Stones.{00}Held by Zeraora, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA2_ROW + 15), "SCOVILLAINITE" }, { G6_ITEM_DOC(G9_MEGA2_ROW + 15), "One of the mysterious Mega Stones.{00}Held by Scovillain, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA2_ROW + 16), "GLIMMORANITE" }, { G6_ITEM_DOC(G9_MEGA2_ROW + 16), "One of the mysterious Mega Stones.{00}Held by Glimmora, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA2_ROW + 17), "TATSUGIRINITE" }, { G6_ITEM_DOC(G9_MEGA2_ROW + 17), "One of the mysterious Mega Stones.{00}Held by Tatsugiri, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA2_ROW + 18), "BAXCALIBRITE" }, { G6_ITEM_DOC(G9_MEGA2_ROW + 18), "One of the mysterious Mega Stones.{00}Held by Baxcalibur, it lets it Mega{00}Evolve during battle." }, \

