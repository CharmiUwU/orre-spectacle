/* How a move's particles move, as their own games move them: part of dmxfx.c.
 *
 * The packs of Sword, Scarlet and Z-A carry programs that step particles themselves (stream-out) or give their place in
 * closed form (vertex programs). The laws here were read from them and compared number by number with them: gravity,
 * air, the fields (FRND FRN1 FMAG FCOV FSPN FCOL FCLN), the closed form, and which matrix takes a particle to the
 * world. What no program holds (the key tables in the blocks, FPAD, when and where particles are born) is deduced from
 * the 11,331 emitters of
 * the packs.
 *
 * Only a move's keys whose records have these fields come here (dxf_on); all others keep dx_step_inst's step.
 * A record's lengths and speeds are in the emitter's own space, unless a line says world. */

extern double pow(double x, double y);
extern double log(double x);
extern double acos(double x);
static u32 dm_cur_ri;                                            /* (the run whose sets are stepped now) */
static void dx_step_inst(DxWork* w, DxRun* run, s16 ii, f32 world[3][4], u8* blob, u32 pset_first, u32* rng);
static f32 dxl_source(u8* blob, u32 rec, const u8* set);         /* (dmxlayer.inc) */

static u32 dxf_on(u8* r) { return dx_exact && (U8(r, 0x0A5) & 128); }

/* ---- what an emitter's step reads, looked up once ---- */
typedef struct {
    u8 *em, *rnd, *rn1, *mag, *cov, *spn, *col, *cln, *pad, *shape;     /* its EXT words (0: it has none) */
    u8* track[13];            /* its tracks (by dx_anim's targets) of more than eight keys: the record holds them only shortened */
    u32 calc, follow, wg;     /* motion: 0 stepped, 1 closed form, 2 stepped by the pack's program; wg: g is a world direction */
    f32 g[3], air, time;      /* time: the emitter's, before this step */
    f32 unit, floor;          /* XD's world units in a world unit of the pack; the height of its ground */
    f32 from;                 /* where its arc begins at this emission */
    u32 how;                  /* what this emission does with its shape's set points (dxf_pick) */
    f32 stone[3];             /* (dxf_at_lens) half the size of its mesh, while what it throws may not fill the lens's picture; else 0 */
} DxfCtx;
#define DXFT(a, b, c, d) ((u32)(a) << 24 | (u32)(b) << 16 | (u32)(c) << 8 | (u32)(d))
static void dxf_blocks(DxfCtx* c, u8* blob, u32 rec)
{
    static const char names[27] = "ESERETTRSLSSC0C1A0PLOVDVGV";              /* (EA_ES .. EA_GV) */
    u32 at = U32(blob, 0x38), off, guard, k;
    u8* p;
    c->em = c->rnd = c->rn1 = c->mag = c->cov = c->spn = c->col = c->cln = c->pad = c->shape = 0;
    for (k = 0; k < 13; k++) c->track[k] = 0;
    if (!at || rec >= U32(blob, 0x10)) return;
    off = U32(blob, at + 4 * rec);
    if (!off) return;
    for (p = blob + off, guard = 0; U32(p, 0) && guard < 64; guard++, p += 8 + 4 * U32(p, 4)) {
        u8* q = p + 8;
        switch (U32(p, 0)) {
        case DXFT('E', 'M', 'I', 'T'): c->em = q; break;
        case DXFT('F', 'R', 'N', 'D'): c->rnd = q; break;
        case DXFT('F', 'R', 'N', '1'): c->rn1 = q; break;
        case DXFT('F', 'M', 'A', 'G'): c->mag = q; break;
        case DXFT('F', 'C', 'O', 'V'): c->cov = q; break;
        case DXFT('F', 'S', 'P', 'N'): c->spn = q; break;
        case DXFT('F', 'C', 'O', 'L'): c->col = q; break;
        case DXFT('F', 'C', 'L', 'N'): c->cln = q; break;
        case DXFT('F', 'P', 'A', 'D'): c->pad = q; break;
        case DXFT('S', 'H', 'P', 'E'): c->shape = q; break;     /* the corners of a shape of type 15: n, then n times place and normal */
        default:
            if (U32(p, 0) >> 16 == ('E' << 8 | 'A'))
                for (k = 0; k < 13; k++) if ((U32(p, 0) & 0xFFFF) == ((u32)names[2 * k] << 8 | (u32)names[2 * k + 1])) c->track[k] = q;
        }
    }
}
/* one emitter's words of one tag (dmxlayer.inc's dx_ext, which comes later) */
static u8* dxf_word(u8* blob, u32 rec, u32 tag)
{
    u32 at = U32(blob, 0x38), off, guard;
    u8* p;
    if (!at || rec >= U32(blob, 0x10) || !(off = U32(blob, at + 4 * rec))) return 0;
    for (p = blob + off, guard = 0; U32(p, 0) && guard < 64; guard++, p += 8 + 4 * U32(p, 4)) if (U32(p, 0) == tag) return p + 8;
    return 0;
}
/* The pass an emitter is drawn in (word 42 of its EMIT entry: bits 12-15, bit 16: the file says it): 0 solid things, 2 what lies on the
 * camera, 3 backgrounds and ground, 5 what lies behind and below (the starry sky of 620 and 800, before which the ball of the usual pass
 * is shown; hit_back, back_water, icepillar_back, line_under, decal_base, base_ring, smoke under its sparks), then 4, the usual one.
 * They come one after another over all sets together, so here 5 stands before 4: the two change their numbers. A child may take its parent's. */
static u32 dxf_pass(DxWork* w, u8* blob, u32 rec, s16 parent_p)
{
    u8* em = dxf_word(blob, rec, DXFT('E', 'M', 'I', 'T'));
    if (em && parent_p >= 0 && U32(em, 4 * 19)) return w->inst[w->pool[parent_p].inst].pass;
    if (!em || U32(em, -4) <= 42 || !(U32(em, 4 * 42) >> 16 & 1)) return 5;
    rec = U32(em, 4 * 42) >> 12 & 15;
    return rec == 4 || rec == 5 ? 9 - rec : rec;
}
/* a direction of the pack's world in XD's: that world is the scripts', its z is the way from the target to the user (dmxplaces.inc; dm_world) */
static void dxf_world_dir(u8* st, const f32* v, f32* o)
{
    f32 x = v[0], y = v[1], z = v[2];
    u32 k;
    for (k = 0; k < 3; k++) o[k] = SF(st, DX_W_EY + k) * y - SF(st, DX_W_EX + k) * x - SF(st, DX_W_EZ + k) * z;
}
/* a track in the pack's own words: on, begins anew at its end (bytes) | keys | 0 | of each key three numbers and its frame */
static s32 dxf_track(u8* w, s32 time, f32* out)
{
    u32 n = U32(w, 4), i, k;
    f32 t = (f32)time, last, f = 0.0f;
    u8 *a, *b;
    if (!(U32(w, 0) & 255) || !n || U32(w, -4) < 3 + 4 * n) return 0;
    last = F32(w, 12 + 16 * (n - 1) + 12);
    if ((U32(w, 0) >> 8 & 255) && last > 0.0f) t -= dx_floor(t / last) * last;
    for (i = 0; i < n && t > F32(w, 12 + 16 * i + 12); i++);
    b = w + 12 + 16 * (i < n ? i : n - 1);
    a = i > 0 && i < n ? b - 16 : b;
    if (a != b) { f = F32(b, 12) - F32(a, 12); f = (t - F32(a, 12)) / (f > 1e-6f ? f : 1e-6f); }
    for (k = 0; k < 3; k++) out[k] = F32(a, 4 * k) + (F32(b, 4 * k) - F32(a, 4 * k)) * f;
    return 1;
}
static s32 dxf_anim(DxfCtx* c, u8* r, u32 target, s32 time, f32* out)
{
    return c->track[target] ? dxf_track(c->track[target], time, out) : dx_anim(r, target, time, out);
}
/* the emitter's own matrix (dx_local_matrix, with the whole tracks): about x first, then y, then z */
static void dxf_local(DxfCtx* c, DxInst* e, u8* r, f32 m[3][4])
{
    f32 s[3], rot[3], t[3], v[3];
    u32 k;
    /* (a child's own scale is not used: ew512's stars would be 20 m wide, and of 1,450 children only five have one at all) */
    for (k = 0; k < 3; k++) { s[k] = S16(r, 0x20) >= 0 ? 1.0f : F32(r, R_EM_SCALE + 4 * k); rot[k] = e->rot[k]; t[k] = e->trans[k]; }
    dxf_anim(c, r, EA_ES, e->time, s);
    for (k = 0; k < 3; k++) if (dx_abs(s[k]) < 1e-3f) s[k] = 1e-3f;       /* (twelve emitters have 0 there: single points, whose axes are still wanted) */
    if (dxf_anim(c, r, EA_ER, e->time, v)) for (k = 0; k < 3; k++) rot[k] = v[k] * 0.017453293f;
    dxf_anim(c, r, EA_ET, e->time, t);
    dx_srt(s, rot, t, m);
}
static void dxf_emitter(DxfCtx* c, DxRun* run, DxInst* e, u8* r, u8* blob)
{
    u8* st = dx_stage(dm_cur_ri);
    f32 v[3];
    u32 k;
    dxf_blocks(c, blob, e->rec);
    c->calc = c->em ? U32(c->em, 4 * 10) : 0;
    c->follow = U8(r, R_FOLLOW);
    c->air = F32(r, R_AIR_RES);
    c->time = (f32)(e->time > 0 ? e->time - 1 : 0);
    for (k = 0; k < 3; k++) c->g[k] = F32(r, R_GRAVITY + 4 * k);
    if (dxf_anim(c, r, EA_GV, e->time, v)) {               /* (the track is its strength alone) */
        f32 d[3];
        for (k = 0; k < 3; k++) d[k] = c->em ? F32(c->em, 4 * (36 + k)) : 0.0f;
        if (dx_len(d) < 1e-6f) { for (k = 0; k < 3; k++) d[k] = c->g[k]; dx_unit(d); }
        for (k = 0; k < 3; k++) c->g[k] = d[k] * v[0];
    }
    c->wg = U8(r, R_WORLD_GRAVITY);
    if (c->wg) dxf_world_dir(st, c->g, c->g);
    /* What the blocks and the emission by distance hold as lengths of the WORLD are the source's own words, metres in Scarlet's and Z-A's
     * packs, whatever the file's records are in (these stand in a set that its script makes a hundred times as large; the world does not). */
    c->unit = run->set[e->set].unit * dxl_source(blob, e->rec, dx_pset(blob, run->set[e->set].pset));
    if (!(c->unit > 1e-9f)) c->unit = 1e-9f;
    c->floor = SF(st, DX_W_FEET + 1);
}

