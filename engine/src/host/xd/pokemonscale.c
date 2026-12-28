/* A battle Pokemon's drawn size by one scale table: a factor for each look, so the models the packs
 * brought in from other games and XD's own stand to one size rule (Rayquaza, 7 m long, at 1.82 the size XD gave it).
 *
 * The table (COLO_POKEMON_SCALE=path; unset, nothing here changes anything): text, one look a line,
 *     species form factor [doubles_factor [sendout_width [body_height half_depth]]]
 * COLO_BATTLE_POLISH=1 enables the optional columns and a short render-only response to damage motions.
 * A line "giant species form height": that look's own drawn height at rest, in its model's units, for the size it is drawn
 * at as a Dynamax giant, where its skeleton does not tell it (measured_giant_height). A table with any such line has them all.
 * A line "body species form ...": that look's idle body, for its giant (the numbers: BODY_* below, all in its model's units but the
 * gap): how many times larger it is drawn, its box from its feet, the gap under it as a giant, Sword's cloud over its head.
 * Form 112 there is the Gigantamax look. Read by host/gen8_dynamax.inc.
 * species in Colosseum's numbers (the packs' own), form as the packs' FORM looks have it (the 3DS form number,
 * 32768 for a female look), 0 for the species' own look; '#' starts a comment. A look that is not in the table is
 * drawn as it was.
 *
 * Which look a battle model is: the model id it was loaded by (Sequence_LoadPokemon's). A form's look is FORM_ALIAS +
 * its index (host/xd/packs.c colo_pack_form_model), asked of host/packlooks.c colo_pack_looks_form; a species' own
 * look is its species row's model id (0x2C), XD's own species and the packs' alike.
 *
 * What the factor changes, for a battle Pokemon's model only (the menus' models are not registered):
 *   - its joint's scale (modelUpdateTransform: the model's scale x colo_model_size x the factor), so the model is
 *     drawn that much bigger about its feet: a Pokemon on the floor stays on it, one that floats floats that much
 *     higher, as the bigger Pokemon would;
 *   - ModelSequence::GetModelScale: the size its moves' cameras and effects are scaled by (the size class's scale
 *     times the factor), so a move is filmed and drawn about the bigger Pokemon as about one of that size;
 *   - the battle's idle camera (_wazaSequenceCameraCalculateParams): its box and distances (with their limits);
 *   - GSboundGetMinMax with the model's scale (what is in view, the middle of a model for a move's camera).
 * The hooks: patches/series-xd/900-xd-pokemon-scale.patch.
 *
 * COLO_POKEMON_SCALE_MEASURE=1 (tests): each registered battle model's drawn size is measured on the game's own
 * vertices (the meshes as the last frame drew them: hidden meshes and joints scaled to nothing left out, envelopes
 * weighted) and logged about every two seconds: "pokemon scale: measure pkx P f F scale S top T bottom B x X z Z",
 * in the model's own frame (its feet's place and facing), medians of the last 30 samples.
 * COLO_POKEMON_SCALE_TEST_SEED=N (tests): HSD_Rand's seed set to N as a battle's first Pokemon model is made, so two
 * runs started at different moments (before/after pictures) pick the same random cameras and effects. */
#include "colo.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { MAX_ROWS = 4096, MAX_MODELS = 32, FORM_ALIAS = 0x4000, MODEL_ALIAS = 0x8000, X_SPECIES = 0x124, SP_PKX = 0x2C,
       SAMPLES = 30, SAMPLE_STEP = 4 };
#define SPECIES_TABLE 0x804EA638u   /* pokemon_data */
#define SPECIES_COUNT 0x804EA634u   /* pokemon_data_number */
extern u32 colo_xd_species(u32 species);

typedef struct { u16 species, form; f32 factor, doubles_factor, sendout_width, height, depth; } Row;
static Row* rows;
static struct { u16 species, form; f32 body; } *giants;
/* (the columns after species and form; host/gen8_dynamax.inc has the same list) */
enum { BODY_K, BODY_BOTTOM, BODY_TOP, BODY_FRONT, BODY_BACK, BODY_LEFT, BODY_RIGHT, BODY_LOWEST, BODY_JOINT, BODY_HOVER, BODY_CM,
       BODY_CLOUD_JOINT, BODY_CLOUD_X, BODY_CLOUD_Y, BODY_CLOUD_Z, BODY_CLOUD_R, BODY_N };
static struct { u16 species, form; f32 v[BODY_N]; } *bodies;
static int nrows, ngiants, nbodies, loaded, measuring;
static int polish, polish_log;
static gptr showing;
static f32 width = 1.0f, height, depth;
static u32 lens_samples;
static struct {
    u32 released_at;
    int captured, holding;
    f32 view[7];
} sendout;
extern s32 fightFloorGetStatus(gptr floor, u32 a, u32 field, u32 index);
extern u32 colo_retrace_count(void);
extern int colo_giant_bodies(void);          /* host/gen8_dmxcam.inc: 1 when battles can have giants */

typedef struct {
    gptr model;
    u32 pkx;
    f32 factor;
    f32 sendout_width, height, depth, giant_height;
    f32 yaw;                 /* how far to its left of its heading it faces (radians) */
    s16 body;                /* its `body` row + 1, 0 none */
    s16 face, eyes, faint;   /* its row of face_sides + 1, of eye_sides and of faint_sides, 0 none */
    s16 horn;                /* its row of horn_rows + 1, -1 none, 0 nobody has asked yet */
    s16 attack, turn, rest;  /* its rows of attack_rows, attack_turns and attack_rests + 1, in the same way (modelattacks.inc) */
    f32 turned; u32 turned_at;   /* by how many degrees its body makes up for its motion, and when that was */
    u32 impact_frame;
    f32 recoil;
    u32 tick, n;
    f32 s[4][SAMPLES];   /* top, bottom, x, z */
    u32 pose_tick; u8 drawn;   /* (modelpose.inc) */
} Model;
static Model models[MAX_MODELS];

