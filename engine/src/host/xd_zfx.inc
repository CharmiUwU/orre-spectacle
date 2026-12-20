/* Ultra Sun Z-moves on the XD host. Indexed by the Z move, never the
 * underlying move. Damage, accuracy, terrain, crystals, PP and messages
 * remain the battle script's. The two new script commands bracket damage
 * so the engine applies it at the impact cue, before the exit shot. */
extern void colo_zfx_stage(void* stage);
extern f32 GSmodelGetAnimRate(gptr model);
extern void GSmodelSetAnimRate(gptr model, f32 rate);
extern void Sequence_GetRotation(gptr seq, gptr rot);
extern void Sequence_SetRotation(gptr seq, gptr rot);
enum { ZFX_MAX_ROWS = 256, ZFX_BLOCK_LIMIT = 64 * 1024 * 1024, ZFX_TICKS = 3600 };
typedef struct {
    u32 id, script, frames, hit, off, bytes, cam, ncam, path, npath, actions, nactions;
} ZfxRow;
static struct {
    int tried;
    FILE *file;
    u32 count;
    ZfxRow row[ZFX_MAX_ROWS];
    gptr desc;
} zfx_pack;
static struct {
    int on, dance, log, owned_hud, guest, ordinary;
    u32 last_motion[2];
    u32 id, type, frame, frames, hit, start, cry;
    gptr out[2], seq[2], actor[3], block, stage;
    u8 visible[2], shown[2], motion[2];
    u32 attack_at;
    f32 held_rate;
    u8* cameras;
    u8* actions;
    u8* path;
    f32 home[4][3], angles[2][3];
    u32 ncam, nactions;
    f32 p[7][3], forward[3], unit, heights[2], radius[2], zoom, lift;
} zfx;

