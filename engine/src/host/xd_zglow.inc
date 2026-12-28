/* The Z-Power on a Pokemon: command 0x17 of Ultra Sun's scenes switches it on and off for the user, in its opening and in 56 of
 * the attacks. For as long as it lasts the 3DS draws two things right after the Pokemon and under every effect (its "FullPower",
 * a/0/9/7 entry 3):
 *  - the body's own parts once more, a yellow light on its edges: a = (1 - (|n.z| - y)/(1 - y))^4, whole below y, which swings by
 *    .4 +- .2 once in 64 ticks; shown = colour*a*a + picture*(1 - a);
 *  - small flames on its skin: any corner may have one, 16 pictures of 1/30 s long, upright, turned to the camera, added to the
 *    picture (port_src/xd/zfx.inc draws them from the list made here).
 * When it is on, and for each Pokemon how strong and how many, stands behind the clips of the body file (the header's
 * word 5; 0 there, or no file: none of this). */
enum { ZGLOW_STEPS=32, ZGLOW_FLAMES=80, ZGLOW_TABLE=64*16+32, ZGLOW_PICTURE=0x10000 };
typedef struct { u32 key; u16 on, off; } ZGlowRow;
typedef struct { u16 dex, form, flames, tall; u8 edge, swing, power, blue, wide, high; u16 spare[3]; } ZGlowMon;
static struct { int tried; u32 rows, mons; ZGlowRow *row; ZGlowMon *mon; gptr tables, flames, picture; } zglow_pack;
static struct { u32 on, off, rims, most; ZGlowMon mon; gptr root; f32 unit; } zglow;
extern int colo_model_surface(gptr model, f32 *at, const f32 *u, int n);   /* (host/xd/modelhull.inc) */
extern void colo_GXSetFog(u32 type,f32 startz,f32 endz,f32 nearz,f32 farz,u32 c);