static int test_seed = -1;
static void load(void)
{
    if (loaded) return;
    loaded = 1;
    const char* ts = getenv("COLO_POKEMON_SCALE_TEST_SEED");
    if (ts && *ts) test_seed = atoi(ts);
    const char* m = getenv("COLO_POKEMON_SCALE_MEASURE");
    measuring = m && atoi(m) != 0;
    const char* p = getenv("COLO_BATTLE_POLISH");
    polish = p && atoi(p) != 0;
    const char* log = getenv("COLO_BATTLE_POLISH_LOG");
    polish_log = polish && log && atoi(log) != 0;
    const char* path = getenv("COLO_POKEMON_SCALE");
    if (!path || !*path) return;
    FILE* f = fopen(path, "r");
    if (!f) { colo_log("pokemon scale: can't open %s: every Pokemon at its own size\n", path); return; }
    rows = calloc(MAX_ROWS, sizeof(Row));
    giants = calloc(MAX_ROWS, sizeof *giants);
    bodies = calloc(MAX_ROWS, sizeof *bodies);
    char line[256];
    while (rows && nrows < MAX_ROWS && fgets(line, sizeof line, f)) {
        char* hash = strchr(line, '#');
        if (hash) *hash = 0;
        unsigned sp, fo; float fa, db, lens, h, d;
        if (giants && ngiants < MAX_ROWS && sscanf(line, "giant %u %u %f", &sp, &fo, &fa) == 3) {
            if (fa >= 0.5f && fa <= 200.0f) { giants[ngiants].species = (u16)sp; giants[ngiants].form = (u16)fo; giants[ngiants++].body = fa; }
            continue;
        }
        if (!strncmp(line, "body ", 5)) {
            f32 v[BODY_N]; int n = 0, used = 0;
            const char* at = line + 5;
            if (bodies && nbodies < MAX_ROWS && sscanf(at, "%u %u%n", &sp, &fo, &used) == 2)
                for (at += used; n < BODY_N && sscanf(at, "%f%n", &v[n], &used) == 1; n++) at += used;
            if (n == BODY_N && v[BODY_K] >= 1.0f && v[BODY_K] <= 200.0f && v[BODY_TOP] > v[BODY_BOTTOM]) {
                bodies[nbodies].species = (u16)sp; bodies[nbodies].form = (u16)fo; memcpy(bodies[nbodies++].v, v, sizeof v);
            }
            continue;
        }
        int nc = sscanf(line, "%u %u %f %f %f %f %f", &sp, &fo, &fa, &db, &lens, &h, &d);
        if (nc < 3 || !(fa >= 0.2f && fa <= 4.0f)) continue;
        if (!polish || nc < 4 || !(db >= 0.2f && db <= 4.0f)) db = fa;
        if (!polish || nc < 5 || !(lens >= 1.0f && lens <= 1.6f)) lens = 1.0f;
        rows[nrows].doubles_factor = db;
        rows[nrows].sendout_width = lens;
        if (lens > 1.0f && nc >= 7 && h > 0.0f && h <= 160.0f && d > 0.0f && d <= 125.0f) {
            rows[nrows].height = h;
            rows[nrows].depth = d;
        }
        rows[nrows].species = (u16)sp; rows[nrows].form = (u16)fo; rows[nrows].factor = fa;
        nrows++;
    }
    fclose(f);
    colo_log("pokemon scale: %d looks, %d bodies from %s%s\n", nrows, nbodies, path, measuring ? " (measuring)" : "");
}

/* the model id of a species' own look: its species row's (XD's numbers) */
static u32 species_model(u32 species)
{
    gptr table = rd32(SPECIES_TABLE), count = rd32(SPECIES_COUNT);
    u32 x = colo_xd_species(species);
    if (!table || !count || x >= rd32(count)) return 0;
    return rd32(table + x * X_SPECIES + SP_PKX);
}

/* the table's row for the look of model id `pkx`, -1 where it has none */
static int row_of(u32 pkx)
{
    if (pkx >= FORM_ALIAS && pkx < MODEL_ALIAS) {
        u32 k = pkx - FORM_ALIAS + 1;
        for (int i = 0; i < nrows; i++)
            if (rows[i].form && colo_pack_looks_form(rows[i].species, rows[i].form) == k) return i;
        return -1;
    }
    for (int i = 0; i < nrows; i++)
        if (!rows[i].form && species_model(rows[i].species) == pkx) return i;
    return -1;
}

/* These models have detached animation controls, or a shell well above the entire skeleton.
 * Use their measured idle mesh heights for the giant scale and for its effects' world span.
 * Keep the usual joint/body ratio (g8d_giant_k). The numbers here are in the models' own space.
 * Resolve each look when loaded. The live pack can reorder form indices. */
static f32 measured_giant_height(u32 pkx)
{
    static const struct { u16 species; f32 body; } looks[] = {
        {244, 21.826f}, /* Entei */
        {366, 12.968f}, /* Slaking */
        {478, 12.410f}, /* Drapion */
        {487,  9.563f}, /* Weavile */
        {521,  5.805f}, /* Snivy */
        {584, 14.974f}  /* Crustle */
    };
    if (!polish || !pkx || (!ngiants && pkx >= MODEL_ALIAS)) return 0.0f;
    if (ngiants) {
        const int form = pkx >= FORM_ALIAS && pkx < MODEL_ALIAS;
        for (int i = 0; i < ngiants; i++)
            if (form ? giants[i].form && colo_pack_looks_form(giants[i].species, giants[i].form) == pkx - FORM_ALIAS + 1
                     : !giants[i].form && species_model(giants[i].species) == pkx) return 0.85f * giants[i].body;
        return 0.0f;
    }
    if (pkx >= FORM_ALIAS)
        return colo_pack_looks_form(487, 32768) == pkx - FORM_ALIAS + 1 ? 0.85f * 9.563f : 0.0f;
    for (u32 i = 0; i < sizeof looks / sizeof looks[0]; i++)
        if (species_model(looks[i].species) == pkx) return 0.85f * looks[i].body;
    return 0.0f;
}

