/* A giant's own effects, and command 38 of the Max Moves' scripts.
 *
 * As long as a Pokemon is Dynamaxed Sword shows over it the red clouds (host/gen8_dmxcloud.inc) and three particle effects: eg_cmn_G_Storm (a
 * turning veil below the clouds), eg_cmn_G_Thunder (lightning round them) and eg_cmn_G_under_light (light and embers on the floor round its feet).
 * They are the key "giant-aura" of the effect file. Each giant has a run of its own for them behind the moves' (DX_RUNS): the player steps and draws
 * it as any other, without a camera, models or screen effects of its own.
 * Where: the storm and the lightning in the clouds' own frame (the ring's middle; its radius is Sword's 1,000 cm). The light on the floor under the
 * giant, in its own centimetres, times a number each Pokemon has in archive/gpokemon (its field 11, 60 of 100 for most: most likely this light's).
 * When: command 38 (who: 0 the user, 1 the target, 4 itself; parts: 0 all, 1 the clouds, 2 the storm, 4 the lightning, 8 the light; on; at once). The
 * entrance's script has all on as it ends, the return's takes the clouds away at 0 and all at 51, the faint's all at 118, the switch-out's all at 0;
 * and a Max Move takes away what would stand in its shots, and gives it back: dxa_scripts, made from the scripts (parts of both are drawn only for a
 * Pokemon that stands visible in the field, so the shots of one alone show the other's no more than itself).
 * COLO_DYNAMAX_AURA=0: none of the three effects, and command 38 leaves the clouds; COLO_DYNAMAX_STORM=0: no storm. */
#include "gen8_dmxaura_data.inc"      /* dxa_scripts; and dxa_lights: the light's size by national number, where it is not 50 */
enum { DXA_EVENTS = 16, DXA_FADE = 12 };       /* (how long one fades is not in the scripts: 12 steps) */
typedef struct { s16 at; u8 who, parts, on, cut; } DxaEvent;
static struct { int key, n; DxaEvent e[DXA_EVENTS]; } dxa_run[DX_RUNS];                  /* what the script of each run says (key: its number + 1) */
static struct { gptr model; f32 level[4]; u8 run; } dxa_slot[SLOTS];                     /* run: which of DX_AURAS + 1 */
static struct { G8DMon* m; f32 ring[4], floor[3], light, veil, over; u32 tick; u8 away, was; } dxa[DX_AURAS];      /* over: how far the lens is above it in a Max Move's own picture */
static int dxa_key = -2;                       /* (-1 none to be had) */