/* ---- which matrix takes a particle to the world ---- */
/* follow 0: the emitter's now; 1: the emitter's at its birth; 2: the turn and scale of its birth, the emitter's place now */
static void dxf_matrix(DxInst* e, u8* r, DxP* p, f32 o[3][4])
{
    u32 fo = p->has_bm ? U8(r, R_FOLLOW) : 0, i, j;
    for (i = 0; i < 3; i++) for (j = 0; j < 4; j++) o[i][j] = fo && (fo == 1 || j < 3) ? p->bm[i][j] : e->m[i][j];
}
static void dxf_particle_matrix(DxInst* e, u8* r, DxP* p, f32 o[3][4])
{
    f32 q[3];
    dxf_matrix(e, r, p, o);
    dx_xform(o, p->pos, q);
    o[0][3] = q[0]; o[1][3] = q[1]; o[2][3] = q[2];
}
/* a world direction in the space of matrix m, by its turn alone: its strength stays what the numbers say */
static void dxf_turn_back(f32 m[3][4], const f32* v, f32* o)
{
    f32 x = v[0], y = v[1], z = v[2];
    u32 k;
    for (k = 0; k < 3; k++) {
        f32 n = dx_sqrt(m[0][k] * m[0][k] + m[1][k] * m[1][k] + m[2][k] * m[2][k]);
        o[k] = n > 1e-12f ? (x * m[0][k] + y * m[1][k] + z * m[2][k]) / n : 0.0f;
    }
}
static void dxf_pull(DxfCtx* c, DxInst* e, DxP* p, f32* o)
{
    if (c->wg) dxf_turn_back(c->follow && p->has_bm ? p->bm : e->m, c->g, o);
    else { o[0] = c->g[0]; o[1] = c->g[1]; o[2] = c->g[2]; }
}

/* ---- the fields ---- */
/* the key table in a block: on, loop, start at random, how many, the loop's length, 8 x (x, y, z, time 0..1). It takes the
 * place of the block's fixed number (stepped particles only: the packs' own programs do not read it) */
static u32 dxf_keyed(u8* t, DxP* p, f32 later, f32* o);
static u32 dxf_keys(DxfCtx* c, u8* t, DxP* p, f32* o) { return !c->calc && U32(t, 0) ? dxf_keyed(t, p, 0.0f, o) : 0; }
/* (`later`: so many frames on, for one that begins anew) */
static u32 dxf_keyed(u8* t, DxP* p, f32 later, f32* o)
{
    u32 n = U32(t, 12), i, k;
    f32 u, f;
    f32 *a, *b;
    if (!n) return 0;
    if (n > 8) n = 8;
    if (U32(t, 4)) {
        s32 len = S32(t, 16);
        u = dx_fmod1(((f32)p->age + later) / (f32)(len > 0 ? len : 1) + (U32(t, 8) ? p->rnd[0] : 0.0f));
    } else u = (f32)p->age / (f32)(p->life > 0 ? p->life : 1);
    b = (f32*)(t + 20);
    for (i = 0; i < n && u > b[4 * i + 3]; i++) {}
    if (i == 0 || i == n) { b += i ? 4 * (n - 1) : 0; for (k = 0; k < 3; k++) o[k] = b[k]; return 1; }
    a = b + 4 * (i - 1); b += 4 * i;
    f = b[3] - a[3] > 1e-6f ? (u - a[3]) / (b[3] - a[3]) : 1.0f;
    for (k = 0; k < 3; k++) o[k] = a[k] + (b[k] - a[k]) * f;
    return 1;
}
/* where the emitter is now, in the particle's own space (follow 1 alone leaves it behind) */
static void dxf_origin(DxfCtx* c, DxInst* e, DxP* p, f32* o)
{
    f32 d[3];
    u32 k;
    o[0] = o[1] = o[2] = 0.0f;
    if (c->follow != 1 || !p->has_bm) return;
    for (k = 0; k < 3; k++) d[k] = e->m[k][3] - p->bm[k][3];
    if (!dx_solve3(p->bm, d, o)) o[0] = o[1] = o[2] = 0.0f;
}
/* FRND: a smooth wander of the place, the difference of a sum of four sines */
static f32 dxf_wave(f32 x, f32 period, const f32* amp, const f32* per)
{
    f32 s = 0.0f;
    u32 k;
    for (k = 0; k < 4; k++) if (per[k] != 0.0f) s += amp[k] * dx_sin(DX_TAU * x / (period * per[k]));
    return s;
}
static void dxf_frnd(DxfCtx* c, u8* w, DxP* p)
{
    static const f32 amp0[4] = { 4.0f, 3.0f, 2.0f, 1.5f }, per0[4] = { 0.6f, 0.42f, 0.23f, 0.15f };
    static const f32 lag[3] = { 0.0f, 0.31415f, 0.92653f };
    const f32 *amp = amp0, *per = per0;
    f32 s[3], T = (f32)S32(w, 16), t = (f32)p->age, run = 0.0f;
    u32 fl = U32(w, 0), k;
    if (T < 1.0f) return;
    for (k = 0; k < 3; k++) s[k] = F32(w, 4 + 4 * k);
    dxf_keys(c, w + 4 * 15, p, s);
    if (fl >> 8 & 255) { amp = (const f32*)(w + 28); per = (const f32*)(w + 44); }
    if (fl & 255) run = T * F32(w, 20) * 0.01f;            /* (one phase for all of them, that runs on) */
    if ((fl >> 16 & 255) && c->air != 1.0f) t = (f32)((1.0 - pow((double)c->air, (double)t)) / (1.0 - (double)c->air));
    for (k = 0; k < 3; k++) {
        f32 ph, d;
        if (s[k] == 0.0f) continue;
        ph = fl & 255 ? lag[k] * T + c->time * run + (p->rnd[k] - 0.5f) * 2.0f * F32(w, 24) * T * 0.01f : p->rnd[k] * T;
        d = dxf_wave(ph + t + 1.0f + run, T, amp, per) - dxf_wave(ph + t, T, amp, per);
        if (run != 0.0f) d -= dxf_wave(ph + run, T, amp, per) - dxf_wave(ph, T, amp, per);
        p->pos[k] += s[k] * d;
    }
}
/* FRN1: the older kind, a kick every so many frames */
static void dxf_frn1(DxfCtx* c, u8* w, DxP* p)
{
    s32 every = S32(w, 12);
    f32 s[3], q = (f32)p->age * (f32)p->age;
    const f32* n = p->rnd;
    u32 k;
    if (p->age % (every > 0 ? every : 1)) return;
    for (k = 0; k < 3; k++) s[k] = F32(w, 4 * k);
    dxf_keys(c, w + 4 * 4, p, s);
    p->vel[0] += s[0] * dx_sin(q * n[2] + (n[2] - 0.5f) * DX_TAU);
    p->vel[1] += s[1] * dx_sin(q * n[1] + (n[0] - 0.5f) * DX_TAU);
    p->vel[2] += s[2] * dx_sin(q * n[0] + (n[1] - 0.5f) * DX_TAU);
}
/* FMAG: pulled to a place */
static void dxf_fmag(DxfCtx* c, DxInst* e, u8* w, DxP* p)
{
    f32 v[3], o[3] = { 0.0f, 0.0f, 0.0f };
    u32 fl = U32(w, 0), k;
    v[0] = F32(w, 4);
    dxf_keys(c, w + 4 * 5, p, v);
    if (fl & 255) dxf_origin(c, e, p, o);
    for (k = 0; k < 3; k++) if (fl >> (8 + 8 * k) & 255)
        p->vel[k] += (F32(w, 8 + 4 * k) + o[k] - p->pos[k] - p->vel[k]) * v[0] * p->tscale;
}
/* FCOV: a part of the way to a place, each frame */
static void dxf_fcov(DxfCtx* c, DxInst* e, u8* w, DxP* p)
{
    f32 v[3], o[3] = { 0.0f, 0.0f, 0.0f };
    u32 k;
    v[0] = F32(w, 16);
    dxf_keys(c, w + 4 * 5, p, v);
    if (S32(w, 0) > 0) dxf_origin(c, e, p, o);
    for (k = 0; k < 3; k++) p->pos[k] += (F32(w, 4 + 4 * k) + o[k] - p->pos[k]) * v[0] * p->tscale;
}
/* FSPN: turned about an axis of the emitter (from y to z, z to x, x to y the OTHER way round), and outward */
static void dxf_fspn(DxfCtx* c, u8* w, DxP* p)
{
    static const u8 plane[3][2] = { { 1, 2 }, { 2, 0 }, { 0, 1 } };
    u32 ax = U32(w, 4) < 3 ? U32(w, 4) : 2, i = plane[ax][0], j = plane[ax][1];
    f32 v[3], th = F32(w, 0), out = F32(w, 8), cs, sn, a, b;
    if (dxf_keys(c, w + 4 * 3, p, v)) th = v[0] * 0.017453293f;   /* (the table is in degrees, the fixed number is not) */
    if (dxf_keys(c, w + 4 * 40, p, v)) out = v[0];
    th *= p->tscale; out *= p->tscale;
    cs = dx_cos(th); sn = dx_sin(th);
    a = p->pos[i] * cs + p->pos[j] * sn;
    b = p->pos[j] * cs - p->pos[i] * sn;
    if (out != 0.0f) {
        f32 n = dx_sqrt(a * a + b * b);
        if (n > 0.0f) { a += a / n * out; b += b / n * out; }
    }
    p->pos[i] = a; p->pos[j] = b;
}
/* FCOL: the ground, a height of its own space or of the world */
static void dxf_fcol(DxfCtx* c, DxInst* e, u8* r, u8* w, DxP* p)
{
    u32 fl = U32(w, 0);
    s32 most = S32(w, 12);
    f32 h = F32(w, 4), y = p->pos[1], fr = F32(w, 16);
    if (fl >> 8 & 255) {
        f32 m[3][4], q[3];
        dxf_matrix(e, r, p, m);
        dx_xform(m, p->pos, q);
        y = (q[1] - c->floor) / c->unit;
    }
    if (!(y < h)) return;
    if (fl & 255) { p->life = -1; return; }                /* (it ends there) */
    if (!c->calc && most >= 0 && p->x.hits >= most) return;
    p->x.hits++;
    p->pos[1] = fl >> 8 & 255 ? p->pos[1] + (h - y) : h;
    p->vel[0] *= fr; p->vel[1] *= -F32(w, 8) * fr; p->vel[2] *= fr;
}
/* FCLN: swirls. The games' own 32 x 32 x 32 picture of them is in no pack: this one is made here, swirls without sources
 * or sinks (sums of waves across their own way), as far from the middle as theirs can be. */
