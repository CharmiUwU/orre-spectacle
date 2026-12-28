/* Apply Sword motion to the active XD character for the duration of each
   HSD render pass. No trainer model is allocated or loaded here. */
typedef struct {
    u32 n,frames;
    f32 cm;
    u32 socket;
    s32 parent[128];
    f32 *keys;
} XdMotion;
typedef struct {
    f32 view[3][4],fov,scale,back[4],fade[4],trainer,lift;
} XdCam;
static struct {
    XdMotion rigs[2],*rig;
    XdCam cameras[2][1248];
    int ready,frame,active,draws,submitted;
    gptr root,nodes[128],bound,trainer_bound;
    f32 org[3],axes[3][3],cm,full;
    f32 ball[3],follow[3];     /* how far from its file's place the thrown ball is drawn: in the thrower's own palm (trainer space, cm); how much of that the close shot of it goes along with */
} xdm;
/* The camera and keys stay on their original VI ticks. This switch allows
   paired captures of the old and new presentation with the same binary. */
int xdmax_polish(void) {
    static int enabled=-1;
    if(enabled<0) {
        const char* e=getenv("XD_MAX_POLISH");
        enabled=!e || strcmp(e,"0")!=0;
    }
    return enabled;
}
static FILE *xdmax_open(const char *name) {
    char p[2048];
    const char *d=getenv("XD_MAX_ASSETS");
    if(!d || snprintf(p,sizeof p,"%s/%s",d,name)>=(int)sizeof p)return NULL;
    return fopen(p,"rb");
}
static int xdmax_load(void) {
    if(xdm.ready)return xdm.ready>0;
    xdm.ready=-1;
    // Leave XD's own entrance in charge if the cinematic assets are missing.
    FILE *fp=xdmax_open("max-ball.ract");
    if(!fp)return 0;
    unsigned char magic[16];
    int props=fread(magic,1,16,fp)==16 && !memcmp(magic,"RACT",4) && magic[8]==2;
    fclose(fp);
    if(!props || !(fp=xdmax_open("eg_ball01.mptf")))return 0;
    props=fread(magic,1,16,fp)==16 && !memcmp(magic,"MPTF",4);
    fclose(fp);
    if(!props)return 0;
    fp=xdmax_open("camera.bin");
    if(!fp)return 0;
    u32 h[8];
    int ok=sizeof(XdCam)==96 && fread(h,4,8,fp)==8 && !memcmp(h,"SMAX",4) &&
        h[1]==1 && h[2]==1248 && h[3]==2 && h[4]==450 && h[5]==502 && h[7]==1036 &&
        fread(xdm.cameras,1,sizeof xdm.cameras,fp)==sizeof xdm.cameras;
    fclose(fp);
    if(!ok || !(fp=xdmax_open("throw.bin")))return 0;
    ok=fread(h,4,4,fp)==4 && !memcmp(h,"XDMO",4) && h[1]==1 && h[2]==2 && h[3]==450;
    for(int i=0;ok && i<2;i++){
        XdMotion* clip=&xdm.rigs[i];
        ok=fread(clip,1,16,fp)==16 && clip->n>8 && clip->n<=128 && clip->frames==450 &&
           clip->socket<2 && clip->cm>0 && clip->cm<1 && fread(clip->parent,4,clip->n,fp)==clip->n;
        if(!ok || clip->parent[0]!=-1){ok=0;break;}
        for(u32 j=1;j<clip->n;j++)if(clip->parent[j]<0 || clip->parent[j]>=(int)j)ok=0;
        if(!ok)break;
        size_t nf=(size_t)clip->n*450*12;
        clip->keys=malloc(nf*sizeof(f32));
        ok=clip->keys && fread(clip->keys,4,nf,fp)==nf;
        for(size_t k=0;ok && k<nf;k++)if(!isfinite(clip->keys[k]))ok=0;
    }
    fclose(fp);
    if(ok)xdm.ready=1;
    return ok;
}
static int xdmax_tree(gptr j,s32 *parents,int par,int n) {
    while(j && n<128){
        const int index=n++;
        xdm.nodes[index]=j;parents[index]=par;
        n=xdmax_tree(rd32(j+0x10),parents,index,n);
        j=rd32(j+8);
    }
    return n;
}
extern gptr GSmodelGetBound(gptr);
extern unsigned GXPC_FrameCount(void);
/* A Z-Power dance can pose the same live trainer without activating
 * a Max entrance or submitting its ball and particle passes. */
