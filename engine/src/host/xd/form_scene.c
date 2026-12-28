/* A Pokemon changes its form on the field (the game's Castform change: fightSeqFightEffect's effect 0, used for every form of a
 * later generation too: host/gen6_abilities.inc, gen7_abilities.inc, gen9_battleforms.inc).
 *
 * XD plays two sequences one after the other: 0x81 (powa_change_start) on the old model, a ball of light that grows over it for
 * 1.5 s, and then 0x82 to 0x85 (one a weather) on the new model, whose own ball bursts at 0.83 s. The old model is gone from 0.53 s
 * on and the new one is let in from 3 s on, both drawn for a Castform of 0.3 m: on a Pokemon of another size the ball hides
 * nothing, and for two seconds there is no Pokemon at all.
 *
 * Here both run at once, as big as the larger of the two models needs: the old model stays until the balls are at their biggest,
 * the new one is there from that frame on, so the field always has exactly one of the two. The whole change takes what the second
 * sequence takes (2.3 to 3 s, of which the battle waits 1.5) in place of 4.5 to 5.2 s, which is what the newest games take for it
 * (Sword's ee025 and ee026, Aegislash's: the model changes 2.0 s in, the scene is over at 2.2 s).
 * Two models of very different size (Wishiwashi and its school, 1 to 20) have no shot in common: there each has its own light, and the
 * camera cuts from the old one to the new one while both are covered, as Sword's ee031 and ee031_1 do it. So it is with a Dynamaxed one,
 * whose new model is as large as the old one, and at its place, only once it is the Pokemon's own (host/gen8_dynamax.inc).
 *
 * Hooks: patches/series-xd/921-xd-form-and-faint-scenes.patch: fightSeqFightEffect (colo_form_scene), ModelSequence::GetModelScale
 * (colo_form_scene_scale: how big a sequence's particles are; ParticleEntry::Start: these two files leave the pictures of their
 * particles at one size, which they don't here), generateParticle (colo_form_scene_runs), and the sequences' own model filter and hide/show
 * entries (colo_form_scene_holds: the models are this file's while it runs). Every wait ends by the clock whatever the sequences do.
 * COLO_FORM_SCENE=0: the change as XD has it. COLO_FORM_SCENE_LOG=1: what each change measured. */
#include "colo.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

extern void GSthreadSwitch(void);
extern u32 colo_retrace_count(void);
extern gptr Sequence_LoadWaza(gptr seq, u32 id, u32 kind, u32 flag);
extern void WazaSequence_Start(gptr waza, int camera);
extern s32 WazaSequence_IsActive(gptr waza);
extern s32 wazaSequenceSysIsValidWaza(gptr waza);
extern void battleGridReplacePokemon(gptr old, gptr made);
extern void battleGridUpdate(void);
extern void Sequence_Free(gptr seq);
extern void Sequence_SetVisibility(gptr seq, u32 visible);
extern void Sequence_GetPosition(gptr seq, gptr vec);
extern void Sequence_SetPosition(gptr seq, gptr vec);
extern void Sequence_GetRotation(gptr seq, gptr vec);
extern void Sequence_SetRotation(gptr seq, gptr vec);
extern void fightOutPokemon_SetSequencePtr(gptr out, gptr seq);
extern void colo_gen6_form_model_swapped(gptr out);   /* host/gen9_battleforms.inc: the HUD's face with the new model */
extern f32 colo_model_joint_span(void* model, u32 what);   /* port_src/xd/dmxfx.c (it brings the joints up to date) */
extern u32 GSmodelCenterNull(gptr model);             /* its last joint: the middle of its box, where the ball is */
extern f32 colo_scale_factor(gptr model);             /* host/xd/pokemonscale.c */
extern f32 colo_model_size(gptr model);               /* host/pokemonsize.c: its own size, and how much larger it is as a giant */
extern f32 colo_dynamax_model_scale(gptr model);      /* host/gen8_dynamax.inc: the latter alone */
extern void colo_xd_mega_camera(gptr seq);            /* (patches/series-xd/550-xd-mega-camera.patch: a shot of it at once, held; 0 lets go) */
extern void colo_battle_shot_with(gptr model);        /* host/xd/battleshot.inc: the shot that runs holds this one too */

