/* Added battle stages: battlefields that are not on the disc, beside the game's own.
 *
 * XD_STAGES=<file> names a file of stages. Each stage is
 * a room archive as the game's own battlefields are (*_bf.fsys): the room's model archive (.rdat: scene_data with its
 * model sets, lights, camera and fog) and, as the disc's rooms have, the small module (.rel) whose _prolog publishes
 * the room's graphics info (which light casts the shadows, which models receive them).
 *
 *   - at the disc's opening each stage's archive is added to the disc's file table (stage_pack_K.fsys, handle
 *     0xE00 + K: after the disc's own, which end at 0xADD, before host/xd/pokespot.c's 0xEFE and the packs' 0xF00..),
 *     and host/xd/packs.c's extend_toc names it in GSfsys.toc;
 *   - once common.rel's tables are published, `floordata` and `fight_floor_data` are copied into bigger tables with
 *     one new row each per stage, after the game's own: the floor's row is a copy of the template battlefield's (the
 *     stage names a row of fight_floor_data) with a floor number of its own (0x7E00 + K) and the stage's archive as
 *     its file group in every language; the battlefield's row is the template's with that floor number (and the
 *     stage's terrain, if it names one). The game's own rows keep their numbers and bytes.
 *
 * So a battle on an added stage is asked for as on any other: by its row of fight_floor_data (the driver's "arena").
 * VS MODE's cards before and after the battle name an added stage by its name in the file (at the end of this file).
 * Nothing here runs without XD_STAGES.
 *
 * The file (big-endian): "XDSTAGE1", u32 count, then per stage a 0x60-byte header
 *   +0x00 char name[48]      the stage's name
 *   +0x30 u32 template_row   the row of fight_floor_data it is a copy of
 *   +0x34 u32 terrain        tikeiDataId, or 0xFFFFFFFF for the template's
 *   +0x38 u32 rdat_n         the model archive's bytes
 *   +0x3C u32 rel_n          the module's bytes (0: none)
 *   +0x40 u32 rdat_id        the model archive's entry id (type 1: low half 0x0200)
 *   +0x44 u32 rel_id         the module's entry id (type 14: low half 0x1C00)
 * followed by the model archive, then the module, each padded to 32 bytes. */
#include "colo.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_STAGES = 64, FIRST_HANDLE = 0xE00, FIRST_FLOOR = 0x7E00, HEADER = 0x60, RECORD = 0x70,
       FLOOR_ROW = 0x40, FIGHT_ROW = 0x18, RDAT_TYPE = 1, REL_TYPE = 14 };
#define FLOORDATA_PTR 0x804E8A34u           /* floordata: common.rel's table, 64-byte FloorData rows */
#define FLOORDATA_NUMBER 0x804E8A30u        /* floordata_number: a pointer to its count */
#define FIGHT_FLOOR_DATA_PTR 0x804E897Cu    /* fight_floor_data: 24-byte FightFloorData rows */
#define FIGHT_FLOOR_DATA_NUMBER 0x804E8978u

typedef struct {
    char name[49];
    u32 template_row, terrain, rdat_id, rel_id;
    int entry;      /* its archive's file on the disc, or -1 */
    u32 row;        /* its row of fight_floor_data, once made */
} Stage;
static Stage stages[MAX_STAGES];
static int nstages = -1;
static gptr floor_table, floor_count, fight_table, fight_count;   /* our copies, in guest memory */
static u32 floor_room, fight_room, base_fights;

