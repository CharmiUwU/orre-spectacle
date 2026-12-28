/* Gulp Missile's spit: Cramorant draws its neck back and spits its prey at the one that hit it, the prey flies over the field, strikes,
 * the attacker flinches and the prey drops at its feet (host/gen9_battleforms.inc, g9b_spit).
 *
 * After Sword's two scenes for it (ee035_1 the Arrokuda, ee035_2 the Pikachu), which are, in 1/60 s: the user's own motion from 10 on,
 * the prey out of the beak at 73 and the user without it from then on, a picture of the target from 99 on, the prey into it at 118,
 * turned 60 degrees on the way, the flinch, the prey back 300 of the 1,400 units between the two in an arc of 100 from 134 to 156,
 * through the rest of a whole turn. What is here in its place: the second special attack every model of Cramorant has (the neck back,
 * then out; Sword's own motion for the scene, ba50_wideuse01, is in no pack), its release at the motion's own strike mark, and the prey
 * as the Pokemon it is, by the pack's own Arrokuda and the game's Pikachu, in their idle motion. The hit's burst is the game's (0x58,
 * Rough Skin's), started here so that it comes with the prey and not after it.
 *
 * The prey is moved once a picture by colo_spit_step (patches/series-xd/921-xd-form-and-faint-scenes.patch: wazaSequenceSysUpdate), so
 * the battle goes on with the damage while it drops. Every wait ends by the clock.
 * COLO_SPIT_SCENE=0: none of it. COLO_FORM_SCENE_LOG=1: its steps. */
#include "colo.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

extern void GSthreadSwitch(void);
extern u32 colo_retrace_count(void);
extern gptr fightOutPokemon_GetSequencePtr(gptr out);
extern gptr Sequence_LoadPokemon(u32 model, u32 variant, u32 rare);
extern gptr Sequence_LoadWaza(gptr seq, u32 id, u32 kind, u32 flag);
extern void WazaSequence_Start(gptr waza, int camera);
extern void Sequence_DoAnimation(gptr seq, s32 section);
extern void Sequence_SetVisibility(gptr seq, u32 visible);
extern void Sequence_SetPosition(gptr seq, gptr vec);
extern void Sequence_SetRotation(gptr seq, gptr vec);
extern void Sequence_GetScale(gptr seq, gptr vec);
extern void Sequence_SetScale(gptr seq, gptr vec);
extern void Sequence_Free(gptr seq);
extern u32 GSmodelCenterNull(gptr model);
extern void colo_scale_model(gptr model, u32 pkx);
extern f32 colo_model_joint_span(void* model, u32 what);
extern void colo_xd_mega_camera(gptr seq);
extern u32 fightFloor_GetFightType(gptr floor);
extern void fightMenuFightOutPokemonOpenStatusMenu(gptr out, u32 type, u32 wait);
extern void fightMenuFightOutPokemonCloseStatusMenuAnotherMine(gptr floor, gptr out, u32 type, u32 a, u32 b);
extern f32 colo_form_reach(gptr model);   /* host/xd/form_scene.c */
extern int colo_model_box(gptr model, f32* lo, f32* hi);   /* host/xd/modelhull.inc: its real vertices as they stand */

enum { HIT = 0x58, SEQ_VISIBLE = 0x06, SEQ_KIND = 0x08, SEQ_MODEL = 0x94, SEQ_SECTIONS = 0x9C, SECTION = 0xD0,
       SPECIAL = 1, SPECIAL_2 = 12, FLINCH = 8, MOUTH = 1, JOINTS = 768 };
#define TURN 0.017453293f
#define SWAP 6.0f           /* retraces its model without the prey takes to be made */
#define FLIGHT 33.0f        /* from the beak to the one struck */
#define CUT 0.42f           /* how far it has come when the picture changes to that one */
#define STAY 6.0f           /* against it */
#define FALL 27.0f          /* and down */
#define GONE 6.0f           /* the last of them: it is out of sight */

