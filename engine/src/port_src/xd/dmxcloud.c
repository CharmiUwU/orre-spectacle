/* The red clouds over a Dynamax Pokemon: Sword's own model (33 puffs in three trails) in its own motion (once round in five seconds), from
 * a file of its own. patches/series-xd/920-xd-dynamax-body.patch calls this from the model's own drawing,
 * after its solid parts and before anything seen through: the clouds are solid and are in the depth picture as the giant is, so that effects,
 * the other giant and the clouds stand before and behind each other as they should, in every camera that draws the giant.
 * host/gen8_dmxcloud.inc says whether a model has them now, where, how large and at which frame.
 *
 * Sword lights them in two tones and brightens the rim. One picture has both: across, how a point faces the light (which goes with the giant), up,
 * how it faces the eye; the hardware makes the two coordinates from the normal, a matrix a puff, so nothing is worked out for a vertex.
 *
 * Compiled like game code (befix): the file is read as the console would. */
#include "dolphin/types.h"

typedef struct { u32 w[8]; } CloudTexObj;   /* GXTexObj */
extern double sqrt(double x);
extern void HSD_CObjGetViewingMtx(void* cobj, f32 mtx[3][4]);
extern void HSD_CObjGetPerspective(void* cobj, f32* fov, f32* aspect);
extern void GXLoadPosMtxImm(f32 mtx[3][4], u32 id);
extern void GXLoadTexMtxImm(f32 mtx[][4], u32 id, u32 type);
extern void GXSetCurrentMtx(u32 id);
extern void GXClearVtxDesc(void);
extern void GXSetVtxDesc(s32 attr, s32 type);
extern void GXSetVtxAttrFmt(s32 fmt, s32 attr, s32 cnt, s32 type, u8 frac);
extern void GXSetArray(s32 attr, void* base, u8 stride);
extern void GXCallDisplayList(void* list, u32 nbytes);
extern void GXSetNumChans(u8 num);
extern void GXSetNumTexGens(u8 num);
extern void GXSetTexCoordGen2(u32 dst_coord, u32 func, u32 src_param, u32 mtx, u8 normalize, u32 pt_texmtx);
extern void GXSetNumTevStages(u8 num);
extern void GXSetNumIndStages(u32 num);
extern void GXSetTevDirect(u32 stage);
extern void GXSetTevOrder(u32 stage, u32 coord, u32 map, u32 color);
extern void GXSetTevColorIn(u32 stage, u32 a, u32 b, u32 c, u32 d);
extern void GXSetTevAlphaIn(u32 stage, u32 a, u32 b, u32 c, u32 d);
extern void GXSetTevColorOp(u32 stage, u32 op, u32 bias, u32 scale, u8 clamp, u32 out);
extern void GXSetTevAlphaOp(u32 stage, u32 op, u32 bias, u32 scale, u8 clamp, u32 out);
extern void GXSetTevSwapMode(u32 stage, u32 ras_sel, u32 tex_sel);
extern void GXSetBlendMode(s32 type, s32 src, s32 dst, s32 op);
extern void GXSetZMode(u32 enable, u32 func, u32 update);
extern void GXSetZCompLoc(u8 before_tex);
extern void GXSetAlphaCompare(s32 comp0, u8 ref0, s32 op, s32 comp1, u8 ref1);
extern void GXSetCullMode(s32 mode);
extern void GXSetColorUpdate(u8 update);
extern void GXInitTexObj(CloudTexObj* obj, void* image, u16 width, u16 height, u32 format, u32 wrap_s, u32 wrap_t, u8 mipmap);
extern void GXInitTexObjLOD(CloudTexObj* obj, u32 min_filt, u32 mag_filt, f32 min_lod, f32 max_lod, f32 lod_bias,
                            u8 bias_clamp, u8 do_edge_lod, u32 max_aniso);
extern void GXLoadTexObj(CloudTexObj* obj, u32 id);

/* the host's: the baked file (the place of its picture is an address by now), 0 when no clouds are over this model now; at: the ring's middle x y z, its radius, the sine and cosine of the
 * giant's facing, the frame, how much of them there is, 1: they go in a view from above */
extern u8* colo_dynamax_cloud(void* model, f32* at);
extern f32 colo_dynamax_cloud_left(void* model, const f32* view, const f32* eye, f32 fov, f32 aspect);     /* how much of them this view shows: they go with their storm */

#define U8(p, o) (*(u8*)((u8*)(p) + (o)))
#define U16(p, o) (*(u16*)((u8*)(p) + (o)))
#define U32(p, o) (*(u32*)((u8*)(p) + (o)))
#define F32(p, o) (*(f32*)((u8*)(p) + (o)))
enum { PUFF = 13 * 4, LEAST = 20 };   /* (a puff of the frames; one smaller than a twentieth is not born yet) */

