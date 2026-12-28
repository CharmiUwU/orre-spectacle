/* A move's particles drawn as their own games draw them: part of dmxfx.c.
 *
 * The packs of Sword, Scarlet and Z-A carry the compiled programs of every emitter. What those programs compute
 * (texture coordinates, turns, billboards, curves, colours, fades, blending) was read from them and compared
 * number by number; this file is that. The
 * pixels are the renderer's part: ext/sms_gx/src/gx_layer.inc, a program of its own in linear light, told what to do by
 * words in the FIFO (colo_fx_layer_*, host/xd/gxfifo.c).
 *
 * A move's keys ("move-...") come here, and every key whose file has the scripts' own commands (header flag 0x100:
 * dx_exact, dx_run_modes). With older files the entrance, the returns, Max and G-Max Moves keep the
 * combiner path of dmxfx.c. COLO_MOVES_FX_LAYER=0: the moves too. */

extern double pow(double x, double y);
extern u32 colo_fx_layer_on(void);
extern void colo_fx_layer_begin(void);
extern void colo_fx_layer_u(u32 word, u32 v);
extern void colo_fx_layer_f(u32 word, f32 v);
extern void colo_fx_layer_send(u32 n);
extern u32 colo_fx_layer_arena(u32 run, u32 need);
extern void colo_fx_layer_static(u32 at, u32 size);
extern void colo_fx_layer_note(u32 what, u32 a, u32 b, u32 c);
extern u32 colo_fx_layer_stamp(void);
extern u32 colo_terrain_shell(void);
extern u32 colo_dynamax_hood(void);
extern u32 colo_dynamax_hall(void);
extern u32 colo_terrain_puff(void);
extern u32 colo_max_sheet(void);
extern u32 colo_dynamax_rims(u32 size);
extern u32 colo_dynamax_sheets(void);
extern u32 colo_dynamax_behind(void);

#define LV(i, k) (4 + 4 * (i) + (k))
enum { LW_QUAD = LV(19, 0), LW_MESH = LV(28, 0), LW_ALL = LV(32, 0), LW_OWN = LV(42, 0) };   /* the words a quad's, a mesh's ... draw reads */
enum { R_FLAGS = 0x0A5, R_CUSTOM_INDEX = 0x0A6, R_OFFSET = 0x2C8, R_SOFT_ON = 0x0A1, R_SOFT_DIST = 0x2EC,
       R_DISTORT = 0x708, R_SQUARE = 0x084, R_SPHERE = 0x096, R_CULL = 0x037, R_PRIM_CBLEND = 0x044,
       R_PRIM_ABLEND = 0x045, R_N_PARAM = 0x052, R_ROT_TYPE = 0x065, R_ADD_SCALE_Y = 0x06F, R_SORT = 0x071,
       R_CUSTOM = 0x09C, R_CUSTOM_SWITCH = 0x0A7, R_CUSTOM_FLAG = 0x02E,
       R_OFFSET_TYPE = 0xBDC, R_BITS2 = 0xBDD, R_BITS3 = 0xBDF };
enum { RF_OPAQUE = 1, RF_TEST = 2, RF_SRGB = 4, RF_UNDRAWN = 32, RF_ONE_RANDOM = 64, RF_NEW = 128 };
#define DXT(a, b, c, d) ((u32)(a) << 24 | (u32)(b) << 16 | (u32)(c) << 8 | (u32)(d))

/* ---- what the record has no room for: the file's EXT section ---- */
static u8* dx_ext_find(u8* p, u32 tag)
{
    u32 guard;
    for (guard = 0; U32(p, 0) && guard < 64; guard++) {
        if (U32(p, 0) == tag) return p + 8;
        p += 8 + 4 * U32(p, 4);
    }
    return 0;
}
static u8* dx_ext(u8* blob, u32 rec, u32 tag)
{
    u32 at = U32(blob, 0x38), off;
    if (!at || rec >= U32(blob, 0x10)) return 0;
    off = U32(blob, at + 4 * rec);
    return off ? dx_ext_find(blob + off, tag) : 0;
}
static u8* dx_ext_next(u8* p, u32 tag) { return dx_ext_find(p + 4 * U32(p, -4), tag); }

/* the world unit of an emitter's own pack in centimetres: Sword's is one, Scarlet's and Z-A's a metre */
static f32 dxl_source(u8* blob, u32 rec, const u8* set)
{
    u8* em = dx_ext(blob, rec, DXT('E', 'M', 'I', 'T'));
    if (em && U32(em, -4) > 39) return F32(em, 4 * 39);
    return set[0] == 'e' && set[1] == 'w' && set[2] == '0' && set[3] >= '0' && set[3] <= '9' && set[4] >= '0' &&
                   set[4] <= '9' && set[5] >= '0' && set[5] <= '9' ? 100.0f : 1.0f;
}
/* the same for the record's lengths: 1 in a file whose records are in centimetres throughout */
static f32 dxl_metre(u8* blob, u32 rec, const u8* set)
{
    return U32(blob, 0x2C) & 0x100 ? 1.0f : dxl_source(blob, rec, set);
}

/* ---- the programs that are not the plain combiner ---- */
/* Which emitter draws with which of them; the programs themselves are in ext/sms_gx/src/gx_layer_programs.inc (both made by builders/move-programs in one run). */
#include "dmxprograms.inc"
enum { DXN_NUMBERS = 1, DXN_PARAM = 2, DXN_PLACE = 4, DXN_WHEN = 8, DXN_NORMAL = 16 };
static u32 dxl_graph, dxl_need, dxl_out, dxl_last;   /* the emitter's: its program (0 the combiner), what that reads, how it blends, and
                                                      * what a custom program of the plain kind does last (bits) */
static f32 dxl_src_unit;            /* world units in one of its pack's own */
static f32 dxl_cm;                  /* the centimetres of that: 1 or 100 */
static f32 dxl_eye, dxl_far;        /* world units a centimetre has that is counted from the eye (dmxshots.inc); the second: never 0 */
static u32 dxl_sways;               /* its vertex program moves every corner of its mesh along the normal, in waves (custom flag 0x800) */
static u32 dxl_melts;               /* its vertex program melts its mesh: red corners sink to the floor (custom flag 0x10 of Sword's form) */
static u32 dxl_metres;              /* its pack counts in metres: Scarlet or Z-A */
static u32 dxl_tiled;               /* the slots whose picture is laid in the pack's units ('EMIT' word 42: bits 0 to 2 along u, 3 to 5 along v) */
static DxfCtx dxl_ctx;              /* its motion, for a particle in closed form */
static u32 dxl_ri;                  /* (the run that is drawn) */
static u32 dxl_known;               /* the renderer's texts are this table's: 1 yes, 2 no (then all are drawn by the plain combiner) */
static u32 dxl_find(u32 id)
{
    u32 lo = 0, hi = sizeof dxl_programs / sizeof dxl_programs[0];
    if (!dxl_known) {
        dxl_known = colo_fx_layer_stamp() == DXL_STAMP ? 1 : 2;
        if (dxl_known == 2) colo_fx_layer_note(9, colo_fx_layer_stamp(), DXL_STAMP, 0);
    }
    if (dxl_known == 2) return 0;
    while (lo < hi) {
        u32 mid = (lo + hi) / 2;
        if (dxl_programs[mid][0] == id) return dxl_programs[mid][1];
        if (dxl_programs[mid][0] < id) lo = mid + 1; else hi = mid;
    }
    return 0;
}
/* does an emitter show the picture behind it, bent or changed? */
static u32 dxl_bends(u8* blob, u32 rec)
{
    u8 *r = dx_rec(blob, rec), *em = dx_ext(blob, rec, DXT('E', 'M', 'I', 'T'));
    const u32 id = em && U32(em, -4) > 41 ? U32(em, 4 * 40) : 0, own = id ? dxl_find(id) : 0;
    return own & 0xFFFF ? own >> 16 >> 6 & 1 : U8(r, R_SHADER_TYPE) == 1;
}
/* Such an emitter shows the picture as it was when its set's turn came: taken anew for the first one of a set in a pass, if anything came to it
 * since. Once a pass was too few: Attack Order's haze laid the picture without the stars of another set over them, solid green patches. Anew for
 * every one was too many: each pane of Reflect bent what the pane before had bent, and of the body behind them a smear was left. No program
 * of the packs says when the source takes it. A frame has at most four (each costs the graphics chip a pass of its own); what comes then
 * shows the last. */
static u32 dxl_again, dxl_shown, dxl_shown_at;    /* its number for the renderer, 0: this one shows none; counted on and on; at this run's beginning */
static u32 dxl_new, dxl_bent;                     /* something else was drawn since the last one; whose that is (its set, and the pass << 16) */
static u32 dxl_signed;   /* the slots whose picture holds signed numbers ('EMIT' word 42, bits 9 to 11) */
static void dxl_program(u8* r, u8* blob, u32 rec, u8* emit, const u8* set)
{
    u32 id = emit && U32(emit, -4) > 41 ? U32(emit, 4 * 40) : 0, flag = U8(r, R_FLAGS) & RF_NEW ? U16(r, R_CUSTOM_FLAG) : 0;
    u32 own = id ? dxl_find(id) : 0, nk;
    u8* K;
    dxl_signed = emit && U32(emit, -4) > 42 ? U32(emit, 4 * 42) >> 9 & 7 : 0;
    dxl_graph = own & 0xFFFF;
    dxl_need = own >> 16 & 0xFF;
    dxl_out = own >> 24;
    dxl_last = 0;
    K = dx_ext(blob, rec, DXT('C', 'S', 'D', 'P'));
    nk = K ? U32(K, -4) : 0;
    dxl_sways = flag == 0x800 && nk > 39 && S16(r, R_MESH) >= 0;
    dxl_melts = flag < 0x100 && flag & 0x10 && nk > 13 && S16(r, R_MESH) >= 0 && dxl_source(blob, rec, set) == 1.0f && F32(K, 48) > 0.0f;
    if (dxl_graph) return;
    if (dxl_sways) dxl_last = 32;                         /* (the camera's axes are sent) */
    if (dxl_source(blob, rec, set) == 100.0f || (U8(r, R_CUSTOM) && !(U8(r, R_FLAGS) & RF_NEW))) dxl_last |= 1;   /* (the later games' programs let nothing below 0 out) */
    if (nk >= 21 && flag < 0x100 && (flag & 0x10) && !dxl_melts) dxl_last |= 4;
    if (flag == 2 && nk >= 3 && dxl_source(blob, rec, set) == 1.0f) dxl_last |= 2;
    else if ((flag == 2 || flag == 0x82) && nk >= 39) dxl_last |= flag & 0x80 ? 24 : 8;
}
/* Four programs (custom flag 8 of Sword's form: the ground and the pillars of Max Ooze, G-Max Malodor, Resonance and Befuddle, Grav
 * Apple's trees) light a picture of directions from a lamp at (0, 100, 100) of the battle's world: over its middle, a little to
 * the user's side. Here is that middle: as far from the one of the two that the emitter is near as the scripts' field has it. */
static void dxl_middle(u8* st, const DxInst* e, f32* o)
{
    const u32 max = dx_max_script(st);
    const f32 home[2] = { max ? 1660.0f : 220.0f, SW(st, DX_W_TSIZE) != 62 ? 220.0f : max ? 1660.0f : 700.0f };
    f32 d[2] = { 0.0f, 0.0f };
    u32 k, who;
    for (k = 0; k < 3; k++) {
        f32 a = e->m[k][3] - SF(st, DX_W_FEET + k), b = e->m[k][3] - SF(st, DX_W_TFEET + k);
        d[0] += a * a; d[1] += b * b;
    }
    who = d[1] < d[0];
    for (k = 0; k < 3; k++) o[k] = SF(st, (who ? DX_W_TFEET : DX_W_FEET) + k) + SF(st, DX_W_EZ + k) * dxl_src_unit * (who ? -home[1] : home[0]);
}
/* what those read besides: the block's numbers, its light or its emitter's place, the scene's sun, the camera's axes (in the
 * pack's world, the scripts': its z is the way from the target to the user, so x and z are the stage's turned round), the param curve */
static void dxl_numbers(DxRun* run, DxInst* e, u8* blob, u32 rec, f32 view[3][4])
{
    static const f32 sun[3] = { 0.3950f, -0.6208f, -0.6772f };   /* (the camera's space) from over the viewer's shoulder, as the move's models have it */
    u8* K = dx_ext(blob, rec, DXT('C', 'S', 'D', 'P'));
    u8* st = dx_stage(dxl_ri);
    static const u32 axis[3] = { DX_W_EX, DX_W_EY, DX_W_EZ };
    u32 nk = K ? U32(K, -4) : 0, i, k;
    const f32* cam[3];
    f32 back[3], ax[3][3], l[3], c[3];
    for (k = 0; k < 3; k++) back[k] = -run->camfwd[k];
    cam[0] = run->camright; cam[1] = run->camup; cam[2] = back;
    for (i = 0; i < 3; i++) for (k = 0; k < 3; k++)
        ax[i][k] = (k == 1 ? 1.0f : -1.0f) * (cam[i][0] * SF(st, axis[k]) + cam[i][1] * SF(st, axis[k] + 1) + cam[i][2] * SF(st, axis[k] + 2));
    if (dxl_graph) {
        u8* r = dx_rec(blob, rec);
        f32 at[3];
        for (i = 0; i < 3; i++) at[i] = e->m[i][3];
        if (U8(r, R_FLAGS) & RF_NEW && U16(r, R_CUSTOM_FLAG) < 0x80 && U16(r, R_CUSTOM_FLAG) & 8 && dxl_cm == 1.0f) dxl_middle(st, e, at);
        for (i = 0; i < 40; i++) colo_fx_layer_f(LV(32, i), i < nk ? F32(K, 4 * i) : 0.0f);
        for (i = 0; i < 3; i++) {
            l[i] = view[i][0] * at[0] + view[i][1] * at[1] + view[i][2] * at[2] + view[i][3];
            c[i] = ax[0][i] * sun[0] + ax[1][i] * sun[1] + ax[2][i] * sun[2];
            colo_fx_layer_f(LV(23, i), c[i]);
        }
    } else {
        colo_fx_layer_f(LV(23, 0), nk > 20 ? F32(K, 80) : 1e9f);
        for (i = 0; i < 3; i++) {
            colo_fx_layer_f(LV(23, 1 + i), nk > 38 ? F32(K, 4 * (36 + i)) : 0.0f);
            colo_fx_layer_f(LV(24, i), nk > 35 ? F32(K, 4 * (32 + i)) * F32(K, 140) : 1.0f);
            c[i] = nk > 2 ? F32(K, 4 * i) : i == 1 ? -1.0f : 0.0f;
        }
        for (i = 0; i < 3; i++) l[i] = dxl_last & 8 ? sun[i] : dx_dot(ax[i], c);
        dx_unit(l);
    }
    for (k = 0; k < 3; k++) {
        colo_fx_layer_f(LV(28, k), l[k]);
        for (i = 0; i < 3; i++) colo_fx_layer_f(LV(29 + i, k), ax[i][k]);
    }
    colo_fx_layer_f(LV(28, 3), dxl_src_unit);
}

/* ---- a run's start ---- */
/* The files hold colours raised to 1 / 2.2 for the combiner, which works on display values. Light adds up in linear
 * light, so back, once, before anything is interpolated. */
static f32 dxl_lin(f32 v) { return v > 0.0f ? (f32)pow((double)v, 2.2) : v < 0.0f ? -(f32)pow((double)-v, 2.2) : 0.0f; }
static f32 dxl_dis(f32 v) { return v > 0.0f ? (f32)pow((double)v, 1.0 / 2.2) : 0.0f; }
static void dxl_lin3(u8* p) { F32(p, 0) = dxl_lin(F32(p, 0)); F32(p, 4) = dxl_lin(F32(p, 4)); F32(p, 8) = dxl_lin(F32(p, 8)); }
static void dxl_linear(u8* blob)
{
    u32 n = U32(blob, 0x10), i, k, c;
    if (U32(blob, 4) & 0x80000000u) return;
    for (i = 0; i < n; i++) {
        u8* r = dx_rec(blob, i);
        dxl_lin3(r + R_COLOR); dxl_lin3(r + R_COLOR + 16);
        dxl_lin3(r + R_EM_COLOR0); dxl_lin3(r + R_EM_COLOR1);
        F32(r, R_COLOR_SCALE) = dxl_lin(F32(r, R_COLOR_SCALE));
        for (c = 0; c < 2; c++) for (k = 0; k < 8; k++) dxl_lin3(r + R_CURVES + 256 * c + 16 * k);
        for (k = 0; k < 8; k++) {
            u8* tr = r + R_ANIM + 144 * k;
            if (F32(tr, 0) == (f32)EA_C0 || F32(tr, 0) == (f32)EA_C1) for (c = 0; c < 8; c++) dxl_lin3(tr + 16 + 16 * c);
        }
    }
    U32(blob, 4) |= 0x80000000u;
}
/* Each mesh as a display list of indices, made once: a particle is then one call. */
enum { DXL_MESHES = 256 };
static u32 dxl_list[DX_STAGES][DXL_MESHES][2];
static u8 dxl_told[DX_STAGES];                            /* (dxl_tell; dxl_start clears it for the auras' stages too) */
static u32 dxl_list_bytes(u8* me)
{
    u32 ni = U32(me, 4) / 3 * 3;
    return (ni * (U32(me, 0x14) ? 10 : 8) + 3 * ((ni + 62999) / 63000) + 31) & ~31u;
}
static u8* dxl_put_indices(u8* blob, u8* me, u8* at)
{
    u32 ni = U32(me, 4) / 3 * 3, nv = U32(me, 0), col = U32(me, 0x14), base = 0, i, k, w = col ? 5 : 4;
    u16* id = (u16*)(blob + U32(me, 16));
    while (base < ni) {
        u32 cnt = ni - base > 63000 ? 63000 : ni - base;
        U8(at, 0) = 0x97; U8(at, 1) = (u8)(cnt >> 8); U8(at, 2) = (u8)cnt;
        at += 3;
        for (i = 0; i < cnt; i++) {
            u32 v = id[base + i];
            if (v >= nv) v = 0;
            for (k = 0; k < w; k++, at += 2) { U8(at, 0) = (u8)(v >> 8); U8(at, 1) = (u8)v; }
        }
        base += cnt;
    }
    return at;
}
static void dxl_start(u32 ri)
{
    u8* st = dx_stage(ri);
    u8* blob = (u8*)SW(st, DX_W_BLOB);
    u32 nm, i, need = 0;
    u8* at;
    for (i = 0; i < DXL_MESHES; i++) dxl_list[ri][i][0] = 0;
    dxl_told[ri] = 0;
    if (!blob || U32(blob, 0) != DXT('M', 'P', 'T', 'C')) return;
    dxl_linear(blob);
    nm = U32(blob, 0x20) < DXL_MESHES ? U32(blob, 0x20) : DXL_MESHES;
    for (i = 0; i < nm; i++) need += dxl_list_bytes(dx_mesh(blob, (s32)i));
    colo_fx_layer_static((u32)blob, U32(blob, 0x30));     /* (its vertices: the renderer keeps what it made of them) */
    at = need ? (u8*)colo_fx_layer_arena(ri, need) : 0;
    if (!at) return;
    for (i = 0; i < nm; i++) {
        u8* me = dx_mesh(blob, (s32)i);
        u32 size = dxl_list_bytes(me);
        u8* end;
        if (!size) continue;
        end = dxl_put_indices(blob, me, at);
        while (end < at + size) *end++ = 0;
        dxl_list[ri][i][0] = (u32)at;
        dxl_list[ri][i][1] = size;
        at += size;
    }
    colo_fx_layer_static((u32)at - need, need);
}

