/* Ordinary actors use the current XD models, sections and skinning.
 * Cutscene transforms are applied only while drawing their own joint trees.
 * A skipped render still consumes all the source's motion and visibility commands. */
#define MVFX_POSE_OFFSET 1
typedef struct {
    u16 start,end;
    u8 cmd,who,ref,node,relative,ease;
    f32 xyz[3];
} MvCue;
typedef struct { u16 nat,first,count; s16 launch; u8 status,self,spread,others; } MvRange;
#include "motion_tracks.inc"

typedef struct { f32 from[3],to[3]; int begin,end,curve; } MvTween;
typedef struct {
    gptr actor,seq,model,root;
    f32 feet[3],center[3],height,delta[3],scale[3],angle[3],front[3];
    MvTween track[3];
    s32 hit;
    int measured,ready;
} MvActor;
static struct {
    int alive,last,enabled,hide,self,status,spread;
    u32 first,stop,launch;
    f32 unit,gap,charge_stop;
    MvActor a[2];
    struct {gptr actor;u32 hit;} extra[4];
    int nextra,beam_n,beam_frame;
    f32 beam_origin[MAX_POSE_JOINTS],beam_pull;
} mvp;

static f32 mvpose_clamp(f32 x, f32 lo, f32 hi) { return x>lo ? (x<hi ? x : hi) : lo; }
static f32 mvpose_len(const f32 d[3]) { return sqrtf(d[0]*d[0]+d[2]*d[2]); }
static void mvpose_track(const MvTween *t,int f,f32 *v)
{
    f32 u = t->end<=t->begin ? 1.f : mvpose_clamp((f-t->begin)/(float)(t->end-t->begin),0,1);
    if(t->curve && mv.source==4) {
        const int curve=t->curve, mode=(curve-1)%3, power=2+(curve-1)/3;
        if(curve<=12){
            f32 a=mode==1?1-u:mode==2?(u<.5f?2*u:2*(1-u)):u;
            f32 b=a;for(int i=1;i<power;i++)b*=a;
            u=mode==1?1-b:mode==2?(u<.5f?.5f*b:1-.5f*b):b;
        } else if(curve<=15) {
            u=mode==0?1.f-cosf(u*1.57079633f):mode==1?sinf(u*1.57079633f):.5f-.5f*cosf(u*3.14159265f);
        } else u=u*u*(3.f-2.f*u);
    }else if(t->curve)u=u*u*(3.f-2.f*u);
    for(int j=0;j<3;j++) v[j]=t->from[j]+(t->to[j]-t->from[j])*u;
}
static void mvpose_key(MvTween *t,const MvCue *q,const f32 end[3])
{
    f32 value[3]; mvpose_track(t,q->start,value);
    memcpy(t->from,value,sizeof value); memcpy(t->to,end,sizeof value);
    t->begin=q->start;t->end=q->end;t->curve=q->ease;
}
static void mvfx_pose_offset(int who,f32 delta[3])
{
    for(int k=0;k<3;k++) delta[k]=mvp.alive && mv.r>=0 && (unsigned)who<2 ? mvp.a[who].delta[k] : 0.f;
}
#define MVFX_SPREAD_ACTOR 1
static int mvfx_spread_actor(int i,f32 feet[3],f32 *height)
{
    if(!mvp.alive || mv.r<0 || i<0 || i>=mvp.nextra)return 0;
    gptr out=mvp.extra[i].actor;
    gptr seq=out?fightOutPokemon_GetSequencePtr(out):0,model=dxh_model_of_seq(seq);
    if(!model || !rd8(seq+6) || !dxh_pos(seq,feet))return 0;
    f32 lo=colo_model_joint_span(G(model),0);
    *height=colo_model_joint_span(G(model),1)-lo;
    return *height>0.1f && *height<512.f;
}
static int mvpose_matches(const MvActor *a)
{
    return a->actor && a->seq && a->model && fightOutPokemon_GetSequencePtr(a->actor)==a->seq
           && dxh_model_of_seq(a->seq)==a->model;
}
static int mvpose_play(gptr out,int which,const char* label)
{
    if(!out || !mvp.enabled || mv.r<0) return 0;
    const gptr seq=fightOutPokemon_GetSequencePtr(out);
    if(!dxh_model_of_seq(seq))return 0;
    gptr slots=rd32(seq+0x9c);
    int sec=mvfx_section(which);
    if(!slots || sec<1 || sec>16)return 0;
    if(!rd32(slots+0xd0*sec+4)) {
        if(sec>2 || !rd32(slots+0xd0*(3-sec)+4))return 0;
        sec=3-sec;
    }
    mvfx_motion(out,sec,label);
    return 1;
}
static void mvpose_contact(int f)
{
    if(mvp.status || mvp.self || !mv.tkind || !mvp.enabled || !mvpose_matches(&mvp.a[1])) return;
    if(mv.tgt_done && f-mvp.a[1].hit<10)return;
    mv.tgt_done=1; mvp.a[1].hit=f;
    mvpose_play(mv.tgt,3,"target");
    for(int i=0;i<mvp.nextra;i++)mvpose_play(mvp.extra[i].actor,3,"spread");
}
/* A second damage animation is allowed only after the battle script has actually
 * supplied that actor. Never infer damage from a nearby slot or from the target area. */
