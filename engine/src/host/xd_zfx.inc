/* Ultra Sun Z-moves on the XD host. Indexed by the Z move, never the
 * underlying move. Damage, accuracy, terrain, crystals, PP and messages
 * remain the battle script's. The two new script commands bracket damage
 * so the engine applies it at the impact cue, before the exit shot. */
extern void colo_zfx_stage(void* stage);
extern f32 GSmodelGetAnimRate(gptr model);
extern void GSmodelSetAnimRate(gptr model, f32 rate);
extern void Sequence_GetRotation(gptr seq, gptr rot);
extern void Sequence_SetRotation(gptr seq, gptr rot);
extern void Sequence_GetScale(gptr seq, gptr scale);
extern void Sequence_SetScale(gptr seq, gptr scale);
enum { ZFX_MAX_ROWS = 256, ZFX_BLOCK_LIMIT = 64 * 1024 * 1024, ZFX_TICKS = 3600 };
typedef struct {
    u32 id, script, frames, hit, off, bytes, cam, ncam, path, npath, actions, nactions, poses, nposes;
    f32 tall[2];   /* how tall (cm) its tables take the user and the target to be; 0: a row of before pack 6 */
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
    gptr whole[2];               /* the root joint whose flag zfx_whole has set */
    u8 visible[2], shown[2], motion[2];
    u32 attack_at;
    f32 held_rate;
    gptr paced;
    f32 pace_own, pace_fast;
    u8* cameras;
    u8* actions;
    u8* path;
    f32 home[4][3], angles[2][3];
    u32 ncam, nactions;
    f32 p[7][3], forward[3], unit, heights[2], radius[2], zoom, lift;
    /* a row as Ultra Sun plays it (zfx_field, zfx_pose) */
    u8* poses;                   /* 16 floats a tick: size x y z and turn about x and z of the user, of the target; how the camera follows their heights */
    f32 tall[2], roll;           /* (its row's; how far the picture is turned, degrees, clockwise) */
    int field;                   /* the two stand on the move's own field */
    f32 face[2];                 /* two against two: how far each is turned there, to look along the lane */
    u32 back;                    /* the tick from which they stand on their own places again; 0: not before the end */
    u32 opens;                   /* the tick at which its scene begins; till then the battle's own picture stays */
    u32 again;                   /* the tick from which the others are in sight again (a move on oneself); 0: at the end */
    u32 steps;                   /* the ticks to the next picture, as many as to this one */
    f32 post[2][3], scale[2][3]; /* where they really stand, and their own sizes */
    f32 full[2], wide[2];        /* their height and reach as they stood there */
    int films;                   /* whom the picture shows: 0, 1, 2 both, -1 nobody (zfx_shoot) */
    f32 fits[2];                 /* an ordinary move's field: how many times their own size they have on it (zfx_shows); 0: as they are */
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
                       dxh_be32(b+32), dxh_be32(b+36), dxh_be32(b+40), dxh_be32(b+44),
                       dxh_be32(b+48), dxh_be32(b+52), { dxh_bef(b+56), dxh_bef(b+60) } };
        if (row.frames < 2 || row.frames > ZFX_TICKS || row.hit > row.frames ||
            row.bytes < 64 || row.bytes > ZFX_BLOCK_LIMIT || !zfx_span(size, row.off, row.bytes, 1) ||
            row.ncam > ZFX_TICKS + 1 || row.nactions > 8192 ||
            (row.npath && row.npath!=row.frames) || !zfx_span(size,row.path,row.npath,32) ||
            (row.nposes && row.nposes!=row.frames) || !zfx_span(size,row.poses,row.nposes,64) ||
            !(row.tall[0]>=0 && row.tall[0]<5000 && row.tall[1]>=0 && row.tall[1]<5000) || !row.tall[0]!=!row.tall[1] ||
            !zfx_span(size, row.cam, row.ncam, 32) || !zfx_span(size, row.actions, row.nactions, 16)) {
            colo_log("ZFX: skipping invalid index row %u\n", row.id);
            continue;
        }
        zfx_pack.row[zfx_pack.count++] = row;
    }
    if (!zfx_pack.count) goto bad;
    zfx_pack.desc = colo_low_alloc(0x180);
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
            if (rd16(q) >= mats || (rd16(q+2)&0x3fff) >= bones || rd32(q+4)>65535 ||
                !zfx_span(left,rd32(q+8),rd32(q+4),40)) return 0;
            if (rd32(q+12)) {   /* (a whole skin: 16 bytes a vertex, no bone that is not there) */
                if ((rd32(q+12)&3) || !zfx_span(left,rd32(q+12),rd32(q+4),16)) return 0;
                for (u32 k=0; k<rd32(q+4); k++) {
                    const gptr s=part+rd32(q+12)+16*k;
                    for (u32 e=0; e<4; e++) if (rd8(s+12+e) && rd8(s+8+e)>=bones) return 0;
                }
                const gptr m = part+rd32(part+52)+256*rd16(q);
                if (rd8(m+0xF4)>6 || (rd8(m+0xF4) && !zfx_span(left,rd32(m+0xF0),3,256)) || (rd8(m+0xF4)==5 && rd8(m+10)<3)) return 0;
            }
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
    for (u32 i=0; i<2*rd32(q+16); i++) {   /* (each, then what its particles bear: a record of its own behind all else) */
        gptr em=q+rd32(q+20)+1024*(i>>1);
        if (i&1) {
            const u32 kid=rd32(em+0x3fc);
            if (!kid) continue;
            if ((kid&31) || !zfx_span(bytes,kid,1,1024)) return 0;
            em=q+kid;
        }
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
#include "xd_zcam.inc"
static void zfx_view(const f32* eye, const f32* at, f32 vfov)
{
    if (!zfx.stage || !isfinite(vfov)) return;
    for (int k=0; k<3; k++) if (!isfinite(eye[k]) || !isfinite(at[k])) return;
    arena_shot(eye,zfx.home[0][1]);
    zfx_vec(0x70,eye);
    zfx_vec(0x7c,at);
    wrf32(zfx.stage+0x88,fminf(100.0f,fmaxf(4.0f,vfov)));
    for (int k=0;k<7;k++) arena.rest[k]=rdf32(zfx.stage+0x70+4*k);
    wr32(zfx.stage+0x8c,1);
    wrf32(zfx.stage+0xd8,1);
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
#include "xd_zglow.inc"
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
#if __has_include("move_camera_usum.inc")
#include "move_camera_usum.inc"
#else
static f32 mvu_view(f32* eye, f32* at, f32* fov, int* cut) { (void)eye; (void)at; (void)fov; (void)cut; return 0; }
#endif
#include "xd_zshot.inc"
f32 colo_zfx_roll(void) { return zfx.on ? zfx.roll : 0; }   /* how far the picture is turned, degrees, clockwise (host/move_camera.inc) */
/* the shot as it is taken; low: how near to the floor its eye may come; pair: it is fitted round the two */
static void zfx_shoot(f32* eye, f32* at, f32 fov, f32 low, int pair)
{
    const f32 floor=zfx.home[0][1];
    f32 d[3], dist=0;
    for (int k=0;k<3;k++) { d[k]=eye[k]-at[k]; dist+=d[k]*d[k]; }
    for (int k=0;k<3;k++) d[k]/=fmaxf(.001f,sqrtf(dist));
    eye[1]=fmaxf(floor+low,eye[1]);
    const f32* who=NULL;   /* (the one the shot shows: nearest its line of sight) */
    f32 one[5];
    f32 off=1;
    for (int i=0;i<2;i++) {
        f32 p[3];
        zfx_place(i,p);
        const f32 x=eye[0]-p[0], y=eye[1]-p[1], z=eye[2]-p[2], along=x*d[0]+y*d[1]+z*d[2];
        const f32 miss=(x*x+y*y+z*z)/(along*along)-1;
        if (zfx.shown[i] && along>0 && miss<off) { off=miss; who=zfx.p[2*i+1]; memcpy(one,p,sizeof p); one[3]=zfx.heights[i]; one[4]=zfx.radius[i];
            if (zfx.ordinary) { one[3]=fmaxf(one[3],zfx.full[i]); one[4]=fmaxf(one[4],zfx.wide[i]); } }
    }
    const f32 lens=arena_step_in(eye,at,floor,&fov,arena_shows(zfx.block,zfx.frame),pair || !who ? NULL : one,NULL);
    zfx.films=pair ? 2 : who ? who!=zfx.p[1] : -1;
    zfx_view(eye,at,fov);
    wrf32(zfx.stage+0xd8,lens);
    for (int i=0;i<2;i++) if (zfx.shown[i]) arena_body(zfx.p[2*i+1],zfx.radius[i]);
    /* (one so large that the eye of a shot of the other stands in its body is not drawn: zfx_actions has it back) */
    for (int i=0;i<2;i++)
        if (zfx.shown[i] && who && who!=zfx.p[2*i+1] && zfx.seq[0]!=zfx.seq[1] && colo_model_holds(zfx.actor[i],eye))
            Sequence_SetVisibility(zfx.seq[i],0);
}
/* USUM shots sampled at 60 Hz in the attack's coordinate frame.
 * Fit each shot to live model bounds. */
static void zfx_camera(void)
{
    const u32 f=zfx.frame;
    if (f<zfx.opens) return;
    const f32 *a=zfx.forward;
    f32 eye[3], at[3], fov;
    static u32 start, last;   /* (the attack and the tick of the picture before) */
    int cut=!f || start!=zfx.start;
    if (cut) { start=zfx.start; last=f; }
    const int exact=zfx.tall[0]>0;   /* (a row as Ultra Sun plays it: xd_zshot.inc) */
    /* (a move that strikes all leaves the others in sight, but no trainer before the lens: zfx_done has them back) */
    if (zfx.ordinary && (mv.flags&1u)) mvpose_trainers();
    if (zfx.ncam) {
        const u8* key = zfx.cameras + 32*(f < zfx.ncam ? f : zfx.ncam-1);
        cut|=dxh_be16(key+2)&1;
        /* (a slow machine goes over ticks: a cut on one of them counts at the next) */
        for (u32 k=last+1; k<f && k<zfx.ncam; k++) cut|=dxh_be16(zfx.cameras+32*k+2)&1;
        last=f;
        zfx.roll=exact ? -(f32)(s16)(dxh_be16(key+2)&0xFFFE)/180.f : 0;
        zfx_world(eye,key+4);
        zfx_world(at,key+16);
        fov = dxh_bef(key+28);
        if (fov < 5 || fov > 105 || !isfinite(fov)) fov=39;
        for (int k=0;k<3;k++) if (!isfinite(at[k]) || !isfinite(eye[k])) return;
        if (zfx.field) {
            /* (an ordinary move begins and often ends in the view of both: fitted round the two here too, with its glides) */
            f32 e[3], a[3], lens=fov;
            memcpy(e,eye,sizeof e); memcpy(a,at,sizeof a);
            const f32 pair=zfx.ordinary ? mvu_view(e,a,&lens,&cut) : 0;
            if (pair<=0) { memcpy(eye,e,sizeof e); memcpy(at,a,sizeof a); fov=lens; }
            zshot_field(eye,at,fov,cut);
            for (int k=0;k<3;k++) { eye[k]+=pair*(e[k]-eye[k]); at[k]+=pair*(a[k]-at[k]); }
            fov+=pair*(lens-fov);
            zfx_shoot(eye,at,fov,6*zfx.unit,pair>.5f);
            return;
        }
    } else {
        /* Scripts lacking a camera use a side dolly through the hit. */
        f32 t = (f32)f/zfx.frames;
        for (int k=0;k<3;k++) at[k] = 0.5f*(zfx.p[1][k]+zfx.p[3][k]);
        eye[0] = at[0]+zfx.unit*(a[2]*435.0f+(t-0.5f)*a[0]*140.0f);
        eye[1] = at[1]+zfx.unit*(68.0f+42.0f*t);
        eye[2] = at[2]+zfx.unit*(-a[0]*435.0f+(t-0.5f)*a[2]*140.0f);
        fov=48.0f;
    }
    if (!exact) zv_shot(eye,at,&fov,&cut);
    f32 d[3], pair[7], both=0, free=1;
    if ((zfx.ordinary || zfx.back) && zfx.ncam && !usview_own()) {
        /* Ultra Sun's own view of both is fitted round the two as they stand (move_camera_usum.inc), with the glides out
         * of it and into it; the other wide shots are seen from nearer (usview_near). `free`: how far the shot has left
         * the fitted view, and with it how much of the fitting to one Pokemon below holds. */
        f32 e[3], a[3];
        const f32 lens=fov;
        memcpy(e,eye,sizeof e); memcpy(a,at,sizeof a);
        free=1-mvu_view(eye,at,&fov,&cut);
        if (!dmh_off("COLO_USUM_CAM_NEAR")) both=mvu_past ? usview_near(eye,at,fov,cut,free,pair,pair+3,pair+6)   /* (not what its glide has at this tick: two pictures of Judgment stood askew) */
                      : usview_near(e,a,lens,cut,free,pair,pair+3,pair+6);
    }
    if (exact) {
        f32 by[3], e[3], a[3];
        zshot_rise(by,-1,1,f);
        for (int k=0;k<3;k++) { e[k]=eye[k]+by[k]; a[k]=at[k]+by[k]; }
        zshot_begin(e,a,fov,cut);
        zshot_rise(by,-1,0,f);
        for (int k=0;k<3;k++) { eye[k]+=by[k]; at[k]+=by[k]; }
    }
    for (int k=0;k<3;k++) d[k]=eye[k]-at[k];
    f32 dist = sqrtf(d[0]*d[0]+d[1]*d[1]+d[2]*d[2]);
    if (dist < 0.05f || fabsf(d[0])+fabsf(d[2]) < 0.01f) return;
    for (int k=0;k<3;k++) d[k]/=dist;
    /* Camera keys use a nominal 150 cm actor. For a shot on a single
     * battler, retain the original direction and vertical field while
     * following its measured center. Ease between sizes except at cuts.
     * Broad wings, a giant target, two-shots and empty VFX plates keep
     * their view. No apparent change to either battler's battle scale. */
    f32 zoom=1, lift=0, near=0, alone=0;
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
        /* (110: where the weight below ends, so nothing jumps when the script shows the other one again) */
        if (dist2[near]<(exact?110*110:75*75) && (zfx.seq[0]==zfx.seq[1] || dist2[!near]>110*110)) focus=near;
        else if (exact && zfx.seq[0]==zfx.seq[1]) focus=0;   /* (only this one to show, wherever the camera looks) */
    }
    if (zfx.ncam && !zfx.guest && focus>=0 && (zfx.id!=702 || f<220)) {
        const int i=focus;
        const f32 *base=zfx.p[2*i], tall=(exact?zfx.tall[i]:150)*zfx.unit;
        f32 delta=zfx.p[2*i+1][1]-(base[1]+.5f*tall), aims=1;
        if (exact) {   /* (some of that way the script's shot has gone with him) */
            f32 by[3];
            zshot_rise(by,i,0,f);
            /* (as high as he really is: where the script shrinks or tilts him, its own shot does not follow. And a shot of
             * his feet, or of the ground under him, stays there: Dark Void looked under the floor) */
            delta=zfx.home[2*i+1][1]-zfx.home[2*i][1]-.5f*tall;
            delta=delta>0 ? fmaxf(0,delta-by[1]) : fminf(0,delta-by[1]);
            aims=fmaxf(0,fminf(1,(at[1]-by[1]-fmaxf(base[1],zfx.home[2*i][1]))/(.5f*tall)));
        }
        const f32 dx=at[0]-base[0], dz=at[2]-base[2];
        const f32 diff=sqrtf(dx*dx+dz*dz)/zfx.unit;
        const f32 weight=fmaxf(0,fminf(1,(110-diff)/60));
        const f32 size=(exact ? fmaxf(zfx.full[i],1.25f*zfx.wide[i]) : fmaxf(zfx.heights[i],1.25f*zfx.radius[i]))/tall;
        const f32 small=fmaxf(0,fminf(1,1-size));
        /* (a shot from so far that a body is a third of it is made for the effect around it, and keeps out of that) */
        const f32 fills=fmaxf(0,fminf(1,(75*zfx.unit/(dist*tanf(.008726646f*fov))-.3f)*5));
        if (zfx.id!=702) zoom-=(zfx.ordinary?.5f*small+.7f*fmaxf(0,small-.8f):.38f*small)*weight*fills*free;
        /* (in a close shot of him he stands where the script has its actor, however small he is) */
        const f32 most=(48+27*fills)*zfx.unit;
        lift=(.76f+.24f*fills)*weight*free*aims*fmaxf(-most,fminf(most,delta));
        if (exact) {   /* (his shot no longer where it leaves him: along the lane, or up into the sky) */
            const f32 off=(at[1]+lift-zfx.home[2*i+1][1])/zfx.unit;
            near=free*fmaxf(0,fminf(1,(110-sqrtf(diff*diff+off*off))/60));
            if (zfx.shown[0]!=zfx.shown[1] || zfx.seq[0]==zfx.seq[1]) alone=free*zshot_whole(i);
            zoom=1-(.5f*small+.7f*fmaxf(0,small-.8f))*near*fills;
            if (zoom<.99f) {
                f32 e[3], a[3];
                for (int k=0;k<3;k++) { a[k]=at[k]+(k==1?lift:0); e[k]=a[k]+dist*d[k]; }
                zoom=zshot_room(e,a,fov,lift,i,zoom);
            }
        }
    }
    const f32 gain=cut?1.0f:.18f;
    zfx.zoom+=(zoom-zfx.zoom)*gain;
    zfx.lift+=(lift-zfx.lift)*gain;
    at[1]+=zfx.lift;
    zoom=zfx.zoom;
    if (near>0) zoom=fmaxf(zoom,zshot_least(at,d,dist,fov,focus,&near));
    dist*=zoom;
    near=fmaxf(near,alone);
    if (exact) zshot_one(at,d,dist,fov,zoom,near>0?focus:-1,near,free,cut);
    if (zfx.ordinary) usview_frame(at,d,&dist);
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
    if (exact) {
        for (int k=0;k<3;k++) eye[k]=at[k]+d[k]*dist;
        dist*=1+free*(zshot_back(eye,at,fov)-1);
        zshot.frame=f;
    }
    for (int i=0; i<2 && !exact; i++) {
        const f32* p=zfx.p[2*i+1];
        const f32 x=p[0]-at[0], y=p[1]-at[1], z=p[2]-at[2];
        if (!zfx.shown[i]) continue;
        /* Actor centers can pass between the eye and its authored focal
         * plane on a leap. Project the offset and the actor's bounds in
         * view space before choosing the minimum unobstructed distance. */
        const f32 off=sqrtf(x*x+z*z);
        /* (a move on oneself has only this one to show, also when it is filmed with the field before him: then all of
         * him as he is drawn, which is wider than his joints) */
        const int self=zfx.ordinary && zfx.seq[0]==zfx.seq[1];
        const f32 reach=self ? 240 : 135;
        const f32 weight=fminf(1,fmaxf(0,(reach*zfx.unit-off)/(50*zfx.unit)));
        if (weight<=0) continue;
        const f32 horiz=sqrtf(d[0]*d[0]+d[2]*d[2]);
        const f32 along=x*d[0]+y*d[1]+z*d[2];
        const f32 up=fabsf(y-along*d[1])/horiz;
        const f32 side=fabsf(x*d[2]-z*d[0])/horiz;
        const f32 radius=fmaxf(.43f*zfx.heights[i],zfx.radius[i]);
        const f32 half=fmaxf(.61f*zfx.heights[i],.80f*radius*fabsf(d[1]));
        f32 pad=fmaxf(up+half,.75f*(side+radius));
        if (self && usnear.start==zfx.start) pad=fmaxf(pad,.78f*(side+(fabsf(d[2])*usnear.x[i]+fabsf(d[0])*usnear.z[i])/horiz));
        const f32 want=along+pad/tanf(.008726646f*fov);
        if (dist < want) dist+=free*weight*(want-dist);
    }
    /* The eye keeps the script's distance and lens. A wall in between
     * is the arena's to leave out (xd_zcam.inc). */
    for (int k=0;k<3;k++) eye[k]=at[k]+d[k]*dist;
    if (both>0) {
        if (exact) zshot_both(pair,cut);
        for (int k=0;k<3;k++) { eye[k]+=both*(pair[k]-eye[k]); at[k]+=both*(pair[k+3]-at[k]); }
        fov+=both*(pair[6]-fov);
    }
    zfx_shoot(eye,at,fov,2,free<.5f);
}
#include "xd_zsize.inc"
/* An ordinary move as Ultra Sun plays it is made for the same field as the Z-Moves, and is shown on it. Played where the two stand, its centimetre was
 * as long as their distance made it, and its effects were two to five times too large for them. Not one that strikes all, two against two: the others
 * stand there then. Not Sky Drop's lift: its ball goes up to our ceiling, and the picture after it (mvu_ball).
 * COLO_ZFX_FIELD=0: where the two stand, as before; 2: on the field, but as large as they are (both for comparing) */
static int zfx_own(void)
{
    static int way=-1;
    if (way<0) way=getenv("COLO_ZFX_FIELD") ? atoi(getenv("COLO_ZFX_FIELD")) : 1;
    return zfx.id==30507 || ((mv.flags&1u) && g6_is_doubles()) ? 0 : way;
}
/* How large Ultra Sun shows a Pokemon: not as it is. Next to a Snorlax a Pikachu would be a speck, so its battle makes the small ones larger and the
 * large ones smaller (height^.57, in metres, or a height of the model's own), and all that a move does, its effects, ways and cameras, is made for
 * bodies of those sizes. XD's stand as large as they are; on such a move's field they take the size of the 3DS for as long as it plays. */
static f32 zfx_shows(int i)
{
    const u32 dex=g6m_national(zfx.out[i]);
    const f32 high=12.5f*zfx.full[i];       /* (cm; the joints end within a body, at .8 of it) */
    if (!zfx.actor[i] || colo_dynamax_giant_weight(zfx.actor[i])>.5f) return 1;
    if (dex>=sizeof zfx_sizes/sizeof*zfx_sizes || !zfx_sizes[dex].high) return fmaxf(.2f,fminf(2.2f,powf(.01f*high,-.43f)));
    const f32 more=high/zfx_sizes[dex].high;          /* (a look of another size, or a body that XD has much smaller) */
    return .001f*zfx_sizes[dex].part*(more<.6f ? fminf(2,.6f/more) : more>1.6f ? 1.6f/more : 1);
}
/* A Z-Move is filmed on a field of its own: its script puts the two 400 cm apart, and its cameras, boards and beams are
 * made for bodies of about 150 cm there. XD's stand two to five times as far apart for their size, and in those shots
 * they were specks inside effects many times their size. So the two stand on a field of the script's proportions, about
 * the middle of their own, for as long as it plays; the cuts at its beginning and end hide the way there and back
 * (zfx_pose). A tenth of a unit a cm, the measure of the trainers and of Mega Evolution; a signature move is made for one
 * Pokemon, whose own size gives it. Bodies far larger or smaller than any it was made for bring the measure with them. */
static void zfx_field(int signature, f32 gap)
{
    f32 u=.1f, most=0;
    const int shows=zfx.ordinary && zfx_own()==1;
    for (int i=0;i<2 && shows;i++) {
        const f32 s=zfx.fits[i]=zfx_shows(i);
        zfx.heights[i]=zfx.full[i]*=s; zfx.radius[i]=zfx.wide[i]*=s;
        zfx.p[2*i+1][1]=zfx.home[2*i+1][1]=zfx.home[2*i][1]+s*(zfx.home[2*i+1][1]-zfx.home[2*i][1]);
    }
    for (int i=0;i<2;i++) most=fmaxf(most,fmaxf(zfx.heights[i],1.25f*zfx.radius[i]));
    if (signature) {
        /* (how high he stands is no measure of him: a seal lies down, a Raichu lifts its tail. The looks are made a tenth of
         * a unit a cm, times the size they are drawn with) */
        const gptr m=zfx.actor[0], root=m?rd32(m+((rd32(m)&0x80u)?0x14:0xc)):0;
        const f32 high=zfx.heights[0]/zfx.tall[0];
        u=root?.1f*rdf32(root+0x30):high;
        if (!(u>.4f*high && u<2.5f*high)) u=high;
        u=fmaxf(most/900.f,u);
    } else u=fmaxf(most/260.f,shows ? u : fminf(u,most/90.f));
    if (gap>.01f) u=fminf(u,gap/400.f);
    zfx.unit=u;
    zfx.field=1;
    if (signature) zfx.tall[0]=zfx.heights[0]/u;   /* (as high as he stands there) */
    if (gap<=.01f) return;   /* (a move on oneself: he stays where he stands) */
    for (int k=0;k<3;k+=2) {
        const f32 middle=.5f*(zfx.home[0][k]+zfx.home[2][k]);
        for (int i=0;i<4;i++) zfx.p[i][k]=zfx.home[i][k]=middle+(i<2?-200.f:200.f)*u*zfx.forward[k];
    }
    /* Two against two everybody looks straight across the battle's field, and the one attacked may stand diagonally opposite. On
     * this field the two face one another, as the script's cameras, turns and beams take them. */
    for (int i=0;i<2 && g6_is_doubles();i++)
        zfx.face[i]=remainderf(atan2f(zfx.forward[0],zfx.forward[2])+(i?3.14159265f:0)-zfx.angles[i][1],6.2831853f);
}
/* Three scripts (719 724 727) end with a shot that began on their own stage: the arena, let in again under it, is not where
 * that camera or its two actors stand. From there on it is the battle's own view, as with the others. */
static void zfx_give_back(int last)
{
    static const f32 view[7]={460,214,-94, 0,67,209, 47};
    u32 k=zfx.frames;
    while (k>1 && arena_shows(zfx.block,k-1)>0) k--;
    if (k<=(u32)last+1 || k>=zfx.ncam) return;
    zfx.back=k;
    for (;k<zfx.ncam;k++) {
        u8* key=zfx.cameras+32*k;
        key[2]=0; key[3]=k==zfx.back;
        for (int i=0;i<7;i++) {
            u32 v;
            memcpy(&v,&view[i],4);
            for (int b=0;b<4;b++) key[4+4*i+b]=(u8)(v>>(24-8*b));
        }
    }
}
static void zfx_pose(int i, int reset);
/* From the cut on at which its script gives the picture back to the battle (zfx.back), the two stand on their own places
 * again, and the picture is the one of both that the ordinary moves have. */
static void zfx_leave(void)
{
    const f32 dx=zfx.post[1][0]-zfx.post[0][0], dz=zfx.post[1][2]-zfx.post[0][2], gap=sqrtf(dx*dx+dz*dz);
    for (int i=0;i<2;i++) zfx_pose(i,1);
    /* (two against two they looked straight over the field again there, up to 37 degrees past one another, with the blow still to be seen on the one of them.
     * Now they face one another till the battle's next shot, which comes a moment after the script's end: that end alone is no cut. COLO_ZFX_FACE=0: as before) */
    if (!dmh_off("COLO_ZFX_FACE") && zfx.seq[1]) face_hold(zfx.out[0],zfx.out[1]);
    zfx.field=0;
    zfx.unit=gap>.01f ? gap/400 : .1f;   /* (as at the start: a move on oneself has no gap) */
    for (int i=0;i<4;i++) for (int k=0;k<3;k+=2) zfx.p[i][k]=zfx.home[i][k]=zfx.post[i/2][k];
    zfx_anchor(zfx.p[0],zfx.forward,zfx.unit);
}
/* The turn of a body that the script tilts: said there about the field's own axes, x y z in radians, the last about z
 * (0x06); lane: the way the user looks, own: how far this one faces past the way the script has him face at home.
 * up: where his head is from his feet. */
static void zfx_tilt(f32* angle, f32* up, f32 x, f32 y, f32 z, f32 lane, f32 own)
{
    const f32 cx=cosf(x),sx=sinf(x),cy=cosf(y),sy=sinf(y),cz=cosf(z),sz=sinf(z),cl=cosf(lane),sl=sinf(lane),co=cosf(own),so=sinf(own);
    const f32 r[3][3]={{cy*cz,sx*sy*cz-cx*sz,cx*sy*cz+sx*sz},{cy*sz,sx*sy*sz+cx*cz,cx*sy*sz-sx*cz},{-sy,sx*cy,cx*cy}};
    f32 a[3][3], m[3][3];
    for (int j=0;j<3;j++) { a[0][j]=cl*r[0][j]+sl*r[2][j]; a[1][j]=r[1][j]; a[2][j]=cl*r[2][j]-sl*r[0][j]; }
    for (int i=0;i<3;i++) { m[i][0]=co*a[i][0]-so*a[i][2]; m[i][1]=a[i][1]; m[i][2]=so*a[i][0]+co*a[i][2]; }
    angle[0]=atan2f(m[2][1],m[2][2]);
    angle[1]=asinf(fmaxf(-1,fminf(1,-m[2][0])));
    angle[2]=atan2f(m[1][0],m[0][0]);
    for (int k=0;k<3;k++) up[k]=m[k][1];
}
/* A size that is not the same along x, y and z. The game hands a joint's size on, and every joint below lays it along its
 * OWN axes (HSD_JObjMakeMatrix, jobj->scl); most bones have their x along the bone, so a body that a script makes narrow
 * came out low, a tall one wide. A root that keeps its size in its matrix alone (flag 8, JOBJ_CLASSICAL_SCALE) gives the
 * body the script's size as a whole, as the 3DS does. The same size along all three looks alike either way. */
static void zfx_whole(int i, int on)
{
    const gptr model=zfx.actor[i];
    if (!model || dxh_model_of_seq(zfx.seq[i])!=model) return;
    const gptr root=rd32(model+((rd32(model)&0x80u)?0x14:0xc));
    if (!root) return;
    const u32 flags=rd32(root+0x14);
    if (on && !(flags&8u)) { wr32(root+0x14,flags|8u); zfx.whole[i]=root; }
    else if (!on && zfx.whole[i]==root) { wr32(root+0x14,flags&~8u); zfx.whole[i]=0; }
}
/* Motion tracks are displacement and yaw relative to the original battle
 * grid for both actors. Static effect nodes and camera are still relative
 * to that grid. Never compound last frame's motion into the next.
 * Rows from pack 6 on also say how large and how tilted the script has them. */
static int mvd_us_turns;                /* two against two: this one's script turns somebody to the other (move_doubles_usum.inc) */
static f32 mvd_usum_look(int i);
static void zfx_pose(int i, int reset)
{
    if (!zfx.seq[i] || (i && zfx.seq[1]==zfx.seq[0]) || (!zfx.path && !zfx.poses && !zfx.field && !mvd_us_turns)) return;
    const u8* p=zfx.path && !reset ? zfx.path+32*zfx.frame+16*i : NULL;
    const u8* q=zfx.poses && !reset ? zfx.poses+64*zfx.frame+20*i : NULL;
    const f32 x=p?dxh_bef(p):0, z=p?dxh_bef(p+8):0;
    f32 y=p?dxh_bef(p+4):0;
    if (zfx.tall[0]>0) {
        /* (as the script has it) */
    } else if (!reset && zfx.ordinary && zfx.id==20507 && i==1 && zfx.frame<52) {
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
    const f32 turn=p?dxh_bef(p+12):0;
    const f32* a=zfx.forward;
    const f32 offset[3] = { (x*a[2]+z*a[0])*zfx.unit, y*zfx.unit, (z*a[2]-x*a[0])*zfx.unit };
    if (!isfinite(turn) || fabsf(turn)>36000) return;
    for (int k=0; k<3; k++) if (!isfinite(offset[k]) || fabsf(offset[k])>10000) return;
    f32 size[3]={1,1,1}, tilt[2]={0,0}, up[3]={0,1,0}, angle[3];
    if (q) {
        for (int k=0;k<3;k++) size[k]=dxh_bef(q+4*k);
        for (int k=0;k<2;k++) tilt[k]=dxh_bef(q+12+4*k);
        for (int k=0;k<3;k++) if (!(fabsf(size[k])<100)) return;
        if (!(fabsf(tilt[0])<36000 && fabsf(tilt[1])<36000)) return;
        zfx.heights[i]=zfx.full[i]*fmaxf(.01f,fabsf(size[1]));
        zfx.radius[i]=zfx.wide[i]*fmaxf(.01f,fmaxf(fabsf(size[0]),fabsf(size[2])));
    }
    const f32 stands=zfx.angles[i][1]+(reset ? face_held(zfx.out[i]) : zfx.field ? zfx.face[i] : mvd_us_turns ? mvd_usum_look(i) : 0);
    for (int k=0;k<3;k++) angle[k]=k==1 ? stands+turn*0.01745329252f : zfx.angles[i][k];
    if (fabsf(tilt[0])>.01f || fabsf(tilt[1])>.01f) {
        const f32 lane=atan2f(a[0],a[2]), home=i?3.14159265f:0;
        zfx_tilt(angle,up,tilt[0]*0.01745329252f,home+turn*0.01745329252f,tilt[1]*0.01745329252f,lane,stands-home-lane);
    }
    const f32 middle=(zfx.home[2*i+1][1]-zfx.home[2*i][1])*size[1];
    for (int k=0; k<3; k++) {
        zfx.p[2*i][k]=zfx.home[2*i][k]+offset[k];
        zfx.p[2*i+1][k]=q ? zfx.p[2*i][k]+middle*up[k] : zfx.home[2*i+1][k]+offset[k];
        wrf32(zfx.stage+0xe0+4*k, reset && zfx.field ? zfx.post[i][k] : zfx.p[2*i][k]);
        wrf32(zfx.stage+0xec+4*k, angle[k]);
    }
    Sequence_SetPosition(zfx.seq[i],zfx.stage+0xe0);
    Sequence_SetRotation(zfx.seq[i],zfx.stage+0xec);
    if (zfx.poses || zfx.fits[i]>0) {
        const f32 shows=!reset && zfx.fits[i]>0 ? zfx.fits[i] : 1;
        if (zfx.poses) zfx_whole(i,!reset);
        for (int k=0;k<3;k++) wrf32(zfx.stage+0xe0+4*k,zfx.scale[i][k]*shows*size[k]);
        Sequence_SetScale(zfx.seq[i],zfx.stage+0xe0);
    }
}
#include "move_doubles_usum.inc"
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
/* A touching blow lands when the target is seen to take it (host/move_timing.inc): these sequences start the motion
 * themselves, so only its speed gives, and only a little. */
static void zfx_pace(u32 start,int section)
{
    zfx.paced=0;
    if (!zfx.ordinary || mv.ukind!=1 || dmh_off("COLO_MOVES_FX_TIMING") || !zfx.actor[0] || !mvtime_touches(mv.nat)) return;
    const f32 blow=mvtime_blow(rd32(zfx.seq[0]+0x9C),section), own=GSmodelGetAnimRate(zfx.actor[0]);
    u32 struck=0;
    for (u32 i=0; i<zfx.nactions; i++) {
        const u8* a=zfx.actions+i*16;
        const u32 at=dxh_be16(a);
        if (dxh_be32(a+4)==2 && dxh_be32(a+8)==1 && dxh_be32(a+12)==2 && at>start && (!struck || at<struck)) struck=at;
    }
    if (!(blow>0.f) || !struck || !isfinite(own) || own<=0.f) return;
    const f32 k=mvpose_clamp(blow/(f32)(struck-start),.8f,1.8f);
    if (fabsf(k-1.f)<.02f) return;
    zfx.paced=zfx.actor[0]; zfx.pace_own=own; zfx.pace_fast=own*k;
    GSmodelSetAnimRate(zfx.paced,zfx.pace_fast);
    if (zfx.log) colo_log("ZFX: %u blow at tick %.0f of its motion, %u ticks to land it: speed %.2f\n",zfx.id,(double)blow,struck-start,(double)k);
}
static void zfx_pace_end(void)
{
    if (zfx.paced && dxh_model_of_seq(zfx.seq[0])==zfx.paced) {
        if (fabsf(GSmodelGetAnimRate(zfx.paced)-zfx.pace_fast)<1.e-4f) GSmodelSetAnimRate(zfx.paced,zfx.pace_own);
        if (fabsf(zfx.held_rate-zfx.pace_fast)<1.e-4f) zfx.held_rate=zfx.pace_own;   /* (the pose is held) */
    }
    zfx.paced=0;
}
/* The model's pass settles whom a picture holds before the tick of an attack moves its camera (GSmodel.cpp
 * _modelPreUpdate): whoever has his flag, and stands in the view of the picture before. So a cut to another showed one
 * picture without him, and one that hides somebody one with him. Now the flag is set for the next picture, and none of
 * these is left out for the old view. */
extern void GSmodelSetBoundCheck(gptr model, u8 enable);
static void zfx_ready(int on)
{
    for (int i=0;i<3;i++) {
        const gptr model=dxh_model_of_seq(i<2 ? zfx.seq[i] : dxh_trainer_seq(zfx.out[0]));
        if (model && model==zfx.actor[i]) GSmodelSetBoundCheck(model,!on);
    }
}
static int zfx_home(u32 f) { return f<zfx.opens || (zfx.back && f>=zfx.back); }   /* (the battle's own picture) */
static int zfx_sight(int i, u32 f)   /* whether one of the two is in sight at a tick */
{
    int on=zfx.visible[i] || zfx.id==30507;
    if (zfx_home(f)) return zfx.visible[i];
    for (u32 k=0; k<zfx.nactions && (!zfx.ordinary || !dmh_off("COLO_MOVES_FX_HIDE")); k++) {
        const u8* a=zfx.actions+k*16;
        if (dxh_be16(a)<=f && dxh_be32(a+4)==1 && dxh_be32(a+8)==(u32)i) on=dxh_be32(a+12) && (zfx.visible[i] || zfx.id==30507);
    }
    return on;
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
            const int section=zfx.ordinary ? mvfx_varied(rd32(zfx.seq[w]+0x9C),value==2 ? 3 : mv.ukind==1 ? 0 : mv.ukind==2 ? 1 : 2,mv.nat)
                : value==2 ? 8 : dmh_off("COLO_MOVES_FX_PICKS") ? ((colo_move_category(gz.move,zfx.type)&255)==PHYSICAL ? 2 : 1)
                : mvfx_varied(rd32(zfx.seq[w]+0x9C),(colo_move_category(gz.move,zfx.type)&255)==PHYSICAL ? 0 : 1,0);      /* (of two, the one that looks at the target) */
            if (section<=0 || section>16) continue;
            Sequence_DoAnimation(zfx.seq[w],section);
            if (w && zfx.ordinary && value==2) mvflinch_new(zfx.seq[w],section);          /* (felt once, and over: host/move_motion.inc) */
            if (w && zfx.ordinary) mvd_usum_feel(section);
            if (!w && value==1 && !(zfx.ordinary && mvtime_usum_starts((int)start,zfx.actor[0]))) zfx_pace(start,section);
            else if (w && zfx.paced) zfx_pace_end();
            zfx.last_motion[w]=start;
            zfx.motion[w]=1;
            if (!w) zfx.attack_at=zfx.frame;
            if (zfx.log) colo_log("ZFX: %u actor %u section %d at %u\n",zfx.id,w,section,zfx.frame);
        }
    }
    if (zfx.ordinary) mvtime_drive((int)zfx.frame);
    if ((zfx.id&~1u)==636 && !(zfx.tall[0]>0) && zfx.frame>=450 && zfx.frame<584 && zfx.visible[1]) {
        zfx.shown[0]=0;
        zfx.shown[1]=1;
    }
    /* (before its scene and from the cut back on it is the battle's own picture: both stand in it, as they are and on their
     * places. Some scripts leave one out of sight at the end, and some put them back only a step later: the view of both was
     * fitted to that) */
    const int home=zfx_home(zfx.frame);
    for (int i=0;i<2 && home;i++) { zfx.shown[i]=zfx.visible[i]; zfx.heights[i]=zfx.full[i]; zfx.radius[i]=zfx.wide[i]; }
    zfx_hold(hold && zfx.frame<zfx.hit);
    /* (a status move is over with the next picture and shows neither, a cube stands for its user: back in the first one without it) */
    const int alone=zfx.ordinary && mv.hit+3>=(s32)mv.frames && (s32)(zfx.frame+zfx.steps)+mve.ahead>=mve.from && (zfx.seq[0]==zfx.seq[1] || !(zfx.shown[0]|zfx.shown[1]));
    for (int i=0;i<2;i++) {
        if (!zfx.seq[i] || (i && zfx.seq[i]==zfx.seq[0])) continue;
        zfx_pose(i,home);
        const int on=alone ? zfx.visible[i] : zfx.shown[i]==zfx_sight(i,zfx.frame) ? zfx_sight(i,zfx.frame+zfx.steps) : zfx.shown[i];
        if (!!rd8(zfx.seq[i]+6) != on) Sequence_SetVisibility(zfx.seq[i],on);
    }
    mvd_usum_actors(0);
}
/* A move on oneself (Extreme Evoboost) ends on the arena with the others still gone, and they stood there at once as it was over: they are in sight from
 * the tick on at which the arena is, the trainers as ever with the battle's camera. The same in the last view of the other Z-Moves, the battle's own of the
 * two: in doubles the other two came 45 pictures late. */
