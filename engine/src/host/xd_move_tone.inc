/* The colour a move's script gives a Pokemon, as each of the games draws it.
 *
 * Sword (c28; 30 in our table) multiplies the finished picture of the Pokemon, light and rim and all, by a colour in linear
 * light: x = lerp(x, x*OnGameColor, OnGameColorVal), the last line of its body shaders, where OnGameColorVal is 1. Up to
 * thirty times over; what gets past full is cut off. So (1,20,1) fills the green of a picture and leaves its form in the red
 * and the blue, and a blue body under (1,.4,.2) is olive. The fourth number of the command does nothing: the shader reads
 * three of the colour, and the giants land as dark red shapes under (.17,0,0) with a 0 there.
 * Scarlet's body programs end with x + (colour - x)*share for that colour (28), in linear light, after its light, its rim and
 * the fog: at a share of 1 the body is that colour alone. The light on its edge (29) is x + (strength*colour - x)*share*
 * (1 - n.v)^power before it (mvrim_draw below), nothing below 0, on the back of a sheet with its normal turned round. Ultra
 * Sun mixes the two as they are shown.
 *
 * All of it is one line for a pixel as shown, mul*picture + add: the first by the materials' own colours (past 1 by the
 * scale of their last TEV stage), the second as a fog of a constant share, which nothing else uses while a model is drawn.
 * Every word is put back after the draw. COLO_MOVES_FX_TONE=0: XD's plain modulation as before. */
extern void colo_GXSetFog(u32 type,f32 startz,f32 endz,f32 nearz,f32 farz,u32 c);
#define MVTONE_MATS 48
#define MVTONE_SHADOW(mode) ((mode)&0x4000000u)     /* (HSD's RENDER_SHADOW: the body's shape for its shadow, no colour of its own) */
typedef struct { f32 on, mul[3], add[3], rim[5]; } MvTone;       /* rim: the edge light's colour with its strength in it, its share, its power */

static int mvtone_ram(gptr p) { return p>=0x80000000u && p<0x90000000u; }
static f32 mvtone_show(f32 x) { return x>0.f ? powf(x,1.f/2.2f) : 0.f; }
static void mvtone_plain(MvTone *t) { memset(t,0,sizeof *t);for(int j=0;j<3;j++)t->mul[j]=1.f; }
/* times a colour in linear light */
static void mvtone_times(MvTone *t,const f32 c[3])
{
    for(int j=0;j<3;j++){const f32 m=mvtone_show(c[j]);t->mul[j]*=m;t->add[j]*=m;}
    t->on=1.f;
}
/* a colour laid over by the share k, both in linear light: the straight line through what a darker and a lighter pixel become */
static void mvtone_over(MvTone *t,const f32 c[3],f32 k)
{
    if(k<=.002f)return;
    if(k>1.f)k=1.f;
    for(int j=0;j<3;j++){
        const f32 lo=mvtone_show((1.f-k)*.02899f+k*c[j]), hi=mvtone_show((1.f-k)*.61208f+k*c[j]);      /* (.2 and .8 as shown) */
        const f32 m=(hi-lo)/.6f, b=fmaxf(0.f,lo-.2f*m);
        t->mul[j]*=m;t->add[j]=t->add[j]*m+b;
    }
    t->on=1.f;
}
/* the same for the 3DS, which mixes the colours as they are shown */
static void mvtone_fill(MvTone *t,const f32 c[3],f32 k)
{
    if(k<=.002f)return;
    if(k>1.f)k=1.f;
    for(int j=0;j<3;j++){t->mul[j]*=1.f-k;t->add[j]=t->add[j]*(1.f-k)+k*c[j];}
    t->on=1.f;
}
/* what the script's three colour commands say for one of the two at this tick */
static int mvtone_now(int w,int f,MvTone *t)
{
    f32 from[3][6]={{0},{0},{1,1,1}},v[3][6]={{0},{0},{1,1,1}};
    mvtone_plain(t);
    /* A move whose colours are read here has no other: the plain modulation of the older reading (dmh_tint) is undone. */
    const int r=mv.r>=0 && mv.r<DX_RUNS?mv.r:0, plain=dmh_col[r].on[w] && dmh_col[r].model[w]==mvp.a[w].model;
    for(u32 i=mvp.first;i<mvp.stop;i++){
        const MvCue *q=mvcues+i;
        if(q->cmd<28 || q->cmd>30 || q->who!=w)continue;
        if(plain)t->on=1.f;
        if(q->start>f)break;
        /* (an edge light's power is kept in tenths where a step has its point, its strength in quarters where that has its other) */
        const int k=q->cmd-28;const f32 to[6]={q->xyz[0],q->xyz[1],q->xyz[2],q->w,.1f*q->node,.25f*q->ref};
        if(!q->relative){memcpy(from[k],to,sizeof to);continue;}
        const f32 u=q->end>q->start ? mvpose_ease(q->ease,(f-q->start)/(f32)(q->end-q->start)) : 1.f;
        for(int j=0;j<6;j++)v[k][j]=from[k][j]+(to[j]-from[k][j])*u;
    }
    if(fabsf(v[2][0]-1.f)>.004f || fabsf(v[2][1]-1.f)>.004f || fabsf(v[2][2]-1.f)>.004f)mvtone_times(t,v[2]);
    mvtone_over(t,v[0],v[0][3]);
    /* The edge comes before that colour in the source and after it here: what is laid over the body is laid over it too. */
    const f32 k=mvpose_clamp(v[0][3],0.f,1.f);
    for(int j=0;j<3;j++)t->rim[j]=(1.f-k)*v[1][5]*v[1][j]+k*v[0][j];
    t->rim[3]=k<1.f?v[1][3]:0.f;t->rim[4]=v[1][4];
    return t->on>0.f;
}
/* the last colour stage of a material: the word that holds its scale (0: 1, 1: 2, 2: 4 times), 0 if there is none. The list
 * begins with it: HSD_TExpCompile puts every new stage in front of the ones before it. (Its other end is the first stage, whose
 * scale is lost in the light that comes after: white bodies turned plain violet or green.) */