static s8 dxf_curl[32 * 32 * 32][3];
static u8 dxf_curl_made;
static void dxf_make_curl(void)
{
    enum { WAVES = 28 };
    static f32 cs[WAVES][32], v[WAVES][3];
    static s32 k[WAVES][3];
    u32 s = 20140912u, n, i, j;
    for (n = 0; n < WAVES; n++) {
        f32 a[3], kf[3], ph = dx_rand(&s) * DX_TAU;
        s32 len;
        do {                                               /* 32 cells hold 2 to 5 of its waves */
            for (i = 0; i < 3; i++) k[n][i] = (s32)(dx_rand(&s) * 11.0f) - 5;
            len = k[n][0] * k[n][0] + k[n][1] * k[n][1] + k[n][2] * k[n][2];
        } while (len < 4 || len > 27);
        dx_randdir(&s, a);
        for (i = 0; i < 3; i++) kf[i] = (f32)k[n][i];
        dx_cross(kf, a, v[n]);
        dx_unit(v[n]);
        for (i = 0; i < 32; i++) cs[n][i] = dx_cos(DX_TAU * (f32)i / 32.0f + ph);
    }
    for (i = 0; i < 32 * 32 * 32; i++) {
        s32 x = (s32)(i & 31), y = (s32)(i >> 5 & 31), z = (s32)(i >> 10);
        f32 o[3] = { 0.0f, 0.0f, 0.0f };
        for (n = 0; n < WAVES; n++) {
            f32 q = cs[n][(u32)(k[n][0] * x + k[n][1] * y + k[n][2] * z) & 31];
            o[0] += v[n][0] * q; o[1] += v[n][1] * q; o[2] += v[n][2] * q;
        }
        for (j = 0; j < 3; j++) {
            f32 q = o[j] * (127.0f / 8.6f);                /* (four times their usual size: the most there is) */
            dxf_curl[i][j] = (s8)(q > 127.0f ? 127.0f : q < -127.0f ? -127.0f : q);
        }
    }
    dxf_curl_made = 1;
}
/* the picture at a place (in its cells), -0.5 .. 0.5 */
static void dxf_curl_at(const f32* q, u32 smooth, f32* o)
{
    s32 at[3];
    f32 f[3];
    u32 i, k;
    if (!dxf_curl_made) dxf_make_curl();
    for (k = 0; k < 3; k++) {
        f32 v = dx_abs(q[k]);
        v -= dx_floor(v / 32.0f) * 32.0f;
        if (smooth) v += 31.5f;                            /* (a cell's value stands in its middle) */
        at[k] = (s32)v;
        f[k] = smooth ? v - (f32)at[k] : 0.0f;
        o[k] = 0.0f;
    }
    for (i = 0; i < 8; i++) {
        f32 g = 1.0f;
        const s8* c;
        u32 n = 0;
        for (k = 0; k < 3; k++) { u32 b = i >> k & 1; g *= b ? f[k] : 1.0f - f[k]; n |= (((u32)at[k] + b) & 31) << (5 * k); }
        if (g == 0.0f) continue;
        c = dxf_curl[n];
        for (k = 0; k < 3; k++) o[k] += (f32)c[k] * g / 254.0f;
    }
}
static void dxf_fcln(DxfCtx* c, DxInst* e, u8* r, u8* w, DxP* p)
{
    u32 fl = U32(w, 0), k;
    f32 q[3], n[3], m[3][4];
    if (fl & 255) {
        dxf_matrix(e, r, p, m);
        dx_xform(m, p->pos, q);
        for (k = 0; k < 3; k++) q[k] /= c->unit;
    } else for (k = 0; k < 3; k++) q[k] = p->pos[k];
    for (k = 0; k < 3; k++) q[k] = q[k] * F32(w, 28) + F32(w, 4 + 4 * k) * c->time + F32(w, 32) * (fl >> 16 & 255 ? p->rnd[0] : 1.0f);
    dxf_curl_at(q, fl >> 8 & 255, n);
    for (k = 0; k < 3; k++) n[k] *= F32(w, 16 + 4 * k);
    if (fl & 255) {
        f32 v[3];
        for (k = 0; k < 3; k++) v[k] = n[k] * c->unit;
        if (!dx_solve3(m, v, n)) return;
    }
    for (k = 0; k < 3; k++) p->vel[k] += n[k];
}
/* FPAD: moved on by so much each frame, at the particle's own pace (five programs of the older moves' packs hold it; its word 0
 * would make it a direction of the world: no file has it) */
static void dxf_fpad(DxfCtx* c, u8* w, DxP* p)
{
    f32 v[3];
    u32 k;
    for (k = 0; k < 3; k++) v[k] = F32(w, 4 + 4 * k);
    dxf_keys(c, w + 4 * 4, p, v);
    for (k = 0; k < 3; k++) p->pos[k] += v[k] * p->tscale;
}

/* ---- one frame of a particle ---- */
/* the way gone t frames after the birth, without the particle's own pace (tscale) */
static void dxf_way(DxfCtx* c, const f32* v0, const f32* g, f32 t, f32* o)
{
    double a = (double)c->air, A, B;
    u32 k;
    if (c->air == 1.0f) { A = (double)t; B = 0.5 * (double)t * (double)t; }
    else {
        double an = pow(a, (double)t);
        A = (1.0 - an) / (1.0 - a);
        B = ((double)t - (a > 0.0 ? (an - 1.0) / log(a) : 0.0)) / (1.0 - a);
    }
    for (k = 0; k < 3; k++) o[k] = (f32)((double)v0[k] * A + (double)g[k] * B);
}
/* closed form: its place one step ahead of its age, as the packs' programs have it (in its first picture it has already moved); vel is the
 * way of that step, last the place before it (what they lay stretched cards along) */