static void zfx_others_back(void)
{
    for (int k=0;k<12;k++) if (k%3 && dxh_hidden[k]) { Sequence_SetVisibility(dxh_hidden[k],1); dxh_hidden[k]=0; }
}
/* How near a body comes to the lens, by the third row of the view: the least depth of its skin as last drawn. For the pictures that an
 * ordinary move's script puts before a Pokemon (port_src/megafx_particles.inc); 0: no measure, or a Z-Move, whose views are the script's */
f32 colo_zfx_nearest(u32 model, f32 x, f32 y, f32 z, f32 w)
{
    extern int colo_model_surface(gptr model, f32 *at, const f32 *u, int n);
    enum { MANY=4096 };                                      /* (a body keeps one to three thousand places) */
    static f32 u[MANY], at[MANY][3];
    f32 best=0;
    if (!zfx.on || !zfx.ordinary || !model || dmh_off("COLO_ZFX_BEFORE")) return 0;
    if (u[0]<=0) for (int i=0;i<MANY;i++) u[i]=(i+.5f)/MANY;
    const int n=colo_model_surface((gptr)model,at[0],u,MANY);
    for (int i=0;i<n;i++) {
        const f32 d=-(x*at[i][0]+y*at[i][1]+z*at[i][2]+w);
        if (!i || d<best) best=d;
    }
    return best;
}
/* Render the current pose on the same pre-update as the game's particle
 * clock. Audio starts once, not on each drawing pass. */