static f32 dxa_light(u32 national)
{
    int v = 50, n = 0, first = 1;
    for (const char* p = dxa_lights; *p; p++) {
        if (*p >= '0' && *p <= '9') { n = 10 * n + *p - '0'; continue; }
        if (first) { v = n; first = 0; } else if ((u32)n == national) return 0.01f * (f32)v;
        if (*p == ';') first = 1;
        n = 0;
    }
    return 0.01f * 50.0f;
}
static int dxa_on(void) { return !dmh_off("COLO_DYNAMAX_AURA"); }
/* 1: a Max Move's own picture is on, and what hangs over a giant goes in it where the lens is above that (host/gen8_dmxcloud.inc says why) */
static int dmcl_from_above(void)
{
    if (dxh_env("COLO_DYNAMAX_CLOUDS_ABOVE", 0.0f) > 0.5f) return 0;
    for (int r = 0; r < DX_RUNS; r++) if (dxr[r].on && dxr[r].mode == 3 && dxr[r].cam) return 1;
    return 0;
}
static void dxa_learn(int r)
{
    const int key = dxr[r].key;
    char name[40];
    if (dxa_run[r].key == key + 1) return;
    dxa_run[r].key = key + 1; dxa_run[r].n = 0;
    snprintf(name, sizeof name, " %.32s ", (const char*)dxh.keys + DXH_KEY * key);
    for (u32 i = 0; i < sizeof dxa_scripts / sizeof *dxa_scripts; i++) {
        if (!strstr(dxa_scripts[i].keys, name)) continue;
        for (const char* p = dxa_scripts[i].says; *p && dxa_run[r].n < DXA_EVENTS;) {
            int at = 0, who = 0, parts = 0, used = 0;
            char on = 0;
            if (sscanf(p, "%d:%d/%d%c%n", &at, &who, &parts, &on, &used) != 4) break;
            p += used;
            const int cut = *p == '!';
            p += cut;
            while (*p == ' ') p++;
            dxa_run[r].e[dxa_run[r].n++] = (DxaEvent){ (s16)at, (u8)who, (u8)(parts ? parts : 15), on == '+', (u8)cut };
        }
        return;
    }
}
/* the parts of a giant that the Max Moves being played have taken away now; *cut: those that went or came at once */
static u32 dxa_taken(gptr out, u32* cut)
{
    u32 off = 0;
    for (int r = 0; r < DX_RUNS; r++) {
        const DxhRun* x = &dxr[r];
        if (!x->on || x->mode != 3 || !dxa_on()) continue;
        dxa_learn(r);
        const s32 f = (s32)dxh_rw(r, DX_W_FRAME);
        for (int i = 0; i < dxa_run[r].n; i++) {
            const DxaEvent* e = &dxa_run[r].e[i];
            if (f < e->at || (e->who == 1 ? x->tgt : x->out) != out) continue;
            if (e->on) off &= ~(u32)e->parts; else off |= e->parts;
            if (e->cut) *cut |= e->parts; else *cut &= ~(u32)e->parts;
        }
    }
    return off;
}
/* the model that has the three effects round it now, 0: none (its clouds have their own rule: dmcl_frame) */
static gptr dxa_giant(const G8DMon* m)
{
    const u32 now = g8d_now();
    if (m->down) return m->down == 2 && (m->down_switch || (s32)(now - m->down_t0) >= 118) ? 0 : m->down_model;
    if (!m->on || m->cut_on || (s32)(now - m->grow_t0) < G8D_GROW) return 0;
    if (m->ret_on) return (s32)(now - m->ret_t0) < 51 ? m->ret_model : 0;
    return g8d_model_of(m->out);
}
/* how much of a part (0 the clouds, 1 the storm, 2 the lightning, 3 the light) is there now */
static f32 dxa_shown(gptr model, int part)
{
    for (int s = 0; s < SLOTS; s++) if (model && dxa_slot[s].model == model) return dxa_slot[s].level[part];
    return 1.0f;
}
static int dxa_open(void)
{
    DxhRun* x = &dxr[DX_RUNS];
    if (x->block) return 1;
    if (dxa_key == -2) {
        dxa_key = dxa_on() && colo_fx_layer_on() ? dxh_key_index("giant-aura") : -1;
        if (dxa_key >= 0 && !(dxh.blob[DX_RUNS] = colo_low_alloc((dxh_be32(dxh.keys + DXH_KEY * dxa_key + 36) + 31) & ~31u))) dxa_key = -1;
    }
    if (dxa_key < 0) return 0;
    if (dxh_load(DX_RUNS, dxa_key, 0) && x->block) return 1;
    dxa_key = -1;
    return 0;
}
static void dxa_end(int a)
{
    const int r = DX_RUNS + a;
    for (int s = 0; s < SLOTS; s++) if (dxa_slot[s].run == a + 1) dxa_slot[s].run = 0;
    dxa[a].m = 0;
    dxh_w(r, DX_W_ON, 0);
}
static void dxa_start(int a, G8DMon* m)
{
    const int r = DX_RUNS + a;
    const gptr place = dxh_place_key("giant-aura");
    if (!place) { dxa_key = -1; return; }
    memset(G(dxh.stage + 4 * DX_STAGE_WORDS * r), 0, 4 * DX_STAGE_WORDS);
    dxh_w(r, DX_W_BLOB, dxh.blob[DX_RUNS]); dxh_w(r, DX_W_PLACE, place); dxh_w(r, DX_W_PLACE_BASE, dxh.place);
    dxh_w(r, DX_W_MODE, 2); dxh_w(r, DX_W_PICS, (u32)dxr[DX_RUNS].pics); dxh_w(r, DX_W_TSIZE, 63);
    dxh_w(r, DX_W_SEED, g8d_now() * 2654435761u + (u32)r);
    dxh_w(r, DX_W_HDR, 250u | 46u << 12 | 1u << 27 | 1u << 30);         /* (as a move's: dxh_start) */
    dxa[a].m = m;
    {
        const gptr seq = fightOutPokemon_GetSequencePtr(m->out);
        dxa[a].tick = g8d_now(); dxa[a].was = dxa[a].away = seq && !rd8(seq + 6);
    }
    dxa_slot[m - g8.b].run = (u8)(a + 1);
    dxh_w(r, DX_W_ON, 1);
}
/* How far the storm and the lightning stand over the clouds' ring. G-Max Drednaw's clouds lie round its head, under the brim of its hat, and the sheet went through
 * its eyes: a radius of the ring higher it lies over the hat. The clouds stay where its model has them. */