/* a look's `body` row + 1 by its model id, 0 none */
static int body_of(u32 pkx)
{
    const int form = pkx >= FORM_ALIAS && pkx < MODEL_ALIAS;
    if (!pkx || pkx >= MODEL_ALIAS) return 0;
    for (int i = 0; i < nbodies; i++)
        if (form ? bodies[i].form && colo_pack_looks_form(bodies[i].species, bodies[i].form) == pkx - FORM_ALIAS + 1
                 : !bodies[i].form && species_model(bodies[i].species) == pkx) return i + 1;
    return 0;
}
/* From which sides a look's own wing, arm, claw or shell hides its head. Measured off the packs' models. Those that are not in it are
 * free to an eye anywhere from their front to their flanks. */
typedef struct { u16 species, form; u8 side[12]; } FaceSide;
static const FaceSide face_sides[] = {
#include "facesides.inc"
};
/* and from which sides its eyes are not to be seen, whatever is before them: the head itself, hair, a horn */
static const FaceSide eye_sides[] = {
#include "eyesides.inc"
};
/* and from which sides one that lies fainted is hidden behind its own wing, limbs or tool: its head and its trunk */
static const FaceSide faint_sides[] = {
#include "faintsides.inc"
};
static int face_of(const FaceSide* row, size_t rows, u32 pkx)
{
    const int form = pkx >= FORM_ALIAS && pkx < MODEL_ALIAS;
    if (!pkx || pkx >= MODEL_ALIAS) return 0;
    for (size_t i = 0; i < rows; i++)
        if (form ? row[i].form && colo_pack_looks_form(row[i].species, row[i].form) == pkx - FORM_ALIAS + 1
                 : !row[i].form && species_model(row[i].species) == pkx) return (int)i + 1;
    return 0;
}
/* How far to its left of its heading a look faces in its waiting motion: half way between its head and its trunk, by its joints against the pose it was
 * built in; and turned, for eleven of them, to where what they carry (Tinkaton's hammer, Mega Sableye's gem, Rellor's ball) does not stand before them.
 * Measured off the packs' models. Those under 8 degrees are not in it. */
static const struct { u16 species, form; s16 left; } look_fronts[] = {
#include "lookfronts.inc"
};
static f32 yaw_of(u32 pkx)
{
    const int form = pkx >= FORM_ALIAS && pkx < MODEL_ALIAS;
    if (!pkx || pkx >= MODEL_ALIAS) return 0.0f;
    for (int i = 0; i < (int)(sizeof look_fronts / sizeof *look_fronts); i++)
        if (form ? look_fronts[i].form && colo_pack_looks_form(look_fronts[i].species, look_fronts[i].form) == pkx - FORM_ALIAS + 1
                 : !look_fronts[i].form && species_model(look_fronts[i].species) == pkx) return 0.0174532925f * look_fronts[i].left;
    return 0.0f;
}
f32 colo_face_yaw(gptr model)
{
    for (int i = 0; model && i < MAX_MODELS; i++) if (models[i].model == model) return models[i].yaw;
    return 0.0f;
}
static f32 side_at(const u8* s, f32 side)
{
    const f32 q = side * (24.0f / 6.2831853f), t = q - floorf(q);
    const int a = (((int)floorf(q) % 24) + 24) % 24, b = (a + 1) % 24;
    return ((1.0f - t) * (s[a / 2] >> (a & 1) * 4 & 15) + t * (s[b / 2] >> (b & 1) * 4 & 15)) / 15.0f;
}
/* how much of a battle Pokemon's head is hidden from an eye `side` radians round by its left from its front: 0 nothing .. 1 all of it */
f32 colo_face_hidden(gptr model, f32 side)
{
    for (int i = 0; model && i < MAX_MODELS; i++) if (models[i].model == model) return models[i].face ? side_at(face_sides[models[i].face - 1].side, side) : 0.0f;
    return 0.0f;
}
/* how little of its eyes is to be seen from there: 0 enough of them .. 1 nothing */
f32 colo_eyes_hidden(gptr model, f32 side)
{
    for (int i = 0; model && i < MAX_MODELS; i++) if (models[i].model == model) return models[i].eyes ? side_at(eye_sides[models[i].eyes - 1].side, side) : 0.0f;
    return 0.0f;
}
/* how much of its head and trunk is hidden from there as it lies at the end of its faint: 0 nothing .. 1 all of it */
f32 colo_faint_hidden(gptr model, f32 side)
{
    for (int i = 0; model && i < MAX_MODELS; i++) if (models[i].model == model) return models[i].faint ? side_at(faint_sides[models[i].faint - 1].side, side) : 0.0f;
    return 0.0f;
}
/* The horn that a look strikes with: horn, antlers, tusks, lance, or the brow of one that has none and learns such a move. Read off the packs' models and held against
 * their skin and their attacks. Which point of the body map bears it, its foot and its tip from there, and how long a light about it is. */
typedef struct { u16 species, form; u8 key; s16 foot[3], tip[3]; u16 light; } HornRow;
static const HornRow horn_rows[] = {
#include "horns.inc"
};
static int horn_of(u32 pkx)
{
    const int form = pkx >= FORM_ALIAS && pkx < MODEL_ALIAS;
    if (!pkx || pkx >= MODEL_ALIAS) return -1;
    for (int i = 0; i < (int)(sizeof horn_rows / sizeof *horn_rows); i++)
        if (form ? horn_rows[i].form && colo_pack_looks_form(horn_rows[i].species, horn_rows[i].form) == pkx - FORM_ALIAS + 1
                 : !horn_rows[i].form && species_model(horn_rows[i].species) == pkx) return i + 1;
    return -1;
}
/* 0: it is not in the table; else the number of that point + 1, and the numbers in the model's own units (ten centimetres), in that joint's axes */
int colo_model_horn(gptr model, f32* foot, f32* tip, f32* light)
{
    for (int i = 0; model && i < MAX_MODELS; i++) {
        if (models[i].model != model) continue;
        if (!models[i].horn) models[i].horn = (s16)horn_of(models[i].pkx);
        if (models[i].horn < 0) return 0;
        const HornRow* r = horn_rows + models[i].horn - 1;
        for (int k = 0; k < 3; k++) { foot[k] = 0.01f * (f32)r->foot[k]; tip[k] = 0.01f * (f32)r->tip[k]; }
        *light = 0.1f * (f32)r->light;
        return r->key + 1;
    }
    return 0;
}
/* the numbers of a battle model's `body` row (BODY_N of them), NULL where the table has none; and those of a look by its species
 * (the packs' numbers) and form, for one that is not made yet */
