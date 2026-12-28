/* What a shot leaves behind it on its way: part of dmxfx.c, read after dmxplaces.inc.
 *
 * In the scripts the two of a battle stand 440 cm apart, and so far a shot flies. Ours stand two to four times as far apart in the shot's own
 * measure, and it has the same time: it flies that much faster. What it lets go of on the way (drops, smoke, flames, leaves, a ribbon's points) stays
 * where it was let out and lives as long as in the source. So a trail that hung on its shot as a short thick curtain was drawn out to a long
 * thin band with holes: the drops behind Sludge Bomb, upright cards as in the source, stood in a row like the graph of a sound.
 *
 * So what is left behind comes along behind the shot: at every step by what our step is longer than the script's, on the way the shot has
 * really come. Each piece is then at every moment as far behind the shot as in the source, measured along that way. Its age, its own motion
 * and its size stay what they are, and so does the shot. What is let out by distance counts the script's way, for the same reason.
 *
 * What stays where it is: what an emitter lets out once, at the mouth, before the shot has left (a flash, a ring); what lies on the floor or was left
 * there by a set that runs along it (cracks, shadows, rows of rocks); sets on the lens or at a joint; glides that are at most 1.3 times as long as in the script
 * (scenes that are laid evenly over our field). When the shot has arrived nothing comes along any more.
 *
 * Two things must not be torn off from where they came from, and brought along they would be: a stream, which still joins the two when its head arrives (Water Gun,
 * Flamethrower, Absorb, the rings of Supersonic: dxt_stream), and what the user's own body leaves behind it when it runs over itself (Take Down, Aqua Jet:
 * colo_move_runs); the view often looks back along that way, and it would be empty. What these let out stays where it was let out, and it is as many times more as our
 * way is longer, each piece at its own place between the two steps (dxf_emit): as dense as in the source, all the way.
 * COLO_MOVES_FX_TRAILS=0: all of it stays where it was let out, as before. */
extern u32 colo_move_trails(void);                          /* (host/gen8_dmxfx.inc) */
extern u32 colo_move_runs(u32 run, s32 from, s32 to);       /* (host/move_motion.inc) */
#define DXT_FROM 1.3f         /* so much longer a glide must be than in the script */
#define DXT_MOUTH 40.0f       /* so far, in the script's centimetres, a shot has left its mouth */
#define DXT_LEAD 16           /* what a stream has let out in so many steps before the shot flew off still belongs to it, the oldest less and less */
#define DXT_STAYS (-2)

/* the script's way from the one to the other in centimetres, 0: it has none (on itself, on a friend); way: its direction here */
static f32 dxt_lane(u8* st, f32* way)
{
    f32 a[3], b[3], ax[3][3], h, gap, lane;
    u32 k;
    if (SW(st, DX_W_MODE) != 3 || dm_cur_ri >= DX_RUNS) return 0.0f;
    dx_who(st, 0, a, ax, &h);
    dx_who(st, 1, b, ax, &h);
    for (k = 0; k < 3; k++) way[k] = b[k] - a[k];
    way[1] = 0.0f;
    gap = dx_len(way);
    if (!(gap > 1.0f)) return 0.0f;
    dx_unit(way);
    if (!dx_is_move(st)) return 1660.0f + (SW(st, DX_W_TSIZE) == 62 ? 1660.0f : 220.0f);     /* (the user is a giant) */
    lane = colo_move_actor_set(dm_cur_ri, 0, 6, 0.0f);
    return lane > 0.0f ? gap / lane : 0.0f;
}
/* (a command's place, o: where that is here) how far along the script's way it lies, in centimetres from the user's home towards the other's. cur: where the last one lay */
static f32 dxt_at(u8* st, u8* tr, const DxPose* o, f32 cur, u32 have, f32 lane)
{
    const u32 who = U8(tr, 6) == 1, place = U8(tr, 0x19) & 0x0F, node = U8(tr, 5), giant = SW(st, DX_W_TSIZE) == 62;
    const f32 z = F32(tr, 16) / (place == 3 && !giant && dx_is_move(st) ? 2.8f : 1.0f);
    f32 org[3], ax[3][3], h, on = 0.0f;
    u32 k;
    if (U8(tr, 4) == 5) {
        if (have && (node & 0x87) > 0x80 && (node >> 2 & 1)) return cur + (who ? -z : z);       /* (this command leaves the way alone) */
        if (!dx_is_move(st)) { if (place) return 1660.0f - (z - 1660.0f); }                      /* (from the middle of the field) */
        else if (who && (place == 1 || place == 2)) return (giant ? 220.0f : 0.5f * lane) - (z - (place == 1 ? 250.0f : 700.0f));
    }
    /* at one of the two: by that one's own measure, but a run of its body does not count; far before it by the file */
    if (z > 200.0f || z < -200.0f) on = z;
    else if (o->unit > 1e-9f) {
        dx_who(st, who, org, ax, &h);
        for (k = 0; k < 3; k++) on += (o->p[k] - org[k]) * ax[k][2] / o->unit;
        on = on < z - 90.0f ? z - 90.0f : on > z + 90.0f ? z + 90.0f : on;
    }
    return who ? lane - on : on;
}
/* A stream: when its head arrives, what it has let out, or what it and its like have let out together, is still seen over four fifths of the way or more, in every flight the set
 * makes. Its like: sets of the same name that set out from the same place one after another (the two of Giga Drain, the three of Mud Shot, the five of Ice Shard); pillars that come
 * together from four sides are no stream.
 * Measured for all 288 flights of the moves, each flown on the script's own lane and drawn by the source's own programs, from the side; without the user's own body, and without
 * what runs along the floor. The births are thrown by dice: those near the border were flown five times, and the middle one counts. (The three swaps are one effect in three colours: they
 * stand together at the border. The Max Moves are not measured: their two stand about as far apart here as in the script.) */