static f32 dxa_lift(const G8DMon* m, gptr model, const f32* ring)
{
    const f32 *b = colo_model_body(model), roof = g8d_roof(0);
    if (!b || b[BODY_CLOUD_JOINT] < 1000.0f || g6m_national(m->out) != 834) return 0.0f;
    return roof > 0.0f ? fmaxf(0.0f, fminf(ring[3], roof - 1.0f - ring[1])) : ring[3];
}
/* where they stand: once a step */
static void dxa_place(int a, const G8DMon* m, gptr model)
{
    const int r = DX_RUNS + a;
    const gptr seq = fightOutPokemon_GetSequencePtr(m->out);
    f32 feet[3] = { 0, 0, 0 }, ring[6];
    if (seq) dxh_pos(seq, feet);
    if (!seq) for (int k = 0; k < 3; k++) feet[k] = rdf32(model + 0x18 + 4 * k);
    const f32 yaw = rdf32(model + 0x28), cm = colo_dynamax_cm(model);
    if (!dmcl_ring(model, ring)) {      /* (its look has no ring: over its head, as wide as most) */
        f32 box[6];
        if (!colo_dynamax_box(model, box)) box[1] = 2300.0f * cm;
        for (int k = 0; k < 3; k++) ring[k] = rdf32(model + 0x18 + 4 * k) + (k == 1 ? box[1] : 0.0f);
        ring[3] = 600.0f * cm;
    }
    for (int k = 0; k < 4; k++) dxa[a].ring[k] = ring[k];
    dxa[a].ring[1] += dxa_lift(m, model, ring);
    for (int k = 0; k < 3; k++) {
        dxa[a].floor[k] = k == 1 ? feet[1] : rdf32(model + 0x18 + 4 * k);
        dxh_f(r, DX_W_FEET + k, dxa[a].floor[k]); dxh_f(r, DX_W_OG + k, dxa[a].floor[k]); dxh_f(r, DX_W_OT + k, dxa[a].floor[k]);
        dxh_f(r, DX_W_EY + k, k == 1 ? 1.0f : 0.0f);
    }
    dxa[a].light = cm * dxa_light(g6m_national(m->out));
    dxh_f(r, DX_W_EZ, sinf(yaw)); dxh_f(r, DX_W_EZ + 1, 0.0f); dxh_f(r, DX_W_EZ + 2, cosf(yaw));
    dxh_f(r, DX_W_EX, cosf(yaw)); dxh_f(r, DX_W_EX + 1, 0.0f); dxh_f(r, DX_W_EX + 2, -sinf(yaw));
    dxh_f(r, DX_W_UG, cm); dxh_f(r, DX_W_UT, cm); dxh_f(r, DX_W_VUNIT, cm);
    dxh_f(r, DX_W_HNOW, 2300.0f * cm); dxh_f(r, DX_W_HFULL, 2300.0f * cm);
    /* (out of the field's sight: so are they, but in the same picture: the models are queued a tick before theirs, and at Max Strike's cut the giant
     * stood one picture without its storm and its light) */
    if (dxa[a].tick != g8d_now()) { dxa[a].tick = g8d_now(); dxa[a].was = dxa[a].away; }
    dxa[a].away = seq && !rd8(seq + 6);
    dxh_w(r, DX_W_HIDE, dxa[a].was);
}
/* (the player's, in dxq_pos_max) the place of a point of the giant of a run, k 0 to 2, and how many of our units a centimetre is there, 3 */
f32 colo_dynamax_aura_at(u32 a, u32 point, u32 k)
{
    if (a >= DX_AURAS || k > 3) return 0.0f;
    if (point == 0) return k < 3 ? dxa[a].floor[k] : dxa[a].light;
    return k < 3 ? dxa[a].ring[k] : 0.001f * dxa[a].ring[3];
}
/* (the player's, as it draws) 1: this giant's storm is drawn before the other players' pictures, for the eye (its height) is below it.
 * COLO_DYNAMAX_STORM_FIRST=0: after them, over all of them, as before */