const f32* colo_model_body(gptr model)
{
    if (!nbodies || !model) return NULL;
    for (int i = 0; i < MAX_MODELS; i++)
        if (models[i].model == model) return models[i].body ? bodies[models[i].body - 1].v : NULL;
    return NULL;
}
const f32* colo_look_body(u32 species, u32 form)
{
    load();
    for (int i = 0; i < nbodies; i++) if (bodies[i].species == species && bodies[i].form == form) return bodies[i].v;
    return NULL;
}
/* whose row it is: the packs' number of its species (not XD's: those two part after Generation 2), 0 for none */
u32 colo_body_species(const f32* body)
{
    for (int i = 0; body && i < nbodies; i++) if (bodies[i].v == body) return bodies[i].species;
    return 0;
}

f32 colo_battle_proxy_height(void* model)
{
    if (!polish || !model) return 0.0f;
    for (int i = 0; i < MAX_MODELS; i++)
        if (G(models[i].model) == model) return models[i].giant_height;
    return 0.0f;
}

static void hull_drop(gptr model);   /* (modelhull.inc) */
static void carriers_forget(gptr model);
void colo_scale_forget(gptr model)
{
    hull_drop(model);
    if (model && model == showing) { showing = 0; width = 1.0f; }
    carriers_forget(model);
    for (int i = 0; i < MAX_MODELS; i++) if (models[i].model == model) models[i].model = 0;
}

/* `model` is a battle Pokemon's, loaded by model id `pkx` (pokemonCreateSequence, fightOutPokemonCreateSequence,
 * fightGSfloorPopData) */
void colo_scale_model(gptr model, u32 pkx)
{
    load();
    if (!model) return;
    colo_scale_forget(model);
    if (test_seed >= 0) {   /* (tests: a battle's first model, none registered yet) */
        int any = 0;
        for (int i = 0; i < MAX_MODELS; i++) any |= models[i].model != 0;
        if (!any) { wr32(rd32(GAME_RAND_SEED_PTR), (u32)test_seed); colo_log("pokemon scale: test seed %d\n", test_seed); }
    }
    const int giants = colo_giant_bodies();
    if (!polish && !nrows && !measuring && !giants && test_seed < 0) return;
    int r = nrows ? row_of(pkx & 0xFFFF) : -1;
    f32 f = r >= 0 ? rows[r].factor : 1.0f;
    if (r >= 0 && rows[r].doubles_factor != f && (fightFloorGetStatus(0, 0, 0x19, 0) & 0xFFFF) >= 2)
        f = rows[r].doubles_factor;
    if (!polish && !nbodies && f == 1.0f && !measuring && !giants && test_seed < 0) return;
    for (int i = 0; i < MAX_MODELS; i++) {
        if (models[i].model) continue;
        memset(&models[i], 0, sizeof models[i]);
        models[i].model = model; models[i].pkx = pkx & 0xFFFF; models[i].factor = f;
        models[i].sendout_width = r >= 0 ? rows[r].sendout_width : 1.0f;
        models[i].giant_height = measured_giant_height(models[i].pkx);
        models[i].body = (s16)body_of(models[i].pkx);
        models[i].face = (s16)face_of(face_sides, sizeof face_sides / sizeof *face_sides, models[i].pkx);
        models[i].eyes = (s16)face_of(eye_sides, sizeof eye_sides / sizeof *eye_sides, models[i].pkx);
        models[i].faint = (s16)face_of(faint_sides, sizeof faint_sides / sizeof *faint_sides, models[i].pkx);
        models[i].yaw = yaw_of(models[i].pkx);
        if (r >= 0) {
            models[i].height = rows[r].height * f;
            models[i].depth = rows[r].depth * f;
        }
        if (measuring) colo_log("pokemon scale: model %08x pkx %u species %d form %d factor %.3f\n", (u32)model, pkx & 0xFFFF,
                                r >= 0 ? rows[r].species : -1, r >= 0 ? rows[r].form : -1, (double)f);
        return;
    }
}

/* how much bigger than the game has it a battle Pokemon's model is drawn: 1 for every other model */
f32 colo_dynamax_giant_weight(gptr model);   /* (0 its own size .. 1 a full giant: host/gen8_dynamax.inc) */
f32 colo_scale_own(gptr model)   /* (its look's factor alone, however far it is on its way to a giant) */
{
    for (int i = 0; model && i < MAX_MODELS; i++) if (models[i].model == model) return models[i].factor;
    return 1.0f;
}
f32 colo_scale_factor(gptr model)
{
    if (!model) return 1.0f;
    for (int i = 0; i < MAX_MODELS; i++) if (models[i].model == model) {
        /* merge (Dynamax): a giant keeps the Dynamax height rule (COLO_DYNAMAX_HEIGHT), so the look's factor fades
         * to 1 as it grows and comes back as it shrinks */
        const f32 f = models[i].factor, w = f != 1.0f ? colo_dynamax_giant_weight(model) : 0.0f;
        return f + (1.0f - f) * w;
    }
    return 1.0f;
}

/* The send-out is a WZX on the Pokemon. It can request either an authored offset camera or a procedural
 * camera. Both use the same extra headroom, applied just to the view matrix and projection. Never feed the widened angle back
 * into the animation or let it affect the next Pokemon, an attack camera or a transformation. */