static gptr zdance_bound;
static int (*zdance_draw_pass)(void *,void *,u32,u32);
int xdmax_visible(gptr b){
    return b && (b==zdance_bound || (xdm.active && (b==xdm.bound || b==xdm.trainer_bound)));
}
static f32 xdmax_ramp(int t,int a,int b) {
    f32 r=(f32)(t-a)/(b-a);
    return r<=0.f ? 0.f : (r>=1.f ? 1.f : r*r*(3.f-2.f*r));
}
/* Keep the game's fade over the handoff. A form swap delays the final
   script command by a variable number of ticks. Releasing at a hardcoded
   frame exposes two intermediate battle cameras and a stormless sky. */
extern void fadeSetToBlackOutIfNotBlack(f32 seconds);
extern void fadeSetToBlackInIfBlack(f32 seconds);
static struct { int held; u32 until; } xdfade;
static void xdmax_fade_tick(int reset) {
    if(xdfade.held && (reset || (s32)(g8d_now()-xdfade.until)>=0)) {
        xdfade.held=0;
        fadeSetToBlackInIfBlack(reset ? .02f : .30f);
    }
}
static void xdmax_release(void) {
    if(xdfade.held)xdfade.until=g8d_now()+5;
}
#include "xd_masters.inc"
static int xdm_converted;      /* the thrower is a converted trainer (md), posed from Wes's rig */
static int xdmax_bind(gptr model,int f,f32 height) {
    if(!model || f<0 || f>=1036)return 0;
    if(!xdmax_load()){
        static int said;   /* (merge: say it loudly, once a game) */
        if(!said++)colo_log("[XD Max] FALLBACK: the runtime files in XD_MAX_ASSETS (%s) are missing or not valid: the previous entrance plays\n",getenv("XD_MAX_ASSETS")?getenv("XD_MAX_ASSETS"):"not set");
        return 0;
    }
    gptr root=rd32(model+((rd32(model)&0x80)?0x14:0xc));
    if(!root)return 0;
    if(root!=xdm.root || f<xdm.frame) {
        xdm.root=root; xdm.rig=NULL; xdm.draws=xdm.submitted=0; xdm.full=height>1.f && isfinite(height)?height:85.f;
        s32 parents[128];
        int n=xdmax_tree(root,parents,-1,0);
        for(int i=0;i<2;i++)if(n==(int)xdm.rigs[i].n && !memcmp(parents,xdm.rigs[i].parent,n*4))xdm.rig=&xdm.rigs[i];
        xdm_converted=0; memset(xdm.follow,0,sizeof xdm.follow);
        if(!xdm.rig && md_start(root))for(int i=0;i<2;i++)if(xdm.rigs[i].n==63){xdm.rig=&xdm.rigs[i];xdm_converted=1;}
        colo_log("[XD Max] Live trainer %08x, root %08x, %d joints, match %d, height %.1f\n",model,root,n,xdm.rig!=NULL,height);
        if(!xdm.rig)colo_log("[XD Max] FALLBACK: trainer %08x has %d joints, neither Michael's 85 nor Wes's 63 hierarchy: the previous entrance plays\n",model,n);   /* (merge: said loudly) */
    }
    xdm.frame=f;
    return xdm.rig!=NULL;
}
static int xdmax_track(gptr model,gptr giant,int f,const f32* ot,const f32* feet,const f32* ex,const f32* ez,
                       f32 height,f32* eye,f32* at,f32* fov) {
    if(!xdmax_bind(model,f,height))return 0;
    xdm.active=1;
    // The last release key is still in trainer space. The landing
    // camera table switches one tick before the ball changes space.
    const XdCam* cam=&xdm.cameras[0][f==449?448:f];
    const int trainer=f<450;
    xdm.bound=giant?GSmodelGetBound(giant):0;
    xdm.trainer_bound=GSmodelGetBound(model);
    /* Tick zero prepares the first draw in the same retrace as tick one. */
    if(f>0 && getenv("XD_THROW_LOG"))colo_log("[XD Max] sample %d frame %u clock %u\n",f,GXPC_FrameCount(),colo_retrace_count());
    xdm.cm=trainer?xdm.rig->cm:xdm.full/dxh_env("XD_THROW_HEIGHT",2290.f);
    memcpy(xdm.org,trainer?ot:feet,12);
    for(int k=0;k<3;k++){
        xdm.axes[k][0]=ex[k]; xdm.axes[k][1]=(k==1); xdm.axes[k][2]=ez[k];
        eye[k]=xdm.org[k]; at[k]=0;
        for(int j=0;j<3;j++){
            f32 origin=0;
            for(int i=0;i<3;i++)origin-=cam->view[i][j]*cam->view[i][3];
            eye[k]+=xdm.cm*xdm.axes[k][j]*origin;
            at[k]-=xdm.axes[k][j]*cam->view[2][j]*20.f;
        }
        at[k]+=eye[k];
    }
    if(xdmax_polish() && f>=1032 && !xdfade.held && dxh_cam_end()==1036) {
        fadeSetToBlackOutIfNotBlack((1036-f)/60.f);
        xdfade.held=1;
        xdfade.until=g8d_now()+60; /* also release if the script was interrupted */
    }
    *fov=cam->fov;
    if(f>=849){
        float r=f<950?(950-f)/101.f:0.f;
        at[1]+=0.9f+2.6f*r*r*(3.f-2.f*r);
        *fov*=1.15f;
    }
    if(trainer){
        // Give both of XD's silhouettes headroom on a 4:3 display.
        float windup=xdmax_ramp(f,243,287)*(1.f-xdmax_ramp(f,401,428));
        float recall=xdmax_ramp(f,32,51)*(1.f-xdmax_ramp(f,83,106));
        *fov*=dxh_env("XD_THROW_LENS",1.08f)+.115f*windup+.065f*recall;
        if(xdmax_polish()) {
            /* A small arc around the authored line of sight reveals the
               palm at contact and clears the enlarged ball from the wrist.
               Resolve the offset in camera space for both trainer sides. */
            const float grip=xdmax_ramp(f,98,130)*(1.f-xdmax_ramp(f,223,265));
            const float lift=xdmax_ramp(f,260,284)*(1.f-xdmax_ramp(f,330,362));
            const float dx=8.f*grip+16.f*lift, dy=4.f*grip-9.f*lift;
            const float focus=(44.f+38.f*lift)*xdm.cm;
            for(int k=0;k<3;k++) {
                float offset=0.f;
                for(int j=0;j<3;j++)offset+=xdm.axes[k][j]*(cam->view[0][j]*dx+cam->view[1][j]*dy);
                eye[k]+=xdm.cm*offset;
                at[k]+=xdm.cm*offset*(1.f-20.f/focus);
            }
            *fov*=1.f+.036f*grip+.04f*lift;
        }
        if(xdm_converted && mh.on) {
            /* The close shot of the ball is made for Wes's hand. It goes along with that of a trainer whose hand is elsewhere
               (a child's is half a metre lower: only empty air would be in the picture), but never lower than it was made. */
            const float along=xdm.cm*xdmax_ramp(f,30,44)*(1.f-xdmax_ramp(f,398,430));
            for(int k=0;k<3;k++) {
                float go=0.f;
                for(int j=0;j<3;j++)go+=xdm.axes[k][j]*xdm.follow[j];
                eye[k]+=along*go; at[k]+=along*go;
            }
            const float low=xdm.org[1]+16.f*xdm.cm-eye[1];
            if(low>0.f){eye[1]+=low; at[1]+=low*(1.f-20.f/(85.f*xdm.cm));}
        }
    } else if(f<471){
        // The release cuts from a 14 cm prop into a 28 cm falling prop.
        // Track its descent all the way to the authored landing camera.
        float r=(f-449)/22.f;
        float elevation=.65f*(1.f-r*r);
        float span=hypotf(at[0]-eye[0],at[2]-eye[2]);
        at[1]=eye[1]+span*tanf(atan2f(at[1]-eye[1],span)+elevation);
    } else if(f<688){
        // XD grows the grounded combatant in place. Compensate for the
        // authored floating start, then meet the wide shot before impact.
        at[1]-=2.75f*xdmax_ramp(f,500,542)*(1.f-xdmax_ramp(f,585,688));
    }
    return 1;
}
/* Light the RED trainer as XD lights the BLUE one. Sword's shots are authored once, in the trainer's own frame
   (ez toward the field's centre), so every RED shot is the BLUE one turned half a turn about the vertical; XD's
   battle lights do not turn with it. Wes was lit from the far side, his back and the undersides the low cameras
   see left to XD's dim fill lights. For his own draw the battle's lights (position and interest) turn the same
   half turn about the field's centre, then go back before anything else draws. XD_MAX_TRAINER_RELIGHT=0: off. */
