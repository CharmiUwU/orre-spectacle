/* from Pokemon Showdown's data (@pkmn/dex 0.11.2, MIT) */
/* Legends: Z-A's new Mega Evolutions, as host/gen6_megas.h's rows (G6Mega): its Pokemon (National number), its stone (the
 * port's number), its form (the pack's form number), Primal 0, base stats, types, ability (the port's number),
 * weight (hg) and name. host/gen6_mega.inc plays them after generation 6's (G6M_ALL). */
enum { G9_FIRST_MEGA_ITEM = 0x312, G9_MEGA_ITEMS = 26, G9_MEGAS = 26 };
static const G6Mega g9_megas[G9_MEGAS] = {
    { 36, 0x312, 1, 0, { 95, 80, 93, 135, 110, 70 }, { 18, 2 }, 157, 423, "MEGA CLEFABLE" },   /* Clefable-Mega, Clefablite, Magic Bounce */
    { 71, 0x313, 1, 0, { 80, 125, 85, 135, 95, 70 }, { 12, 3 }, 216, 1255, "MEGA VICTREEBEL" },   /* Victreebel-Mega, Victreebelite, Innards Out */
    { 121, 0x314, 1, 0, { 60, 100, 105, 130, 105, 120 }, { 11, 14 }, 37, 800, "MEGA STARMIE" },   /* Starmie-Mega, Starminite, Huge Power */
    { 149, 0x315, 1, 0, { 91, 124, 115, 145, 125, 100 }, { 16, 2 }, 137, 2900, "MEGA DRAGONITE" },   /* Dragonite-Mega, Dragoninite, Multiscale */
    { 154, 0x316, 1, 0, { 80, 92, 115, 143, 115, 80 }, { 12, 18 }, 316, 2010, "MEGA MEGANIUM" },   /* Meganium-Mega, Meganiumite, Mega Sol */
    { 160, 0x317, 1, 0, { 85, 160, 125, 89, 93, 78 }, { 11, 16 }, 313, 1088, "MEGA FERALIGATR" },   /* Feraligatr-Mega, Feraligite, Dragonize */
    { 227, 0x318, 1, 0, { 65, 140, 110, 40, 100, 110 }, { 8, 2 }, 243, 404, "MEGA SKARMORY" },   /* Skarmory-Mega, Skarmorite, Stalwart */
    { 478, 0x319, 1, 0, { 70, 80, 70, 140, 100, 120 }, { 15, 7 }, 117, 296, "MEGA FROSLASS" },   /* Froslass-Mega, Froslassite, Snow Warning */
    { 500, 0x31A, 1, 0, { 110, 148, 75, 110, 110, 75 }, { 10, 1 }, 104, 1803, "MEGA EMBOAR" },   /* Emboar-Mega, Emboarite, Mold Breaker */
    { 530, 0x31B, 1, 0, { 110, 165, 100, 65, 65, 103 }, { 4, 8 }, 312, 600, "MEGA EXCADRILL" },   /* Excadrill-Mega, Excadrite, Piercing Drill */
    { 545, 0x31C, 1, 0, { 60, 140, 149, 75, 99, 62 }, { 6, 3 }, 75, 2305, "MEGA SCOLIPEDE" },   /* Scolipede-Mega, Scolipite, Shell Armor */
    { 560, 0x31D, 1, 0, { 65, 130, 135, 55, 135, 68 }, { 17, 1 }, 22, 310, "MEGA SCRAFTY" },   /* Scrafty-Mega, Scraftinite, Intimidate */
    { 604, 0x31E, 1, 0, { 85, 145, 80, 135, 90, 80 }, { 13, 13 }, 314, 1800, "MEGA EELEKTROSS" },   /* Eelektross-Mega, Eelektrossite, Eelevate */
    { 609, 0x31F, 1, 0, { 60, 75, 110, 175, 110, 90 }, { 7, 10 }, 152, 696, "MEGA CHANDELURE" },   /* Chandelure-Mega, Chandelurite, Infiltrator */
    { 652, 0x320, 1, 0, { 88, 137, 172, 74, 115, 44 }, { 12, 1 }, 172, 900, "MEGA CHESNAUGHT" },   /* Chesnaught-Mega, Chesnaughtite, Bulletproof */
    { 655, 0x321, 1, 0, { 75, 69, 72, 159, 125, 134 }, { 10, 14 }, 26, 390, "MEGA DELPHOX" },   /* Delphox-Mega, Delphoxite, Levitate */
    { 658, 0x322, 3, 0, { 72, 125, 77, 133, 81, 142 }, { 11, 17 }, 169, 400, "MEGA GRENINJA" },   /* Greninja-Mega, Greninjite, Protean */
    { 668, 0x323, 1, 0, { 86, 88, 92, 129, 86, 126 }, { 10, 0 }, 317, 933, "MEGA PYROAR" },   /* Pyroar-Mega, Pyroarite, Fire Mane */
    { 670, 0x324, 6, 0, { 74, 85, 87, 155, 148, 102 }, { 18, 18 }, 188, 1008, "MEGA FLOETTE" },   /* Floette-Mega, Floettite, Fairy Aura */
    { 687, 0x325, 1, 0, { 86, 102, 88, 98, 120, 88 }, { 17, 14 }, 127, 698, "MEGA MALAMAR" },   /* Malamar-Mega, Malamarite, Contrary */
    { 689, 0x326, 1, 0, { 72, 140, 130, 64, 106, 88 }, { 5, 1 }, 182, 1000, "MEGA BARBARACLE" },   /* Barbaracle-Mega, Barbaracite, Tough Claws */
    { 691, 0x327, 1, 0, { 65, 85, 105, 132, 163, 44 }, { 3, 16 }, 145, 1003, "MEGA DRAGALGE" },   /* Dragalge-Mega, Dragalgite, Regenerator */
    { 701, 0x328, 1, 0, { 78, 137, 100, 74, 93, 118 }, { 1, 2 }, 99, 250, "MEGA HAWLUCHA" },   /* Hawlucha-Mega, Hawluchanite, No Guard */
    { 718, 0x329, 5, 0, { 216, 70, 91, 216, 85, 100 }, { 16, 4 }, 189, 6100, "MEGA ZYGARDE" },   /* Zygarde-Mega, Zygardite, Aura Break */
    { 780, 0x32A, 1, 0, { 78, 85, 110, 160, 116, 36 }, { 0, 16 }, 202, 2405, "MEGA DRAMPA" },   /* Drampa-Mega, Drampanite, Berserk */
    { 870, 0x32B, 1, 0, { 65, 135, 135, 70, 65, 100 }, { 1, 1 }, 129, 990, "MEGA FALINKS" },   /* Falinks-Mega, Falinksite, Defiant */
};
/* the stones, from G9_FIRST_MEGA_ITEM: name, then the Pokemon it is for (National number) */
static const struct { const char* name; u16 national; } g9_mega_items[G9_MEGA_ITEMS] = {
    { "CLEFABLITE", 36 },   /* 0x312 */
    { "VICTREEBELITE", 71 },   /* 0x313 */
    { "STARMINITE", 121 },   /* 0x314 */
    { "DRAGONINITE", 149 },   /* 0x315 */
    { "MEGANIUMITE", 154 },   /* 0x316 */
    { "FERALIGITE", 160 },   /* 0x317 */
    { "SKARMORITE", 227 },   /* 0x318 */
    { "FROSLASSITE", 478 },   /* 0x319 */
    { "EMBOARITE", 500 },   /* 0x31A */
    { "EXCADRITE", 530 },   /* 0x31B */
    { "SCOLIPITE", 545 },   /* 0x31C */
    { "SCRAFTINITE", 560 },   /* 0x31D */
    { "EELEKTROSSITE", 604 },   /* 0x31E */
    { "CHANDELURITE", 609 },   /* 0x31F */
    { "CHESNAUGHTITE", 652 },   /* 0x320 */
    { "DELPHOXITE", 655 },   /* 0x321 */
    { "GRENINJITE", 658 },   /* 0x322 */
    { "PYROARITE", 668 },   /* 0x323 */
    { "FLOETTITE", 670 },   /* 0x324 */
    { "MALAMARITE", 687 },   /* 0x325 */
    { "BARBARACITE", 689 },   /* 0x326 */
    { "DRAGALGITE", 691 },   /* 0x327 */
    { "HAWLUCHANITE", 701 },   /* 0x328 */
    { "ZYGARDITE", 718 },   /* 0x329 */
    { "DRAMPANITE", 780 },   /* 0x32A */
    { "FALINKSITE", 870 },   /* 0x32B */
};
/* their item rows (G4Item), G9_MEGA_ROW on (host/gen6_items.h) */
#define G9_MEGA_ITEM_ROWS \
    { 0x312, G9_MEGA_ROW + 0, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Clefablite */ \
    { 0x313, G9_MEGA_ROW + 1, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Victreebelite */ \
    { 0x314, G9_MEGA_ROW + 2, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Starminite */ \
    { 0x315, G9_MEGA_ROW + 3, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Dragoninite */ \
    { 0x316, G9_MEGA_ROW + 4, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Meganiumite */ \
    { 0x317, G9_MEGA_ROW + 5, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Feraligite */ \
    { 0x318, G9_MEGA_ROW + 6, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Skarmorite */ \
    { 0x319, G9_MEGA_ROW + 7, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Froslassite */ \
    { 0x31A, G9_MEGA_ROW + 8, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Emboarite */ \
    { 0x31B, G9_MEGA_ROW + 9, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Excadrite */ \
    { 0x31C, G9_MEGA_ROW + 10, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Scolipite */ \
    { 0x31D, G9_MEGA_ROW + 11, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Scraftinite */ \
    { 0x31E, G9_MEGA_ROW + 12, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Eelektrossite */ \
    { 0x31F, G9_MEGA_ROW + 13, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Chandelurite */ \
    { 0x320, G9_MEGA_ROW + 14, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Chesnaughtite */ \
    { 0x321, G9_MEGA_ROW + 15, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Delphoxite */ \
    { 0x322, G9_MEGA_ROW + 16, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Greninjite */ \
    { 0x323, G9_MEGA_ROW + 17, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Pyroarite */ \
    { 0x324, G9_MEGA_ROW + 18, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Floettite */ \
    { 0x325, G9_MEGA_ROW + 19, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Malamarite */ \
    { 0x326, G9_MEGA_ROW + 20, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Barbaracite */ \
    { 0x327, G9_MEGA_ROW + 21, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Dragalgite */ \
    { 0x328, G9_MEGA_ROW + 22, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Hawluchanite */ \
    { 0x329, G9_MEGA_ROW + 23, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Zygardite */ \
    { 0x32A, G9_MEGA_ROW + 24, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Drampanite */ \
    { 0x32B, G9_MEGA_ROW + 25, G6_HOLD_MEGA_STONE, 0, 80, 0, 0, 255, 0, 1000 },   /* Falinksite */ \

/* the forms' names, as the battle says them (host/gen6_mega_text.h M9M_NAME) */
#define G9_MEGA_NAME_TEXTS \
    { M9M_NAME + 0, "MEGA CLEFABLE" }, \
    { M9M_NAME + 1, "MEGA VICTREEBEL" }, \
    { M9M_NAME + 2, "MEGA STARMIE" }, \
    { M9M_NAME + 3, "MEGA DRAGONITE" }, \
    { M9M_NAME + 4, "MEGA MEGANIUM" }, \
    { M9M_NAME + 5, "MEGA FERALIGATR" }, \
    { M9M_NAME + 6, "MEGA SKARMORY" }, \
    { M9M_NAME + 7, "MEGA FROSLASS" }, \
    { M9M_NAME + 8, "MEGA EMBOAR" }, \
    { M9M_NAME + 9, "MEGA EXCADRILL" }, \
    { M9M_NAME + 10, "MEGA SCOLIPEDE" }, \
    { M9M_NAME + 11, "MEGA SCRAFTY" }, \
    { M9M_NAME + 12, "MEGA EELEKTROSS" }, \
    { M9M_NAME + 13, "MEGA CHANDELURE" }, \
    { M9M_NAME + 14, "MEGA CHESNAUGHT" }, \
    { M9M_NAME + 15, "MEGA DELPHOX" }, \
    { M9M_NAME + 16, "MEGA GRENINJA" }, \
    { M9M_NAME + 17, "MEGA PYROAR" }, \
    { M9M_NAME + 18, "MEGA FLOETTE" }, \
    { M9M_NAME + 19, "MEGA MALAMAR" }, \
    { M9M_NAME + 20, "MEGA BARBARACLE" }, \
    { M9M_NAME + 21, "MEGA DRAGALGE" }, \
    { M9M_NAME + 22, "MEGA HAWLUCHA" }, \
    { M9M_NAME + 23, "MEGA ZYGARDE" }, \
    { M9M_NAME + 24, "MEGA DRAMPA" }, \
    { M9M_NAME + 25, "MEGA FALINKS" }, \

/* the stones' names and descriptions (their rows' item text keys, host/gen6_items.h G6_ITEM_NAME / G6_ITEM_DOC) */
#define G9_MEGA_ITEM_TEXTS \
    { G6_ITEM_NAME(G9_MEGA_ROW + 0), "CLEFABLITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 0), "One of the mysterious Mega Stones.{00}Held by Clefable, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 1), "VICTREEBELITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 1), "One of the mysterious Mega Stones.{00}Held by Victreebel, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 2), "STARMINITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 2), "One of the mysterious Mega Stones.{00}Held by Starmie, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 3), "DRAGONINITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 3), "One of the mysterious Mega Stones.{00}Held by Dragonite, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 4), "MEGANIUMITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 4), "One of the mysterious Mega Stones.{00}Held by Meganium, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 5), "FERALIGITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 5), "One of the mysterious Mega Stones.{00}Held by Feraligatr, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 6), "SKARMORITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 6), "One of the mysterious Mega Stones.{00}Held by Skarmory, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 7), "FROSLASSITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 7), "One of the mysterious Mega Stones.{00}Held by Froslass, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 8), "EMBOARITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 8), "One of the mysterious Mega Stones.{00}Held by Emboar, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 9), "EXCADRITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 9), "One of the mysterious Mega Stones.{00}Held by Excadrill, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 10), "SCOLIPITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 10), "One of the mysterious Mega Stones.{00}Held by Scolipede, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 11), "SCRAFTINITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 11), "One of the mysterious Mega Stones.{00}Held by Scrafty, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 12), "EELEKTROSSITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 12), "One of the mysterious Mega Stones.{00}Held by Eelektross, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 13), "CHANDELURITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 13), "One of the mysterious Mega Stones.{00}Held by Chandelure, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 14), "CHESNAUGHTITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 14), "One of the mysterious Mega Stones.{00}Held by Chesnaught, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 15), "DELPHOXITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 15), "One of the mysterious Mega Stones.{00}Held by Delphox, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 16), "GRENINJITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 16), "One of the mysterious Mega Stones.{00}Held by Greninja, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 17), "PYROARITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 17), "One of the mysterious Mega Stones.{00}Held by Pyroar, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 18), "FLOETTITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 18), "One of the mysterious Mega Stones.{00}Held by Floette, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 19), "MALAMARITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 19), "One of the mysterious Mega Stones.{00}Held by Malamar, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 20), "BARBARACITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 20), "One of the mysterious Mega Stones.{00}Held by Barbaracle, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 21), "DRAGALGITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 21), "One of the mysterious Mega Stones.{00}Held by Dragalge, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 22), "HAWLUCHANITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 22), "One of the mysterious Mega Stones.{00}Held by Hawlucha, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 23), "ZYGARDITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 23), "One of the mysterious Mega Stones.{00}Held by Zygarde, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 24), "DRAMPANITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 24), "One of the mysterious Mega Stones.{00}Held by Drampa, it lets it Mega{00}Evolve during battle." }, \
    { G6_ITEM_NAME(G9_MEGA_ROW + 25), "FALINKSITE" }, { G6_ITEM_DOC(G9_MEGA_ROW + 25), "One of the mysterious Mega Stones.{00}Held by Falinks, it lets it Mega{00}Evolve during battle." }, \