/* ---- a particle: its colours, its size, its fades ---- */
typedef struct { f32 c0[4], c1[4], size[3], strength, fade, more[2]; } DxlLook;   /* (strength, more: the param curve's three) */
static f32 dxl_time(u8* r, DxP* p, u32 c)
{
    f32 per;
    if (!U8(r, R_CURVE_LOOP + c)) return (f32)p->age / (f32)(p->life > 0 ? p->life : 1);
    per = (f32)S32(r, R_CURVE_PERIOD + 4 * c);
    if (per < 1.0f) per = 1.0f;
    return dx_fmod1((f32)p->age / per + (U8(r, R_CURVE_LOOP_RAND + c) ? p->rnd[0] : 0.0f));
}
static f32 dxl_wave(u8* r, DxP* p, u32 k)
{
    f32 cyc = F32(r, R_FLUC_CYCLE + 4 * k), amp = F32(r, R_FLUC_AMP + 4 * k), ph;
    u32 kind = U8(r, R_FLUC + 3);
    if (cyc < 1e-3f) cyc = 1e-3f;
    ph = ((f32)p->age + F32(r, R_FLUC_PHASE + 4 * k)) / cyc + p->rnd[0] * F32(r, R_FLUC_PHASE_RAND + 4 * k);
    if (kind == 16) return dx_abs(1.0f - amp * dx_fmod1(ph));
    if (kind == 32) return dx_abs(1.0f - amp * (dx_fmod1(ph) < 0.5f ? 1.0f : 0.0f));
    return 1.0f - amp * (0.5f + 0.5f * dx_cos(DX_TAU * ph));
}
static f32 dxl_level = 1.0f;                              /* (as a giant's own effects are drawn: how much of the set is there) */
static u8* dxl_track1;                                    /* the track of the alpha 1 (EAA1; the record has no place for it) of the emitter whose looks are asked for, or 0 */
/* A child takes its parent's own size: birth size and curve. The growing in and the shrinking away of the whole emitter and
 * the wobble are put on by the vertex program and belong to the picture. (The parent of 893's hammer grows in from nothing
 * and has its children in that very frame: with the growth in it they stayed at size 0.) */
static u32 dxl_bare;
static void dxl_look(DxInst* e, u8* r, DxP* p, DxlLook* L)
{
    f32 v[3], ec[2][4], cs = F32(r, R_COLOR_SCALE);
    u32 k, c, n;
    for (c = 0; c < 2; c++) {
        f32* o = c ? L->c1 : L->c0;
        u32 typ = U8(r, R_COLOR_TYPE + c);
        n = U8(r, R_N_COLOR_KEYS + c);
        if (typ == 2 && n) dx_curve(r, 2 * c, n, dxl_time(r, p, 2 * c), o, 3);
        else if (typ == 3 && n) {
            u32 i = (u32)(p->rnd[0] * (f32)n);
            f32* kk = (f32*)(r + R_CURVES + 256 * c) + 4 * (i < n ? i : n - 1);
            o[0] = kk[0]; o[1] = kk[1]; o[2] = kk[2];
        } else if (typ == 3 && (U8(r, R_FLAGS) & RF_NEW)) o[0] = o[1] = o[2] = 0.0f;       /* (one of an empty list: 0, not the colour kept beside it) */
        else for (k = 0; k < 3; k++) o[k] = F32(r, R_COLOR + 16 * c + 4 * k);
        n = U8(r, R_N_ALPHA_KEYS + c);
        if (U8(r, R_ALPHA_TYPE + c) == 2 && n) dx_curve(r, 2 * c + 1, n, dxl_time(r, p, 2 * c + 1), &o[3], 1);
        else o[3] = F32(r, R_COLOR + 16 * c + 12);
        for (k = 0; k < 4; k++) ec[c][k] = F32(r, (c ? R_EM_COLOR1 : R_EM_COLOR0) + 4 * k);
    }
    if (dx_anim(r, EA_C0, e->time, v)) for (k = 0; k < 3; k++) ec[0][k] = v[k];
    if (dx_anim(r, EA_C1, e->time, v)) for (k = 0; k < 3; k++) ec[1][k] = v[k];
    if (dx_anim(r, EA_A0, e->time, v)) ec[0][3] = v[0];
    if (dxl_track1 && dxf_track(dxl_track1, e->time, v)) ec[1][3] = v[0];
    if ((U8(r, R_FLAGS) & RF_NEW) && (p->x.took & 2)) for (k = 0; k < 4; k++) { ec[0][k] *= p->x.c0[k]; ec[1][k] *= p->x.c1[k]; }   /* (its parent's) */
    for (k = 0; k < 3; k++) { L->c0[k] *= ec[0][k] * cs; L->c1[k] *= ec[1][k] * cs; }
    L->c0[3] *= ec[0][3];
    L->c1[3] *= ec[1][3];
    L->fade = dx_emitter_alpha(e, r) * (U8(r, R_FLUC) ? dxl_wave(r, p, 0) : 1.0f) * dxl_level;
    L->strength = L->more[0] = L->more[1] = 1.0f;
    if (U8(r, R_SHADER_TYPE) || dxl_graph) {
        n = U8(r, R_N_PARAM);
        {
            extern u32 colo_move_params_hold(void);         /* (host/gen8_dmxfx.inc) */
            const f32 t = (f32)p->age / (f32)(p->life > 0 ? p->life : 1);
            dx_curve(r, 5, n ? n : 1, t, v, 3);
            /* (Past its last key the curve keeps its last value, as every other curve does. The programs themselves know no end: they go through all eight keys and divide by the time from
             * each to the next. In the files the unused keys are 0 at the time 0; left like that it would be 0 divided by 0, and no number at all from the first tick on, so the engine has to fill
             * them when it loads a file. Taken as 0 from the last key on, a body that had grown out of its noise was gone: the boulders of Mountain Gale) */
            if (n > 1 && n < 8 && !colo_move_params_hold() && t >= ((f32*)(r + R_CURVES + 128 * 5))[4 * (n - 1) + 3]) v[0] = v[1] = v[2] = 0.0f;
        }
        L->strength = v[0]; L->more[0] = v[1]; L->more[1] = v[2];
    }
    for (k = 0; k < 3; k++) L->size[k] = p->size[k];
    n = U8(r, R_N_SCALE_KEYS);
    if (n) { dx_curve(r, 4, n, dxl_time(r, p, 4), v, 3); for (k = 0; k < 3; k++) L->size[k] *= v[k]; }
    if (!(U8(r, R_FLAGS) & RF_NEW) && dx_anim(r, EA_SL, e->time, v))          /* (a new file's track: the size at the birth, dxf_make) */
        for (k = 0; k < 3; k++) { f32 b = F32(r, R_SIZE + 4 * k); L->size[k] *= b != 0.0f ? v[k] / b : v[k]; }
    if (dxl_bare) return;                                /* (what follows is the drawing's, not the particle's own size) */
    if (U8(r, R_FADE_IN_SCALE) && S32(r, R_FADE_IN_TIME) > 0) {
        f32 x = (f32)e->time / (f32)S32(r, R_FADE_IN_TIME);
        if (x < 1.0f) for (k = 0; k < 3; k++) L->size[k] *= x;
    }
    if (e->stopped && e->shrinks) {                      /* (told to end: its particles shrink away) */
        s32 ft = S32(r, R_FADE_TIME);
        f32 x = 1.0f - (f32)(e->time - e->stop_time) / (f32)(ft > 0 ? ft : 1);
        for (k = 0; k < 3; k++) L->size[k] *= x > 0.0f ? x : 0.0f;
    }
    if (U8(r, R_FLUC + 1)) {                              /* (the flag for y alone does nothing) */
        f32 m = dxl_wave(r, p, 0);
        L->size[0] *= m;
        if (U8(r, R_FLUC + 2)) L->size[1] *= dxl_wave(r, p, 1);
        else { L->size[1] *= m; L->size[2] *= m; }
    }
}
/* its turn about x, y and z now (all: about the axes too whose turn it does not show) */
static void dxl_angles(u8* r, DxP* p, u32 all, f32* a)
{
    f32 A = (f32)p->age, reg = F32(r, R_ROT_REGIST);
    u32 k, took = (U8(r, R_FLAGS) & RF_NEW) && (p->x.took & 1);
    if (reg != 1.0f) A = (1.0f - (f32)pow((double)reg, (double)A)) / (1.0f - reg);
    for (k = 0; k < 3; k++) {
        f32 birth = took ? p->x.turn[k] : F32(r, R_ROT_INIT + 4 * k), r1 = p->rnd[(k + 1) % 3];
        f32 speed = F32(r, R_ROT_ADD + 4 * k) + F32(r, R_ROT_ADD_RAND + 4 * k) * (p->rnd[k] + r1 - 1.0f);
        if (U8(r, R_ROT_REV_RAND + k) && r1 >= 0.5f) { speed = -speed; birth = -birth; }
        a[k] = all || U8(r, R_ROT_AXES + k) ? birth + F32(r, R_ROT_INIT_RAND + 4 * k) * (p->rnd[k] - 0.5f) + speed * A : 0.0f;
    }
}
/* (dmxfields.inc) what a child can take over from a particle as it is now */
static void dxf_look(DxInst* e, u8* r, u8* blob, DxP* p, f32* t)
{
    f32 cs = F32(r, R_COLOR_SCALE), a[3];
    DxlLook L;
    u32 k;
    dxl_track1 = dxf_word(blob, e->rec, DXFT('E', 'A', 'A', '1'));
    dxl_bare = 1;
    dxl_look(e, r, p, &L);
    dxl_bare = 0;
    dxl_track1 = 0;
    dxl_angles(r, p, 1, a);
    for (k = 0; k < 3; k++) {
        t[k] = L.size[k];
        t[3 + k] = a[k];
        t[6 + k] = cs > 1e-6f ? L.c0[k] / cs : 0.0f;
        t[10 + k] = cs > 1e-6f ? L.c1[k] / cs : 0.0f;
    }
    t[9] = L.c0[3]; t[13] = L.c1[3]; t[14] = cs;
}

/* ---- a slot's texture coordinates ---- */
typedef struct { f32 k[2], T[2], Z[2], cell[2], c, s; u8 flip; } DxlUv;
static void dxl_uv(u8* r, DxP* p, u32 s, DxlUv* o)
{
    static const u8 who[3][5] = {              /* per slot: the randoms of scroll x y, scale x y, turn */
        { 0, 1, 0, 1, 2 }, { 1, 2, 1, 2, 0 }, { 2, 0, 0, 1, 1 } };
    static const u8 inv[3][2] = { { 0, 1 }, { 2, 3 }, { 1, 2 } };
    const f32* u = (const f32*)(r + R_UV + 80 * s);
    u32 one = U8(r, R_FLAGS) & RF_ONE_RANDOM, i = one ? 0 : s, rep = U8(r, R_UV_REPEAT + s), pt = U8(r, R_PAT_TYPE + s), k;
    f32 age = (f32)p->age, w;
    s32 dx = u[16] > 1.0f ? (s32)u[16] : 1;
    o->k[0] = (rep == 1 || rep == 3 ? 2.0f : 1.0f) / (u[16] > 1.0f ? u[16] : 1.0f);
    o->k[1] = (rep == 2 || rep == 3 ? 2.0f : 1.0f) / (u[17] > 1.0f ? u[17] : 1.0f);
    o->flip = 0;
    for (k = 0; k < 2; k++) {
        o->T[k] = u[k] + u[4 + k] * (1.0f - 2.0f * p->rnd[who[i][k]]) + u[2 + k] * age;
        o->Z[k] = u[6 + k] + u[10 + k] * (1.0f + p->rnd[who[i][2 + k]]) + u[8 + k] * age;
        o->cell[k] = 0.0f;
        if (U8(r, R_INV_RAND + 2 * s + k) && p->rnd[inv[s][k]] > 0.5f) o->flip |= (u8)(1 << k);
    }
    w = -(u[12] + u[14] * (1.0f + p->rnd[who[i][4]]) + u[13] * age);
    if (w != 0.0f) { o->c = dx_cos(w); o->s = dx_sin(w); } else { o->c = 1.0f; o->s = 0.0f; }
    if (pt) {
        s32 num = S32(r, R_TEX_PAT_NUM + 4 * s), per = S32(r, R_TEX_PAT_PERIOD + 4 * s), f, ri, idx, c;
        static const f32 mix[3] = { 7.34549f, 1.23456f, 5.83927f };
        f32 rs = p->rnd[one ? 0 : s];
        if (!one && dxl_metres) rs = dx_fmod1(rs * mix[s]);      /* (the later games' programs: another number for every slot) */
        if (pt == 4) num = S32(r, R_TEX_PAT_RAND + 4 * s);
        if (per < 1) per = 1;
        if (num > 0) {
            f = p->age / per;
            ri = (s32)((f32)num * rs);
            idx = pt == 1 ? (s32)((f32)num * age / (f32)(p->life > 0 ? p->life : 1)) : pt == 2 ? (f >= num ? num - 1 : f)
                : pt == 3 ? f + (U8(r, R_PAT_LOOP_RAND + s) ? ri : 0) : ri;
            idx %= num;
            if (idx < 0) idx = 0;
            if (idx > 31) idx = 31;
            c = pt == 4 ? idx : (s32)U8(r, R_TEX_PAT_TABLE + 32 * s + idx);
            o->cell[0] = (f32)(c % dx);
            o->cell[1] = (f32)(c / dx);
        }
    }
}
/* a card's corner (-0.5 .. 0.5, y up) */
static void dxl_card_uv(const DxlUv* o, f32 x, f32 y, f32* uv)
{
    f32 qx, qy;
    if (o->flip & 1) x = -x;
    if (o->flip & 2) y = -y;
    qx = x * o->c - y * o->s;
    qy = -(x * o->s + y * o->c);
    uv[0] = (qx + 0.5f) * o->k[0] + qx * (o->Z[0] - 1.0f) + o->cell[0] * o->k[0] - o->T[0];
    uv[1] = (qy + 0.5f) * o->k[1] + qy * (o->Z[1] - 1.0f) + o->cell[1] * o->k[1] - o->T[1];
}
/* a corner's coordinates by the law of the meshes (0 .. 1, y down; a turned picture turns the other way round) */
static void dxl_cut_uv(const DxlUv* o, f32 x, f32 y, f32* uv)
{
    f32 qx = (o->flip & 1 ? 1.0f - x : x) * o->k[0] - 0.5f, qy = (o->flip & 2 ? 1.0f - y : y) * o->k[1] - 0.5f;
    uv[0] = (qx * o->c - qy * o->s) * o->Z[0] + 0.5f + o->cell[0] * o->k[0] - o->T[0];
    uv[1] = (qx * o->s + qy * o->c) * o->Z[1] + 0.5f + o->cell[1] * o->k[1] - o->T[1];
}
/* a mesh's coordinates: two rows for the vertex program */
static void dxl_mesh_uv(const DxlUv* o, u32 s, u32 second, const f32* size)
{
    f32 fx = o->flip & 1 ? -1.0f : 1.0f, fy = o->flip & 2 ? -1.0f : 1.0f;
    f32 ax = o->k[0] * fx, ay = o->k[1] * fy;
    f32 bx = (o->flip & 1 ? o->k[0] : 0.0f) - 0.5f, by = (o->flip & 2 ? o->k[1] : 0.0f) - 0.5f;
    u32 w = LV(10 + 2 * s, 0);
    if (dxl_tiled >> s & 1) ax *= size[0];
    if (dxl_tiled >> s & 8) ay *= size[1];
    colo_fx_layer_f(w + 0, o->Z[0] * o->c * ax);
    colo_fx_layer_f(w + 1, -o->Z[0] * o->s * ay);
    colo_fx_layer_f(w + 2, o->Z[0] * (o->c * bx - o->s * by) + 0.5f + o->cell[0] * o->k[0] - o->T[0]);
    colo_fx_layer_f(w + 3, second ? 1.0f : 0.0f);
    colo_fx_layer_f(w + 4, o->Z[1] * o->s * ax);
    colo_fx_layer_f(w + 5, o->Z[1] * o->c * ay);
    colo_fx_layer_f(w + 6, o->Z[1] * (o->s * bx + o->c * by) + 0.5f + o->cell[1] * o->k[1] - o->T[1]);
}