static void mvfx_target_added(gptr defender,u32 hit_index)
{
    if(!mvp.alive || mv.r<0 || !defender || defender==mv.user || mvp.self || mvp.status || !mv.tkind)return;
    if(defender==mv.tgt){
        if(hit_index>mv.hit_index && mv.tgt_done && mvp.last-mvp.a[1].hit>=10) {
            mvp.a[1].hit=mvp.last;
            mvpose_play(defender,3,"follow-up");
        }
        if(hit_index>mv.hit_index)mv.hit_index=hit_index;
        return;
    }
    if(!mvp.spread)return;
    int i=0;
    while(i<mvp.nextra && mvp.extra[i].actor!=defender)++i;
    if(i>=4 || (i<mvp.nextra && mvp.extra[i].hit>=hit_index))return;
    if(i==mvp.nextra)mvp.nextra++;
    mvp.extra[i].actor=defender;mvp.extra[i].hit=hit_index;
    if(mv.tgt_done)mvpose_play(defender,3,"spread");
}
static void mvpose_end(void)
{
    if(mvp.alive && mvfx_log())colo_log("moves pose: move-%u restored, user %u target %u extras %d\n",mv.nat,mv.user_done,mv.tgt_done,mvp.nextra);
    memset(&mvp,0,sizeof mvp);
}
static void mvpose_begin(DxhRun *x,const f32 *feet,f32 hnow)
{
    memset(&mvp,0,sizeof mvp);
    mvp.alive=1;mvp.last=-1;mvp.enabled=!dmh_off("COLO_MOVES_FX_MOTIONS");
    mvp.hide=!dmh_off("COLO_MOVES_FX_HIDE");
    mvp.self=mv.user==mv.tgt || (mv.flags&2)!=0;
    mvp.status=mv.ukind==3;mvp.spread=(mv.flags&1u)!=0;
    mvp.launch=mv.ufr<mv.frames?mv.ufr:0;
    if(mv.source==1 || mv.source==4 || mv.source==7)for(u32 k=0;k<sizeof mvranges/sizeof *mvranges;k++) {
        const MvRange *v=mvranges+k;
        if(v->nat!=mv.nat)continue;
        mvp.first=v->first; mvp.stop=v->first+v->count;
        if(v->count && v->launch>=0 && v->launch<mv.frames)mvp.launch=v->launch;
        if(v->status)mvp.status=1;
        if(v->self)mvp.self=1;
        if(v->spread){mvp.spread=1;mv.flags|=1u;}
        break;
    }
    for(int w=0;w<2;w++){
        MvActor *a=&mvp.a[w];
        a->actor=w && !mvp.self ? mv.tgt : mv.user;
        a->seq=a->actor?fightOutPokemon_GetSequencePtr(a->actor):0;
        a->model=dxh_model_of_seq(a->seq);
        a->root=a->model?rd32(a->model+((rd32(a->model)&0x80u)?0x14:0xc)):0;
        for(int j=0;j<3;j++){a->feet[j]=feet[j];a->scale[j]=a->track[1].to[j]=a->track[1].from[j]=1;}
        a->height=hnow;
        if(w && !mvp.self) {
            if(!dxh_pos(a->seq,a->feet)){a->feet[0]=-feet[0];a->feet[2]=-feet[2];}
            if(a->model) {
                f32 lo=colo_model_joint_span(G(a->model),0);
                a->height=colo_model_joint_span(G(a->model),1)-lo;
            }
        }
        if(!(a->height>.1f && a->height<512.f))a->height=12.f;
    }
    MvActor *u=&mvp.a[0],*t=&mvp.a[1];
    f32 dir[3]={t->feet[0]-feet[0],0,t->feet[2]-feet[2]};
    f32 d=mvpose_len(dir); mvp.gap=d;
    if(mvp.self || d<1.f) {
        dir[0]=-feet[0];dir[2]=-feet[2];d=mvpose_len(dir);
        if(d<1.f){dir[0]=d=1.f;dir[2]=0.f;}
        mvp.gap=d>1.f ? 2.f*d : 100.f;
    } else if(side_of_out(mv.user)==side_of_out(mv.tgt)) {
        /* Friendly moves need a field unit even with a very close partner. */
        f32 own=mvpose_len(feet);
        if(2.f*own>mvp.gap)mvp.gap=2.f*own;
    }
    for(int k=0;k<3;k++) {
        x->ez[k]=u->front[k]=dir[k]/d;
        t->front[k]=mvp.self?u->front[k]:-u->front[k];
    }
    /* Wave Crash stops one source metre in front of the target. On long
     * models that can bury the entire defender. Measure the resting length
     * before the lunge and keep the nose near the target's forward edge. */
    if(mv.nat==834 && mv.source==4 && u->model && !mvp.self){
        const f32 reach=colo_model_radius_within(G(u->model),2.1f*u->height);
        if(reach>u->height)
            mvp.charge_stop=mvpose_clamp(.66f*reach+.36f*t->height,0.f,.43f*mvp.gap);
        if(mvfx_log())colo_log("moves pose: Wave Crash reach %.2f contact floor %.2f\n",
                (double)reach,(double)mvp.charge_stop);
    }
    const f32 field=dxh_env("COLO_MOVES_FX_FIELD",1400.f);
    mvp.unit=mvp.gap/(field>1.f ? field : 1400.f);
    const f32 href=dmh_off("COLO_MOVES_FX_HREF")?0.f:dxh_env("COLO_MOVES_FX_HREF",120.f);
    mv.ug=href>.5f ? mvpose_clamp(t->height/href,mvp.unit,3.f*mvp.unit) : mvp.unit;
    if(mvfx_log())colo_log("moves pose: move-%u source %u launch %u hit %u self %d status %d cues %u gap %.2f heights %.2f %.2f\n",
        mv.nat,mv.source,mvp.launch,mv.hit,mvp.self,mvp.status,mvp.stop-mvp.first,(double)mvp.gap,(double)u->height,(double)t->height);
}
static void mvpose_event(const MvCue *q)
{
    if(q->who && mvp.self)return;
    MvActor *a=&mvp.a[q->who],*b=&mvp.a[q->ref];
    f32 v[3]={0.f,0.f,0.f};
    if(q->cmd==5){
        mvpose_key(a->track,q,v);mvpose_key(a->track+2,q,v);
        v[0]=v[1]=v[2]=1.f;mvpose_key(a->track+1,q,v);
    }else if(q->cmd==2 || q->cmd==3) {
        /* c2 uses the actor's own origin. c3 also names a reference actor and point. */
        /* Giga Impact's three approach marks lie in front of the
         * defender. The attacker's axis sends all three past the
         * target and pins the charge against the travel limit. */
        const int giga_approach=mv.source==1 && mv.nat==416 && !mvp.self && q->cmd==3 &&
            !q->who && q->ref==1 && q->node==5 && q->xyz[2]>0.f;
        const f32 *z=(mv.source==4 || giga_approach)?b->front:a->front;
        /* After You returns from the +60 hop by the same distance.
         * Treating the -60 return as a destination buries the feet. */
        const int hop_return=mv.source==1 && mv.nat==495 && q->cmd==3 && !q->who &&
            !q->ref && q->start==54 && q->end==63 && q->xyz[1]==-60.f;
        if(q->relative==2 || hop_return)mvpose_track(a->track,q->start,v);
        else for(int j=0;j<3;j++)v[j]=b->feet[j]-a->feet[j];
        v[0]+=mvp.unit*(z[2]*q->xyz[0]+z[0]*q->xyz[2]);
        v[2]+=mvp.unit*(z[2]*q->xyz[2]-z[0]*q->xyz[0]);
        v[1]+=mvp.unit*q->xyz[1];
        if(q->ref!=q->who && q->node && q->node!=15 && q->node!=32)
            v[1]+=b->height*(q->node==6?.7f:q->node==8?.9f:.5f);
        f32 d=mvpose_len(v);
        f32 travel=mvp.gap*.95f;
        if(q->ref!=q->who && v[1]<a->height*.6f)
            travel=mvp.gap-mvpose_clamp(.27f*(a->height+b->height),.05f*mvp.gap,.35f*mvp.gap);
        if(!q->who && q->ref && mvp.charge_stop>0.f && travel>mvp.gap-mvp.charge_stop)
            travel=mvp.gap-mvp.charge_stop;
        if(d>travel){v[0]*=travel/d;v[2]*=travel/d;}
        v[1]=mvpose_clamp(v[1],-.33f*a->height,.6f*mvp.gap);
        if(mv.source==1 && !mvp.self && (mv.nat==781 || mv.nat==782)) {
            /* The source's reference-point cut stages the two rigs on a
             * common axis. A fixed field offset puts the receiver *behind*
             * the sword in XD. Keep the attacker's approach on its own
             * side and measure the last step in units of both bodies. */
            const f32 gap=mvpose_clamp(1.16f*mvp.a[0].height+.84f*mvp.a[1].height,.18f*mvp.gap,.51f*mvp.gap);
            if(mv.nat==781 && q->who && q->start==85) {
                for(int k=0;k<3;k++)v[k]=a->front[k]*(mvp.gap-gap-150.f*mvp.unit);
            } else if(mv.nat==781 && !q->who && q->start>=85) {
                v[1]=fmaxf(0.f,v[1]);
            } else if(mv.nat==782 && !q->who && q->start==93) {
                const f32 approach=q->end==93 ? .55f : .0f;
                for(int k=0;k<3;k++)v[k]=a->front[k]*(mvp.gap-gap*(1.f+approach));
            }
        }
        mvpose_key(a->track,q,v);
    }else if(q->cmd==7 || q->cmd==8) {
        for(int j=0;j<3;j++)v[j]=mvpose_clamp(q->xyz[j],.04f,2.5f);
        mvpose_key(a->track+1,q,v);
    }else if(q->cmd==9){
        if(q->relative)mvpose_track(a->track+2,q->start,v);
        for(int j=0;j<3;j++)v[j]+=q->xyz[j];
        mvpose_key(a->track+2,q,v);
    }
}
static void mvpose_step(int f)
{
    const int prev=mvp.last;
    if(f<=prev)return;
    int impact=0;
    const int contact=mv.tfr<mv.frames?mv.tfr:mv.hit;
    if(mvp.enabled){
        for(u32 i=mvp.first;i<mvp.stop;i++) {
            const MvCue *q=mvcues+i;
            if(q->start>f)break;
            if(q->start<=prev)continue;
            if(q->cmd==18 && q->who && q->start>=contact)impact=1;
            else if(q->cmd==23 && mv.source==4 && (q->who || q->start>mvp.launch)){
                if(!q->who || !mvp.self) {
                    const int section=q->xyz[0]==1?0:1;
                    if(mvpose_matches(mvp.a+q->who))mvpose_play(mvp.a[q->who].actor,section,"authored");
                }
            }else mvpose_event(q);
        }
        if(!mv.user_done && f>=(int)mvp.launch && mvpose_matches(&mvp.a[0])) {
            mv.user_done=1;mvpose_play(mv.user,mv.ukind==1?0:mv.ukind==2?1:2,"user");
        }
        if(impact || (!mv.tgt_done && f>=contact))mvpose_contact(f);
        for(int w=0;w<2;w++){
            MvActor *a=&mvp.a[w];
            mvpose_track(a->track,f,a->delta);mvpose_track(a->track+1,f,a->scale);mvpose_track(a->track+2,f,a->angle);
        }
        if(mv.source==1 && mv.nat==383 && f>=8) {
            /* Copycat's c9 tumble turns about mid-body. The XD pivot
             * is at the feet, and the landing c2 dips below the floor. */
            MvActor *a=mvp.a;
            const f32 pitch=a->angle[0]*.01745329252f;
            const f32 half=.5f*a->height;
            a->delta[1]=fmaxf(0.f,a->delta[1])+half*(1.f-cosf(pitch));
            a->delta[0]-=a->front[0]*half*sinf(pitch);
            a->delta[2]-=a->front[2]*half*sinf(pitch);
        }
        for(u32 i=mvp.first;i<mvp.stop;i++){
            const MvCue *q=mvcues+i;
            if(q->start>f)break;
            if(q->cmd!=32 || f>q->end || (q->who && mvp.self))continue;
            MvActor *a=&mvp.a[q->who];
            const f32 t=(f-q->start)/(float)(1+q->end-q->start);
            const f32 wave=sinf((f-q->start)*1.65f)*sinf(t*3.141593f);
            const f32 dx=mvpose_clamp(q->xyz[0]*mvp.unit,0,.06f*a->height)*wave;
            a->delta[0]+=a->front[2]*dx; a->delta[2]-=a->front[0]*dx;
            a->delta[1]+=mvpose_clamp(q->xyz[1]*mvp.unit,0,.03f*a->height)*wave*.6f;
        }
    }
    if(mvp.hide) {
        extern void Sequence_SetVisibility(gptr seq,u32 visible);
        for(u32 i=0;i<mvt.hides;i++){
            const u8 *h=mvt.hide+8*i;
            if(dxh_be16(h)!=mv.nat)continue;
            int at=(s16)dxh_be16(h+2);
            /* Shed Tail's prop vanishes at +75. Restore the caster
             * under the last bounce while the 140-tick cue finishes. */
            if(mv.source==4 && mv.nat==880 && !h[4] && h[5] && at==140)at=75;
            if(at<=prev || at>f || h[4]>1 || (h[4] && mvp.self))continue;
            int w=h[4];const MvActor *a=&mvp.a[w];
            if(!mvpose_matches(a))continue;
            if(!h[5] && !mv.hidden[w] && rd8(a->seq+6)){Sequence_SetVisibility(a->seq,0);mv.hidden[w]=a->seq;}
            if(h[5] && mv.hidden[w]==a->seq){Sequence_SetVisibility(a->seq,1);mv.hidden[w]=0;}
            if(mvfx_log())colo_log("moves pose: move-%u actor %d visibility %d at %d\n",mv.nat,w,h[5],f);
        }
    }
    mvp.last=f;
}