enum { COVER = 0x81, SEQ_VISIBLE = 0x06, SEQ_KIND = 0x08, SEQ_SIZE = 0x50, SEQ_SECTION = 0x52, SEQ_PARENT = 0x56, SEQ_MODEL = 0x94, JOINTS = 768,
       RETRACES = 60, PATIENCE = 4 * RETRACES };   /* (no wait here is longer than this, whatever happens) */
#define SWAP_AT 0.80f       /* s: both balls are at their biggest, just before the second one bursts (0.8333 s) */
#define COVER_GONE 1.50f    /* s: the first one's light is out */
#define BALL 3.8f           /* the balls' radius at SWAP_AT in the field's units, for a sequence drawn at scale 1 */
#define COVERS 1.1f         /* how much further than the larger model's joints they have to reach (its skin is beyond them) */
#define APART 2.0f          /* models this many times the other's size are filmed one after the other */

static struct { int on; gptr model[2]; f32 cls[2], drawn[2]; } scene;   /* (drawn: how big each one's light is wanted) */

static gptr model_of(gptr seq) { return seq && rd32(seq + SEQ_KIND) == 1 ? rd32(seq + SEQ_MODEL) : 0; }
static int option(const char* name, int otherwise) { const char* v = getenv(name); return v && *v ? atoi(v) : otherwise; }
static f32 number(const char* name, f32 otherwise) { const char* v = getenv(name); return v && *v ? (f32)atof(v) : otherwise; }

/* a model's size class as ModelSequence::GetModelScale has it (SizeScale) */
static f32 class_scale(gptr seq)
{
    switch ((s8)rd8(seq + SEQ_SIZE)) {
    case -2: return 0.5f;
    case -1: return 0.75f;
    case 1: return 1.3333f;
    case 2: return 2.0f;
    case 3: return 3.25f;
    }
    return 1.0f;
}

static int by_size(const void* a, const void* b) { const f32 x = *(const f32*)a, y = *(const f32*)b; return x < y ? -1 : x > y; }
/* how far it reaches from its middle, where the ball of light is, by its joints, less the few that stand far off (places for
 * effects); `mid`: that middle */
static f32 reach_of(gptr model, f32* mid)
{
    static f32 at[3][JOINTS], far[JOINTS];
    gptr stack[64];
    int n = 0, deep = 0;
    if (!(GSmodelCenterNull(model) & 0xFFFF)) return 0.0f;
    colo_model_joint_span(G(model), 1);
    gptr j = rd32(model + ((rd32(model) & 0x80) ? 0x14 : 0x0C));
    for (int guard = 0; j && n < JOINTS && guard < 4 * JOINTS; guard++) {
        for (int k = 0; k < 3; k++) at[k][n] = rdf32(j + 0x50 + 0x10 * (u32)k);
        n++;
        const gptr child = rd32(j + 0x10), next = rd32(j + 0x08);
        if (child) { if (next && deep < 64) stack[deep++] = next; j = child; }
        else j = next ? next : deep ? stack[--deep] : 0;
    }
    if (n < 2 || n >= JOINTS) return 0.0f;
    const int middle = --n;
    for (int k = 0; mid && k < 3; k++) mid[k] = at[k][middle];
    for (int i = 0; i < n; i++) {
        const f32 x = at[0][i] - at[0][middle], y = at[1][i] - at[1][middle], z = at[2][i] - at[2][middle];
        far[i] = sqrtf(x * x + y * y + z * z);
    }
    qsort(far, (size_t)n, sizeof(f32), by_size);
    return far[n - 1 - n / 25];
}

f32 colo_form_reach(gptr model) { return model ? reach_of(model, 0) : 0.0f; }   /* (host/xd/spit_scene.c) */

f32 colo_form_scene_scale(gptr model)
{
    if (scene.on && model) for (int k = 0; k < 2; k++) if (scene.model[k] == model) {
        const f32 own = scene.cls[k] * colo_scale_factor(model);   /* (which a giant's is not: it changes with the model that takes its place) */
        return own > 0.01f && scene.drawn[k] > 0.0f ? scene.drawn[k] / own : 1.0f;
    }
    return 1.0f;
}
u32 colo_form_scene_holds(gptr model)
{
    return scene.on && model && (model == scene.model[0] || model == scene.model[1]);
}
u32 colo_form_scene_runs(void) { return (u32)scene.on; }   /* (generator.cpp: its whirling lights begin at the Pokemon, not at the field's middle) */

