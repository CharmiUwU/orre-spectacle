/* The room a battle Pokemon takes while it waits, for the views that show it (included by modelpose.inc; battleshot.inc asks).
 *
 * The later games' models never stand still: Moltres rises and sinks with every beat of its wings, and a wing that goes up reaches half as far again. The
 * views were fitted to the pose of each frame, and XD lets the aim of a view follow a joint of the body: so the whole picture went up and down, and out and
 * in, with the wings. Now a view is fitted to all the room that its Pokemon takes in its idle motion, from the first beat to the last, and its aim is where
 * that joint is in the middle of it. The camera only makes the way it is given, round the Pokemon or towards it, and the wings beat inside the picture.
 *
 * The room is known before its first picture: the outermost points of its trunk, its head and its limbs in POSE_DIRS directions, in STILL_POSES poses of the
 * whole of that motion, which it is put into for a moment as a view first asks for it (still_ahead), in its own frame and per unit of its joint's scale. Where
 * that cannot be done (it is not standing then), it is measured over the drawings that the map in modelpose.inc is made of. In any other motion (an attack, a
 * hit) it is that room and the pose of the moment together: a view opens for what reaches farther, and stays open until it stands again. COLO_BATTLE_STILL=0:
 * as before. */
enum { STILL_POSES = 40, STILL_LEAST = 12 };       /* (LEAST: of its drawings, one every tenth of a second; from then on its room counts as known) */
/* (a wing or a tail counts as far as it reaches on the average, and with this part of what it reaches farther at its farthest: a view that holds all of a beat shows a
 * small bird in a large picture, and the tip of a wing may leave it for a moment) */