u32 colo_dynamax_storm_first(u32 a, f32 eye)
{
    return a < DX_AURAS && dxa[a].m && eye < dxa[a].ring[1] && !dmh_off("COLO_DYNAMAX_STORM_FIRST");
}
/* (the player's, as it begins such a run) how many steps its effects are ahead when they are seen for the first time. The entrance's script takes all of them
 * away at 450 and shows them at 1,036, both at once: they have turned for 586 steps by then, and the storm, a layer every 60 steps that each live 400,
 * is whole. The others need no more than their own longest time: the flashes live 16, the shafts of light 200 (all 400 for all of them took 12 thousandths of
 * a second at once). COLO_DYNAMAX_AURA_PAST=0: they begin with nothing after the entrance, as before */
u32 colo_dynamax_aura_past(u32 part) { return dmh_off("COLO_DYNAMAX_AURA_PAST") ? 0 : part == 2 ? 400 : part == 4 ? 40 : 200; }
/* (the player's, as it draws) for the eye, the view's matrix and its lens: the storm is a level sheet, about 2.6 times as wide as the ring of the clouds.
 * Over a low giant it hangs at 50 units. Where the lens stands beside such a one and looks at the other, 130 units away, the sheet began right over the lens: with its
 * middle out of the picture nothing told what it was, a torn violet cloth over the upper half and over the other one's face. So the storm gives way when the lens is
 * near its middle and that one is not in the picture (from three fifths of the way to its left or right edge on, gone at nine tenths), and when another
 * Pokemon is seen through it from beneath; its clouds and its lightning go with it (the lumps alone in the corner told nobody what they were), its light on the
 * floor stays. COLO_DYNAMAX_STORM_VEIL=0: as before */