static struct {
    gptr prey, scratch, target;   /* (target: the model it flies at) */
    int struck;
    u32 since;
    f32 from[3], to[3], down[3], arc, yaw, lie, mid[3], size[3];
} spit;

static gptr model_of(gptr seq) { return seq && rd32(seq + SEQ_KIND) == 1 ? rd32(seq + SEQ_MODEL) : 0; }
static int option(const char* name, int otherwise) { const char* v = getenv(name); return v && *v ? atoi(v) : otherwise; }

/* a model's joints where they stand now, in the order its parts are numbered in, the last one the middle of its box */
static f32 joint[JOINTS][3];
static int joints_of(gptr model)
{
    gptr stack[64], j;
    int deep = 0, n = 0;
    if (!(GSmodelCenterNull(model) & 0xFFFF)) return 0;
    colo_model_joint_span(G(model), 1);   /* (brings them up to date) */
    j = rd32(model + ((rd32(model) & 0x80) ? 0x14 : 0x0C));
    for (int guard = 0; j && n < JOINTS && guard < 4 * JOINTS; guard++) {
        for (int k = 0; k < 3; k++) joint[n][k] = rdf32(j + 0x50 + 0x10 * (u32)k);
        if (!isfinite(joint[n][0] + joint[n][1] + joint[n][2])) return 0;
        n++;
        const gptr child = rd32(j + 0x10), next = rd32(j + 0x08);
        if (child) { if (next && deep < 64) stack[deep++] = next; j = child; }
        else j = next ? next : deep ? stack[--deep] : 0;
    }
    return n < JOINTS ? n : 0;
}

/* the prey with its middle at `at`, tipped forward by `tip` */
static void place(const f32* at, f32 tip)
{
    const f32 a = tip + spit.lie, sx = sinf(a), cx = cosf(a), sy = sinf(spit.yaw), cy = cosf(spit.yaw);
    const f32 y = cx * spit.mid[1] - sx * spit.mid[2], z = sx * spit.mid[1] + cx * spit.mid[2];
    const gptr v = spit.scratch;
    wrf32(v, a); wrf32(v + 4, spit.yaw); wrf32(v + 8, 0.0f);
    Sequence_SetRotation(spit.prey, v);
    wrf32(v, at[0] - (cy * spit.mid[0] + sy * z)); wrf32(v + 4, at[1] - y); wrf32(v + 8, at[2] - (cy * z - sy * spit.mid[0]));
    Sequence_SetPosition(spit.prey, v);
}
/* the way to the skin of the one it flies at, as that one stands now (it can still be on its way back from its attack): as far out from
 * its middle as three quarters of its box's half on this side, for bodies are round */