/* ---- where a particle stands and how it lies ---- */
/* in the camera's space: its centre; its axes (columns) times its size; its stretch along its way (0: none) */
/* size: its size in the pack's own units, before the camera's limits */
typedef struct { f32 c[3], m[3][3], off, way[3], stretch, size[3]; } DxlFrame;
static void dxl_turn(u32 type, const f32* a, f32 T[3][3])
{
    f32 cx = dx_cos(a[0]), sx = dx_sin(a[0]), cy = dx_cos(a[1]), sy = dx_sin(a[1]), cz = dx_cos(a[2]), sz = dx_sin(a[2]);
    if (type == 5) { dx_euler(a[0], a[1], a[2], T); return; }                       /* Rz Ry Rx */
    if (type == 6) {                                                              /* Ry Rx Rz */
        T[0][0] = cy * cz + sy * sx * sz; T[0][1] = sy * sx * cz - cy * sz; T[0][2] = sy * cx;
        T[1][0] = cx * sz;                T[1][1] = cx * cz;                T[1][2] = -sx;
        T[2][0] = cy * sx * sz - sy * cz; T[2][1] = sy * sz + cy * sx * cz; T[2][2] = cy * cx;
        return;
    }
    T[0][0] = cz * cy;                T[0][1] = -sz;     T[0][2] = cz * sy;       /* Rx Rz Ry */
    T[1][0] = cx * sz * cy + sx * sy; T[1][1] = cx * cz; T[1][2] = cx * sz * sy - sx * cy;
    T[2][0] = sx * sz * cy - cx * sy; T[2][1] = sx * cz; T[2][2] = sx * sz * sy + cx * cy;
}
static void dxl_mul3(f32 a[3][3], f32 b[3][3], f32 o[3][3])
{
    f32 t[3][3];
    u32 i, j;
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) t[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j];
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) o[i][j] = t[i][j];
}
static void dxl_axes(f32 B[3][3], const f32* x, const f32* y, const f32* z)
{
    u32 k;
    for (k = 0; k < 3; k++) { B[k][0] = x[k]; B[k][1] = y[k]; B[k][2] = z[k]; }
}
/* the way a card lies and stretches along, in the world: its last step; in closed form the next one, or (if it lies along it, too),
 * while it hardly moves, the whole way since its birth */
static void dxl_way(DxInst* e, DxP* p, u32 closed, u32 lies, f32 fm[3][4], f32* q)
{
    f32 v[3], g[3];
    u32 k;
    for (k = 0; k < 3; k++) v[k] = closed ? p->vel[k] : p->pos[k] - p->last[k];
    dx_xdir(fm, v, q);
    if (closed && lies && dx_len(q) < 0.0010001f * dxl_src_unit) {
        dxf_pull(&dxl_ctx, e, p, g);
        dxf_way(&dxl_ctx, p->x.vel0, g, (f32)p->age + 1.0f, v);
        dx_xdir(fm, v, q);
    }
}
/* COLO_FX_TRACE: what the drawing makes of an emitter's first particle, in the log */
extern u32 colo_fx_trace(u32 set, u32 name, u32 frame, u32 n);
extern void colo_fx_trace_f(u32 k, f32 v);
extern void colo_fx_trace_end(void);
/* How large a particle is: its own size and curve times the SET's scale, axis by axis (a mesh is scaled in its own axes, before
 * any turn). The emitter's scale (info.scale, its EAES track) and its parent's do not count: they spread places, speeds and ways.
 * [deduced from the packs] ew807: the fire (r 6.5, its shape's track x 50, its size's track 50 to 80 cm) and the haze in the same ring
 * (r 6.5, its emitter's track x 50, its size's track 50 to 90 cm), and the glow both let fall is 100 cm; ew666's stars would lie nine
 * times as wide as high; the slashes of 400 404 421 533 718 (60 x 170 cm) have .1 there; twelve emitters have 0, all of them single points;
 * eg774's pillars (parent 5) would be five times those that take over from them. By axis: ew669_beam2, turned 90 degrees, ends with the
 * set at (.05, 1, .05): a line, not a stump. */
static f32 dxl_scale(DxRun* run, const DxInst* e, u32 k)
{
    f32 (*m)[4] = run->set[e->set].m;
    return dx_sqrt(m[0][k] * m[0][k] + m[1][k] * m[1][k] + m[2][k] * m[2][k]);
}
static u32 dxl_traced;
static u32 dxl_frame(DxRun* run, DxInst* e, u8* r, u8* emit, DxP* p, DxlLook* L, f32 view[3][4], f32 unit, DxlFrame* o)
{
    u32 bb = U8(r, R_BILLBOARD), follow = U8(r, R_FOLLOW), type = U8(r, R_ROT_TYPE), i, j, k;
    f32 fm[3][4], wp[3], s[3], B[3][3], T[3][3], M[3][3], off = 0.0f, grow = 1.0f, far, d;
    u32 okind = F32(r, R_OFFSET) != 0.0f ? U8(r, R_OFFSET_TYPE) : 2, closed = emit && U32(emit, 4 * 10) == 1;
    u32 turned = (type || (U8(r, R_FLAGS) & RF_NEW)) && (U8(r, R_ROT_AXES) || U8(r, R_ROT_AXES + 1) || U8(r, R_ROT_AXES + 2));   /* (type 0 turns like 4) */
    for (i = 0; i < 3; i++) for (j = 0; j < 4; j++) fm[i][j] = p->has_bm && follow && (follow == 1 || j < 3) ? p->bm[i][j] : e->m[i][j];
    dx_xform(fm, p->pos, wp);
    for (k = 0; k < 3; k++) s[k] = L->size[k];
    if (run->set[e->set].slim > 0.0f) {                   /* (a beam: its places are spread along it, its emitters' sizes are not) */
        f32 z[3], c[3];
        for (i = 0; i < 3; i++) z[i] = run->set[e->set].m[i][2];
        dx_unit(z);
        for (k = 0; k < 3; k++) {
            f32 a;
            for (i = 0; i < 3; i++) c[i] = e->m[i][k];
            a = (c[0] * z[0] + c[1] * z[1] + c[2] * z[2]) * (run->set[e->set].slim - 1.0f);
            for (i = 0; i < 3; i++) c[i] += z[i] * a;
            s[k] *= dx_len(c);
        }
    } else for (k = 0; k < 3; k++) s[k] *= dxl_scale(run, e, k);
    for (k = 0; k < 3; k++) o->size[k] = s[k] / (dxl_src_unit > 0.0f ? dxl_src_unit : 1.0f);
    if (okind != 2) off = F32(r, R_OFFSET) * ((U8(r, R_BITS2) & 64) && okind == 0 ? s[0] : unit);
    if (emit && (U8(r, R_BITS2) & 48)) {                  /* nearer than the first it grows no more on the screen, farther than the second it shrinks no more */
        f32 lo = F32(emit, 4 * 25) * dxl_far, hi = F32(emit, 4 * 26) * dxl_far, v[3];
        for (k = 0; k < 3; k++) v[k] = run->campos[k] - wp[k];
        d = dx_len(v);
        if (okind == 1 || okind == 3) d = dx_abs(d - off);      /* (from where its offset puts it) */
        if ((U8(r, R_BITS2) & 16) && lo > 0.0f && d <= lo) grow = d / lo;
        else if ((U8(r, R_BITS2) & 32) && hi > 0.0f && d > hi) grow = d / hi;
        for (k = 0; k < 3; k++) s[k] *= grow;
    }
    if (bb == 3 || bb == 4) {
        for (k = 0; k < 3; k++) {
            d = dx_sqrt(fm[0][k] * fm[0][k] + fm[1][k] * fm[1][k] + fm[2][k] * fm[2][k]);
            for (i = 0; i < 3; i++) B[i][k] = d > 1e-9f ? fm[i][k] / d : 0.0f;
        }
    } else if (bb == 0 || bb > 7) {
        for (k = 0; k < 3; k++) { B[k][0] = run->camright[k]; B[k][1] = run->camup[k]; B[k][2] = -run->camfwd[k]; }
    } else {
        f32 x[3], y[3], z[3], eye[3], back[3];
        for (k = 0; k < 3; k++) { eye[k] = run->campos[k] - wp[k]; back[k] = -run->camfwd[k]; y[k] = k == 1 ? 1.0f : 0.0f; }
        if (bb == 1) {
            for (k = 0; k < 3; k++) z[k] = eye[k];
            dx_unit(z);
            dx_cross(run->camup, z, x); dx_unit(x);
            dx_cross(z, x, y);
        } else {
            if (bb == 5 || bb == 6) {
                dxl_way(e, p, closed, 1, fm, y);
                if (dx_len(y) < 1e-7f) dx_xdir(fm, p->vel, y);
                if (dx_len(y) > 1e-9f) dx_unit(y); else for (k = 0; k < 3; k++) y[k] = k == 2 ? 1.0f : 0.0f;
            }
            if (bb == 6) {
                f32 ey[3], ez[3];
                for (k = 0; k < 3; k++) { ey[k] = fm[k][1]; ez[k] = fm[k][2]; }
                dx_unit(ey); dx_unit(ez);
                dx_cross(y, ey, x);
                if (dx_len(x) < 1e-5f) { for (k = 0; k < 3; k++) ey[k] += 0.001f * ez[k]; dx_cross(y, ey, x); }   /* (along that very axis: it is tilted a hair) */
            }
            else dx_cross(y, bb == 2 ? eye : back, x);
            if (dx_len(x) < 1e-6f) for (k = 0; k < 3; k++) x[k] = run->camright[k];
            dx_unit(x);
            dx_cross(x, y, z);
        }
        dxl_axes(B, x, y, z);
    }
    if (turned) {
        f32 a[3];
        dxl_angles(r, p, 0, a);
        dxl_turn(type, a, T);
    } else for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) T[i][j] = i == j ? 1.0f : 0.0f;
    if (bb == 4) for (i = 0; i < 3; i++) { f32 t = T[i][1]; T[i][1] = -T[i][2]; T[i][2] = t; }    /* (laid flat before the turn) */
    if (bb == 2 || bb == 7) dxl_mul3(T, B, M); else dxl_mul3(B, T, M);
    for (i = 0; i < 3; i++) {
        o->c[i] = view[i][0] * wp[0] + view[i][1] * wp[1] + view[i][2] * wp[2] + view[i][3];
        for (k = 0; k < 3; k++) o->m[i][k] = (view[i][0] * M[0][k] + view[i][1] * M[1][k] + view[i][2] * M[2][k]) * s[k];
    }
    if (dxl_traced) {
        dxl_traced = 0;
        colo_fx_trace_f(0, (f32)p->age); colo_fx_trace_f(1, (f32)p->life);
        for (k = 0; k < 3; k++) {
            colo_fx_trace_f(2 + k, wp[k]); colo_fx_trace_f(5 + k, s[k]);
            for (i = 0; i < 3; i++) colo_fx_trace_f(8 + 3 * k + i, M[i][k]);
        }
        for (k = 0; k < 4; k++) { colo_fx_trace_f(17 + k, L->c0[k]); colo_fx_trace_f(21 + k, L->c1[k]); }
        colo_fx_trace_f(25, L->strength); colo_fx_trace_f(26, L->fade); colo_fx_trace_f(27, unit); colo_fx_trace_f(28, dx_len(o->c));
        colo_fx_trace_end();
    }
    /* longer along its way, by its speed */
    o->stretch = 0.0f;
    if (U8(r, R_ADD_SCALE_Y) && F32(r, R_ADD_VEL_TO_SCALE) != 0.0f) {
        f32 q[3];
        dxl_way(e, p, closed, bb == 5 || bb == 6, fm, q);
        for (i = 0; i < 3; i++) o->way[i] = view[i][0] * q[0] + view[i][1] * q[1] + view[i][2] * q[2];
        o->stretch = dx_len(o->way) * F32(r, R_ADD_VEL_TO_SCALE) * grow;
        dx_unit(o->way);
    }
    /* the offset: 1 the whole particle nearer the eye; 0 and 3 only for the depth test (o->off), a size of it (bit 64) or a length */
    d = dx_len(o->c);
    far = okind != 2 && d > 1e-6f ? -o->c[2] * off / d : 0.0f;
    if (okind == 0 && off - o->c[2] > 1e-6f) far = -o->c[2] * off / (off - o->c[2]);   /* (the program's own way, on the depth) */
    if (okind == 1 || (okind == 3 && (U8(r, R_BITS2) & 48))) {
        if (d > 1e-6f) for (k = 0; k < 3; k++) o->c[k] *= 1.0f - off / d;
        off = far = 0.0f;
    }
    far = -o->c[2] - far;                                 /* (how far its centre stands, as the depth test has it) */
    o->off = off;
    /* the fades by distance: along the view axis, at its centre */
    if (U8(r, R_NEAR_ON)) {
        f32 lo = F32(r, R_NEAR_ALPHA) * dxl_eye, hi = F32(r, R_NEAR_ALPHA + 4) * dxl_eye;
        L->fade *= dx_clamp01((far - lo) / (dx_abs(hi - lo) > 1e-6f ? hi - lo : 1e-6f));
    }
    if (U8(r, R_FAR_ON)) {
        f32 lo = F32(r, R_FAR_ALPHA) * dxl_eye, hi = F32(r, R_FAR_ALPHA + 4) * dxl_eye;
        L->fade *= 1.0f - dx_clamp01((far - lo) / (dx_abs(hi - lo) > 1e-6f ? hi - lo : 1e-6f));
    }
    return 1;
}

/* ---- the layer's state ---- */
static u32 dxl_kind, dxl_open, dxl_bytes;
/* the vertices' shape: 0 the combiner path's, 1 cards, 2 cards with a normal, 3 a mesh, 4 a mesh with colours */
static void dxl_desc(u32 kind)
{
    u32 card = kind == 1 || kind == 2, mesh = kind >= 3, k;
    if (kind == dxl_kind) return;
    GXSetVtxDesc(9, mesh ? 3 : 1);
    GXSetVtxDesc(10, mesh ? 3 : kind == 2 ? 1 : 0);
    GXSetVtxDesc(11, kind == 4 ? 3 : kind == 0 ? 1 : 0);
    GXSetVtxDesc(12, kind == 0 ? 1 : 0);
    GXSetVtxDesc(13, mesh ? 3 : 1);
    GXSetVtxDesc(14, mesh ? 3 : 1);
    GXSetVtxDesc(15, mesh ? 0 : 1);
    for (k = 16; k <= 20; k++) GXSetVtxDesc((s32)k, card ? 1 : 0);
    dxl_kind = kind;
}
static void dxl_begin(void)
{
    u32 k;
    GXSetVtxAttrFmt(7, 10, 0, 4, 0);
    for (k = 16; k <= 20; k++) GXSetVtxAttrFmt(7, (s32)k, 1, 4, 0);
    colo_fx_layer_begin();
    dxl_again = 0; dxl_shown_at = dxl_shown; dxl_new = 1; dxl_bent = 0xFFFFFFFFu;
    dxl_kind = 0;
    dxl_open = 0;
    dxl_bytes = 0;
}
/* back to the combiner path */
static void dxl_leave(void)
{
    if (dxl_open) {
        colo_fx_layer_u(0, 0);
        colo_fx_layer_send(1);
        GXSetCullMode(0);
        dxl_open = 0;
    }
    dxl_desc(0);
}
/* The dark sheet of a Max script (c197: black, 51 of 100, from its beginning until after the strike) lies over a picture that still holds its light past
 * white in Sword. Here it came over the finished one, cut at white: every white was a flat grey of 184 (Cannonade, Hydrosnipe, Drum Solo, Starfall: 24
 * scripts). So it is the last draw of the layer, black over linear light: what is not brighter than white comes out as it did (.49 of its light, .72 of
 * its value), what is stays white. (Nothing of the run drawn in the layer now: over the picture, dm_draw_front.) */
