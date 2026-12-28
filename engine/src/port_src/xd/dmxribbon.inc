/* Ribbons: part of dmxfx.c, read by dmxlayer.inc after its looks.
 *
 * Three kinds of emitter draw no cards but strips: EP02 (the way a particle has come), EP03 (the same, thinner towards an
 * end, up to 127 points) and EP01 (one strip through all of an emitter's particles). Where a strip's vertices stand, its
 * colour, its alpha and its picture are the packs' own vertex programs', compared with all 42 of them number by
 * number; which points a strip has, how it is smoothed and when it ends no
 * program shows: that is deduced.
 *
 * dxr_step keeps the points while the particles are stepped, dxr_draw makes the strips when the emitter is drawn. */

extern double acos(double x);
static f32 dxr_acos(f32 x) { return (f32)acos((double)dx_clamp01(x)); }
typedef struct { f32 p[3], d[3], a[3], w; const DxlLook* L; } DxrSpot;     /* a point: place, direction, axis, width, look */
#define DXR_MOST 1408                                      /* (127 pieces of 11) */
static DxrSpot dxr_raw[130], dxr_spot[DXR_MOST];
static struct { f32 v[2][3], n[3], fade; } dxr_row[DXR_MOST];              /* a point's two vertices, in the camera's space */

/* ---- the points ---- */
static DxrPoint* dxr_at(DxWork* w, DxrStrip* s, u32 i)     /* (0 the newest) */
{
    u32 at = ((u32)s->head + s->cap - i) % s->cap;
    return &w->point[s->blk[at / DXR_PER] * DXR_PER + at % DXR_PER];
}
static void dxr_drop(DxWork* w, DxP* p)
{
    DxrStrip* s = &w->strip[p->strip - 1];
    u32 k;
    for (k = 0; k < 8; k++) if (s->blk[k] >= 0) {
        w->block_next[s->blk[k]] = w->free_block;
        w->free_block = s->blk[k];
        s->blk[k] = -1;
    }
    s->next = w->free_strip;
    w->free_strip = (s16)(p->strip - 1);
    p->strip = 0;
}
/* the particle is there now: a new point every `every` + 1 steps, the newest goes along with it in between */
static void dxr_push(DxWork* w, DxP* p, u32 most, u32 every, const f32* pos, f32 wide, const f32* axis)
{
    DxrStrip* s;
    DxrPoint* q;
    u32 k;
    if (!p->strip) {
        if (w->free_strip < 0) return;
        p->strip = (s16)(w->free_strip + 1);
        s = &w->strip[w->free_strip];
        w->free_strip = s->next;
        s->n = s->head = s->gap = 0;
        s->cap = (u8)most;
    } else s = &w->strip[p->strip - 1];
    if (s->n > 1 && s->gap) s->gap--;
    else {
        u32 at = s->n ? (s->head + 1u) % s->cap : 0;
        if (s->blk[at / DXR_PER] < 0) {
            if (w->free_block < 0) return;                 /* (no room: the strip stands still) */
            s->blk[at / DXR_PER] = w->free_block;
            w->free_block = w->block_next[w->free_block];
        }
        s->head = (u8)at;
        if (s->n < s->cap) s->n++;
        s->gap = (u8)(every > 200 ? 200 : every);
    }
    q = dxr_at(w, s, 0);
    for (k = 0; k < 3; k++) { q->p[k] = pos[k]; q->a[k] = axis[k]; }
    q->w = wide; q->mark = dxt_now;
}
/* after an emitter's step: its particles' points. In the world, or (word 1) in the emitter's space, with which they go on */
static void dxr_step(DxWork* w, DxRun* run, DxInst* e, u8* r, u8* blob, u8* rib, u32 kind)
{
    f32 smooth = kind == 2 ? F32(rib, 4 * 9) : 0.0f, wide = 1.0f, y[3], number;
    u32 local = U32(rib, 4) == 1, most, every, k;
    s16 pi;
    if (kind == 1) return;                                 /* (through the particles as they are) */
    number = F32(rib, 4 * (kind == 2 ? 5 : 6));
    most = number < 2.0f ? 2 : number > 128.0f ? 128 : (u32)number;
    number = F32(rib, 4 * (kind == 2 ? 6 : 7));
    every = number > 0.0f ? (u32)number : 0;
    for (k = 0; k < 3; k++) y[k] = local ? (k == 1 ? 1.0f : 0.0f) : e->m[k][1];
    dx_unit(y);
    if (!local) wide = dxl_scale(run, e, 0);
    dxl_track1 = dxf_word(blob, e->rec, DXFT('E', 'A', 'A', '1'));
    for (pi = e->first_p; pi >= 0; pi = w->pool[pi].next) {
        DxP* p = &w->pool[pi];
        DxlLook L;
        f32 q[3];
        dxl_look(e, r, p, &L);
        if (local) for (k = 0; k < 3; k++) q[k] = p->pos[k];
        else {
            f32 m[3][4];
            dxf_particle_matrix(e, r, p, m);
            for (k = 0; k < 3; k++) q[k] = m[k][3];
        }
        if (smooth > 0.0f && smooth < 1.0f && p->strip && w->strip[p->strip - 1].n) {
            f32* was = dxr_at(w, &w->strip[p->strip - 1], 0)->p;
            for (k = 0; k < 3; k++) q[k] = was[k] + (q[k] - was[k]) * smooth;
        }
        dxr_push(w, p, most, every, q, L.size[0] * wide, y);
    }
    dxl_track1 = 0;
}