void colo_dynamax_storm_view(u32 a, const void* matrix, const void* place, f32 fov, f32 aspect)
{
    DcBody b[DC_BODIES];
    f32 view[12], eye[3];       /* (the player's memory is the game's: its numbers stand there as the game writes them) */
    for (int i = 0; i < 12; i++) view[i] = rdf32((gptr)(uintptr_t)matrix + 4 * i);
    for (int i = 0; i < 3; i++) eye[i] = rdf32((gptr)(uintptr_t)place + 4 * i);
    if (a >= DX_AURAS) return;
    dxa[a].veil = dxa[a].over = 0.0f;
    if (!dxa[a].m) return;
    const f32 *c = dxa[a].ring, wide = 2.6f * c[3], dx = eye[0] - c[0], dz = eye[2] - c[2], far = sqrtf(dx * dx + dz * dz), up = (c[1] - eye[1]) / (1.0f + far);
    if (dmcl_from_above()) dxa[a].over = gmm_bound((-up - 0.04f) / 0.12f, 0.0f, 1.0f);       /* (as its clouds: dmxcloud.c) */
    /* (a sheet at little more than the lens's own height lies across the whole picture from farther off than one that hangs high over it) */
    const f32 reach = 2.2f + 1.8f * gmm_bound((0.45f - up) / 0.2f, 0.0f, 1.0f);
    if (!(wide > 1.0f) || far > reach * wide || eye[1] > c[1] || dmh_off("COLO_DYNAMAX_STORM_VEIL")) return;      /* (from above it cannot be seen) */
    const f32 x = view[0] * c[0] + view[1] * c[1] + view[2] * c[2] + view[3], ahead = -(view[8] * c[0] + view[9] * c[1] + view[10] * c[2] + view[11]);
    const f32 half = ahead * tanf(0.5f * 0.01745329252f * gmm_bound(fov, 5.0f, 150.0f)) * aspect, side = half > 0.2f * fabsf(x) ? fabsf(x) / half : 5.0f;
    const f32 near = gmm_bound((reach * wide - far) / (0.7f * wide), 0.0f, 1.0f), out = gmm_bound((side - 0.6f) / 0.3f, 0.0f, 1.0f);
    dxa[a].veil = near * near * (3.0f - 2.0f * near) * out * out * (3.0f - 2.0f * out);
    const f32 in = gmm_bound((1.1f * wide - far) / (0.3f * wide), 0.0f, 1.0f);
    if (in > 0.0f && dxa[a].veil < 1.0f) {
        const gptr own = g8d_model_of(dxa[a].m->out);
        const int n = dc_bodies(b);
        f32 most = 0.0f;
        for (int i = 0; i < n; i++) for (int j = 0; j < 3 && b[i].seen && b[i].model != own; j++) {
            f32 p[3];
            dc_middle(b + i, p);
            p[1] = b[i].feet[1] + (0.95f - 0.2f * j) * b[i].hi[1];
            const f32 t = (c[1] - eye[1]) / (p[1] - eye[1]);
            if (!(t > 0.0f && t < 1.0f)) continue;
            const f32 qx = eye[0] + t * (p[0] - eye[0]) - c[0], qz = eye[2] + t * (p[2] - eye[2]) - c[2];
            most = fmaxf(most, gmm_bound((1.05f * wide - sqrtf(qx * qx + qz * qz)) / (0.3f * wide), 0.0f, 1.0f));
        }
        dxa[a].veil = fmaxf(dxa[a].veil, in * in * (3.0f - 2.0f * in) * most * most * (3.0f - 2.0f * most));
    }
    if (getenv("COLO_DYNAMAX_STORM_LOG")) {
        static u32 told[DX_AURAS];
        if (g8d_now() >= told[a] + 30 || g8d_now() < told[a]) {
            told[a] = g8d_now();
            G8D_LOG("gen8: dynamax: storm %u, %.0f wide, %.0f up, %.0f from the eye (%.0f up), its middle %.2f to the side: %.2f of it gives way\n", a, (double)wide, (double)c[1], (double)far,
                    (double)eye[1], (double)side, (double)dxa[a].veil);
        }
    }
}
/* (dmxcloud.c, as it draws the clouds over a model, for the eye, the view's matrix and its lens) how much of them is there in this picture */
f32 colo_dynamax_cloud_left(gptr model, const void* matrix, const void* place, f32 fov, f32 aspect)
{
    for (u32 a = 0; a < DX_AURAS; a++)
        if (dxa[a].m && g8d_model_of(dxa[a].m->out) == model) { colo_dynamax_storm_view(a, matrix, place, fov, aspect); return 1.0f - dxa[a].veil; }
    return 1.0f;
}
/* (the player's, as it draws) how much of a set is there now: 2 the storm's, 4 the lightning's, 8 the light's */
f32 colo_dynamax_aura_level(u32 a, u32 part)
{
    if (a >= DX_AURAS || !dxa[a].m || (part == 2 && dxh_env("COLO_DYNAMAX_STORM", 1.0f) == 0.0f)) return 0.0f;
    return dxa_slot[dxa[a].m - g8.b].level[part == 2 ? 1 : part == 4 ? 2 : 3] * (part == 2 ? 1.0f - dxa[a].veil : part == 4 ? (1.0f - dxa[a].veil) * (1.0f - dxa[a].over) : 1.0f);
}
/* (the player's) 1: the dark sheet of a Max script goes into the light of its effects, before that is cut at white; COLO_DYNAMAX_SHEET=0: over the
 * finished picture, as before */