static void aim(void)
{
    const int n = joints_of(spit.target);
    if (!n) return;
    f32 way[3], low[3], high[3], deep = 0.0f;
    memcpy(spit.to, joint[n - 1], sizeof spit.to);
    for (int k = 0; k < 3; k++) way[k] = spit.to[k] - spit.from[k];
    const f32 flat = sqrtf(way[0] * way[0] + way[2] * way[2]), far = flat > 1.0f ? flat : 1.0f;
    if (colo_model_box(spit.target, low, high)) for (int k = 0; k < 3; k += 2) {
        const f32 u = way[k] / far, half = u > 0.0f ? spit.to[k] - low[k] : high[k] - spit.to[k];
        if (fabsf(u) > 0.05f && (deep <= 0.0f || 0.75f * half / fabsf(u) < deep)) deep = 0.75f * half / fabsf(u);
    }
    if (deep <= 0.0f) deep = 0.3f * colo_form_reach(spit.target);
    spit.yaw = atan2f(way[0], way[2]);
    for (int k = 0; k < 3; k += 2) {
        spit.to[k] -= way[k] / far * (deep < 0.5f * far ? deep : 0.5f * far);
        spit.down[k] = spit.to[k] - way[k] * (300.0f / 1400.0f);
    }
    spit.arc = far * (100.0f / 1400.0f);
    spit.down[1] = 1.0f;
}
static void done(void)
{
    if (!spit.prey) return;
    const gptr prey = spit.prey;
    spit.prey = 0;
    Sequence_Free(prey);
    colo_xd_mega_camera(0);
}
/* once a picture, before the sequences go on */
void colo_spit_step(void)
{
    if (!spit.prey) return;
    const f32 t = (f32)(colo_retrace_count() - spit.since);
    f32 at[3];
    if (spit.struck == 0) return;   /* (still in the beak) */
    if (spit.struck == 1) {
        const f32 s = t < FLIGHT ? t / FLIGHT : 1.0f, late = s > 0.6f ? (s - 0.6f) / 0.4f : 0.0f;
        if (t <= FLIGHT) aim();
        for (int k = 0; k < 3; k++) at[k] = spit.from[k] + (spit.to[k] - spit.from[k]) * s;
        at[1] += 4.0f * spit.arc * s * (1.0f - s);
        place(at, 60.0f * TURN * late * late);
        if (t > 4 * FLIGHT) done();     /* (nobody waited for it) */
        return;
    }
    if (t >= STAY + FALL) { done(); return; }
    const f32 s = t > STAY ? (t - STAY) / FALL : 0.0f;
    for (int k = 0; k < 3; k++) at[k] = spit.to[k] + (spit.down[k] - spit.to[k]) * s;
    at[1] = spit.to[1] + (spit.down[1] - spit.to[1]) * s * s + 4.0f * spit.arc * s * (1.0f - s);
    place(at, (60.0f + 300.0f * s) * TURN);
    const f32 left = STAY + FALL - t;
    if (left < GONE) {
        const f32 k = left / GONE;
        wrf32(spit.scratch, spit.size[0] * k); wrf32(spit.scratch + 4, spit.size[1] * k); wrf32(spit.scratch + 8, spit.size[2] * k);
        Sequence_SetScale(spit.prey, spit.scratch);
    }
}
static void until(u32 since, f32 retraces)
{
    while ((f32)(colo_retrace_count() - since) < retraces) GSthreadSwitch();
}
/* until the prey is down: the spitter's own fall is next, and the picture turns to that */
void colo_spit_drops(void)
{
    const u32 now = colo_retrace_count();
    while (spit.prey && (f32)(colo_retrace_count() - now) < 2.0f * (STAY + FALL)) GSthreadSwitch();
}

/* `spitter` and `target` are Pokemon on the field, `prey` the model spat; `spat` makes the spitter the one without it. 1: shown as far
 * as the hit (its burst and the flinch have begun; the prey still drops). 0: nothing has been done */