static int zfx_span(u32 size, u32 off, u32 count, u32 stride)
{
    return off <= size && count <= (size - off) / stride;
}
static int zfx_enabled(void)
{
    if (zfx_pack.tried) return !!zfx_pack.file;
    zfx_pack.tried = 1;
    const char* path = getenv("COLO_ZMOVES_FX");
    if (!path || !*path || !strcmp(path, "0")) return 0;
    u8 h[32], b[64];
    FILE *f = fopen(path, "rb");
    if (!f || fread(h, 1, sizeof h, f) != sizeof h || memcmp(h, "ZFX1", 4) || dxh_be32(h+4) != 1) goto bad;
    const u32 n = dxh_be32(h+8), offset = dxh_be32(h+12), size = dxh_be32(h+16);
    if (!n || n > ZFX_MAX_ROWS || offset < 32 || !zfx_span(size, offset, n, 64) ||
        fseek(f, 0, SEEK_END) || ftell(f) != (long)size || fseek(f, offset, SEEK_SET)) goto bad;
    for (u32 i=0; i<n; i++) {
        if (fread(b, 1, 64, f) != 64) goto bad;
        ZfxRow row = { dxh_be32(b), dxh_be32(b+4), dxh_be32(b+8), dxh_be32(b+12),
                       dxh_be32(b+16), dxh_be32(b+20), dxh_be32(b+24), dxh_be32(b+28),
                       dxh_be32(b+32), dxh_be32(b+36), dxh_be32(b+40), dxh_be32(b+44) };
        if (row.frames < 2 || row.frames > ZFX_TICKS || row.hit > row.frames ||
            row.bytes < 64 || row.bytes > ZFX_BLOCK_LIMIT || !zfx_span(size, row.off, row.bytes, 1) ||
            row.ncam > ZFX_TICKS + 1 || row.nactions > 8192 ||
            (row.npath && row.npath!=row.frames) || !zfx_span(size,row.path,row.npath,32) ||
            !zfx_span(size, row.cam, row.ncam, 32) || !zfx_span(size, row.actions, row.nactions, 16)) {
            colo_log("ZFX: skipping invalid index row %u\n", row.id);
            continue;
        }
        zfx_pack.row[zfx_pack.count++] = row;
    }
    if (!zfx_pack.count) goto bad;
    zfx_pack.desc = colo_low_alloc(0x100);
    if (!zfx_pack.desc) goto bad;
    zfx_pack.file = f;
    colo_log("ZFX: %u Ultra Sun rows enabled\n", zfx_pack.count);
    return 1;
bad:
    if (f) fclose(f);
    colo_log("ZFX: missing or invalid ZFX1 pack, retaining XD effects\n");
    return 0;
}
static const ZfxRow* zfx_row(u32 id)
{
    for (u32 i=0; i<zfx_pack.count; i++) if (zfx_pack.row[i].id == id) return &zfx_pack.row[i];
    return NULL;
}
static int zfx_read(u32 off, void* dest, u32 n)
{
    return dest && !fseek(zfx_pack.file, off, SEEK_SET) && fread(dest, 1, n, zfx_pack.file) == n;
}
static int zfx_textures(gptr p, u32 bytes, u32 offset, u32 count)
{
    if (!zfx_span(bytes, offset, count, 16)) return 0;
    for (u32 i=0; i<count; i++) {
        const gptr t = p + offset + 16*i;
        const u32 w = rd16(t), h = rd16(t+2), format = rd32(t+4), off = rd32(t+12);
        /* These bakes use tiled I8, IA8 and RGBA8. Include GX tile padding. */
        if (!w || !h || w > 1024 || h > 1024 || (off & 31) ||
            (format!=1 && format!=3 && format!=6)) return 0;
        const u32 blocks=((format==1)?(w+7)/8:(w+3)/4)*((h+3)/4);
        if (!zfx_span(bytes,off,blocks,format==6?64:32)) return 0;
    }
    return 1;
}
/* Reject an incomplete or incompatible bake before handing offsets to GX. */
static int zfx_valid(gptr p, u32 n)
{
    if (n < 64 || rd32(p) != 0x4D474658 || rd32(p+4) != 5 || !rd32(p+24) ||
        !zfx_span(n,rd32(p+28),1,16) || !zfx_span(n,rd32(p+12),rd32(p+8),4) ||
        !zfx_textures(p,n,rd32(p+20),rd32(p+16))) return 0;
    const u32 at = rd32(p+rd32(p+28)+12);
    if (!at || !zfx_span(n,at,1,24)) return 0;
    const gptr t = p + at;
    if (!zfx_span(n,rd32(t+4),rd16(t),32) || !zfx_span(n,rd32(t+8),rd16(t+2),48)) return 0;
    for (u32 i=0; i<rd16(t); i++) {
        const gptr a = p+rd32(t+4)+32*i;
        if (rd16(a) >= rd32(p+8) || !zfx_span(n,rd32(a+24),rd16(a+28),24)) return 0;
    }
    for (u32 i=0; i<rd32(p+8); i++) {
        const u32 off = rd32(p+rd32(p+12)+4*i);
        if (!zfx_span(n,off,1,64)) return 0;
        const gptr part = p+off;
        const u32 left = n-off;
        const u32 frames = rd16(part+32), bones = rd16(part+34), mats = rd16(part+36), batches = rd16(part+38);
        if (!frames || !zfx_span(left,rd32(part+48),frames*bones,48) ||
            !zfx_span(left,rd32(part+52),mats,256) || !zfx_span(left,rd32(part+56),batches,16)) return 0;
        for (u32 j=0; j<batches; j++) {
            const gptr q = part+rd32(part+56)+16*j;
            if (rd16(q) >= mats || rd16(q+2) >= bones || rd32(q+4)>65535 ||
                !zfx_span(left,rd32(q+8),rd32(q+4),40)) return 0;
        }
        for (u32 j=0; j<mats; j++) {
            const gptr m = part+rd32(part+52)+256*j;
            const u32 units = rd8(m+9), stride = rd32(m+28);
            if (units > 3 || rd8(m+8) > 13 || rd8(m+10) > 4 || stride < 24+24*units ||
                !zfx_span(left,rd32(m+24),frames,stride)) return 0;
            for (u32 k=0; k<units; k++) if (rd16(m+32+4*k) >= rd32(p+16)) return 0;
            for (u32 k=0; k<rd8(m+10); k++) if (rd8(m+20+k)>5) return 0;
            if (rd8(m+11) && rd8(m+12)>5) return 0;
        }
    }
    const u32 poff = rd32(p+0x34);
    if (!poff) return rd16(t) != 0;
    const u32 bytes = rd32(p+0x38);
    if ((poff & 31) || bytes < 32 || !zfx_span(n,poff,bytes,1)) return 0;
    const gptr q = p+poff;
    if (rd32(q) != 0x4D505443 || rd32(q+4) != 1 || rd32(q+8) > 256 ||
        !zfx_span(bytes,rd32(q+12),rd32(q+8),64) || !zfx_span(bytes,rd32(q+20),rd32(q+16),1024) ||
        !zfx_textures(q,bytes,rd32(q+28),rd32(q+24))) return 0;
    for (u32 i=0; i<rd32(q+8); i++) {
        const gptr set = q+rd32(q+12)+64*i;
        if ((u32)rd16(set+4)+rd16(set+6) > rd32(q+16) || rd16(set+6)>32) return 0;
    }
    for (u32 i=0; i<rd32(q+16); i++) {
        const gptr em=q+rd32(q+20)+1024*i;
        u32 offset=rd32(em+0x1ec), curves=rd32(em+0x1e8);
        if (curves>64 || (curves && !offset)) return 0;
        for (u32 j=0;j<curves;j++) {
            if (!zfx_span(bytes,offset,1,16)) return 0;
            const u32 points=rd32(q+offset+12);
            offset+=16;
            if (!zfx_span(bytes,offset,points,8)) return 0;
            offset+=8*points;
        }
    }
    return rd16(t) || rd16(t+2);
}
static void zfx_vec(u32 off, const f32* v)
{
    for (int k=0; k<3; k++) wrf32(zfx.stage+off+4*k,v[k]);
}
static void zfx_view(const f32* eye, const f32* at, f32 vfov)
{
    if (!zfx.stage || !isfinite(vfov)) return;
    for (int k=0; k<3; k++) if (!isfinite(eye[k]) || !isfinite(at[k])) return;
    zfx_vec(0x70,eye);
    zfx_vec(0x7c,at);
    wrf32(zfx.stage+0x88,fminf(100.0f,fmaxf(4.0f,vfov)));
    wr32(zfx.stage+0x8c,1);
}
static void zfx_anchor(const f32* origin, const f32* forward, f32 cm_unit)
{
    if (cm_unit < 0.0001f || !isfinite(cm_unit)) return;
    for (int k=0; k<3; k++) {
        zfx.p[4][k] = zfx.p[5][k] = origin[k];
        zfx.forward[k] = forward[k];
    }
    zfx.p[5][1] += cm_unit*75.0f;
    zfx.unit = cm_unit;
}
static void zfx_guest(const f32 *origin, f32 height)
{
    for (int i=0; i<3; i++) zfx.p[4][i]=zfx.p[5][i]=origin[i];
    zfx.p[5][1]+=.5f*height;
}
static void zfx_wrist(const f32* xyz) { memcpy(zfx.p[6], xyz, sizeof zfx.p[6]); }