static void dxl_sheet(u32 ri, DxRun* run)
{
    static const f32 at[4][2] = { { -40.0f, 40.0f }, { -40.0f, -40.0f }, { 40.0f, -40.0f }, { 40.0f, 40.0f } };
    DmScreen S;
    f32 u, a;
    u32 k, i;
    if (!dxl_open || !dm_key(ri) || !colo_max_sheet()) return;
    dm_screen(ri, run->frame - 1, &S);
    if (!S.sheet || S.fade[3] <= 0.004f) return;
    u = dx_clamp01(S.fade[3]);
    a = 1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u * (0.2f + u * (0.08f + 0.048f * u)));     /* (1 - u to the power of 2.2) */
    colo_fx_layer_u(0, 1);
    colo_fx_layer_u(2, 0);
    for (k = 0; k < 4; k++) {
        colo_fx_layer_f(LV(0, k), k == 1 ? 8.0f : 0.0f);                                       /* over, no depth test, no picture */
        colo_fx_layer_f(LV(1, k), 0.0f);
        colo_fx_layer_f(LV(5, k), 0.0f);
        colo_fx_layer_f(LV(7, k), 0.0f);
    }
    colo_fx_layer_f(LV(6, 3), 0.0f); colo_fx_layer_f(LV(8, 3), 0.0f); colo_fx_layer_f(LV(9, 2), 0.0f); colo_fx_layer_f(LV(18, 3), 0.0f);
    GXSetCullMode(0);
    dxl_desc(1);
    colo_fx_layer_send(LW_QUAD);
    GXBegin(0x80, 7, 4);
    for (i = 0; i < 4; i++) {
        GXPosition3f32(at[i][0], at[i][1], -10.0f);
        for (k = 0; k < 4; k++) GXTexCoord2f32(0.0f, 0.0f);
        GXTexCoord2f32(0.0f, a);
        GXTexCoord2f32(0.0f, 0.0f); GXTexCoord2f32(0.0f, 1.0f);
        GXTexCoord2f32(0.0f, 1.0f);
    }
    GXEnd();
    dm_sheet_laid[ri] = 1;
}
static void dxl_textures(u8* r, u8* blob, u8* tex[3], u32 shader)
{
    DxTexObj obj;
    u32 s, fl = U8(r, R_FLAGS), has = 0;
    for (s = 0; s < 3; s++) {
        u32 how = 0;
        if (tex[s]) {
            GXInitTexObj(&obj, (u8*)blob + U32(tex[s], 8), U16(tex[s], 0), U16(tex[s], 2), U8(tex[s], 4),
                         dx_wrap(U8(r, R_WRAP + 2 * s)), dx_wrap(U8(r, R_WRAP + 2 * s + 1)), 0);
            GXInitTexObjLOD(&obj, 1, 1, 0.0f, 0.0f, 0.0f, 0, 0, 0);
            GXLoadTexObj(&obj, s);
            has |= 1u << s;
            if (fl & RF_NEW) how = (fl & (RF_SRGB << s) ? 1 : 0) + (U8(r, R_SQUARE + s) ? 2 : 0);
            else if (U8(r, R_SQUARE + s)) how = 2;
            else how = !U8(r, R_TEX_GAMMA + s) && U8(r, R_COLOR_PROC) && U8(r, R_TEX_CIN + s) != 1 ? 1 : 0;
            if (dxl_signed >> s & 1) how = 4;     /* (its red and green are numbers from -1 to 1) */
        }
        colo_fx_layer_f(LV(5, s), (f32)how);
        colo_fx_layer_f(LV(6, s), U8(r, R_BITS3) & (32u << s) ? 2.0f : 12.0f);
    }
    colo_fx_layer_f(LV(0, 3), (f32)has);
}
/* The light of a terrain that begins (the battle's common effects; sets ee050 to ee053): two shells, "pri_corn_...", that grow from the field's middle
 * to 28 m in two seconds. Sword's giants stand 16.6 m from there, its stands farther away than the shells: they are a wall of light right behind
 * everyone, and nothing of the stadium cuts them but the floor. Our arenas are smaller and shaped otherwise: roofs, walls and rocks cut the shells in
 * hard edges, the light showed in boards through the gaps between far columns, and the last one stood there for a second and a half after the
 * terrain's text. So they count as a wall just behind the last of the Pokemon and trainers (never farther than they are), soft over the next units,
 * whatever stands there; and they are gone by tick 78 of the key (the text: 5 to about 60). The rest of the effect is the script's. */
enum { DXL_SHELL_FULL = 44, DXL_SHELL_GONE = 78 };
#define DXL_SHELL_SOFT 40.0f                               /* (units behind that wall) */
extern f32 colo_battle_depth(f32 x, f32 y, f32 z, f32 w);  /* host/gen8_dmxaura.inc */
static u32 dxl_shell;                                    /* the emitter that is drawn is one of these */
/* The same effects' cards that face the lens (puffs, flashes, bolts) are thrown over the whole field, and so right before our lens, which stands lower and
 * nearer than Sword's: the floor cut them in a straight line across the whole picture. They end softly over this many units before what they meet. */
#define DXL_PUFF_SOFT 4.0f
static u32 dxl_puff;                                     /* the emitter that is drawn is one of these */
static u32 dxl_room;                                     /* ... is the black hall round a Max Move's target (dxl_hall) */
static u32 dxl_is_hall(const u8* set) { return dx_prefix(set, "ew463_BG") && colo_dynamax_hall(); }
static f32 dxl_behind;                                   /* ... and how far away that wall is, 0: nobody is there */
/* the farthest corner of a mesh, along the view's axis */
static f32 dxl_far_side(const u8* vb, u32 n, const DxlFrame* f)
{
    f32 far = 0.0f;
    u32 i;
    for (i = 0; i < n; i++, vb += 40) {
        const f32 d = -(f->m[2][0] * F32(vb, 0) + f->m[2][1] * F32(vb, 4) + f->m[2][2] * F32(vb, 8) + f->c[2]);
        if (d > far) far = d;
    }
    return far;
}
static u32 dxl_is_shell(const u8* set, const u8* r);
static u32 dxl_shell_now(u32 ri)                         /* 1 while that light is in this run */
{
    DxRun* run = &dx_w()->run[ri];
    u8 *st = dx_stage(ri), *blob = (u8*)SW(st, DX_W_BLOB);
    u32 i;
    if (!blob || run->frame >= DXL_SHELL_GONE || !colo_fx_layer_on() || !(dx_scripted(st) || dx_is_move(st))) return 0;   /* (as dx_run_modes) */
    for (i = 0; i < DX_SETS; i++) if (run->set[i].on && dxl_is_shell(dx_pset(blob, run->set[i].pset), (const u8*)"pri_corn")) return 1;
    return 0;
}
/* In a hall the ceiling comes nearer to the lens than that wall stands and ended the light in a straight line; in Sword it covers whatever is
 * behind the giants. So in an arena with a ceiling (host/gen8_dmxroof.inc) the finished stage, before any Pokemon is drawn, counts as far away from
 * the line on where its ceiling is as far behind the light as this needs to be whole. From that line down to the
 * floor the depth runs back to where the light is gone: a wall or a pillar nearer than the light carries it from the top, less and less towards the
 * floor. Nothing is drawn: only the depth is written (backdrop.inc). */
static void dxl_ceiling(void)
{
    u8* camera = (u8*)GScameraGetActiveCamera();
    void* cobj = camera ? *(void**)(camera + 8) : 0;
    const u8 none[4] = { 0, 0, 0, 0 };
    f32 view[3][4], uv0[3][2] = { { 0, 0 }, { 0, 0 }, { 0, 0 } }, q[3], x[2], y[2], low[2], z, gone, s, eye;
    u32 k;
    if (!cobj) return;
    HSD_CObjGetViewingMtx(cobj, view);
    z = colo_battle_depth(view[2][0], view[2][1], view[2][2], view[2][3]);
    if (z <= 0.0f || view[1][1] < 0.1f) return;
    gone = z + 8.0f;
    z = gone + DXL_SHELL_SOFT + 4.0f;
    s = 0.98f * HSD_CObjGetFar(cobj) / z;
    if (s <= 1.0f) return;
    eye = -(view[0][1] * view[0][3] + view[1][1] * view[1][3] + view[2][1] * view[2][3]);
    for (k = 0; k < 2; k++) {                             /* where the ceiling is that far away, at both sides of the picture */
        x[k] = k ? 4.0f * z : -4.0f * z;
        y[k] = (colo_battle_roof() - eye - view[0][1] * x[k] + view[2][1] * z) / view[1][1];
        if (y[k] > 4.0f * z) return;
        low[k] = (-eye - view[0][1] * x[k] * gone / z + view[2][1] * gone) / view[1][1];      /* the floor, where the light stands */
        if (low[k] > y[k] / z * gone) low[k] = y[k] / z * gone;
    }
    dm_flat_pass(0, 1);
    GXSetZMode(1, 7, 1);                                  /* always, and written; what is drawn has no opacity */
    GXBegin(0x80, 7, 4);
    for (k = 0; k < 4; k++) {
        const u32 right = k == 1 || k == 2;
        q[0] = s * x[right]; q[1] = s * (k < 2 ? 4.0f * z : y[right]); q[2] = -s * z;
        dx_emit_vertex(q, none, none, uv0);
    }
    GXEnd();
    GXSetZMode(1, 6, 1);                                  /* only what is nearer */
    GXBegin(0x80, 7, 4);
    for (k = 0; k < 4; k++) {
        const u32 right = k == 1 || k == 2;
        const f32 at = k < 2 ? z : gone;
        q[0] = x[right] * at / z; q[1] = k < 2 ? y[right] : low[right]; q[2] = -at;
        dx_emit_vertex(q, none, none, uv0);
    }
    GXEnd();
}
static u32 dxl_is_shell(const u8* set, const u8* r)
{
    return set[0] == 'e' && set[1] == 'e' && set[2] == '0' && set[3] == '5' && set[4] <= '3' && dx_prefix(r, "pri_corn") && colo_terrain_shell();
}
static u32 dxl_is_puff(const u8* set, const u8* r, u32 mesh)
{
    return !mesh && set[0] == 'e' && set[1] == 'e' && set[2] == '0' && set[3] == '5' && set[4] <= '3' && !U8(r, R_BILLBOARD) && U8(r, R_SOFT_ON) != 2 && colo_terrain_puff();
}
/* one of its colours is below 0 (it takes light away) */
static u32 dxl_below(u8* r)
{
    u32 c, i, k, n;
    for (c = 0; c < 2; c++) {
        n = U8(r, R_COLOR_TYPE + c) > 1 ? U8(r, R_N_COLOR_KEYS + c) : 0;
        for (k = 0; k < 3; k++) {
            if (F32(r, (c ? R_EM_COLOR1 : R_EM_COLOR0) + 4 * k) < 0.0f || (!n && F32(r, R_COLOR + 16 * c + 4 * k) < 0.0f)) return 1;
            for (i = 0; i < n && i < 8; i++) if (F32(r, R_CURVES + 256 * c + 16 * i + 4 * k) < 0.0f) return 1;
        }
    }
    return 0;
}
/* ---- the Pokemon stay whole in what bends the picture ----
 * The picture that is bent holds the bodies too. Where it is bent hard (Expanding Force's bubble moves it by up to half a Pokemon's
 * height, Sword's own numbers) whatever stands in it falls to pieces, and pieces of it lie beside it. So the renderer is told where the four stand:
 * a pixel that shows one of them, or would take its colour from one, moves by a gentle waver at most, all that is behind them as far as the
 * pack says (gx_layer.inc, bodyAt). Not for what hangs on the lens: that is meant for the whole picture. */
extern f32 colo_move_body(u32 i, u32 what);             /* (host/move_camera_play.inc) */
static u32 dxl_whole;                                   /* this emitter keeps to it */
static void dxl_keeps(u8* r, u32 hung)
{
    dxl_whole = U8(r, R_SHADER_TYPE) == 1 && !dxl_graph && dxl_last < 2 && !dxl_melts && !hung && colo_move_body(0, 5) > 0.0f;
}
static void dxl_bodies(f32 view[3][4])                  /* 21 to 24: a place a little over the floor at its feet, how far it reaches; 29: up, the most of that reach it wavers by */
{
    u32 i, k;
    for (i = 0; i < 4; i++) {
        const f32 h = colo_move_body(i, 4);
        f32 p[3];
        for (k = 0; k < 3; k++) p[k] = colo_move_body(i, k) + (k == 1 ? 0.04f * h : 0.0f);
        for (k = 0; k < 3; k++) colo_fx_layer_f(LV(21 + i, k), view[k][0] * p[0] + view[k][1] * p[1] + view[k][2] * p[2] + view[k][3]);
        colo_fx_layer_f(LV(21 + i, 3), h > 0.0f ? 1.25f * colo_move_body(i, 3) + 0.15f * h : 0.0f);
    }
    for (k = 0; k < 3; k++) colo_fx_layer_f(LV(29, k), view[k][1]);
    colo_fx_layer_f(LV(29, 3), 0.03f);
}
static u32 dxl_dome;                                     /* it is a dome or ball of one even colour that leaves no depth (dxl_mesh_far): its flags, and 1 << 16; 0: it is none */
static void dxl_material(u8* r, u8* blob, u8* tex[3], f32 unit, u32 mesh)
{
    u32 fl = U8(r, R_FLAGS), blend = U8(r, R_BLEND), shader = U8(r, R_SHADER_TYPE), k, flags = 0;
    u32 opaque = fl & RF_NEW ? fl & RF_OPAQUE : !blend && U8(r, R_DEPTH_WRITE) && F32(r, R_ALPHA_THRESHOLD) == 0.5f;
    u32 test = fl & RF_NEW ? fl & RF_TEST : 1;
    u32 out = U8(r, R_CUSTOM_INDEX) == 2 ? U8(r, R_CUSTOM_SWITCH) & 15 : 0;
    u32 thin = U8(r, R_TEX_CBLEND) == 2 || U8(r, R_TEX_CBLEND + 1) == 2 || U8(r, R_PRIM_CBLEND) == 2;
    if (dxl_graph && dxl_out) { blend = dxl_out == 1 ? 0 : dxl_out == 3 ? 2 : 1; thin = 0; }   /* (a program that settles it itself) */
    else if (out == 2) blend = 0;
    else if (out == 4) blend = 1;
    else if (out == 8) blend = 2;
    else if (blend == 5 && !(fl & RF_NEW)) blend = U8(r, R_OUT_MODE) == 1 ? 1 : U8(r, R_OUT_MODE) == 2 ? 2 : 0;
    if (opaque) flags |= (dxl_graph ? dxl_out != 0 : out == 2 || out == 4 || out == 8) ? 65 : 1;     /* (64: its colour is made darker by its alpha all the same) */
    if (test) flags |= 2;
    if (U8(r, R_DEPTH_WRITE)) flags |= 4;
    if (!U8(r, R_DEPTH_TEST)) flags |= 8;
    if (out == 2 || out == 4) flags |= 128;
    if (dxl_graph && !dxl_metres) flags |= 256;           /* (Sword's own programs count the frame's height from below) */
    if ((thin && blend == 1) || (blend < 2 && !(dxl_last & 1) && !dxl_graph && dxl_below(r))) flags |= 16;
    if (shader == 1 && (fl & RF_NEW) && (U8(r, R_BITS3) & 2)) flags |= 32;     /* (bent by its other slots' alphas too) */
    if (dxl_whole) flags |= 512;
    colo_fx_layer_u(0, 1);
    colo_fx_layer_u(2, dxl_again);
    colo_fx_layer_f(LV(0, 0), (f32)blend);
    dxl_dome = mesh && !(flags & 1) && (flags & 12) != 4 && !blend && !tex[0] && !tex[1] && !tex[2] && dx_prefix(r, "bom_center") &&
               dx_max_script(dx_stage(dxl_ri)) && colo_dynamax_behind() ? flags | 1u << 16 : 0;
    colo_fx_layer_f(LV(0, 1), (f32)flags);
    colo_fx_layer_f(LV(0, 2), F32(r, R_ALPHA_THRESHOLD));
    dxl_textures(r, blob, tex, shader);
    colo_fx_layer_f(LV(1, 0), (f32)U8(r, R_COLOR_PROC));
    colo_fx_layer_f(LV(1, 1), (f32)U8(r, R_ALPHA_PROC));
    colo_fx_layer_f(LV(1, 2), (f32)shader);
    colo_fx_layer_f(LV(1, 3), (f32)dxl_graph);
    for (k = 0; k < 3; k++) {
        colo_fx_layer_f(LV(2, k), (f32)U8(r, R_TEX_CIN + k));
        colo_fx_layer_f(LV(3, k), (f32)U8(r, R_TEX_AIN + k));
    }
    colo_fx_layer_f(LV(2, 3), (f32)U8(r, R_PRIM_CIN));
    colo_fx_layer_f(LV(3, 3), (f32)U8(r, R_PRIM_AIN));
    for (k = 0; k < 2; k++) {
        colo_fx_layer_f(LV(4, k), (f32)U8(r, R_TEX_CBLEND + k));
        colo_fx_layer_f(LV(4, 2 + k), (f32)U8(r, R_TEX_ABLEND + k));
    }
    colo_fx_layer_f(LV(5, 3), mesh ? 1.0f : 0.0f);
    /* (a soft edge of length 0 hides what stands behind the scene, as the depth test does: for the two that have none, 614 and 780) */
    colo_fx_layer_f(LV(6, 3), dxl_shell || dxl_puff || (U8(r, R_SOFT_ON) == 2 && (F32(r, R_SOFT_DIST) > 0.0f || !U8(r, R_DEPTH_TEST))) ? 1.0f : 0.0f);
    colo_fx_layer_f(LV(7, 0), dxl_shell ? DXL_SHELL_SOFT : dxl_puff ? DXL_PUFF_SOFT : F32(r, R_SOFT_DIST) * unit);
    colo_fx_layer_f(LV(7, 1), (f32)dxl_last);
    colo_fx_layer_f(LV(7, 2), mesh && U8(r, R_OFFSET_TYPE) == 3 ? 1.0f : 0.0f);    /* (every corner along its own line to the eye) */
    colo_fx_layer_f(LV(7, 3), 0.0f);
    colo_fx_layer_f(LV(8, 0), F32(r, R_DISTORT));
    colo_fx_layer_f(LV(8, 1), F32(r, R_DISTORT + 4));
    colo_fx_layer_f(LV(8, 2), dxl_graph ? dxl_far * dxl_cm : shader == 1 && (fl & RF_NEW) && !(U8(r, R_BITS3) & 1) ? 25.0f * dxl_far * dxl_cm : 0.0f);
    colo_fx_layer_f(LV(8, 3), (f32)U8(r, R_FRESNEL_ON));      /* (1 counts in the special programs too, 2 only in those that have it) */
    colo_fx_layer_f(LV(9, 0), F32(r, R_FRESNEL));
    colo_fx_layer_f(LV(9, 1), F32(r, R_FRESNEL + 4));
    if (dxl_room) { colo_fx_layer_f(LV(8, 3), 1.0f); colo_fx_layer_f(LV(9, 0), -1.0f); colo_fx_layer_f(LV(9, 1), -0.5f); }        /* (whole from every side: dxl_hall may change it) */
    colo_fx_layer_f(LV(9, 2), mesh ? (f32)((U8(r, R_SPHERE) ? 1 : 0) | (U8(r, R_SPHERE + 1) ? 2 : 0) | (U8(r, R_SPHERE + 2) ? 4 : 0)) : 0.0f);
    colo_fx_layer_f(LV(9, 3), (f32)U8(r, R_PRIM_CBLEND));
    colo_fx_layer_f(LV(18, 2), (f32)U8(r, R_PRIM_ABLEND));
    colo_fx_layer_f(LV(18, 3), dx_zpull * (U8(r, R_BITS2) & 128 ? 0.99f : 1.0f));   /* (`avoid_z_fighting`: how much is in no file) */
    GXSetCullMode(U8(r, R_CULL) <= 2 ? U8(r, R_CULL) : 0);
    dxl_open = 1;
}

