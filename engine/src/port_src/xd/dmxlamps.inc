/* The lamps of the newer games' effects (part of dmxlayer.inc).
 *
 * 46 emitters in 25 moves of Scarlet and Z-A are points of light (block CUDP, whose word 1 is 1): a colour, a strength (1 to 50) and a
 * reach (.6 to 50 m), each a table over the particle's life. There they light the scene as any lamp does. Here every such particle lays
 * its light on the picture behind the effects: a card cut to its reach on the screen, under all else, on which each pixel's own colour is
 * lit once more, less with the square of the distance and on what looks away (gx_layer.inc, shader 3).
 * [read] the tables. [estimated] what the strength is worth and how it falls off: no file of the packs says it.
 * COLO_FX_LAMPS: how bright (1 when unset), 0: none. */
extern f32 colo_fx_lamps(void);
enum { DXL_LAMPS = 8, DXL_LAMP_WAIT = 20 };
#define DXL_LAMP_LIGHT 0.2f      /* [estimated] a strength of 50 lights a floor a metre away as brightly as the effect's own glow is */
typedef struct DxlLamp { f32 at[3], reach, light[3], metre; } DxlLamp;
static DxlLamp dxl_lamp[DXL_LAMPS];
static u32 dxl_nlamp;

static f32 dxl_lamp_top(const f32* v) { f32 m = v[0] > v[1] ? v[0] : v[1]; return m > v[2] ? m : v[2]; }
static void dxl_lamp_add(DxRun* run, DxInst* e, u8* r, u8* blob, u8* cu, DxP* p, f32 view[3][4])
{
    static const f32 later[5] = { 0.0f, -10.0f, -5.0f, 5.0f, 10.0f };
    const u8* set = dx_pset(blob, run->set[e->set].pset);
    const u32 from = U32(cu, 4 * 2);
    DxlLamp l;
    f32 v[3], m[3][4], power = 0.0f;
    u32 k, i, loops = U32(cu, 4 * 41) ? 5 : 1;
    if (!dxf_keyed(cu + 4 * 3, p, 0.0f, l.light)) return;
    /* (one that goes round and round flickers up to five times a second: the mean of a third of a second is left of it) */
    for (i = 0; i < loops; i++) { if (!dxf_keyed(cu + 4 * 40, p, later[i], v)) return; power += v[0] / (f32)loops; }
    if (!dxf_keyed(cu + 4 * 77, p, 0.0f, v)) return;
    dxl_look(e, r, p, &dxl_looks[0]);
    if (from == 1 || from == 2) for (k = 0; k < 3; k++) l.light[k] *= from == 1 ? dxl_looks[0].c0[k] : dxl_looks[0].c1[k];   /* (its table is white then) [deduced] */
    power *= dx_emitter_alpha(e, r) * dxl_level;            /* (it comes and goes with its emitter, without the wobble that some pictures have) */
    l.metre = 100.0f * run->set[e->set].unit;             /* (the light falls off by the world's metre; how far it reaches grows with its set) */
    l.reach = v[0] * 100.0f / dxl_source(blob, e->rec, set) * dxl_scale(run, e, 0);
    if (!(power > 0.0f) || !(l.reach > 0.0f) || !(l.metre > 0.0f)) return;
    for (k = 0; k < 3; k++) l.light[k] *= power;
    if (!(dxl_lamp_top(l.light) > 0.0f)) return;
    dxf_particle_matrix(e, r, p, m);
    for (k = 0; k < 3; k++) l.at[k] = view[k][0] * m[0][3] + view[k][1] * m[1][3] + view[k][2] * m[2][3] + view[k][3];
    if (dxl_nlamp < DXL_LAMPS) i = dxl_nlamp++;
    else {                                                /* (the weakest makes room) */
        for (i = 0, k = 1; k < DXL_LAMPS; k++) if (dxl_lamp_top(dxl_lamp[k].light) < dxl_lamp_top(dxl_lamp[i].light)) i = k;
        if (dxl_lamp_top(l.light) <= dxl_lamp_top(dxl_lamp[i].light)) return;
    }
    dxl_lamp[i] = l;
}
static void dxl_lamp_inst(DxWork* w, DxRun* run, s16 ii, u8* blob, f32 view[3][4])
{
    DxInst* e = &w->inst[ii];
    u8 *r = dx_rec(blob, e->rec), *cu = dx_ext(blob, e->rec, DXT('C', 'U', 'D', 'P'));
    s16 pi, o;
    u32 k;
    for (pi = e->first_p; pi >= 0; pi = w->pool[pi].next) {
        DxP* p = &w->pool[pi];
        if (cu && U32(cu, -4) >= 114 && U32(cu, 4) == 1 && p->age < p->life) dxl_lamp_add(run, e, r, blob, cu, p, view);
        for (k = 0; k < p->nkid; k++) if (p->kid[k] >= 0) dxl_lamp_inst(w, run, p->kid[k], blob, view);
    }
    for (o = e->orphans; o >= 0; o = w->inst[o].next) dxl_lamp_inst(w, run, o, blob, view);
}
/* The light of all lamps together never rises more than three times in a second: a rise that would come sooner waits, and the light stays as
 * dark as it is. (`top`: the brightest since it last began to rise, or the darkest since it began to fall.) */