/* ---- a strip ---- */
/* n points of dxr_raw (0 the head) made into the strip's: `div` more between two of them on a smooth curve (Catmull and
 * Rom's), and each point's direction, towards the next newer one */
static u32 dxr_curve(u32 n, u32 div, f32 lag)
{
    u32 i, j, k, m = 0, all = (n - 1) * (div + 1) + 1;
    lag = lag > 0.0f && lag < 1.0f ? 1.0f - (f32)pow(1.0 - (double)lag, 1.0 / (double)(div + 1)) : 0.0f;
    if (all > DXR_MOST) { div = (DXR_MOST - 1) / (n - 1) - 1; all = (n - 1) * (div + 1) + 1; }
    for (i = 0; i + 1 < n; i++) {
        const DxrSpot *a = &dxr_raw[i ? i - 1 : 0], *b = &dxr_raw[i], *c = &dxr_raw[i + 1], *d = &dxr_raw[i + 2 < n ? i + 2 : n - 1];
        for (j = 0; j <= div; j++) {
            f32 t = (f32)j / (f32)(div + 1), t2 = t * t, t3 = t2 * t;
            DxrSpot* o = &dxr_spot[m++];
            for (k = 0; k < 3; k++) {
                o->p[k] = j ? 0.5f * (2.0f * b->p[k] + (c->p[k] - a->p[k]) * t + (2.0f * a->p[k] - 5.0f * b->p[k] + 4.0f * c->p[k] - d->p[k]) * t2 +
                                      (3.0f * (b->p[k] - c->p[k]) + d->p[k] - a->p[k]) * t3) : b->p[k];
                o->a[k] = b->a[k] + (c->a[k] - b->a[k]) * t;
            }
            o->w = b->w + (c->w - b->w) * t;
            o->L = b->L;
        }
    }
    dxr_spot[m++] = dxr_raw[n - 1];
    for (i = all; i-- > 0; ) {                             /* (from the tail, so that a point that stands still takes the one before) */
        DxrSpot* o = &dxr_spot[i];
        const DxrSpot *b = &dxr_spot[i ? i - 1 : 0], *c = &dxr_spot[i + 1 < all ? i + 1 : i];
        for (k = 0; k < 3; k++) o->d[k] = b->p[k] - c->p[k];
        if (dx_len(o->d) > 1e-7f) dx_unit(o->d);
        else if (i + 1 < all) for (k = 0; k < 3; k++) o->d[k] = dxr_spot[i + 1].d[k];
        else o->d[0] = o->d[1] = o->d[2] = 0.0f;
        if (lag > 0.0f && i + 1 < all) {                   /* (the turn of the strip follows its way only so fast) */
            const f32* was = dxr_spot[i + 1].d;
            if (dx_len(was) > 0.5f) for (k = 0; k < 3; k++) o->d[k] = was[k] + (o->d[k] - was[k]) * lag;
            dx_unit(o->d);
        }
    }
    for (i = 1; i < all; i++) if (dx_len(dxr_spot[i].d) < 0.5f) for (k = 0; k < 3; k++) dxr_spot[i].d[k] = dxr_spot[i - 1].d[k];
    return all;
}
/* the way a strip's width lies at a point: type 0 turned to the camera, 2 the emitter's axis, 3 between its two sides, as it is seen */
static void dxr_side(DxRun* run, u32 kind, u32 type, u32 pass, const DxrSpot* q, f32* o)
{
    f32 eye[3], a[3], t[3];
    u32 k;
    if (type == 2) {
        for (k = 0; k < 3; k++) o[k] = q->a[k];
        if (pass) { dx_cross(q->a, q->d, t); for (k = 0; k < 3; k++) o[k] = t[k]; }
    } else if (type == 3) {
        f32 s1[3], s2[3], m;
        const f32* fwd = run->camfwd;
        dx_cross(q->a, q->d, s1); dx_unit(s1);
        dx_cross(q->d, fwd, s2); dx_unit(s2);
        m = (dxr_acos(dx_abs(dx_dot(q->d, fwd))) + dxr_acos(dx_abs(dx_dot(s1, s2)))) * 0.63661977f;
        for (k = 0; k < 3; k++) o[k] = (2.0f - m) * s1[k] + m * q->a[k];
        if (pass) { dx_unit(o); dx_cross(o, q->d, t); for (k = 0; k < 3; k++) o[k] = t[k]; }
    } else {
        for (k = 0; k < 3; k++) eye[k] = kind == 3 ? run->campos[k] - q->p[k] : run->camfwd[k];
        dx_unit(eye);
        dx_cross(eye, q->d, a);
        for (k = 0; k < 3; k++) o[k] = a[k];
        if (pass) { dx_unit(a); dx_cross(a, q->d, o); }
    }
    if (dx_len(o) > 1e-6f) dx_unit(o); else for (k = 0; k < 3; k++) o[k] = run->camright[k];
}
/* a slot's picture on a strip (u 0 1 across it, v 0 at its head): as a card's, but its speed across runs the other way; a mirrored one goes
 * u, v -> -u, -v (a card's 1 - u, 1 - v); a row fitted to the life takes 100 frames, for the program does not know the life */