static u32 dxt_stream(const u8* name)
{
    static const char* const all[] = { "ew048_bullet", "ew053_fire_ran", "ew055_at_shot01", "ew063_beam_02", "ew071_at_movept", "ew072_at_movept", "ew126_bullet", "ew138_bullet",
        "ew141_bullet_life", "ew177_wind_stop", "ew202_at_movept", "ew255_at_out", "ew285_bullet", "ew311_elements_ice", "ew317_at_rock", "ew341_bullet", "ew350_at_rock",
        "ew352_bullet_st01", "ew366_at_wind", "ew384_bullet", "ew385_bullet", "ew420_bullet", "ew479_at_rock", "ew540_Barrett", "ew556_bullet01_start", "ew595_bullet", "ew668_bullet",
        "ew683_bullet", "ew783_ring", "ew787_at_bullet", "ew0843_arrow", "ew0858_water", "ew0889_bullet", "ew0891_absorb01", "ew0905_bullet02" };
    u32 k;
    for (k = 0; k < sizeof all / sizeof all[0]; k++) if (dx_prefix(name, all[k])) return 1;
    return 0;
}
/* A glide from `cur` to `nw`, in the script from `from` to `to`. By how much its last step is longer than the script's: s->more. Comes back with where it is in the script now. */
static f32 dxt_glide(DxSet* s, u8* ent, u8* tr, const DxPose* cur, const DxPose* nw, const f32* way, f32 from, f32 to, s32 f, s32 till)
{
    const s32 a = S16(tr, 0), b = S16(tr, 2);
    const u32 code = U8(tr, 0x1A);
    const f32 part = U8(tr, 0x1B) ? 0.01f * (f32)U8(tr, 0x1B) : 1.0f;
    const f32 share = dxq_share(a, b, till, code) * part, was = dxq_share(a, b, till < f ? till : f - 1, code) * part;
    const f32 unit = cur->unit + (nw->unit - cur->unit) * dx_clamp01(share), its = dx_abs(to - from);
    f32 ours = 0.0f;
    u32 k;
    for (k = 0; k < 3; k++) { ours += (nw->p[k] - cur->p[k]) * way[k]; s->more[k] *= 1.0f - share; }
    if (to < from) ours = -ours;
    if (its >= 20.0f && ours > its * unit * DXT_FROM) {
        const f32 more = (ours - its * unit) * (share - was) * (to < from ? -1.0f : 1.0f);
        for (k = 0; k < 3; k++) s->more[k] += way[k] * more;
        s->lands = b;
        for (s->leaves = a; s->leaves < b && dxq_share(a, b, s->leaves, code) * part * its < DXT_MOUTH; s->leaves++) {}
        s->stays = dxt_stream(ent) || (((from < 150.0f && to > 300.0f) || (from > 300.0f && to < 150.0f)) && colo_move_runs(dm_cur_ri, a, b));
    }
    return from + (to - from) * share;
}