static int zglow_load(void)
{
    if (zglow_pack.tried) return zglow_pack.rows!=0;
    zglow_pack.tried=1;
    FILE *f=zbody_load() ? zbody_pack.file : NULL;
    u32 h[8], g[8];
    if (!f || fseek(f,0,SEEK_SET) || fread(h,4,8,f)!=8 || !h[5]) return 0;
    const u32 at=h[5], left=h[4]>at ? h[4]-at : 0;
    if (left<32 || fseek(f,at,SEEK_SET) || fread(g,4,8,f)!=8 || memcmp(g,"ZPG1",4) || !g[1] || g[1]>512 || !g[2] || g[2]>4096 ||
        !zfx_span(left,g[3],g[1],sizeof(ZGlowRow)) || !zfx_span(left,g[4],g[2],sizeof(ZGlowMon)) || !zfx_span(left,g[5],ZGLOW_PICTURE,1)) goto bad;
    zglow_pack.row=malloc(g[1]*sizeof(ZGlowRow));
    zglow_pack.mon=malloc(g[2]*sizeof(ZGlowMon));
    zglow_pack.tables=colo_xd_texture_alloc(ZGLOW_STEPS*ZGLOW_TABLE);
    zglow_pack.flames=colo_xd_texture_alloc(32*ZGLOW_FLAMES);
    zglow_pack.picture=colo_xd_texture_alloc(ZGLOW_PICTURE);
    if (!zglow_pack.row || !zglow_pack.mon || !zglow_pack.tables || !zglow_pack.flames || !zglow_pack.picture ||
        fseek(f,at+g[3],SEEK_SET) || fread(zglow_pack.row,sizeof(ZGlowRow),g[1],f)!=g[1] ||
        fseek(f,at+g[4],SEEK_SET) || fread(zglow_pack.mon,sizeof(ZGlowMon),g[2],f)!=g[2] ||
        fseek(f,at+g[5],SEEK_SET) || fread(G(zglow_pack.picture),1,ZGLOW_PICTURE,f)!=ZGLOW_PICTURE) goto bad;
    colo_gx_invalidate(zglow_pack.picture,ZGLOW_PICTURE);
    zglow_pack.mons=g[2];
    zglow_pack.rows=g[1];
    return 1;
bad:
    colo_log("Z glow: missing or invalid data, none shown\n");
    return 0;
}
/* the edge's tables, one for each picture of a swing: by n.z how much of the picture goes (alpha) and what comes in its place */
static void zglow_tables(void)
{
    const ZGlowMon *m=&zglow.mon;
    for (int s=0;s<ZGLOW_STEPS;s++) {
        const gptr tex=zglow_pack.tables+(u32)(s*ZGLOW_TABLE);
        const f32 y=fmaxf(0.f,fminf(.99f,.01f*m->edge+.01f*m->swing*sinf(6.2831853f*s/ZGLOW_STEPS)));
        for (int i=0;i<64;i++) {
            const f32 a=powf(1.f-fmaxf(0.f,fminf(1.f,((i+.5f)/64.f-y)/(1.f-y))),(f32)m->power), full=255.f*a*a;
            for (int row=0;row<4;row++) {
                const gptr at=tex+(u32)(i/4)*64u+2u*(u32)(row*4+i%4);
                wr8(at,(u8)(255.f*a+.5f)); wr8(at+1,(u8)(full+.5f));
                wr8(at+32,(u8)(full+.5f)); wr8(at+33,(u8)(.01f*m->blue*full+.5f));
            }
        }
    }
    colo_gx_invalidate(zglow_pack.tables,ZGLOW_STEPS*ZGLOW_TABLE);
    for (int s=0;s<ZGLOW_STEPS;s++) {
        const gptr tex=zglow_pack.tables+(u32)(s*ZGLOW_TABLE);
        colo_GXInitTexObj(tex+64*16,tex,64,4,6,0,0,0);
    }
}
/* a scene begins: whether, when and how its user has the Z-Power */
static void zglow_begin(u32 key)
{
    memset(&zglow,0,sizeof zglow);
    if (zfx.ordinary || !zglow_load()) return;
    const ZGlowRow *r=NULL;
    for (u32 i=0;i<zglow_pack.rows && !r;i++) if (zglow_pack.row[i].key==key) r=&zglow_pack.row[i];
    if (!r || r->off<=r->on) return;
    const u32 dex=g6m_national(zfx.out[0]), form=key%10000==723 ? 3 : 0;      /* (Ultra Necrozma alone has that one) */
    const ZGlowMon *mon=&zglow_pack.mon[0];
    for (u32 i=1;i<zglow_pack.mons;i++) {
        const ZGlowMon *m=&zglow_pack.mon[i];
        if (m->dex==dex && (m->form==form || (!m->form && mon==&zglow_pack.mon[0]))) mon=m;
    }
    zglow.mon=*mon;
    const gptr model=zfx.actor[0];
    zglow.root=rd32(model+((rd32(model)&0x80)?0x14:0xc));
    /* (its flames are as large against it as there: by its height, within reason of the scene's own measure) */
    zglow.unit=mon->tall ? fmaxf(.5f*zfx.unit,fminf(2.f*zfx.unit,zfx.heights[0]/mon->tall)) : zfx.unit;
    zglow.on=r->on; zglow.off=r->off+2u>=zfx.frames ? zfx.frames : r->off;   /* (the shared opening goes on for its last frame) */
    zglow_tables();
    if (zfx.log) colo_log("Z glow: %u on %u to %u, dex %u form %u, %.1f flames, unit %.4f of %.4f\n",
        key,r->on,r->off,mon->dex,mon->form,mon->flames/256.f,(double)zglow.unit,(double)zfx.unit);
}
static int zglow_lit(void) { return zfx.on && zfx.frame>=zglow.on && zfx.frame<zglow.off; }
/* the light on its edges, while its joints stand as they were drawn */
static void zglow_rim(void *obj, void *view, u32 mode)
{
    if (!zglow.mon.power) return;
    if (!view) { void *const camera=HSD_CObjGetCurrent(); if (camera) view=HSD_CObjGetViewingMtxPtr(camera); }
    /* Two lights, one from each side: together |n.z|, as the 3DS's program takes it. (With the front one alone a skin that is one
     * sheet, a Garchomp's fin, was all light seen from behind.) */
    const u32 taken=HSD_LObjGetLightMaskDiffuse()|(u32)HSD_LObjGetLightMaskSpecular()|(u32)HSD_LObjGetLightMaskAlpha();
    u32 light[2]={0,0};
    gptr lent[2]={0,0};                          /* (the scene's own, loaded again after the draw: mvrim_draw) */
    int lights=0;
    for (u32 l=0x80u;l && lights<2;l>>=1) if (!(l&taken)) light[lights++]=l;
    for (u32 l=0x80u;l && lights<2;l>>=1) if ((l&taken) && (lent[lights]=mvrim_owner(l))) light[lights++]=l;
    if (lights<2 || !view) return;
    const MvRgba white={255,255,255,255};
    for (int i=0;i<2;i++) {
        u32 lamp[16]={0};
        GXInitLightAttn(lamp,1.f,0.f,0.f,1.f,0.f,0.f); GXInitLightPos(lamp,0.f,0.f,i ? -1.e6f : 1.e6f); GXInitLightDir(lamp,0.f,0.f,i ? 1.f : -1.f);
        GXInitLightColor(lamp,white); GXLoadLightObjImm(lamp,light[i]);
    }
    GXSetNumChans(1); colo_GXSetChanAmbColor(4,0); colo_GXSetChanMatColor(4,0xFFFFFFFFu);
    GXSetChanCtrl(4,1,0,0,light[0]|light[1],2,2);                 /* |n.z| of the view's space, no falling off */
    GXSetNumTexGens(1); GXSetTexCoordGen2(0,10,19,60,0,125);      /* the table is looked up with it */
    colo_GXLoadTexObj(zglow_pack.tables+(zfx.frame-zglow.on)/2%ZGLOW_STEPS*ZGLOW_TABLE+64*16,0);
    GXSetNumIndStages(0); GXSetNumTevStages(1); GXSetTevDirect(0); GXSetTevSwapMode(0,0,0);
    GXSetTevOrder(0,0,0,0xFF);
    GXSetTevColorIn(0,15,15,15,8); GXSetTevColorOp(0,0,0,0,1,0);
    GXSetTevAlphaIn(0,7,7,7,4); GXSetTevAlphaOp(0,0,0,0,1,0);
    GXSetBlendMode(1,1,5,0); GXSetZMode(1,2,0); GXSetZCompLoc(1);
    GXSetAlphaCompare(7,0,0,7,0); GXSetColorUpdate(1); GXSetAlphaUpdate(0);
    if (rd32(zfx.stage+0x168)) colo_GXSetFog(0,0.f,0.f,0.f,0.f,0);  /* (the script's fill is under it) */
    mvrim_parts((gptr)(uintptr_t)obj,view,7,mode,0);
    for (int i=0;i<2;i++) if (lent[i]) GXLoadLightObjImm(G(lent[i]),light[i]);
    HSD_StateInvalidate(~0u);
    zglow.rims++;
}
/* The flames of this picture: one for every corner of the skin that has its turn, a share of `flames`/16 a picture. What is drawn
 * by chance there comes from the picture it was born in here, so a scene looks the same however often it is drawn. */