static gptr mvtone_scale(gptr mobj)
{
    const gptr d=mvtone_ram(mobj)?rd32(mobj+0x18):0, next=mvtone_ram(d)?rd32(d):0;
    if(!mvtone_ram(d) || (mvtone_ram(next) && rd32(next+8)>rd32(d+8)))return 0;
    return rd32(d+4) && rd32(d+0x2c)<=2u && !rd32(d+0x38) ? d+0x2c : 0;
}
/* the same word of the stage before it, whose colour it takes over */
static gptr mvtone_before(gptr mobj)
{
    const gptr d=mvtone_scale(mobj)?rd32(mobj+0x18):0, b=d?rd32(d):0;
    if(!mvtone_ram(b) || !rd32(b+4) || rd32(b+8)+1u!=rd32(d+8) || (rd32(d+0x20) && rd32(d+0x24)))return 0;
    return rd32(b+0x2c)<=1u && !rd32(b+0x38) ? b+0x2c : 0;
}
/* What is put back after the draw, one set inside the other (a giant's blaze round a move's own colours): with one place for both
 * the inner one's end forgot the outer one's words, and the body stayed twice as bright for the rest of the battle (Horn Drill). */
static struct { gptr mats; int n; u32 was[MVTONE_MATS],scale[MVTONE_MATS]; gptr at[MVTONE_MATS],before[MVTONE_MATS]; int fog; } mvtone_keeps[4];
static int mvtone_deep;
#define mvtone_kept mvtone_keeps[mvtone_deep]
/* A material has a stage for a colour of its own only while the game's own "modulation" is on (GSmodelEnableModulation
 * compiles it): it is switched on for a body that gets a colour, and off again after the move if it was off before. */