extern void* HSD_CObjGetCurrent(void);
extern void HSD_LObjSetupInit(void*);
extern int HSD_LObjGetNbActive(void);
extern void* HSD_LObjGetActiveByIndex(int);
static struct { gptr cobj,w[24],light[9]; u32 rgba[9]; f32 p[24][3]; int n,colors; } xdl;
static float xdmax_spill(int f) {
    // Two short impulses at charge and a softer sustained reflection
    // from the enlarged shell until it leaves the throwing hand.
    const float band=xdmax_ramp(f,100,122)*(1.f-xdmax_ramp(f,124,153));
    const float flare=xdmax_ramp(f,210,232)*(1.f-xdmax_ramp(f,237,261));
    const float shell=xdmax_ramp(f,245,266)*(1.f-xdmax_ramp(f,396,421));
    return .85f*band+flare+.62f*shell;
}
static int xdmax_relight(int on){
    if(!on){
        for(int i=xdl.n-1;i>=0;i--)for(int k=0;k<3;k++)wrf32(xdl.w[i]+0xC+4*k,xdl.p[i][k]);
        for(int i=xdl.colors-1;i>=0;i--)wr32(xdl.light[i]+0x10,xdl.rgba[i]);
        if(xdl.n || xdl.colors)HSD_LObjSetupInit((void*)(uintptr_t)xdl.cobj);
        xdl.n=xdl.colors=0;return 0;
    }
    xdl.n=xdl.colors=0;
    const int turn=xdm.axes[0][2]<0.f;
    const float spill=xdmax_polish()?xdmax_spill(xdm.frame):0.f;
    if(!turn && spill<=0.f)return 0;
    const char* e=getenv("XD_MAX_TRAINER_RELIGHT");
    if(e && !strcmp(e,"0"))return 0;
    xdl.cobj=(gptr)(uintptr_t)HSD_CObjGetCurrent();
    if(!xdl.cobj)return 0;
    const int n=HSD_LObjGetNbActive();
    for(int i=0;i<n;i++){
        const gptr o=(gptr)(uintptr_t)HSD_LObjGetActiveByIndex(i);
        if(o && spill>0.f && xdl.colors<9) {
            // HSD_LObj::color (the source, not hw_color). Save all four
            // channels, vary only the incident RGB for the trainer pass.
            xdl.light[xdl.colors]=o;
            xdl.rgba[xdl.colors++]=rd32(o+0x10);
            const float gain[]={1.f+.38f*spill,1.f-.20f*spill,1.f+.095f*spill};
            for(int c=0;c<3;c++)wr8(o+0x10+c,(u8)fminf(255.f,.5f+gain[c]*rd8(o+0x10+c)));
        }
        if(!turn)continue;
        for(int k=0;o && k<2 && xdl.n<24;k++){
            const gptr w=rd32(o+0x18+4*k);
            int seen=!w || (rd32(w+8)&1);   /* (a joint-relative place would need its joint: left alone) */
            for(int j=0;j<xdl.n && !seen;j++)seen=xdl.w[j]==w;
            if(seen)continue;
            xdl.w[xdl.n]=w;
            for(int c=0;c<3;c++)xdl.p[xdl.n][c]=rdf32(w+0xC+4*c);
            wrf32(w+0xC,-xdl.p[xdl.n][0]);wrf32(w+0x14,-xdl.p[xdl.n][2]);
            xdl.n++;
        }
    }
    if(!xdl.n && !xdl.colors)return 0;
    HSD_LObjSetupInit((void*)(uintptr_t)xdl.cobj);
    static int said;
    if(turn && !said++)colo_log("[XD Max] the RED trainer's lights: %d battle light places turned with the shots (XD_MAX_TRAINER_RELIGHT=0: off)\n",xdl.n);
    return 1;
}
/* Close the hand around the small ball before it unfolds. Rotate in
   the wrist basis, including its child joints, without translating the
   wrist or scaling any bones. The two bind poses use opposite palm axes. */