#if __has_include("xd_zaudio.inc")
#include "xd_zaudio.inc"
#else
static void zaudio_start(int id) { (void)id; }
static void zaudio_stop(void) {}
#endif
#if __has_include("xd_zdance.inc")
#include "xd_zdance.inc"
#else
static int zdance_start(gptr u, int t, int m) { (void)u; (void)t; (void)m; return 0; }
static void zdance_tick(int f) { (void)f; }
static void zdance_stop(void) {}
#endif

#if ZDANCE_COMPANION
#include "xd_zbody.inc"
#endif
#include "xd_usum_view.inc"

/* The type crystals are ordered exactly as in the USUM move table. XD
 * has a gap at type 9, but the crystal array does not. */
static u32 zfx_national(u32* type)
{
    u32 c = g6z_crystal(gz.user);
    if (!c || c > G6_Z_ITEMS) return 0;
    const G6ZCrystal *cr = &g6_zcrystals[c-1];
    *type = cr->type == 0xff ? cr->ztype : cr->type;
    if (cr->type == 0xff) return cr->zmove;
    if (gz.status_pending) return 0;
    return 622 + 2*(c-1) + ((colo_move_category(gz.move,*type)&255) == SPECIAL);
}
static void zfx_world(f32* dst, const u8* xyz)
{
    const f32 x = dxh_bef(xyz), y = dxh_bef(xyz+4), z = dxh_bef(xyz+8);
    const f32 *a = zfx.forward;
    dst[0] = zfx.home[0][0]+(x*a[2]+z*a[0])*zfx.unit;
    dst[1] = zfx.home[0][1]+y*zfx.unit;
    dst[2] = zfx.home[0][2]+(z*a[2]-x*a[0])*zfx.unit;
}
#include "xd_zview.inc"
/* USUM shots sampled at 60 Hz in the attack's coordinate frame.
 * Fit each shot to live model bounds and this stadium's walls. */