/* ---- an emitter ---- */
static s16 dxl_order[DX_POOL];
static f32 dxl_depth[DX_POOL];
static DxlLook dxl_looks[DX_POOL];
/* the order its particles are drawn in: 0 oldest first, 1 newest first, 2 farthest first (3, 79 emitters: not known, as 0) */
static void dxl_sort(DxWork* w, DxInst* e, u8* r, f32 view[3][4], u32 kind, u32 n)
{
    u32 i, j, gap;
    if (kind == 1) {
        for (i = 0, j = n; i + 1 < j; i++) { s16 t = dxl_order[i]; j--; dxl_order[i] = dxl_order[j]; dxl_order[j] = t; }
        return;
    }
    if (kind != 2) return;
    for (i = 0; i < n; i++) {
        f32 q[3], m[3][4];
        if (U8(r, R_FLAGS) & RF_NEW) { dxf_particle_matrix(e, r, &w->pool[dxl_order[i]], m); for (j = 0; j < 3; j++) q[j] = m[j][3]; }
        else dx_xform(e->m, w->pool[dxl_order[i]].pos, q);
        dxl_depth[i] = view[2][0] * q[0] + view[2][1] * q[1] + view[2][2] * q[2];
    }
    for (gap = n / 2; gap > 0; gap /= 2) for (i = gap; i < n; i++) {
        f32 d = dxl_depth[i];
        s16 t = dxl_order[i];
        for (j = i; j >= gap && dxl_depth[j - gap] > d; j -= gap) { dxl_depth[j] = dxl_depth[j - gap]; dxl_order[j] = dxl_order[j - gap]; }
        dxl_depth[j] = d; dxl_order[j] = t;
    }
}
/* What an effect throws around in a Max Move or a return may fly past our lens, which stands nearer than Sword's: a lump of
 * Max Wyrmwind's black dust, 12 m wide, covered the whole picture for 15 ticks. Such a card goes as it comes near: it begins
 * to when it covers four fifths of the picture's height and is gone before it covers all its width. Only one that has left its
 * emitter by more than its own half: a flash or a glow that is as large by itself is the script's, and so is what the script
 * hangs before the lens (place kind 8). COLO_GMAXMOVES_NEARFADE=0: off, as in the older files. */
static f32 dxl_lens(DxRun* run, DxInst* e, const DxlFrame* f, f32 view[3][4])
{
    u8 *st = dx_stage(dxl_ri), *pbase = (u8*)SW(st, DX_W_PLACE_BASE), *place = (u8*)SW(st, DX_W_PLACE), *s;
    f32 a[3], b[3], half, far, d[3];
    u32 i;
    if (!dx_near_fade || !dx_max_script(st) || !pbase || !place) return 1.0f;
    for (i = 0; i < 3; i++) { a[i] = f->m[i][0]; b[i] = f->m[i][1]; }
    half = dx_len(a); far = dx_len(b);
    half = 0.5f * (half < far ? half : far);
    far = dx_len(f->c);
    if (!(far < 3.0f * half)) return 1.0f;
    for (i = 0; i < 3; i++) d[i] = f->c[i] - (view[i][0] * e->m[0][3] + view[i][1] * e->m[1][3] + view[i][2] * e->m[2][3] + view[i][3]);
    if (dx_len(d) < half) return 1.0f;
    s = pbase + U32(place, 0x24) + 0x50 * run->set[e->set].entry;
    if (U8(s, 56) && U8(pbase + U32(s, 60), 4) == 8) return 1.0f;
    return dx_clamp01((far / half - 1.3f) / 1.7f);
}
/* A cone that takes light away and hangs from the thundercloud over the target (Max Lightning, Volt Crash and Stun Shock: "cylinder", from 35 m up down to
 * 23 m, there 41 to 47 m to each side). Sword's lens is always far beneath it, 1 to 2 m over the floor: the far side of its lower rim stands high in the
 * picture (at least 0.26 up for 1 ahead), and it is the dark all round under the cloud. Before a giant ours stands near the cone's own height or over it, and
 * it was a black hill with straight sides and a flat top behind the giant, while the stage was bright again. So it is there as far as it is seen from
 * beneath: from 0.25 on whole, under 0.1 not at all. By the mesh itself: its two ends, how wide it is there, where the lens is in its measure.
 * COLO_DYNAMAX_HOOD=0: from everywhere, as before. */
static f32 dxl_hood(DxRun* run, DxInst* e, u8* r, const u8* blob, const u8* me, const DxlFrame* f, f32 view[3][4])
{
    u8 *st = dx_stage(dxl_ri), *pbase = (u8*)SW(st, DX_W_PLACE_BASE), *place = (u8*)SW(st, DX_W_PLACE), *s;
    const u8* vb = blob + U32(me, 8);
    f32 a[3][3], at[3], eye[3], len[3], y[2] = { 1e18f, -1e18f }, wide[2] = { 0.0f, 0.0f }, low, away;
    u32 i, k, n = U32(me, 0), d;
    if (U8(r, R_BLEND) != 2 || !dx_max_script(st) || !pbase || !place || !colo_dynamax_hood()) return 1.0f;
    s = pbase + U32(place, 0x24) + 0x50 * run->set[e->set].entry;
    if (!U8(s, 56) || U8(pbase + U32(s, 60), 4) == 8 || F32(pbase + U32(s, 60), 12) < 1000.0f) return 1.0f;        /* (it does not hang from above) */
    for (i = 0; i < n; i++) {
        const f32 h = F32(vb, 40 * i + 4);
        if (h < y[0]) y[0] = h;
        if (h > y[1]) y[1] = h;
    }
    for (i = 0; i < n; i++) {
        const f32 h = F32(vb, 40 * i + 4), w = dx_sqrt(F32(vb, 40 * i) * F32(vb, 40 * i) + F32(vb, 40 * i + 8) * F32(vb, 40 * i + 8));
        for (k = 0; k < 2; k++) if (dx_abs(h - y[k]) < 0.02f * (y[1] - y[0]) && w > wide[k]) wide[k] = w;
    }
    for (i = 0; i < 3; i++) at[i] = f->c[i] + 0.5f * (f->m[i][0] * F32(r, R_PIVOT) + f->m[i][1] * F32(r, R_PIVOT + 4));
    for (k = 0; k < 3; k++) {                             /* the lens in the mesh's own measure */
        for (i = 0; i < 3; i++) a[k][i] = f->m[i][k];
        len[k] = dx_len(a[k]);
        if (len[k] < 1e-6f) return 1.0f;
        eye[k] = -dx_dot(a[k], at) / (len[k] * len[k]);
    }
    d = a[1][0] * view[0][1] + a[1][1] * view[1][1] + a[1][2] * view[2][1] < 0.0f;     /* which of its ends is the lower one */
    if (wide[d] <= wide[!d]) return 1.0f;
    low = (d ? eye[1] - y[1] : y[0] - eye[1]) * len[1];   /* how far beneath its lower rim the lens is, and how far from the rim's far side */
    away = (dx_sqrt(eye[0] * eye[0] + eye[2] * eye[2]) + wide[d]) * 0.5f * (len[0] + len[2]);
    return dx_smooth((low / away - 0.1f) / 0.15f);
}
/* The black hall round the target of the same three and of Max Flare, Wildfire and Centiferno ("ew463_BG": a black floor and a wall that ends in nothing
 * higher up, 32 to 35 m to every side; only its inner side is drawn). Sword's lens stands inside of it or, before a giant, 4 m behind its rim, and so its
 * outline is never in the picture. Ours stands 50 to 85 m away from a giant: the hall was a black bowl with hard edges round its feet. It goes as far to every
 * side as it takes for its outline to stay beside the picture, and no farther; its height stays. Higher up, where the wall leans inward, its outline can
 * still be seen from above: there it ends softly (as `fresnel`, whole from where it is turned to the lens by a third on, and in any case where the far end of
 * its floor is). COLO_DYNAMAX_HALL=0: as in the script. */
static void dxl_hall(DxRun* run, DxInst* e, const u8* blob, const u8* me, DxlFrame* f, f32 view[3][4])
{
    const u8* vb = blob + U32(me, 8);
    f32 up[3], to[3], side[3], wide = 0.0f, away, most = 0.0f, k0, low;
    u32 i, n = U32(me, 0);
    if (!dxl_room || !dx_max_script(dx_stage(dxl_ri)) || run->set[e->set].hung || !(run->edge[1] > 0.0f)) return;
    for (i = 0; i < n; i++) {
        const f32 w = F32(vb, 40 * i) * F32(vb, 40 * i) + F32(vb, 40 * i + 8) * F32(vb, 40 * i + 8);
        if (w > wide) wide = w;
    }
    for (i = 0; i < 3; i++) { up[i] = view[i][1]; to[i] = f->m[i][0]; }
    wide = dx_sqrt(wide) * dx_len(to);
    low = dx_dot(f->c, up);                               /* (its floor beneath the lens: below 0) */
    for (i = 0; i < 3; i++) to[i] = f->c[i] - low * up[i];
    away = dx_len(to);                                    /* from the lens to its middle, along the floor */
    if (!(wide > 0.0f) || away <= wide) return;
    for (i = 0; i < 3; i++) to[i] /= away;
    dx_cross(up, to, side);
    for (i = 0; i < 4; i++) {                             /* how far to the side of it the picture's four corners look */
        const f32 q[3] = { i & 1 ? run->edge[0] : -run->edge[0], i & 2 ? run->edge[1] : -run->edge[1], -1.0f };
        const f32 ahead = dx_dot(q, to), across = dx_abs(dx_dot(q, side)), sine = ahead > 0.0f ? across / dx_sqrt(ahead * ahead + across * across) : 1.0f;
        if (sine > most) most = sine;
    }
    k0 = away * (most * 1.06f < 0.95f ? most * 1.06f : 0.95f) / wide;
    k0 = k0 < 1.0f ? 1.0f : k0 > 2.5f ? 2.5f : k0;
    for (i = 0; i < 3; i++) { f->m[i][0] *= k0; f->m[i][2] *= k0; }
    away += k0 * wide;
    low = low < 0.0f ? -0.95f * low / dx_sqrt(low * low + away * away) : 0.0f;       /* how much of the floor's far end is turned to the lens */
    if (low > 0.02f) { colo_fx_layer_f(LV(9, 0), 0.0f); colo_fx_layer_f(LV(9, 1), low < 0.35f ? low : 0.35f); }
}
/* A single sheet before the lens that is meant to fill the picture, or one side of it, and ends a little short of the border
 * (Searing Shot's glow at 93 % of the way down, Curse's at 84 %: the source's message window stands before that edge): it goes on
 * to the border. From three quarters of the way on, more and more, so that a ring that grows does not jump. */
static void dxl_reach(const DxRun* run, DxlFrame* f, const f32 box[4])       /* box: the sheet's edges in its own measure, x then y */
{
    const f32 d = -f->c[2], W = d * run->edge[0], H = d * run->edge[1];
    f32 lo[2], hi[2];
    u32 k, wide, high;
    if (!(d > 1e-3f) || !(W > 0.0f) || !(H > 0.0f) || f->stretch != 0.0f) return;
    /* (it lies square to the view) */
    if (dx_abs(f->m[0][1]) > 0.02f * dx_abs(f->m[1][1]) || dx_abs(f->m[1][0]) > 0.02f * dx_abs(f->m[0][0]) ||
        dx_abs(f->m[2][0]) > 0.02f * dx_abs(f->m[0][0]) || dx_abs(f->m[2][1]) > 0.02f * dx_abs(f->m[1][1])) return;
    for (k = 0; k < 2; k++) {
        const f32 all = k ? H : W, p = f->c[k] + f->m[k][k] * box[2 * k], q = f->c[k] + f->m[k][k] * box[2 * k + 1];
        lo[k] = (p < q ? p : q) / all; hi[k] = (p < q ? q : p) / all;
    }
    wide = lo[0] <= -0.8f && hi[0] >= 0.8f; high = lo[1] <= -0.8f && hi[1] >= 0.8f;
    if (!wide && !high) return;
    for (k = 0; k < 2; k++) {
        const f32 all = k ? H : W, sign = f->m[k][k] < 0.0f ? -1.0f : 1.0f;
        f32 a = lo[k], b = hi[k];
        if (a < -0.73f && a > -1.01f) a += dx_smooth((-0.73f - a) * 10.0f) * (-1.01f - a);
        if (b > 0.73f && b < 1.01f) b += dx_smooth((b - 0.73f) * 10.0f) * (1.01f - b);
        if (a == lo[k] && b == hi[k]) continue;
        f->m[k][k] = sign * (b - a) * all / (box[2 * k + 1] - box[2 * k]);
        f->c[k] = 0.5f * (a + b) * all - f->m[k][k] * 0.5f * (box[2 * k] + box[2 * k + 1]);
    }
}
/* the edges of a flat mesh (0: it is none) */
static u32 dxl_flat(const u8* blob, const u8* me, f32 box[4])
{
    const u8* v = blob + U32(me, 8);
    u32 i, k, n = U32(me, 0);
    f32 deep = 0.0f;
    if (!n || n > 4000) return 0;
    for (k = 0; k < 2; k++) box[2 * k] = box[2 * k + 1] = F32(v, 4 * k);
    for (i = 0; i < n; i++, v += 40) {
        for (k = 0; k < 2; k++) {
            const f32 x = F32(v, 4 * k);
            if (x < box[2 * k]) box[2 * k] = x;
            if (x > box[2 * k + 1]) box[2 * k + 1] = x;
        }
        if (dx_abs(F32(v, 8)) > deep) deep = dx_abs(F32(v, 8));
    }
    return box[1] - box[0] > 1e-3f && box[3] - box[2] > 1e-3f && deep < 0.02f * (box[1] - box[0]);
}
/* What a flight leaves standing behind it (follow 1), and our lens in the middle of that: Flare Blitz's ball lets a swirl fall every other tick that
 * grows to a ring three metres wide, a tunnel in all. The script's lens stands at the tunnel's mouth, beside the first two or three. Ours goes after
 * the ball, for its way is nearly twice as long here, and stops half way; there it stood for ten ticks in the very wall of the rings, which
 * grow as fast as it moves aside: a yellow sheet over the picture, with an upright edge. So a ring goes as its wall comes to the lens: from two
 * fifths of its size away on, and is gone at an eighth.
 * And a wave that runs out over the floor and past our lens: Blast Burn's last pillar throws a ring 80 cm high to more than 4 m in three ticks. For as
 * long as the lens was in its wall there lay a yellow band over the lower half of the picture, then a pale sheet over the upper. Such a ring (more than
 * 3 m to every side, not a quarter as high as wide) goes as it closes round the lens, that is: reaches to it and beyond, the lens no higher than
 * seven to nine tenths of it, its wall nearer than its own height; at six tenths of that it is gone. What stays farther off, above or below the lens
 * is left whole, and so is a ring in the air (the one over Gigaton Hammer's user). */