void colo_battle_sendout(gptr model, int active)
{
    if (!polish || !model) return;
    if (!active) {
        if (showing == model) {
            if (sendout.captured && width > 1.0f) {
                sendout.released_at = colo_retrace_count();
                sendout.holding = 1;
            } else { showing = 0; width = 1.0f; }
        }
        return;
    }
    memset(&sendout, 0, sizeof sendout);
    showing = model;
    lens_samples = 0;
    height = depth = 0.0f;
    width = 1.0f;
    for (int i = 0; i < MAX_MODELS; i++) if (models[i].model == model) {
        width = models[i].sendout_width;
        height = models[i].height;
        depth = models[i].depth;
        if (polish_log) colo_log("battle polish: sendout pkx %u width %.3f retrace %u\n",
                                 models[i].pkx, (double)width, colo_retrace_count());
        break;
    }
}

int colo_battle_framing(void)
{
    return showing && width > 1.0f;
}

/* The engine may continue the same slow pan for half a second after the cry. Compare each
 * original eye, target and field of view to the previous sample before we touch any of them.
 * Release on a cut, a new model or expiration. Do not accumulate differences during the pan. */
int colo_battle_same_shot(gptr eye, gptr at, f32 fov)
{
    if (!colo_battle_framing()) return 0;
    const f32 sample[7] = { rdf32(eye), rdf32(eye+4), rdf32(eye+8),
                            rdf32(at), rdf32(at+4), rdf32(at+8), fov };
    if (!sendout.holding) {
        memcpy(sendout.view, sample, sizeof sample);
        sendout.captured = 1;
        return 1;
    }
    u32 age = colo_retrace_count() - sendout.released_at;
    int same = age <= 60;
    for (int i = 0; i < 7; i++)
        if (!(fabsf(sample[i] - sendout.view[i]) <= 0.8f)) same = 0;
    if (same) {
        memcpy(sendout.view, sample, sizeof sample);
    } else {
        if (polish_log) colo_log("battle polish: camera cut at %u after holding %u retraces\n",
                                 colo_retrace_count(), age);
        showing = 0;
        width = 1.0f;
    }
    return same;
}

f32 colo_battle_reach(gptr model)
{
    if (!polish || !model) return 0.0f;
    for (int i = 0; i < MAX_MODELS; i++) if (models[i].model == model) {
        return models[i].depth > 60.0f ? models[i].depth : 0.0f;
    }
    return 0.0f;
}

f32 colo_battle_lens(f32 fov)
{
    if (width <= 1.0f || !(fov > 0.0f && fov < 85.0f)) return fov;
    /* Linear image-space zoom, independent of the original lens's field of view. */
    const f32 half_degree = 0.00872664626f;
    f32 wider = atanf(tanf(fov * half_degree) * width) / half_degree;
    return wider < 85.0f ? wider : 85.0f;
}

/* A wide lens alone cannot clear a near limb. Keep the animated azimuth and camera travel, but back
 * up when we are inside the model's silhouette. Recenter around the measured body. Work on temporary
 * eye and look-at copies, after the camera track has sampled the unmodified keyframe for the next tick. */
int colo_battle_frame(gptr eye, gptr at, f32 fov)
{
    if (!showing || width <= 1.0f || height <= 0.0f || !(fov > 0.0f && fov <= 85.0f)) return 0;
    const f32 x = rdf32(showing + 0x18), y = rdf32(showing + 0x1C), z = rdf32(showing + 0x20);
    f32 dx = rdf32(eye) - x, dz = rdf32(eye + 8) - z, ey = rdf32(eye + 4);
    const f32 radius = sqrtf(dx * dx + dz * dz);
    if (!(radius > 1.0f && radius < 350.0f)) return 0;
    const f32 tangent = tanf(fov * 0.00872664626f);
    const f32 clearance = fminf(215.0f, 0.62f * height / tangent + 0.95f * depth);
    const f32 pullback = fmaxf(0.0f, clearance - radius);
    const f32 extent = 1.0f + pullback / radius;
    /* An elongated model needs enough elevation for the head to read above its near shoulder. */
    const f32 tall = fminf(1.0f, fmaxf(0.0f, (depth - height * 0.55f) / (height * 0.28f)));
    const f32 ey_min = y + height * (0.12f + 0.58f * tall);
    const f32 eye_y = ey + fmaxf(0.0f, ey_min - ey) * 0.90f;
    const f32 center = y + height * (0.47f + 0.06f * tall);
    const f32 keep = tall > 0.0f ? 0.05f : 0.13f;
    if (polish_log && lens_samples++ % 40 == 0) {
        colo_log("battle polish: lens %.1f center %.1f %.1f %.1f eye %.1f %.1f %.1f radius %.1f -> %.1f retrace %u\n",
                 (double)fov, (double)x, (double)y, (double)z, (double)rdf32(eye), (double)ey, (double)rdf32(eye+8),
                 (double)radius, (double)(radius*extent), colo_retrace_count());
    }
    wrf32(eye, x + dx * extent);
    wrf32(eye + 4, eye_y);
    wrf32(eye + 8, z + dz * extent);
    wrf32(at, x + keep * (rdf32(at) - x));
    wrf32(at + 4, center + keep * (rdf32(at + 4) - center));
    wrf32(at + 8, z + keep * (rdf32(at + 8) - z));
    return 1;
}

/* The section-8 cue is tied to the hit, even in multihit moves. Keep the model's own flinch and add a
 * damped recoil at the feet. Reuse the battle-only model registry so freed slots cannot shake a new model. */
void colo_battle_hit(gptr model, int size)
{
    if (!polish || !model || (model == showing && !sendout.holding)) return;
    for (int i = 0; i < MAX_MODELS; i++) if (models[i].model == model) {
        Model* m = &models[i];
        if (colo_dynamax_giant_weight(model) > 0.0f) return;
        const f32 step = size <= -2 ? 0.36f : size == -1 ? 0.54f : size == 0 ? 0.80f :
                         size == 1 ? 1.02f : size == 2 ? 1.25f : 1.46f;
        m->recoil = fminf(1.8f, m->factor * step);
        m->impact_frame = colo_retrace_count();
        if (polish_log) colo_log("battle polish: hit pkx %u impulse %.3f retrace %u\n",
                                 m->pkx, (double)m->recoil, m->impact_frame);
        return;
    }
}