static struct { gptr out,model; } mvtone_mine[2+MVD_MORE];      /* (and the further targets': mvd_row) */
static void mvtone_ready(int who,gptr out,gptr model)
{
    const int w=mvd_row(who);
    const gptr mats=model?rd32(model+0x5e0):0;
    if(!out || !mvtone_ram(mats) || !rd32(model+0x5e4) || (rd16(mats+2)&1))return;
    if(mvtone_mine[w].model==0){mvtone_mine[w].out=out;mvtone_mine[w].model=model;}
    wr32(mats+0xcu,0x808080FFu);
    GSmodelEnableModulation(model,mats+0xcu);
}
static void mvtone_release(void)
{
    for(int w=0;w<2+MVD_MORE;w++){
        const gptr out=mvtone_mine[w].out,model=mvtone_mine[w].model,seq=out && model?fightOutPokemon_GetSequencePtr(out):0;
        if(seq && dxh_model_of_seq(seq)==model)GSmodelDisableModulation(model);
        mvtone_mine[w].out=mvtone_mine[w].model=0;
    }
}
/* before the draw of the body: every material's own colour and scale, and the light that is added */
static int mvtone_begin(int w,gptr model,const MvTone *t,int lit)
{
    const gptr mats=rd32(model+0x5e0);const int n=(int)rd32(model+0x5e4),r=mv.r<DX_RUNS && mv.r>=0?mv.r:0;
    if(!lit || !mvtone_ram(mats) || n<1 || n>MVTONE_MATS || mvtone_deep>2)return 0;
    mvtone_deep++;mvtone_kept.n=0;mvtone_kept.fog=0;
    f32 phi=0.f;u32 c=0;
    for(int j=0;j<3;j++)if(t->add[j]>phi)phi=t->add[j];
    phi=mvpose_clamp(phi,0.f,.98f);
    for(int j=0;j<3;j++)c=c<<8|(u32)(phi>.001f?mvpose_clamp(t->add[j]/phi,0.f,1.f)*255.f+.5f:0.f);
    const int own=dmh_col[r].on[w] && dmh_col[r].model[w]==model;
    for(int i=0;i<n;i++){
        const gptr at=mats+0x34u*(u32)i+0xcu, sc=mvtone_scale(rd32(mats+0x34u*(u32)i+8));
        const u32 was=rd32(at),s0=sc?rd32(sc):2u;
        f32 x[3],top=0.f;
        for(int j=0;j<3;j++){
            x[j]=(own?dmh_col[r].saved[w][j]:rd16(mats+0x34u*(u32)i+2)&1?(f32)(was>>(24-8*j)&255u):128.f)*t->mul[j]/(1.f-phi);
            top=fmaxf(top,x[j]);
        }
        u32 s=s0,now=0;
        while(s<2u && top>255.5f){s++;top*=.5f;for(int j=0;j<3;j++)x[j]*=.5f;}
        gptr before=0;
        if(top>255.5f){
            /* Past four times. What is shown is cut off at 1 in any case, so the stage before may double the picture where no
             * colour that is left needs less than that; else the three are held back alike. */
            before=mvtone_before(rd32(mats+0x34u*(u32)i+8));
            for(int j=0;j<3;j++)if(x[j]>.5f && x[j]<127.5f)before=0;
            const f32 k=before?.5f:255.f/top;
            for(int j=0;j<3;j++)x[j]*=k;
            if(before)wr32(before,rd32(before)+1u);
        }
        for(int j=0;j<3;j++)now=now<<8|(u32)mvpose_clamp(x[j]+.5f,0.f,255.f);
        mvtone_kept.was[i]=was;mvtone_kept.at[i]=s!=s0?sc:0;mvtone_kept.scale[i]=s0;mvtone_kept.before[i]=before;
        wr32(at,now<<8|(was&255u));
        if(s!=s0)wr32(sc,s);
    }
    mvtone_kept.mats=mats;mvtone_kept.n=n;
    if(mvfx_log()){
        static u32 told[2];
        const u32 key=(u32)(mv.nat*64u+(u32)(mvp.last/8&63));
        if(told[w]!=key){
            told[w]=key;
            colo_log("moves tone: move-%u at %d: the %s's picture times %.2f %.2f %.2f and %.2f %.2f %.2f; %d materials, the first %08x scale %u\n",mv.nat,mvp.last,
                w?"target":"user",(double)t->mul[0],(double)t->mul[1],(double)t->mul[2],(double)t->add[0],(double)t->add[1],(double)t->add[2],n,
                rd32(mats+0xcu),mvtone_scale(rd32(mats+8))?rd32(mvtone_scale(rd32(mats+8))):99u);
        }
    }
    if(phi>.004f){
        /* a constant share phi of the fog's colour at any distance */
        const f32 s=1.e7f;
        colo_GXSetFog(2,-phi*s,(1.f-phi)*s,.1f,s,c<<8|255u);
        mvtone_kept.fog=1;
    }
    return 1;
}
static void mvtone_end(void)
{
    for(int i=mvtone_kept.n-1;i>=0;i--){
        wr32(mvtone_kept.mats+0x34u*(u32)i+0xcu,mvtone_kept.was[i]);
        if(mvtone_kept.at[i])wr32(mvtone_kept.at[i],mvtone_kept.scale[i]);
        if(mvtone_kept.before[i])wr32(mvtone_kept.before[i],rd32(mvtone_kept.before[i])-1u);
    }
    if(mvtone_kept.fog)colo_GXSetFog(0,0.f,0.f,0.f,0.f,0);
    mvtone_kept.n=mvtone_kept.fog=0;
    if(mvtone_deep>0)mvtone_deep--;
}

