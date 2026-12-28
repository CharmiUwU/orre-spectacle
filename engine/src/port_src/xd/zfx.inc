/* Ultra Sun Z-Power. Native GX effects in the battle camera's particle pass.
 * The host stages exactly one self-contained MGFX clip at a time. Its artist
 * units, clock, actor anchors and camera come from host/xd_zfx.inc. This uses
 * the shared 3DS effect primitives, without Mega's form swap or mark logic. */
static u8* zfx_mgfx;
static u8* zfx_stage;
static void* zfx_actors[3];
static u32 zfx_peak;
/* a battle of two against two (host/move_doubles_usum.inc): the further targets, and the others in sight */
static u32 zfx_more, zfx_seen, zfx_aimed, zfx_whole;
static void* zfx_rest[3];

static void zfx_clear(void)
{
    MfxPWork* w = mfx_pwork();
    u32 k;
    if (!w) return;
    for (k = 0; k < MFX_POOL; k++) if (w->pool[k].run == MFX_RUNS) w->pool[k].alive = 0;
    for (k = 0; k < MFX_PRUNS; k++) {
        w->prun[MFX_RUNS][k].on = 0;
        w->prun[MFX_RUNS][k].steps = 0;
    }
    w->traced = 0;
}

/* The stage lives in guest-addressable memory, not in a host stack frame.
 * +00 file, +04 camera, +08 frame, +0c XD units/cm, +10 forward vector,
 * +1c actor anchors, +70 eye, +7c aim, +88 fov, +8c use camera, +90 actors,
 * +9c renderer passes, +a0 peak particle count, +a4 peak model bytes,
 * +a8 static bind points (user feet, target feet, then both centers),
 * +d8 how much wider the lens is than the script's, +f8 how tall the data takes the user and the target to be (cm;
 * 0: a pack from before that, whose things stand at the middle of a body whatever they were put at).
 * +100 further targets, +104 others in sight, +108 which of those are targets (bits), +10c all models stand at every target,
 * +110 how far each further target is from the first one (its feet, its middle), +158 the others' models,
 * +164 the floor hides who is below it, though the script has its stage off, +168 a Pokemon is being drawn in the script's colour,
 * +16c the flames of the Z-Power on the user's skin, +170 how many, +174 their pictures, +178 their blue (host/xd_zglow.inc). */
void colo_zfx_stage(u8* stage)
{
    MfxRun* r = &zfx_run;
    u32 i, j;
    if (!stage) {
        if (r->on) zfx_clear();
        r->on = 0;
        zfx_mgfx = 0;
        zfx_stage = 0;
        if (mfx_held) mfx_camera(0, r->feet, r->feet, 0.0f);
        return;
    }
    zfx_stage = stage;
    for (i = 0; i < 7; i++) {
        for (j = 0; j < 3; j++) zfx_nodes[i][j] = MF32(stage, 0x1c + 12 * i + 4 * j);
    }
    for (i = 0; i < 4; i++) {
        for (j = 0; j < 3; j++) zfx_nodes[i + 7][j] = MF32(stage, 0xa8 + 12 * i + 4 * j);
    }
    for (j = 0; j < 3; j++) {
        r->feet[j] = zfx_nodes[0][j];
        r->middle[j] = zfx_nodes[1][j];
        r->ahead[j] = MF32(stage, 0x10 + 4 * j);
        zfx_actors[j] = (void*)MU32(stage, 0x90 + 4 * j);
        zfx_rest[j] = (void*)MU32(stage, 0x158 + 4 * j);
    }
    r->tall = MF32(stage, 0xf8) > 0.0f;
    for (i = 0; i < 2; i++)   /* (the middle of a body is half its height up) */
        mfx_taller[i] = r->tall ? 2.0f * (zfx_nodes[9 + i][1] - zfx_nodes[7 + i][1]) / MF32(stage, 0x0c) - MF32(stage, 0xf8 + 4 * i) : 0.0f;
    zfx_more = MU32(stage, 0x100); zfx_seen = MU32(stage, 0x104); zfx_aimed = MU32(stage, 0x108); zfx_whole = MU32(stage, 0x10c);
    if (MU32(stage, 0x8c)) {
        if (mfx_held) cameraMoveStop();
        mfx_camera(1, (f32*)(stage + 0x70), (f32*)(stage + 0x7c), MF32(stage, 0x88));
    }
    if (!MU32(stage, 0)) return;   /* dance pose and camera with no particles */
    if (!r->on) {
        zfx_clear();
        zfx_mgfx = (u8*)MU32(stage, 0);
        r->tl = mfx_timeline(zfx_mgfx, 0);
        if (!r->tl) return;
        r->on = 1;
        r->set = 0xFF;
        zfx_peak = 0;
    }
    r->camera = (void*)MU32(stage, 4);
    r->model = zfx_actors[0];
    r->frame = (s32)MU32(stage, 8);
    r->scale = MF32(stage, 0x0c) * (MFX_BALL / MFX_CM);
    {
        MfxPWork* w = mfx_pwork();
        u32 k;
        for (; w && w->traced <= r->frame && w->traced < MFX_TRACE; w->traced++)
            for (k = 0; k < 4; k++)
                for (j = 0; j < 3; j++) w->trace[w->traced][k][j] = zfx_nodes[k][j];
    }
    mfx_particles_update(zfx_mgfx, r, MFX_RUNS);
    {
        MfxPWork* w = mfx_pwork();
        u32 n = 0;
        if (w) for (i = 0; i < MFX_POOL; i++)
            if (w->pool[i].alive && w->pool[i].run == MFX_RUNS) n++;
        if (n > zfx_peak) MU32(stage, 0xa0) = zfx_peak = n;
    }
}

