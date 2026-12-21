/* The battle and its particle passes share the perspective view in Colosseum.
 * Its native non-animated camera stores a direct matrix (HSD flag 2). Replace
 * the view before models draw, so the ground, shadow and reveal stay aligned. */
extern void GSmodelDrawModel(void*, u32);
extern void* GScameraGetActiveCamera(void);
extern s32 HSD_CObjSetCurrent(void*);
extern void C_MTXLookAt(f32 view[3][4], const f32*, const f32*, const f32*);
static struct { u32 on; f32 eye[3], at[3], fov, original; void* camera; } scene;
static void mfx_camera(u32 on, const f32 eye[3], const f32 at[3], f32 fov)
{
    scene.on = on;
    if (!on) {
        if (scene.camera) {
            void* obj = *(void**)((u8*)scene.camera + 0xC);
            if (obj) MF32(obj, 0x40) = scene.original;
            *((u8*)scene.camera + 2) = 1;
            scene.camera = NULL;
        }
        return;
    }
    for (u32 i = 0; i < 3; ++i) { scene.eye[i] = eye[i]; scene.at[i] = at[i]; }
    scene.fov = fov;
}
void story_camera_matrix(void)
{
    if (!scene.on) return;
    u8* c = GScameraGetActiveCamera();
    if (!c || (scene.camera && c != scene.camera)) return;
    u8* obj = *(u8**)(c + 0xC);
    if (!obj || obj[0x50] != 1) return;
    if (!scene.camera) { scene.camera = c; scene.original = MF32(obj, 0x40); }
    const f32 up[] = {0,1,0};
    C_MTXLookAt((f32(*)[4])(c+0x94), scene.eye, up, scene.at);
    c[2] = 0;
    MF32(obj, 0x40) = scene.fov;
}
static s32 mfx_model_redraw(void* model)
{
    void* pass = HSD_CObjGetCurrent();
    if (!model || !pass) return 0;
    GSmodelDrawModel(model, 0x3010);
    HSD_CObjSetCurrent(pass);
    return 1;
}
void story_shot(u32 on,const f32* eye,const f32* at,f32 fov)
{
    mfx_camera(on,eye,at,fov);
}