/* ---- Scarlet's light on the edge of a body (29) ----
 * The body's own parts are drawn once more over themselves, at the same depth and without their materials: a light at the eye
 * gives n.v at every corner, and a table of 64 steps has for it how much of the picture stays and what is added (as shown: the
 * straight line nearest to what the formula makes of dark, middle and light pixels, one share for the three colours). */
typedef struct { u8 r,g,b,a; } MvRgba;
extern void HSD_JObjSetCurrent(void*);
extern void HSD_JObjMakePositionMtx(void*,void*,void*);
extern void HSD_PObjClearMtxMark(void*,u32);
extern void HSD_PObjDisp(void*,void*,void*,u32);
extern void HSD_StateInvalidate(u32);
extern u32 HSD_LObjGetLightMaskDiffuse(void);
extern s32 HSD_LObjGetLightMaskSpecular(void), HSD_LObjGetLightMaskAlpha(void);
extern void *HSD_LObjGetActiveByIndex(s32 idx);
extern gptr colo_xd_texture_alloc(u32 size);
extern void colo_gx_invalidate(gptr addr,u32 len);
extern void colo_GXInitTexObj(gptr obj,gptr image,u16 width,u16 height,u32 format,u32 wrap_s,u32 wrap_t,u8 mipmap);
extern void colo_GXLoadTexObj(gptr obj,u32 id);
extern void colo_GXSetChanAmbColor(u32 ch,u32 c), colo_GXSetChanMatColor(u32 ch,u32 c);
extern void GXInitLightPos(void*,f32,f32,f32), GXInitLightDir(void*,f32,f32,f32), GXInitLightAttn(void*,f32,f32,f32,f32,f32,f32);
extern void GXInitLightColor(void*,MvRgba), GXLoadLightObjImm(void*,u32);
extern void *HSD_CObjGetCurrent(void), *HSD_CObjGetViewingMtxPtr(void*);
extern void GXSetNumChans(u8), GXSetNumTexGens(u8), GXSetNumTevStages(u8), GXSetNumIndStages(u8);
extern void GXSetChanCtrl(u32 chan,u8 on,u32 amb,u32 mat,u32 lights,u32 diffuse,u32 attn);
extern void GXSetTexCoordGen2(u32 coord,u32 func,u32 src,u32 mtx,u8 normalize,u32 post);
extern void GXSetTevOrder(u32 stage,u32 coord,u32 map,u32 chan), GXSetTevDirect(u32 stage), GXSetTevSwapMode(u32 stage,u32 ras,u32 tex);
extern void GXSetTevColorIn(u32 stage,u32 a,u32 b,u32 c,u32 d), GXSetTevAlphaIn(u32 stage,u32 a,u32 b,u32 c,u32 d);
extern void GXSetTevColorOp(u32 stage,u32 op,u32 bias,u32 scale,u8 clamp,u32 reg), GXSetTevAlphaOp(u32 stage,u32 op,u32 bias,u32 scale,u8 clamp,u32 reg);
extern void GXSetBlendMode(u32 type,u32 src,u32 dst,u32 op), GXSetZMode(u8 on,u32 func,u8 update), GXSetZCompLoc(u8 before);
extern void GXSetAlphaCompare(u32 c0,u8 r0,u32 op,u32 c1,u8 r1), GXSetColorUpdate(u8), GXSetAlphaUpdate(u8);
/* The table: n.v with its sign from left to right. Below 0 the upper half is all light, as a front whose normal looks away already
 * at the outline; the lower half is the right side mirrored, for the parts drawn from both sides (a Frosmoth's wings, 30 looks). */