static void zfx_camera(void)
{
    const u32 f=zfx.frame;
    const f32 *a=zfx.forward;
    f32 eye[3], at[3], fov;
    int cut=!f;
    const f32 floor=zfx.home[0][1];
    if (zfx.ncam) {
        const u8* key = zfx.cameras + 32*(f < zfx.ncam ? f : zfx.ncam-1);
        cut|=dxh_be16(key+2)&1;
        zfx_world(eye,key+4);
        zfx_world(at,key+16);
        fov = dxh_bef(key+28);
        if (fov < 5 || fov > 105 || !isfinite(fov)) fov=39;
        for (int k=0;k<3;k++) if (!isfinite(at[k]) || !isfinite(eye[k])) return;
    } else {
        /* Scripts lacking a camera use a side dolly through the hit. */
        f32 t = (f32)f/zfx.frames;
        for (int k=0;k<3;k++) at[k] = 0.5f*(zfx.p[1][k]+zfx.p[3][k]);
        eye[0] = at[0]+zfx.unit*(a[2]*435.0f+(t-0.5f)*a[0]*140.0f);
        eye[1] = at[1]+zfx.unit*(68.0f+42.0f*t);
        eye[2] = at[2]+zfx.unit*(-a[0]*435.0f+(t-0.5f)*a[2]*140.0f);
        fov=48.0f;
    }
    zv_shot(eye,at,&fov,&cut);
    f32 d[3];
    for (int k=0;k<3;k++) d[k]=eye[k]-at[k];
    f32 dist = sqrtf(d[0]*d[0]+d[1]*d[1]+d[2]*d[2]);
    if (dist < 0.05f || fabsf(d[0])+fabsf(d[2]) < 0.01f) return;
    for (int k=0;k<3;k++) d[k]/=dist;
    /* Camera keys use a nominal 150 cm actor. For a shot on a single
     * battler, retain the original direction and vertical field while
     * following its measured center. Ease between sizes except at cuts.
     * Broad wings, a giant target, two-shots and empty VFX plates keep
     * their view. No apparent change to either battler's battle scale. */
    f32 zoom=1, lift=0;
    int focus=zfx.shown[0]!=zfx.shown[1] ? (zfx.shown[1]?1:0) : -1;
    if (zfx.ordinary && zfx.shown[0] && zfx.shown[1]) {
        /* A two-actor script can still call for a close-up on the tiny
         * defender. Adjust only when the shot clearly favors one actor. */
        f32 dist2[2];
        for (int i=0;i<2;i++) {
            const f32 x=at[0]-zfx.p[2*i][0], z=at[2]-zfx.p[2*i][2];
            dist2[i]=(x*x+z*z)/(zfx.unit*zfx.unit);
        }
        const int near=dist2[1]<dist2[0];
        if (dist2[near]<75*75 && (zfx.seq[0]==zfx.seq[1] || dist2[!near]>110*110)) focus=near;
    }
    if (zfx.ncam && !zfx.guest && focus>=0 && (zfx.id!=702 || f<220)) {
        const int i=focus;
        const f32 *base=zfx.p[2*i];
        const f32 delta=zfx.p[2*i+1][1]-(base[1]+75*zfx.unit);
        const f32 dx=at[0]-base[0], dz=at[2]-base[2];
        const f32 diff=sqrtf(dx*dx+dz*dz)/zfx.unit;
        const f32 weight=fmaxf(0,fminf(1,(110-diff)/60));
        const f32 size=fmaxf(zfx.heights[i],1.25f*zfx.radius[i])/(150*zfx.unit);
        const f32 small=fmaxf(0,fminf(1,1-size));
        if (zfx.id!=702) zoom-=.38f*weight*small;
        lift=.76f*weight*fmaxf(-48*zfx.unit,fminf(48*zfx.unit,delta));
    }
    const f32 gain=cut?1.0f:.18f;
    zfx.zoom+=(zoom-zfx.zoom)*gain;
    zfx.lift+=(lift-zfx.lift)*gain;
    dist*=zfx.zoom;
    at[1]+=zfx.lift;
    if (zfx.ordinary) usview_frame(at,d,&dist,fov);
    if (zfx.guest==1) {
        /* Keep both partners framed during their choreographed handoff. */
        const f32 h=2*(zfx.p[5][1]-zfx.p[4][1]);
        const f32 dx=zfx.p[1][0]-zfx.p[5][0], dz=zfx.p[1][2]-zfx.p[5][2];
        const f32 width=.5f*sqrtf(dx*dx+dz*dz)+fmaxf(zfx.radius[0],.39f*h);
        const f32 top=fmaxf(zfx.p[4][1]+h,zfx.p[1][1]+.55f*zfx.heights[0]);
        const f32 bottom=fminf(zfx.p[4][1],zfx.p[0][1]);
        for (int k=0;k<3;k++) at[k]=.5f*(zfx.p[1][k]+zfx.p[5][k]);
        at[1]=.5f*(top+bottom);
        dist=fmaxf(.71f*(top-bottom),.95f*width)/tanf(.008726646f*fov);
    }
    const u16* room=gmm_room();
    for (int i=0; i<2; i++) {
        const f32* p=zfx.p[2*i+1];
        const f32 x=p[0]-at[0], y=p[1]-at[1], z=p[2]-at[2];
        if (!zfx.shown[i]) continue;
        /* Actor centers can pass between the eye and its authored focal
         * plane on a leap. Project the offset and the actor's bounds in
         * view space before choosing the minimum unobstructed distance. */
        const f32 off=sqrtf(x*x+z*z);
        const f32 weight=fminf(1,fmaxf(0,(135*zfx.unit-off)/(50*zfx.unit)));
        if (weight<=0) continue;
        const f32 horiz=sqrtf(d[0]*d[0]+d[2]*d[2]);
        const f32 along=x*d[0]+y*d[1]+z*d[2];
        const f32 up=fabsf(y-along*d[1])/horiz;
        const f32 side=fabsf(x*d[2]-z*d[0])/horiz;
        const f32 radius=fmaxf(.43f*zfx.heights[i],zfx.radius[i]);
        const f32 half=fmaxf(.61f*zfx.heights[i],.80f*radius*fabsf(d[1]));
        const f32 pad=fmaxf(up+half,.75f*(side+radius));
        const f32 want=along+pad/tanf(.008726646f*fov);
        if (dist < want) dist+=weight*(want-dist);
    }
    for (int k=0;k<3;k++) eye[k]=at[k]+d[k]*dist;
    eye[1]=fmaxf(floor+2.0f,eye[1]);
    if (!gmm_clear(room,eye,floor,2.0f)) {
        /* Shorten the orbit smoothly, keeping apparent size by widening
         * the field of view. Avoid a staircase motion along the wall. */
        f32 lo=.12f, hi=1;
        for (int i=0;i<10;i++) {
            const f32 t=.5f*(lo+hi);
            for (int k=0;k<3;k++) eye[k]=at[k]+d[k]*dist*t;
            eye[1]=fmaxf(floor+2.0f,eye[1]);
            if (gmm_clear(room,eye,floor,2.0f)) lo=t;
            else hi=t;
        }
        for (int k=0;k<3;k++) eye[k]=at[k]+d[k]*dist*lo;
        eye[1]=fmaxf(floor+2.0f,eye[1]);
        fov=114.591559f*atanf(tanf(.008726646f*fov)/lo);
    }
    zfx_view(eye,at,fov);
}
/* Motion tracks are displacement and yaw relative to the original battle
 * grid for both actors. Static effect nodes and camera are still relative
 * to that grid. Never compound last frame's motion into the next. */