static void dxf_closed(DxfCtx* c, DxInst* e, DxP* p)
{
    f32 g[3], a[3], b[3], n;
    u32 k;
    dxf_pull(c, e, p, g);
    dxf_way(c, p->x.vel0, g, (f32)p->age, a);
    dxf_way(c, p->x.vel0, g, (f32)p->age + 1.0f, b);
    n = dx_len(p->x.vel0);
    for (k = 0; k < 3; k++) {
        p->pos[k] = p->x.pos0[k] + b[k] * p->tscale;
        p->vel[k] = p->age ? b[k] - a[k] : n > 1e-9f ? 0.001f * p->x.vel0[k] / n : 0.0f;
        p->last[k] = p->pos[k] - (p->age ? p->vel[k] : p->x.vel0[k]);
    }
}
static void dxf_move(DxfCtx* c, DxInst* e, u8* r, DxP* p)
{
    f32 g[3], ts = c->calc ? 1.0f : p->tscale;
    u32 k;
    if (c->calc == 1) { dxf_closed(c, e, p); return; }
    dxf_pull(c, e, p, g);
    for (k = 0; k < 3; k++) {
        p->last[k] = p->pos[k];
        p->pos[k] += p->vel[k] * ts;                       /* (with the speed before the air and the pull) */
        p->vel[k] = p->vel[k] * c->air + g[k];
    }
    if (c->rnd) dxf_frnd(c, c->rnd, p);
    if (c->rn1) dxf_frn1(c, c->rn1, p);
    if (c->pad) dxf_fpad(c, c->pad, p);                    /* (before the turn, by the programs) */
    if (c->mag) dxf_fmag(c, e, c->mag, p);
    if (c->cov) dxf_fcov(c, e, c->cov, p);
    if (c->spn) dxf_fspn(c, c->spn, p);
    if (c->col) dxf_fcol(c, e, r, c->col, p);
    if (c->cln) dxf_fcln(c, e, r, c->cln, p);
}

/* a ribbon's words, if the emitter draws one: kind 1 EP01, 2 EP02, 3 EP03 */
static u8* dxf_ribbon(u8* blob, u32 rec, u32* kind)
{
    u8* b;
    for (*kind = 1; *kind <= 3; (*kind)++) if ((b = dxf_word(blob, rec, DXFT('E', 'P', '0', '0' + *kind)))) return b;
    return 0;
}
static void dxr_step(DxWork* w, DxRun* run, DxInst* e, u8* r, u8* blob, u8* rib, u32 kind);     /* (dmxribbon.inc) */
static s32 dxt_let(const DxInst* e, u8* r, u8* em);        /* (dmxtrail.inc) */
static f32 dxt_many(const DxWork* w, const DxRun* run, const DxInst* e, u8* r, u8* blob, u32* most);

/* ---- parents and children ---- */
/* A child emitter begins when its share (emission.timing, percent) of its parent particle's life is over; its own start
 * counts from there. Its particles take over what record bytes 0x076 .. say, at their birth, from the parent as it is
 * then: the size (times a rate) and the turn in place of their own (their own curve, random turn and turning go on),
 * colours and alphas as factors, the speed added to their own. */
static void dx_stop_inst(DxWork* w, s16 ii);
/* (dmxlayer.inc) a particle as it is now: size 3, turn 3, colour 0 without its scale and its alpha, colour 1 and its alpha, the scale */
static void dxf_look(DxInst* e, u8* r, u8* blob, DxP* p, f32* t);
static void dxf_take(DxWork* w, DxInst* e, u8* r, u8* blob, DxP* p)
{
    f32 t[15], cs;
    u32 k, size = U8(r, R_INHERIT + 1), turn = U8(r, R_INHERIT + 2), c0 = U8(r, R_INHERIT + 4), c1 = U8(r, R_INHERIT + 5),
        a0 = U8(r, R_INHERIT + 6), a1 = U8(r, R_INHERIT + 7);
    p->x.took = 0;
    if (!(size | turn | c0 | c1 | a0 | a1)) return;
    if (e->parent_p >= 0) {
        DxP* pp = &w->pool[e->parent_p];
        DxInst* pe = &w->inst[pp->inst];
        dxf_look(pe, dx_rec(blob, pe->rec), blob, pp, t);
    } else if (e->orphan) for (k = 0; k < 15; k++) t[k] = e->left[k];
    else return;
    cs = U8(r, R_INHERIT + 3) ? t[14] : 1.0f;              /* (the parent's colour scale only where it is asked for) */
    if (size) for (k = 0; k < 3; k++) p->size[k] = t[k] * F32(r, R_INHERIT_RATE + 4);
    if (turn) { p->x.took |= 1; for (k = 0; k < 3; k++) p->x.turn[k] = t[3 + k]; }
    if (!(c0 | c1 | a0 | a1)) return;
    p->x.took |= 2;
    for (k = 0; k < 3; k++) { p->x.c0[k] = c0 ? t[6 + k] * cs : 1.0f; p->x.c1[k] = c1 ? t[10 + k] * cs : 1.0f; }
    p->x.c0[3] = a0 ? t[9] : 1.0f;
    p->x.c1[3] = a1 && c1 ? t[13] : 1.0f;                  /* (the programs multiply it in only where colour 1 is inherited) */
}
/* the two emitters whose particles follow their parent's alpha all their life */
static void dxf_follow_alpha(DxWork* w, DxInst* e, u8* em, u8* blob)
{
    f32 t[15];
    DxP* pp;
    s16 pi;
    if (!em || !(U32(em, 4 * 20) | U32(em, 4 * 21)) || e->parent_p < 0) return;
    pp = &w->pool[e->parent_p];
    dxf_look(&w->inst[pp->inst], dx_rec(blob, w->inst[pp->inst].rec), blob, pp, t);
    for (pi = e->first_p; pi >= 0; pi = w->pool[pi].next) {
        DxP* p = &w->pool[pi];
        if (!(p->x.took & 2)) continue;
        if (U32(em, 4 * 20)) p->x.c0[3] = t[9];
        if (U32(em, 4 * 21)) p->x.c1[3] = t[13];
    }
}
static s32 dxf_wait(u8* blob, u32 rec, s32 life)
{
    u8* em = dxf_word(blob, rec, DXFT('E', 'M', 'I', 'T'));
    s32 t = em ? (s32)U32(em, 4 * 29) : 0;
    return t > 0 && t <= 100 && life > 0 && life < 100000 ? (life * t + 99) / 100 : 0;
}
/* a one-time emitter that still has something to let out goes on without its parent */
static u32 dxf_open(DxInst* e, u8* r)
{
    return U8(r, R_ONE_TIME) && !(e->stopped && U8(r, R_FADE_EMIT)) &&
           (e->wait > 0 || e->time < S32(r, R_EMIT_START) + S32(r, R_EMIT_DURATION));
}

/* ---- one frame of an emitter ---- */
/* a particle goes. Its children's particles live on where it was, as the emitter's orphans */
static void dxf_end(DxWork* w, DxInst* e, u8* r, u8* blob, s16 pi, s16 prev)
{
    DxP* p = &w->pool[pi];
    s16 nx = p->next;
    u32 k, a, b;
    f32 pm[3][4];
    if (p->nkid) dxf_particle_matrix(e, r, p, pm);
    for (k = 0; k < p->nkid; k++) {
        s16 c = p->kid[k];
        DxInst* ce;
        u8* cr;
        if (c < 0) continue;
        p->kid[k] = -1;
        ce = &w->inst[c];
        cr = dx_rec(blob, ce->rec);
        if (dxf_open(ce, cr)) {
            /* what its particles will take over: the parent as it was when this child began. (Its last state would be a parent
             * faded away; what the games read once it is gone is in no file.) An early end, at the ground, is its end all the same. */
            s32 age = p->age;
            u8* em = dxf_word(blob, ce->rec, DXFT('E', 'M', 'I', 'T'));
            p->life = age > 0 ? age : 1;
            p->age = em && U32(em, 4 * 29) <= 100 ? age * (s32)U32(em, 4 * 29) / 100 : 0;
            dxf_look(e, r, blob, p, ce->left);
            p->age = age;
            ce->wait = 0;
        } else if (ce->first_p < 0 && ce->orphans < 0) { dx_free_inst(w, c); continue; }
        ce->orphan = 1;
        ce->parent_p = -1;
        ce->mark = U8(r, R_FOLLOW) == 1 ? p->mark : dxt_now;   /* (dmxtrail.inc: where its parent was let out, or where it ended) */
        for (a = 0; a < 3; a++) for (b = 0; b < 4; b++) ce->om[a][b] = pm[a][b];
        ce->next = e->orphans;
        e->orphans = c;
    }
    if (prev >= 0) w->pool[prev].next = nx; else e->first_p = nx;
    if (e->last_p == pi) e->last_p = prev;
    dx_free_particle(w, pi);
}
/* ---- chance ---- */
/* Each particle has a row of random numbers of its own, begun from its emitter's number and its place in the emitter's
 * count, and each law below takes its numbers from its own stretch of that row. Emitters with one number (a picture
 * drawn normal and once more additive: random_seed_type 1, 2) so make the same particles, whatever else differs. */
