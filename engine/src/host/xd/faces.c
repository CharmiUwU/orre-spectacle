/* XD: the hero's own face on VS MODE's screens before and after a battle (menuCB_BattleStart: the VS screen and the
 * results), when the players battle as heroes (host/xd/online.c's look lines, the battle driver's trainers).
 *
 * The game asks toolentryGetTrainerBicFaceResID for each player's picture by the trainer's data: one of chara_big.fsys
 * (group 0x5C3, 200x150), for the first player, at the top right, the one that looks to the left, for the second, at
 * the bottom left, the one that looks to the right. An online battle's players, or an exhibition's, both have the story hero's
 * data, so both showed Michael, whoever they battled as. The answer here is the hero's own:
 *   Brendan, May, Red and Leaf: the disc's pictures of them.
 *   Wes: XD's disc has none (Colosseum's is a bust half the size in a coloured glow, unlike XD's), so his are the
 *     port's: drawn from his battle model with the camera, light, shadow and fade of Michael's picture, in the file
 *     COLO_RESULT_FACES names. Each is a texture as the disc has them, registered under an id of the port's (group 0:
 *     the game takes a picture that is there before it reads the disc, and after the battle lets go of the disc's group
 *     only), with a sharp picture shown in its place (GXPC_SetTextureOverride).
 *   Michael: the game's own answer.
 *   A trainer from a battle file of its own (COLO_TRAINER_LIST, host/xd/harness.inc): faces.bin beside that file, in
 *     the same form, its two pictures as hero 6 (builders/masters-faces draws them from the model).
 * COLO_RESULT_FACES=0: all as the game has it. Without a file, or with one that can't be read, Wes's is as the game has it.
 *
 * The file, big-endian: "WFAC", 1, how many pictures; then for each, 32 bytes: the hero, 1 for the one that looks to
 * the left, the texture's place and size in the file (its 0x80-byte header first), the sharp picture's width, height
 * and place (RGBA, the top row first), 0. */
#include "../colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern gptr colo_xd_texture_alloc(u32 size);
extern gptr GStextureLoad(gptr data);
extern gptr GSresGetResourceAllGroup(u32 id);
extern void GSresRegisterResource(gptr mem, u32 group, u32 id, gptr free_fn);
extern void GXPC_SetTextureOverride(const void* data, size_t bytes, const unsigned char* rgba, int w, int h);
extern int colo_online_face(s32 player);
extern const char* colo_online_face_file(s32 player);
extern u32 __real_toolentryGetTrainerBicFaceResID(s32 player, s32 left);

enum { HEROES = 6, GUEST = 6, FILE_HEAD = 12, FILE_ENTRY = 32, TEX_HEAD = 0x80, TEX_MOST = 0x20000, SHARP_MOST = 2048, TEXELS = 200 * 152 };   /* (whole blocks of 8 x 4) */
#define FACE_ID 0x7C101200u   /* the port's resource ids for these: + (hero * 2 + looks to the left) << 16 */

/* chara_big.fsys's: the one that looks to the right, the one that looks to the left */
static const u32 DISC[HEROES][2] = {
    { 0, 0 },                       /* Wes */
    { 0x21B41200u, 0x21CD1200u },   /* Brendan */
    { 0x21B31200u, 0x21CC1200u },   /* May */
    { 0x21B21200u, 0x21CB1200u },   /* Red */
    { 0x21B11200u, 0x21CA1200u },   /* Leaf */
    { 0, 0 },                       /* Michael */
};

static u32 be32(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }

static int read_at(FILE* f, u32 at, void* to, u32 bytes)
{
    return !fseek(f, (long)at, SEEK_SET) && fread(to, 1, bytes, f) == bytes;
}