#define MVRIM_STEPS 64
#define MVRIM_BYTES (2*MVRIM_STEPS*8*4)
static struct { gptr mem; f32 made[2][5]; u32 move; int parts,sides; } mvrim;       /* sides: 1 and 2, those of the part before; 0: another's light */
static void mvrim_texel(gptr tex,int x,int row,const u8 c[4])
{
    const gptr at=tex+(u32)(row/4*(2*MVRIM_STEPS/4)+x/4)*64u+2u*(u32)(row%4*4+x%4);
    wr8(at,c[3]);wr8(at+1,c[0]);wr8(at+32,c[1]);wr8(at+33,c[2]);
}
static gptr mvrim_table(int w,const f32 rim[5])
{
    static const f32 shown[4]={.1f,.3f,.55f,.85f};
    if(!mvrim.mem && !(mvrim.mem=colo_xd_texture_alloc(2*(MVRIM_BYTES+32))))return 0;
    const gptr tex=mvrim.mem+(u32)w*(MVRIM_BYTES+32), obj=tex+MVRIM_BYTES;
    if(mvrim.move!=mv.started){mvrim.move=mv.started;memset(mvrim.made,0,sizeof mvrim.made);}      /* (a state loaded meanwhile has an older one) */
    if(rd8(obj+0x1f) && !memcmp(mvrim.made[w],rim,sizeof mvrim.made[w]))return obj;
    memcpy(mvrim.made[w],rim,sizeof mvrim.made[w]);
    for(int i=0;i<MVRIM_STEPS;i++){
        const f32 k=mvpose_clamp(rim[3]*powf(1.f-(i+.5f)/MVRIM_STEPS,rim[4]),0.f,1.f);
        f32 y[3][4],mean[3]={0,0,0},x0=0.f,xx=0.f,xy=0.f;
        for(int n=0;n<4;n++)x0+=.25f*shown[n];
        for(int j=0;j<3;j++)for(int n=0;n<4;n++){
            y[j][n]=fminf(1.f,mvtone_show((1.f-k)*powf(shown[n],2.2f)+k*rim[j]));mean[j]+=.25f*y[j][n];
        }
        for(int j=0;j<3;j++)for(int n=0;n<4;n++){xy+=(shown[n]-x0)*(y[j][n]-mean[j]);if(!j)xx+=3.f*(shown[n]-x0)*(shown[n]-x0);}
        const f32 keep=mvpose_clamp(xy/xx,0.f,1.f);
        u8 c[4];
        for(int j=0;j<3;j++)c[j]=(u8)(mvpose_clamp(mean[j]-keep*x0,0.f,1.f)*255.f+.5f);
        c[3]=(u8)((1.f-keep)*255.f+.5f);
        for(int row=0;row<8;row++){
            mvrim_texel(tex,MVRIM_STEPS+i,row,c);
            if(row>3)mvrim_texel(tex,MVRIM_STEPS-1-i,row,c);
            else if(!i)for(int x=0;x<MVRIM_STEPS;x++)mvrim_texel(tex,x,row,c);
        }
    }
    colo_gx_invalidate(tex,MVRIM_BYTES);
    colo_GXInitTexObj(obj,tex,2*MVRIM_STEPS,8,6,0,0,0);
    return obj;
}
/* HSD_JObjDispAll's walk, with the parts alone */
static void mvrim_parts(gptr j,void *view,u32 flags,u32 mode,int deep)
{
    const u32 f=rd32(j+0x14);
    if(f&0x1000u)return;
    if((f&flags<<18) && !(f&0x4030u) && (f&0x80u)){
        u8 at[48] __attribute__((aligned(16)));
        HSD_JObjMakePositionMtx(G(j),view,at);
        HSD_JObjSetCurrent(G(j));
        HSD_PObjClearMtxMark(0,0);
        for(gptr d=rd32(j+0x18);mvtone_ram(d);d=rd32(d+4)){
            if((rd32(d+0x14)&1u) || !(rd32(d+0x14)&flags<<1))continue;
            for(gptr p=rd32(d+0xc);mvtone_ram(p);p=rd32(p+4)){
                const int sides=rd16(p+0xc)&0xC000u ? 1 : 2;                     /* (it leaves out one of them) */
                if(mvrim.sides && mvrim.sides!=sides){mvrim.sides=sides;colo_GXSetChanAmbColor(4,sides>1 ? 0x80C00000u : 0x80400000u);}
                HSD_PObjDisp(G(p),view,at,mode);mvrim.parts++;
            }
        }
        HSD_JObjSetCurrent(0);
    }
    if((f&flags<<28) && deep<64)for(gptr c=rd32(j+0x10);mvtone_ram(c);c=rd32(c+8))mvrim_parts(c,view,flags,mode,deep+1);
}
/* the light the scene has loaded under an id: its own for the diffuse light or the one for its gloss */
static gptr mvrim_owner(u32 light)
{
    for(s32 i=0;i<8;i++){
        const gptr l=(gptr)(uintptr_t)HSD_LObjGetActiveByIndex(i);
        if(!mvtone_ram(l))continue;
        if(rd32(l+0x4c)==light)return l+0x50;
        if(rd32(l+0x90)==light)return l+0x94;
    }
    return 0;
}
static void mvrim_draw(int w,const f32 rim[5],void *jobj,void *view,u32 flags,u32 mode)
{
    /* (a battle's bodies are drawn without a view matrix of their own: the camera's then, as HSD_JObjDispDObj has it) */
    if(!view){void *const camera=HSD_CObjGetCurrent();if(camera)view=HSD_CObjGetViewingMtxPtr(camera);}
    /* A light the scene has no use for; XD's arenas have all eight, there the last one is lent and loaded again after the draw. */
    u32 light=0x80u;const u32 taken=HSD_LObjGetLightMaskDiffuse()|(u32)HSD_LObjGetLightMaskSpecular()|(u32)HSD_LObjGetLightMaskAlpha();
    while(light && (light&taken))light>>=1;
    gptr lent=0;
    if(!light)for(light=0x80u;light && !(lent=mvrim_owner(light));)light>>=1;
    const gptr obj=light && jobj && view ? mvrim_table(w,rim) : 0;
    if(!obj)return;
    /* n.v with its sign, by corner, as half and half of the channel's red (its green is the table's half: mvrim_parts) */
    u32 lamp[16]={0};const MvRgba half={127,0,0,255};
    GXInitLightAttn(lamp,1.f,0.f,0.f,1.f,0.f,0.f);GXInitLightPos(lamp,0.f,0.f,0.f);GXInitLightDir(lamp,0.f,0.f,-1.f);
    GXInitLightColor(lamp,half);GXLoadLightObjImm(lamp,light);
    GXSetNumChans(1);colo_GXSetChanAmbColor(4,0x80400000u);colo_GXSetChanMatColor(4,0xFFFFFFFFu);
    GXSetChanCtrl(4,1,0,0,light,1,2);                             /* (signed, no falling off) */
    GXSetNumTexGens(1);GXSetTexCoordGen2(0,10,19,60,0,125);       /* the table is looked up with it */
    colo_GXLoadTexObj(obj,0);
    GXSetNumIndStages(0);GXSetNumTevStages(1);GXSetTevDirect(0);GXSetTevSwapMode(0,0,0);
    GXSetTevOrder(0,0,0,0xFF);
    GXSetTevColorIn(0,15,15,15,8);GXSetTevColorOp(0,0,0,0,1,0);
    GXSetTevAlphaIn(0,7,7,7,4);GXSetTevAlphaOp(0,0,0,0,1,0);
    GXSetBlendMode(1,1,5,0);GXSetZMode(1,2,0);GXSetZCompLoc(1);
    GXSetAlphaCompare(7,0,0,7,0);GXSetColorUpdate(1);GXSetAlphaUpdate(0);
    mvrim.parts=0;mvrim.sides=1;
    mvrim_parts((gptr)(uintptr_t)jobj,view,flags,mode,0);
    mvrim.sides=0;
    if(lent)GXLoadLightObjImm(G(lent),light);
    HSD_StateInvalidate(~0u);
    if(mvfx_log()){
        static u32 told[2];
        const u32 key=mv.nat*64u+(u32)(mvp.last/8&63);
        if(told[w]!=key){
            told[w]=key;
            colo_log("moves tone: move-%u at %d: light on the %s's edge %.2f %.2f %.2f by %.2f, power %.1f; %d parts, light %x%s\n",mv.nat,mvp.last,
                w?"target":"user",(double)rim[0],(double)rim[1],(double)rim[2],(double)rim[3],(double)rim[4],mvrim.parts,light,lent?" lent":"");
        }
    }
}