/* The order things are drawn in, as the scripts give it: a model by its kind (0x45), a set of particles by its mode
 * (0x32, mfx_ppass). This is the order of Ultra Sun's own drawing passes (its battle module's list of 31 at 0x4f2b4, and what
 * it puts into each): the arena, the stage's models (8), the plate with the script's backdrop colour (0x7b), the ground and
 * mountains (13), what is behind the Pokemon (3 and 12, then mode 2: auras, shadows, the glow under a dash), the Pokemon with
 * the models among them (0, 1), the flames of the Z-Power (0x17), the models before them (4), and only then the particles
 * (mode 0, then mode 4): a glow lies over the ball it burns on. Last what stands before the camera (2, mode 1), which has a
 * camera of its own there, 30 degrees high. A model of kind 10 (two, both in 728) is never seen itself: it says where the
 * picture behind it is bent, which is not done here. */
enum { ZFX_STAGE, ZFX_GROUND, ZFX_BEHIND, ZFX_AMONG, ZFX_BEFORE, ZFX_SCREEN, ZFX_NEVER };
static u32 zfx_order(u8* inst)
{
    const u32 kind = MU8(inst, 10);
    return kind == 13 ? ZFX_GROUND : kind == 10 ? ZFX_NEVER : kind == 3 || kind == 12 ? ZFX_BEHIND : kind >= 8 ? ZFX_STAGE :
           kind == 4 ? ZFX_BEFORE : kind == 2 ? ZFX_SCREEN : ZFX_AMONG;
}
/* the models of one of these, layer by layer; with no view: whether there are any now */
static u32 zfx_models(MfxRun* r, u8* file, f32 (*view)[4], u32 order)
{
    u32 i, layer, any = 0, count = MU16(r->tl, 0);
    for (layer = 0; layer < MFX_LAYERS; layer++) {
        for (i = 0; i < count; i++) {
            u8* inst = file + MU32(r->tl, 4) + 32 * i;
            if (r->frame < (s32)MU16(inst, 2) || r->frame > (s32)MU16(inst, 4) || MU16(inst, 0) >= MU32(file, 8)) continue;
            if (zfx_order(inst) != order || (mfx_each && MU8(inst, 8) != 8 && !zfx_whole)) continue;
            if (!view) return 1;
            if (!mfx_drawing) mfx_begin(view);
            mfx_instance(r, file, inst, view, layer);
            any = 1;
        }
    }
    return any;
}

/* Two against two: what the script plays at every target (its sets on the target's nodes, its models there), once more at each
 * further one. They run once; what stands beside the first one is the same picture, seen as far to the side. (`order`
 * ZFX_NEVER: no models, `pass` 4: no particles) */