static u32 dxf_mix(u32 a, u32 b)
{
    a += (b + 1u) * 2654435761u;
    a ^= a >> 16; a *= 2246822519u;
    a ^= a >> 13; a *= 3266489917u;
    return a ^ (a >> 16);
}
enum { DXF_PLACE = 1, DXF_STRAY, DXF_SPEED, DXF_LIFE, DXF_FOUR, DXF_CHILD, DXF_BURST = 0x40000000, DXF_SPOT = 0x50000000 };
/* the random part of the emitter's own place and turn */
static void dxf_spot(DxInst* e, u8* r, u32 n)
{
    u32 s = dxf_mix(e->seed, DXF_SPOT + n), k;
    for (k = 0; k < 3; k++) {
        e->trans[k] = F32(r, R_EM_TRANS + 4 * k) + F32(r, R_EM_TRANS_RAND + 4 * k) * dx_rand2(&s);
        e->rot[k] = F32(r, R_EM_ROT + 4 * k) + F32(r, R_EM_ROT_RAND + 4 * k) * dx_rand2(&s);
    }
}
/* its first step: the number its chances start from (0 its own, 1 its set's, 2 the one in the file) */
static void dxf_begin(DxRun* run, DxInst* e, u8* r, u8* em, u32* rng)
{
    u32 type = em ? U32(em, 4 * 11) : 0;
    dx_rand(rng);
    e->seed = type == 1 ? run->set[e->set].seed : type == 2 ? dxf_mix(U32(em, 4 * 12), 0) : *rng;
    e->born = e->bursts = 0;
    e->due = S32(r, R_EMIT_START);
    e->way = 0.0f;
    e->shrinks = em && U32(em, 4 * 6);                     /* (its particles shrink away once it is told to end: dxl_look) */
    dxf_spot(e, r, 0);
}

/* ---- where a particle is born ---- */
/* points spread evenly over a ball: the corners of the regular solids for 4, 6, 8, 12, 20 (32: the last two together), a
 * spiral for the other numbers, its points out of their order (the games' own tables are in no pack) */
static void dxf_even(u32 i, u32 n, f32* d)
{
    const f32 g = 1.618034f, h = 0.618034f;
    u32 q;
    if (n == 32) { if (i < 12) n = 12; else { i -= 12; n = 20; } }
    d[0] = d[1] = d[2] = 0.0f;
    if (n == 1 || n == 2) d[1] = i ? -1.0f : 1.0f;
    else if (n == 3) { d[0] = dx_sin(DX_TAU * (f32)i / 3.0f); d[2] = dx_cos(DX_TAU * (f32)i / 3.0f); }
    else if (n == 4) { d[0] = i & 1 ? -1.0f : 1.0f; d[2] = i & 2 ? -1.0f : 1.0f; d[1] = d[0] * d[2]; }
    else if (n == 6) d[i >> 1] = i & 1 ? -1.0f : 1.0f;
    else if (n == 8 || (n == 20 && i < 8)) { d[0] = i & 1 ? -1.0f : 1.0f; d[1] = i & 2 ? -1.0f : 1.0f; d[2] = i & 4 ? -1.0f : 1.0f; }
    else if (n == 12 || n == 20) {
        if (n == 20) i -= 8;
        q = i >> 2;
        d[q] = (i & 1 ? -1.0f : 1.0f) * (n == 12 ? 1.0f : h);
        d[(q + 1) % 3] = (i & 2 ? -1.0f : 1.0f) * g;
    } else {
        f32 y, w, a;
        i = i * 103 % n;
        y = 1.0f - 2.0f * ((f32)i + 0.5f) / (f32)n; w = dx_sqrt(1.0f - y * y); a = (f32)i * 2.3999632f;
        d[0] = w * dx_cos(a); d[1] = y; d[2] = w * dx_sin(a);
    }
    dx_unit(d);
}
/* a shape of set points, and what an emission does with them: 1 lets out all of them, each once (the rate says nothing then),
 * 2 as many as the rate says, each at any one of them, 3 the same, at one after the other; 0: any other shape */
static u32 dxf_pick(DxfCtx* c, u8* r)
{
    u32 vt = U8(r, R_VOLUME), how = U8(r, R_PRIM_EMIT);
    if (vt != 2 && vt != 5 && vt != 6 && vt != 13 && !(vt == 15 && c->shape)) return 0;
    return how == 1 ? 2 : how == 2 ? 3 : 1;
}
/* how many points that are (1: any other shape) */
static u32 dxf_points(DxfCtx* c, u8* r, u32* s)
{
    static const u8 table[8] = { 2, 3, 4, 6, 8, 12, 20, 32 };
    u32 vt = U8(r, R_VOLUME), n = 1, less = 0;
    if (vt == 2) { n = U32(r, R_DIV_CIRCLE); less = U32(r, R_DIV_CIRCLE + 4); }
    else if (vt == 13) { n = U32(r, R_DIV_LINE); less = U32(r, R_DIV_LINE + 4); }
    else if (vt == 5) n = c->em ? table[U32(c->em, 4 * 14) & 7] : 8;
    else if (vt == 6) n = c->em ? U32(c->em, 4 * 15) : 64;
    else if (vt == 15 && c->shape) n = U32(c->shape, 0);
    if (less && less <= 100) n -= (u32)((f32)n * (f32)less * 0.01f * dx_rand(s));
    return n < 1 ? 1 : n > 4096 ? 4096 : n;
}
/* a shell's thickness: the factor between its inner side (1 - caliber) and 1, as much on every bit of it */
static f32 dxf_shell(u8* r, u32* s)
{
    f32 in = 1.0f - F32(r, R_CALIBER);
    return dx_sqrt(in * in + dx_rand(s) * (1.0f - in * in));
}
/* is the way d inside a ball's part: a cap (sweep_latitude) about one of the axes, or a slice (sweep_longitude) about y */
static u32 dxf_inside(DxfCtx* c, u8* r, const f32* d)
{
    f32 a;
    if (U8(r, R_ARC_TYPE)) {
        u32 ax = U8(r, R_LATITUDE_DIR);
        if (ax > 5) ax = 2;                                /* (+x -x +y -y +z -z) */
        return (ax & 1 ? -d[ax >> 1] : d[ax >> 1]) >= dx_cos(F32(r, R_SWEEP_LAT)) - 1e-4f;
    }
    if (F32(r, R_SWEEP_LONG) > DX_TAU - 1e-3f) return 1;
    a = dx_sqrt(d[0] * d[0] + d[2] * d[2]);
    if (a < 1e-4f) return 1;                               /* (a pole lies in every slice) */
    a = d[2] / a;
    a = (f32)acos((double)(a > 1.0f ? 1.0f : a < -1.0f ? -1.0f : a));
    if (d[0] < 0.0f) a = -a;
    a -= c->from;
    a -= dx_floor(a / DX_TAU + 1e-5f) * DX_TAU;
    return a <= F32(r, R_SWEEP_LONG) + 1e-3f;
}
/* which of the n set points the next particle takes: any one, or number k in order - of those that a ball's cap or slice leaves. (Swagger's
 * five anger marks stand on a table of 32 of which it keeps twelve; counted over all 32 the first five were none of them) */