f32 colo_battle_recoil(gptr model, f32 x, f32 z)
{
    if (!polish || !model) return 0.0f;
    for (int i = 0; i < MAX_MODELS; i++) if (models[i].model == model && models[i].recoil > 0.0f) {
        Model* m = &models[i];
        u32 dt = colo_retrace_count() - m->impact_frame;
        if (dt >= 24) { m->recoil = 0.0f; break; }
        f32 radius = sqrtf(x*x + z*z);
        if (radius < 0.01f) break;
        f32 push = m->recoil * 2.0f * sinf(0.261799388f * dt) * expf(-0.14f * dt);
        return push / radius;
    }
    return 0.0f;
}

/* ---- the in-game measure (tests) ---- */

static f32 jscale(gptr j) { f32 a = rdf32(j + 0x44), b = rdf32(j + 0x54), c = rdf32(j + 0x64); return sqrtf(a * a + b * b + c * c); }
static void mat(gptr at, f32* m) { for (int i = 0; i < 12; i++) m[i] = rdf32(at + 4 * i); }
static void apply(const f32* m, const f32* v, f32* o)
{
    for (int k = 0; k < 3; k++) o[k] = m[k * 4] * v[0] + m[k * 4 + 1] * v[1] + m[k * 4 + 2] * v[2] + m[k * 4 + 3];
}
static void mul(const f32* a, const f32* b, f32* out)
{
    f32 t[12];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 4; j++)
            t[i * 4 + j] = a[i * 4] * b[j] + a[i * 4 + 1] * b[4 + j] + a[i * 4 + 2] * b[8 + j] + (j == 3 ? a[i * 4 + 3] : 0.0f);
    memcpy(out, t, sizeof t);
}
static void inv(const f32* a, f32* out)
{
    const f32 c00 = a[5] * a[10] - a[6] * a[9], c01 = a[6] * a[8] - a[4] * a[10], c02 = a[4] * a[9] - a[5] * a[8];
    const f32 det = a[0] * c00 + a[1] * c01 + a[2] * c02;
    if (det > -1e-12f && det < 1e-12f) { for (int i = 0; i < 12; i++) out[i] = (i % 5) ? 0.0f : 1.0f; return; }
    const f32 d = 1.0f / det;
    f32 r[9] = { c00 * d, (a[2] * a[9] - a[1] * a[10]) * d, (a[1] * a[6] - a[2] * a[5]) * d,
                 c01 * d, (a[0] * a[10] - a[2] * a[8]) * d, (a[2] * a[4] - a[0] * a[6]) * d,
                 c02 * d, (a[1] * a[8] - a[0] * a[9]) * d, (a[0] * a[5] - a[1] * a[4]) * d };
    for (int i = 0; i < 3; i++) {
        out[i * 4] = r[i * 3]; out[i * 4 + 1] = r[i * 3 + 1]; out[i * 4 + 2] = r[i * 3 + 2];
        out[i * 4 + 3] = -(r[i * 3] * a[3] + r[i * 3 + 1] * a[7] + r[i * 3 + 2] * a[11]);
    }
}
/* HSD's envelope correction for a joint that is not a skeleton root (as port_src/megafx_core.inc mfx_env_node) */
static int env_node(gptr owner, f32* nm)
{
    gptr x = owner;
    if (rd32(owner + 0x14) & 2u) return 0;
    while (x && !(rd32(x + 0x14) & 3u)) x = rd32(x + 0x0C);
    if (!x) { for (int i = 0; i < 12; i++) nm[i] = (i % 5) ? 0.0f : 1.0f; return 1; }
    f32 e[12], b[12], bi[12], w[12];
    if (x == owner) {
        gptr ea = rd32(owner + 0x78);
        if (!ea) return 0;
        mat(ea, e); inv(e, nm);
        return 1;
    }
    gptr ea = rd32(x + 0x78);
    mat(x + 0x44, w);
    if ((rd32(x + 0x14) & 2u) || !ea) memcpy(b, w, sizeof b);
    else { mat(ea, e); mul(w, e, b); }
    inv(b, bi);
    mat(owner + 0x44, w);
    mul(bi, w, nm);
    return 1;
}

/* the vertices kept for the cameras (modelhull.inc), when a walk is for those */
typedef struct HullMake HullMake;
static void hull_mesh(HullMake* m, gptr mesh);
static void hull_weight(HullMake* m, gptr joint, f32 w, const f32* at);
static void hull_vertex(HullMake* m, const f32* pt, u32 op, u32 vtx);

