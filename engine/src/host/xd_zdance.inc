/* Live XD trainer over the Ultra Sun battle sequence.  The trainer matrices
 * were retargeted from Ultra Sun's tracks (GARC 087) to the two exact XD
 * hierarchies. They are applied at draw only, leaving the trainer AI, idle
 * motion and all battle state running underneath. Included by xd_zfx.inc. */
enum { ZD_POSE=516, ZD_DURATION=1000, ZD_VARIANTS=35, ZD_GUESTS=16, ZD_RIGS=2, ZD_MAX=96 };
typedef struct {
    u32 joints;
    f32 cm;
    u32 wrist,elbow;
    s32 parents[ZD_MAX];
} ZDanceRig;
typedef struct {
    u32 move,sequence,clip,pose,duration;
    long camera;
    long offset[ZD_RIGS];
} ZDanceEntry;
static struct {
    int ready,entries_used;
    FILE *fp;
    ZDanceRig rig[ZD_RIGS];
    ZDanceEntry entries[ZD_VARIANTS+ZD_GUESTS];
    f32 camera[ZD_DURATION][7];
    f32 *matrices;
    gptr scratch;
} zdl;
static struct {
    int active,tick,draws,log,roar;
    gptr user,trainer,pk,model,root,prime,joints[ZD_MAX];
    gptr shown[12];
    u8 was[12];
    const ZDanceRig *rig;
    const ZDanceEntry *entry;
    f32 origin[3],forward[3],center[3],height,camera_unit,cam_body,perch_scale;
} zd;

static int zdance_load(void)
{
    if(zdl.ready)return zdl.ready>0;
    zdl.ready=-1;
    const char *path=getenv("XD_Z_DANCE");
    if(!path || !*path || !strcmp(path,"0"))return 0;
    FILE *f=fopen(path,"rb");
    u32 h[6];
    if(!f)goto bad;
    if(fread(h,4,6,f)!=6 || memcmp(h,"ZDNC",4) || !((h[1]==2 && h[2]==ZD_VARIANTS)
        || (h[1]==3 && h[2]==ZD_VARIANTS+ZD_GUESTS)) ||
        h[3]!=ZD_POSE || h[4]!=ZD_DURATION || h[5]!=ZD_RIGS)goto bad;
    for(int i=0;i<ZD_RIGS;i++){
        ZDanceRig *r=&zdl.rig[i];
        if(fread(r,1,16,f)!=16 || r->joints!=(i?63u:85u) || !(r->cm>.01f && r->cm<.5f)
           || r->wrist>=r->joints || r->elbow>=r->joints || fread(r->parents,4,r->joints,f)!=r->joints
           || r->parents[0]!=-1)goto bad;
        for(u32 k=1;k<r->joints;k++)if(r->parents[k]<0 || r->parents[k]>=(int)k)goto bad;
    }
    zdl.entries_used=(int)h[2];
    for(int i=0;i<zdl.entries_used;i++){
        ZDanceEntry *e=&zdl.entries[i];
        if(fread(e,4,5,f)!=5 || (i<18 && (e->move || e->sequence!=929u+i))
           || !e->pose || e->pose>ZD_POSE
           || (i<ZD_VARIANTS && (e->duration<=e->pose || e->duration>ZD_DURATION))
           || (i>=ZD_VARIANTS && e->duration>3600u)
           || (i>=18 && (e->move<658 || e->move>728 || e->sequence<966 || e->sequence>1010)))goto bad;
        e->camera=ftell(f);
        if(e->camera<0 || (i<ZD_VARIANTS && fseek(f,28L*e->duration,SEEK_CUR)))goto bad;
        for(int j=0;j<ZD_RIGS;j++){
            e->offset[j]=ftell(f);
            if(e->offset[j]<0 || fseek(f,48L*e->pose*zdl.rig[j].joints,SEEK_CUR))goto bad;
        }
    }
    long end=ftell(f);
    if(end<=0 || fseek(f,0,SEEK_END) || ftell(f)!=end)goto bad;
    zdl.matrices=malloc(48u*ZD_POSE*ZD_MAX);
    if(!zdl.matrices)goto bad;
    zdl.scratch=colo_low_alloc(32);
    if(!zdl.scratch){free(zdl.matrices);zdl.matrices=NULL;goto bad;}
    zdl.fp=f;
    zdl.ready=1;
    colo_log("[Z Dance] %d trainer clips for both rigs, up to %d retraces, %ld bytes\n",zdl.entries_used,ZD_DURATION,end);
    return 1;
bad:
    if(f)fclose(f);
    colo_log("[Z Dance] bad or missing XD_Z_DANCE pack, drawing no trainer sequence\n");
    return 0;
}