static u32 dxf_next(DxfCtx* c, u8* r, u32* s, u32 k, u32 n)
{
    u32 ball = U8(r, R_VOLUME) == 5 || U8(r, R_VOLUME) == 6, have = ball ? 0 : n, i;
    f32 d[3];
    for (i = 0; ball && i < n; i++) { dxf_even(i, n, d); have += dxf_inside(c, r, d); }
    if (!have) have = n;
    k = c->how == 2 ? (u32)dx_randn(s, (s32)have) : k % have;
    if (have == n) return k;
    for (i = 0; i + 1 < n; i++) { dxf_even(i, n, d); if (dxf_inside(c, r, d) && !k--) break; }
    return i;
}
/* point i of n: its place and the way outward, in the emitter's space; 0 when that point is cut off */
static u32 dxf_point(DxfCtx* c, DxInst* e, u8* r, u8* blob, u32* s, u32 i, u32 n, f32* pos, f32* d)
{
    u32 vt = U8(r, R_VOLUME), k;
    f32 R[3], ang, long_ = F32(r, R_SWEEP_LONG), stray = F32(r, R_SURFACE_RAND), kk = 1.0f;
    for (k = 0; k < 3; k++) { R[k] = F32(r, R_RADIUS + 4 * k); pos[k] = 0.0f; d[k] = k == 1 ? 1.0f : 0.0f; }
    if (vt == 0) { dx_randdir(s, d); return 1; }
    if (vt <= 3 || vt == 8 || vt == 9) {                   /* circles; cylinders */
        if (vt == 2) {
            u32 full = dx_abs(long_ - DX_TAU) < 1e-3f;
            ang = c->from + long_ * (f32)i / (f32)(full ? n : n > 1 ? n - 1 : 1) + stray * dx_rand2(s);
        } else ang = c->from + long_ * dx_rand(s);
        d[0] = dx_sin(ang); d[1] = 0.0f; d[2] = dx_cos(ang);   /* (0 = +z, 90 degrees = +x) */
        if (vt == 3 || vt == 9) kk = dxf_shell(r, s);
        for (k = 0; k < 3; k++) pos[k] = d[k] * R[k] * kk;
        if (vt >= 8) pos[1] = dx_rand2(s) * R[1];
        return 1;
    }
    if (vt <= 7) {                                         /* balls */
        if (vt == 5 || vt == 6) {
            dxf_even(i, n, d);
            if (!dxf_inside(c, r, d)) return 0;
            if (stray != 0.0f) { f32 q[3]; dx_randdir(s, q); for (k = 0; k < 3; k++) d[k] += q[k] * stray; dx_unit(d); }
        } else {
            u32 cap = U8(r, R_ARC_TYPE), ax = cap ? U8(r, R_LATITUDE_DIR) : 2;
            f32 low = cap ? dx_cos(F32(r, R_SWEEP_LAT)) : -1.0f, y = low + (1.0f - low) * dx_rand(s), w = dx_sqrt(1.0f - y * y), q[3];
            ang = cap ? DX_TAU * dx_rand(s) : c->from + long_ * dx_rand(s);
            q[0] = w * dx_sin(ang); q[1] = y; q[2] = w * dx_cos(ang);
            if (ax & 1) q[1] = -q[1];                      /* (+x -x +y -y +z -z) */
            k = ax < 6 ? ax >> 1 : 1;
            d[k] = q[1]; d[(k + 1) % 3] = q[2]; d[(k + 2) % 3] = q[0];
        }
        if (vt == 7) kk = dxf_shell(r, s);
        for (k = 0; k < 3; k++) pos[k] = d[k] * R[k] * kk;
        return 1;
    }
    if (vt == 10 || vt == 11) {                            /* a box: its faces, all of it */
        for (k = 0; k < 3; k++) pos[k] = dx_rand2(s);
        if (vt == 10) {
            f32 xy = R[0] * R[1], yz = R[1] * R[2], xz = R[0] * R[2], q = dx_rand(s) * (xy + yz + xz);
            k = q < yz ? 0 : q < yz + xz ? 1 : 2;
            pos[k] = pos[k] < 0.0f ? -1.0f : 1.0f;
        }
        for (k = 0; k < 3; k++) { pos[k] *= R[k]; d[k] = pos[k]; }
    } else if (vt == 12 || vt == 13) {                     /* a line along z; its middle moved by a share of its half */
        f32 f = vt == 12 ? dx_rand(s) : n > 1 ? (f32)i / (f32)(n - 1) : 0.5f, L = F32(r, R_LINE_LENGTH);
        pos[2] = (f - 0.5f) * L - F32(r, R_LINE_CENTER) * L * 0.5f;
        d[1] = 0.0f; d[2] = 1.0f;
        return 1;
    } else if (vt == 14) {                                 /* the frame of a rectangle: speed lines come from it to the middle */
        f32 q = dx_rand(s) * (R[0] + R[2]) * 2.0f, sg = q < R[0] + R[2] ? 1.0f : -1.0f;
        if (sg < 0.0f) q -= R[0] + R[2];
        if (q < R[0]) { pos[0] = (2.0f * q - R[0]) * sg; pos[2] = R[2] * sg; }
        else { pos[0] = R[0] * sg; pos[2] = (R[2] - 2.0f * (q - R[0])) * sg; }
        for (k = 0; k < 3; k++) d[k] = pos[k];
    } else if (vt == 15) {                                 /* a mesh's corners */
        f32* v = 0;
        if (c->shape) v = (f32*)(c->shape + 4) + 6 * i;
        else {
            u8* me = dx_mesh(blob, S16(r, R_MESH));
            if (me && U32(me, 0)) v = (f32*)(blob + U32(me, 8)) + 10 * dx_randn(s, S32(me, 0));
        }
        if (v) for (k = 0; k < 3; k++) { pos[k] = v[k]; d[k] = v[3 + k]; }
    }
    if (dx_len(d) > 1e-9f) dx_unit(d); else { d[0] = 0.0f; d[1] = 1.0f; d[2] = 0.0f; }
    return 1;
}

/* ---- a small target in Sword's own shot: no stone before the lens ----
 * There the lens stands on the floor, close to what bursts: at Max Quake 10 m from the middle of a ring of boulders up to 10 m long, at Max Rockfall where the
 * wall of them ends. Sword leaves a gap for it in the one ring that always lies the same way (`dust` of eg771_c03_df_hit_exp01, 230 degrees); how the others fall
 * is chance, another in every play. Ours are the same in every play, and there one boulder hung before the lens for 70 ticks, and another lay so close
 * beside it that each shake put the lens into it. So a mesh whose way would take it to the lens (which looks up more and more: it is held against the lens as
 * it stands at each tick), or that would be taller than half of the picture with its middle in it, is thrown anew, and left out when that has failed six
 * times (dxf_burst). COLO_DYNAMAX_FX_STONES=0: off. */
extern u32 colo_dynamax_own_shot(u32 run, s32 f, f32* lens);       /* (host/gen8_dmxfx.inc) lens: its eye, the way it looks, the tangent of half its angle */
static void dxf_stone(DxfCtx* c, DxRun* run, u8* r, u8* blob)
{
    u8 *me, *st;
    const u8* v;
    f32 lens[7];
    u32 i, k;
    c->stone[0] = c->stone[1] = c->stone[2] = 0.0f;
    if (S16(r, R_MESH) < 0 || !U8(r, R_DEPTH_WRITE) || !run->have_view || !(run->edge[1] > 0.0f)) return;
    st = dx_stage(dm_cur_ri); me = dx_mesh(blob, S16(r, R_MESH));
    if (!me || !st || !dx_max_script(st) || !colo_dynamax_own_shot(dm_cur_ri, run->frame, lens)) return;
    for (v = blob + U32(me, 8), i = 0; i < U32(me, 0); i++, v += 40)
        for (k = 0; k < 3; k++) { f32 a = dx_abs(F32(v, 4 * k)); if (a > c->stone[k]) c->stone[k] = a; }
}
static u32 dxf_at_lens(DxfCtx* c, DxRun* run, DxInst* e, DxP* p)
{
    f32 g[3], q[3], v[3], at[3], l[7], a, h = 0.0f, most = 0.0f, fast = 0.0f, ts = c->calc ? 1.0f : p->tscale;
    s32 t, n = p->life < 150 ? p->life : 150;
    u32 k;
    for (k = 0; k < 3; k++) {
        a = dx_sqrt(p->bm[0][k] * p->bm[0][k] + p->bm[1][k] * p->bm[1][k] + p->bm[2][k] * p->bm[2][k]);
        if (dx_abs(p->x.vel0[k]) * a > fast) fast = dx_abs(p->x.vel0[k]) * a;
        a *= c->stone[k] * p->size[k];
        h += a / 3.0f; if (a > most) most = a;
        q[k] = p->pos[k]; v[k] = p->vel[k];
    }
    if (fast * 14.0f < h) return 0;                        /* (what stays where it is born is the script's) */
    dxf_pull(c, e, p, g);
    for (t = 0; t < n; t++) {
        if (c->calc == 1) { dxf_way(c, p->x.vel0, g, (f32)t + 1.0f, at); for (k = 0; k < 3; k++) q[k] = p->x.pos0[k] + at[k] * p->tscale; }
        if (t % 3 == 0 && colo_dynamax_own_shot(dm_cur_ri, run->frame + t, l)) {
            f32 far, deep = 0.0f, side, up, level = dx_sqrt(l[3] * l[3] + l[5] * l[5]) + 0.0001f;
            dx_xform(p->bm, q, at);
            for (k = 0; k < 3; k++) { at[k] -= l[k]; deep += at[k] * l[3 + k]; }
            side = dx_abs(at[2] * l[3] - at[0] * l[5]) / level;                          /* (it does not lean to a side) */
            up = dx_abs(at[1] - deep * l[4]) / level;
            far = dx_len(at);
            if (deep > -h && far < most + 100.0f * run->shot) return 1;                 /* (100 cm: the script shakes the lens by 80) */
            if (deep > 0.0f && h > 0.45f * l[6] * deep && side * run->edge[1] < run->edge[0] * l[6] * deep && up < l[6] * deep) return 1;
        }
        if (c->calc != 1) for (k = 0; k < 3; k++) { q[k] += v[k] * ts; v[k] = v[k] * c->air + g[k]; }
    }
    return 0;
}

/* ---- a birth ---- */
/* a particle: point i of n of its shape (or whichever is its own: c->how), m the emitter's matrix there (by distance: on the
 * way since the last step). -1 when there is no room, -2 when the shape is cut off there, -3 when it would come before the lens (dxf_at_lens) */