static void xdmax_grip(const float *w,const float *v,float a,float *dst) {
    const float c=cosf(a)-1.f,s=sinf(a);
    float inv[2]={};
    for(int i=0;i<3;i++)for(int j=0;j<2;j++)inv[j]+=w[i*4+j]*w[i*4+j];
    if(inv[0]<1.e-7f || inv[1]<1.e-7f){memcpy(dst,v,48);return;}
    inv[0]=1.f/sqrtf(inv[0]); inv[1]=1.f/sqrtf(inv[1]);
    for(int k=0;k<4;k++) {
        float x=0.f,y=0.f;
        for(int i=0;i<3;i++){
            const float p=v[i*4+k]-(k==3?w[i*4+3]:0.f);
            x+=p*w[i*4]*inv[0];y+=p*w[i*4+1]*inv[1];
        }
        for(int i=0;i<3;i++)dst[i*4+k]=v[i*4+k]+(c*x-s*y)*w[i*4]*inv[0]+(s*x+c*y)*w[i*4+1]*inv[1];
    }
}
/* The great ball in Wes's hand. The throw's file has it in Michael's palm, 15 cm out of the hand (its radius is 13.65 cm), but on Wes's skeleton with its middle 4 cm from his
   wrist, so that his hand is inside it and his other hand misses it; thrown, it then flies beside its line. It is drawn in his palm and on that line. COLO_MAX_BALL_PALM=0: as the file has it. */