#define ZDANCE_SIGNATURE 1
static int zdance_signature(int national)
{
    if(!zdance_load())return 0;
    for(int i=18;i<ZD_VARIANTS;i++)if(zdl.entries[i].move==(u32)national)return (int)zdl.entries[i].sequence;
    return 0;
}

static int zdance_bind(gptr jobj,const ZDanceRig *rig,int parent,int n)
{
    while(jobj){
        if(n<0 || n>=(int)rig->joints || rig->parents[n]!=parent)return -1;
        zd.joints[n]=jobj;
        n=zdance_bind(rd32(jobj+0x10),rig,n,n+1);
        if(n<0)return -1;
        jobj=rd32(jobj+8);
    }
    return n;
}

static void zdance_world(f32 *p,const f32 *anchor,const f32 *v,f32 unit)
{
    /* The long battle axis is world X, local trainer forward is +Z. */
    p[0]=anchor[0]+unit*zd.forward[0]*v[2];
    p[1]=anchor[1]+unit*v[1];
    p[2]=anchor[2]-unit*zd.forward[0]*v[0];
}

static int zd_converted;      /* the dancer is a converted trainer (md), posed from Wes's rig; -1: one without a table that fits, standing there in its own motion */

static int zdance_draw(void *obj,void *view,u32 flags,u32 mode)
{
    if(zd.active && zd.prime && (gptr)(uintptr_t)obj==zd.prime)return 1;
    if(!zd.active || (gptr)(uintptr_t)obj!=zd.root)return 0;
    /* The old draw list can still contain the trainer on the first
     * partner frame. Consume that root instead of drawing its idle pose.
     * Guest shots in the attack own their visibility independently. */
    if(zd.tick>=(int)zd.entry->pose)return zfx.dance!=0;
    if(zd_converted<0){
        const f32 was=xdm.axes[0][2]; xdm.axes[0][2]=zd.forward[0]; const int lit=xdmax_relight(1);
        mth_draw(obj,view,flags,mode); if(lit)xdmax_relight(0); xdm.axes[0][2]=was; zd.draws++; return 1;
    }
    static u8 saved[MD_MAX+4][48];
    static u32 state[MD_MAX+4];
    const u32 joints=zd_converted?(u32)(md.n+md.extra):zd.rig->joints;
    const f32 *pose=zdl.matrices+12*zd.rig->joints*zd.tick;
    const f32 unit=zd.perch_scale>0.f?zd.perch_scale:1.f;
    const f32 sign=zd.forward[0],side=zd.forward[2];
    if(zd_converted)md_pose(pose,(int)(zd.entry-zdl.entries),zd.tick,0,pose+12*zd.rig->joints,12*(int)zd.rig->joints,(int)zd.entry->pose-1-zd.tick);
    for(u32 i=0;i<joints;i++){
        const gptr j=zd_converted?md.jobj[i]:zd.joints[i];
        state[i]=rd32(j+0x14);
        memcpy(saved[i],G(j+0x44),48);
        wr32(j+0x14,state[i]&~0x40u);
        const f32 *m=pose+12*i;
        f32 own[12];
        if(zd_converted){for(int c=0;c<3;c++)for(int r=0;r<3;r++)own[4*r+c]=md.rot[i][3*c+r];for(int r=0;r<3;r++)own[4*r+3]=md.at[i][r];m=own;}
        for(int c=0;c<4;c++){
            wrf32(j+0x44+4*c, unit*(sign*m[8+c]+side*m[c])+(c==3?zd.origin[0]:0.f));
            wrf32(j+0x54+4*c, unit*m[4+c]+(c==3?zd.origin[1]:0.f));
            wrf32(j+0x64+4*c,unit*(-sign*m[c]+side*m[8+c])+(c==3?zd.origin[2]:0.f));
        }
    }
    /* Match the camera-side lighting in the existing Wes entrance.
     * No Max actor, rig or clock is installed to borrow the relight. */
    const f32 original=xdm.axes[0][2];
    xdm.axes[0][2]=sign;
    int relight=xdmax_relight(1);
    mth_draw(obj,view,flags,mode);
    if(relight)xdmax_relight(0);
    xdm.axes[0][2]=original;
    for(u32 i=0;i<joints;i++){
        const gptr j=zd_converted?md.jobj[i]:zd.joints[i];
        memcpy(G(j+0x44),saved[i],48);
        wr32(j+0x14,state[i]);
    }
    zd.draws++;
    return 1;
}

