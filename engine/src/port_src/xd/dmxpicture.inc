/* What a move does to the whole picture (part of dmxfx.c): the streaks towards a point at a blow, the last picture laid
 * over the new one, the red and blue of it drawn apart, its colours changed, its negative for a tick or two at the hit.
 *
 * The scripts' own rows (dmxpicdata.inc); the renderer does it over everything the picture
 * holds at that point (gx_layer.inc layerPicture): stage, Pokemon and effects, before the script's fades and the game's
 * own windows. COLO_FX_PICTURE=0 leaves it out. */
typedef struct { s16 a, b; u8 kind, size, ease, pad; f32 v[6]; } DxpRow;
typedef struct { u32 key; u16 first, n; } DxpKey;
#include "dmxpicdata.inc"

enum { DXP_BLUR_ON = 1, DXP_BLUR, DXP_TRAIL_ON, DXP_TRAIL, DXP_GRADE_ON, DXP_GRADE, DXP_GRADE2, DXP_SPLIT_ON, DXP_SPLIT, DXP_END };
typedef struct {
    u8 blur_on, trail_on, grade_on, split_on, trail_soon;
    f32 blur[5];     /* centre x, y (right and up), length, amount, samples (1: a single ghost) */
    f32 trail[6];    /* strength, turn, zoom, red, green, blue */
    f32 grade[12];   /* gain, offset; saturation, contrast, exposure, kelvin, tint, negative */
    f32 split[2];
} DxpState;
static const DxpKey* dxp_key[DX_RUNS];
static const u8* dxp_name[DX_RUNS];
static u32 dxp_serial[DX_RUNS];
static s32 dxp_last[DX_RUNS];

static const DxpKey* dxp_find(const u8* name)
{
    u32 h = 0x811C9DC5u, i, lo = 0, hi = sizeof dxp_keys / sizeof dxp_keys[0];
    for (i = 0; i < 32 && name[i]; i++) h = (h ^ name[i]) * 0x01000193u;
    while (lo < hi) {
        const u32 mid = (lo + hi) / 2;
        if (dxp_keys[mid].key < h) lo = mid + 1; else hi = mid;
    }
    return lo < sizeof dxp_keys / sizeof dxp_keys[0] && dxp_keys[lo].key == h ? &dxp_keys[lo] : 0;
}
/* the rows up to frame f, one after another: each leads from what it finds to its own numbers */
static void dxp_state(const DxpKey* k, s32 f, u32 tsize, DxpState* o)
{
    u32 i, j;
    for (i = 0; i < sizeof *o; i++) ((u8*)o)[i] = 0;
    o->trail[2] = o->trail[3] = o->trail[4] = o->trail[5] = 1.0f;
    for (j = 0; j < 3; j++) { o->grade[j] = 1.0f; o->grade[6 + j] = 1.0f; }
    o->grade[9] = 6500.0f;
    for (i = 0; i < k->n; i++) {
        const DxpRow* r = &dxp_rows[k->first + i];
        f32* to = 0;
        u32 n = 0;
        if (r->size && r->size != tsize) continue;
        if (r->kind == DXP_TRAIL && r->v[0] > 0.0f && r->a <= f + 4 && r->b >= f) o->trail_soon = 1;
        if (r->a > f) continue;                       /* (sorted by their start: only the test above still looks ahead) */
        switch (r->kind) {
        /* (one with a span is on for as long as that) */
        /* ... and switched on again it starts from nothing: the scripts end a jolt that way (Anchor Shot at 85, Moongeist Beam at 70) */
        case DXP_BLUR_ON: o->blur_on = r->v[0] > 0.0f && (r->b <= r->a || f <= r->b); for (j = 0; j < 5; j++) o->blur[j] = 0.0f; break;
        case DXP_TRAIL_ON: o->trail_on = r->v[0] > 0.0f && (r->b <= r->a || f <= r->b); for (j = 0; j < 6; j++) o->trail[j] = j < 2 ? 0.0f : 1.0f; break;
        case DXP_GRADE_ON: o->grade_on = r->v[0] > 0.0f && (r->b <= r->a || f <= r->b); for (j = 0; j < 12; j++) o->grade[j] = j < 3 || (j > 5 && j < 9) ? 1.0f : j == 9 ? 6500.0f : 0.0f; break;
        case DXP_SPLIT_ON: o->split_on = r->v[0] > 0.0f && (r->b <= r->a || f <= r->b); o->split[0] = o->split[1] = 0.0f; break;
        case DXP_END: o->blur_on = o->trail_on = o->grade_on = o->split_on = 0; break;
        case DXP_BLUR: to = o->blur; n = 4; o->blur[4] = r->v[4]; break;
        case DXP_TRAIL: to = o->trail; n = 6; break;
        case DXP_GRADE: to = o->grade; n = 6; break;
        case DXP_GRADE2: to = o->grade + 6; n = 6; break;
        case DXP_SPLIT: to = o->split; n = 2; break;
        }
        if (to) {
            const f32 t = r->b > r->a && f < r->b ? dm_ease(r->ease, (f32)(f - r->a) / (f32)(r->b - r->a)) : 1.0f;
            for (j = 0; j < n; j++) to[j] += (r->v[j] - to[j]) * t;
        }
    }
}
/* the light of a body at so many kelvin beside one at 6,500, as bright as before */
static void dxp_kelvin(f32 k, f32 out[3])
{
    static const f32 at[6][4] = { { 2000.0f, 1.0f, 0.54f, 0.06f }, { 3000.0f, 1.0f, 0.71f, 0.42f }, { 4000.0f, 1.0f, 0.82f, 0.64f },
                                  { 5000.0f, 1.0f, 0.90f, 0.81f }, { 6500.0f, 1.0f, 1.0f, 1.0f }, { 10000.0f, 0.79f, 0.86f, 1.0f } };
    u32 i, j;
    f32 t, l;
    if (k <= 1.0f) k = 6500.0f;
    if (k < at[0][0]) k = at[0][0];
    if (k > at[5][0]) k = at[5][0];
    for (i = 0; i < 4 && k > at[i + 1][0]; i++) {}
    t = (k - at[i][0]) / (at[i + 1][0] - at[i][0]);
    for (j = 0; j < 3; j++) out[j] = at[i][1 + j] + (at[i + 1][1 + j] - at[i][1 + j]) * t;
    l = 0.2126f * out[0] + 0.7152f * out[1] + 0.0722f * out[2];
    for (j = 0; j < 3; j++) out[j] /= l;
}
/* a run began: what lay in the last picture before it is no business of its own */
static void dxp_start(u32 ri) { dxp_name[ri] = 0; dxp_key[ri] = 0; dxp_last[ri] = -1; }