static s16 dxf_make(DxWork* w, DxRun* run, s16 ii, DxfCtx* c, u8* r, u8* blob, f32 m[3][4], u32 i, u32 n)
{
    DxInst* e = &w->inst[ii];
    s16 pi = w->free_p;
    DxP* p;
    u32 own = dxf_mix(e->seed, e->born), s = dxf_mix(own, DXF_PLACE), k, j;
    f32 pos[3], out[3], dir[3], v[3], sh[3], u, all, along, life;
    if (c->how > 1) i = dxf_next(c, r, &s, e->born, n);
    e->born++;
    if (!dxf_point(c, e, r, blob, &s, i, n, pos, out)) return -2;
    if (pi < 0) { run->dropped++; return -1; }
    p = &w->pool[pi];
    w->free_p = p->next;
    p->inst = ii; p->next = -1; p->nkid = 0; p->age = 0; p->has_bm = 1; p->mark = dxt_let(e, r, c->em);
    for (k = 0; k < 3; k++) for (j = 0; j < 4; j++) p->bm[k][j] = m[k][j];
    for (k = 0; k < 3; k++) sh[k] = F32(r, R_FORM_SCALE + 4 * k);
    dxf_anim(c, r, EA_SS, e->time, sh);                        /* (the track takes the number's place) */
    for (k = 0; k < 3; k++) pos[k] *= sh[k];
    if (F32(r, R_POS_RAND) != 0.0f) {
        f32 far;
        s = dxf_mix(own, DXF_STRAY);
        far = F32(r, R_POS_RAND) * dx_rand(&s);
        dx_randdir(&s, v);
        for (k = 0; k < 3; k++) pos[k] += v[k] * far;
    }
    /* its speed: outward, along a direction (in a cone about it), away from the y axis, any way */
    s = dxf_mix(own, DXF_SPEED);
    for (k = 0; k < 3; k++) dir[k] = F32(r, R_VEL_DIR + 4 * k);
    dx_unit(dir);
    u = F32(r, R_VEL_DIR_ANGLE) * 0.017453293f;
    if (u > 0.0f) {
        f32 a[3], b[3], ref[3] = { 1.0f, 0.0f, 0.0f }, z, phi, q;
        if (dx_abs(dir[0]) >= 0.9f) { ref[0] = 0.0f; ref[1] = 1.0f; }
        dx_cross(dir, ref, a); dx_unit(a);
        dx_cross(dir, a, b);
        z = dx_cos(u); z += dx_rand(&s) * (1.0f - z);
        phi = dx_rand(&s) * DX_TAU;
        q = dx_sqrt(1.0f - z * z);
        for (k = 0; k < 3; k++) dir[k] = dir[k] * z + (a[k] * dx_cos(phi) + b[k] * dx_sin(phi)) * q;
    }
    if (c->em && U32(c->em, 4 * 8)) { dxf_world_dir(dx_stage(dm_cur_ri), dir, dir); dxf_turn_back(m, dir, dir); }
    all = F32(r, R_VEL_ALL);
    if (dxf_anim(c, r, EA_OV, e->time, v)) all = v[0];
    along = F32(r, R_VEL_DIR_SCALE);
    if (dxf_anim(c, r, EA_DV, e->time, v)) along = v[0];
    for (k = 0; k < 3; k++) p->vel[k] = out[k] * all + dir[k] * along;
    if (F32(r, R_VEL_XZ) != 0.0f) {
        f32 x = pos[0], z = pos[2], q = dx_sqrt(x * x + z * z);
        if (!(q > 1e-4f)) { f32 a = dx_rand(&s) * DX_TAU; x = dx_sin(a); z = dx_cos(a); q = 1.0f; }    /* (born on the axis: any way) */
        p->vel[0] += x / q * F32(r, R_VEL_XZ); p->vel[2] += z / q * F32(r, R_VEL_XZ);
    }
    for (k = 0; k < 3; k++) p->vel[k] += dx_rand2(&s) * F32(r, R_VEL_DIFFUSION + 4 * k);
    u = 1.0f - dx_rand(&s) * F32(r, R_VEL_RAND_PCT) * 0.01f;
    for (k = 0; k < 3; k++) { p->vel[k] *= u; p->pos[k] = pos[k]; }
    if (c->em && F32(c->em, 4 * 9) != 0.0f) {              /* a share of the emitter's own last step */
        for (k = 0; k < 3; k++) v[k] = e->m[k][3] - e->pm[k][3];
        if (dx_solve3(m, v, v)) for (k = 0; k < 3; k++) p->vel[k] += v[k] * F32(c->em, 4 * 9);
    }
    if (e->parent_p >= 0 && U8(r, R_INHERIT))
        for (k = 0; k < 3; k++) p->vel[k] += w->pool[e->parent_p].vel[k] * F32(r, R_INHERIT_RATE);
    /* how long, how fast (its own pace), how big */
    s = dxf_mix(own, DXF_LIFE);
    life = (f32)S32(r, R_LIFE);
    if (dxf_anim(c, r, EA_PL, e->time, v)) life = v[0];
    life *= 1.0f - dx_rand(&s) * (f32)S32(r, R_LIFE_RAND) * 0.01f;
    p->life = U8(r, R_INFINITE) ? 0x3FFFFFFF : life > 0.0f ? (s32)life : 0;      /* (cut to a whole number, as the programs do) */
    p->tscale = 1.0f + dx_rand2(&s) * F32(r, R_MOMENTUM_RAND);
    u = dx_rand(&s);
    for (k = 0; k < 3; k++) v[k] = F32(r, R_SIZE + 4 * k);
    dxf_anim(c, r, EA_SL, e->time, v);                     /* (the size of those born now: what lives keeps its own) */
    for (k = 0; k < 3; k++) p->size[k] = v[k] * (1.0f - u * F32(r, R_SIZE_RAND_PCT + 4 * k) * 0.01f);
    dxf_take(w, e, r, blob, p);
    s = dxf_mix(own, DXF_FOUR);
    for (k = 0; k < 4; k++) p->rnd[k] = dx_rand(&s);
    p->x.hits = 0;
    for (k = 0; k < 3; k++) { p->x.pos0[k] = p->pos[k]; p->x.vel0[k] = p->vel[k]; p->last[k] = p->pos[k] - p->vel[k]; }
    dxf_move(c, e, r, p);                                  /* (its first step belongs to the frame of its birth) */
    if (c->stone[0] > 0.0f && dxf_at_lens(c, run, e, p)) { p->next = w->free_p; w->free_p = pi; return -3; }
    /* its children */
    s = dxf_mix(own, DXF_CHILD);
    for (k = 0; k < DX_KIDS && (s32)k < S16(r, R_CHILD_COUNT); k++) {
        /* (first_child is the file's own record number) */
        s16 ci = S16(r, R_FIRST_CHILD) >= 0 ? dx_new_inst(w, blob, (u32)S16(r, R_FIRST_CHILD) + k, e->set, pi, &s) : -1;
        if (ci < 0) { run->dropped++; break; }
        w->inst[ci].wait = dxf_wait(blob, w->inst[ci].rec, U8(r, R_INFINITE) ? S32(r, R_LIFE) : p->life);
        p->kid[p->nkid++] = ci;
    }
    if (e->last_p >= 0) w->pool[e->last_p].next = pi; else e->first_p = pi;
    e->last_p = pi;
    return pi;
}
/* one emission, on the way f (0 .. 1) from the emitter's place a step ago to the one now: how many it let out */
static f32 dxf_thin = 1.0f;
static u32 dxf_burst(DxWork* w, DxRun* run, s16 ii, DxfCtx* c, u8* r, u8* blob, f32 f, u32 most)
{
    DxInst* e = &w->inst[ii];
    u32 s = dxf_mix(e->seed, DXF_BURST + e->bursts), n, count, i, j, made = 0;
    f32 rate = F32(r, R_RATE), v[3], m[3][4];
    e->bursts++;
    if (dxf_anim(c, r, EA_TR, e->time, v)) rate = v[0];
    if (c->em) rate *= 1.0f - F32(c->em, 4 * 27) * 0.01f * dx_rand(&s);
    rate *= dxf_thin;
    /* the sweep lies half on each side of the start angle (Fire Blast's two legs, Encore's three lights, Psychic Fangs' jaws) */
    c->from = F32(r, R_SWEEP_START) - 0.5f * F32(r, R_SWEEP_LONG) + (U8(r, R_SWEEP_START_RANDOM) ? DX_TAU * dx_rand(&s) : 0.0f);
    n = dxf_points(c, r, &s);
    c->how = dxf_pick(c, r);
    if (c->how == 1) count = rate > 0.0f ? n : 0;
    else {
        e->acc += rate;
        count = e->acc > 0.0f ? (u32)e->acc : 0;
        e->acc -= (f32)count;
    }
    for (i = 0; i < 3; i++) for (j = 0; j < 4; j++) m[i][j] = f < 1.0f ? e->pm[i][j] + (e->m[i][j] - e->pm[i][j]) * f : e->m[i][j];
    dxf_stone(c, run, r, blob);
    for (i = 0; i < count && made < most; i++) {
        u32 again = 0;
        s16 pi;
        do pi = dxf_make(w, run, ii, c, r, blob, m, i, n); while (pi == -3 && ++again < 6);
        if (pi == -1) break;
        if (pi >= 0) made++;
    }
    return made;
}
/* does it let something out at this step (by time) */
static u32 dxf_due(DxInst* e, u8* r, u8* em)
{
    return e->time >= e->due && (!e->orphan || U8(r, R_ONE_TIME)) && !(e->stopped && U8(r, R_FADE_EMIT)) && !(em && U32(em, 0)) &&
           !(U8(r, R_ONE_TIME) && e->time >= S32(r, R_EMIT_START) + S32(r, R_EMIT_DURATION));
}
/* By the way they go, a swarm's trails can want more particles than there are (118 butterflies with 500 each: eg758_df_butterfly_many, Max
 * Flutterby), and all else there is to see would go without. So these births, and only these, grow fewer once five eighths of the pool
 * are alive, down to none at three quarters. (A file whose rates were made to fit stays below that.) */