static void dxr_uv(u8* r, DxP* p, u32 s, DxlUv* o)
{
    s32 life = p->life;
    p->life = 100;
    dxl_uv(r, p, s, o);
    p->life = life;
    o->T[0] -= 2.0f * F32(r, R_UV + 80 * s + 8) * (f32)p->age;
    o->flip <<= 4;                                         /* (not dxl_card_uv's to turn) */
}
static void dxr_at_uv(const DxlUv* o, f32 u, f32 v, f32* t)
{
    dxl_card_uv(o, (o->flip & 16 ? -u : u) - 0.5f, 0.5f - (o->flip & 32 ? -v : v), t);
}
/* one strip: the n points of dxr_raw, of a full length of `full` */
static void dxr_strip(DxRun* run, u8* r, u8* rib, u32 kind, u8* tex[3], f32 view[3][4], f32 unit, DxP* p, u32 n, u32 full, f32 lie, u32* room)
{
    u32 type = U32(rib, 0), cross = U32(rib, 8) == 1 && (kind == 3 || type == 2), grown = U32(rib, 12) == 1, div, all, pass, i, k, s;
    u32 normal = dxl_kind == 2, okind = U8(r, R_OFFSET_TYPE), slide = U8(r, R_BITS2) & 64;
    f32 head = F32(rib, 4 * (kind == 1 ? 6 : kind == 2 ? 7 : 8)), tail = F32(rib, 4 * (kind == 1 ? 7 : kind == 2 ? 8 : 9));
    f32 off = F32(r, R_OFFSET), span, forth = 0.0f;
    DxlUv uv[3];
    if (dxl_fore.fore > 0.0f) {                            /* (a burst inside a body, dmxlayer.inc: by up to 32 of its places) */
        f32 v[32][3];
        const u32 m = n < 32 ? n : 32;
        for (i = 0; i < m; i++) {
            const f32* q = dxr_raw[m > 1 ? i * (n - 1) / (m - 1) : 0].p;
            for (k = 0; k < 3; k++) v[i][k] = view[k][0] * q[0] + view[k][1] * q[1] + view[k][2] * q[2] + view[k][3];
        }
        forth = dxl_forth((const f32 (*)[3])v, m, lie != 0.0f ? lie : okind == 2 ? 0.0f : off * unit, DXL_SOLID);
    }
    div = kind == 3 ? U32(rib, 40) : (u32)F32(rib, 4 * (kind == 1 ? 5 : 4));
    if (div > 10) div = 10;
    all = dxr_curve(n, div, kind == 2 ? F32(rib, 40) : 0.0f);
    span = (f32)((grown && full > n ? (full - 1) * (div + 1) + 1 : all) - 1);
    for (s = 0; s < 3; s++) if (tex[s]) dxr_uv(r, p, s, &uv[s]);
    for (pass = 0; pass <= cross; pass++) {
        if (*room < all - 1) return;
        *room -= all - 1;
        for (i = 0; i < all; i++) {
            const DxrSpot* q = &dxr_spot[i];
            f32 side[3], c[3], h[3], t = (f32)i / (f32)(all - 1), w = q->w, d, by;
            dxr_side(run, kind, type, pass, q, side);
            if (kind == 3) w *= F32(rib, 4 * 23) + (F32(rib, 4 * 24) - F32(rib, 4 * 23)) * t;
            for (k = 0; k < 3; k++) {
                c[k] = view[k][0] * q->p[0] + view[k][1] * q->p[1] + view[k][2] * q->p[2] + view[k][3];
                h[k] = (view[k][0] * side[0] + view[k][1] * side[1] + view[k][2] * side[2]) * w * 0.5f;
            }
            dxr_row[i].fade = q->L->fade * (head + (tail - head) * t);
            if (U8(r, R_NEAR_ON)) {
                f32 lo = F32(r, R_NEAR_ALPHA) * dxl_eye, hi = F32(r, R_NEAR_ALPHA + 4) * dxl_eye;
                dxr_row[i].fade *= dx_clamp01((-c[2] - lo) / (dx_abs(hi - lo) > 1e-6f ? hi - lo : 1e-6f));
            }
            if (U8(r, R_FAR_ON)) {
                f32 lo = F32(r, R_FAR_ALPHA) * dxl_eye, hi = F32(r, R_FAR_ALPHA + 4) * dxl_eye;
                dxr_row[i].fade *= 1.0f - dx_clamp01((-c[2] - lo) / (dx_abs(hi - lo) > 1e-6f ? hi - lo : 1e-6f));
            }
            if (normal) {
                f32 way[3];
                for (k = 0; k < 3; k++) way[k] = view[k][0] * q->d[0] + view[k][1] * q->d[1] + view[k][2] * q->d[2];
                dx_cross(h, way, dxr_row[i].n);
                dx_unit(dxr_row[i].n);
                if (dxl_graph) {                           /* (as dxl_cards: the param curve's rest, the time) */
                    f32 behind = dx_dot(dxr_row[i].n, c) > 0.0f ? 2.0f : 0.0f;
                    dxr_row[i].n[0] = q->L->more[0]; dxr_row[i].n[1] = q->L->more[1];
                    dxr_row[i].n[2] = behind + (f32)p->age / (f32)(p->life > 0 ? p->life : 1);
                }
            }
            by = okind == 2 || lie != 0.0f ? 0.0f : off * (slide && okind == 0 ? q->w : unit);     /* (nearer to the eye) */
            d = dx_len(c);
            if (by != 0.0f && okind == 1 && d > 1e-4f) for (k = 0; k < 3; k++) c[k] *= 1.0f - by / d;
            for (s = 0; s < 2; s++) {
                f32* v = dxr_row[i].v[s];
                for (k = 0; k < 3; k++) v[k] = s ? c[k] + h[k] : c[k] - h[k];
                if (by != 0.0f && okind != 1) {
                    f32 g;
                    d = slide ? -v[2] : dx_len(v);
                    g = d > 1e-4f ? 1.0f - by / d : 1.0f;
                    if (g < 0.02f) g = 0.02f;
                    for (k = 0; k < 3; k++) v[k] *= g;
                }
                if (forth > 0.0f && v[2] < -1e-3f) {
                    const f32 g = forth < -0.8f * v[2] ? 1.0f + forth / v[2] : 0.2f;
                    for (k = 0; k < 3; k++) v[k] *= g;
                }
            }
        }
        GXBegin(0x80, 7, (u16)(4 * (all - 1)));
        for (i = 0; i + 1 < all; i++) for (k = 0; k < 4; k++) {
            u32 at = i + (k == 1 || k == 2), u = k >= 2;
            const DxlLook* L = dxr_spot[at].L;
            f32 *v = dxr_row[at].v[u], *nv = dxr_row[at].n, t[2];
            GXPosition3f32(v[0], v[1], v[2]);
            if (normal) GXNormal3f32(nv[0], nv[1], nv[2]);
            for (s = 0; s < 3; s++) {
                if (tex[s]) dxr_at_uv(&uv[s], (f32)u, (f32)at / span, t); else t[0] = t[1] = 0.0f;
                GXTexCoord2f32(t[0], t[1]);
            }
            GXTexCoord2f32(L->c0[0], L->c0[1]); GXTexCoord2f32(L->c0[2], L->c0[3]);
            GXTexCoord2f32(L->c1[0], L->c1[1]); GXTexCoord2f32(L->c1[2], L->c1[3]);
            GXTexCoord2f32(L->strength, dxr_row[at].fade);
        }
        GXEnd();
        dxl_bytes += (all - 1) * 4 * (normal ? 88 : 76);
        dx_dbg_verts += 4 * (all - 1);
    }
}
/* the ribbons of an emitter whose material is set: n of its particles, their looks in dxl_looks */
static void dxr_draw(DxWork* w, DxRun* run, DxInst* e, u8* r, u8* rib, u32 kind, u8* tex[3], f32 view[3][4], f32 unit, u32 n)
{
    u32 room = dxl_bytes < 0x480000 ? (0x480000 - dxl_bytes) / 352 : 0, at, i, k, local = U32(rib, 4) == 1;
    f32 lie = U8(r, R_OFFSET_TYPE) == 0 && !(U8(r, R_BITS2) & 64) ? F32(r, R_OFFSET) * unit : 0.0f, wide = 1.0f;
    GXSetCullMode(0);
    dxl_fore_of(run, e, view);
    colo_fx_layer_f(LV(7, 3), lie);
    dxl_desc(U8(r, R_FRESNEL_ON) || dxl_graph || dxl_last > 1 ? 2 : 1);
    if (local || kind == 1) wide = dxl_scale(run, e, 0);
    colo_fx_layer_send(dxl_graph ? LW_OWN : dxl_last > 1 ? LW_ALL : LW_QUAD);
    if (kind == 1) {                                       /* one strip through all of them, the newest its head */
        u32 m = n > 128 ? 128 : n;
        if (n < 2) return;
        for (i = 0; i < m; i++) {
            DxP* p = &w->pool[dxl_order[n - 1 - i]];
            DxrSpot* o = &dxr_raw[i];
            f32 q[3][4];
            dxf_particle_matrix(e, r, p, q);
            for (k = 0; k < 3; k++) { o->p[k] = q[k][3]; o->a[k] = e->m[k][1]; }
            dx_unit(o->a);
            o->w = dxl_looks[n - 1 - i].size[0] * wide;
            o->L = &dxl_looks[n - 1 - i];
        }
        if (U32(rib, 16) == 1 && m > 2) dxr_raw[m++] = dxr_raw[0];         /* (closed to a ring) */
        dxr_strip(run, r, rib, kind, tex, view, unit, &w->pool[dxl_order[n - 1]], m, m, lie, &room);
        return;
    }
    for (at = 0; at < n; at++) {
        DxP* p = &w->pool[dxl_order[at]];
        DxrStrip* s;
        if (!p->strip) continue;
        s = &w->strip[p->strip - 1];
        if (s->n < 2) continue;
        for (i = 0; i < s->n; i++) {
            DxrPoint* q = dxr_at(w, s, i);
            DxrSpot* o = &dxr_raw[i];
            if (local) { dx_xform(e->m, q->p, o->p); dx_xdir(e->m, q->a, o->a); dx_unit(o->a); }
            else for (k = 0; k < 3; k++) { o->p[k] = q->p[k]; o->a[k] = q->a[k]; }
            o->w = q->w * wide;
            o->L = &dxl_looks[at];
        }
        dxr_strip(run, r, rib, kind, tex, view, unit, p, s->n, s->cap, lie, &room);
    }
}