static f32 dxl_lamp_calm(u32 ri, s32 now, f32 want)
{
    static struct { s32 at, rose; f32 top; u32 up; } was[DX_RUNS];
    if (ri >= DX_RUNS) return want;
    if (was[ri].at < 2 || now < was[ri].at || now - was[ri].at > 60) { was[ri].rose = now - DXL_LAMP_WAIT; was[ri].top = 0.0f; was[ri].up = 0; }
    was[ri].at = now;
    if (was[ri].up) {
        if (want > was[ri].top) was[ri].top = want;
        else if (want < 0.9f * was[ri].top) { was[ri].top = want; was[ri].up = 0; }
        return want;
    }
    if (want <= was[ri].top) { was[ri].top = want; return want; }
    if (want < 1.1f * was[ri].top) return want;
    if (now - was[ri].rose < DXL_LAMP_WAIT) return was[ri].top;
    was[ri].rose = now; was[ri].top = want; was[ri].up = 1;
    return want;
}
static void dxl_lamps(DxWork* w, DxRun* run, u32 ri, u8* blob, f32 view[3][4])
{
    const f32 bright = colo_fx_lamps();
    f32 all = 0.0f, gain;
    u32 i, k, n;
    s16 t;
    if (!(bright > 0.0f)) return;
    dxl_nlamp = 0;
    for (i = 0; i < DX_SETS; i++) if (run->set[i].on) for (t = run->set[i].tops; t >= 0; t = w->inst[t].next) dxl_lamp_inst(w, run, t, blob, view);
    for (n = 0; n < dxl_nlamp; n++) all += dxl_lamp_top(dxl_lamp[n].light);
    gain = dxl_lamp_calm(ri, (s32)run->frame, all);
    if (!(gain > 0.0f)) return;
    gain *= bright * DXL_LAMP_LIGHT / all;
    for (n = 0; n < dxl_nlamp; n++) {
        const DxlLamp* l = &dxl_lamp[n];
        f32 c[3] = { 0.0f, 0.0f, -50.0f }, x[3] = { 1.0f, 0.0f, 0.0f }, y[3] = { 0.0f, 1.0f, 0.0f }, half = 200.0f;     /* (we are within its reach: all of the picture) */
        const f32 d = dx_len(l->at), q = l->reach / (d > 1e-6f ? d : 1e-6f);
        if (q < 0.98f) {                                  /* the cone from the eye round its ball */
            f32 z[3], up[3] = { 0.0f, 1.0f, 0.0f };
            if (l->at[2] > l->reach) continue;            /* (behind us) */
            for (k = 0; k < 3; k++) { c[k] = l->at[k]; z[k] = -l->at[k] / d; }
            if (dx_abs(z[1]) > 0.99f) { up[1] = 0.0f; up[0] = 1.0f; }
            dx_cross(up, z, x); dx_unit(x);
            dx_cross(z, x, y);
            half = l->reach / dx_sqrt(1.0f - q * q);
        }
        for (i = 4; i < LW_MESH; i++) colo_fx_layer_u(i, 0);
        colo_fx_layer_u(0, 1);
        colo_fx_layer_f(LV(0, 0), 1.0f);                  /* added; */
        colo_fx_layer_f(LV(0, 1), 8.0f);                  /* it reads the depth itself */
        colo_fx_layer_f(LV(1, 2), 3.0f);
        for (k = 0; k < 3; k++) { colo_fx_layer_f(LV(19, k), l->light[k] * gain); colo_fx_layer_f(LV(20, k), l->at[k]); }
        colo_fx_layer_f(LV(19, 3), l->metre);
        colo_fx_layer_f(LV(20, 3), l->reach);
        GXSetCullMode(0);
        dxl_open = 1;
        dxl_desc(1);
        colo_fx_layer_send(LW_MESH);
        GXBegin(0x80, 7, 4);
        for (i = 0; i < 4; i++) {
            const f32 a = i == 0 || i == 3 ? half : -half, b = i < 2 ? half : -half;
            GXPosition3f32(c[0] + a * x[0] + b * y[0], c[1] + a * x[1] + b * y[1], c[2] + a * x[2] + b * y[2]);
            for (k = 0; k < 8; k++) GXTexCoord2f32(0.0f, 0.0f);
        }
        GXEnd();
        dxl_bytes += 4 * 76;
    }
}