typedef struct { f32 min[3], max[3]; u32 n; f32 lim, px, pz, c, s; HullMake* hull; } Box;
/* a vertex, in the model's frame: from its place, turned back by its facing */
static void take(Box* bx, const f32* w)
{
    const f32 dx = w[0] - bx->px, dz = w[2] - bx->pz;
    const f32 p[3] = { bx->c * dx - bx->s * dz, w[1], bx->s * dx + bx->c * dz };
    for (int k = 0; k < 3; k++) {
        if (!bx->n || p[k] < bx->min[k]) bx->min[k] = p[k];
        if (!bx->n || p[k] > bx->max[k]) bx->max[k] = p[k];
    }
    bx->n++;
}
static void pobj(gptr owner, gptr po, Box* bx)
{
    const u16 pf = rd16(po + 0x0C), ndl = rd16(po + 0x0E);
    const u32 type = pf & 0x3000;
    gptr vd = rd32(po + 0x08), dl = rd32(po + 0x10);
    u32 nattr = 0, size[24], posi = 99, pnmi = 99, pos_ct = 0, pos_cnt = 1, pos_stride = 0, pos_frac = 0;
    gptr pos_base = 0;
    if (!vd || !dl || !ndl || type == 0x1000) return;
    if (type != 0x2000 && jscale(owner) < bx->lim) return;
    for (; rd32(vd) != 0xFF && nattr < 24; vd += 0x18, nattr++) {
        const u32 a = rd32(vd), t = rd32(vd + 4);
        size[nattr] = t == 3 ? 2 : t == 0 ? 0 : 1;
        if (t == 1 && a != 0 && !(a >= 1 && a <= 8)) return;   /* (direct data other than matrix indices: not read) */
        if (a == 0) pnmi = nattr;
        if (a == 9) {
            if (t < 2) return;
            posi = nattr; pos_cnt = rd32(vd + 8); pos_ct = rd32(vd + 0x0C); pos_frac = rd8(vd + 0x10);
            pos_stride = rd16(vd + 0x12); pos_base = rd32(vd + 0x14);
        }
    }
    if (posi == 99 || !pos_base || !pos_stride) return;
    f32 node_m[12], own[12];
    int has_node = type == 0x2000 ? env_node(owner, node_m) : 0;
    mat(owner + 0x44, own);
    gptr at = dl, end = dl + 32u * ndl;
    while (at + 3 <= end) {
        const u8 op = rd8(at);
        if ((op & 0xF8) < 0x80 || (op & 0xF8) > 0xB8) break;
        u32 cnt = (u32)rd8(at + 1) << 8 | rd8(at + 2);
        at += 3;
        for (u32 vtx = 0; vtx < cnt && at < end; vtx++) {
            u32 pidx = 0, mtx = 0;
            for (u32 k = 0; k < nattr; k++) {
                const u32 val = size[k] == 2 ? (u32)rd8(at) << 8 | rd8(at + 1) : size[k] == 1 ? rd8(at) : 0;
                if (k == posi) pidx = val;
                if (k == pnmi) mtx = val;
                at += size[k];
            }
            f32 v[3] = { 0, 0, 0 }, pt[3] = { 0, 0, 0 };
            gptr pv = pos_base + pidx * pos_stride;
            const f32 sc = pos_ct == 4 ? 1.0f : 1.0f / (f32)(1u << pos_frac);
            for (u32 k = 0; k < (pos_cnt ? 3u : 2u); k++) {
                switch (pos_ct) {
                case 0: v[k] = rd8(pv + k) * sc; break;
                case 1: v[k] = (s8)rd8(pv + k) * sc; break;
                case 2: v[k] = rd16(pv + 2 * k) * sc; break;
                case 3: v[k] = (s16)rd16(pv + 2 * k) * sc; break;
                default: v[k] = rdf32(pv + 4 * k); break;
                }
            }
            if (type == 0x2000) {
                gptr sl = rd32(po + 0x14);
                for (u32 k = mtx / 3; sl && k; k--) sl = rd32(sl);
                f32 vb[3], wsum = 0.0f;
                if (has_node) apply(node_m, v, vb); else memcpy(vb, v, sizeof vb);
                gptr e = sl ? rd32(sl + 4) : 0;
                if (e && !rd32(e) && !has_node && rdf32(e + 8) >= 1.0f) {
                    gptr jj = rd32(e + 4);
                    if (jj && jscale(jj) >= bx->lim) {
                        f32 m[12]; mat(jj + 0x44, m); apply(m, v, pt); wsum = 1.0f;
                        if (bx->hull) hull_weight(bx->hull, jj, 1.0f, v);
                    }
                } else
                    for (; e; e = rd32(e)) {
                        gptr jj = rd32(e + 4);
                        const f32 w = rdf32(e + 8);
                        if (!jj || jscale(jj) < bx->lim) continue;
                        f32 m[12], o[3], q[3];
                        gptr ea = rd32(jj + 0x78);
                        if (ea) { f32 em[12]; mat(ea, em); apply(em, vb, q); } else memcpy(q, vb, sizeof q);
                        mat(jj + 0x44, m); apply(m, q, o);
                        for (int k = 0; k < 3; k++) pt[k] += w * o[k];
                        wsum += w;
                        if (bx->hull) hull_weight(bx->hull, jj, w, q);
                    }
                if (wsum < 0.5f) { if (bx->hull) hull_vertex(bx->hull, 0, 0, 0); continue; }
                for (int k = 0; k < 3; k++) pt[k] /= wsum;
            } else {
                apply(own, v, pt);
                if (bx->hull) hull_weight(bx->hull, owner, 1.0f, v);
            }
            if (bx->hull) hull_vertex(bx->hull, pt, op, vtx);
            take(bx, pt);
            if (bx->n > 300000) return;
        }
    }
}
static void walk(gptr j, Box* bx, int depth)
{
    while (j && depth < 64) {
        const u32 fl = rd32(j + 0x14);
        gptr d = (fl & (1u << 5 | 1u << 14 | 1u << 4)) ? 0 : rd32(j + 0x18);
        for (; d; d = rd32(d + 0x04)) {
            if ((rd32(d + 0x14) & 1u) && !bx->hull) continue;   /* (a hidden mesh) */
            if (bx->hull) hull_mesh(bx->hull, d);
            for (gptr po = rd32(d + 0x0C); po && bx->n <= 300000; po = rd32(po + 0x04)) pobj(j, po, bx);
        }
        if (rd32(j + 0x10)) walk(rd32(j + 0x10), bx, depth + 1);
        j = rd32(j + 0x08);
    }
}
#include "modelhull.inc"
/* ---- how low a model's body reaches as it was last drawn: the lowest of the joints that carry a part of it (its meshes' own joints
 * and those their skins hang on; the root, the ground and the controls carry none), for a giant that is let down
 * (host/gen8_dynamax.inc colo_dynamax_let_down). The joints are found once for each model. ---- */