static f32 dxf_spare(DxWork* w, DxRun* run)
{
    static s32 at = -1;
    static f32 share;
    if (at != (s32)run->frame) {
        u32 n = 0;
        s16 q;
        for (q = w->free_p; q >= 0; q = w->pool[q].next) n++;
        share = dx_clamp01(((f32)n - 0.25f * (f32)DX_POOL) / (0.125f * (f32)DX_POOL));
        at = (s32)run->frame;
    }
    return share;
}
/* what the emitter lets out at this step */
static void dxf_emit(DxWork* w, DxRun* run, s16 ii, DxfCtx* c, u8* r, u8* blob)
{
    DxInst* e = &w->inst[ii];
    s32 t = e->time, start = S32(r, R_EMIT_START), step = S32(r, R_EMIT_STEP);
    u8* em = c->em;
    if ((e->orphan && !U8(r, R_ONE_TIME)) || (e->stopped && U8(r, R_FADE_EMIT))) return;
    if (t < start || (U8(r, R_ONE_TIME) && t >= start + S32(r, R_EMIT_DURATION))) return;
    if (em && U32(em, 0)) {                                /* by the way it goes in the world, not by time */
        f32 d[3], unit = F32(em, 4), had = e->way, way;
        u32 n, k, most = U32(em, 4 * 5);
        const f32 many = dxt_many(w, run, e, r, blob, &most); /* (a stream's on our longer way, dmxtrail.inc; else 1) */
        s16 q;
        for (k = 0; k < 3; k++) d[k] = e->m[k][3] - e->pm[k][3];
        way = dx_len(d) / c->unit / many;
        if (way < F32(em, 4 * 4)) way = 0.0f;
        if (way < F32(em, 4 * 2)) way = F32(em, 4 * 2);
        if (way > F32(em, 4 * 3)) way = F32(em, 4 * 3);
        way *= many;
        if (!(unit > 1e-4f)) unit = 1e-4f;
        e->way = had + way;
        n = (u32)(e->way / unit);
        if (n > 256) { e->way = unit * 256.0f; n = 256; }
        e->way -= (f32)n * unit;
        for (q = e->first_p; q >= 0 && most; q = w->pool[q].next) most--;     /* (so many may live at once) */
        dxf_thin = n ? dxf_spare(w, run) : 1.0f;
        for (k = 1; k <= n && most; k++) {
            f32 f = way > 0.0f ? ((f32)k * unit - had) / way : 1.0f;
            most -= dxf_burst(w, run, ii, c, r, blob, dx_clamp01(f), most);
        }
        dxf_thin = 1.0f;
        return;
    }
    if (t < e->due) return;
    {
        u32 all = 0;
        const f32 many = dxt_many(w, run, e, r, blob, &all);
        if (many > 1.0f) {                                 /* (on our longer way so many times as often, each at its own place between the two steps: dmxtrail.inc) */
            f32 at = (f32)e->due - e->way, gap;            /* when exactly the next one is due */
            if (at < (f32)t - 1.0f) at = (f32)t - 1.0f;
            while (at <= (f32)t) {
                gap = (f32)(step > 1 ? step : 1);
                if (em && F32(em, 4 * 28) > 0.0f) { u32 s = dxf_mix(e->seed, DXF_BURST + 0x08000000 + e->bursts); gap += (f32)dx_randn(&s, (s32)F32(em, 4 * 28) + 1); }
                dxf_burst(w, run, ii, c, r, blob, dx_clamp01(at - (f32)t + 1.0f), 0xFFFFFFFFu);
                at += gap / many;
            }
            e->due = (s32)at + ((f32)(s32)at < at);
            e->way = (f32)e->due - at;
            return;
        }
        e->way = 0.0f;
    }
    e->due = t + (step > 1 ? step : 1);
    if (em && F32(em, 4 * 28) > 0.0f) { u32 s = dxf_mix(e->seed, DXF_BURST + 0x08000000 + e->bursts); e->due += dx_randn(&s, (s32)F32(em, 4 * 28) + 1); }
    dxf_burst(w, run, ii, c, r, blob, 1.0f, 0xFFFFFFFFu);
}
/* Where a child lets out in this tick: at its parent as that stood when the tick began (at its birth: where it was born), not a step further on,
 * where the parent is drawn. So a stream begins at its source, and what is let out at once and stays (the discs of Prismatic Laser's ball, 28 cm
 * a tick apart from there) stands where its shape says. What goes along is drawn with the parent as it is now. */
static f32 (*dxf_from)[4];               /* (for the next dxf_step alone; 0: no child of a living particle) */
static void dxf_parent_was(const DxfCtx* c, DxInst* e, u8* r, DxP* p, f32 o[3][4])
{
    f32 now[3];
    u32 k;
    for (k = 0; k < 3; k++) {
        now[k] = p->pos[k];
        p->pos[k] = !p->age ? p->x.pos0[k] : c->calc == 1 ? p->pos[k] - p->vel[k] * p->tscale : p->last[k];
    }
    dxf_particle_matrix(e, r, p, o);
    for (k = 0; k < 3; k++) p->pos[k] = now[k];
}
static void dxf_step(DxWork* w, DxRun* run, s16 ii, f32 world[3][4], u8* blob, u32 pset_first, u32* rng)
{
    f32 (*from)[4] = dxf_from;
    DxInst* e = &w->inst[ii];
    u8* r = dx_rec(blob, e->rec);
    DxfCtx c;
    f32 local[3][4];
    u32 k, i;
    s16 pi, prev = -1;
    dxf_from = 0;
    if (e->wait > 0) { e->wait--; return; }                /* (a child whose time has not come) */
    dxf_blocks(&c, blob, e->rec);
    if (!e->ready) dxf_begin(run, e, r, c.em, rng);
    else if (c.em && U32(c.em, 4 * 7) && dxf_due(e, r, c.em)) dxf_spot(e, r, e->bursts);     /* (a new spot for each emission) */
    {
        const s32 now = e->time;
        if (run->set[e->set].horn) e->time = 0x7FFF;       /* (Megahorn's light on a horn: where its own swing ends, dxq_horned) */
        dxf_local(&c, e, r, local);
        e->time = now;
    }
    dx_mul(from ? from : world, local, e->m);
    if (!e->ready) for (i = 0; i < 3; i++) for (k = 0; k < 4; k++) e->pm[i][k] = e->m[i][k];
    if (!e->ready) run->passes |= 1u << e->pass;
    e->ready = 1;
    dxf_emitter(&c, run, e, r, blob);
    /* those that live go on a frame, or end */
    for (pi = e->first_p; pi >= 0; ) {
        DxP* p = &w->pool[pi];
        s16 nx = p->next;
        if (p->age < p->life) { p->age++; dxf_move(&c, e, r, p); } else p->life = -1;
        if (p->life < 0) dxf_end(w, e, r, blob, pi, prev); else prev = pi;
        pi = nx;
    }
    dxf_follow_alpha(w, e, c.em, blob);
    dxf_emit(w, run, ii, &c, r, blob);
    for (i = 0; i < 3; i++) for (k = 0; k < 4; k++) e->pm[i][k] = e->m[i][k];
    if (from) dx_mul(world, local, e->m);
    {
        u32 kind;
        u8* rib = dxf_ribbon(blob, e->rec, &kind);
        if (rib) dxr_step(w, run, e, r, blob, rib, kind);
    }
    /* the children of the living, then those whose parent is gone */
    for (pi = e->first_p; pi >= 0; pi = w->pool[pi].next) {
        DxP* p = &w->pool[pi];
        f32 pm[3][4], was[3][4];
        if (!p->nkid) continue;
        dxf_particle_matrix(e, r, p, pm);
        dxf_parent_was(&c, e, r, p, was);
        for (k = 0; k < p->nkid; k++) if (p->kid[k] >= 0) {
            dxf_from = was;
            dx_step_inst(w, run, p->kid[k], pm, blob, pset_first, rng);
            dxf_from = 0;
        }
    }
    {
        s16 o = e->orphans, oprev = -1;
        while (o >= 0) {
            DxInst* ce = &w->inst[o];
            s16 nx = ce->next;
            if (e->stopped && !ce->stopped) dx_stop_inst(w, o);
            dx_step_inst(w, run, o, ce->om, blob, pset_first, rng);
            if (ce->first_p < 0 && ce->orphans < 0 && !dxf_open(ce, dx_rec(blob, ce->rec))) {
                if (oprev >= 0) w->inst[oprev].next = nx; else e->orphans = nx;
                ce->next = -1;
                dx_free_inst(w, o);
            } else oprev = o;
            o = nx;
        }
    }
    e->time++;
}