static u32 zfx_further;   /* which target is drawn: 0 the first one, else a further one and one more */
static void zfx_again(MfxRun* r, u8* file, f32 view[3][4], u32 order, u32 pass)
{
    f32 v[3][4];
    u32 i, j, k;
    for (k = 0; k < zfx_more && k < 3; k++) {
        zfx_further = k + 1;
        for (mfx_each = 1; mfx_each <= 2; mfx_each++) {
            u8* d = zfx_stage + 0x110 + 24 * k + 12 * (mfx_each - 1);
            for (i = 0; i < 3; i++) {
                for (j = 0; j < 4; j++) v[i][j] = view[i][j];
                v[i][3] += view[i][0] * MF32(d, 0) + view[i][1] * MF32(d, 4) + view[i][2] * MF32(d, 8);
            }
            if (mfx_each == 1 && order != ZFX_NEVER) zfx_models(r, file, v, order);
            if (pass > 3) continue;
            if (!mfx_drawing) mfx_begin(v);
            mfx_particles_draw(file, r, MFX_RUNS, v, pass);
        }
    }
    mfx_each = 0;
    zfx_further = 0;
}
/* The body that a set of an ordinary move stands before, a hand and more ahead of its middle on its own front side and nearer to
 * the lens than that middle: how near its skin comes to the lens, less a finger. 0: it stands before none. */
extern f32 colo_zfx_nearest(u32 model, f32 x, f32 y, f32 z, f32 w);   /* host/xd_zfx.inc: by a row of the view; 0 no measure */
static f32 zfx_before(const f32 at[3], f32 view[3][4])
{
    const MfxRun* const r = &zfx_run;
    const f32 cm = MF32(zfx_stage, 0x0c);
    u32 w, i, j;
    for (w = zfx_further ? 1 : 0; w < 2; w++) {
        const f32* const mid = zfx_nodes[2 * w + 1];
        const f32 d[3] = { at[0] - mid[0], at[1] - mid[1], at[2] - mid[2] }, half = mid[1] - zfx_nodes[2 * w][1];
        const f32 ahead = (d[0] * r->ahead[0] + d[2] * r->ahead[2]) * (w ? -1.0f : 1.0f), side = d[0] * r->ahead[2] - d[2] * r->ahead[0];
        f32 back = view[2][3], near;
        void* model = zfx_actors[w];
        if (ahead < 10.0f * cm || ahead > 3.0f * half || mfx_abs(side) > half || mfx_abs(d[1]) > 1.2f * half) continue;
        if (view[2][0] * d[0] + view[2][1] * d[1] + view[2][2] * d[2] < 5.0f * cm) continue;   /* (the view's z goes to the lens) */
        if (zfx_further) {   /* (the picture beside the first target, moved to this one: its own body, by the view as it is) */
            u8* const by = zfx_stage + 0x110 + 24 * (zfx_further - 1);
            for (i = j = 0, model = 0; i < zfx_seen && i < 3; i++) if ((zfx_aimed >> i & 1) && ++j == zfx_further) model = zfx_rest[i];
            back -= view[2][0] * MF32(by, 0) + view[2][1] * MF32(by, 4) + view[2][2] * MF32(by, 8);
        }
        near = model ? colo_zfx_nearest((u32)model, view[2][0], view[2][1], view[2][2], back) - cm : 0.0f;
        if (near > 2.0f * mfx_near) return near;
    }
    return 0.0f;
}

#define ZFX_EV_FADE 18   /* the whole picture goes to a colour (0x7e) and back from it (0x7d) */
/* the colour a script fills one Pokemon with, and how much of it (0x16; b its Pokemon: 0 the user, 1 the target), or the whole
 * picture (ZFX_EV_FADE) */
static void zfx_fill(u8* file, u8* tl, u32 kind, u32 who, s32 frame, f32 v[4])
{
    u32 i, k, ne = MU16(tl, 2);
    for (k = 0; k < 4; k++) v[k] = 0.0f;
    for (i = 0; i < ne; i++) {
        u8* ev = mfx_event(file, tl, i);
        if (MU8(ev, 4) != kind || MU8(ev, 5) != who || (s32)MU16(ev, 0) > frame) continue;
        /* (from nothing it comes in its own colour, not by way of black) */
        if (v[3] <= 0.004f) for (k = 0; k < 3; k++) v[k] = MF32(ev, MFX_EV_V + 4 * k);
        mfx_toward(v, ev, MFX_EV_V, 4, frame);
    }
}
extern void GXSetFog(u32 type, f32 startz, f32 endz, f32 nearz, f32 farz, MfxColor color);
/* a Pokemon drawn again, filled: a fog of one strength at any distance is that same mix, for its pixels alone */
static void zfx_actor(void* model, const f32 fill[4])
{
    const f32 far = 1.0e7f;
    const u32 on = fill && fill[3] > 0.004f;
    MfxColor c;
    if (on) {
        u32 i;
        for (i = 0; i < 3; i++) { f32 x = fill[i] < 0.0f ? 0.0f : fill[i] > 1.0f ? 1.0f : fill[i]; ((u8*)&c)[i] = (u8)(x * 255.0f + 0.5f); }
        c.a = 255;
        GXSetFog(2, -fill[3] * far, (1.0f - fill[3]) * far, 0.1f, far, c);
    }
    MU32(zfx_stage, 0x168) = on;
    mfx_model_redraw(model);
    MU32(zfx_stage, 0x168) = 0;
    if (on) { c.r = c.g = c.b = c.a = 0; GXSetFog(0, 0.0f, 0.0f, 0.0f, 0.0f, c); }
}