/* Local XYZ scale and rotation, with local Z facing the other battler.
 * Apply a single affine transform to each posed world matrix and then
 * restore every original word, even when this pass draws a shadow. */
static void mvpose_matrix(MvActor *a,f32 r[3][3])
{
    const f32 rad=.01745329252f;
    f32 x=a->angle[0]*rad,y=a->angle[1]*rad,z=a->angle[2]*rad;
    f32 cx=cosf(x),sx=sinf(x),cy=cosf(y),sy=sinf(y),cz=cosf(z),sz=sinf(z);
    f32 ax=a->front[0],az=a->front[2];
    f32 b[3][3]={{az,0,ax},{0,1,0},{-ax,0,az}};
    f32 local[3][3]={{cz*cy,cz*sy*sx-sz*cx,cz*sy*cx+sz*sx},
                     {sz*cy,sz*sy*sx+cz*cx,sz*sy*cx-cz*sx},
                     {-sy,cy*sx,cy*cx}};
    for(int i=0;i<3;i++)for(int j=0;j<3;j++) {
        f32 v=0;
        for(int k=0;k<3;k++)for(int l=0;l<3;l++)v+=b[i][k]*local[k][l]*a->scale[l]*b[j][l];
        r[i][j]=v;
    }
}
int colo_move_needs_draw(void *model)
{
    if(!model || !mvp.alive || !mvp.enabled || mv.r<0 || !dxr[mv.r].on || dxr[mv.r].mode!=4)return 0;
    for(int w=0;w<2;w++){
        MvActor *a=&mvp.a[w];
        if((gptr)(uintptr_t)model!=a->model || mv.hidden[w] || (w && mvp.self))continue;
        if(!a->root || !mvpose_matches(a))return 0;
        /* A cut can reveal the other actor immediately, while the frustum
         * test still sees the previous camera. Keep both subjects ready. */
        if(dxr[mv.r].cam)return 1;
        for(int k=0;k<3;k++)if(fabsf(a->delta[k])>.0001f || a->scale[k]!=1.f || a->angle[k]!=0.f)return 1;
    }
    return 0;
}