/* how many times as much an emitter lets out at this step than the file says (dmxfields.inc), and so many more may live: 1, but for what a stream or a running body leaves in the air */
static f32 dxt_many(const DxWork* w, const DxRun* run, const DxInst* e, u8* r, u8* blob, u32* most)
{
    const f32 jet = run->set[e->set].jet;
    const DxInst* on = e;
    if (!(jet > 1.0f) || e->orphan || U8(r, R_FOLLOW) != 1) return 1.0f;
    while (on->parent_p >= 0) {                            /* (what it hangs on must fly along, as Ice Shard's crystals do: a piece that lies in the air does not, and of those there are more) */
        on = &w->inst[w->pool[on->parent_p].inst];
        if (on->orphan || U8(dx_rec(blob, on->rec), R_FOLLOW) == 1) return 1.0f;
    }
    *most = (u32)((f32)*most * jet);
    return dxt_fill;
}

/* ---- the way a set has come, and what goes along on it ---- */
static DxtMark* dxt_mark(DxtWay* y, s32 k) { return &y->mark[(u32)k % DXT_STEPS]; }
static DxtWay* dxt_new(DxWork* w, u32 ri, u32 i, DxSet* s)
{
    u32 j;
    for (j = 0; j < DXT_WAYS; j++) {
        const u32 of = w->way[j].of;                       /* (free: nobody's, or of a set that is over) */
        if (of) {
            const DxSet* q = &w->run[(of - 1) / DX_SETS].set[(of - 1) % DX_SETS];
            if (q->on && q->way == (s16)(j + 1)) continue;
        }
        w->way[j].of = 1 + ri * DX_SETS + i;
        s->way = (s16)(j + 1);
        return &w->way[j];
    }
    return 0;                                              /* (no room: as without) */
}
/* The mark of what an emitter lets out at this step (dmxfields.inc). Near the mouth: does it let out more, once the shot has left? If not, it stays there. */
static s32 dxt_let(const DxInst* e, u8* r, u8* em)
{
    const s32 end = S32(r, R_EMIT_START) + S32(r, R_EMIT_DURATION) - e->time;
    if (dxt_near <= 0) return dxt_now;
    if (U8(r, R_ONE_TIME) && end <= dxt_near) return DXT_STAYS;
    if (!(em && U32(em, 0)) && e->due - e->time > dxt_ends) return DXT_STAYS;                  /* (its next comes after the flight) */
    return dxt_now;
}
/* The shot flies off: what its streams have let out in the last steps goes along. n: the last step before it flew */
static void dxt_leave(DxWork* w, u8* blob, DxtWay* y, s16 ii, s32 n)
{
    DxInst* e = &w->inst[ii];
    u8* r = dx_rec(blob, e->rec);
    const u32 stays = dxt_let(e, r, dxf_word(blob, e->rec, DXFT('E', 'M', 'I', 'T'))) == DXT_STAYS;
    s16 pi;
    u32 k;
    for (pi = e->first_p; pi >= 0; pi = w->pool[pi].next) {
        DxP* p = &w->pool[pi];
        if (U8(r, R_FOLLOW) == 1 && p->has_bm) {
            if (p->mark == -1 && !stays && p->age < DXT_LEAD) p->mark = n - p->age;
            else if (stays && (p->mark == -1 || p->mark > y->flew)) p->mark = DXT_STAYS;
        } else for (k = 0; k < p->nkid; k++) if (p->kid[k] >= 0) dxt_leave(w, blob, y, p->kid[k], n);
    }
}
/* what was let out at step k: its last move along the way (line: a ribbon's point); 0: it stays */
static const f32* dxt_by(DxtWay* y, s32 k, u32 line)
{
    if (k == DXT_STAYS) return 0;
    if (line && k < y->first) k = y->first;                /* (it hung on the shot before that one flew) */
    return k < y->first || k >= y->n || k <= y->n - DXT_STEPS ? 0 : dxt_mark(y, k)->by[line];
}
static void dxt_add(f32 m[3][4], const f32* by) { u32 k; if (by) for (k = 0; k < 3; k++) m[k][3] += by[k]; }
/* by, for what is now so high above the floor (low: room for it). What has come down to the floor lies there, and our flatter way presses nothing into it */
static const f32* dxt_down(const f32* by, f32 high, f32* low)
{
    if (!by || by[1] >= 0.0f || high + by[1] >= 0.0f) return by;
    low[0] = by[0]; low[1] = high > 0.0f ? -high : 0.0f; low[2] = by[2];
    return low;
}
/* held: the step at which the piece was let out that this emitter hangs on; -1: it goes with the shot */
static void dxt_inst(DxWork* w, u8* blob, DxtWay* y, s16 ii, s32 held)
{
    DxInst* e = &w->inst[ii];
    u8* r = dx_rec(blob, e->rec);
    u32 kind, a, b, k;
    u8* rib = dxf_ribbon(blob, e->rec, &kind);
    const u32 line = rib && kind != 1 && U32(rib, 4) != 1; /* (points that stay in the world) */
    s16 pi, o;
    dxt_add(e->pm, dxt_by(y, held >= 0 ? held : y->n - 1, 0));
    for (pi = e->first_p; pi >= 0; pi = w->pool[pi].next) {
        DxP* p = &w->pool[pi];
        const s32 at = held >= 0 ? held : U8(r, R_FOLLOW) == 1 && p->has_bm ? (p->mark >= 0 ? p->mark : 0x7FFFFFFF) : -1;
        const f32* by = at >= 0 ? dxt_by(y, at, 0) : 0;
        f32 low[3];
        if (by && p->has_bm) {
            const f32 high = p->bm[1][0] * p->pos[0] + p->bm[1][1] * p->pos[1] + p->bm[1][2] * p->pos[2] + p->bm[1][3] - y->floor;
            by = dxt_down(by, high, low);
            dxt_add(p->bm, by);
        }
        if (p->strip && line) {
            const DxrStrip* l = &w->strip[p->strip - 1];
            for (a = 0; a < 8; a++) if (l->blk[a] >= 0) for (b = 0; b < DXR_PER; b++) {
                DxrPoint* q = &w->point[l->blk[a] * DXR_PER + b];
                f32 lie[3];
                const f32* go = dxt_down(at >= 0 ? by : dxt_by(y, q->mark, 1), q->p[1] - y->floor, lie);
                if (go) for (k = 0; k < 3; k++) q->p[k] += go[k];
            }
        }
        for (k = 0; k < p->nkid; k++) if (p->kid[k] >= 0) dxt_inst(w, blob, y, p->kid[k], at);
    }
    for (o = e->orphans; o >= 0; o = w->inst[o].next) {
        const s32 at = held >= 0 ? held : w->inst[o].mark >= 0 ? w->inst[o].mark : 0x7FFFFFFF;
        dxt_add(w->inst[o].om, dxt_by(y, at, 0));
        dxt_inst(w, blob, y, o, at);
    }
}
/* After a set has been placed (m; s->m: a step ago) and before its emitters are stepped: what it has left behind comes along. From here on what it lets out counts
 * as let out at this step (dxt_now; -1: it has not flown yet). */