/* The flames of the Z-Power on the user's skin (command 0x17; host/xd_zglow.inc has where they are now): each one of 16
 * pictures, upright, turned to the camera about the vertical, its colour added. */
static void zfx_flames(f32 view[3][4])
{
    const u32 n = MU32(zfx_stage, 0x170);
    const f32 white[4] = { 1.0f, 1.0f, MF32(zfx_stage, 0x178), 1.0f };
    MfxTexObj obj;
    f32 eye[3];
    u32 i, k;
    if (!n || n > 80 || !MU32(zfx_stage, 0x16c) || !MU32(zfx_stage, 0x174)) return;
    if (!mfx_drawing) mfx_begin(view);
    mfx_flat(white, 1, 0, 1);
    GXSetNumTexGens(1);
    GXSetTexCoordGen2(0, 1, 4, 60, 0, 125);
    GXSetTevOrder(0, 0, 0, 0xFF);
    GXSetTevColorIn(0, 15, 14, 8, 15);      /* its yellow by the picture's grey */
    GXSetBlendMode(1, 1, 1, 0);
    GXInitTexObj(&obj, (void*)MU32(zfx_stage, 0x174), 1024, 64, 1, 0, 0, 0);
    GXInitTexObjLOD(&obj, 1, 1, 0.0f, 0.0f, 0.0f, 0, 0, 0);
    GXLoadTexObj(&obj, 0);
    GXLoadPosMtxImm(view, 0);
    for (k = 0; k < 3; k++) eye[k] = -(view[0][k] * view[0][3] + view[1][k] * view[1][3] + view[2][k] * view[2][3]);
    GXBegin(0x80, 7, (u16)(4 * n));
    for (i = 0; i < n; i++) {
        u8* const p = (u8*)MU32(zfx_stage, 0x16c) + 32 * i;
        f32 side[2] = { eye[2] - MF32(p, 8), MF32(p, 0) - eye[0] };
        const f32 far = mfx_sqrt(side[0] * side[0] + side[1] * side[1]), u = (f32)MU32(p, 24) / 16.0f;
        if (far > 1.0e-4f) { side[0] /= far; side[1] /= far; } else { side[0] = 1.0f; side[1] = 0.0f; }
        for (k = 0; k < 4; k++) {
            const u32 right = k == 1 || k == 2, high = k >= 2;
            const f32 w = right ? MF32(p, 12) : -MF32(p, 12), s = u + (right != MU32(p, 28) ? 0.0625f : 0.0f), t = high ? 0.0f : 1.0f;
            GXPosition3f32(MF32(p, 0) + side[0] * w, MF32(p, 4) + (high ? MF32(p, 16) : -MF32(p, 20)), MF32(p, 8) + side[1] * w);
            GXColor4u8(255, 255, 255, 255); GXTexCoord2f32(s, t); GXTexCoord2f32(s, t); GXTexCoord2f32(s, t);
        }
    }
    GXEnd();
    mfx_pass_bytes += 144 * n;
}

/* The script's colour lies over its stage and leaves the stage's depth: who sinks is gone under the floor (464, 593, 621), a mound
 * stands on it (563). mfx_screen has taken the arena's depth away, with rocks and steps that Ultra Sun's stage has not, so the
 * floor the two stand on is put back into the depth alone: before their middle the user's, behind it the target's. */