/* Fickle Beam keeps the receiver in shot through eight rapid damage cues.
 * Measure displacement along the beam in world space. The median rejects
 * swinging limbs and stationary helper bones carry no information. */
static f32 mvpose_beam_pull(MvActor *a,const gptr *nodes,int n)
{
    extern void HSD_JObjSetupMatrixSub(void*);
    if(mvp.beam_n==n && mvp.beam_frame==mvp.last)return mvp.beam_pull;
    if(!mv.tgt_done && mvp.beam_n==n && mvp.last+1<(int)mv.hit)return 0.f;
    const int capture=!mv.tgt_done || mvp.beam_n!=n;
    mvp.beam_n=n; mvp.beam_frame=mvp.last; mvp.beam_pull=0.f;
    f32 travel[MAX_POSE_JOINTS];
    int moving=0;
    for(int i=0;i<n;i++){
        const gptr node=nodes[i];
        /* Skinning can defer matrices on joints without geometry. */
        if((rd32(node+0x14)&0x800040u)==0x40u)HSD_JObjSetupMatrixSub(G(node));
        const f32 position=a->front[0]*rdf32(node+0x50)+a->front[2]*rdf32(node+0x70);
        if(capture){mvp.beam_origin[i]=position;continue;}
        const f32 d=mvp.beam_origin[i]-position;
        if(!isfinite(d) || fabsf(d)<.02f)continue;
        int j=moving++;
        while(j>0 && travel[j-1]>d){travel[j]=travel[j-1];j--;}
        travel[j]=d;
    }
    if(moving<3 || moving*4<n)return 0.f;
    const f32 median=.5f*(travel[(moving-1)/2]+travel[moving/2]);
    const f32 room=mvpose_clamp(.18f*a->height,1.f,.08f*mvp.gap);
    if(median>room){
        const f32 over=median-room;
        mvp.beam_pull=over*(over/(over+.18f*room));
    }
    return mvp.beam_pull;
}