#define STILL_WINGS 0.5f
static int still_on(void) { static int on = -1; if (on < 0) { const char* e = getenv("COLO_BATTLE_STILL"); on = !e || atoi(e); } return on; }
/* one drawing more */
static void still_add(Pose* b, const Hull* h, gptr model, f32 k)
{
    const f32 ry = rdf32(model + 0x28), c = cosf(ry), s = sinf(ry), feet[3] = { rdf32(model + 0x18), rdf32(model + 0x1C), rdf32(model + 0x20) };
    f32 lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
    if (!b->stills) { memset(b->sum, 0, sizeof b->sum); memset(b->had, 0, sizeof b->had); for (int p = 0; p < STILL_PARTS; p++) for (int i = 0; i < POSE_DIRS; i++) b->wide[p][i] = -1e9f; }
    f32 far[STILL_PARTS][POSE_DIRS], out[STILL_PARTS][POSE_DIRS][3];
    for (int p = 0; p < STILL_PARTS; p++) for (int i = 0; i < POSE_DIRS; i++) far[p][i] = -1e9f;
    for (u32 q = 0; q < h->n; q++) {
        const f32 x = (h->world[q][0] - feet[0]) / k, y = (h->world[q][1] - feet[1]) / k, z = (h->world[q][2] - feet[2]) / k;
        const f32 own[3] = { c * x - s * z, y, s * x + c * z };
        const int part = !h->limb[q] ? 0 : h->head[h->from[q]] ? 1 : 2;
        for (int j = 0; j < 3 && part < 2; j++) { lo[j] = fminf(lo[j], own[j]); hi[j] = fmaxf(hi[j], own[j]); }
        for (int i = 0; i < POSE_DIRS; i++) {
            const f32 d = own[0] * pose_dir[i][0] + own[1] * pose_dir[i][1] + own[2] * pose_dir[i][2];
            if (d > far[part][i]) { far[part][i] = d; memcpy(out[part][i], own, sizeof own); }
        }
    }
    for (int p = 0; p < STILL_PARTS; p++) for (int i = 0; far[p][0] > -1e8f && i < POSE_DIRS; i++) {
        if (!i) b->had[p] += 1.0f;
        for (int j = 0; j < 3; j++) b->sum[p][i][j] += out[p][i][j];
        if (far[p][i] > b->wide[p][i]) { b->wide[p][i] = far[p][i]; memcpy(b->still[p][i], out[p][i], sizeof out[p][i]); }
    }
    b->stills++;
    for (int j = 0; j < 3 && hi[0] > lo[0]; j++) b->rest[j] += (0.5f * (lo[j] + hi[j]) - b->rest[j]) / (f32)b->stills;
}
/* the idle motion of one that stands, all of it, before anybody has seen it. It is as it was afterwards */
static void still_ahead(gptr model, Pose* b, u32 pkx)
{
    extern void GSmodelSetAnimFrame(gptr model, f32 frame);
    extern f32 GSmodelGetAnimFrame(gptr model);
    static int busy;
    const gptr seq = pose_sequence(model);
    const f32 frames = rdf32(model + 0x88);
    struct timespec from, to;
    if (busy || !seq || rd8(seq + 0x52) || (rd32(model) & 0x84u) != 4u || rd32(model + 0x78) != rd32(rd32(seq + 0x9C) + 0x90) || !(frames >= 2.0f && frames < 4000.0f)) return;
    const f32 at = GSmodelGetAnimFrame(model);
    const int n = frames < 2.0f * STILL_POSES ? (int)(0.5f * frames) : STILL_POSES;
    busy = 1;
    b->tried++;
    clock_gettime(CLOCK_MONOTONIC, &from);
    b->stills = 0; memset(b->rest, 0, sizeof b->rest);
    for (int i = 0; i < n; i++) {
        GSmodelSetAnimFrame(model, frames * ((f32)i + 0.5f) / (f32)n);
        const Hull* h = hull_now(model);
        if (h && h->n >= 8 && h->size > 0.0f) still_add(b, h, model, h->size);
    }
    GSmodelSetAnimFrame(model, at);
    (void)hull_now(model);
    b->ahead = b->stills >= (u32)(n + 1) / 2;
    if (!b->ahead) b->stills = 0;
    clock_gettime(CLOCK_MONOTONIC, &to);
    if (shot_logs()) colo_log("battle still: pkx %u, %u of %d poses of its %.0f frames, size %.3f, %.2f ms\n", pkx & 0xFFFFFF, b->stills, n, (double)frames, (double)jscale(rd32(model + 0x0C)),
                              1e3 * (double)(to.tv_sec - from.tv_sec) + 1e-6 * (double)(to.tv_nsec - from.tv_nsec));
    busy = 0;
}
static const Pose* still_of(gptr model)
{
    for (int i = 0; model && i < MAX_MODELS; i++) if (models[i].model == model) {
        Pose* b = pose_of(models[i].pkx, 1);
        if (b && !b->ahead && b->tried < 4 && b->stills < STILL_LEAST) still_ahead(model, b, models[i].pkx);
        return b && b->stills >= STILL_LEAST && colo_dynamax_giant_weight(model) <= 0.0f ? b : NULL;
    }
    return NULL;
}
static struct { gptr model; u32 part, tick; f32 at[3]; } aim;      /* what the view of the moment aims at (colo_battle_aim) */
/* its joint's scale when it is neither growing out of its ball nor shrinking into it (the sequence keeps it for that: ModelSequence::ResetScale), 0: not known */
static f32 still_size(gptr model)
{
    extern f32 colo_model_size(void* model);
    const gptr seq = pose_sequence(model);
    return seq && colo_dynamax_giant_weight(model) <= 0.0f ? rdf32(seq + 0x24) * colo_model_size(G(model)) * colo_scale_factor(model) : 0.0f;
}
static int still_stands(gptr model) { const gptr seq = pose_sequence(model); return seq && !rd8(seq + 0x52); }
/* What a view has to hold of the one with this hull, the slot'th of those it shows: its room, and what reaches out of it in another motion than that of
 * waiting. full: the size it had as the view began; one that shrinks back into its ball keeps its room. falls: it faints, and is only what it is. live: set
 * if any of it is the pose of the moment */
static Hull* shot_still(Hull* h, int slot, f32 full, int falls, int* live)
{
    static struct { Hull h; f32 (*at)[3]; u8* limb; u16* from; u32 room; } all[5];      /* (slot: 0 to 3 a view's, 3 one_look's, 4 a script's) */
    const Pose* b = still_on() ? still_of(h->model) : NULL;
    const int stands = still_stands(h->model);
    if (!still_on()) return h;
    if (!b || !stands) *live = 1;
    if (!b || (falls && !stands)) return h;
    const u32 most = POSE_DIRS * STILL_PARTS + h->n;
    if (all[slot].room < most) {
        free(all[slot].at); free(all[slot].limb); free(all[slot].from);
        all[slot].at = malloc(most * sizeof *all[slot].at); all[slot].limb = malloc(most); all[slot].from = malloc(most * sizeof *all[slot].from);
        all[slot].room = all[slot].at && all[slot].limb && all[slot].from ? most : 0;
        if (!all[slot].room) return h;
    }
    Hull* to = &all[slot].h;
    const f32 ry = rdf32(h->model + 0x28), c = cosf(ry), s = sinf(ry), grown = fmaxf(full, still_size(h->model)), k = grown > 1.01f * h->size && grown < 5000.0f * h->size ? grown : h->size;
    *to = *h;
    to->world = all[slot].at; to->limb = all[slot].limb; to->from = all[slot].from; to->n = 0;
    for (int p = 0; p < STILL_PARTS; p++) for (int i = 0; i < POSE_DIRS; i++) {
        const f32* o = b->still[p][i];
        if (b->wide[p][i] < -1e8f) continue;
        f32 e[3] = { o[0], o[1], o[2] };
        for (int j = 0; p == 2 && j < 3; j++) e[j] = STILL_WINGS * o[j] + (1.0f - STILL_WINGS) * b->sum[p][i][j] / b->had[p];
        const f32 at[3] = { c * e[0] + s * e[2], e[1], c * e[2] - s * e[0] };
        for (int j = 0; j < 3; j++) to->world[to->n][j] = rdf32(h->model + 0x18 + 4 * (u32)j) + k * at[j];
        to->limb[to->n] = p > 0;
        to->from[to->n++] = p == 1;
    }
    to->head[0] = 0; to->head[1] = 1;
    for (u32 i = 0; !stands && i < h->n; i++) {
        memcpy(to->world[to->n], h->world[i], sizeof to->world[0]);
        to->limb[to->n] = h->limb[i];
        to->from[to->n++] = h->limb[i] && h->head[h->from[i]];
    }
    return to;
}
/* How far the middle of its head and trunk is from where its idle motion has it on the average (by), as it is drawn now, and how large the two are (big), in the
 * world. k: the joint's scale it is taken for. 1: it stands, and that is known */