static void zfx_ground(f32 view[3][4])
{
    const f32* a = zfx_nodes[7];
    const f32* b = zfx_nodes[8];
    const f32 none[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, wide = 4000.0f;
    f32 on[2] = { b[0] - a[0], b[2] - a[2] }, gap = on[0] * on[0] + on[1] * on[1], mid[2] = { 0.5f * (a[0] + b[0]), 0.5f * (a[2] + b[2]) };
    u32 s, k;
    if (gap > 1.0e-4f) { gap = mfx_sqrt(gap); on[0] /= gap; on[1] /= gap; } else { on[0] = 0.0f; on[1] = 1.0f; }
    mfx_flat(none, 3, 1, 0);
    GXLoadPosMtxImm(view, 0);
    GXBegin(0x80, 7, 8);
    for (s = 0; s < 2; s++) {
        for (k = 0; k < 4; k++) {
            const f32 u = k == 1 || k == 2 ? wide : 0.0f, v = k >= 2 ? wide : -wide, way = s ? u : -u;
            GXPosition3f32(mid[0] + on[0] * way - on[1] * v, (s ? b : a)[1] - 0.02f, mid[1] + on[1] * way + on[0] * v);
            GXColor4u8(255, 255, 255, 255); GXTexCoord2f32(0.0f, 0.0f); GXTexCoord2f32(0.0f, 0.0f); GXTexCoord2f32(0.0f, 0.0f);
        }
    }
    GXEnd();
    GXSetColorUpdate(1);
}

/* What is behind the Pokemon: nothing at all while the script has its stage off (0x7c), then the stage's own models, then
 * the backdrop's colour over them. It takes the depth with it, so no rock of the arena or the stage cuts what comes after;
 * only the floor is put back. Then the Pokemon again over all of it, each with the colour its script fills it with. */
static void zfx_backdrop(MfxRun* r, u8* file, void* cobj, f32 view[3][4])
{
    f32 back[4] = {0}, fill[2][4];
    const f32 none[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    u8* vis = mfx_latest(file, r->tl, MFX_EV_STAGE, r->frame);
    f32 far = HSD_CObjGetFar(cobj) * 0.95f;
    u32 i;
    const u32 off = vis && !MU8(vis, 5), sets = mfx_phas(file, r, MFX_RUNS, 0);
    const u32 behind = off || sets || zfx_models(r, file, 0, ZFX_STAGE) || zfx_models(r, file, 0, ZFX_GROUND) || zfx_models(r, file, 0, ZFX_BEHIND);
    mfx_track(file, r->tl, MFX_EV_BACKDROP, r->frame, back, 4);
    for (i = 0; i < 2; i++) zfx_fill(file, r->tl, MFX_EV_TINT, i, r->frame, fill[i]);
    if (back[3] <= 0.004f && fill[0][3] <= 0.004f && fill[1][3] <= 0.004f && !behind) return;
    if (back[3] > 0.004f || behind) {
        mfx_begin(view);
        if (off) mfx_screen(far, none, 7, 1, 1);
        zfx_models(r, file, view, ZFX_STAGE);
        if (back[3] > 0.004f) { if (!mfx_drawing) mfx_begin(view); mfx_screen(far, back, 7, 1, 1); if (!off || MU32(zfx_stage, 0x164)) zfx_ground(view); }
        zfx_models(r, file, view, ZFX_GROUND);
        zfx_models(r, file, view, ZFX_BEHIND);
        if (sets) mfx_particles_draw(file, r, MFX_RUNS, view, 0);
        zfx_again(r, file, view, ZFX_BEHIND, 0);
        mfx_done();
    }
    for (i = 0; i < 3; i++) {
        if (zfx_actors[i] && (!i || zfx_actors[i] != zfx_actors[0])) zfx_actor(zfx_actors[i], i < 2 ? fill[i] : 0);
    }
    for (i = 0; i < zfx_seen && i < 3; i++) if (zfx_rest[i]) zfx_actor(zfx_rest[i], zfx_aimed >> i & 1 ? fill[1] : 0);
}

/* Where the bodies cut the field for the pictures of one emitter (megafx_particles.inc, mfx_apart): a little before the middle of
 * each, so that what stands in a body's own middle is behind its cut. */
extern u32 colo_mfx_rounds(void);     /* host/gen6_mega.inc: 0 the 3DS's order alone (COLO_MOVES_FX_SETS_FAR=0) */
static void zfx_cuts(f32 view[3][4])
{
    u32 i, j, k, n = 0;
    if (colo_mfx_rounds())
        for (i = 0; i < 2 + (zfx_more < 3 ? zfx_more : 3) && n < MFX_CUTS; i++) {   /* the user, the target, the further targets */
            const f32* const foot = zfx_nodes[i ? 2 : 0];
            const f32* const mid = zfx_nodes[i ? 3 : 1];
            const f32 half = mid[1] - foot[1];
            f32 p[3], ahead;
            for (j = 0; j < 3; j++) p[j] = mid[j] + (i > 1 ? MF32(zfx_stage, 0x110 + 24 * (i - 2) + 12 + 4 * j) : 0.0f);
            ahead = -(view[2][0] * p[0] + view[2][1] * p[1] + view[2][2] * p[2] + view[2][3]) - 0.35f * (half > 0.0f ? half : 0.0f);
            if (ahead <= mfx_near) continue;
            for (k = n++; k > 0 && mfx_cut[k - 1] < ahead; k--) mfx_cut[k] = mfx_cut[k - 1];
            mfx_cut[k] = ahead;
        }
    mfx_cuts = n;
}
extern f32 HSD_CObjGetNear(void* cobj);
extern void HSD_CObjGetPerspective(void* cobj, f32* fov, f32* aspect);
extern void colo_dmxfx_storms(void* cobj, void* dispCam);   /* port_src/xd/dmxfx.c */
static void zfx_draw(void* cobj, void* camera)
{
    MfxRun* r = &zfx_run;
    f32 view[3][4];
    u8* file = zfx_mgfx;
    u32 i;
    if (!file || !cobj || !r->on || !r->tl || !zfx_stage) return;
    HSD_CObjGetViewingMtx(cobj, view);
    /* Redraw on EVERY pass for the held camera, even on a retrace with
     * multiple rendered frames (the same guard as a Max Move's). */
    if (r->camera != camera) {
        f32 diff = 0.0f;
        if (!MU32(zfx_stage, 0x8c)) return;
        for (i = 0; i < 3; i++) {
            f32 p = -(view[0][i]*view[0][3]+view[1][i]*view[1][3]+view[2][i]*view[2][3]);
            f32 d = p - MF32(zfx_stage, 0x70 + 4*i);
            diff += d*d;
        }
        if (diff > 0.04f) return;
    }
    MU32(zfx_stage, 0x9c)++;
    mfx_pass_bytes = 0;
    mfx_near = HSD_CObjGetNear(cobj);
    {
        const f32 half = cameraGetFov() * (0.5f * 3.14159265f / 180.0f);
        f32 s, c;
        mfx_sincos(half > 0.03f && half < 1.4f ? half : 0.2617994f, &s, &c);
        mfx_wide = s / c / 0.2679492f;
        HSD_CObjGetPerspective(cobj, &c, &s);
        mfx_side = s > 0.9f && s < 2.6f ? s * 0.6f : 0.768f;
    }
    zfx_backdrop(r, file, cobj, view);
    colo_dmxfx_storms(cobj, camera);        /* (the storm over a giant is behind all that follows) */
    zfx_models(r, file, view, ZFX_AMONG);
    zfx_again(r, file, view, ZFX_AMONG, 4);
    zfx_flames(view);
    zfx_models(r, file, view, ZFX_BEFORE);
    zfx_again(r, file, view, ZFX_BEFORE, 4);
    zfx_cuts(view);
    if (!mfx_drawing) mfx_begin(view);
    mfx_particles_draw(file, r, MFX_RUNS, view, 1);
    zfx_again(r, file, view, ZFX_NEVER, 1);
    if (!mfx_drawing) mfx_begin(view);
    mfx_particles_draw(file, r, MFX_RUNS, view, 2);
    zfx_again(r, file, view, ZFX_NEVER, 2);
    mfx_cuts = 0;
    zfx_models(r, file, view, ZFX_SCREEN);
    if (!mfx_drawing) mfx_begin(view);
    mfx_particles_draw(file, r, MFX_RUNS, view, 3);
    {   /* over everything, as Ultra Sun's own screen fade: every Z-Move goes back to the arena behind it */
        f32 veil[4];
        zfx_fill(file, r->tl, ZFX_EV_FADE, 0, r->frame, veil);
        if (veil[3] > 0.004f) { if (!mfx_drawing) mfx_begin(view); mfx_screen(mfx_near * 2.0f, veil, 7, 0, 1); }
    }
    mfx_done();
    mfx_wide = mfx_side = 1.0f;
    if (mfx_pass_bytes > MU32(zfx_stage, 0xa4)) MU32(zfx_stage, 0xa4) = mfx_pass_bytes;
}