static int mvfx_pose_draw(void *jobj,void *view,u32 flags,u32 mode)
{
    if(!mvp.alive || !mvp.enabled || mv.r<0 || !dxr[mv.r].on || dxr[mv.r].mode!=4)return 0;
    const gptr root=(gptr)(uintptr_t)jobj;
    int w=root==mvp.a[0].root ? 0 : root==mvp.a[1].root ? 1 : -1;
    if(!root || w<0 || (w && mvp.self))return 0;
    MvActor *a=&mvp.a[w];
    if(!mvpose_matches(a))return 0;
    /* The sequence's visibility bit can lag the rendering pass by one tick.
     * Consume the matching draw immediately, never draw the old full-size pose. */
    if(mv.hidden[w]==a->seq)return 1;
    gptr nodes[MAX_POSE_JOINTS];
    int n=max_pose_tree(root,nodes,0,0);
    if(n<3)return 0;
    if(w==1 && mv.nat==907 && mv.source==4) {
        const f32 pull=mvpose_beam_pull(a,nodes,n);
        if(pull<=.0001f)return 0;
        /* One rigid horizontal translation, no edits to joint rotations,
         * scales, vertical bounce, sequence position or simulation state. */
        u32 saved[MAX_POSE_JOINTS][2];
        for(int i=0;i<n;i++)for(int j=0;j<2;j++){
            const gptr word=nodes[i]+0x50+32*j;
            saved[i][j]=rd32(word);
            wrf32(word,rdf32(word)+a->front[2*j]*pull);
        }
        __real_HSD_JObjDispAll(jobj,view,flags,mode);
        for(int i=0;i<n;i++)for(int j=0;j<2;j++)wr32(nodes[i]+0x50+32*j,saved[i][j]);
        if(!a->measured && mvfx_log()){
            colo_log("moves pose: move-%u transformed actor %d on %d joints at %d\n",mv.nat,w,n,mvp.last);
            a->measured=1;
        }
        return 1;
    }
    /* A hidden actor may return with skin-only joints still dirty. If
     * DispAll evaluates one under a displaced parent, its dirty bit is
     * consumed but our restore reinstates the stale matrix. Resolve those
     * joints in hierarchy order before reading the centre or saving a pose. */
    for(int i=0;i<n;i++) {
        extern void HSD_JObjSetupMatrixSub(void*);
        if((rd32(nodes[i]+0x14)&0x800040u)==0x40u)
            HSD_JObjSetupMatrixSub(G(nodes[i]));
    }
    f32 c[3]={0,0,0},delta[3],drift[3],len2=0.f;
    for(int i=0;i<n;i++)for(int k=0;k<3;k++)c[k]+=rdf32(nodes[i]+0x50+16*k);
    for(int k=0;k<3;k++)c[k]/=(f32)n;
    if(!isfinite(c[0]+c[1]+c[2]))return 0;
    if(!a->ready){memcpy(a->center,c,sizeof c);a->ready=1;}
    for(int k=0;k<3;k++){
        drift[k]=c[k]-a->center[k];len2+=drift[k]*drift[k];delta[k]=a->delta[k];
    }
    /* A large baked-in XD lunge can otherwise move the actor a second time
     * on top of the source's approach and through the target. */
    const f32 room=mvpose_clamp(.38f*a->height,3.f,.24f*mvp.gap);
    /* Quash's receiver stays in place. Its only cues are a vertical
     * squash and rebound, never a native lunge. Invisible helper joints
     * (e.g. Snivy's retracted vines) can move the mean several body
     * lengths. Leave this stationary receiver on its own feet. */
    const int held=w==1 && mv.source==1 && mv.nat==511;
    /* Partner attacks supply their own contact recoil. Keep the median
     * native retreat near its field anchor without flattening the pose
     * or pulling the articulated limbs back toward the ground. */
    if(w==1 && mv.source==7) {
        f32 recoil[MAX_POSE_JOINTS];
        int count=0;
        for(int j=0;j<n;j++){
            const f32 d=(a->feet[0]-rdf32(nodes[j]+0x50))*a->front[0]
                       +(a->feet[2]-rdf32(nodes[j]+0x70))*a->front[2];
            if(!isfinite(d))continue;
            int i=count++;
            while(i>0 && recoil[i-1]>d){recoil[i]=recoil[i-1];i--;}
            recoil[i]=d;
        }
        if(count>=3){
            const f32 d=.5f*(recoil[(count-1)/2]+recoil[count/2]);
            const f32 pull=d>0.f ? d*d/(d+.035f*a->height) : 0.f;
            delta[0]+=a->front[0]*pull;
            delta[2]+=a->front[2]*pull;
        }
    }else if(!held && isfinite(len2) && len2>room*room){
        f32 len=sqrtf(len2),over=len-room;
        f32 amt=over*over/((over+.18f*room)*len);
        for(int k=0;k<3;k++)delta[k]-=amt*drift[k];
    }
    int changed=0;
    for(int j=0;j<3;j++)changed|=fabsf(delta[j])>.0001f || a->angle[j]!=0.f || a->scale[j]!=1.f;
    if(!changed)return 0;
    f32 r[3][3];mvpose_matrix(a,r);
    if(!w && mv.source==4 && mv.nat==868 && mvp.last>=49 && mvp.last<=176){
        /* Fillet Away rotates around eff_front01, along the body's
         * forward axis. Shift the draw pivot from the feet to mid-body.
         * Keep the camera and peel on their stationary scene anchors. */
        const f32 pivot=.55f*a->height;
        for(int k=0;k<3;k++)delta[k]+=pivot*((k==1?1.f:0.f)-r[k][1]);
        /* Clear the tips of the feet and ears through all nine rolls.
         * Ease into a single small lift, then settle on the last turn. */
        const f32 u=mvpose_clamp(fminf(mvp.last-49,176-mvp.last)/14.f,0.f,1.f);
        delta[1]+=.11f*a->height*u*u*(3.f-2.f*u);
    }
    u32 saved[MAX_POSE_JOINTS][12];
    for(int i=0;i<n;i++){
        gptr mat=nodes[i]+0x44;
        for(int j=0;j<12;j++)saved[i][j]=rd32(mat+4*j);
        for(int j=0;j<4;j++){
            f32 p[3];
            for(int k=0;k<3;k++)p[k]=rdf32(mat+4*j+16*k)-(j==3?a->feet[k]:0);
            for(int k=0;k<3;k++)wrf32(mat+4*j+16*k,r[k][0]*p[0]+r[k][1]*p[1]+r[k][2]*p[2]+(j==3?a->feet[k]+delta[k]:0.f));
        }
    }
    __real_HSD_JObjDispAll(jobj,view,flags,mode);
    for(int i=0;i<n;i++)for(int j=0;j<12;j++)wr32(nodes[i]+0x44+4*j,saved[i][j]);
    if(!a->measured && mvfx_log()){
        colo_log("moves pose: move-%u transformed actor %d on %d joints at %d\n",mv.nat,w,n,mvp.last);
        a->measured=1;
    }
    return 1;
}