/* How far red and blue are drawn apart for a script's number. The scripts hold .02 for a second and jolt with .1 to .4; what the number means
 * is not in the files. Taken as it stands (a share of the way from the middle) the small ones are right and .4 tears the picture to pieces: so
 * the large ones grow ever slower, .02 stays .018, .1 becomes .06, .4 becomes .11 (5 hundredths of the picture's width at its edge) */
extern f32 colo_moves_smear(u32 run);              /* (host/move_fell.inc) */
static f32 dxp_apart(f32 v) { return v > 0.0f ? v * 0.15f / (0.15f + v) : 0.0f; }
static void dxp_draw(u32 ri, DxRun* run, f32 view[3][4])
{
    u8* st = dx_stage(ri);
    const u8* name = (const u8*)SW(st, DX_W_PLACE);
    const s32 f = (s32)run->frame - 1;
    static u32 serial;
    DxpState s;
    f32 wb[3], one[4] = { 0.0f, 0.0f, 0.0f, 0.02f };
    u32 bits = 0, i;
    if (!dx_exact || !name) return;
    if (dxp_name[ri] != name || f < dxp_last[ri]) { dxp_name[ri] = name; dxp_key[ri] = dxp_find(name); dxp_serial[ri] = ++serial; }
    dxp_last[ri] = f;
    if (!dxp_key[ri]) return;
    dxp_state(dxp_key[ri], f, SW(st, DX_W_TSIZE), &s);
    s.trail[0] *= colo_moves_smear(ri);
    if (s.trail_on && (s.trail[0] > 0.002f || s.trail_soon)) bits |= 1;    /* (a little before it is seen too: it needs a last picture) */
    if (s.blur_on && s.blur[2] > 0.0005f && s.blur[3] > 0.004f) bits |= 2;
    if (s.split_on && (s.split[0] > 0.0005f || s.split[1] > 0.0005f)) bits |= 4;
    if (s.grade_on) {
        for (i = 0; i < 9; i++) if (dx_abs(s.grade[i] - (i >= 3 && i < 6 ? 0.0f : 1.0f)) > 0.002f) bits |= 8;
        if (dx_abs(s.grade[9] - 6500.0f) > 20.0f && s.grade[9] > 1.0f) bits |= 8;
        if (s.grade[11] > 0.5f) bits |= 16;
    }
    if (!bits) return;
    dxp_kelvin(s.grade[9], wb);
    colo_fx_layer_begin();
    colo_fx_layer_u(0, 2);
#define DXP_F(vec, k, x) colo_fx_layer_f(4 + 4 * (vec) + (k), (x))
    DXP_F(0, 0, (f32)bits); DXP_F(0, 1, (f32)f); DXP_F(0, 2, (f32)(dxp_serial[ri] & 0xFFFF));
    DXP_F(1, 0, dx_clamp01(s.trail[0])); DXP_F(1, 1, s.trail[1]); DXP_F(1, 2, s.trail[2]);
    for (i = 0; i < 3; i++) DXP_F(2, i, s.trail[3 + i]);
    DXP_F(3, 0, 0.5f + 0.5f * s.blur[0]); DXP_F(3, 1, 0.5f - 0.5f * s.blur[1]); DXP_F(3, 2, s.blur[2]); DXP_F(3, 3, dx_clamp01(s.blur[3]));
    DXP_F(4, 0, dxp_apart(s.split[0])); DXP_F(4, 1, dxp_apart(s.split[1])); DXP_F(4, 2, s.blur[4]);
    for (i = 0; i < 3; i++) { DXP_F(5, i, s.grade[i]); DXP_F(6, i, s.grade[3 + i]); DXP_F(7, i, wb[i]); }
    DXP_F(5, 3, s.grade[6]); DXP_F(6, 3, s.grade[7]); DXP_F(7, 3, s.grade[8]);
#undef DXP_F
    colo_fx_layer_send(4 + 4 * 8);
    dm_quad(dm_back_depth(ri, view) * 0.5f, one, 0, 0, 0.0f);               /* (any draw: it says where in the picture's course) */
    colo_fx_layer_u(0, 0);
    colo_fx_layer_send(1);
}