static void dxt_step(DxWork* w, u32 ri, u32 i, u8* st, u8* blob, DxSet* s, s32 f, f32 m[3][4])
{
    DxtWay* y = s->way > 0 ? &w->way[s->way - 1] : 0;
    DxtMark *o, *was;
    const f32 unit = s->unit;
    f32 more = dx_len(s->more), d[3], q[3], a[3], b[3], ax[3][3], h, ours, its, low, far, near = 0.0f;
    u32 k, line, fills = 0;
    s32 j;
    s16 t;
    for (k = 0; k < 3; k++) { d[k] = m[k][3] - s->m[k][3]; q[k] = d[k] - s->more[k]; }
    ours = dx_len(d); its = dx_len(q);
    if (more > 0.0f && s->stays) {                         /* (nothing comes along; it lets out more instead) */
        if (its > 1e-6f && ours > its) dxt_fill = ours / its < 8.0f ? ours / its : 8.0f;
        if (s->jet < dxt_fill) s->jet = dxt_fill;
        fills = 1; more = 0.0f; its = ours;
        dxt_now = DXT_STAYS;
    }
    if (!y) {
        if (!(more > 0.0f) || s->hung || !(unit > 1e-9f) || !(y = dxt_new(w, ri, i, s))) return;
        y->n = DXT_LEAD; y->first = 0; y->flew = -1; y->flown = 0.0f;
        for (j = 0; j <= DXT_LEAD; j++) {                  /* (where it stood before it flew) */
            o = dxt_mark(y, j);
            for (k = 0; k < 3; k++) { o->p[k] = s->m[k][3]; o->at[0][k] = o->at[1][k] = o->p[k]; }
            o->s = o->e = 0.0f; o->goes[0] = 0.0f; o->goes[1] = 1.0f; o->seg[0] = o->seg[1] = j;
        }
    }
    was = dxt_mark(y, y->n);
    if (its > ours) its = ours;
    y->n++;
    o = dxt_mark(y, y->n);
    if (its > (more > 0.0f ? 200.0f : 60.0f) * unit || s->hung) { y->first = y->n; y->flown = 0.0f; its = ours; }     /* (put somewhere else, not flown there: a new way begins) */
    dx_who(st, 0, a, ax, &h);
    dx_who(st, 1, b, ax, &h);
    for (far = 0.0f, k = 0; k < 3; k += 2) { near += (m[k][3] - a[k]) * (b[k] - a[k]); far += (b[k] - a[k]) * (b[k] - a[k]); }
    y->floor = a[1] + (b[1] - a[1]) * (far > 1.0f ? dx_clamp01(near / far) : 0.0f);
    low = dx_clamp01(((m[1][3] - y->floor) / unit - 12.0f) / 12.0f);
    o->s = was->s + ours; o->e = was->e + (ours - its);
    o->goes[0] = more > 0.0f ? low : 0.0f; o->goes[1] = low;
    for (k = 0; k < 3; k++) o->p[k] = o->at[0][k] = o->at[1][k] = m[k][3];
    o->seg[0] = o->seg[1] = y->n;
    dxt_now = fills ? DXT_STAYS : y->n;
    if (more > 0.0f) {
        if (y->n - 1 - y->flew > 2) {                      /* (it flies off) */
            y->flown = 0.0f;
            dxt_near = s->leaves > f ? s->leaves - f : 1;  /* (a quick shot is past its mouth with the first step: what it let out before still belongs there) */
            dxt_ends = s->lands - f;
            for (j = 0; j < DXT_LEAD && y->n - 1 - j >= y->first && y->n - 1 - j > y->flew; j++)
                dxt_mark(y, y->n - 1 - j)->goes[0] = low * dx_clamp01((f32)(DXT_LEAD - j) / 10.0f);
            for (t = s->tops; t >= 0; t = w->inst[t].next) dxt_leave(w, blob, y, t, y->n - 1);
        }
        y->flown += its; y->flew = y->n;
        dxt_near = y->flown < DXT_MOUTH * unit ? s->leaves - f : 0;
        dxt_ends = s->lands - f;
    }
    if (!(ours - its > 0.0f) || y->first == y->n) return;
    for (j = y->n - 1; j >= y->first && j > y->n - DXT_STEPS; j--) for (line = 0; line < 2; line++) {
        DxtMark* c = dxt_mark(y, j);
        const f32 s1 = c->s + c->goes[line] * (o->e - c->e);
        const DxtMark *g, *n;
        f32 u;
        while (c->seg[line] + 1 < y->n && dxt_mark(y, c->seg[line] + 1)->s < s1) c->seg[line]++;
        g = dxt_mark(y, c->seg[line]); n = dxt_mark(y, c->seg[line] + 1);
        u = n->s - g->s > 1e-9f ? dx_clamp01((s1 - g->s) / (n->s - g->s)) : 0.0f;
        for (k = 0; k < 3; k++) {
            const f32 now = g->p[k] + (n->p[k] - g->p[k]) * u;
            c->by[line][k] = now - c->at[line][k];
            c->at[line][k] = now;
        }
    }
    for (t = s->tops; t >= 0; t = w->inst[t].next) dxt_inst(w, blob, y, t, -1);
}