u32 colo_spit_scene(gptr spitter, gptr target, u32 prey, void (*spat)(gptr))
{
    gptr from = spitter ? fightOutPokemon_GetSequencePtr(spitter) : 0;
    const gptr to = target ? fightOutPokemon_GetSequencePtr(target) : 0;
    gptr a = model_of(from);
    const gptr b = model_of(to);
    if (!a || !b || a == b || !rd8(from + SEQ_VISIBLE) || !rd8(to + SEQ_VISIBLE) || !option("COLO_SPIT_SCENE", 1)) return 0;
    done();
    if (!spit.scratch) spit.scratch = colo_low_alloc(32);
    gptr sections = rd32(from + SEQ_SECTIONS);
    int n = joints_of(b);
    if (!spit.scratch || !sections || !n) return 0;
    memcpy(spit.to, joint[n - 1], sizeof spit.to);

    const gptr made = Sequence_LoadPokemon(prey, 0, 0), body = model_of(made);
    if (!body) { if (made) Sequence_Free(made); return 0; }
    colo_scale_model(body, prey);
    Sequence_SetVisibility(made, 0);
    n = joints_of(body);
    if (!n) { Sequence_Free(made); return 0; }
    memcpy(spit.mid, joint[n - 1], sizeof spit.mid);
    f32 low[3], high[3];
    memcpy(low, spit.mid, sizeof low); memcpy(high, spit.mid, sizeof high);
    for (int i = 0; i < n; i++) for (int k = 0; k < 3; k++) { low[k] = fminf(low[k], joint[i][k]); high[k] = fmaxf(high[k], joint[i][k]); }
    spit.lie = high[1] - low[1] > 1.2f * (high[2] - low[2]) ? 75.0f * TURN : 0.0f;   /* (one that stands upright flies head first) */
    Sequence_GetScale(made, spit.scratch);
    for (int k = 0; k < 3; k++) spit.size[k] = rdf32(spit.scratch + 4 * (u32)k);

    /* the motion: its second special attack if it has one of its own, else the first; released at its strike mark */
    u32 sec = SPECIAL_2;
    const u32 own = rd32(sections + SECTION * SPECIAL_2 + 0x90);
    if (!rd32(sections + SECTION * SPECIAL_2 + 4) || !rd32(sections + SECTION * SPECIAL_2 + 0x8C) || own == rd32(sections + 0x90)) sec = SPECIAL;
    f32 release = rdf32(sections + SECTION * sec + 0x14);
    if (!(release > 0.15f && release < 1.5f)) release = 0.6f;

    spit.prey = made; spit.struck = 0;
    const u32 start = colo_retrace_count();
    spit.since = start;
    colo_xd_mega_camera(from);
    Sequence_DoAnimation(from, (s32)sec);
    until(start, release * 60.0f - SWAP);

    /* the prey is in the beak or in the air, never in both: it flies from the picture on in which the spitter is the one without it */
    if (spat) spat(spitter);
    from = fightOutPokemon_GetSequencePtr(spitter); a = model_of(from);
    sections = a ? rd32(from + SEQ_SECTIONS) : 0;
    if (!sections) { done(); return 0; }

    /* where the beak is, and the way to the one it is spat at */
    const s32 mouth = (s32)rd32(sections + SECTION * sec + 0x4C + 4 * MOUTH);
    const int more = (rd32(a) & 0x20000) ? 1 : 0;   /* (a root the game put over them) */
    n = joints_of(a);
    const int beak = mouth > 0 && mouth + more < n ? mouth + more : n - 1;
    if (n) memcpy(spit.from, joint[beak], sizeof spit.from); else memcpy(spit.from, spit.to, sizeof spit.from);
    spit.target = b;
    aim();
    if (option("COLO_FORM_SCENE_LOG", 0))
        colo_log("spit scene: section %u, out of the beak (joint %d) at %.2f s, %.1f %.1f %.1f to %.1f %.1f %.1f, retrace %u\n", sec, mouth, (double)release,
                 (double)spit.from[0], (double)spit.from[1], (double)spit.from[2], (double)spit.to[0], (double)spit.to[1], (double)spit.to[2], colo_retrace_count());

    spit.since = colo_retrace_count(); spit.struck = 1;
    colo_spit_step();
    Sequence_SetVisibility(made, 1);
    until(spit.since, CUT * FLIGHT);
    colo_xd_mega_camera(to);
    until(spit.since, FLIGHT);

    spit.since = colo_retrace_count(); spit.struck = 2;
    if (option("COLO_FORM_SCENE_LOG", 0))
        colo_log("spit scene: struck at %.1f %.1f %.1f, retrace %u\n", (double)spit.to[0], (double)spit.to[1], (double)spit.to[2], spit.since);
    const gptr burst = Sequence_LoadWaza(to, HIT, 4, 0);
    if (burst) WazaSequence_Start(burst, 0);
    Sequence_DoAnimation(to, FLINCH);
    const u32 type = fightFloor_GetFightType(0) & 0xFF;
    fightMenuFightOutPokemonOpenStatusMenu(target, type, 1);
    fightMenuFightOutPokemonCloseStatusMenuAnotherMine(0, target, type, 0, 1);
    return 1;
}