/* which dance the trainer of this tree is in, and at which of its ticks (host/xd_mouth.inc); -1: none */
static int zdance_now(gptr root,int *tick)
{
    if(!zd.active || zd.root!=root || zd.tick<0 || zd.tick>=(int)zd.entry->pose)return -1;
    *tick=zd.tick;return (int)(zd.entry-zdl.entries);
}

static gptr zdance_grid(int i){return rd32(0x80478170u+16*(i/3)+4*(i%3));}
static void zdance_stop(void)
{
    if(!zd.active)return;
    zdance_draw_pass=NULL;
    zdance_bound=0;
    for(int i=0;i<12;i++){
        const gptr seq=zd.shown[i];
        if(!seq || zdance_grid(i)!=seq)continue;
        if(zd.roar && seq==zd.pk){ Sequence_DoAnimation(seq,0); zd.roar=0; }
        if(!!rd8(seq+6)!=zd.was[i])Sequence_SetVisibility(seq,zd.was[i]);
    }
    if(zd.log || zd.draws==0)colo_log("[Z Dance] release frame %d, %d trainer draws, retrace %u\n",zd.tick,zd.draws,colo_retrace_count());
    zd.active=0;
}

/* Some source orbits run just below the floor. A wall between the eye and
 * its subject is the arena's to leave out (xd_zcam.inc). Never move in to
 * it. The trainer fills the last quarter of the way. */
static void zdance_view(f32 *eye,const f32 *at,f32 fov)
{
    const f32 x=eye[0]-at[0],y=eye[1]-at[1],z=eye[2]-at[2];
    eye[1]=fmaxf(eye[1],zd.origin[1]+fminf(2.f,.1f*sqrtf(x*x+y*y+z*z)));
    zfx_view(eye,at,fov);
    arena_body(at,8.f);
}

/* The partner's shots. The script films one of 150 cm, up to 240 cm
 * across. Its angle, pan, push and lens stay, and so does the share of the
 * picture that such a partner takes. The distance and the point looked at
 * come from the real one, its vertices as they stand this frame. A head
 * thrown up or a leap stays in the picture and a Joltik is as large in it
 * as a Steelix. The aura keeps to its own place and size.
 * Returns 0 for a model that cannot be measured. */