static void zfx_stage_frame(void)
{
    const gptr s=zfx.stage;
    if (zfx.cry && zfx.frame>=zfx.cry) {
        colo_cry_soon(fightOutPokemonGetPokemonPtr(zfx.out[0]), 0);
        if (zfx.log) colo_log("ZFX: %u cry at frame %u\n",zfx.id,zfx.frame);
        zfx.cry=0;
    }
    if (zfx.dance) {
        zdance_tick((int)zfx.frame);
#if ZDANCE_COMPANION
        if (zglow.root) zdance_draw_pass=zbody_draw;
#endif
    } else {
        if ((zfx.again && zfx.frame+zfx.steps>=zfx.again) || (zfx.back && zfx.frame+zfx.steps>=zfx.back)) zfx_others_back();   /* (a body is drawn a picture after it is shown) */
        else if (zfx.frame+zfx.steps>=zfx.opens && (!zfx.ordinary || !(mv.flags&1u))) dxh_others(zfx.seq[0],mvd_usum_with(zfx.seq[1]),0);
        if (zfx.field && zfx.back && zfx.frame>=zfx.back) zfx_leave();
        zfx_actions();
        if (zfx.tall[0]>0 && (zfx.id&~1u)==628) zv_skin_wave(zfx.frame);
        if (zfx.ordinary && zfx.id==20672) usview_skin_thread(zfx.frame);
        if (zfx.ordinary && zfx.id==20373) usview_skin_chain(zfx.frame);
#if ZDANCE_COMPANION
        if (!zfx.ordinary && zfx.id>=658)
            zfx.guest=zdance_companion(zfx.out[0],(int)zfx.id,(int)zfx.frame,
                                        zfx.home[0],zfx.forward,zfx.unit);
        if (zbody.clip || zglow.root) zdance_draw_pass=zbody_draw;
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
    for (int i=0;i<2;i++) wrf32(s+0xf8+4*i,zfx.tall[i]);
    wr32(s+0x164,usview_sunk());
    wr32(s+0x170,0);                        /* (the flames on its skin come with its next drawing: xd_zglow.inc) */
    mvd_usum_stage(s);
    colo_zfx_stage(G(s));
}
/* The last view of an ordinary move is still there in the picture after its end, and in some more where cmfx_rests holds it (host/common_fx.inc). The two are off the
 * move's field by then, on their own places and in their own size, and whom it showed was a speck far off in it. So the view goes with them: the one it shows
 * stays as large as he was, where he was; a view of both is fitted to them anew. */
static void zfx_rest(void)
{
    const int i=zfx.films==1 && zfx.seq[0]==zfx.seq[1] ? 0 : zfx.films;
    if (!zfx.field || !zfx.ordinary || i<0 || !zfx.ncam || !rd32(zfx.stage+0x8c)) return;
    for (int w=0;w<2;w++) if (fightOutPokemon_GetSequencePtr(zfx.out[w])!=zfx.seq[w]) return;
    const u32 tick=zfx.frame;
    const f32 dx=zfx.post[1][0]-zfx.post[0][0], dz=zfx.post[1][2]-zfx.post[0][2], unit=zfx.unit, was=zfx.heights[i&1];
    f32 eye[3], at[3], from[3], fov=rdf32(zfx.stage+0x88), k=1;
    int cut=0;
    memcpy(from,zfx.p[2*(i&1)],sizeof from);
    for (int j=0;j<3;j++) { eye[j]=rdf32(zfx.stage+0x70+4*j); at[j]=rdf32(zfx.stage+0x7c+4*j); }
    zfx.frame=tick<zfx.frames ? tick : zfx.frames-1;
    for (int w=0;w<2;w++) zfx_pose(w,1);
    for (int w=0;w<2;w++) {
        const f32 s=zfx.fits[w]>0 ? 1/zfx.fits[w] : 1, middle=s*(zfx.home[2*w+1][1]-zfx.home[2*w][1]);
        zfx.heights[w]=zfx.full[w]*=s; zfx.radius[w]=zfx.wide[w]*=s;
        for (int j=0;j<3;j++) zfx.p[2*w][j]=zfx.p[2*w+1][j]=zfx.home[2*w][j]=zfx.home[2*w+1][j]=zfx.post[w][j];
        zfx.p[2*w+1][1]=zfx.home[2*w+1][1]+=middle;
    }
    zfx.field=0;
    if (i==2) {
        const u8* key=zfx.cameras+32*(zfx.frame<zfx.ncam ? zfx.frame : zfx.ncam-1);
        zfx.unit=sqrtf(dx*dx+dz*dz)/400;
        zfx_world(eye,key+4); zfx_world(at,key+16); fov=dxh_bef(key+28);
        mvu_up.last=1<<30;                      /* (as they are now: measured anew) */
        if (mvu_view(eye,at,&fov,&cut)<=0) k=0;
    } else {
        /* (his size, and in doubles his turn, there and here) */
        const f32 c=cosf(zfx.face[i]), s=sinf(zfx.face[i]);
        k=fmaxf(.1f,fminf(10,zfx.full[i]/fmaxf(.01f,was)));
        for (int n=0;n<2;n++) {
            f32 *q=n?at:eye;
            const f32 x=q[0]-from[0], z=q[2]-from[2];
            q[0]=zfx.post[i][0]+k*(x*c-z*s); q[1]=zfx.post[i][1]+k*(q[1]-from[1]); q[2]=zfx.post[i][2]+k*(z*c+x*s);
        }
    }
    if (k>0) {
        zfx_shoot(eye,at,fov,i==2 ? 2 : 6*k*unit,i==2);
        wr32(zfx.stage,0);
        colo_zfx_stage(G(zfx.stage));           /* (the view alone) */
        if (zfx.log) colo_log("ZFX: %u its last view, of %s, goes with them, %.2f times as far\n",zfx.id,i==2?"both":i?"the target":"the user",(double)k);
    }
    zfx.field=1; zfx.unit=unit; zfx.frame=tick;
}
/* The battle's own shot, which begins with the next picture, comes near a small one only when he has had one size for ten
 * measures (shot_nearer, host/xd/battleshot.inc); one whom the move has shown at another size stayed a speck in all of it.
 * So he is measured here, as he stands from now on. */
static void zfx_settle(gptr model)
{
    extern void GSmodelUpdate(gptr model);
    extern int colo_model_box(gptr model, f32* lo, f32* hi);
    static gptr nodes[MAX_POSE_JOINTS];
    const gptr root=rd32(model+(rd32(model)&0x80u ? 0x14 : 0xc));
    f32 lo[3]={0}, hi[3]={0};
    if (!root) return;
    mvpt_posed(model);
    GSmodelUpdate(model);
    mvpose_ready(nodes,max_pose_tree(root,nodes,0,0));
    for (int k=0;k<12 && colo_model_box(model,lo,hi);k++) {}
    if (zfx.log) colo_log("ZFX: %u leaves one %.1f high\n",zfx.id,(double)(hi[1]-lo[1]));
}
static void zfx_done(void)
{
    if (zfx.on) {
        zfx_rest();
        zfx.on=0;
        zfx_ready(0);
        colo_zfx_stage(NULL);
        if (!zfx.ordinary) zaudio_stop();
#if ZDANCE_COMPANION
        zbody_stop();
#endif
        zdance_stop();
        if (!zfx.dance) {
            if (!zfx.ordinary || !cmfx_rests(zfx.seq,zfx.shown)) dxh_others(0,0,1);   /* (host/common_fx.inc) */
            for (int i=0;i<2;i++) mvd_usum_stays(i,zfx.out[i]);
            mvd_usum_actors(1);
            for (int i=0;i<2;i++) {
                if (!zfx.seq[i] || (i && zfx.seq[i]==zfx.seq[0])) continue;
                if (fightOutPokemon_GetSequencePtr(zfx.out[i])!=zfx.seq[i]) continue;
                if (!i && zfx.held_rate && dxh_model_of_seq(zfx.seq[0])==zfx.actor[0]) zfx_hold(0);
                zfx_pose(i,1);
                if (!!rd8(zfx.seq[i]+6) != zfx.visible[i]) Sequence_SetVisibility(zfx.seq[i],zfx.visible[i]);
                if (zfx.fits[i]>0 && fabsf(zfx.fits[i]-1)>.005f && zfx.actor[i] && dxh_model_of_seq(zfx.seq[i])==zfx.actor[i]) zfx_settle(zfx.actor[i]);
            }
        }
        colo_log("ZFX: %u %s ends at retrace %u, frame %u/%u, %u draws, %u peak particles, %u peak mesh bytes\n",
            zfx.id,zfx.dance?"buildup":"attack",colo_retrace_count(),zfx.frame,zfx.frames,
            rd32(zfx.stage+0x9c),rd32(zfx.stage+0xa0),rd32(zfx.stage+0xa4));
    }
    if (zfx.owned_hud) dxh_hud(1);
    if (zfx.block) GSmemFree(zfx.block);
    free(zfx.path);
    free(zfx.poses);
    free(zfx.cameras);
    free(zfx.actions);
    const int ordinary=zfx.ordinary;
    memset(&zfx,0,sizeof zfx);
    if (ordinary && mv.r==MVFX_USUM) mvfx_released(MVFX_USUM);
}
/* Pictures that are half of a cut are left out here too (Sword's moves: host/move_halves.inc; the same switch, COLO_MOVES_FX_HALVES=1, shows them). As a move ends the two
 * stand on their own places again and its stage and colours are gone, and the others and the battle's camera come a tick later: Catastropika's user was out of the picture and
 * its target jumped, and after the white of 724 and 727 the arena flashed up in their last view. After an opening it is two ticks: its last view of the Pokemon on the bare
 * arena, then the same with the trainer before the lens and half of the text. And the scripts go at 30 pictures a second: where the white begins to go with the last one
 * before a cut or the end (622 630 702 726; 727) the tick between showed the old stage through it. The picture before stays that long, nothing else changes. Never more than
 * two on end. */
extern void GXPC_SkipNextPresent(int skip);
static int zfx_halves;                   /* how many are still to be left out, from the one of this tick on: the picture that is shown next as a tick begins is the one of the tick before */
static void zfx_leave_out(void)
{
    static int off=-1;
    if (off<0) off=getenv("COLO_MOVES_FX_HALVES") && atoi(getenv("COLO_MOVES_FX_HALVES"));
    if (zfx_halves<=0) return;
    zfx_halves--;
    if (off) return;
    GXPC_SkipNextPresent(2);
    if (getenv("COLO_ZFX_LOG")) colo_log("ZFX: the picture before retrace %u is left out\n",colo_retrace_count());
}
/* whether a colour over all of the picture begins to come or go with the script's picture before this tick */
static int zfx_covers(u32 f)
{
    const gptr t=zfx.block+rd32(zfx.block+rd32(zfx.block+28)+12), events=zfx.block+rd32(t+8);
    for (u32 i=0;i<rd16(t+2);i++) {
        const gptr e=events+48*i;
        if (rd16(e)+1u==f && rd16(e+2)>f && (rd8(e+4)==1 || rd8(e+4)==18)) return 1;
    }
    return 0;
}
/* Room for a great flash (as in host/move_halves.inc, which says why): from tick `from` until before `to` the light may go up only `most` times, so that one of the small
 * ones just before is held a little darker and the great one is shown as it is. Z-Moves by their number (a type's physical and special one, two numbers, look alike: the
 * even one stands for both), ordinary moves by 20000 more. Tried on the recorded light. */
static const struct { u16 id,from,to,most; } zfx_rooms[]={
    {626,488,511,1}, {626,512,527,1}, {697,1168,1222,2}, {725,122,149,1}, {20507,126,140,1}, {20617,46,60,0}, {20617,60,104,2},
};
static void zfx_room(void)
{
    static int off=-1;
    if (off<0) off=getenv("COLO_FX_FLASH_ROOM") && !atoi(getenv("COLO_FX_FLASH_ROOM"));      /* (=0: without, for comparing) */
    if (off || !zfx.on || zfx.dance) return;
    const u32 id=zfx.id>=622 && zfx.id<658 ? zfx.id&~1u : zfx.id;
    for (u32 i=0;i<sizeof zfx_rooms/sizeof*zfx_rooms;i++)
        if (zfx_rooms[i].id==id && zfx.frame>=zfx_rooms[i].from && zfx.frame<zfx_rooms[i].to) {
            GXPC_FlashRoom(zfx_rooms[i].most,(int)(zfx.frame-zfx_rooms[i].from));
            return;
        }
}
void colo_zfx_clock(u32 steps)
{
    if (!steps) { zfx_room(); return; }      /* (at 120 pictures a second: a tick's second picture, held like its first) */
    zfx_leave_out();
    if (!zfx.on) return;
    zfx.frame+=zfx.steps=steps;
    const int gone=fightOutPokemon_GetSequencePtr(zfx.out[0])!=zfx.seq[0] || (zfx.seq[1] && fightOutPokemon_GetSequencePtr(zfx.out[1])!=zfx.seq[1]);
    if (gone || zfx.frame>=zfx.frames || (zfx.ordinary && mvtime_over((s32)zfx.frame))) {
        zfx_halves=gone ? 0 : zfx.dance ? 2 : 1;
        if (!gone && !zfx.dance) mvf_over(zfx.out[0],zfx.out[1]);      /* (host/move_fell.inc) */
        zfx_done();
        return;
    }
    zfx_stage_frame();
    zfx_room();
    const u32 next=zfx.frame+1;
    if (!zfx.dance && !zfx.ordinary && !(next&1) && (next>=zfx.frames || (next<zfx.ncam && dxh_be16(zfx.cameras+32*next+2)&1)) && zfx_covers(zfx.frame)) zfx_halves=1;
}
/* The rows without heights have a camera of our own making. On its way from one of the two to the other it stands further off (450 cm), and it went
 * there and came back from one picture to the next (Signal Beam, Psywave, Bubble). Now either takes a third of a second. */
static void zfx_even(void)
{
    enum { HALF = 10 };
    const int n=(int)zfx.ncam;
    f32 *far=malloc(2*n*sizeof *far+1);
    if (!far) return;
    f32 *more=far+n;
    for (int f=0;f<n;f++) {
        f32 d=0;
        for (int k=0;k<3;k++) { const f32 o=dxh_bef(zfx.cameras+32*f+4+4*k)-dxh_bef(zfx.cameras+32*f+16+4*k); d+=o*o; }
        far[f]=.5f*logf(fmaxf(d,1)); more[f]=0;
    }
    for (int f=1;f<n;f++) {
        const f32 step=far[f]-far[f-1];
        if (fabsf(step)<.05f || dxh_be16(zfx.cameras+32*f+2)&1) continue;
        int half=1;                                   /* (within its shot) */
        while (half<HALF && f-half>0 && f+half<n && !(dxh_be16(zfx.cameras+32*(f-half)+2)&1) && !(dxh_be16(zfx.cameras+32*(f+half)+2)&1)) half++;
        for (int j=f-half;j<f+half && j<n;j++) more[j]+=step*(mvc_soft((j+.5f-f+half)/(2.f*half))-(j>=f));
    }
    for (int f=0;f<n;f++) {
        u8* c=zfx.cameras+32*f;
        const f32 by=expf(more[f]);
        for (int k=0;k<3 && more[f]!=0;k++) { const f32 at=dxh_bef(c+16+4*k); usview_number(c+4+4*k,at+by*(dxh_bef(c+4+4*k)-at)); }
    }
    free(far);
}
/* The HP boxes go at once where a scene of Ultra Sun begins. XD closes one 15 of the console's frames after it was told to (fight.cpp,
 * _fightUpdate): 30 ticks, and the trainer's close-up began after 18, so both boxes stood over it for its first fifth of a second. */
static const s32 zfx_box[4]={0x37,0x38,0x40,0x41};
static void zfx_boxes_go(void)
{
    extern s32 fightFloor_GetStatusMenuCnt(s32 menu);
    extern void fightFloor_SetStatusMenuCnt(s32 menu, u8 count);
    if (dxh_env("COLO_DYNAMAX_FX_HUD",1.0f)<0.5f) return;
    for (int i=0;i<4;i++) if ((s8)fightFloor_GetStatusMenuCnt(zfx_box[i])>1) fightFloor_SetStatusMenuCnt(zfx_box[i],1);
}
static int zfx_boxes_up(void)
{
    extern u8 menuIsCheck(u32 menu);
    if (dxh_env("COLO_DYNAMAX_FX_HUD",1.0f)<0.5f) return 0;
    for (int i=0;i<4;i++) if (menuIsCheck((u32)zfx_box[i])) return 1;
    return 0;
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
    memset(G(zfx.stage),0,0x180);
    zfx.out[0]=user; zfx.out[1]=tgt;
    if (!dmh_off("COLO_ZFX_BACK")) dc_near_back();      /* (as for the dance: xd_zdance.inc) */
    dc_aside_back();            /* (.visible: who is there when it is over) */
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
        zfx.angles[i][1]-=face_held(zfx.out[i]);     /* (straight on: the one before may still have him turned, until this one starts) */
        Sequence_GetPosition(seq,zfx.stage+0xe0);
        for (int k=0;k<3;k++) zfx.p[2*i][k]=zfx.p[2*i+1][k]=rdf32(zfx.stage+0xe0+4*k);
        const f32 lo=colo_model_joint_span(G(model),0), hi=colo_model_joint_span(G(model),1);
        zfx.heights[i]=(hi-lo>0.1f)?hi-lo:10.0f;
        zfx.radius[i]=colo_model_joint_radius(G(model));
        zfx.p[2*i+1][1]=hi>lo?(lo+hi)*0.5f:zfx.p[2*i][1]+5.0f;
        f32 h,reach,base;       /* (a giant by its body: some joints of its looks stand for nothing, twice as high as itself) */
        if (colo_dynamax_giant_weight(model)>.5f && dc_actor(model,1,&h,&reach,&base) && h>1.f && h<zfx.heights[i]) {
            zfx.heights[i]=h; zfx.radius[i]=fminf(zfx.radius[i],reach);
            zfx.p[2*i+1][1]=zfx.p[2*i][1]+base+.5f*h;
        }
        zfx.full[i]=zfx.heights[i]; zfx.wide[i]=zfx.radius[i];
        memcpy(zfx.post[i],zfx.p[2*i],sizeof zfx.post[i]);
        Sequence_GetScale(seq,zfx.stage+0xe0);
        for (int k=0;k<3;k++) zfx.scale[i][k]=rdf32(zfx.stage+0xe0+4*k);
    }
    memcpy(zfx.home,zfx.p,sizeof zfx.home);
    mvd_usum_begin();                                   /* (two against two: who else it is for) */
    zfx.actor[2]=dxh_model_of_seq(dxh_trainer_seq(user));
    const f32 dx=zfx.p[2][0]-zfx.p[0][0], dz=zfx.p[2][2]-zfx.p[0][2];
    const f32 gap=sqrtf(dx*dx+dz*dz);
    zfx.forward[0]=gap>0.01f?dx/gap:(zfx.p[0][0]>0?-1.0f:1.0f);
    zfx.forward[2]=gap>0.01f?dz/gap:0.0f;
    zfx.unit=gap>0.01f?gap/400.0f:0.1f;
    if (!dance && row->tall[0]>0) {
        memcpy(zfx.tall,row->tall,sizeof zfx.tall);
        if (!ordinary || zfx_own()) zfx_field(!ordinary && id>=658,gap);
    }
    zfx_anchor(zfx.p[0],zfx.forward,zfx.unit);
    zfx_wrist(zfx.p[5]);
    zfx.frames=row->frames;
    zfx.hit=row->hit ? row->hit : row->frames;
    /* Both the GX images and timeline data are contiguous and aligned.
     * No monotonic per-cast allocations in the port's fixed low arena. */
    if (GSmemGetLargestFree() < row->bytes+0x10000 || dxh_heap_free() < row->bytes+0x800000) goto bad;
    zfx.block=GSmemAllocAlign(row->bytes,32);
    if (!zfx.block || !zfx_read(row->off,G(zfx.block),row->bytes) || !zfx_valid(zfx.block,row->bytes)) goto bad;
    colo_gx_invalidate(zfx.block,row->bytes);       /* (GX may still know this memory as a copy of the screen) */
    zv_prepare(zfx.block,id,dance);
    if (!dance && row->ncam) {
        zfx.cameras=malloc(32*row->ncam);
        if (!zfx_read(row->cam,zfx.cameras,32*row->ncam)) goto bad;
        zfx.ncam=row->ncam;
        if (ordinary && !(row->tall[0]>0)) zfx_even();
        if (zfx.field && !ordinary && gap>.01f) {   /* (its last shot, where that is the battle's own view of both) */
            int k=(int)zfx.ncam-1;
            while (k>0 && !(dxh_be16(zfx.cameras+32*k+2)&1)) k--;
            if (k>0 && mvu_off(k)<=0) zfx.back=(u32)k;
            else zfx_give_back(k);
        }
        /* (eight scripts first fade out what the battle shows, and give their camera, their stage and their places at its end) */
        for (u32 k=1;k<14 && zfx.field && !zfx.opens;k++)
            if (arena_shows(zfx.block,k-1)>0 && arena_shows(zfx.block,k)<=0) zfx.opens=k;
        if (!ordinary && gap<=.01f) {
            u32 k=zfx.frames;
            while (k>1 && arena_shows(zfx.block,k-1)>0) k--;
            if (k>1 && k<zfx.frames) zfx.again=k;
        }
    }
    if (!dance && row->npath) {
        zfx.path=malloc(32*row->npath);
        if (!zfx_read(row->path,zfx.path,32*row->npath)) goto bad;
    }
    if (!dance && row->nposes) {
        zfx.poses=malloc(64*row->nposes);
        if (!zfx_read(row->poses,zfx.poses,64*row->nposes)) goto bad;
    }
    if (!dance && row->nactions) {
        zfx.actions=malloc(16*row->nactions);
        if (!zfx_read(row->actions,zfx.actions,16*row->nactions)) goto bad;
        zfx.nactions=row->nactions;
        if (ordinary) mvtime_usum(zfx.actions,zfx.nactions,rd32(zfx.seq[0]+0x9C));
    }
    mvd_usum_meet();                                    /* (two against two: who has to look at the other before the script says so) */
    if (ordinary || dance) usview_effects(zfx.block);
    /* Let XD finish closing the old HP windows and the announcement.
     * The authored camera, sound and effect tracks then start together.
     * XD may reopen the target's HP display once damage is committed. */
    if (!ordinary) {
        zfx.owned_hud=!dxh_hud_closed;
        dxh_hud(0);
        const u32 close_at=colo_retrace_count();
        zfx_boxes_go();
        for (int i=0; i<100; i++) {
            const u32 gone=colo_retrace_count()-close_at;
            if (gone >= (dance ? 18u : 34u) && (gone >= 50u || !zfx_boxes_up())) break;
            GSthreadSwitch();
        }
        if (zfx.log) colo_log("ZFX: the HP boxes had %u ticks to go, %s\n",colo_retrace_count()-close_at,zfx_boxes_up() ? "and one still stands" : "all gone");
    }
    if (dance) {
        int frames=zdance_start(user,(int)type,(int)pose);
        if (frames<=0 || frames>ZFX_TICKS) goto bad;
        zfx.frames=(u32)frames;
    }
#if ZDANCE_COMPANION
    if (!ordinary && !dance) zbody_begin();
    if (!ordinary) zglow_begin(dance ? (signature ? 10000+id : 0) : id);
#endif
    face_let();
    zfx.start=colo_retrace_count();
    zfx.on=1;
    zfx.steps=1;
    zfx_ready(1);
    /* Chatter and Hyperspace Fury use a live 0x6f cry, like the Z scripts.
     * Ask XD for the current battler's voice at the source cue. */
    if (ordinary) zfx.cry=(id==20448 ? 20 : id==20621 ? 280 : 0);
    else if (!dance) zfx.cry=(id==696 ? 26 : id==702 ? 1446 : 0);
    else if (signature) zfx.cry=(id==702 ? 344 : id==723 ? 720 : 0);
    if (!ordinary) zaudio_start(dance ? -(int)(signature ? id : 1+type-(type>=10)) : (int)id);
    zfx_stage_frame();
    colo_log("ZFX: %u %s starts at retrace %u, SESD %u, %u frames, hit %u, %u camera keys, %u actions, %.3f units/cm, %u heap free\n",
        id,dance?"buildup":"attack",zfx.start,row->script,zfx.frames,zfx.hit,zfx.ncam,zfx.nactions,(double)zfx.unit,dxh_heap_free());
    if (zfx.log) colo_log("ZFX: %u the two are %.1f and %.1f high, reach %.1f and %.1f, stand %.1f apart, sizes %.2f %.2f%s\n",id,(double)zfx.full[0],(double)zfx.full[1],
        (double)zfx.wide[0],(double)zfx.wide[1],(double)gap,(double)zfx.scale[0][1],(double)zfx.scale[1][1],zfx.field?", on a field of their own":"");
    if (zfx.log && zfx.fits[0]>0) colo_log("ZFX: %u shown at %.2f and %.2f of their size, %.0f and %.0f cm high of its field's\n",id,(double)zfx.fits[0],(double)zfx.fits[1],(double)(zfx.full[0]/zfx.unit),(double)(zfx.full[1]/zfx.unit));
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
    if (played) { mvhit_big(); zfx_wait(!!fallback); }
    /* Only s6z_hit carries the two ordinary fallback commands (3 bytes). */
    pc_set(pc+3+(played ? fallback : 0));
}