static u32 be32(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static void put32(u8* p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }
static u32 align32(u32 n) { return (n + 31) & ~31u; }

/* A room's archive as the disc's: header, the list of its records at 0x60, its name at 0x70, 0x70-byte records
 * from 0x90, the entries (stored as they are) from 0x180 on, and the trailer */
static u8* archive(int k, const u8* rdat, u32 rdat_n, u32 rdat_id, const u8* rel, u32 rel_n, u32 rel_id, u32* out_n)
{
    u32 count = rel_n ? 2 : 1, data = 0x180;
    u32 rel_at = data, rdat_at = rel_n ? align32(rel_at + rel_n) : data, n = align32(rdat_at + rdat_n) + 0x20;
    u8* f = calloc(1, n);
    if (!f) return NULL;
    memcpy(f, "FSYS", 4); put32(f + 4, 0x201); put32(f + 8, (u32)(FIRST_HANDLE + k)); put32(f + 0xC, count);
    put32(f + 0x10, 0x80000000u); put32(f + 0x14, 3); put32(f + 0x18, 0x40); put32(f + 0x1C, data); put32(f + 0x20, n);
    put32(f + 0x40, 0x60); put32(f + 0x44, 0x70); put32(f + 0x48, data);
    snprintf((char*)f + 0x70, 0x20, "stage_pack_%d", k);
    u32 r = 0x90, i = 0;
    if (rel_n) {
        put32(f + 0x60 + i * 4, r);
        put32(f + r, rel_id); put32(f + r + 4, rel_at); put32(f + r + 8, rel_n); put32(f + r + 0x14, rel_n);
        put32(f + r + 0x20, REL_TYPE); put32(f + r + 0x24, 0x70);
        memcpy(f + rel_at, rel, rel_n);
        r += RECORD; i++;
    }
    put32(f + 0x60 + i * 4, r);
    put32(f + r, rdat_id); put32(f + r + 4, rdat_at); put32(f + r + 8, rdat_n); put32(f + r + 0x14, rdat_n);
    put32(f + r + 0x20, RDAT_TYPE); put32(f + r + 0x24, 0x70);
    memcpy(f + rdat_at, rdat, rdat_n);
    memcpy(f + n - 4, "FSYS", 4);
    *out_n = n;
    return f;
}

static void load(void)
{
    nstages = 0;
    const char* path = getenv("XD_STAGES");
    if (!path || !*path) return;
    FILE* fp = fopen(path, "rb");
    if (!fp) { colo_log("stages: %s can't be opened\n", path); return; }
    u8 head[12];
    if (fread(head, 1, 12, fp) != 12 || memcmp(head, "XDSTAGE1", 8)) { colo_log("stages: %s isn't a file of stages\n", path); fclose(fp); return; }
    u32 count = be32(head + 8);
    for (u32 k = 0; k < count && nstages < MAX_STAGES; k++) {
        u8 h[HEADER];
        if (fread(h, 1, HEADER, fp) != HEADER) { colo_log("stages: %s ends inside stage %u\n", path, k); break; }
        Stage* s = &stages[nstages];
        memset(s, 0, sizeof *s);
        memcpy(s->name, h, 48);
        s->template_row = be32(h + 0x30); s->terrain = be32(h + 0x34);
        u32 rdat_n = be32(h + 0x38), rel_n = be32(h + 0x3C);
        s->rdat_id = be32(h + 0x40); s->rel_id = be32(h + 0x44);
        s->entry = -1; s->row = 0;
        if (!rdat_n || rdat_n > 0x10000000u || rel_n > 0x100000u) { colo_log("stages: %s: stage %u's sizes are wrong\n", path, k); break; }
        u8* rdat = malloc(align32(rdat_n));
        u8* rel = rel_n ? malloc(align32(rel_n)) : NULL;
        int ok = rdat && (!rel_n || rel) && fread(rdat, 1, align32(rdat_n), fp) == align32(rdat_n) &&
                 (!rel_n || fread(rel, 1, align32(rel_n), fp) == align32(rel_n));
        if (ok) {
            u32 n = 0;
            u8* f = archive(nstages, rdat, rdat_n, s->rdat_id, rel, rel_n, s->rel_id, &n);   /* (kept: the disc reads from it) */
            char name[40];
            snprintf(name, sizeof name, "stage_pack_%d.fsys", nstages);
            if (f) s->entry = colo_disc_add_file(name, f, n);
            if (s->entry < 0) { free(f); ok = 0; }
            else colo_log("stages: %s: \"%s\" (%u KiB, a copy of battlefield %u) is %s\n", path, s->name, n >> 10, s->template_row, name);
        }
        free(rdat); free(rel);
        if (!ok) { colo_log("stages: %s: stage %u can't be added\n", path, k); break; }
        nstages++;
    }
    fclose(fp);
}

/* At the disc's opening (host/xd/packs.c's colo_pokemon_packs_init) */
void colo_stages_init(void) { if (nstages < 0) load(); }

/* Stage k's handle for GSfsys.toc (host/xd/packs.c's extend_toc), or 0 after the last */
u32 colo_stages_handle(u32 k) { return nstages > 0 && k < (u32)nstages ? FIRST_HANDLE + k : 0; }

/* The stage a row of fight_floor_data is, by its name, or NULL for the game's own */
const char* colo_stages_name(u32 row)
{
    for (int k = 0; k < nstages; k++) if (stages[k].row && stages[k].row == row) return stages[k].name;
    return NULL;
}

static gptr floor_row_of(gptr table, u32 count, u32 floor)
{
    for (u32 i = 0; i < count; i++) if (rd16(table + i * FLOOR_ROW + 2) == floor) return table + i * FLOOR_ROW;
    return 0;
}

/* The tables with our rows: called before a battle is asked for and before the tables are listed (host/xd/harness.inc).
 * common.rel's _prolog publishes the disc's tables again whenever it is linked, so this looks at the pointers each time. */
void colo_stages_sync(void)
{
    if (nstages <= 0) return;
    gptr floors = rd32(FLOORDATA_PTR), fights = rd32(FIGHT_FLOOR_DATA_PTR);
    gptr nfloors_p = rd32(FLOORDATA_NUMBER), nfights_p = rd32(FIGHT_FLOOR_DATA_NUMBER);
    if (!floors || !fights || !nfloors_p || !nfights_p) return;
    if (floors == floor_table && fights == fight_table) return;
    if (floors == floor_table || fights == fight_table) { colo_log("stages: the tables changed in part: left as they are\n"); return; }
    u32 nfloors = rd32(nfloors_p), nfights = rd32(nfights_p);
    u32 want_floors = (nfloors + (u32)nstages) * FLOOR_ROW, want_fights = (nfights + (u32)nstages) * FIGHT_ROW;
    if (!floor_table || want_floors > floor_room) { floor_table = colo_low_alloc(want_floors); floor_room = want_floors; }
    if (!fight_table || want_fights > fight_room) { fight_table = colo_low_alloc(want_fights); fight_room = want_fights; }
    if (!floor_count) { floor_count = colo_low_alloc(4); fight_count = colo_low_alloc(4); }
    memcpy(G(floor_table), G(floors), nfloors * FLOOR_ROW);
    memcpy(G(fight_table), G(fights), nfights * FIGHT_ROW);
    u32 made = 0;
    base_fights = nfights;
    if (getenv("XD_STAGES_DEBUG"))   /* which archive each of the game's battlefields is */
        for (u32 i = 0; i < nfights; i++) {
            gptr fl = floor_row_of(floors, nfloors, rd16(fights + i * FIGHT_ROW + 2));
            colo_log("stages: battlefield %u: terrain %u floor %u archive %#x intro %#x sides %u %u\n", i, rd8(fights + i * FIGHT_ROW),
                     rd16(fights + i * FIGHT_ROW + 2), fl ? rd32(fl + 0x2C) : 0, rd32(fights + i * FIGHT_ROW + 8),
                     rd16(fights + i * FIGHT_ROW + 0x14), rd16(fights + i * FIGHT_ROW + 0x16));
        }
    for (int k = 0; k < nstages; k++) {
        Stage* s = &stages[k];
        s->row = 0;
        if (s->template_row >= nfights) { colo_log("stages: \"%s\": no battlefield %u to copy\n", s->name, s->template_row); continue; }
        gptr tf = fights + s->template_row * FIGHT_ROW;
        gptr tfloor = floor_row_of(floors, nfloors, rd16(tf + 2));
        u32 floor = FIRST_FLOOR + (u32)k;
        if (!tfloor || floor_row_of(floors, nfloors, floor)) { colo_log("stages: \"%s\": battlefield %u's floor can't be copied\n", s->name, s->template_row); continue; }
        gptr nf = floor_table + (nfloors + made) * FLOOR_ROW, nb = fight_table + (nfights + made) * FIGHT_ROW;
        memcpy(G(nf), G(tfloor), FLOOR_ROW);
        wr16(nf + 2, (u16)floor);
        wr32(nf + 4, s->rdat_id);
        for (int g = 0; g < 5; g++) wr32(nf + 0x2C + (u32)g * 4, FIRST_HANDLE + (u32)k);
        memcpy(G(nb), G(tf), FIGHT_ROW);
        wr16(nb + 2, (u16)floor);
        if (s->terrain != 0xFFFFFFFFu) wr8(nb, (u8)s->terrain);
        s->row = nfights + made;
        if (getenv("XD_STAGES_DEBUG")) {
            colo_log("stages: template floor row:");
            for (u32 o = 0; o < FLOOR_ROW; o += 4) colo_log(" %08x", rd32(tfloor + o));
            colo_log("\nstages: template battlefield row:");
            for (u32 o = 0; o < FIGHT_ROW; o += 4) colo_log(" %08x", rd32(tf + o));
            colo_log("\n");
        }
        colo_log("stages: \"%s\" is battlefield %u (floor %#x, archive %#x)\n", s->name, s->row, floor, FIRST_HANDLE + (u32)k);
        made++;
    }
    wr32(floor_count, nfloors + made); wr32(fight_count, nfights + made);
    wr32(FLOORDATA_PTR, floor_table); wr32(FLOORDATA_NUMBER, floor_count);
    wr32(FIGHT_FLOOR_DATA_PTR, fight_table); wr32(FIGHT_FLOOR_DATA_NUMBER, fight_count);
}

/* ---- an added stage's name on VS MODE's cards ----
 *
 * The card before a battle and the card with its result name the stage with pictures of the six VS MODE stages' names:
 * the tool menus' items 0x4B8 to 0x4C3 (one or two words each), of which menuCB_BattleBeforeAfter6_Disp shows the ones
 * for _CB.selection. The battle driver asks for any other battlefield as stage 0, so the card said PYRITE COLOSSEUM for it.
 *
 * For an added stage the pictures are left out and the stage's name is drawn in their place as the card's own text is:
 * the first picture's sprite is drawn by the game's own winSpriteDraw as a sprite with a message and no picture (the
 * trainer's name message of this card, 0x4276 or as fn_8007E634 gives it for the disc's country, whose text is value
 * 0x37: toobattle_drawHeroName2), so it takes the sprite's and the window's alpha and moves as the picture does. The
 * game's 2D layers have a scale (sprite.cpp's _spriteWork, 1.0 everywhere in the game): it is set for that one draw,
 * so the name is the size of a heading, and put back. The six stages of VS MODE (no name here) are
 * drawn as ever, and so is everything with XD_STAGES_CARD_NAMES=0. */
enum { CARD_FIRST = 0x4B8, CARD_LAST = 0x4C3, CARD_PICTURE = 0x378, CARD_MESSAGE = 0x4276, CARD_VALUE = 0x37,
       WINDOW_MENU = 0x4, WINDOW_OFFSET = 0x8C, ITEM_PICTURE = 0x4, ITEM_X = 0x6, ITEM_Y = 0x8,
       SPRITE_FLAGS = 0x5, SPRITE_ID = 0x6, SPRITE_MESSAGE = 0x4C, SPRITE_X = 0x50, SPRITE_Y = 0x52, SPRITE_W = 0x54, SPRITE_H = 0x56,
       SPRITE_COLOUR = 0x64, SPRITE_DRAWS = 0x01 | 0x02 | 0x10 };     /* tagSPRITE_WORK.flags: a picture, a shape, a Flash movie */
/* Where and how big, measured on 1920 x 1440 frames against the pictures (PYRITE COLOSSEUM, of 640 x 480: capitals from
 * line 48 to line 82, so 34 tall with their middle at 65; the name's middle at 320 across; filled with grey 231, or
 * 252 where SMS_TEXTURE_PACKS replaces them with the upscaled ones). The
 * card's text has capitals from line 1 to line 17 of its message. A sprite's place is in whole numbers of the text's
 * own size (the window sets the layer's offset at each draw, so that cannot carry a fraction), so the scale is the one
 * that puts line 17 of a message at 22 on 82: 82 / 39 = 2.10 (capitals 33.6 tall). A name longer than 560 of the 640
 * across at that size is drawn smaller, about the same middle. */
#define CARD_SCALE (82.0f / 39.0f)
#define CARD_MOST 560.0f
#define CARD_X 320.0f
#define CARD_Y 65.0f
#define CARD_CAPITALS 9.0f                  /* from the message's top to the middle of its capitals, at the text's own size */
#define CARD_GREY 231u                      /* the pictures' fill as the disc has them */
#define CARD_GREY_PACKS 252u                /* and as the upscaled texture pack draws them (measured) */
#define SPRITE_WORK 0x803D5190u             /* sprite.cpp's _spriteWork[3]: {offset x, y, scale x, y} for the menu layer, layer 7, the rest */

static char card_name[49];                  /* the stage of the battle that is set up, in capitals; "" for one of the game's own */
static gptr card_text;                      /* it as the game's text */

/* The game's own battlefields outside VS MODE, most of them rooms of the story, came here as stage 0 just the same, and the card called
 * every one of them PYRITE COLOSSEUM. Their names (\xE9 is the game's own accented e);
 * the six stages of VS MODE keep their pictures. */
static const struct { u8 row; const char* name; } story_rooms[] = {
    { 5, "Outskirt Stand" }, { 7, "Phenac City" }, { 8, "Phenac Mayor's House" }, { 9, "Phenac Gym" }, { 10, "Pyrite Town Entrance" },
    { 11, "Pyrite Building" }, { 12, "Pyrite Cave" }, { 14, "Agate Village - Area 1" }, { 15, "Agate Shrine Cave" }, { 16, "Agate Village - Area 2" },
    { 17, "Cipher Lab Entrance" }, { 18, "Cipher Lab" }, { 19, "Mt. Battle Outside" }, { 20, "Mt. Battle Inside" }, { 21, "Mt. Battle Grass" },
    { 22, "Mt. Battle - Area 1" }, { 23, "Mt. Battle - Area 2" }, { 24, "Realgam Tower Dome" }, { 25, "Realgam Tower Lobby" },
    { 26, "Realgam Tower Casino" }, { 27, "Realgam Tower Lounge" }, { 34, "Snagem Hideout" }, { 35, "Phenac Stadium" }, { 39, "Orre Colosseum" },
    { 42, "S.S. Libra Deck" }, { 43, "Cipher Key Lair Interior" }, { 44, "Cipher Key Lair Rooftop" }, { 45, "Cipher Key Lair Outside" },
    { 46, "Citadark Isle Fort 2F" }, { 47, "Citadark Isle Magma Room" }, { 48, "Citadark Isle Fort Interior" }, { 49, "Citadark Isle Dome Front" },
    { 50, "Citadark Isle Pier" }, { 53, "Pok\xE9" "mon HQ Lab" }, { 54, "Gateon Port" }, { 55, "Gateon Lighthouse Rooftop" }, { 56, "Kaminko's House" },
    { 63, "Cipher Key Lair Factory Roof" },
};
static const char* card_name_of(u32 row)
{
    for (size_t i = 0; i < sizeof story_rooms / sizeof story_rooms[0]; i++) if (story_rooms[i].row == row) return story_rooms[i].name;
    return colo_stages_name(row);
}

/* The battle that is set up is on this row of fight_floor_data (host/xd/harness.inc's h_set_up, where VS MODE's stage is set) */
void colo_stages_card_row(u32 row)
{
    static int on = -1;                         /* XD_STAGES_CARD_NAMES=0: the cards as they were (PYRITE COLOSSEUM for an added stage) */
    if (on < 0) { const char* e = getenv("XD_STAGES_CARD_NAMES"); on = !(e && e[0] == '0'); }
    const char* name = on ? card_name_of(row) : NULL;
    size_t n = 0;
    for (; name && name[n] && n < sizeof card_name - 1; n++)
        card_name[n] = name[n] >= 'a' && name[n] <= 'z' ? (char)(name[n] - 'a' + 'A') : (name[n] > ' ' && name[n] < 0x7F) || (u8)name[n] == 0xE9 ? name[n] : ' ';
    card_name[n] = 0;
    if (!n) return;
    if (!card_text) card_text = colo_low_alloc(2 * sizeof card_name);
    if (!card_text) { card_name[0] = 0; return; }
    for (size_t i = 0; i <= n; i++) wr16(card_text + (u32)i * 2, (u8)card_name[i]);
}

/* host/xd/menulayer.c's winSpriteDraw: 1 if this sprite is one of the card's name pictures and has been dealt with */
int colo_stages_card(gptr window, gptr sprite)
{
    extern gptr menuItemBiosGetPtr(s32 menu, u32 index);
    extern u32 GSmsgGetRect(u32 key);
    extern void msgctrlSetValue(u32 id, u32 value);
    extern s32 winSpriteGetLayerID(gptr window, gptr sprite);
    extern s32 floorGetMenuLayerID(void);
    extern void spriteSetEnv(s32 layer);
    extern void colo_widescreen_sprite_draw(gptr window, gptr sprite);
    extern s32 fn_8007E634(s32 message);        /* menuCB_Sub1.cpp: a card message as this country's disc has it */
    if (!card_name[0] || !window || !sprite) return 0;
    const u32 id = rd16(sprite + SPRITE_ID);
    if (id < CARD_FIRST || id > CARD_LAST) return 0;
    const gptr item = menuItemBiosGetPtr((s32)rd32(window + WINDOW_MENU), CARD_FIRST);
    if (!item || rd16(item + ITEM_PICTURE) != CARD_PICTURE) return 0;   /* (another menu's items of these numbers) */
    if (id != CARD_FIRST) return 1;                                      /* the other words: not drawn */

    static u32 card_message;
    if (!card_message) card_message = (u32)fn_8007E634(CARD_MESSAGE);
    msgctrlSetValue(CARD_VALUE, card_text);
    const u32 rect = GSmsgGetRect(card_message);
    const float tw = (float)(s16)(rect >> 16);
    const float s = tw * CARD_SCALE > CARD_MOST ? CARD_MOST / tw : CARD_SCALE;
    const s32 layer = winSpriteGetLayerID(window, sprite);
    const gptr work = SPRITE_WORK + (layer == floorGetMenuLayerID() ? 0u : layer == 7 ? 16u : 32u);
    const float sx = rdf32(work + 8), sy = rdf32(work + 12);
    const s16 ox = (s16)rd16(window + WINDOW_OFFSET), oy = (s16)rd16(window + WINDOW_OFFSET + 2);
    const u8 flags = rd8(sprite + SPRITE_FLAGS);
    const u32 message = rd32(sprite + SPRITE_MESSAGE), colour = rd32(sprite + SPRITE_COLOUR);
    const s16 x = (s16)rd16(sprite + SPRITE_X), y = (s16)rd16(sprite + SPRITE_Y), w = (s16)rd16(sprite + SPRITE_W), h = (s16)rd16(sprite + SPRITE_H);
    /* the name's middle on the screen: the pictures', moved as the sprite is from its item's place */
    const float cx = CARD_X + (float)(x - (s16)rd16(item + ITEM_X)) + (float)ox, cy = CARD_Y + (float)(y - (s16)rd16(item + ITEM_Y)) + (float)oy;
    {
        static char said[sizeof card_name];
        if (strcmp(said, card_name)) {
            memcpy(said, card_name, sizeof said);
            colo_log("stages: the card names \"%s\" (message %#x): %d x %d at scale %.3f (window %#x, layer %d, sprite at %d,%d, window at %d,%d)\n", card_name, card_message,
                     (int)tw, (int)(s16)rect, (double)s, rd32(window + WINDOW_MENU), (int)layer, x, y, ox, oy);
        }
    }
    wr16(sprite + SPRITE_X, (u16)(s16)lroundf(cx / s - tw / 2 - (float)ox));
    wr16(sprite + SPRITE_Y, (u16)(s16)lroundf(cy / s - CARD_CAPITALS - (float)oy));
    wr16(sprite + SPRITE_W, 0); wr16(sprite + SPRITE_H, 0);
    wr8(sprite + SPRITE_FLAGS, flags & (u8)~SPRITE_DRAWS);
    wr32(sprite + SPRITE_MESSAGE, card_message);
    static u32 grey;                            /* with texture packs on the pictures are the packs', which are whiter */
    if (!grey) { const char* e = getenv("SMS_TEXTURE_PACKS"); grey = e && e[0] && strcmp(e, "0") ? CARD_GREY_PACKS : CARD_GREY; }
    wr32(sprite + SPRITE_COLOUR, (colour >> 24) * grey / 255 << 24 | (colour >> 16 & 0xFF) * grey / 255 << 16 |
                                 (colour >> 8 & 0xFF) * grey / 255 << 8 | (colour & 0xFF));   /* (the pictures' grey; its alpha as it is) */
    wrf32(work + 8, sx * s); wrf32(work + 12, sy * s);
    colo_widescreen_sprite_draw(window, sprite);
    wrf32(work + 8, sx); wrf32(work + 12, sy);
    wr16(sprite + SPRITE_X, (u16)x); wr16(sprite + SPRITE_Y, (u16)y); wr16(sprite + SPRITE_W, (u16)w); wr16(sprite + SPRITE_H, (u16)h);
    wr8(sprite + SPRITE_FLAGS, flags);
    wr32(sprite + SPRITE_MESSAGE, message); wr32(sprite + SPRITE_COLOUR, colour);
    spriteSetEnv(layer);
    return 1;
}