static int zdance_partner(gptr model,int frame,f32 *eye,f32 *at)
{
    static const f32 none[3]={0.f,0.f,0.f};
    const f32 *cam=zdl.camera[frame],*was=zdl.camera[frame?frame-1:0];
    f32 way[3],d[3],length=0.f,cut=0.f;
    for(int k=0;k<3;k++){
        way[k]=cam[k]-cam[k+3];
        length+=way[k]*way[k];
        cut+=(cam[k]-was[k])*(cam[k]-was[k]);
    }
    length=sqrtf(length);
    if(length<1.f)return 0;
    for(int k=0;k<3;k++)way[k]/=length;
    zdance_world(d,none,way,1.f);
    /* How far off the middle the script holds it, in half pictures. */
    const f32 half=length*tanf(.008726646f*cam[6]);
    const f32 along=cam[3]*way[0]+cam[4]*way[1]+cam[5]*way[2],flat=sqrtf(way[0]*way[0]+way[2]*way[2]);
    const f32 up=flat>.01f?fabsf(cam[4]-along*way[1])/flat/half:0.f;
    const f32 side=flat>.01f?fabsf(cam[3]*way[2]-cam[5]*way[0])/flat/(1.18f*half):0.f;
    const f32 high=fmaxf(.3f,fminf(fminf(.86f,.96f-up),75.f/half));
    const f32 wide=fmaxf(.3f,fminf(fminf(.92f,.96f-side),120.f/(1.18f*half)));
    f32 middle[3];
    const f32 dist=colo_model_fit(model,d,cam[6],high,wide,middle,.7f,frame==(int)zd.entry->pose || cut>1600.f?1:2);
    if(dist<=0.f)return 0;
    zdance_world(at,middle,cam+3,dist/length);
    for(int k=0;k<3;k++)eye[k]=at[k]+dist*d[k];
    return 1;
}

static void zdance_tick(int frame)
{
    if(!zd.active || frame<0 || frame>=(int)zd.entry->duration)return;
    if(dxh_trainer_seq(zd.user)!=zd.trainer || dxh_model_of_seq(zd.trainer)!=zd.model ||
        fightOutPokemon_GetSequencePtr(zd.user)!=zd.pk){
        zdance_stop();
        return;
    }
    zd.tick=frame;
    const int trainer=frame<(int)zd.entry->pose;
    const gptr keep=trainer?zd.trainer:zd.pk;
    /* XD can take a retrace to restore the hidden partner's draw list.
     * Prepare it before the cut and suppress any early draw on the
     * trainer camera. The next frame starts on the full partner. */
    zd.prime=0;
    if(frame+1==(int)zd.entry->pose) {
        const gptr p=dxh_model_of_seq(zd.pk);
        if(p)zd.prime=rd32(p+((rd32(p)&0x80)?0x14:0xc));
    }
    for(int i=0;i<12;i++){
        const gptr seq=zd.shown[i];
        const int show=seq==keep || (zd.prime && seq==zd.pk);
        if(seq && zdance_grid(i)==seq && !!rd8(seq+6)!=show)Sequence_SetVisibility(seq,show);
    }
    const gptr actor=trainer?zd.model:dxh_model_of_seq(zd.pk);
    if(!actor){zdance_stop();return;}
    zdance_bound=GSmodelGetBound(actor);
    const f32 *cam=zdl.camera[frame];
    f32 eye[3],at[3],fov=cam[6];
    if(trainer){
        const f32 *pose=zdl.matrices+12*zd.rig->joints*(zd_converted<0?0:frame);      /* (for one who stands there in their own motion the ring's light stays where the dance begins, before their chest) */
        const f32 *w=pose+12*zd.rig->wrist,*e=pose+12*zd.rig->elbow;
        f32 local[3],wrist[3];
        for(int k=0;k<3;k++)local[k]=.87f*w[k*4+3]+.13f*e[k*4+3];
        if(zd_converted>0 && mh.on && md.tick>=0 && md.limb[1][1]>=0 && md.limb[2][1]>=0)for(int k=0;k<3;k++)local[k]=.87f*md.at[md.limb[2][1]][k]+.13f*md.at[md.limb[1][1]][k];      /* (the light of the ring on the trainer's own wrist) */
        zdance_world(wrist,zd.origin,local,1.f);
        zfx_anchor(zd.origin,zd.forward,zd.rig->cm);
        zfx_wrist(wrist);
        zdance_world(eye,zd.origin,cam,zd.rig->cm);
        zdance_world(at,zd.origin,cam+3,zd.rig->cm);
        /* The shorter trainer has larger hair relative to the source clip. */
        if(zd.rig->joints==85)fov+=2.f;
    }else{
        /* Each of the last two authored shots pivots about the attacker's
         * center. Handle floating partners and very broad wings independently. */
        /* Let the real partner react to the Z emblem during the last
         * two seconds. Its normal battle idle resumes before the hit. */
        if(!zd.roar && frame>=(int)zd.entry->duration-122){
            Sequence_DoAnimation(zd.pk,1);
            zd.roar=1;
        }
        f32 base[3]={zd.center[0],zd.center[1]-.5f*zd.height,zd.center[2]};
        zfx_anchor(base,zd.forward,zd.camera_unit);
        zfx_wrist(zd.center);
        if(!zdance_partner(actor,frame,eye,at)){
            zdance_world(eye,zd.center,cam,zd.cam_body);
            zdance_world(at,zd.center,cam+3,zd.cam_body);
        }
    }
    zdance_view(eye,at,fov);
    if(zd.log && (!frame || frame%30<=1 || frame==274 || frame==394))
        colo_log("[Z Dance] tick %d frame %u retrace %u eye %.2f %.2f %.2f at %.2f %.2f %.2f fov %.1f draws %d\n",
            frame,GXPC_FrameCount(),colo_retrace_count(),eye[0],eye[1],eye[2],at[0],at[1],at[2],fov,zd.draws);
}