/* Only actor-attached particle sets follow the moving skeleton. Ground,
 * camera and group placements keep their own authored trajectories. */
f32 colo_move_actor_set(u32 run,u32 who,u32 component,f32 unit)
{
    if(!mvp.alive || mv.r<0 || (u32)mv.r!=run || who>1 || dxr[mv.r].mode!=4)return unit;
    MvActor *a=&mvp.a[mvp.self?0:who];
    if(component<3)return a->delta[component];
    f32 href=dmh_off("COLO_MOVES_FX_HREF")?0.f:dxh_env("COLO_MOVES_FX_HREF",120.f);
    if(href<=.5f)return unit;
    return mvpose_clamp(a->height/href,mvp.unit,3.f*mvp.unit);
}


/* The battle grid stores a trainer every third entry. For a spread or
 * field shot, leave every battler available and hide only those trainers.
 * dxh_others(0,0,1) already handles teardown, including an interrupted run. */
static void mvpose_trainers(void)
{
    extern void Sequence_SetVisibility(gptr seq,u32 visible);
    for(int k=0;k<12;k+=3){
        gptr seq=rd32(0x80478170u+16*(k/3));
        if(!seq || !rd8(seq+6) || (dxh_hidden[k] && dxh_hidden[k]!=seq))continue;
        Sequence_SetVisibility(seq,0);
        dxh_hidden[k]=seq;
    }
}

/* On Sword ordinary attacks the authored c125 locator or c99 body-point
 * emitter lives in its subject's moving frame. Leave ground and absolute
 * shot positions untouched, including Scarlet's independently baked paths. */
f32 colo_move_point_offset(u32 run,u32 who,u32 point,u32 axis)
{
    if(!mvp.alive || mv.r<0 || (u32)mv.r!=run || who>1 || axis>2 || point>14 ||
       mv.source!=1 || dxr[mv.r].mode!=4)return 0.f;
    if(!point) {
        /* Glacial Lance's world shots (252..310) use z=-1400 as
         * the impact origin. XD already anchored them to the receiver.
         * Translate the whole flight, retaining the last 200 cm of travel. */
        if(mv.nat!=824 || !who || mvp.self)return 0.f;
        return mvp.a[1].delta[axis]+mvp.a[1].front[axis]*1400.f*mvp.unit;
    }
    return mvp.a[mvp.self?0:who].delta[axis];
}