static int still_off(gptr model, const Hull* h, f32 k, f32* by, f32* big)
{
    const f32 ry = rdf32(model + 0x28), c = cosf(ry), s = sinf(ry), full = k / h->size;
    f32 lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
    for (u32 i = 0; i < h->n; i++) {
        if (h->limb[i] && !h->head[h->from[i]]) continue;
        for (int j = 0; j < 3; j++) { const f32 q = full * (h->world[i][j] - rdf32(model + 0x18 + 4 * (u32)j)); lo[j] = fminf(lo[j], q); hi[j] = fmaxf(hi[j], q); }
    }
    for (int j = 0; j < 3; j++) { by[j] = 0.0f; big[j] = hi[j] > lo[j] ? hi[j] - lo[j] : 0.0f; }
    const Pose* b = still_of(model);
    if (!b || !still_stands(model) || !(hi[0] > lo[0])) return 0;
    /* (the box is taken in the world's axes: its middle hardly differs from that in its own) */
    const f32 rest[3] = { k * (c * b->rest[0] + s * b->rest[2]), k * b->rest[1], k * (c * b->rest[2] - s * b->rest[0]) };
    for (int j = 0; j < 3; j++) by[j] = fminf(0.5f * big[j], fmaxf(-0.5f * big[j], 0.5f * (lo[j] + hi[j]) - rest[j]));
    return 1;
}
/* one that stands takes all its room in a script's picture too (colo_model_back, colo_model_edges) */
static Hull* still_idle(Hull* h)
{
    int live = 0;
    return h && still_on() && still_stands(h->model) ? shot_still(h, 4, 0.0f, 0, &live) : h;
}
/* The aim of a view that follows a joint of its Pokemon (ofs: where that is from its feet; cut: the view begins): the middle of that joint's idle motion.
 * In any other motion the aim stays there as long as the joint keeps near it, a third of the size of head and trunk, and goes along with it as far as it must.
 * 1: ofs is another */
int colo_battle_aim(gptr model, u32 part, gptr ofs, int cut)
{
    const Hull* h = still_on() && model ? hull_now(model) : NULL;
    f32 now[3], by[3], big[3];
    if (!h || !(h->size > 0.0f)) return 0;
    /* (one that grows as it comes out of its ball, or shrinks back into it: as if it had its size) */
    const f32 size = still_size(model), full = size > 1.01f * h->size && size < 5000.0f * h->size ? size / h->size : 1.0f;
    const int known = still_off(model, h, h->size * full, by, big);
    for (int j = 0; j < 3; j++) now[j] = full * rdf32(ofs + 4 * (u32)j) - by[j];
    const u32 tick = colo_retrace_count();
    for (int j = 0; j < 3; j++) if (!(fabsf(now[j]) < 1e6f)) return 0;
    if (cut || aim.model != model || aim.part != part || tick - aim.tick > 30u) memcpy(aim.at, now, sizeof aim.at);
    else for (int j = 0; j < 3; j++) {
        const f32 free = (bshot.faints ? 0.03f : 0.33f) * fmaxf(1.0f, big[j]), off = now[j] - aim.at[j];
        if (fabsf(off) > free) aim.at[j] += off - copysignf(free, off);
        if (known) aim.at[j] += 0.02f * (now[j] - aim.at[j]);
    }
    aim.model = model; aim.part = part; aim.tick = tick;
    for (int j = 0; j < 3; j++) wrf32(ofs + 4 * (u32)j, aim.at[j]);
    return 1;
}