static void zfx_pose(int i, int reset)
{
    if (!zfx.path || !zfx.seq[i] || (i && zfx.seq[1]==zfx.seq[0])) return;
    const u8* p=zfx.path+32*(reset?0:zfx.frame)+16*i;
    const f32 x=reset?0:dxh_bef(p), z=reset?0:dxh_bef(p+8);
    f32 y=reset?0:dxh_bef(p+4);
    if (!reset && zfx.ordinary && zfx.id==20507 && i==1 && zfx.frame<52) {
        /* Ease in from above, meeting the authored fall at +52 with
         * zero relative velocity. Leave impact and reaction timing alone. */
        const f32 t=(52.f-zfx.frame)/52.f;
        y=307.f+263.f*t*t;
        if (!dmh_off("COLO_MOVES_FX_HIDE")) zfx.shown[i]=zfx.visible[i];
    } else if (!reset && zfx.ordinary && zfx.id==20431 && i==0) {
        /* Rock Climb. Keep the crest of the leap close to the impact.
         * Preserve the dust approach and ease the user back to idle. */
        y*=fminf(.42f,.38f*zfx.heights[1]/(160.f*zfx.unit));
    }
    const f32 turn=reset?0:dxh_bef(p+12);
    const f32* a=zfx.forward;
    const f32 offset[3] = { (x*a[2]+z*a[0])*zfx.unit, y*zfx.unit, (z*a[2]-x*a[0])*zfx.unit };
    if (!isfinite(turn) || fabsf(turn)>36000) return;
    for (int k=0; k<3; k++) if (!isfinite(offset[k]) || fabsf(offset[k])>10000) return;
    for (int k=0; k<3; k++) {
        for (int h=2*i; h<=2*i+1; h++) zfx.p[h][k]=zfx.home[h][k]+offset[k];
        wrf32(zfx.stage+0xe0+4*k, zfx.p[2*i][k]);
        wrf32(zfx.stage+0xec+4*k, zfx.angles[i][k]+(k==1?turn*0.01745329252f:0));
    }
    Sequence_SetPosition(zfx.seq[i],zfx.stage+0xe0);
    Sequence_SetRotation(zfx.seq[i],zfx.stage+0xec);
}
/* The 3DS sequence holds a charging pose in several elemental attacks.
 * Freeze just the user's motion. The sequence clock and all emitters must
 * continue. If the cue falls on the attack start, give the motion time
 * to reach its first action pose. Never freeze neutral or damaged actors. */