u32 colo_max_sheet(void) { return !dmh_off("COLO_DYNAMAX_SHEET"); }
/* (the player's, as it draws: the light of a terrain is a wall behind everyone) how far down the view's axis (the third row of its matrix) the last of
 * the Pokemon and trainers that are to be seen ends; 0: nobody is there */
f32 colo_battle_depth(f32 x, f32 y, f32 z, f32 w)
{
    DcBody b[DC_BODIES];
    const int n = dc_bodies(b);
    f32 far = 0.0f;
    for (int i = 0; i < n; i++)
        for (int j = 0; b[i].seen && j < DC_POINTS; j++) far = fmaxf(far, -(x * b[i].p[j][0] + y * b[i].p[j][1] + z * b[i].p[j][2] + w));
    for (int k = 0; k < 4; k++) {        /* (the grid's rows: a trainer, then its two places) */
        const gptr seq = rd32(0x80478170u + 16 * k), model = seq && rd8(seq + 6) && rd32(seq + 8) == 1 ? rd32(seq + 0x94) : 0;
        if (model) far = fmaxf(far, -(x * rdf32(model + 0x18) + y * rdf32(model + 0x1C) + z * rdf32(model + 0x20) + w) + 4.0f);
    }
    return isfinite(far) ? far : 0.0f;
}
/* once a step; 1 while a giant has its effects */
static int dxa_update(u32 steps)
{
    int any = 0;
    if (!g8_giants) return 0;
    for (int s = 0; s < SLOTS; s++) {
        G8DMon* m = &g8.b[s];
        u32 cut = 0;
        const gptr model = dxa_giant(m);
        const u32 off = model ? dxa_taken(m->out, &cut) : 15u;
        const int fresh = model && !dxa_slot[s].model;
        f32 left = 0.0f;
        if (model) dxa_slot[s].model = model;
        else if (!dxa_slot[s].model) continue;
        for (int p = 0; p < 4; p++) {
            f32* l = &dxa_slot[s].level[p];
            const f32 to = off >> p & 1 ? 0.0f : 1.0f, by = fresh || (cut >> p & 1) ? 1.0f : (f32)steps / (f32)DXA_FADE;
            *l = to > *l ? fminf(to, *l + by) : fmaxf(to, *l - by);
            if (p) left += *l;
        }
        int a = dxa_slot[s].run - 1;
        if (!model && left <= 0.0f) {
            if (a >= 0) dxa_end(a);
            dxa_slot[s].model = 0;
            continue;
        }
        if (a >= 0 && (dxh_rw(DX_RUNS + a, DX_W_DONE) || dxh_rw(DX_RUNS + a, DX_W_FRAME) > 31000u)) { dxa_end(a); any = 1; continue; }   /* (nine minutes: again) */
        for (int i = 0; a < 0 && model && i < DX_AURAS; i++) if (!dxa[i].m && dxa_open()) { a = i; dxa_start(i, m); }
        if (a < 0) continue;
        if (model) dxa_place(a, m, model);
        any = 1;
    }
    return any;
}
static void dxa_reset(void)
{
    DxhRun* x = &dxr[DX_RUNS];
    if (dxh.stage) for (int a = 0; a < DX_AURAS; a++) dxa_end(a);
    memset(dxa_slot, 0, sizeof dxa_slot);
    memset(dxa_run, 0, sizeof dxa_run);
    if (x->block) { GSmemFree(x->block); x->block = 0; }
}