static f32 dxl_brushed(DxRun* run, const DxInst* e, u8* r, const u8* blob, const u8* me, const DxlFrame* f)
{
    static struct { const u8* me; u32 n; f32 lo[3], hi[3]; } kept[8];
    static u32 turn;
    u8 *st = dx_stage(dxl_ri), *pbase = (u8*)SW(st, DX_W_PLACE_BASE), *place = (u8*)SW(st, DX_W_PLACE), *s, *t;
    const u8* v = blob + U32(me, 8);
    const u32 n = U32(me, 0);
    f32 at[3], len[3], size = 0.0f, least = 1e18f, high = 0.0f, in = 0.0f;
    u32 i, k, b, flies = 0;
    if (!dx_exact || U8(r, R_FOLLOW) != 1 || n < 24 || n > 4000 || !pbase || !place || run->set[e->set].hung) return 1.0f;
    s = pbase + U32(place, 0x24) + 0x50 * run->set[e->set].entry;
    for (i = 0, t = pbase + U32(s, 60); i < U8(s, 56); i++, t += dx_trk_stride) if (S16(t, 2) > S16(t, 0) + 8 && U8(t, 4) != 8) flies = 1;
    if (!flies && (dx_max_script(st) || run->set[e->set].m[1][3] > 30.0f * run->set[e->set].unit)) return 1.0f;
    for (b = 0; b < 8 && (kept[b].me != me || kept[b].n != n); b++) {}
    if (b == 8) {
        b = turn++ & 7;
        kept[b].me = me; kept[b].n = n;
        for (k = 0; k < 3; k++) kept[b].lo[k] = kept[b].hi[k] = F32(v, 4 * k);
        for (i = 1; i < n; i++) for (k = 0; k < 3; k++) {
            const f32 x = F32(v, 40 * i + 4 * k);
            if (x < kept[b].lo[k]) kept[b].lo[k] = x;
            if (x > kept[b].hi[k]) kept[b].hi[k] = x;
        }
    }
    for (k = 0; k < 3; k++) {                             /* (the lens in the mesh's own measure) */
        const f32 d = f->m[0][k] * f->m[0][k] + f->m[1][k] * f->m[1][k] + f->m[2][k] * f->m[2][k];
        if (d < 1e-12f) return 1.0f;
        at[k] = -(f->c[0] * f->m[0][k] + f->c[1] * f->m[1][k] + f->c[2] * f->m[2][k]) / d;
        len[k] = dx_sqrt(d);
        if (0.5f * (kept[b].hi[k] - kept[b].lo[k]) * len[k] > size) size = 0.5f * (kept[b].hi[k] - kept[b].lo[k]) * len[k];
    }
    if (!flies) {                                         /* (a wave on the floor, and the lens in it?) */
        const f32 cm = run->set[e->set].unit, x = 0.5f * (kept[b].lo[0] + kept[b].hi[0]), z = 0.5f * (kept[b].lo[2] + kept[b].hi[2]);
        const f32 wide = 2.0f * (kept[b].hi[0] - x) * len[0], deep = 2.0f * (kept[b].hi[2] - z) * len[2], up = (at[1] - kept[b].lo[1]) * len[1];
        const f32 a = (at[0] - x) * len[0], c = (at[2] - z) * len[2];
        high = (kept[b].hi[1] - kept[b].lo[1]) * len[1];
        if (!(high > 20.0f * cm) || high > 0.25f * (wide < deep ? wide : deep) || size < 300.0f * cm) return 1.0f;
        in = dx_clamp01((1.25f - dx_sqrt(a * a + c * c) / size) / 0.15f) * dx_clamp01((up / high + 0.1f) / 0.15f) * dx_clamp01((0.9f - up / high) / 0.2f);
        if (in <= 0.0f) return 1.0f;
        for (i = 0; i < n; i++) {                         /* (a ring: nothing of it near its middle) */
            const f32 p = (F32(v, 40 * i) - x) * len[0], q = (F32(v, 40 * i + 8) - z) * len[2];
            if (p * p + q * q < 0.09f * size * size) return 1.0f;
        }
    }
    for (k = 0; k < 3; k++) if ((at[k] - kept[b].hi[k]) * len[k] > 0.4f * size || (kept[b].lo[k] - at[k]) * len[k] > 0.4f * size) return 1.0f;
    for (i = 0; i < n; i++, v += 40) {
        f32 d = 0.0f;
        for (k = 0; k < 3; k++) { const f32 x = (F32(v, 4 * k) - at[k]) * len[k]; d += x * x; }
        if (d < least) least = d;
    }
    if (!flies) return 1.0f - in * dx_clamp01((1.1f - dx_sqrt(least) / high) / 0.5f);
    return dx_clamp01((dx_sqrt(least) / size - 0.125f) / 0.275f);
}
/* ---- a burst that goes off inside a body ----
 * dxq_skin says how far before the set's point the skin lies that hides a burst of 110 cm there (the set's `fore`). What is that burst is tested so much
 * nearer to the lens, each piece for itself.
 * A card that turns to the lens: all of it, however large (a claw's cut is 6 m long, a ray 10 m), and so a long thin one that does not (a sword's streak).
 * They are flat pictures, as if the burst stood at the skin; what their source puts them nearer to the lens they have as well.
 * What has a back to it (a mesh, a ribbon, a broad card that does not turn to the lens, what is strewn round the body) comes forward only as far as the
 * body hides more than half of a burst (the set's `round`): the far side of a ring round a slim body belongs behind it.
 * And the first three of those only while they reach no more than 130 cm from the point, less and less up to 200 cm, so that a ring that grows does not
 * jump. Not what lies (rings, waves, marks, a glow on the floor: it goes round the body, and its front stands before it anyhow), no column and no beam,
 * nothing that goes on to the walls: they passed before the body, and before the walls that they end at (Blast Burn's ring and its wall of light at Venusaur,
 * Solar Beam's beam at Blastoise).
 * No piece comes farther than to just before that skin: what stands nearer to the lens than the point goes the shorter way. Of a flat one its place nearest
 * to the point is asked, not its middle: Sacred Sword's blade comes from over the lens and ends in the body. */
enum { DXL_SOLID, DXL_STANDS, DXL_TURNS, DXL_STREWN };
static struct { f32 fore, round, unit, p[3], up[3], right[3], away[3]; } dxl_fore;
static void dxl_fore_of(const DxRun* run, const DxInst* e, f32 view[3][4])
{
    const DxSet* s = &run->set[e->set];
    u32 k;
    dxl_fore.fore = s->fore; dxl_fore.round = s->round; dxl_fore.unit = s->unit;     /* (units a centimetre) */
    if (!(s->fore > 0.0f)) return;
    for (k = 0; k < 3; k++) {
        dxl_fore.p[k] = view[k][0] * s->m[0][3] + view[k][1] * s->m[1][3] + view[k][2] * s->m[2][3] + view[k][3];
        dxl_fore.up[k] = view[k][1];
    }
    dxl_fore.right[0] = view[1][1]; dxl_fore.right[1] = -view[0][1]; dxl_fore.right[2] = 0.0f;
    if (dx_len(dxl_fore.right) < 0.01f) dxl_fore.right[0] = 1.0f;     /* (from right above) */
    dx_unit(dxl_fore.right);
    dx_cross(dxl_fore.right, dxl_fore.up, dxl_fore.away);
}
/* how far p is from the stretch a to b, how long that is, and how much nearer to the lens than p its nearest place is */
static f32 dxl_aside(const f32* p, const f32* a, const f32* b, f32* wide, f32* nearer)
{
    f32 d[3], q[3], t;
    u32 k;
    for (k = 0; k < 3; k++) { d[k] = b[k] - a[k]; q[k] = a[k] - p[k]; }
    *wide = dx_len(d);
    t = *wide > 0.0f ? dx_clamp01(-dx_dot(q, d) / (*wide * *wide)) : 0.0f;
    for (k = 0; k < 3; k++) q[k] += t * d[k];
    *nearer = q[2];
    return dx_len(q);
}
static f32 dxl_way_to(f32 most, f32 z) { return z >= most ? 0.0f : z > 0.0f ? most - z : most; }
/* A piece by n places at its edge, as the lens sees them (a card: the middles of its sides, the opposite ones together); own: how much nearer its source
 * has it tested. -> how much more */
static f32 dxl_forth(const f32 (*v)[3], u32 n, f32 own, u32 what)
{
    const f32 cm = dxl_fore.unit;
    f32 lo[4] = { 1e18f, 1e18f, 1e18f, 1e18f }, hi[4] = { -1e18f, -1e18f, -1e18f, -1e18f }, far = 0.0f, thin = 0.0f, flat = 0.0f, w, by, tall, deep, wide;
    u32 i, k;
    if (!(dxl_fore.fore > 0.0f) || !n || own <= -20.0f * cm) return 0.0f;      /* (what the source itself puts behind it stays there) */
    if (what != DXL_SOLID) {
        f32 a, b, x, y;
        by = dxl_aside(dxl_fore.p, v[0], v[1], &a, &x) < dxl_aside(dxl_fore.p, v[2], v[3], &b, &y) ? x : y;
        flat = dxl_way_to(what == DXL_STREWN ? dxl_fore.round : dxl_fore.fore, by);
        thin = what != DXL_STANDS ? 1.0f : dx_smooth((a > b ? a : b) / ((a > b ? b : a) + 1.0f * cm) - 2.0f);
        if (thin >= 1.0f) return flat;
    }
    for (i = 0; i < n; i++) {
        f32 d[3], at[4];
        for (k = 0; k < 3; k++) d[k] = v[i][k] - dxl_fore.p[k];
        at[0] = dx_dot(d, dxl_fore.up); at[1] = dx_dot(d, dxl_fore.right); at[2] = dx_dot(d, dxl_fore.away); at[3] = d[2];
        for (k = 0; k < 4; k++) { if (at[k] < lo[k]) lo[k] = at[k]; if (at[k] > hi[k]) hi[k] = at[k]; }
        w = dx_len(d);
        if (w > far) far = w;
    }
    w = 1.0f - dx_smooth((far / cm - 130.0f) / 70.0f);
    tall = hi[0] - lo[0]; deep = hi[1] - lo[1]; wide = hi[2] - lo[2];
    if (deep > wide) { const f32 t = deep; deep = wide; wide = t; }
    if (deep > 0.0f) w *= 1.0f - dx_smooth((0.45f - tall / deep) / 0.2f) * dx_smooth((deep / cm - 40.0f) / 40.0f);                   /* it lies */
    w *= 1.0f - dx_smooth((tall / (wide + 1.0f * cm) - 2.0f) / 1.0f) * dx_smooth((tall / cm - 120.0f) / 40.0f);                      /* a column */
    by = w * dxl_way_to(dxl_fore.round, 0.5f * (lo[3] + hi[3]));
    if (own > 0.0f) by = by > own ? by - own : 0.0f;                           /* (the larger one counts) */
    return by + thin * (flat - by);
}
/* the outermost corners of a mesh, to 26 sides */
enum { DXL_ENDS = 26 };
static const f32 (*dxl_ends(const u8* vb, u32 n))[3]
{
    static struct { const u8* vb; u32 n; f32 mark[4], at[DXL_ENDS][3]; } kept[32];
    static u32 turn;
    const f32 mark[4] = { F32(vb, 0), F32(vb, 4), F32(vb, 40 * (n - 1) + 4), F32(vb, 40 * (n - 1) + 8) };
    const u32 step = n / 3000 + 1;
    f32 most[DXL_ENDS];
    u32 b, i, j;
    for (b = 0; b < 32; b++) if (kept[b].vb == vb && kept[b].n == n && kept[b].mark[0] == mark[0] && kept[b].mark[1] == mark[1] && kept[b].mark[2] == mark[2] &&
                                 kept[b].mark[3] == mark[3]) return kept[b].at;
    b = turn++ & 31;
    kept[b].vb = vb; kept[b].n = n;
    for (i = 0; i < 4; i++) kept[b].mark[i] = mark[i];
    for (i = 0; i < DXL_ENDS; i++) most[i] = -1e18f;
    for (i = 0; i < n; i += step) {
        const f32 x = F32(vb, 40 * i), y = F32(vb, 40 * i + 4), z = F32(vb, 40 * i + 8);
        for (j = 0; j < DXL_ENDS; j++) {
            const u32 q = j < 13 ? j : j + 1;             /* (all steps of -1, 0, 1 but the middle) */
            const f32 a = (f32)(q % 3) - 1.0f, c = (f32)(q / 3 % 3) - 1.0f, d = (f32)(q / 9) - 1.0f, l = a * x + c * y + d * z;
            if (l > most[j]) { most[j] = l; kept[b].at[j][0] = x; kept[b].at[j][1] = y; kept[b].at[j][2] = z; }
        }
    }
    return (const f32 (*)[3])kept[b].at;
}
/* Strewn round the body struck: a ring, a ball, a drum of half a metre and more, by cards smaller than that. A part of them stands before the body by
 * itself, the rest behind it (Shadow Claw's drops: all of them before Blastoise looked like stains on it) */
static u32 dxl_strewn(DxRun* run, const DxInst* e, u8* r)
{
    const u32 vt = U8(r, R_VOLUME);
    f32 wide = 0.0f, card = 0.0f, v;
    u32 k;
    if (!vt || vt == 12 || vt == 13) return 0;            /* (a point, a line) */
    for (k = 0; k < 3; k += 2) { v = F32(r, R_RADIUS + 4 * k) * F32(r, R_FORM_SCALE + 4 * k) * dxl_scale(run, e, k); if (v > wide) wide = v; }
    for (k = 0; k < 2; k++) { v = F32(r, R_SIZE + 4 * k) * dxl_scale(run, e, k); if (v > card) card = v; }
    return wide >= 50.0f * run->set[e->set].unit && card < wide;
}
static void dxl_cards(DxWork* w, DxRun* run, DxInst* e, u8* r, u8* emit, u8* tex[3], f32 view[3][4], f32 unit, u32 n)
{
    static const f32 corner[4][2] = { { -0.5f, 0.5f }, { -0.5f, -0.5f }, { 0.5f, -0.5f }, { 0.5f, 0.5f } };
    u32 normal = U8(r, R_FRESNEL_ON) != 0, slide = U8(r, R_BITS2) & 64, at, k, s;
    f32 px = F32(r, R_PIVOT) * 0.5f, py = F32(r, R_PIVOT + 4) * 0.5f;
    const f32 box[4] = { px - 0.5f, px + 0.5f, py - 0.5f, py + 0.5f };
    f32 off = U8(r, R_OFFSET_TYPE) == 0 && !slide ? F32(r, R_OFFSET) * unit : 0.0f;
    u32 ball = (U8(r, R_SPHERE) ? 1 : 0) | (U8(r, R_SPHERE + 1) ? 2 : 0) | (U8(r, R_SPHERE + 2) ? 4 : 0);
    u32 cut = emit && U32(emit, 4 * 22);                  /* a card cut round its picture is a mesh to the source's programs */
    u32 what = U8(r, R_BILLBOARD);
    if (dxl_graph || dxl_last > 1) normal = 1;
    dxl_fore_of(run, e, view);
    what = !(dxl_fore.fore > 0.0f) ? DXL_SOLID : dxl_strewn(run, e, r) ? DXL_STREWN : what == 3 || what == 4 || what == 6 ? DXL_STANDS : DXL_TURNS;
    colo_fx_layer_f(LV(7, 3), off);
    dxl_desc(normal ? 2 : 1);
    colo_fx_layer_send(dxl_graph ? LW_OWN : dxl_last > 1 || dxl_whole ? LW_ALL : LW_QUAD);
    GXBegin(0x80, 7, (u16)(4 * n));
    for (at = 0; at < n; at++) {
        DxP* p = &w->pool[dxl_order[at]];
        DxlLook* L = &dxl_looks[at];
        DxlFrame f;
        DxlUv uv[3];
        f32 nv[3] = { 0.0f, 0.0f, 1.0f }, dome[3][3], bn[3], forth = 0.0f;
        dxl_frame(run, e, r, emit, p, L, view, unit, &f);
        L->fade *= dxl_lens(run, e, &f, view);
        if (n < 3 && run->set[e->set].hung) dxl_reach(run, &f, box);         /* (two: Glaciate's wind, the one over the other) */
        if (dxl_fore.fore > 0.0f) {                       /* (by the middles of its four sides) */
            f32 v[4][3];
            for (k = 0; k < 4; k++) {
                const f32 x = k < 2 ? (f32)k - 0.5f : 0.0f, y = k < 2 ? 0.0f : (f32)k - 2.5f;
                for (s = 0; s < 3; s++) v[k][s] = f.m[s][0] * x + f.m[s][1] * y;
                if (f.stretch != 0.0f) {
                    const f32 l = dx_len(v[k]), g = l > 1e-9f ? f.stretch * dx_dot(v[k], f.way) / l : 0.0f;
                    for (s = 0; s < 3; s++) v[k][s] += f.way[s] * g;
                }
                for (s = 0; s < 3; s++) v[k][s] += f.c[s] + f.m[s][0] * px + f.m[s][1] * py;
            }
            forth = dxl_forth((const f32 (*)[3])v, 4, off != 0.0f ? off : f.off, what);
        }
        for (s = 0; s < 3; s++) if (tex[s]) dxl_uv(r, p, s, &uv[s]);
        if (ball) {
            f32 a[3], b[3];
            for (k = 0; k < 3; k++) { a[k] = f.m[k][0]; b[k] = f.m[k][1]; }
            dx_cross(a, b, bn);
            dx_unit(bn);
            bn[2] = bn[2] < 0.2f ? 0.2f : bn[2];
        }
        if (normal) {
            f32 a[3], b[3];
            for (k = 0; k < 3; k++) { a[k] = f.m[k][0]; b[k] = f.m[k][1]; }
            dx_cross(a, b, nv);
            dx_unit(nv);
            if (dxl_need & 32 && dxl_graph) {             /* (lit as if it bulged: another normal at each corner, below) */
                dx_unit(a); dx_unit(b);
                for (k = 0; k < 3; k++) { dome[0][k] = nv[k]; dome[1][k] = a[k]; dome[2][k] = b[k]; }
            } else if (dxl_graph) {                       /* (its program finds the normal itself: here the param curve's rest, the time) */
                f32 behind = f.stretch != 0.0f && dx_abs(nv[2]) > 0.9999f ? 4.0f : dx_dot(nv, f.c) > 0.0f ? 2.0f : 0.0f;
                nv[0] = L->more[0]; nv[1] = L->more[1];
                nv[2] = behind + (f32)p->age / (f32)(p->life > 0 ? p->life : 1);
            }
        }
        for (k = 0; k < 4; k++) {
            f32 x = corner[k][0] + px, y = corner[k][1] + py, v[3], t[2], line[3], at2[2] = { 0.0f, 0.0f };
            for (s = 0; s < 3; s++) { v[s] = f.m[s][0] * x + f.m[s][1] * y; line[s] = v[s] + f.c[s]; }
            if (f.stretch != 0.0f) {
                f32 l = dx_len(v), g = l > 1e-9f ? f.stretch * dx_dot(v, f.way) / l : 0.0f;
                for (s = 0; s < 3; s++) v[s] += f.way[s] * g;
            }
            for (s = 0; s < 3; s++) v[s] += f.c[s];
            if (ball) {                                   /* (the picture of a ball as this corner mirrors it) */
                f32 q[3] = { v[0], v[1], v[2] }, m;
                dx_unit(q);
                m = 2.0f * dx_dot(q, bn);
                for (s = 0; s < 3; s++) q[s] -= m * bn[s];
                m = 2.0f * dx_sqrt(q[0] * q[0] + q[1] * q[1] + (q[2] + 1.0f) * (q[2] + 1.0f));
                if (m < 1e-6f) m = 1e-6f;
                at2[0] = q[0] / m + 0.5f; at2[1] = 0.5f - q[1] / m;
            }
            if (f.off != 0.0f && off == 0.0f) {           /* along its own line to the eye, by the share the centre moves: the picture stays */
                f32 d = slide ? -v[2] : dx_len(f.c);
                if (d > 1e-4f) {
                    f32 g = f.off / d;
                    if (g > 0.98f) g = 0.98f;
                    for (s = 0; s < 3; s++) v[s] -= (slide ? v[s] : line[s]) * g;
                }
            }
            if (forth > 0.0f && v[2] < -1e-3f) {          /* (every corner along its own line to the eye: the picture stays) */
                const f32 g = forth < -0.8f * v[2] ? 1.0f + forth / v[2] : 0.2f;
                for (s = 0; s < 3; s++) v[s] *= g;
            }
            GXPosition3f32(v[0], v[1], v[2]);
            if (dxl_need & 32 && dxl_graph) for (s = 0; s < 3; s++) nv[s] = dome[0][s] + corner[k][0] * dome[1][s] - corner[k][1] * dome[2][s];
            if (normal) GXNormal3f32(nv[0], nv[1], nv[2]);
            for (s = 0; s < 3; s++) {
                if (!tex[s]) t[0] = t[1] = 0.0f;
                else if (ball >> s & 1) dxl_card_uv(&uv[s], at2[0], at2[1], t);
                else if (cut) dxl_cut_uv(&uv[s], (0.5f + corner[k][0]) * (dxl_tiled >> s & 1 ? f.size[0] : 1.0f), (0.5f - corner[k][1]) * (dxl_tiled >> s & 8 ? f.size[1] : 1.0f), t);
                else dxl_card_uv(&uv[s], corner[k][0] * (dxl_tiled >> s & 1 ? f.size[0] : 1.0f), corner[k][1] * (dxl_tiled >> s & 8 ? f.size[1] : 1.0f), t);
                GXTexCoord2f32(t[0], t[1]);
            }
            GXTexCoord2f32(L->c0[0], L->c0[1]); GXTexCoord2f32(L->c0[2], L->c0[3]);
            GXTexCoord2f32(L->c1[0], L->c1[1]); GXTexCoord2f32(L->c1[2], L->c1[3]);
            GXTexCoord2f32(L->strength, L->fade);
        }
    }
    GXEnd();
    dxl_bytes += n * 4 * (normal ? 88 : 76);
    dx_dbg_verts += 4 * n;
}
extern void GXCallDisplayList(void* list, u32 nbytes);
extern void GXSetArray(s32 attr, void* base, u8 stride);
/* ---- the rings of a Max Move, clear of our lens ----
 * Max Phantasm's pillar throws thirty wide skirts, one every three ticks and each 12 units over the last, that grow to 140 to 370 units to every side. The lens
 * stands 217 from the pillar: at any height it could have, some of them come to it, and those black sheets with a magenta streak or two were the whole picture
 * for 20 ticks. So a hollow ring that such a script leaves in the world is not there where it comes to the lens, each of its corners by itself: seen along
 * its own plane it begins to go where the lens is 0.85 of its reach away and is gone at 0.42, seen from right above at half of that (a wave on the floor, far beneath
 * the lens, stays as it is). What is farther off stays, its far side most of all. COLO_DYNAMAX_RIMS=0: all of it, as before.
 * The same for the whirl of G-Max Sweetness's nectar and Tartness's acid: up to eight standing sheets ("pri_drip") that turn about the target and grow to 18 m from
 * it (30 m at a giant), and a funnel ("pri_shock02_") that runs out from it. Sword's lens lies on the floor and looks up at them from beneath, ours stands 4 to 5 m
 * high, where they pass: one of them was all of the picture for 10 to 15 ticks, one even pink with a straight edge. COLO_DYNAMAX_SHEETS=0: all of them, as before. */