static int zdance_begin(gptr user_out,int type,int zmove,int k)
{
    zdance_stop();
    if(!user_out || !zdance_load() || xdm.active || type<0 || type==9 || type>18)return 0;
    memset(&zd,0,sizeof zd);
    zd.user=user_out;
    zd.trainer=dxh_trainer_seq(user_out);
    zd.pk=fightOutPokemon_GetSequencePtr(user_out);
    zd.model=dxh_model_of_seq(zd.trainer);
    const gptr poke=dxh_model_of_seq(zd.pk);
    if(!zd.model || !poke)return 0;
    zd.root=rd32(zd.model+((rd32(zd.model)&0x80)?0x14:0xc));
    if(!zd.root)return 0;
    int rig=0;
    for(;rig<ZD_RIGS;rig++){
        const ZDanceRig *r=&zdl.rig[rig];
        if(zdance_bind(zd.root,r,-1,0)==(int)r->joints){zd.rig=r;break;}
    }
    zd_converted=0;
    if(!zd.rig && md_start(zd.root)){rig=1;zd.rig=&zdl.rig[1];zd_converted=1;}
    extern const char *colo_xd_trainer_file(int side);
    if(!zd.rig && md_loose() && (colo_xd_trainer_file(0) || colo_xd_trainer_file(1))){rig=1;zd.rig=&zdl.rig[1];zd_converted=-1;colo_log("[Z Dance] no table fits this trainer: it comes out in its own motion\n");}
    if(!zd.rig){
        colo_log("[Z Dance] unknown trainer hierarchy %08x, falling back\n",zd.root);
        return 0;
    }
    const int guest=k>=ZD_VARIANTS;
    const ZDanceEntry *entry=&zdl.entries[k];
    zd.entry=entry;
    if(!guest){
        if(fseek(zdl.fp,entry->camera,SEEK_SET))return 0;
        if(fread(zdl.camera,sizeof(zdl.camera[0])*entry->duration,1,zdl.fp)!=1)return 0;
        for(int k=0;k<(int)entry->duration;k++){
            for(int j=0;j<7;j++)if(!isfinite(zdl.camera[k][j]) || fabsf(zdl.camera[k][j])>10000.f)return 0;
            if(zdl.camera[k][6]<5.f || zdl.camera[k][6]>110.f)return 0;
        }
    }
    const size_t count=12u*zd.rig->joints*entry->pose;
    if(fseek(zdl.fp,entry->offset[rig],SEEK_SET) || fread(zdl.matrices,4,count,zdl.fp)!=count)return 0;
    for(size_t i=0;i<count;i++)if(!isfinite(zdl.matrices[i]) || fabsf(zdl.matrices[i])>1000.f)return 0;
    Sequence_GetPosition(zd.trainer,zdl.scratch);
    for(int i=0;i<3;i++)zd.origin[i]=rdf32(zdl.scratch+4*i);
    Sequence_GetPosition(zd.pk,zdl.scratch);
    for(int i=0;i<3;i++)zd.center[i]=rdf32(zdl.scratch+4*i);
    zd.forward[0]=zd.origin[0]>0.f?-1.f:1.f;
    const f32 lo=colo_model_joint_span(G(poke),0),hi=colo_model_joint_span(G(poke),1);
    if(isfinite(hi-lo) && hi-lo>.1f){
        zd.center[1]=.5f*(lo+hi);
        zd.height=hi-lo;
    }else{
        zd.center[1]+=5.f;
        zd.height=10.f;
    }
    zd.camera_unit=fmaxf(.02f,fminf(.24f,zd.height/130.f));
    /* The partner's shots measure its model each frame (zdance_partner).
     * This is for one that cannot be. */
    const u32 dex=g6m_national(zd.user);
    const f32 radius=colo_model_joint_radius(G(poke));
    zd.cam_body=fmaxf(.02f,fmaxf(zd.height/130.f,radius/104.f));
    if (getenv("XD_Z_DANCE_LOG") && !guest)
        colo_log("[Z Dance] partner %u height %.2f radius %.2f center %.2f view %.3f aura %.3f\n",
            dex,zd.height,radius,zd.center[1],zd.cam_body,zd.camera_unit);
    if(!guest && !dmh_off("COLO_ZFX_BACK"))dc_near_back();      /* (the last picture of the move before may still keep its partners and the trainers out: taken for gone, they stayed away for good) */
    dc_aside_back();            /* (.was: who is there when it is over) */
    for(int i=0;i<12;i++){
        zd.shown[i]=zdance_grid(i);
        if(guest && zd.shown[i]!=zd.trainer)zd.shown[i]=0;
        zd.was[i]=!guest && zd.shown[i] && rd8(zd.shown[i]+6);
    }
    zd.active=1;
    zd.log=getenv("XD_Z_DANCE_LOG")!=NULL;
    zdance_draw_pass=zdance_draw;
    colo_log("[Z Dance] %s, %u joints, type %d move %d script %u motion %u at retrace %u\n",
        rig?"Wes":"Michael",zd.rig->joints,type,zmove,entry->sequence,entry->clip,colo_retrace_count());
    return guest?1:(int)entry->duration;
}