static void zfx_hold(int hold)
{
    if ((!zfx.ordinary && zfx.id>=658) || !zfx.motion[0] || !zfx.actor[0]) return;
    const gptr model=zfx.actor[0];
    if (hold && !zfx.held_rate && zfx.frame>=zfx.attack_at+22) {
        const f32 rate=GSmodelGetAnimRate(model);
        if (!isfinite(rate) || rate<=0 || rate>8) return;
        zfx.held_rate=rate;
        GSmodelSetAnimRate(model,0.f);
        if (zfx.log) colo_log("ZFX: %u pose hold at %u, rate %.3f\n",zfx.id,zfx.frame,rate);
    } else if (!hold && zfx.held_rate) {
        GSmodelSetAnimRate(model,zfx.held_rate);
        zfx.held_rate=0;
        if (zfx.log) colo_log("ZFX: %u pose release at %u\n",zfx.id,zfx.frame);
    }
}
static void zfx_actions(void)
{
    int hold=0;
    for (u32 i=0; i<zfx.nactions; i++) {
        const u8* a=zfx.actions+i*16;
        const u32 start=dxh_be16(a), kind=dxh_be32(a+4), w=dxh_be32(a+8), value=dxh_be32(a+12);
        if (start>zfx.frame || w>1 || !zfx.seq[w]) continue;
        if (kind==1 && (!zfx.ordinary || !dmh_off("COLO_MOVES_FX_HIDE"))) zfx.shown[w] = value && (zfx.visible[w] || zfx.id==30507);
        if (kind==3 && !w) hold=!value;
        if (kind==2 && (value==1 || value==2) && (!zfx.motion[w] || (zfx.ordinary && start>zfx.last_motion[w]))) {
            if (zfx.ordinary && (dmh_off("COLO_MOVES_FX_MOTIONS") || (w && zfx.seq[0]==zfx.seq[1]))) continue;
            /* Some ordinary sequences carry several visual reactions
             * per damage calculation. Never add an engine hit. */
            const int section=zfx.ordinary ? mvfx_section(value==2 ? 3 : mv.ukind==1 ? 0 : mv.ukind==2 ? 1 : 2)
                : value==2 ? 8 : ((colo_move_category(gz.move,zfx.type)&255)==PHYSICAL ? 2 : 1);
            if (section<=0 || section>16) continue;
            Sequence_DoAnimation(zfx.seq[w],section);
            zfx.last_motion[w]=start;
            zfx.motion[w]=1;
            if (!w) zfx.attack_at=zfx.frame;
            if (zfx.log) colo_log("ZFX: %u actor %u section %d at %u\n",zfx.id,w,section,zfx.frame);
        }
    }
    if ((zfx.id&~1u)==636 && zfx.frame>=450 && zfx.frame<584 && zfx.visible[1]) {
        zfx.shown[0]=0;
        zfx.shown[1]=1;
    }
    zfx_hold(hold && zfx.frame<zfx.hit);
    for (int i=0;i<2;i++) {
        if (!zfx.seq[i] || (i && zfx.seq[i]==zfx.seq[0])) continue;
        zfx_pose(i,0);
        if (!!rd8(zfx.seq[i]+6) != zfx.shown[i]) Sequence_SetVisibility(zfx.seq[i],zfx.shown[i]);
    }
}
/* Render the current pose on the same pre-update as the game's particle
 * clock. Audio starts once, not on each drawing pass. */