enum { DXL_RIMS = 128 << 10 };
extern void DCFlushRange(void* addr, u32 n);
/* Whether a mesh that is no hollow ring passes a lens as they do: sheets that stand about one axis (taller than it is wide to one side, at each of 8 heights with corners
 * at the axis and at the rim), or a ring whose foot runs in towards its middle (lower than it is wide to one side, nothing of its upper half near the axis) */
static u32 dxl_whirl(const u8* v, u32 n, f32 x, f32 z, f32 most)
{
    f32 lo = F32(v, 4), hi = lo;
    u32 i, in = 0, out = 0, high = 0;
    for (i = 1; i < n; i++) {
        const f32 y = F32(v, 40 * i + 4);
        if (y < lo) lo = y;
        if (y > hi) hi = y;
    }
    if (hi - lo < 0.3f * most) return 0;
    for (i = 0; i < n; i++) {
        const f32 p = F32(v, 40 * i) - x, q = F32(v, 40 * i + 8) - z, far = dx_sqrt(p * p + q * q), up = (F32(v, 40 * i + 4) - lo) / (hi - lo);
        const u32 at = 1u << (u32)(up * 7.999f);
        if (far < 0.12f * most) in |= at;
        if (far > 0.75f * most) out |= at;
        if (far < 0.3f * most && up > 0.5f) high = 1;
    }
    return hi - lo > most ? (in & out) == 255 : hi - lo < 0.8f * most && !high;
}
static u8* dxl_rim(DxRun* run, const DxInst* e, u8* r, u8* blob, const u8* me, const DxlFrame* f)
{
    static struct { const u8* me; u32 n; f32 first, last, x, z, reach; } kept[8];
    static u32 turn, room, used;
    const u8 *v = blob + U32(me, 8), *c = blob + U32(me, 12);
    const u32 n = U32(me, 0), ain = U8(r, R_PRIM_AIN);
    f32 at[3], len[3], reach, p, q;
    u32 i, k, b, gone = 0;
    u8* out;
    /* (its program: where one of these rings has its own, it takes the corners' alpha as a factor, or not at all, and the ring stays) */
    if (!dx_near_fade || n < 24 || n > 2400 || !U32(me, 0x14) || U8(r, R_FOLLOW) != 1 || (!dxl_graph && (U8(r, R_PRIM_ABLEND) || (ain && ain != 2))) ||
        run->set[e->set].hung || !dx_max_script(dx_stage(dxl_ri)) || room == 1) return 0;
    for (b = 0; b < 8 && (kept[b].me != me || kept[b].n != n || kept[b].first != F32(v, 0) || kept[b].last != F32(v, 40 * n - 40)); b++) {}
    if (b == 8) {                                         /* (a ring: nothing of it within three tenths of its reach of its middle) */
        f32 lo[2], hi[2], least = 1e18f, most = 0.0f;
        b = turn++ & 7;
        kept[b].me = me; kept[b].n = n; kept[b].first = F32(v, 0); kept[b].last = F32(v, 40 * n - 40);
        for (k = 0; k < 2; k++) lo[k] = hi[k] = F32(v, 8 * k);
        for (i = 1; i < n; i++) for (k = 0; k < 2; k++) {
            const f32 x = F32(v, 40 * i + 8 * k);
            if (x < lo[k]) lo[k] = x;
            if (x > hi[k]) hi[k] = x;
        }
        kept[b].x = 0.5f * (lo[0] + hi[0]); kept[b].z = 0.5f * (lo[1] + hi[1]);
        for (i = 0; i < n; i++) {
            p = F32(v, 40 * i) - kept[b].x; q = F32(v, 40 * i + 8) - kept[b].z;
            p = dx_sqrt(p * p + q * q);
            if (p < least) least = p;
            if (p > most) most = p;
        }
        kept[b].reach = least < 0.3f * most && !(colo_dynamax_sheets() && dxl_whirl(v, n, kept[b].x, kept[b].z, most)) ? 0.0f : most;
    }
    if (!(kept[b].reach > 0.0f)) return 0;
    for (k = 0; k < 3; k++) {                             /* (the lens in the mesh's own measure) */
        const f32 d = f->m[0][k] * f->m[0][k] + f->m[1][k] * f->m[1][k] + f->m[2][k] * f->m[2][k];
        if (d < 1e-12f) return 0;
        at[k] = -(f->c[0] * f->m[0][k] + f->c[1] * f->m[1][k] + f->c[2] * f->m[2][k]) / d;
        len[k] = dx_sqrt(d);
    }
    at[0] -= 0.5f * F32(r, R_PIVOT); at[1] -= 0.5f * F32(r, R_PIVOT + 4);
    reach = kept[b].reach * (len[0] > len[2] ? len[0] : len[2]);
    p = (at[0] - kept[b].x) * len[0]; q = (at[2] - kept[b].z) * len[2];
    if (dx_sqrt(p * p + q * q) > 1.7f * reach) return 0;
    if (!room && !(room = colo_dynamax_rims(DXL_RIMS))) { room = 1; return 0; }
    if (used + 4 * n > DXL_RIMS) used = 0;                /* (room for some frames: the renderer reads them only later) */
    out = (u8*)(room + used);
    for (i = 0; i < n; i++) {
        const f32 x = (F32(v, 40 * i) - at[0]) * len[0], y = (F32(v, 40 * i + 4) - at[1]) * len[1], z = (F32(v, 40 * i + 8) - at[2]) * len[2];
        const f32 d = dx_sqrt(x * x + y * y + z * z);
        f32 a = ain && !dxl_graph ? 255.0f : (f32)c[4 * i + 3];
        if (d < 0.85f * reach) {
            const f32 w = dx_clamp01((d / (reach * (1.0f - 0.5f * dx_abs(y) / (d > 1e-3f ? d : 1e-3f))) - 0.42f) / 0.43f);
            if (w < 1.0f) { a *= w; gone = 1; }
        }
        for (k = 0; k < 3; k++) out[4 * i + k] = c[4 * i + k];
        out[4 * i + 3] = (u8)(a + 0.5f);
    }
    if (!gone) return 0;
    DCFlushRange(out, 4 * n);
    used += 4 * n;
    return out;
}
/* a mesh as it is set up: its display list, or its indices each time */
static void dxl_mesh_go(const u8* blob, const u8* me, const u32* li)
{
    const u16* id = (const u16*)(blob + U32(me, 16));
    const u32 ni = U32(me, 4) / 3 * 3, nv = U32(me, 0), col = U32(me, 0x14);
    u32 i, base = 0;
    colo_fx_layer_send(dxl_graph ? LW_OWN : dxl_last > 1 || dxl_whole ? LW_ALL : LW_MESH);
    if (li && li[0]) { GXCallDisplayList((void*)li[0], li[1]); dxl_bytes += 200; return; }
    while (base < ni) {
        u32 cnt = ni - base > 63000 ? 63000 : ni - base;
        GXBegin(0x90, 7, (u16)cnt);
        for (i = 0; i < cnt; i++) {
            u32 v = id[base + i];
            if (v >= nv) v = 0;
            GXCmd1u32(v * 0x10001u); GXCmd1u32(v * 0x10001u);
            if (col) GXCmd1u16((u16)v);
        }
        GXEnd();
        base += cnt;
    }
    dxl_bytes += ni * (col ? 10 : 8);
}
/* ---- what stands behind a dome of light ----
 * Max Lightning, Volt Crash and Stun Shock lay a dome over everything round the target, Max Phantasm and Terror a black ball: no picture, no rim, no soft edge, one
 * colour (the source has them as even and as hard, and calls each "bom_center.."). They leave no depth (the ball asks for none; the dome is not tested, and then the
 * graphics chip writes none), so what is drawn after them and stands behind them is seen before them. In the source that is the smoke of the strike ("..hit_shock",
 * a shell that runs out to 48 m), whole and low at the dome's foot. Here the stands and the people in them cut that smoke, and our lens looks down on it: shreds
 * with a straight lower edge and the outlines of the people hung before the dome. So its far side leaves its depth: what is in the dome is seen as before, what is
 * behind it is not. COLO_DYNAMAX_BEHIND=0: it leaves none, as before. */