/* the texture of a picture in the file, loaded into `mem` (made when that is 0); 0 when the file hasn't one */
static gptr make(FILE* f, int hero, int left, gptr* mem)
{
    u8 head[FILE_HEAD], e[FILE_ENTRY];
    if (!read_at(f, 0, head, sizeof head) || memcmp(head, "WFAC", 4) || be32(head + 4) != 1) return 0;
    u32 i = 0;
    const u32 count = be32(head + 8);
    for (; i < count; i++) {
        if (!read_at(f, FILE_HEAD + i * FILE_ENTRY, e, sizeof e)) return 0;
        if (be32(e) == (u32)hero && be32(e + 4) == (u32)left) break;
    }
    if (i == count) return 0;
    const u32 at = be32(e + 8), bytes = be32(e + 12), w = be32(e + 16), h = be32(e + 20), sharp_at = be32(e + 24);
    if (bytes < TEX_HEAD + TEXELS + 0x200 || bytes > TEX_MOST || w > SHARP_MOST || h > SHARP_MOST) return 0;
    if (!*mem) *mem = colo_xd_texture_alloc(TEX_HEAD + TEXELS + 0x200 > bytes ? TEX_HEAD + TEXELS + 0x200 : bytes);
    gptr t = *mem;
    if (!t || !read_at(f, at, G(t), bytes)) return 0;
    const u32 texels = (u32)rd16(t) * rd16(t + 2);   /* 8 bits each, from 0x80 on, then their colours */
    /* (as the disc's are, 200 x 150 and one level: any other would have the game read or write outside it) */
    if (rd32(t) != (200u << 16 | 150u) || rd16(t + 4) != 0x0801 || rd32(t + 8) != 1 || rd32(t + 0x28) != TEX_HEAD ||
        rd32(t + 0x48) < TEX_HEAD + TEXELS || rd32(t + 0x48) > bytes - 0x200) return 0;
    gptr tex = GStextureLoad(t);
    u8* sharp = tex && w && h ? malloc((size_t)w * h * 4) : NULL;
    const int fine = sharp && read_at(f, sharp_at, sharp, w * h * 4);
    if (fine) GXPC_SetTextureOverride(G(t + TEX_HEAD), texels, sharp, (int)w, (int)h);
    free(sharp);
    if (tex) colo_log("faces: hero %d's own picture made, looking to the %s: %ux%u%s\n", hero, left ? "left" : "right",
                      fine ? w : (u32)rd16(t), fine ? h : (u32)rd16(t + 2), fine ? "" : " (no sharp one)");
    return tex;
}

/* the id of a hero's picture in the file, registered (again, if the game has dropped it); 0 when there is none */
static u32 own_face(const char* path, int hero, int left)
{
    static gptr made[HEROES][2];
    static u8 tried[HEROES][2];
    const u32 id = FACE_ID + ((u32)(hero * 2 + left) << 16);
    if (!tried[hero][left]) {
        tried[hero][left] = 1;
        FILE* f = fopen(path, "rb");
        gptr mem = 0;
        if (f) { made[hero][left] = make(f, hero, left, &mem); fclose(f); }
        if (!made[hero][left]) colo_log("faces: no picture of hero %d in %s: as the game has it\n", hero, path);
    }
    if (!made[hero][left]) return 0;
    if (GSresGetResourceAllGroup(id) != made[hero][left]) GSresRegisterResource(made[hero][left], 0, id, 0);
    return id;
}

/* the id of the picture of a player's trainer who has a battle file of their own; 0 when there is none beside it */
static u32 guest_face(const char* battle, s32 player, int left)
{
    static struct { char file[1024]; gptr mem, made; } g[2][2];
    const char* slash = strrchr(battle, '/');
    char path[1024];
    const int n = slash ? snprintf(path, sizeof path, "%.*s/faces.bin", (int)(slash - battle), battle) : 0;
    if (n <= 0 || n >= (int)sizeof path) return 0;
    const u32 id = FACE_ID + ((u32)((GUEST + player) * 2 + left) << 16);
    if (strcmp(g[player][left].file, path)) {      /* another trainer than last time (or the first): into the same place */
        snprintf(g[player][left].file, sizeof g[player][left].file, "%s", path);
        FILE* f = fopen(path, "rb");
        g[player][left].made = f ? make(f, GUEST, left, &g[player][left].mem) : 0;
        if (f) fclose(f);
        if (!g[player][left].made) colo_log("faces: no pictures in %s: the hero's in its place\n", path);
    }
    const gptr made = g[player][left].made;
    if (!made) return 0;
    if (GSresGetResourceAllGroup(id) != made) GSresRegisterResource(made, 0, id, 0);
    return id;
}

/* a player's picture (`left`: the one that looks to the left, the first player's) */
u32 __wrap_toolentryGetTrainerBicFaceResID(s32 player, s32 left)
{
    const char* file = getenv("COLO_RESULT_FACES");
    const int hero = file && !strcmp(file, "0") ? -1 : colo_online_face(player);
    const char* own = file && !strcmp(file, "0") ? NULL : colo_online_face_file(player);
    u32 id = own ? guest_face(own, player, left != 0) : 0;
    if (!id && hero >= 0 && hero < HEROES) {
        id = DISC[hero][left != 0];
        if (!id && hero == 0 && file && *file) id = own_face(file, hero, left != 0);
    }
    return id ? id : __real_toolentryGetTrainerBicFaceResID(player, left);
}
