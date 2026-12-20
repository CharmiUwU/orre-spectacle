/* Ultra Sun Z-Power. Native GX effects in the battle camera's particle pass.
 * The host stages exactly one self-contained MGFX clip at a time. Its artist
 * units, clock, actor anchors and camera come from host/xd_zfx.inc. This uses
 * the shared 3DS effect primitives, without Mega's form swap or mark logic. */
static u8* zfx_mgfx;
static u8* zfx_stage;
static void* zfx_actors[3];
static u32 zfx_peak;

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
}

/* The stage lives in guest-addressable memory, not in a host stack frame.
 * +00 file, +04 camera, +08 frame, +0c XD units/cm, +10 forward vector,
 * +1c actor anchors, +70 eye, +7c aim, +88 fov, +8c use camera, +90 actors,
 * +9c renderer passes, +a0 peak particle count, +a4 peak model bytes,
 * +a8 static bind points (user feet, target feet, then both centers). */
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
    }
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
    mfx_particles_update(zfx_mgfx, r, MFX_RUNS);
    {
        MfxPWork* w = mfx_pwork();
        u32 n = 0;
        if (w) for (i = 0; i < MFX_POOL; i++)
            if (w->pool[i].alive && w->pool[i].run == MFX_RUNS) n++;
        if (n > zfx_peak) MU32(stage, 0xa0) = zfx_peak = n;
    }
}

/* Fade out the stadium before drawing the bound actors and particle layers.
 * Clearing depth with the same quad removes the stadium floor too. */
static void zfx_backdrop(MfxRun* r, u8* file, void* cobj, f32 view[3][4])
{
    f32 back[4] = {0}, tint[4] = {0};
    u8* vis = mfx_latest(file, r->tl, MFX_EV_STAGE, r->frame);
    f32 far = HSD_CObjGetFar(cobj) * 0.95f;
    u32 i;
    mfx_track(file, r->tl, MFX_EV_BACKDROP, r->frame, back, 4);
    mfx_track(file, r->tl, MFX_EV_TINT, r->frame, tint, 4);
    if (vis && !MU8(vis, 5)) {
        for (i = 0; i < 3; i++) back[i] *= back[3];
        back[3] = 1.0f;
    }
    if (back[3] <= 0.004f && tint[3] <= 0.004f) return;
    mfx_begin(view);
    mfx_screen(far, back, 7, 1, back[3] > 0.004f);
    mfx_done();
    for (i = 0; i < 3; i++) {
        if (zfx_actors[i] && (!i || zfx_actors[i] != zfx_actors[0])) mfx_model_redraw(zfx_actors[i]);
    }
    if (tint[3] > 0.004f) {
        mfx_begin(view);
        mfx_screen(far, tint, 4, 0, 1);
        mfx_done();
    }
}

static void zfx_draw(void* cobj, void* camera)
{
    MfxRun* r = &zfx_run;
    f32 view[3][4];
    u8* file = zfx_mgfx;
    u32 i, layer, count;
    if (!file || !cobj || !r->on || !r->tl || !zfx_stage) return;
    HSD_CObjGetViewingMtx(cobj, view);
    /* Redraw on EVERY pass for the held camera, even on a retrace with
     * multiple rendered frames (the same guard as build 17's Max fix). */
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
    zfx_backdrop(r, file, cobj, view);
    count = MU16(r->tl, 0);
    for (layer = 0; layer < 2; layer++) {
        for (i = 0; i < count; i++) {
            u8* inst = file + MU32(r->tl, 4) + 32 * i;
            if (r->frame < (s32)MU16(inst, 2) || r->frame > (s32)MU16(inst, 4) || MU16(inst, 0) >= MU32(file, 8)) continue;
            if (!mfx_drawing) mfx_begin(view);
            mfx_instance(r, file, inst, view, layer);
        }
    }
    if (!mfx_drawing) mfx_begin(view);
    mfx_particles_draw(file, r, MFX_RUNS, view);
    mfx_done();
    if (mfx_pass_bytes > MU32(zfx_stage, 0xa4)) MU32(zfx_stage, 0xa4) = mfx_pass_bytes;
}