/* the shot that runs is one of the old model, which is freed soon: it goes on as it is, of the new one */
static void shot_goes_on(gptr old, gptr is) { if (rd8(old + SEQ_PARENT)) colo_battle_shot_with(is); }

/* until a sequence has played to `until` seconds, or is over, or the clock says so */
static void play_to(gptr waza, f32 until, u32 since)
{
    const u32 last = (u32)(until * RETRACES * 1.5f) + 10;
    while (colo_retrace_count() - since < last && colo_retrace_count() - since < PATIENCE) {
        if (!(wazaSequenceSysIsValidWaza(waza) & 0xFF) || !(WazaSequence_IsActive(waza) & 0xFF) || rdf32(waza) >= until) return;
        GSthreadSwitch();
    }
}

/* The change itself: `made` is the sequence of the new model (fightOutPokemonCreateSequence), `reveal` the weather's second
 * sequence. 1: done, `old` is freed and the Pokemon has `made`; 0: not one for this, the game's own way does it */
u32 colo_form_scene(gptr out, gptr old, gptr made, u32 reveal)
{
    static gptr vec;
    const gptr was = model_of(old), is = model_of(made);
    if (!was || !is || scene.on || !option("COLO_FORM_SCENE", 1)) return 0;
    if (!vec) vec = colo_low_alloc(32);
    if (!vec) return 0;
    const gptr cover = Sequence_LoadWaza(old, COVER, 4, 0), show = Sequence_LoadWaza(made, reveal, 4, 0);
    if (!cover || !show) return 0;

    /* the new one takes the old one's place in the grid (which hides the old one and measures the field anew); the old one goes on
     * standing there until the change. A giant keeps the grid until then: the new one is put where it stands, its light where the
     * giant's is */
    const int giant = colo_dynamax_model_scale(was) > 1.01f;
    f32 mid_a[3] = { 0 }, mid_b[3] = { 0 }, grows = 1.0f;
    Sequence_GetRotation(old, vec + 16);
    if (giant) {
        Sequence_GetPosition(old, vec);
        Sequence_SetPosition(made, vec);
        Sequence_SetRotation(made, vec + 16);
        const f32 own = colo_model_size(is) * colo_scale_factor(is);
        fightOutPokemon_SetSequencePtr(out, made);
        const f32 grown = colo_model_size(is) * colo_scale_factor(is);
        fightOutPokemon_SetSequencePtr(out, old);
        if (own > 0.0f && grown > 0.0f) grows = grown / own;
    } else {
        battleGridReplacePokemon(old, made);
        battleGridUpdate();
        Sequence_GetPosition(made, vec);
        Sequence_SetPosition(old, vec);
        Sequence_SetRotation(old, vec + 16);
    }

    const f32 a = reach_of(was, mid_a), b = grows * reach_of(is, mid_b), most = a > b ? a : b, covers = number("COLO_FORM_SCENE_COVERS", COVERS) / BALL;
    const int apart = a > 0.0f && b > 0.0f && (a > APART * b || b > APART * a), shots = apart || giant;
    if (giant && a > 0.0f && b > 0.0f) {
        for (int k = 0; k < 3; k++) wrf32(vec + 4 * (u32)k, rdf32(vec + 4 * (u32)k) + mid_a[k] - mid_b[k]);
        Sequence_SetPosition(made, vec);
    }
    scene.model[0] = was; scene.cls[0] = class_scale(old); scene.drawn[0] = (apart ? a : most) * covers;
    scene.model[1] = is; scene.cls[1] = class_scale(made); scene.drawn[1] = (apart ? b : most) * covers;
    scene.on = 1;
    /* the camera is the larger one's, or it stands in the face of the other */
    const int old_filmed = a > 1.15f * b;
    if (option("COLO_FORM_SCENE_LOG", 0))
        colo_log("form scene: sequence %x at retrace %u: the old one reaches %.1f from %.0f %.0f %.0f (own scale %.2f), the new one %.1f (%.2f%s), drawn at %.2f and %.2f, camera on the %s\n",
                 reveal, colo_retrace_count(), (double)a, (double)mid_a[0], (double)mid_a[1], (double)mid_a[2], (double)(scene.cls[0] * colo_scale_factor(was)),
                 (double)b, (double)(scene.cls[1] * colo_scale_factor(is)), giant ? ", as a giant" : "", (double)scene.drawn[0], (double)scene.drawn[1], shots ? "old one, then the new one" : old_filmed ? "old one" : "new one");

    const u32 since = colo_retrace_count();
    Sequence_SetVisibility(old, 1);
    WazaSequence_Start(cover, !shots && old_filmed);
    Sequence_SetVisibility(made, 1);   /* (a sequence leaves out what belongs to a Pokemon out of sight as it starts) */
    WazaSequence_Start(show, !shots && !old_filmed);
    Sequence_SetVisibility(made, 0);
    if (shots) colo_xd_mega_camera(old);
    play_to(show, SWAP_AT, since);

    fightOutPokemon_SetSequencePtr(out, made);
    if (giant) { battleGridReplacePokemon(old, made); battleGridUpdate(); }
    Sequence_SetVisibility(old, 0);
    Sequence_SetVisibility(made, 1);
    colo_gen6_form_model_swapped(out);
    if (!shots && old_filmed) shot_goes_on(old, is);
    if (shots) {
        colo_xd_mega_camera(made);
        Sequence_Free(old);   /* (its light with it: the next picture is another shot) */
        play_to(show, COVER_GONE, since);
        colo_xd_mega_camera(0);
    } else {
        play_to(cover, old_filmed ? 9.0f : COVER_GONE, since);
        Sequence_Free(old);
    }
    memset(&scene, 0, sizeof scene);
    return 1;
}