static int zdance_start(gptr user_out,int type,int zmove)
{
    if(!zdance_load())return 0;
    int k=type>=10?type-1:type;
    for(int i=18;i<ZD_VARIANTS;i++)if(zdl.entries[i].move==(u32)zmove){k=i;break;}
    return zdance_begin(user_out,type,zmove,k);
}

/* The signature attacks briefly cut back to the trainer. Guest records
 * use their fifth field for their first attack tick, omitting cameras.
 * zfx owns the partner, the rest of the grid and the attack's clock. */
/* In the first Catastropika shot the trainer catches their partner.
 * Eevee perches above the trainer's eyes. Anchor to the retargeted hands
 * and head, not to the much longer arm span of the Ultra Sun avatar.
 * zfx_pose restores the unmodified path from zfx.home on each update. */
static void zdance_contact(int national,int frame,f32 height)
{
    if(!zfx.path || !zfx.seq[0] || !zfx.shown[0] || !zfx.stage)return;
    if(!((national==658 && frame<136) || (national==702 && frame<206)))return;
    const int wes=zd.rig->joints==63;
    const f32 *pose=zdl.matrices+12*zd.rig->joints*zd.tick;
    const f32 *a=pose+12*(wes?29:30),*b=pose+12*(wes?42:62),*head=pose+12*(wes?34:36);
    f32 v[3],p[3];
    if(national==658){
        /* The leap starts 93 cm left and 102 cm forward. The source
         * catches on beat 36 and winds up behind the right hip. */
        const f32 u=fminf(frame/36.f,1.f),w=u*u*(3.f-2.f*u);
        const f32 h=fmaxf(1.f,fminf(6.f,zfx.heights[0]));
        for(int k=0;k<3;k++)v[k]=.5f*(a[4*k+3]+b[4*k+3]);
        v[0]=v[0]*w+height*.48f*(1.f-w);
        v[1]=fmaxf(0.f,v[1]-.39f*h)*w+height*.35f*sinf(3.14159265f*u);
        v[2]=(v[2]+.14f*h)*w+height*.58f*(1.f-w);
    }else{
        v[0]=head[3];
        v[1]=head[7]+(wes?2.75f:3.0f);
        v[2]=head[11]-.4f;
    }
    p[0]=zd.origin[0]+zd.forward[2]*v[0]+zd.forward[0]*v[2];
    p[1]=zd.origin[1]+v[1];
    p[2]=zd.origin[2]-zd.forward[0]*v[0]+zd.forward[2]*v[2];
    for(int k=0;k<3;k++){
        zfx.p[0][k]=p[k];
        zfx.p[1][k]=p[k]+zfx.home[1][k]-zfx.home[0][k];
        wrf32(zfx.stage+0xe0+4*k,p[k]);
    }
    Sequence_SetPosition(zfx.seq[0],zfx.stage+0xe0);
}