static void dxl_mesh_far(const u8* r, const u8* blob, const u8* me, const u32* li, f32 fade)
{
    colo_fx_layer_f(LV(0, 1), 4.0f);                      /* (tested, leaves its depth; nothing of it is cut away, and nothing is seen) */
    colo_fx_layer_f(LV(18, 1), 0.001f);
    GXSetCullMode(2);
    dxl_mesh_go(blob, me, li);
    colo_fx_layer_f(LV(0, 1), (f32)(dxl_dome & 0xFFFF));
    colo_fx_layer_f(LV(18, 1), fade);
    GXSetCullMode(U8(r, R_CULL) <= 2 ? U8(r, R_CULL) : 0);
}
static void dxl_meshes(DxWork* w, DxRun* run, DxInst* e, u8* r, u8* emit, u8* blob, u8* tex[3], u8* me, f32 view[3][4],
                       f32 unit, u32 ri, u32 n)
{
    s32 mi = S16(r, R_MESH);
    u32 col = U32(me, 0x14), at, i, k, s;
    u32* li = dxl_list[ri][mi < DXL_MESHES ? mi : 0];
    u8* vb = blob + U32(me, 8);
    f32 has = 0.0f;
    if (!U32(me, 0) || U32(me, 4) < 3) return;
    for (s = 0; s < 3; s++) if (tex[s]) has += (f32)(1u << s);
    if (col) colo_fx_layer_f(LV(0, 3), has + 8.0f);
    dxl_fore_of(run, e, view);
    dxl_desc(col ? 4 : 3);
    GXSetArray(9, vb, 40);
    GXSetArray(10, vb + 12, 40);
    if (col) GXSetArray(11, blob + U32(me, 12), 4);
    GXSetArray(13, vb + 24, 40);
    GXSetArray(14, vb + 32, 40);
    for (at = 0; at < n; at++) {
        DxP* p = &w->pool[dxl_order[at]];
        DxlLook* L = &dxl_looks[at];
        DxlFrame f;
        u8* rim;
        dxl_frame(run, e, r, emit, p, L, view, unit, &f);
        rim = dxl_rim(run, e, r, blob, me, &f);
        L->fade *= dxl_brushed(run, e, r, blob, me, &f) * dxl_hood(run, e, r, blob, me, &f, view);
        dxl_hall(run, e, blob, me, &f, view);
        if (L->fade <= 0.0f && (U8(r, R_FLAGS) & (RF_NEW | RF_OPAQUE | RF_TEST)) != (RF_NEW | RF_OPAQUE)) continue;
        if (n == 1 && run->set[e->set].hung && F32(r, R_PIVOT) == 0.0f && F32(r, R_PIVOT + 4) == 0.0f) { f32 box[4]; if (dxl_flat(blob, me, box)) dxl_reach(run, &f, box); }
        for (s = 0; s < 3; s++) if (tex[s]) { DxlUv uv; dxl_uv(r, p, s, &uv); dxl_mesh_uv(&uv, s, U8(r, R_UV_CHANNEL + s), f.size); }
        for (k = 0; k < 4; k++) { colo_fx_layer_f(LV(16, k), L->c0[k]); colo_fx_layer_f(LV(17, k), L->c1[k]); }
        colo_fx_layer_f(LV(18, 0), L->strength);
        colo_fx_layer_f(LV(18, 1), L->fade);
        if (dxl_fore.fore > 0.0f) {
            const f32 (*q)[3] = dxl_ends(vb, U32(me, 0));
            f32 v[DXL_ENDS][3];
            for (i = 0; i < DXL_ENDS; i++) for (k = 0; k < 3; k++)
                v[i][k] = f.c[k] + f.m[k][0] * (q[i][0] + 0.5f * F32(r, R_PIVOT)) + f.m[k][1] * (q[i][1] + 0.5f * F32(r, R_PIVOT + 4)) + f.m[k][2] * q[i][2];
            colo_fx_layer_f(LV(7, 3), f.off + dxl_forth((const f32 (*)[3])v, DXL_ENDS, f.off, DXL_SOLID));
        }
        else colo_fx_layer_f(LV(7, 3), f.off);
        if (dxl_shell) {                                  /* (one depth for all of it, but for a hundredth of its own) */
            const u32 held = dxl_behind > 0.0f && dxl_far_side(vb, U32(me, 0), &f) > dxl_behind;
            if (held) colo_fx_layer_f(LV(7, 3), -dxl_behind);
            colo_fx_layer_f(LV(18, 3), held ? 0.01f : dx_zpull);
        }
        for (i = 0; i < 3; i++) {
            for (k = 0; k < 3; k++) colo_fx_layer_f(LV(25 + i, k), f.m[i][k]);
            colo_fx_layer_f(LV(25 + i, 3), f.c[i] + 0.5f * (f.m[i][0] * F32(r, R_PIVOT) + f.m[i][1] * F32(r, R_PIVOT + 4)));
            colo_fx_layer_f(LV(19, i), f.stretch != 0.0f ? f.way[i] : 0.0f);
            colo_fx_layer_f(LV(20, i), f.c[i]);
        }
        colo_fx_layer_f(LV(19, 3), f.stretch);
        if (dxl_sways) {
            const f32* K = (const f32*)(dx_ext(blob, e->rec, DXT('C', 'S', 'D', 'P')) + 4 * 36);
            colo_fx_layer_f(LV(5, 3), 2.0f);
            colo_fx_layer_f(LV(20, 3), dx_fmod1((f32)p->age * K[0] * K[3] / DX_TAU) * DX_TAU);
            colo_fx_layer_f(LV(21, 3), dx_fmod1((f32)p->age * K[0] * K[1] / DX_TAU) * DX_TAU);
            colo_fx_layer_f(LV(23, 3), K[3]);
            for (k = 0; k < 3; k++) colo_fx_layer_f(LV(24, k), f.size[k] * K[2]);
            colo_fx_layer_f(LV(24, 3), K[1]);
        }
        else if (dxl_melts && col) {                      /* (on its finished height over the floor its set stands on) */
            const f32* K = (const f32*)(dx_ext(blob, e->rec, DXT('C', 'S', 'D', 'P')) + 4 * 12);
            const DxSet* s0 = &run->set[e->set];
            f32 floor = 0.0f;
            colo_fx_layer_f(LV(5, 3), 3.0f);
            colo_fx_layer_f(LV(20, 3), (f32)p->age / K[0]);
            colo_fx_layer_f(LV(21, 3), (f32)p->age * K[1] * s0->unit);
            for (k = 0; k < 3; k++) {
                colo_fx_layer_f(LV(24, k), view[k][1]);
                floor += view[k][1] * (view[k][0] * s0->m[0][3] + view[k][1] * s0->m[1][3] + view[k][2] * s0->m[2][3] + view[k][3]);
            }
            colo_fx_layer_f(LV(24, 3), floor);
        }
        if (dxl_graph) {
            colo_fx_layer_f(LV(29, 3), L->strength); colo_fx_layer_f(LV(30, 3), L->more[0]); colo_fx_layer_f(LV(31, 3), L->more[1]);
            if (dxl_need & DXN_WHEN) {
                colo_fx_layer_f(LV(21, 0), (f32)p->age); colo_fx_layer_f(LV(21, 1), (f32)p->life);
                colo_fx_layer_f(LV(21, 2), (f32)p->age / (f32)(p->life > 0 ? p->life : 1));
                for (k = 0; k < 4; k++) colo_fx_layer_f(LV(22, k), p->rnd[k]);
            }
        }
        if (rim) { GXSetArray(11, rim, 4); colo_fx_layer_f(LV(3, 3), 0.0f); }      /* (its corners' own alphas) */
        dxl_mesh_go(blob, me, !rim && mi < DXL_MESHES ? li : 0);
        if (dxl_dome && L->fade * L->c0[3] > 0.9f) dxl_mesh_far(r, blob, me, !rim && mi < DXL_MESHES ? li : 0, L->fade);
        if (rim) { GXSetArray(11, blob + U32(me, 12), 4); colo_fx_layer_f(LV(3, 3), (f32)U8(r, R_PRIM_AIN)); }
        dx_dbg_verts += U32(me, 4);
    }
}
#include "dmxribbon.inc"
static void dxl_emitter(DxWork* w, DxRun* run, DxInst* e, u8* blob, f32 view[3][4])
{
    const DxSet* own = &run->set[e->set];
    u8* r = dx_rec(blob, e->rec);
    const u8* set = dx_pset(blob, run->set[e->set].pset);
    u8* me = dx_mesh(blob, S16(r, R_MESH));
    u8* emit;
    u8* tex[3];
    u32 n = 0, ap = U8(r, R_ALPHA_PROC), room, kind;
    u8* rib = 0;
    f32 unit;
    s16 pi;
    if (e->first_p < 0) return;
    /* An emitter whose set was told to stop is gone when its alpha has faded out, one that is drawn without blending too (nothing
     * else would take it away: Ice Spinner's wheel, whose life is 500, stopped at 178 and hung over the target to 255). */
    if ((U8(r, R_FLAGS) & RF_NEW) && e->stopped && U8(r, R_FADE_ALPHA) && e->time - e->stop_time >= (S32(r, R_FADE_TIME) > 1 ? S32(r, R_FADE_TIME) : 1)) return;
    dxl_eye = own->hung ? own->unit * run->lens : run->shot > 0.0f ? run->shot : run->dunit;
    dxl_far = dxl_eye > 0.0f ? dxl_eye : own->unit;
    if (U8(r, R_FLAGS) & RF_NEW) { if (U8(r, R_FLAGS) & RF_UNDRAWN) return; }
    else if (S16(r, R_CHILD_COUNT) && !me && S16(r, R_TEX) < 0 && S16(r, R_TEX + 2) < 0 && S16(r, R_TEX + 4) < 0 &&
             U8(r, R_COLOR_PROC) == 1) return;            /* (an old file: a bare card that only carries its children) */
    if ((U8(r, R_FLAGS) & RF_NEW) && (rib = dxf_ribbon(blob, e->rec, &kind))) me = 0;
    for (pi = e->first_p; pi >= 0 && n < DX_POOL; pi = w->pool[pi].next)
        if (w->pool[pi].age < w->pool[pi].life) dxl_order[n++] = pi;    /* (as the programs: at the age of its life it is there no more; the step keeps it that frame for the children that start at its end) */
    if (!rib || kind != 1) dxl_sort(w, e, r, view, U8(r, R_SORT), n);
    emit = dx_ext(blob, e->rec, DXT('E', 'M', 'I', 'T'));
    dxl_cm = dxl_source(blob, e->rec, set);
    dxl_src_unit = own->unit * dxl_cm;
    dxl_program(r, blob, e->rec, emit, set);
    dxl_metres = dxl_source(blob, e->rec, set) == 100.0f;
    dxl_tiled = 0;
    if (emit && U32(emit, -4) > 42) {
        u32 s;
        dxl_tiled = U32(emit, 4 * 42) >> 3 & 63;
        for (s = 0; s < 3; s++) if (U8(r, R_SPHERE + s)) dxl_tiled &= ~(9u << s);
    }
    if (emit && U32(emit, 4 * 10) == 1) dxf_emitter(&dxl_ctx, run, e, r, blob);
    if (U8(r, R_FLAGS) & RF_NEW) dxl_track1 = dx_ext(blob, e->rec, DXT('E', 'A', 'A', '1'));
    dxl_shell = dxl_is_shell(set, r);
    dxl_puff = dxl_is_puff(set, r, me != 0);
    dxl_room = dxl_is_hall(set);
    dxl_behind = 0.0f;
    if (dxl_shell && me && (dxl_behind = colo_battle_depth(view[2][0], view[2][1], view[2][2], view[2][3])) > 0.0f) dxl_behind += 8.0f;
    {   /* their looks; what cannot be seen is left out */
        u32 i, m = 0, solid = (U8(r, R_FLAGS) & (RF_NEW | RF_OPAQUE | RF_TEST)) == (RF_NEW | RF_OPAQUE);
        for (i = 0; i < n; i++) {
            DxlLook* L = &dxl_looks[m];
            dxl_look(e, r, &w->pool[dxl_order[i]], L);
            if (dxl_shell) L->fade *= 1.0f - dx_smooth((f32)((s32)run->frame - DXL_SHELL_FULL) / (f32)(DXL_SHELL_GONE - DXL_SHELL_FULL));
            if (solid) ;
            else if (L->fade <= 0.0f || (ap < 2 && L->c0[3] <= 0.0f) || ((ap == 1 || ap >= 3) && L->c1[3] <= 0.0f)) continue;
            dxl_order[m++] = dxl_order[i];
        }
        n = m;
        dxl_track1 = 0;
    }
    if (!n) return;
    if (!me) {   /* what the pass's buffer still holds (6 MiB in all) */
        room = dxl_bytes < 0x480000 ? (0x480000 - dxl_bytes) / 352 : 0;
        if (n > room) { colo_fx_layer_note(1, e->rec, n, room); n = room; if (!n) return; }
        if (n > 16000) n = 16000;
    }
    dx_slots(r, blob, tex);
    unit = run->set[e->set].unit * dxl_metre(blob, e->rec, set);
    dxl_keeps(r, own->hung || rib);                        /* (no ribbon of the packs bends the picture) */
    dxl_material(r, blob, tex, unit, me != 0);
    if (dxl_whole) dxl_bodies(view);
    /* `avoid_z_fighting`: the program takes a fixed number from the clip z, and that is the same share of the distance everywhere;
     * the picture stays, only its depth stands nearer the eye. How much the engine hands over is in no file: 2 %, so that the ice
     * of ew549, which lies 1 cm UNDER the floor, shows from its own camera, 1 m high. (A ribbon's program ignores the switch.) */
    if (!rib && (U8(r, R_BITS2) & 128)) colo_fx_layer_f(LV(18, 3), dx_zpull * 0.98f);
    if (dxl_graph || dxl_last > 1) dxl_numbers(run, e, blob, e->rec, view);
    dxl_traced = !rib && colo_fx_trace((u32)set, (u32)r, (u32)run->frame, n);
    if (rib) dxr_draw(w, run, e, r, rib, kind, tex, view, unit, n);
    else if (me) dxl_meshes(w, run, e, r, emit, blob, tex, me, view, unit, dxl_ri, n);
    else dxl_cards(w, run, e, r, emit, tex, view, unit, n);
}
/* At a run's first pass the renderer is told what every emitter of its script will be drawn with (word 1; gx_layer.inc: layerPrepare), those of the sets that
 * start first first. What their draws want (a program for just those settings, its pipeline) is then made on other threads before it is needed. Nothing is drawn. */
static void dxl_tell_set(u8* blob, u32 ps, u32 hung)
{
    const u8* set = dx_pset(blob, ps);
    u32 first = U16(set, 0x30), cnt = U16(set, 0x32), j, kind;
    u8* tex[3];
    for (j = 0; j < cnt; j++) {
        u32 rec = first + j;
        u8* r = dx_rec(blob, rec);
        u8* me = dx_mesh(blob, S16(r, R_MESH));
        if (U8(r, R_FLAGS) & RF_NEW) {
            if (U8(r, R_FLAGS) & RF_UNDRAWN) continue;
            if (dxf_ribbon(blob, rec, &kind)) me = 0;
        }
        dxl_program(r, blob, rec, dx_ext(blob, rec, DXT('E', 'M', 'I', 'T')), set);
        dx_slots(r, blob, tex);
        dxl_keeps(r, hung);
        dxl_shell = dxl_is_shell(set, r);
        dxl_puff = dxl_is_puff(set, r, me != 0);
        dxl_room = dxl_is_hall(set);
        dxl_material(r, blob, tex, 1.0f, me != 0);
        kind = U8(r, R_FRESNEL_ON) || dxl_graph || dxl_last > 1 ? 2 : 1;
        if (me) {
            kind = U32(me, 0x14) ? 4 : 3;
            if (kind == 4) colo_fx_layer_f(LV(0, 3), (f32)((tex[0] ? 1 : 0) + (tex[1] ? 2 : 0) + (tex[2] ? 4 : 0) + 8));
        }
        colo_fx_layer_send(LW_QUAD);
        colo_fx_layer_u(1, kind); colo_fx_layer_send(2);
        colo_fx_layer_u(1, 0); colo_fx_layer_send(2);
    }
}
static void dxl_tell(u32 ri, u8* blob)
{
    u8* st = dx_stage(ri);
    u8* place = (u8*)SW(st, DX_W_PLACE);
    u8* ents = (u8*)SW(st, DX_W_PLACE_BASE) + U32(place, 0x24);
    u32 n = U32(place, 0x20), nset = U32(blob, 0x08), i, k, ps;
    s32 at = -0x8000, next;
    static u8 seen[256];
    if (dxl_told[ri]) return;
    dxl_told[ri] = 1;
    if (n > DX_SETS) n = DX_SETS;
    for (i = 0; i < 256; i++) seen[i] = 0;
    for (;; at = next + 1) {
        next = 0x8000;
        for (i = 0; i < n; i++) { u8* ent = ents + 0x50 * i; if (U8(ent, 0x37) != 1 && S16(ent, 0x30) >= at && S16(ent, 0x30) < next) next = S16(ent, 0x30); }
        if (next == 0x8000) return;
        for (i = 0; i < n; i++) {
            u8* ent = ents + 0x50 * i;
            if (U8(ent, 0x37) == 1 || S16(ent, 0x30) != next || (U8(ent, 0x36) && U8(ent, 0x36) != SW(st, DX_W_TSIZE))) continue;
            for (ps = 0; ps < nset && ps < 256; ps++) {
                u8* pse = dx_pset(blob, ps);
                for (k = 0; k < 47 && pse[k] == ent[k] && ent[k]; k++) {}
                if (pse[k] == ent[k]) break;
            }
            if (ps >= nset || ps >= 256 || seen[ps]) continue;
            seen[ps] = 1;
            dxl_tell_set(blob, ps, U8(ent, 0x38) && U8((u8*)SW(st, DX_W_PLACE_BASE) + U32(ent, 0x3C), 4) == 8);
        }
    }
}
static u32 dxl_pass;                                     /* the pass now drawn (dxf_pass) */
/* an emitter, then its particles' own, then those whose particle is gone; of all these only what belongs to the pass */
static void dxl_inst(DxWork* w, DxRun* run, s16 ii, u8* blob, f32 view[3][4]);
/* What hangs on the camera (a red fill behind the blows, streaks round the picture) lies a hand's breadth before the lens: placed by
 * the camera of one picture and drawn with that of the next, it slips aside whenever the shot moves or shakes. So with the view it was
 * placed with; and it is laid out for the script's lens: its depth by our lens over that, and it fills ours the same way. */
/* A sheet without any picture that hangs there is a curtain: G-Max Snooze's and Max Phantasm's black at the end, 50 cm wide 50 cm before the
 * lens, behind which the script gives the arena and its camera back. That is all of the picture in the battle's own shot (30 degrees),
 * but two fifths of its width under the 70 degrees that still count 16 and 3 ticks before. So its set always lies as in the battle's shot. */
static u32 dxl_curtain(DxWork* w, DxRun* run, s16 ii, u8* blob)
{
    const u8* set = dx_pset(blob, run->set[w->inst[ii].set].pset);
    u32 j, first = U16(set, 0x30), n = U16(set, 0x32);
    for (j = 0; j < n; j++) {
        const u8* r = dx_rec(blob, first + j);
        if (S16(r, R_PARENT) < 0 && S16(r, R_MESH) < 0 && !U16(r, R_CHILD_COUNT) && U8(r, R_COLOR_PROC) == 1 &&
            S16(r, R_TEX) < 0 && S16(r, R_TEX + 2) < 0 && S16(r, R_TEX + 4) < 0) return 1;
    }
    return 0;
}
static void dxl_top(DxWork* w, DxRun* run, s16 ii, u8* blob, f32 view[3][4])
{
    if (run->set[w->inst[ii].set].hung) {
        f32 lens = run->lens > 0.0f ? run->lens : 1.0f;
        f32 now[3][4], own[3][4];
        u32 i, j;
        for (i = 0; i < 3; i++) for (j = 0; j < 4; j++) { now[i][j] = run->view[i][j]; own[i][j] = run->step[i][j]; }
        dx_take_view(run, own);
        if (run->edge[1] > 0.0f && dxl_curtain(w, run, ii, blob)) {
            const f32 battle = 0.26795f / run->edge[1];                     /* (tan of half of 30 degrees over ours) */
            if (battle < lens) lens = battle;
        }
        for (j = 0; j < 4; j++) own[2][j] *= lens;
        dxl_inst(w, run, ii, blob, own);
        dx_take_view(run, now);
        return;
    }
    dxl_inst(w, run, ii, blob, view);
}
static void dxl_inst(DxWork* w, DxRun* run, s16 ii, u8* blob, f32 view[3][4])
{
    DxInst* e = &w->inst[ii];
    s16 pi, o;
    u32 k, before = 0;
    u8* r = dx_rec(blob, e->rec);
    if (S16(r, R_CHILD_COUNT)) {                          /* (children the source draws before their parent) */
        for (pi = e->first_p; pi >= 0; pi = w->pool[pi].next) for (k = 0; k < w->pool[pi].nkid; k++) {
            s16 c = w->pool[pi].kid[k];
            u8* em = c >= 0 ? dx_ext(blob, w->inst[c].rec, DXT('E', 'M', 'I', 'T')) : 0;
            if (em && U32(em, 4 * 18)) { dxl_inst(w, run, c, blob, view); before = 1; }
        }
    }
    if (e->pass == dxl_pass) {
        if (e->first_p >= 0) {
            const u32 of = e->set | (u32)dxl_pass << 16;
            if (!e->bends) { if (of != dxl_bent) dxl_new = 1; }
            else if (dxl_new && of != dxl_bent && dxl_shown - dxl_shown_at < 4) { dxl_shown++; dxl_new = 0; dxl_bent = of; }
        }
        dxl_again = e->bends ? dxl_shown + 1 : 0;
        dxl_emitter(w, run, e, blob, view);
    }
    if (S16(r, R_CHILD_COUNT)) for (pi = e->first_p; pi >= 0; pi = w->pool[pi].next) for (k = 0; k < w->pool[pi].nkid; k++) {
        s16 c = w->pool[pi].kid[k];
        if (c < 0) continue;
        if (before) { u8* em = dx_ext(blob, w->inst[c].rec, DXT('E', 'M', 'I', 'T')); if (em && U32(em, 4 * 18)) continue; }
        dxl_inst(w, run, c, blob, view);
    }
    for (o = e->orphans; o >= 0; o = w->inst[o].next) dxl_inst(w, run, o, blob, view);
}
#include "dmxlamps.inc"