/* A new look without any light (Cramorant's prey): the model made again between two pictures, seen or hidden as the old one is, in the
 * same motion and as far into it; `filmed`: the shot that runs is its own. 0: there was none to make */
u32 colo_form_swap(gptr out, u32 filmed)
{
    extern gptr fightOutPokemon_GetSequencePtr(gptr out);
    extern gptr fightOutPokemonCreateSequence(gptr out, u32 weather, u32 rare);
    extern u32 fightFloorGetNowTenkouDataId(gptr floor, u32 seen);
    extern u32 GSmodelGetAnimIndex(gptr model, gptr index, u32 blend);
    extern f32 GSmodelGetAnimFrame(gptr model);
    extern void GSmodelSetAnimFrame(gptr model, f32 frame);
    extern void Sequence_DoAnimation(gptr seq, s32 section);
    static gptr index;
    const gptr old = out ? fightOutPokemon_GetSequencePtr(out) : 0, was = model_of(old);
    const gptr made = was ? fightOutPokemonCreateSequence(out, fightFloorGetNowTenkouDataId(0, 1) & 0xFF, 0xFFFFFFFFu) : 0, is = model_of(made);
    if (!is) return 0;
    const u32 seen = rd8(old + SEQ_VISIBLE), section = rd8(old + SEQ_SECTION);
    fightOutPokemon_SetSequencePtr(out, made);   /* (first: a giant's place in the grid is its own sequence's) */
    battleGridReplacePokemon(old, made);
    battleGridUpdate();
    Sequence_SetVisibility(made, seen);
    if (!index) index = colo_low_alloc(8);
    if (index) {
        GSmodelGetAnimIndex(was, index, 0);
        const u32 at = rd32(index);
        if (section && section < 17) {   /* (an attack, a flinch: unless the old one is idle again) */
            Sequence_DoAnimation(made, (s32)section);
            GSmodelGetAnimIndex(is, index, 0);
            if (rd32(index) != at) Sequence_DoAnimation(made, 0);
        }
        GSmodelGetAnimIndex(is, index, 0);
        if (rd32(index) == at) GSmodelSetAnimFrame(is, GSmodelGetAnimFrame(was));
    }
    if (filmed) shot_goes_on(old, is);
    Sequence_Free(old);
    if (option("COLO_FORM_SCENE_LOG", 0)) colo_log("form scene: %08x's model made again, %s, retrace %u\n", out, seen ? "in sight" : "out of sight", colo_retrace_count());
    return 1;
}