/* In a row as Ultra Sun plays it (zfx.tall) its own camera films the trainer, who stands where the script has them: in the middle
 * of the field (0x98: 0 0 0), further back while 696, 699 and 700 begin, far before it at the end of 719, their face to
 * the user's side. Ours is as large as its own, whose head and hands our clips keep. */
static int zdance_scripted(int national,int frame,const f32 *home,const f32 *forward,f32 cm_unit,f32 height)
{
    const int first=!zd.entry->duration,wes=zd.rig->joints==63;
    const f32 behind=!first ? (national==719?-1200.f:0.f) : national==696 || national==699 || national==700 ? 426.7f : 0.f;
    const f32 s=cm_unit/zd.rig->cm;
    for(int k=0;k<3;k++){
        zd.forward[k]=-forward[k];
        zd.origin[k]=home[k]+(k==1?0.f:(200.f+behind)*cm_unit*forward[k]);
    }
    zd.perch_scale=s;
    zfx_guest(zd.origin,height*s);
    if(national==702 && zfx.shown[0] && zfx.stage && frame<424){
        /* Eevee sits on this head, until the jump that starts at 388 and lands at 424. */
        const f32 *head=zdl.matrices+12*(zd.rig->joints*zd.tick+(wes?34:36));
        const f32 x=s*head[3],y=s*(head[7]+(wes?2.75f:3.f)),z=s*(head[11]-.4f);
        const f32 u=fminf(1.f,(424-frame)/36.f),w=u*u*(3.f-2.f*u);
        const f32 p[3]={zd.origin[0]+zd.forward[2]*x+zd.forward[0]*z,zd.origin[1]+y,zd.origin[2]-zd.forward[0]*x+zd.forward[2]*z};
        for(int k=0;k<3;k++){
            const f32 d=w*(p[k]-zfx.p[0][k]);
            zfx.p[0][k]+=d;
            zfx.p[1][k]+=d;
            wrf32(zfx.stage+0xe0+4*k,zfx.p[0][k]);
        }
        Sequence_SetPosition(zfx.seq[0],zfx.stage+0xe0);
    }
    return 4;
}