static void xdmax_palm(const float *keys,int wes) {
    static int on=-1;
    if(on<0){const char *e=getenv("COLO_MAX_BALL_PALM");on=!(e && *e=='0');}
    const int t=xdm.frame;
    xdm.ball[0]=xdm.ball[1]=xdm.ball[2]=0.f;
    if(!on || !wes || t<262)return;
    if(t<=MH_HELD) {
        const float u=fminf(1.f,(t-262)/83.f),grown=fminf(1.f,(t-261)/9.f);
        const float x=8.1f-(6.8f-.4f*u),y=-(5.55f+9.85f*grown)+(4.5f-.72f*u);
        const float *m=keys+12*42;
        for(int k=0;k<3;k++)xdm.ball[k]=m[4*k]*x*grown+m[4*k+1]*y;
    } else {
        static const float line[3]={-11.3f,14.7f,-.3f};
        memcpy(xdm.ball,line,sizeof line);
    }
}
extern void __real_HSD_JObjDispAll(void*,void*,u32,u32);
#include "xd_wideuse.inc"
static int mvfx_pose_draw(void*,void*,u32,u32);
#include "motion_blend.inc"
#include "xd_gmaxloop.inc"
#include "sleep_eyes.inc"
#include "xd_blink.inc"
static void xd_pose_draw(void*,void*,u32,u32);
static int mxp_tone_begin(gptr root,u32 mode);
static void mvtone_end(void);
void __wrap_HSD_JObjDispAll(void* jobj,void* view,u32 flags,u32 mode){
    /* between two motions a battler is drawn part way from one to the other, whatever else poses it below */
    static MblSave save;
    const int between=mbl_begin((gptr)(uintptr_t)jobj,&save);
    static GlpSave clip;                                             /* (the clip that always runs on a giant: host/xd_gmaxloop.inc) */
    const int runs=glp_begin((gptr)(uintptr_t)jobj,&clip);
    static SlpSave lids;                                             /* (a sleeper's eyes are shut: host/sleep_eyes.inc) */
    const int sleeps=slp_begin((gptr)(uintptr_t)jobj,&lids);
    static BlkSave eyes;                                             /* (a converted trainer blinks: host/xd_blink.inc) */
    const int looks=blk_begin((gptr)(uintptr_t)jobj,&eyes);
    const int bright=mxp_tone_begin((gptr)(uintptr_t)jobj,mode);     /* (a return's blaze: host/max_points.inc) */
    xd_pose_draw(jobj,view,flags,mode);
    if(bright)mvtone_end();
    if(looks)blk_end(&eyes);
    if(sleeps)slp_end(&lids);
    if(runs)glp_end(&clip);
    if(between)mbl_restore(&save);
}
static void xd_pose_draw(void* jobj,void* view,u32 flags,u32 mode){
    if(xdwide_draw(jobj,view,flags,mode))return;
    if(zdance_draw_pass && zdance_draw_pass(jobj,view,flags,mode))return;
    if(max_pose_center(jobj,view,flags,mode))return;
    if(mvfx_pose_draw(jobj,view,flags,mode))return;
    if(!xdm.active || !xdm.rig || (u32)(uintptr_t)jobj!=xdm.root){
        mth_draw(jobj,view,flags,mode);return;
    }
    /* The landing is a solo shot. Keep the trainer's update and game object
       live behind it, then let XD own its visibility at camera release. */
    if(xdm.frame>=450)return;
    if(!xdm.draws++)colo_log("[XD Max] Animating existing HSD root %08x pass %u, tick %d\n",xdm.root,flags,xdm.frame);
    u8 saved[128][48];u32 old[128];
    const XdMotion* clip=xdm.rig;
    const float* keys=clip->keys+12*clip->n*xdm.frame;
    const int wes=clip->socket==1 && clip->n==63;
    const u32 wrist=wes?42:62;
    xdmax_palm(keys,wes);
    const float grip=xdmax_polish() && (wes || clip->n==85) ?
        (wes ? -.185f : .10f)*xdmax_ramp(xdm.frame,54,95)*(1.f-xdmax_ramp(xdm.frame,224,263)) : 0.f;
    if(xdm_converted){
        /* Wes's pose, his hand closed round the ball as below, then every joint of the converted trainer from it */
        static f32 posed[MD_RIG*12]; static u8 kept[MD_MAX+4][48]; static u32 flag[MD_MAX+4];
        for(u32 i=0;i<clip->n && i<MD_RIG;i++){
            if(grip && !mh.on && i>=wrist && i<=45u)xdmax_grip(keys+12*wrist,keys+12*i,grip,posed+12*i);      /* (hands of its own close round the ball themselves) */
            else memcpy(posed+12*i,keys+12*i,48);
        }
        md_pose(posed,MH_THROW,xdm.frame,1,keys+12*clip->n,12*(int)clip->n,(int)clip->frames-1-xdm.frame);
        if(mh.on)for(int k=0;k<3;k++){const f32 own=mh.shift[k]/xdm.cm; if(xdm.frame<=MH_HELD)xdm.follow[k]=own-xdm.ball[k]; xdm.ball[k]=own;}
        const int joints=md.n+md.extra;
        for(int i=0;i<joints;i++){
            const gptr j=md.jobj[i]; flag[i]=rd32(j+0x14); memcpy(kept[i],G(j+0x44),48); wr32(j+0x14,flag[i]&~0x40u);
            for(int k=0;k<3;k++){
                const float* a=xdm.axes[k];
                for(int c=0;c<3;c++)wrf32(j+0x44+16*k+4*c,a[0]*md.rot[i][3*c]+a[1]*md.rot[i][3*c+1]+a[2]*md.rot[i][3*c+2]);
                wrf32(j+0x44+16*k+12,a[0]*md.at[i][0]+a[1]*md.at[i][1]+a[2]*md.at[i][2]+xdm.org[k]);
            }
        }
        const int lit=xdmax_relight(1);
        mth_draw(jobj,view,flags,mode);
        if(lit)xdmax_relight(0);
        for(int i=0;i<joints;i++){const gptr j=md.jobj[i];memcpy(G(j+0x44),kept[i],48);wr32(j+0x14,flag[i]);}
        return;
    }
    for(u32 i=0;i<clip->n;i++) {
        const float* v=keys+12*i;
        float adjusted[12];
        // Michael's accessory sockets 7, 8 and 21 duplicate 63 and 62.
        if(grip && ((i>=wrist && i<=(wes ? 45u : 66u)) || (!wes && (i==7 || i==8 || i==21)))){
            xdmax_grip(keys+12*wrist,v,grip,adjusted);
            v=adjusted;
        }
        gptr j=xdm.nodes[i]; old[i]=rd32(j+0x14);
        memcpy(saved[i],G(j+0x44),48);
        wr32(j+0x14,old[i]&~0x40u);
        for(int k=0;k<3;k++){
            const float* a=xdm.axes[k];
            for(int c=0;c<4;c++){
                f32 x=a[0]*v[c]+a[1]*v[4+c]+a[2]*v[8+c];
                wrf32(j+0x44+16*k+4*c,x+(c==3?xdm.org[k]:0.f));
            }
        }
    }
    const int relit=xdmax_relight(1);
    __real_HSD_JObjDispAll(jobj,view,flags,mode);
    if(relit)xdmax_relight(0);
    for(u32 i=0;i<clip->n;i++) {
        gptr j=xdm.nodes[i];memcpy(G(j+0x44),saved[i],48);wr32(j+0x14,old[i]);
    }
}
/* Called once from XD's native battle particle pass with the live HSD view. */
extern int xd_max_draw_impl(const f32*,f32,int,int,const f32*,const f32*,const f32*,const f32*,int);
extern void xd_max_ahead_impl(void);
// An XD layer goes into the game's FIFO first. Keep snapshots at GX NOPs
// in that layer so the pose, camera and props reach the same framebuffer.
extern void *GXPC_FifoRecordPtr(void);
extern void GXPC_Write8(u8);
extern u32 GXPC_FifoRun(const void *,u32);
typedef struct {
    gptr address;
    f32 view[3][4],lens[5],unit,ball[3];
    int tick,side,part;
    const XdCam* camera;
} XdMaxPass;
enum { XD_MAX_QUEUE = 8 };
static XdMaxPass xdq[XD_MAX_QUEUE];
static unsigned xdqueued;
static int xdmax_submit(const XdMaxPass* p){
    return xd_max_draw_impl(&p->view[0][0],p->unit,p->tick,p->side,p->camera->back,p->camera->fade,p->lens,p->ball,p->part);
}
u32 xd_max_run_fifo(const u8* bytes,gptr start,u32 first,gptr base,u32 second) {
    const u32 total=first+second;
    u32 cursor=0;
    static int ahead;
    if(!ahead && GXPC_FrameCount()>=4){ahead=1;xd_max_ahead_impl();}
    while(xdqueued){
        u32 next=total;
        XdMaxPass *pass=NULL;
        for(int i=0;i<XD_MAX_QUEUE;i++){
            gptr a=xdq[i].address;
            if(!a)continue;
            u32 pos=a-start<first ? a-start : (a-base<second ? first+(a-base) : total);
            if(pos>=cursor && pos<next){pass=&xdq[i];next=pos;}
        }
        if(!pass)break;
        pass->address=0;xdqueued--;
        if(bytes[next])continue;
        u32 count=next+1-cursor;
        u32 used=GXPC_FifoRun(bytes+cursor,count);
        cursor+=used;
        if(used!=count)return cursor;
        xdmax_submit(pass);
    }
    return cursor+GXPC_FifoRun(bytes+cursor,total-cursor);
}
// A form swap can render an extra view during a single VI retrace.
// Only repeat the props when the trainer really was drawn again.
int colo_xd_max_new_pass(void) {
    return xdm.active && xdm.rig && xdm.frame<450 && xdm.draws!=xdm.submitted;
}
static int xdmax_pass(const void *raw,f32 fov,f32 aspect,f32 near_z,f32 far_z,int part) {
    // The last: how high the lowest thing under the arena's ceiling is over the
    // scene's floor, in its centimetres, 0 for none (gen8_dmxroof.inc).
    const f32 roof=g8d_roof(1);
    const f32 lens[]={fov,aspect,near_z,far_z,roof>0.f && xdm.cm>0.f?(roof-xdm.org[1])/xdm.cm:0.f};
    if(!raw || !xdm.active || !xdm.rig || xdm.frame<0 || xdm.frame>=1036)return 0;
    const XdCam *camera=&xdm.cameras[0][xdm.frame];
    f32 view[3][4];
    gptr ptr=(gptr)(uintptr_t)raw;
    for(int i=0;i<3;i++) {
        f32 row[4];
        for(int k=0;k<4;k++)row[k]=rdf32(ptr+16*i+4*k);
        for(int j=0;j<3;j++)view[i][j]=row[0]*xdm.axes[0][j]+row[1]*xdm.axes[1][j]+row[2]*xdm.axes[2][j];
        view[i][3]=(row[0]*xdm.org[0]+row[1]*xdm.org[1]+row[2]*xdm.org[2]+row[3])/xdm.cm;
    }
    if(part!=1)xdm.submitted=xdm.draws;
    XdMaxPass pass={0};
    pass.part=part;
    memcpy(pass.view,view,sizeof view);
    memcpy(pass.lens,lens,sizeof lens);
    if(xdm.frame<450)memcpy(pass.ball,xdm.ball,sizeof pass.ball);
    pass.unit=xdm.cm;pass.side=xdm.rig->socket;pass.tick=xdm.frame;pass.camera=camera;
    void* at=GXPC_FifoRecordPtr();
    if(!at)return xdmax_submit(&pass);
    pass.address=GA(at);
    for(int i=0;i<XD_MAX_QUEUE;i++){
        if(xdq[i].address)continue;
        xdq[i]=pass;xdqueued++;
        GXPC_Write8(0);
        return 1;
    }
    colo_log("[XD Max] missed FIFO marker at tick %d\n",xdm.frame);
    return 0;
}
/* The whirl over the giant is a sky. It is drawn with the other effects, after
   the Pokemon, as a wall just behind them; a ceiling that comes down before that
   wall cuts it in a straight line. Where the arena has a ceiling it is laid over
   the finished arena instead, before the first Pokemon (port_src/xd/backdrop.inc,
   the end of the arena's layer): under the ceiling and all that hangs from it,
   and the giant stands before it. The pass after the Pokemon then leaves it out. */
static int xdmax_sky_at;
s32 colo_xd_max_sky_here(void) {
    return xdm.active && xdm.rig && xdm.frame>=450 && xdm.frame<1036 && g8d_roof(1)>0.f;
}
void colo_xd_max_sky(const void *raw,f32 fov,f32 aspect,f32 near_z,f32 far_z) {
    if(colo_xd_max_sky_here() && xdmax_pass(raw,fov,aspect,near_z,far_z,1))xdmax_sky_at=xdm.frame;
}
int colo_xd_max_draw(const void *raw,f32 fov,f32 aspect,f32 near_z,f32 far_z) {
    const int laid=xdmax_sky_at && xdmax_sky_at==xdm.frame;
    xdmax_sky_at=0;
    return xdmax_pass(raw,fov,aspect,near_z,far_z,laid?2:0);
}