void colo_dmxcloud_draw(void* model, void* cobj)
{
    f32 at[9], view[3][4], ring[3][4], light[3];
    u8 *d, *frame, *mesh, *vtx;
    CloudTexObj tex;
    u32 i, j, k, n;
    if (!cobj || !(d = colo_dynamax_cloud(model, at))) return;
    n = U32(d, 0x0C);
    HSD_CObjGetViewingMtx(cobj, view);
    if (at[8] > 0.0f) {      /* how steeply the eye looks down on the ring: whole up to 2 degrees over it, gone from 9 on */
        f32 e[3], up;
        for (k = 0; k < 3; k++) e[k] = -(view[0][k] * view[0][3] + view[1][k] * view[1][3] + view[2][k] * view[2][3]) - at[k];
        up = (0.16f - e[1] / (1.0f + (f32)sqrt((double)(e[0] * e[0] + e[2] * e[2])))) / 0.12f;
        if (up < 0.05f) return;
        if (up < 1.0f) at[7] *= up * up * (3.0f - 2.0f * up);
    }
    {
        f32 e[3], fov = 40.0f, aspect = 1.333f;
        for (k = 0; k < 3; k++) e[k] = -(view[0][k] * view[0][3] + view[1][k] * view[1][3] + view[2][k] * view[2][3]);
        HSD_CObjGetPerspective(cobj, &fov, &aspect);
        at[7] *= colo_dynamax_cloud_left(model, view[0], e, fov, aspect);
        if (at[7] < 0.05f) return;
    }
    /* the ring to the eye's space: turned as the giant faces, its radius, its place */
    for (i = 0; i < 3; i++) {
        ring[i][0] = view[i][0] * at[5] - view[i][2] * at[4];
        ring[i][1] = view[i][1];
        ring[i][2] = view[i][0] * at[4] + view[i][2] * at[5];
        ring[i][3] = view[i][0] * at[0] + view[i][1] * at[1] + view[i][2] * at[2] + view[i][3];
    }
    for (i = 0; i < 3; i++) light[i] = (f32)(s8)U8(d, 0x3C + i) / 127.0f;
    GXSetNumChans(0);
    GXSetNumTexGens(1);
    GXSetTexCoordGen2(0, 1, 1, 30, 0, 125);   /* (from the normal, by texture matrix 0) */
    GXSetNumIndStages(0);
    GXSetNumTevStages(1);
    GXSetTevDirect(0);
    GXSetTevOrder(0, 0, 0, 0xFF);
    GXSetTevSwapMode(0, 0, 0);
    GXSetTevColorIn(0, 15, 15, 15, 8);        /* the picture's colour, as it is */
    GXSetTevAlphaIn(0, 7, 7, 7, 4);
    GXSetTevColorOp(0, 0, 0, 0, 1, 0);
    GXSetTevAlphaOp(0, 0, 0, 0, 1, 0);
    GXSetBlendMode(0, 1, 0, 0);
    GXSetColorUpdate(1);
    GXSetAlphaCompare(7, 0, 0, 7, 0);
    GXSetZCompLoc(1);
    GXSetZMode(1, 3, 1);
    GXSetCullMode(1);                         /* (Sword's triangles turn the other way than GX's: its front is GX's back) */
    GXInitTexObj(&tex, (void*)U32(d, 0x2C), U16(d, 0x30), U16(d, 0x32), U32(d, 0x34), 0, 0, 0);
    GXInitTexObjLOD(&tex, 1, 1, 0.0f, 0.0f, 0.0f, 0, 0, 0);
    GXLoadTexObj(&tex, 0);
    GXClearVtxDesc();
    GXSetVtxDesc(9, 3);
    GXSetVtxDesc(10, 3);
    GXSetVtxAttrFmt(7, 9, 1, 4, 0);
    GXSetVtxAttrFmt(7, 10, 0, 4, 0);
    vtx = d + U32(d, 0x18);
    GXSetArray(9, vtx, 24);
    GXSetArray(10, vtx + 12, 24);
    GXSetCurrentMtx(0);
    frame = d + U32(d, 0x28) + (u32)at[6] * n * PUFF;
    for (i = 0; i < n; i++, frame += PUFF) {
        f32 m[3][4], t[2][4], eye[3], len, size = F32(frame, 12 * 4) * at[7];     /* (solid: they go by shrinking) */
        if (size * (f32)LEAST < 1.0f) continue;
        for (j = 0; j < 3; j++) {
            for (k = 0; k < 3; k++)
                m[j][k] = ring[j][0] * F32(frame, 4 * k) + ring[j][1] * F32(frame, 4 * (3 + k)) + ring[j][2] * F32(frame, 4 * (6 + k));
            m[j][3] = ring[j][3] + at[3] * (ring[j][0] * F32(frame, 36) + ring[j][1] * F32(frame, 40) + ring[j][2] * F32(frame, 44));
        }
        /* across: the light in the puff's own space; up: the way to the eye (from the puff's middle: it is small) */
        len = m[0][3] * m[0][3] + m[1][3] * m[1][3] + m[2][3] * m[2][3];
        len = len > 1e-6f ? -1.0f / (f32)sqrt((double)len) : 0.0f;
        for (k = 0; k < 3; k++) eye[k] = (m[0][k] * m[0][3] + m[1][k] * m[1][3] + m[2][k] * m[2][3]) * len;
        for (k = 0; k < 3; k++) {
            t[0][k] = 0.5f * (light[0] * F32(frame, 4 * k) + light[1] * F32(frame, 4 * (3 + k)) + light[2] * F32(frame, 4 * (6 + k)));
            t[1][k] = 0.5f * eye[k];
        }
        t[0][3] = t[1][3] = 0.5f;
        for (j = 0; j < 3; j++) for (k = 0; k < 3; k++) m[j][k] *= size * at[3];
        GXLoadPosMtxImm(m, 0);
        GXLoadTexMtxImm(t, 30, 1);
        mesh = d + U32(d, 0x20) + 16 * U8(d, U32(d, 0x24) + i);
        GXCallDisplayList(d + U32(mesh, 0), U32(mesh, 4));
    }
}