/* the trainer's shot of an attack at a tick, or -1 */
static int zdance_shot(int national,int frame)
{
    for(int k=ZD_VARIANTS;k<zdl.entries_used;k++){
        const ZDanceEntry *e=&zdl.entries[k];
        /* SESD 969 hides the trainer at 230 source frames. Clip 1256
         * holds the exact same pose for both rigs through that cut. */
        const u32 end=(e->move==702 && e->sequence==969 && e->clip==1256)?460u:
            /* (the old camera cuts away before the throw, Ultra Sun's shows it) */
            (e->move==658 && e->clip==1269)?(zfx.tall[0]>0.f?166u:136u):e->pose;
        if(e->move==(u32)national && (u32)frame>=e->duration && (u32)frame-e->duration<end)return k;
    }
    return -1;
}
#define ZDANCE_COMPANION 1
static int zdance_companion(gptr user,int national,int frame,const f32 *home,const f32 *forward,f32 cm_unit)
{
    if(!zdance_load() || !user || frame<0)return 0;
    const int k=zdance_shot(national,frame);
    if(k<0){
        zdance_stop();
        /* (a body is drawn a picture after it is shown: so before the cut to the trainer, or its first picture is an empty stage) */
        const gptr trainer=zdance_shot(national,frame+(int)zfx.steps)>=0?dxh_trainer_seq(user):0;
        if(trainer && !rd8(trainer+6))Sequence_SetVisibility(trainer,1);
        return 0;
    }
    const ZDanceEntry *entry=&zdl.entries[k];
    if(!zd.active || zd.user!=user || zd.entry!=entry){
        if(!zdance_begin(user,0,national,k))return 0;
    }
    if(dxh_trainer_seq(user)!=zd.trainer || dxh_model_of_seq(zd.trainer)!=zd.model){
        zdance_stop();
        return 0;
    }
    zd.tick=frame-(int)entry->duration;
    if(zd.tick>=(int)entry->pose)zd.tick=(int)entry->pose-1;
    zd.perch_scale=0.f;
    const f32 height=zd.rig->joints==85?13.35f:16.9f;
    if(zfx.tall[0]>0.f){
        zdance_bound=GSmodelGetBound(zd.model);
        if(!rd8(zd.trainer+6))Sequence_SetVisibility(zd.trainer,1);
        return zdance_scripted(national,frame,home,forward,cm_unit,height);
    }
    const int paired=!!zfx.shown[0];
    const f32 offset=paired?fmaxf(.31f*height,1.12f*zfx.radius[0]):0.f;
    const f32 side=national==658?.88f*offset:-offset;
    const f32 back=paired?fmaxf(height*.22f,30.f*cm_unit):0.f;
    memcpy(zd.forward,forward,sizeof zd.forward);
    zd.origin[0]=home[0]-forward[0]*back+forward[2]*side;
    zd.origin[1]=home[1];
    zd.origin[2]=home[2]-forward[2]*back-forward[0]*side;
    zdance_bound=GSmodelGetBound(zd.model);
    if(!rd8(zd.trainer+6))Sequence_SetVisibility(zd.trainer,1);
    if(national==702 && frame>=206 && zfx.path && zfx.frames>=460){
        /* Match the wide shot to Eevee's authored perch, keeping its
         * original 6521 movement, jump and camera completely intact. */
        const int wes=zd.rig->joints==63;
        const f32 *head=zdl.matrices+12*(zd.rig->joints*zd.tick+(wes?34:36));
        const u8 *path=zfx.path+32*206;
        const f32 h=head[7]+(wes?2.75f:3.f),y=dxh_bef(path+4)*cm_unit;
        const f32 s=h>1.f && y>1.f?fmaxf(.65f,fminf(1.35f,y/h)):1.f;
        const f32 x=dxh_bef(path)*cm_unit-head[3]*s;
        const f32 z=dxh_bef(path+8)*cm_unit-(head[11]-.4f)*s;
        zd.perch_scale=s;
        zd.origin[0]=home[0]+forward[0]*z+forward[2]*x;
        zd.origin[2]=home[2]+forward[2]*z-forward[0]*x;
        zfx_guest(zd.origin,height*s);
        return 3;
    }
    zfx_guest(zd.origin,height);
    if(paired){zdance_contact(national,frame,height);return 1;}
    /* When both combatants are hidden this is a trainer-only cutaway.
     * Frame the response from behind the original partner position. */
    const f32 reach=(1.48f-.18f*(f32)zd.tick/(f32)entry->pose)*height;
    f32 eye[3]={home[0]+forward[0]*reach,home[1]+height*.61f,home[2]+forward[2]*reach};
    f32 at[3]={home[0],home[1]+height*.58f,home[2]};
    zdance_view(eye,at,40.f);
    return 2;
}