static void zfx_stage_frame(void)
{
    const gptr s=zfx.stage;
    if (zfx.cry && zfx.frame>=zfx.cry) {
        const gptr p = fightOutPokemonGetPokemonPtr(zfx.out[0]);
        if (p) pokemonPlayVoice(p);
        if (zfx.log) colo_log("ZFX: %u cry at frame %u\n",zfx.id,zfx.frame);
        zfx.cry=0;
    }
    if (zfx.dance) zdance_tick((int)zfx.frame);
    else {
        if (!zfx.ordinary || !(mv.flags&1u)) dxh_others(zfx.seq[0],zfx.seq[1],0);
        zfx_actions();
        if (zfx.ordinary && zfx.id==20672) usview_skin_thread(zfx.frame);
        if (zfx.ordinary && zfx.id==20373) usview_skin_chain(zfx.frame);
#if ZDANCE_COMPANION
        if (!zfx.ordinary && zfx.id>=658)
            zfx.guest=zdance_companion(zfx.out[0],(int)zfx.id,(int)zfx.frame,
                                        zfx.home[0],zfx.forward,zfx.unit);
        if (zbody.clip) zdance_draw_pass=zbody_draw;
#endif
        if (zfx.guest!=2 && (!zfx.ordinary || !dmh_off("COLO_MOVES_FX_CAM"))) zfx_camera();
        gmm_keep_drawn(0,zfx.out[0],zfx.out[1]);
    }
    wr32(s,zfx.block);
    wr32(s+4,rd32(zfx.seq[0]+0x34));
    wr32(s+8,zfx.frame);
    wrf32(s+12,zfx.unit);
    zfx_vec(16,zfx.forward);
    for (int i=0;i<7;i++) zfx_vec(0x1c+12*i,zfx.p[i]);
    for (int i=0;i<4;i++) zfx_vec(0xa8+12*i,zfx.home[(i%2)*2+i/2]);
    for (int i=0;i<3;i++) wr32(s+0x90+4*i,zfx.actor[i]);
    colo_zfx_stage(G(s));
}
static void zfx_done(void)
{
    if (zfx.on) {
        zfx.on=0;
        colo_zfx_stage(NULL);
        if (!zfx.ordinary) zaudio_stop();
#if ZDANCE_COMPANION
        zbody_stop();
#endif
        zdance_stop();
        if (!zfx.dance) {
            dxh_others(0,0,1);
            for (int i=0;i<2;i++) {
                if (!zfx.seq[i] || (i && zfx.seq[i]==zfx.seq[0])) continue;
                if (fightOutPokemon_GetSequencePtr(zfx.out[i])!=zfx.seq[i]) continue;
                if (!i && zfx.held_rate && dxh_model_of_seq(zfx.seq[0])==zfx.actor[0]) zfx_hold(0);
                zfx_pose(i,1);
                if (!!rd8(zfx.seq[i]+6) != zfx.visible[i]) Sequence_SetVisibility(zfx.seq[i],zfx.visible[i]);
            }
        }
        colo_log("ZFX: %u %s ends at retrace %u, frame %u/%u, %u draws, %u peak particles, %u peak mesh bytes\n",
            zfx.id,zfx.dance?"buildup":"attack",colo_retrace_count(),zfx.frame,zfx.frames,
            rd32(zfx.stage+0x9c),rd32(zfx.stage+0xa0),rd32(zfx.stage+0xa4));
    }
    if (zfx.owned_hud) dxh_hud(1);
    if (zfx.block) GSmemFree(zfx.block);
    free(zfx.path);
    free(zfx.cameras);
    free(zfx.actions);
    const int ordinary=zfx.ordinary;
    memset(&zfx,0,sizeof zfx);
    if (ordinary && mv.r==MVFX_USUM) mvfx_released(MVFX_USUM);
}
void colo_zfx_clock(u32 steps)
{
    if (!zfx.on || !steps) return;
    zfx.frame+=steps;
    if (zfx.frame>=zfx.frames || fightOutPokemon_GetSequencePtr(zfx.out[0])!=zfx.seq[0] ||
        (zfx.seq[1] && fightOutPokemon_GetSequencePtr(zfx.out[1])!=zfx.seq[1])) {
        zfx_done();
        return;
    }
    zfx_stage_frame();
}
static int zfx_begin_for(int dance, int ordinary)
{
    if (zfx.on || !(ordinary ? mv.user : gz.user) || !zfx_enabled() || (rd32(wsa(A_FLAGS))&0x80)) return 0;
    u32 type=0;
    const u32 id=ordinary ? 20000u+mv.nat : zfx_national(&type);
    if ((!dance || id) && !zfx_row(id)) return 0;
    if (!dance && !id) return 0;
    int signature=0;
    u32 pose=id;
#if ZDANCE_SIGNATURE
    if (dance && id>=658) {
        const ZfxRow* r=zfx_row(10000+id);
        signature=r && r->script==(u32)zdance_signature((int)id);
        if (!signature) pose=0;
    }
#endif
    const ZfxRow* row=zfx_row(dance ? (signature?10000+id:0) : id);
    if (!row) return 0;
    if (ordinary && (row->frames!=mv.frames || row->hit!=mv.hit)) return 0;
    const gptr user=ordinary ? mv.user : gz.user;
    const gptr tgt=ordinary ? mv.tgt : (dance || id==702) ? user : fightTargetGetPtrAsNowFightType(B_DEFENDER,0);
    if (!tgt || (!ordinary && !dance && id!=702 && !landed())) return 0;
    zfx.ordinary=ordinary;
    zfx.id=id; zfx.type=type; zfx.dance=dance;
    zfx.log=ordinary ? mvfx_log() : !!getenv("COLO_ZFX_LOG");
    zfx.stage=zfx_pack.desc;
    memset(G(zfx.stage),0,0x100);
    zfx.out[0]=user; zfx.out[1]=tgt;
    for (int i=0;i<2;i++) {
        gptr seq=zfx.seq[i]=fightOutPokemon_GetSequencePtr(zfx.out[i]);
        gptr model=zfx.actor[i]=dxh_model_of_seq(seq);
        if (!model) goto bad;
        /* Sky Drop hides both battlers in cmd6_sky_drop_up before
         * playing the lift. Show them only for the authored shot and
         * restore that hidden state until the landing script runs. */
        zfx.visible[i]=!!rd8(seq+6);
        zfx.shown[i]=zfx.visible[i] || id==30507;
        Sequence_GetRotation(seq,zfx.stage+0xe0);
        for (int k=0;k<3;k++) zfx.angles[i][k]=rdf32(zfx.stage+0xe0+4*k);
        Sequence_GetPosition(seq,zfx.stage+0xe0);
        for (int k=0;k<3;k++) zfx.p[2*i][k]=zfx.p[2*i+1][k]=rdf32(zfx.stage+0xe0+4*k);
        const f32 lo=colo_model_joint_span(G(model),0), hi=colo_model_joint_span(G(model),1);
        zfx.heights[i]=(hi-lo>0.1f)?hi-lo:10.0f;
        zfx.radius[i]=colo_model_joint_radius(G(model));
        zfx.p[2*i+1][1]=hi>lo?(lo+hi)*0.5f:zfx.p[2*i][1]+5.0f;
    }
    memcpy(zfx.home,zfx.p,sizeof zfx.home);
    zfx.actor[2]=dxh_model_of_seq(dxh_trainer_seq(user));
    const f32 dx=zfx.p[2][0]-zfx.p[0][0], dz=zfx.p[2][2]-zfx.p[0][2];
    const f32 gap=sqrtf(dx*dx+dz*dz);
    zfx.forward[0]=gap>0.01f?dx/gap:(zfx.p[0][0]>0?-1.0f:1.0f);
    zfx.forward[2]=gap>0.01f?dz/gap:0.0f;
    zfx.unit=gap>0.01f?gap/400.0f:0.1f;
    zfx_anchor(zfx.p[0],zfx.forward,zfx.unit);
    zfx_wrist(zfx.p[5]);
    zfx.frames=row->frames;
    zfx.hit=row->hit ? row->hit : row->frames;
    /* Both the GX images and timeline data are contiguous and aligned.
     * No monotonic per-cast allocations in the port's fixed low arena. */
    if (GSmemGetLargestFree() < row->bytes+0x10000 || dxh_heap_free() < row->bytes+0x800000) goto bad;
    zfx.block=GSmemAllocAlign(row->bytes,32);
    if (!zfx.block || !zfx_read(row->off,G(zfx.block),row->bytes) || !zfx_valid(zfx.block,row->bytes)) goto bad;
    zv_prepare(zfx.block,id,dance);
    if (!dance && row->ncam) {
        zfx.cameras=malloc(32*row->ncam);
        if (!zfx_read(row->cam,zfx.cameras,32*row->ncam)) goto bad;
        zfx.ncam=row->ncam;
    }
    if (!dance && row->npath) {
        zfx.path=malloc(32*row->npath);
        if (!zfx_read(row->path,zfx.path,32*row->npath)) goto bad;
    }
    if (!dance && row->nactions) {
        zfx.actions=malloc(16*row->nactions);
        if (!zfx_read(row->actions,zfx.actions,16*row->nactions)) goto bad;
        zfx.nactions=row->nactions;
    }
    if (ordinary || dance) usview_effects(zfx.block);
    /* Let XD finish closing the old HP windows and the announcement.
     * The authored camera, sound and effect tracks then start together.
     * XD may reopen the target's HP display once damage is committed. */
    if (!ordinary) {
        zfx.owned_hud=!dxh_hud_closed;
        dxh_hud(0);
        const u32 close_at=colo_retrace_count();
        for (int i=0; i<100 && colo_retrace_count()-close_at < (dance ? 18u : 34u); i++)
            GSthreadSwitch();
    }
    if (dance) {
        int frames=zdance_start(user,(int)type,(int)pose);
        if (frames<=0 || frames>ZFX_TICKS) goto bad;
        zfx.frames=(u32)frames;
    }
#if ZDANCE_COMPANION
    if (!ordinary && !dance) zbody_begin();
#endif
    zfx.start=colo_retrace_count();
    zfx.on=1;
    /* Chatter and Hyperspace Fury use a live 0x6f cry, like the Z scripts.
     * Ask XD for the current battler's voice at the source cue. */
    if (ordinary) zfx.cry=(id==20448 ? 20 : id==20621 ? 280 : 0);
    else if (!dance) zfx.cry=(id==696 ? 26 : id==702 ? 1446 : 0);
    else if (signature) zfx.cry=(id==702 ? 344 : id==723 ? 720 : 0);
    if (!ordinary) zaudio_start(dance ? -(int)(signature ? id : 1+type-(type>=10)) : (int)id);
    zfx_stage_frame();
    colo_log("ZFX: %u %s starts at retrace %u, SESD %u, %u frames, hit %u, %u camera keys, %u actions, %.3f units/cm, %u heap free\n",
        id,dance?"buildup":"attack",zfx.start,row->script,zfx.frames,zfx.hit,zfx.ncam,zfx.nactions,(double)zfx.unit,dxh_heap_free());
    return 1;
bad:
    if (!dance || zfx.log) colo_log("ZFX: %u %s unavailable (%u bytes, heap %u), preserving XD path\n",id,
         dance?"buildup":"attack",row->bytes,dxh_heap_free());
    zfx_done();
    return 0;
}
static int zfx_begin(int dance) { return zfx_begin_for(dance,0); }
static int mvfx_usum_begin(void) { return zfx_begin_for(0,1); }
static int mvfx_usum_tick(void) { return zfx.on && zfx.ordinary ? (int)zfx.frame : -1; }
static void mvfx_usum_stop(void) { if (zfx.ordinary) zfx_done(); }
static void zfx_wait(int impact)
{
    const u32 until=impact?zfx.hit:zfx.frames;
    u32 idle=0, last=zfx.frame;
    while (zfx.on && zfx.frame<until) {
        GSthreadSwitch();
        if (zfx.frame!=last) { last=zfx.frame; idle=0; }
        else if (++idle>300) {
            colo_log("ZFX: stalled clock, releasing shot at frame %u\n",last);
            zfx_done();
            break;
        }
    }
    if (impact && zfx.on) colo_log("ZFX: %u impact at frame %u, retrace %u\n",zfx.id,zfx.frame,colo_retrace_count());
}
static void zfx_buildup(void)
{
    if (zfx_begin(1)) zfx_wait(0);
}
static void zfx_command(u32 pc)
{
    if (rd8(pc+1)==X6_Z_FINISH) {
        if (zfx.on) zfx_wait(0);
        pc_set(pc+2);
        return;
    }
    const u32 fallback=rd8(pc+2);
    const int played=zfx_begin(0);
    if (played) zfx_wait(!!fallback);
    /* Only s6z_hit carries the two ordinary fallback commands (3 bytes). */
    pc_set(pc+3+(played ? fallback : 0));
}