static u32 zglow_chance(u32 a, u32 b)
{
    u32 x=a*0x9E3779B1u^b*0x85EBCA77u^zfx.id*0xC2B2AE3Du;
    x^=x>>15; x*=0x2C1B3C6Du; x^=x>>12; x*=0x297A2D39u; x^=x>>15;
    return x;
}
static void zglow_flames(void)
{
    f32 at[ZGLOW_FLAMES][3], u[ZGLOW_FLAMES];
    struct { u32 k; f32 s; u32 flip; } fl[ZGLOW_FLAMES];
    const int now=(int)(zfx.frame-zglow.on)/2;
    int n=0;
    const u32 share=zglow.mon.flames*16u;                         /* (births a picture, in 65536ths) */
    for (int born=now;born>now-16;born--) {
        u32 all=share>>16;
        if ((zglow_chance((u32)(born+4096),0)&0xffffu)<(share&0xffffu)) all++;
        for (u32 i=0;i<all && n<ZGLOW_FLAMES;i++,n++) {
            const u32 a=zglow_chance((u32)(born+4096),3*i+1), b=zglow_chance((u32)(born+4096),3*i+2);
            u[n]=(a>>8)/16777216.f;
            fl[n].k=(u32)(now-born); fl[n].s=.5f+.005f*(b%100u); fl[n].flip=b>>16&1u;
        }
    }
    if (n) n=colo_model_surface(zfx.actor[0],at[0],u,n);
    for (int i=0;i<n;i++) {
        const gptr p=zglow_pack.flames+32u*(u32)i;
        for (int k=0;k<3;k++) wrf32(p+4*k,at[i][k]);
        wrf32(p+12,38.4f*.01f*zglow.mon.wide*fl[i].s*zglow.unit);
        wrf32(p+16,89.6f*.01f*zglow.mon.high*fl[i].s*zglow.unit);
        wrf32(p+20,38.4f*.01f*zglow.mon.high*fl[i].s*zglow.unit);
        wr32(p+24,fl[i].k); wr32(p+28,fl[i].flip);
    }
    if ((u32)n>zglow.most) zglow.most=(u32)n;
    wr32(zfx.stage+0x16c,zglow_pack.flames); wr32(zfx.stage+0x170,(u32)n);
    wr32(zfx.stage+0x174,zglow_pack.picture); wrf32(zfx.stage+0x178,.01f*zglow.mon.blue);
}
/* one drawing pass of a body has been made: 1 opaque, then 6 the rest; a shadow is none */
static void zglow_drawn(void *obj, void *view, u32 flags, u32 mode)
{
    if (!zglow.root || (gptr)(uintptr_t)obj!=zglow.root || !zglow_lit() || MVTONE_SHADOW(mode) || !(flags&4u)) return;
    zglow_rim(obj,view,mode);
    zglow_flames();
}
/* a body with the Z-Power that nothing else poses: drawn as it would be, then these */
static int zglow_body(void *obj, void *view, u32 flags, u32 mode)
{
    if (!zglow.root || (gptr)(uintptr_t)obj!=zglow.root || !zglow_lit()) return 0;
    int (*const pass)(void *,void *,u32,u32)=zdance_draw_pass;
    zdance_draw_pass=NULL;
    xd_pose_draw(obj,view,flags,mode);
    zdance_draw_pass=pass;
    zglow_drawn(obj,view,flags,mode);
    return 1;
}
static void zglow_stop(void)
{
    if (zfx.log && zglow.root) colo_log("Z glow: %u finished, drawn %u times, %u flames at most\n",zfx.id,zglow.rims,zglow.most);
    memset(&zglow,0,sizeof zglow);
}