enum { CARRIERS = 384 };
static struct { gptr model; int n; gptr j[CARRIERS]; } carriers[4];
static void carriers_forget(gptr model) { for (int i = 0; i < 4; i++) if (carriers[i].model == model) carriers[i].model = 0; }
static void carrier(int c, gptr j)
{
    if (!j) return;
    for (int i = carriers[c].n - 1; i >= 0; i--) if (carriers[c].j[i] == j) return;
    if (carriers[c].n < CARRIERS) carriers[c].j[carriers[c].n++] = j;
}
static void carriers_of(int c, gptr j, int depth)
{
    for (; j && depth < 64; j = rd32(j + 0x08)) {
        for (gptr d = rd32(j + 0x14) & (1u << 5 | 1u << 14) ? 0 : rd32(j + 0x18); d; d = rd32(d + 0x04))
            for (gptr po = rd32(d + 0x0C); po; po = rd32(po + 0x04)) {
                if ((rd16(po + 0x0C) & 0x3000) != 0x2000) { carrier(c, j); continue; }
                for (gptr sl = rd32(po + 0x14); sl; sl = rd32(sl))
                    for (gptr e = rd32(sl + 4); e; e = rd32(e)) if (rdf32(e + 8) > 0.05f) carrier(c, rd32(e + 4));
            }
        if (rd32(j + 0x10)) carriers_of(c, rd32(j + 0x10), depth + 1);
    }
}
int colo_model_lowest(gptr model, f32* y)
{
    const gptr root = model ? rd32(model + ((rd32(model) & 0x80) ? 0x14 : 0x0C)) : 0;
    if (!root) return 0;
    int c = -1;
    for (int i = 0; i < 4; i++) if (carriers[i].model == model) c = i;
    if (c < 0) {
        static int next;
        for (int i = 0; i < 4 && c < 0; i++) if (!carriers[i].model) c = i;
        if (c < 0) { c = next; next = (next + 1) % 4; }
        carriers[c].model = model; carriers[c].n = 0;
        carriers_of(c, root, 0);
    }
    const f32 lim = 1e-3f * jscale(root);
    int any = 0;
    for (int i = 0; i < carriers[c].n; i++) {
        const gptr j = carriers[c].j[i];
        const f32 h = rdf32(j + 0x60);
        if (jscale(j) < lim || !isfinite(h)) continue;
        if (!any || h < *y) *y = h;
        any = 1;
    }
    return any;
}

/* a joint by its number (the file's order), as it was last drawn: 3 x 4, by rows; 0 if the model has none */
static gptr joint_at(gptr j, int* n)
{
    for (; j; j = rd32(j + 0x08)) {
        if ((*n)-- == 0) return j;
        const gptr r = rd32(j + 0x10) ? joint_at(rd32(j + 0x10), n) : 0;
        if (r) return r;
    }
    return 0;
}
int colo_model_joint(gptr model, int number, f32* m)
{
    const gptr root = model && number >= 0 ? rd32(model + ((rd32(model) & 0x80) ? 0x14 : 0x0C)) : 0;
    if (rd32(model) & 0x20000) number++;   /* (as GSmodelGetPart: a root of the port's own above the file's) */
    const gptr j = root ? joint_at(root, &number) : 0;
    if (!j) return 0;
    mat(j + 0x44, m);
    return 1;
}
/* the red cloud that was baked on the Gigantamax looks (its puffs are the only meshes with a picture of 4 x 4): hidden, as Sword's own
 * moving one is drawn in its place (host/gen8_dynamax.inc) */
static void hide_puffs(gptr j, int depth, int* n)
{
    for (; j && depth < 64; j = rd32(j + 0x08)) {
        for (gptr d = rd32(j + 0x14) & (1u << 5 | 1u << 14) ? 0 : rd32(j + 0x18); d; d = rd32(d + 0x04)) {
            const gptr mo = rd32(d + 0x08), t = mo ? rd32(mo + 0x08) : 0, im = t ? rd32(t + 0x58) : 0;
            if (im && rd16(im + 4) == 4 && rd16(im + 6) == 4) { wr32(d + 0x14, rd32(d + 0x14) | 1u); (*n)++; }
        }
        if (rd32(j + 0x10)) hide_puffs(rd32(j + 0x10), depth + 1, n);
    }
}
int colo_model_hide_puffs(gptr model)
{
    int n = 0;
    const gptr root = model ? rd32(model + ((rd32(model) & 0x80) ? 0x14 : 0x0C)) : 0;
    if (root) hide_puffs(root, 0, &n);
    return n;
}

static int cmpf(const void* a, const void* b) { f32 x = *(const f32*)a, y = *(const f32*)b; return x < y ? -1 : x > y; }
static f32 median(f32* v, u32 n) { f32 t[SAMPLES]; memcpy(t, v, n * sizeof(f32)); qsort(t, n, sizeof(f32), cmpf); return t[n / 2]; }

#include "modelpose.inc"
#include "modelattacks.inc"
/* modelUpdateTransform, before it places the model again: its last drawn place measured (tests) */
void colo_scale_measure(gptr model)
{
    if (!model) return;
    Model* m = 0;
    for (int i = 0; i < MAX_MODELS; i++) if (models[i].model == model) m = &models[i];
    if (m) pose_sample(m);
    if (!measuring || !m || (m->tick++ % SAMPLE_STEP)) return;
    gptr j = rd32(model + ((rd32(model) & 0x80) ? 0x14 : 0x0C));
    if (!j) return;
    Box w; memset(&w, 0, sizeof w);
    w.lim = 1e-3f * jscale(j);   /* (a joint scaled to nothing hides what it carries) */
    if (w.lim <= 0.0f) return;
    /* the model's own frame: its place (the feet) and its facing */
    const f32 py = rdf32(model + 0x1C), ry = rdf32(model + 0x28);
    w.px = rdf32(model + 0x18); w.pz = rdf32(model + 0x20); w.c = cosf(ry); w.s = sinf(ry);
    walk(j, &w, 0);
    if (!w.n) return;
    m->s[0][m->n] = w.max[1] - py; m->s[1][m->n] = w.min[1] - py;
    m->s[2][m->n] = w.max[0] - w.min[0]; m->s[3][m->n] = w.max[2] - w.min[2];
    if (++m->n == SAMPLES) {
        colo_log("pokemon scale: measure %08x pkx %u f %.3f scale %.3f top %.3f bottom %.3f x %.3f z %.3f verts %u\n",
                 (u32)model, m->pkx, (double)m->factor, (double)rdf32(model + 0x34), (double)median(m->s[0], SAMPLES),
                 (double)median(m->s[1], SAMPLES), (double)median(m->s[2], SAMPLES), (double)median(m->s[3], SAMPLES), w.n);
        m->n = 0;
    }
}
