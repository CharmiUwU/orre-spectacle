/* The stage while a move plays: darkened, coloured, taken away (every source in this player: the keys' screen commands, dm_screen;
 * the Dynamax entrance has them in its own file, host/xd/backdrop.inc).
 * Sword's c333 is a pass over the finished stage: floor, walls and audience alike become mix(stage, colour, strength),
 * before any Pokemon and any effect is drawn; c191 0 takes the stage away until c191 1, and c333's colour x its strength is then what
 * stands behind everything (Mega Kick's stage is away while its colour goes from black to orange), black without a c333. Scarlet's
 * FieldColorParam is a colour the stage is multiplied by.
 * In battle the arena is render layer 0, finished before the Pokemon's layer 2 begins (floorLayerConfig.cpp): so the pass is one
 * quad over the whole picture at that layer's end (GSmodel.cpp _modelRender: patches/series-xd/940-xd-move-backdrop.patch), exact for
 * whatever the arena is made of (its light shafts, its own fog), without a shader of its own for any of its materials.
 * The trainers: most moves' scripts hide them (c235 0), and where the game's own camera shows them during one they go with the stage;
 * the entrance and the returns show the giant's trainer on purpose in the dark (c234), so there they are left as they are.
 * Nothing is kept from picture to picture: it is worked out from the keys that run, so the stage is as ever at once when a move
 * ends or is cut short. COLO_BACKDROP=0: the sheet behind the Pokemon, as before (dm_draw_back). */
extern s32 colo_backdrop_on(void);
s32 colo_dmxfx_playing(void);
extern f32 colo_backdrop_entrance(u32 i);
/* (host/xd_throw.inc) the whirl of the entrance, in an arena with a ceiling: laid over the finished stage like the colour, and after it */
extern s32 colo_xd_max_sky_here(void);
extern void colo_xd_max_sky(const void* view, f32 fov, f32 aspect, f32 near_z, f32 far_z);
extern void* GScameraGetActiveCamera(void);
extern void HSD_CObjGetPerspective(void*, f32*, f32*);
extern f32 HSD_CObjGetNear(void*);
extern f32 HSD_CObjGetFar(void*);
static struct { f32 c[4], mul[3]; s32 away; } db_run[DX_RUNS + 1];   /* (the last one: the entrance's) */
static u32 db_low;                                                   /* (a ceiling is in a terrain's way: state 16) */
/* (dmxlayer.inc) the light of a terrain, behind everybody: is it there, and the ceiling out of its way */
static u32 dxl_shell_now(u32 ri);
static void dxl_ceiling(void);
extern f32 colo_battle_roof(void);
/* (the host's, for a giant who would stand in the user's own sky: host/max_points.inc) */
u32 colo_dmxfx_stage_away(u32 ri, s32 f) { return ri < DX_RUNS && dm_stage_away(ri, f); }
/* what the running keys make of the stage now: 0 nothing; 1 a colour over it, 2 it is away, 4 and its trainers with it, 8 the whirl over it,
 * 16 its ceiling counts as far away */
s32 colo_backdrop_state(void)
{
    DxWork* w;
    u32 ri, j;
    s32 state = 0;
    db_low = 0;
    if (!colo_backdrop_on()) return 0;
    for (ri = 0; ri <= DX_RUNS; ri++) {
        db_run[ri].c[3] = 0.0f;
        db_run[ri].away = 0;
        for (j = 0; j < 3; j++) db_run[ri].mul[j] = 1.0f;
    }
    if (colo_backdrop_entrance(3) > 0.004f) {
        for (j = 0; j < 4; j++) db_run[DX_RUNS].c[j] = dx_clamp01(colo_backdrop_entrance(j));
        state = 1;
    }
    if (colo_xd_max_sky_here()) state |= 8;
    if (!colo_dmxfx_stage() || !colo_dmxfx_playing() || !(w = dx_w())) return state;
    for (ri = 0; ri < DX_RUNS; ri++) {
        u8* st = dx_stage(ri);
        DmScreen S;
        s32 now;
        if (!SW(st, DX_W_ON) || SW(st, DX_W_HIDE) || !dx_started[ri]) continue;
        if (dxl_shell_now(ri) && colo_battle_roof() > 0.0f) { state |= 16; db_low = 1; }
        if (!dm_key(ri)) continue;
        dm_screen(ri, w->run[ri].frame - 1, &S);
        for (j = 0; j < 3; j++) { db_run[ri].c[j] = S.dim[j]; db_run[ri].mul[j] = dx_clamp01(S.mul[j]); }
        db_run[ri].c[3] = S.dim[3] > 0.004f ? dx_clamp01(S.dim[3]) : 0.0f;
        db_run[ri].away = S.away;
        now = S.away ? 2 : db_run[ri].c[3] > 0.0f || S.mul[0] + S.mul[1] + S.mul[2] < 2.99f;
        if (now && SW(st, DX_W_MODE) == 3) now |= 4;
        state |= now;
    }
    return state;
}
static void db_quad(f32 z, const f32* c, f32 alpha, u32 multiply)
{
    const f32 h = 4.0f * z;
    f32 q[3], uv0[3][2] = { { 0, 0 }, { 0, 0 }, { 0, 0 } };
    u8 col[4], none[4] = { 0, 0, 0, 0 };
    u32 k;
    for (k = 0; k < 3; k++) col[k] = dx_u8(c[k]);
    col[3] = dx_u8(alpha);
    dm_flat_pass(0, 0);
    if (multiply) GXSetBlendMode(1, 0, 2, 0);   /* the picture times the colour */
    q[2] = -z;
    GXBegin(0x80, 7, 4);
    for (k = 0; k < 4; k++) { q[0] = k == 1 || k == 2 ? h : -h; q[1] = k < 2 ? h : -h; dx_emit_vertex(q, col, none, uv0); }
    GXEnd();
}
/* the pass, right after colo_backdrop_state: near: the camera's near plane */
void colo_backdrop_draw(f32 near)
{
    u32 ri, j;
    dx_begin();
    for (ri = 0; ri <= DX_RUNS; ri++) {
        const f32* m = db_run[ri].mul;
        f32 c[3];
        for (j = 0; j < 3; j++) c[j] = db_run[ri].c[j] * (db_run[ri].away ? db_run[ri].c[3] : 1.0f);
        if (db_run[ri].away || db_run[ri].c[3] > 0.0f) db_quad(2.0f * near, c, db_run[ri].away ? 1.0f : db_run[ri].c[3], 0);
        if (m[0] + m[1] + m[2] < 2.99f) db_quad(2.0f * near, m, 1.0f, 1);
    }
    if (db_low) dxl_ceiling();
    dx_done();
    if (colo_xd_max_sky_here()) {
        u8* camera = (u8*)GScameraGetActiveCamera();
        void* cobj = camera ? *(void**)(camera + 8) : 0;
        f32 view[3][4], fov = 0.0f, aspect = 0.0f;
        if (!cobj) return;
        HSD_CObjGetViewingMtx(cobj, view);
        HSD_CObjGetPerspective(cobj, &fov, &aspect);
        colo_xd_max_sky(view, fov, aspect, HSD_CObjGetNear(cobj), HSD_CObjGetFar(cobj));
    }
}
