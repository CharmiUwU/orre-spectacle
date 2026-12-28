/* Ordinary actors use the current XD models, sections and skinning.
 * Cutscene transforms are applied only while drawing their own joint trees.
 * A skipped render still consumes all the source's motion and visibility commands.
 *
 * What the two do is read whole from the games' own scripts (xd_move_tracks.inc). A place in a
 * script is in centimetres on the script's own field: 0 is the middle between the two, +z the user's side. Sword's two stand
 * 440 apart (Close Combat steps 50, 100 and 150 forward and strikes from there; the giants' 1,400 is another field). Ours
 * are true to size and stand two or three times as far apart, so a place is fitted to both: about its home a body steps as
 * far as the script says, where a script lets them touch (its attacks end some 130 before the middle of the other's body,
 * whoever it is) our two bodies touch, and what our way is longer is spread over the approach, most of it late, as in a run.
 * Before a giant the script's way is the longer one, 1,880, and is shortened in the same manner. */
#define MVFX_POSE_OFFSET 1
typedef struct {
    u16 start,end;
    u8 cmd,who,ref,node,relative,ease;
    u8 frame,axes;          /* the axes the numbers are in (below); which of them count (and MVA_...) */
    f32 xyz[3],w;
} MvCue;
typedef struct { u16 nat,first,count; s16 launch; u8 status,self,spread,others; } MvRange;     /* (launch -1: none of its own; -2: it stays in its idle) */
typedef struct { u16 nat,from; s16 was[3]; u8 who,point,goes,to; s16 off[3]; } MvSet;
#include "xd_move_tracks.inc"
/* (two against two: the few moves whose script has the bodies do otherwise there have their cues in host/xd_move_doubles.inc) */
static const MvCue *const mvcue_games=mvcues, *mvcue_list=mvcues;
#define mvcues mvcue_list
enum { MVF_OWN, MVF_FIELD, MVF_REF };   /* its own axes (+z ahead of it), the field's (+z to the user's side), the reference's own */
enum { MVA_GIANT=0x40, MVA_NOT_GIANT=0x80 };    /* a step for a giant target alone; one that is another before a giant */
#define MV_TOUCH 130.f
/* Before a giant (Sword's own numbers): 220 from the field's middle to the user and 1,660 to the giant, one of 23 m (the middle
 * one of all its giants; from 14.5 to 39). */
#define MV_GIANT_LANE 1880.f
#define MV_GIANT_CM 2300.f

typedef struct { f32 from[3],to[3]; int begin,end,curve; } MvTween;
typedef struct {
    gptr actor,seq,model,root;
    f32 feet[3],center[3],height,delta[3],scale[3],angle[3],front[3];
    MvTween track[3];       /* how far from its feet (ours), its size, its turn */
    s32 hit;
    int measured,ready;
    MvTween way;            /* the same way in the script's centimetres on the script's field */
    f32 unit;               /* our units a centimetre of its own steps */
    f32 home[3],cm,reach;   /* its home there; its height in centimetres; how far its body goes ahead of its feet (ours) */
    f32 wide;               /* and how wide it is */
    f32 round[3];int rounded; /* how wide a ring round it must be, half across, and its middle seen from above, from its feet (mvpose_round) */
    f32 pivot;              /* the size is taken about this share of its height */
    int about;              /* its tilt is about the middle of its body, not about its feet (c13) */
    int unshaded;           /* it throws no shadow (c17) */
    MvTween turn;           /* how far it has turned to the one it faces (c10), in degrees from the way its model stands, */
    f32 yaw,heading;        /* now; and that way, from the +z of the world */
    int drawn;              /* its last drawing was moved from the pose by these (host/move_points.inc), */
    f32 drawn_as[3][3],drawn_by[3],drawn_at[3],drawn_yaw;     /* and where delta and yaw had it then */
    int since,held,still;   /* when its motion began; whether the script holds it (c24); the tick the hold may begin */
    f32 own,held_at;
    int lands,landed,since_up;              /* it comes down before the script holds it (mvpose_land): 1 on its way, 2 done; of which motion; from when on */
    f32 sunk;               /* how far one that hangs in the air in its hurt pose has been let down (mvpose_down) */
    MvTween look;f32 face[3];int looks; /* (two against two: host/move_doubles.inc) its turn by the script's commands for four; where it faces */
    int faces;              /* it looks at the other one up to this tick, whatever the script says (mvd_meet) */
    int turning;            /* the turn of its own that it is in is a further one (c9), not the way home (c5) */
} MvActor;
static struct {
    int alive,last,enabled,hide,self,status,spread;
    int giant;                              /* the target is a giant: the script has its field and its effects for that */
    u32 first,stop,launch;
    f32 unit,gap;                           /* the distance of the two, and 1/1400 of it */
    f32 body;                               /* our units a centimetre of a body: ours are 10 to the metre */
    MvActor a[2];
    struct {gptr actor;u32 hit;} extra[4];
    int nextra,beam_n,beam_frame;
    f32 beam_origin[MAX_POSE_JOINTS],beam_pull;
    gptr paced;             /* the user's model while its blow plays at a speed of the move's own (host/move_timing.inc) */
    f32 pace,own,fast,strike;
    int blow,touches;
    int friends;            /* user and target stand on the same side */
    int mine;               /* the user's motion was started here (host/move_timing.inc may play it by a plan of its own) */
    int idle;               /* the script keeps the user in its idle by a command of its own and names no attack for it */
    u32 opening;            /* the tick of the script's own first attack motion */
    f32 mid[3],fx[3],fz[3],touch,home;  /* the script's field on ours; the distance at which the two bodies touch; the homes' distance (cm) */
} mvp;
enum { MVP_PAST=1024 };
#include "move_doubles.h"         /* (a battle of two against two: the targets after the first one, who take its place for their turn) */
static struct { f32 ours[3],script[3]; } mvpose_past[2+MVD_MORE][MVP_PAST];     /* where each of them was at every tick so far */

static f32 mvpose_clamp(f32 x, f32 lo, f32 hi) { return x>lo ? (x<hi ? x : hi) : lo; }
static f32 mvpose_len(const f32 d[3]) { return sqrtf(d[0]*d[0]+d[2]*d[2]); }
static f32 mvpose_ease(int curve,f32 u)
{
    u=mvpose_clamp(u,0.f,1.f);
    if(!curve)return u;
    if(mv.source!=4)return dmh_ease((u32)curve,u);
    /* Scarlet's list has the sine after the powers: quad, cubic, quart, quint, sine, expo, circ, back */
    static const u8 family[8]={1,2,3,4,0,5,6,7};
    const int k=(curve-1)/3;
    return dmh_ease((u32)(k<8 ? 3*family[k]+1+(curve-1)%3 : 27),u);
}
static void mvpose_track(const MvTween *t,int f,f32 *v)
{
    const f32 u=t->end<=t->begin ? 1.f : mvpose_ease(t->curve,(f-t->begin)/(f32)(t->end-t->begin));
    for(int j=0;j<3;j++) v[j]=t->from[j]+(t->to[j]-t->from[j])*u;
}
static void mvpose_key(MvTween *t,const MvCue *q,const f32 end[3])
{
    f32 value[3]; mvpose_track(t,q->start,value);
    memcpy(t->from,value,sizeof value); memcpy(t->to,end,sizeof value);
    t->begin=q->start;t->end=q->end;t->curve=q->ease;
}
/* How far the script has taken a body, for the camera. One that shrinks about its middle leaves the floor with its feet, but it has not leapt: the view of
 * both rose after a huge one that Roar blew away, by half its height, and sank again */
static void mvfx_pose_offset(int who,f32 delta[3])
{
    const MvActor *a=mvp.alive && mv.r>=0 && (unsigned)who<2 ? mvp.a+who : 0;
    for(int k=0;k<3;k++)delta[k]=a ? a->delta[k] : 0.f;
    if(a && a->pivot>0.f && a->scale[1]<1.f && !dmh_off("COLO_MOVES_FX_SENT"))delta[1]-=a->pivot*a->height*(1.f-a->scale[1]);
}
/* its script has it on its way to the other one, or sets it off within ten ticks */
static int mvpose_goes(int who,int f)
{
    if(!mvp.alive || mv.r<0)return 0;
    for(u32 i=mvp.first;i<mvp.stop;i++){
        const MvCue *q=mvcues+i;
        if((int)q->start>f+10)break;
        if(((int)q->start>=f || (int)q->end>f) && q->cmd==3 && q->who==who && q->ref!=who)return 1;
    }
    return 0;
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
static void mvflinch_new(gptr seq,int section);
static int mvpose_play(gptr out,int which,const char* label)
{
    if(!out || !mvp.enabled || mv.r<0) return 0;
    const gptr seq=fightOutPokemon_GetSequencePtr(out);
    if(!dxh_model_of_seq(seq))return 0;
    gptr slots=rd32(seq+0x9c);
    int sec=mvfx_varied(slots,which,mv.nat);
    if(!slots || sec<1 || sec>16)return 0;
    if(!rd32(slots+0xd0*sec+4)) {
        if(sec>2 || !rd32(slots+0xd0*(3-sec)+4))return 0;
        sec=3-sec;
    }
    mvfx_motion(out,sec,label);
    if(which==3)mvflinch_new(seq,sec);
    return 1;
}
/* told: the script itself has the target feel it at this tick, which a status move may do as well (Gastro Acid) */
static void mvpose_contact(int f,int told)
{
    MvActor *t=&mvp.a[1];
    if(mvp.self || !mvp.enabled || mvd_spared() || !mvpose_matches(t) || (mvp.status ? !told || mvp.friends : !mv.tkind)) return;
    if(mv.tgt_done && f-t->hit<10)return;
    mv.tgt_done=1; t->hit=f; t->since=f;
    mvpose_play(mv.tgt,3,"target");
    for(int i=0;i<mvp.nextra;i++)mvpose_play(mvp.extra[i].actor,3,"spread");
}
/* A second damage animation is allowed only after the battle script has actually
 * supplied that actor. Never infer damage from a nearby slot or from the target area. */
static void mvfx_target_added(gptr defender,u32 hit_index)
{
    if(!mvp.alive || mv.r<0 || !defender || defender==mv.user || mvp.self || mvp.status || !mv.tkind)return;
    if(mvd_added(defender,hit_index))return;            /* (two against two: it feels it with the first one) */
    if(defender==mv.tgt){
        if(hit_index>mv.hit_index && mv.tgt_done && mvp.last-mvp.a[1].hit>=10) {
            mvp.a[1].hit=mvp.a[1].since=mvp.last;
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
/* The user's motion at k times its own speed until tick `until`, where its blow lands; then its own again. A motion
 * that starts meanwhile has XD's own speed from the start (ModelSequence::DoAnimation sets it), and is left alone. */
extern f32 GSmodelGetAnimRate(gptr model);
extern void GSmodelSetAnimRate(gptr model,f32 rate);
extern f32 GSmodelGetAnimFrame(gptr model);
static void mvpose_pace(gptr seq,f32 k,int until)
{
    const gptr model=dxh_model_of_seq(seq);
    const f32 own=model?GSmodelGetAnimRate(model):0.f;
    mvp.paced=0;
    if(!isfinite(own) || own<=0.f || fabsf(k-1.f)<.02f)return;
    mvp.paced=model;mvp.own=own;mvp.fast=own*k;mvp.blow=until;
    GSmodelSetAnimRate(model,mvp.fast);
}
static void mvpose_pace_end(void)
{
    const gptr model=mvp.paced;
    mvp.paced=0;
    if(model && mvp.a[0].model==model && mvpose_matches(&mvp.a[0]) && fabsf(GSmodelGetAnimRate(model)-mvp.fast)<1.e-4f)
        GSmodelSetAnimRate(model,mvp.own);
}
/* c24: the script's own speed for a Pokemon's motion, 0 to hold its pose (a charge kept until the beam leaves, a body
 * that shakes in pain without moving on). Given back at 1, and at the move's end; a motion begun since is not touched. */
static void mvpose_speed(int w,f32 k)
{
    MvActor *a=&mvp.a[w];
    if(!mvpose_matches(a)){a->held=0;return;}
    const f32 now=GSmodelGetAnimRate(a->model);
    if(a->held && fabsf(now-a->held_at)<1.e-4f)GSmodelSetAnimRate(a->model,a->own);
    a->held=0;
    if(fabsf(k-1.f)<.02f)return;
    if(!w && mvp.paced==a->model)mvpose_pace_end();
    a->own=GSmodelGetAnimRate(a->model);
    if(!isfinite(a->own) || a->own<=0.f)return;
    a->held_at=a->own*mvpose_clamp(k,0.f,3.f);a->held=1;
    GSmodelSetAnimRate(a->model,a->held_at);
}
/* A blow is felt once, as in the games: their own motion for it is over two thirds of a second after the blow. Our packs draw it out to 84 frames, nearly
 * three seconds: up to its strongest pose at its own speed, a second and more of rocking there, then the way back at half its speed (its timing when
 * it was converted, made for the game's own short moves, whose flash and dust hid it). The scripts of the newer moves go on for 73 ticks after their last blow
 * (the median of 556 moves), and for 47 of them the one that was struck stood in that pose: leaning back on one foot, reared up, at the height of its hop.
 * So it goes on, three frames after its strongest pose, from where the way back begins, at the clip's own speed, and is at rest some 50 ticks after the
 * blow (host/motion_blend.inc sees the leap and draws one way of the two). It is held only while the script holds it (c24), and goes on from there.
 * Where the rocking begins and ends stands in no file. It is read from the motion itself, once for each look: how far all the joints turn from frame to frame,
 * against the converter's own rhythm. Over all 1,436 looks its beginning is right in 1,412 (within 3 frames in 1,425) and its end in 1,322 (within 4 in
 * 1,385); the others rock for one turn more, or are back a little sooner. A motion that is not drawn out so is left as it is. */
enum { MVFLINCH=8, MVFL_END=83 };
static struct { gptr seq,model;int section,stage,peak,back;u32 begun;       /* stage 1: its motion begins, 2: it goes up to its strongest pose */
                gptr bar;u32 empty; } mvflinch[MVFLINCH];                    /* whose HP bar falls meanwhile, and when that is empty (mvflinch_more) */
static struct { gptr model,root;u32 species;s32 motion;int joints,peak,back;
                u8 slight,left[MVFL_END+1]; } mvflinch_looks[MVFLINCH];     /* how much of the strongest pose there is at a frame, in hundredths */
static void mvflinch_new(gptr seq,int section)
{
    int i=0;
    while(i<MVFLINCH && mvflinch[i].seq!=seq)i++;
    if(i==MVFLINCH)for(i=0;i<MVFLINCH-1 && mvflinch[i].stage;)i++;
    memset(mvflinch+i,0,sizeof *mvflinch);
    mvflinch[i].seq=seq;mvflinch[i].model=dxh_model_of_seq(seq);mvflinch[i].section=section;mvflinch[i].stage=1;mvflinch[i].begun=g8d_now();
}
/* how like the rocking what lies between two frames of the motion is */
static f32 mvflinch_like(const f32 *turned,int peak,int back,f32 *rhythm)
{
    static f32 rock[MVFL_END][MVFL_END];static u8 made[MVFL_END];
    const int n=back-peak,m=n-7;
    if(!made[n]){
        const f32 w=6.2831853f*(fmaxf(1.f,floorf(n/20.f))+.5f)/n;
        for(int i=0;i<n;i++){const f32 t=i+.5f;rock[n][i]=fabsf(2.5f*expf(-t/90.f)*(sinf(w*t)*w-(1.f-cosf(w*t))/90.f)+3.f/n);}
        made[n]=1;
    }
    f32 both=0.f,own=1.e-9f,like=0.f,after=0.f;
    for(int i=0;i<m;i++){const f32 a=turned[peak+i],t=rock[n][i];both+=a*t;own+=a*a;like+=t*t;}
    for(int i=back+6;i<MVFL_END;i++)after+=turned[i]/(f32)(MVFL_END-back-6);
    *rhythm=both*both/(like*own);
    /* (what goes before the rocking is quicker than its first step; its swing goes by the speed of the way back; no clip is shorter than 20 frames) */
    return *rhythm+.05f*fminf(turned[peak-1]/(turned[peak]+1.e-6f),6.f)/6.f+.005f*n-.002f*(peak+.5f*(80-back)-20.f)-.008f*peak
        -.15f*fminf(fabsf(logf(fmaxf(both/like,1.e-6f)/fmaxf(after,1.e-6f))),2.f);
}
/* Its strongest pose is hardly another than its rest (the giant Cinderace, one look in ten): there its joints are away from their places at rest by less
 * than 7.5 hundredths of its height on the average */
static int mvflinch_slight(gptr model,const gptr *nodes,int n,int strongest)
{
    extern void GSmodelSetAnimFrame(gptr model,f32 frame);
    extern void HSD_JObjSetupMatrixSub(void*);
    static f32 rest[MAX_POSE_JOINTS][3];
    f32 way=0.f,low=1.e9f,high=-1.e9f;
    for(int go=0;go<2;go++){
        GSmodelSetAnimFrame(model,go ? (f32)strongest : (f32)MVFL_END);
        for(int i=0;i<n;i++){
            f32 off=0.f;
            if((rd32(nodes[i]+0x14)&0x800040u)==0x40u)HSD_JObjSetupMatrixSub(G(nodes[i]));
            for(int k=0;k<3;k++){
                const f32 at=rdf32(nodes[i]+0x50+16*k);
                if(go)off+=(at-rest[i][k])*(at-rest[i][k]);
                else rest[i][k]=at;
            }
            if(go)way+=sqrtf(off)/n;
            else {low=fminf(low,rest[i][1]);high=fmaxf(high,rest[i][1]);}
        }
    }
    if(mvfx_log())colo_log("moves pose: at its strongest, frame %d, its joints are %.1f hundredths of its height from their rest\n",strongest,(double)(100.f*way/fmaxf(high-low,1.e-3f)));
    return way<.075f*(high-low);
}
static void mvflinch_read(gptr model,const gptr *nodes,int n,int *peak,int *back,u8 *left,u8 *slight)
{
    extern void GSmodelSetAnimFrame(gptr model,f32 frame);
    static f32 was[MAX_POSE_JOINTS][3],rest[MAX_POSE_JOINTS][3];
    static u16 below[MAX_POSE_JOINTS];                      /* (a joint counts for all that hangs on it: the trunk, not the tips of a flame) */
    f32 turned[MVFL_END],away[MVFL_END+1],most=1.e-6f,best=-1.e9f,sure=0.f;
    struct timespec from,to;
    const f32 at=GSmodelGetAnimFrame(model);
    int strongest=0;
    *peak=*back=0;*slight=0;
    memset(left,0,MVFL_END+1);
    if(fabsf(rdf32(model+0x88)-MVFL_END)>.5f || n<4)return;
    for(int i=0;i<n;i++)below[i]=1;
    for(int i=n-1;i>0;i--)for(int j=i-1;j>=0;j--)if(nodes[j]==rd32(nodes[i]+0xc)){below[j]=(u16)(below[j]+below[i]);break;}
    clock_gettime(CLOCK_MONOTONIC,&from);
    GSmodelSetAnimFrame(model,(f32)MVFL_END);               /* (the clip ends in the rest pose) */
    for(int i=0;i<n;i++)for(int k=0;k<3;k++)rest[i][k]=rdf32(nodes[i]+0x1c+4*k);
    for(int f=0;f<=MVFL_END;f++){
        f32 way=0.f;
        away[f]=0.f;
        GSmodelSetAnimFrame(model,(f32)f);
        for(int i=0;i<n;i++)for(int k=0;k<3;k++){
            const f32 r=rdf32(nodes[i]+0x1c+4*k), d=remainderf(r-was[i][k],6.2831853f);
            if(isfinite(d))way+=fabsf(d);
            was[i][k]=r;
            const f32 off=remainderf(r-rest[i][k],6.2831853f);
            if(isfinite(off))away[f]+=fabsf(off)*below[i];
        }
        if(f)turned[f-1]=way;
        if(away[f]>most){most=away[f];strongest=f;}
    }
    for(int f=0;f<=MVFL_END;f++)left[f]=(u8)(100.f*away[f]/most);
    *slight=(u8)mvflinch_slight(model,nodes,n,strongest);
    GSmodelSetAnimFrame(model,at);
    for(int p=1;p<30;p++)
        for(int l=(p>10 ? p+18 : 28)/2*2;l<=68 && l<=40+2*p;l+=2){
            f32 rhythm;
            if(l<p+18 || l-p<(MVFL_END-p)/3-1)continue;
            const f32 like=mvflinch_like(turned,p,l,&rhythm);
            if(like>best){best=like;sure=rhythm;*peak=p;*back=l;}
        }
    if(sure<.5f)*peak=*back=0;
    clock_gettime(CLOCK_MONOTONIC,&to);
    if(mvfx_log())colo_log("moves pose: the hurt motion of %08x (%d joints): strongest at frame %d, on its way back from %d (%.2f sure, %.1f ms)\n",
        model,n,*peak,*back,(double)sure,(double)(to.tv_sec-from.tv_sec)*1000.+(double)(to.tv_nsec-from.tv_nsec)/1.e6);
}
/* from the strongest pose to the way back, at the clip's own speed */
static void mvflinch_on(int i)
{
    extern void GSmodelSetAnimFrame(gptr model,f32 frame);
    const gptr model=dxh_model_of_seq(mvflinch[i].seq);
    const f32 at=GSmodelGetAnimFrame(model), rate=GSmodelGetAnimRate(model);
    if(mvfx_log())colo_log("moves pose: move-%u at %d: %08x has felt it, on from frame %.1f to %d\n",mv.nat,mvp.last+1,model,(double)at,mvflinch[i].back);
    if(at<mvflinch[i].back-1.f)GSmodelSetAnimFrame(model,(f32)mvflinch[i].back);
    GSmodelSetAnimRate(model,2.f*rate);
    mvflinch[i].stage=0;
}
/* it is one of those on the field: a giant's that is made anew in the middle of its faint (g8d_remake), or one called back, is gone, and its memory another's */
static int mvflinch_stands(gptr seq)
{
    for(int k=0;k<12;k++)if(seq && k%3 && rd32(0x80478170u+16*(k/3)+4*(k%3))==seq)return 1;
    return 0;
}
/* which of the looks read so far this one is */
static int mvflinch_look(gptr seq,gptr model)
{
    static u32 turn;
    static gptr nodes[MAX_POSE_JOINTS];
    const gptr root=rd32(model+0xc);
    const u32 species=rd16(seq+4);
    const int joints=max_pose_tree(root,nodes,0,0);
    int k=0;
    while(k<MVFLINCH && (mvflinch_looks[k].model!=model || mvflinch_looks[k].root!=root || mvflinch_looks[k].species!=species
        || mvflinch_looks[k].joints!=joints || mvflinch_looks[k].motion!=(s32)rd32(model+0x78)))k++;
    if(k==MVFLINCH){
        k=(int)(turn++%MVFLINCH);
        mvflinch_looks[k].model=model;mvflinch_looks[k].root=root;mvflinch_looks[k].species=species;mvflinch_looks[k].joints=joints;mvflinch_looks[k].motion=(s32)rd32(model+0x78);
        mvflinch_read(model,nodes,joints,&mvflinch_looks[k].peak,&mvflinch_looks[k].back,mvflinch_looks[k].left,&mvflinch_looks[k].slight);
        if(mvfx_log()){
            char line[128];int m=0;
            for(int f=0;f<=MVFL_END;f+=4)m+=snprintf(line+m,sizeof line-m," %u",mvflinch_looks[k].left[f]);
            colo_log("moves pose: what there is of it at each fourth frame:%s\n",line);
        }
    }
    return k;
}
/* 1: it is in its hurt motion, on its way to the strongest pose, and nobody holds it */
static int mvflinch_up(int i)
{
    const gptr seq=mvflinch[i].seq,model=mvflinch_stands(seq)?dxh_model_of_seq(seq):0,slots=model?rd32(seq+0x9c):0;
    if(!slots || model!=mvflinch[i].model || rd8(seq+0x52)!=mvflinch[i].section || g8d_now()-mvflinch[i].begun>(mvflinch[i].stage==1 ? 12u : 300u))mvflinch[i].stage=0;
    if(!mvflinch[i].stage || rd32(model+0x78)!=rd32(slots+0xd0*mvflinch[i].section+0x90))return 0;
    const f32 at=GSmodelGetAnimFrame(model);
    if(mvflinch[i].stage==1){
        if(at<1.f || at>6.f)return 0;                       /* (the one before it still plays) */
        const int k=mvflinch_look(seq,model);
        mvflinch[i].peak=mvflinch_looks[k].peak;mvflinch[i].back=mvflinch_looks[k].back;
        mvflinch[i].stage=mvflinch[i].back?2:0;
    }
    return mvflinch[i].stage==2 && GSmodelGetAnimRate(model)>1.e-3f;
}
/* its HP bar still falls: it goes on rocking in its strongest pose, a turn of the converter's rhythm back where that ends. With nothing left it is on its
 * way back in time to be at rest as its bar is empty (or at once, if that is too short), and faints from there, as in the games */
static int mvflinch_rocks(int i,gptr model,f32 at)
{
    extern void GSmodelSetAnimFrame(gptr model,f32 frame);
    extern u32 fightFloor_GetFightType(u32 floor);
    extern u32 fightMenuGetFightOutPokemonPtrToStatusMenuId(gptr out,u32 type,u32 flag);
    extern s32 menuFightStatusWaitAnimeHP(s32 id,u8 wait);
    if(!mvflinch[i].bar || (mvflinch[i].empty && (s32)(g8d_now()+(u32)(MVFL_END-mvflinch[i].back)-mvflinch[i].empty)>=0))return 0;
    const u32 menu=fightMenuGetFightOutPokemonPtrToStatusMenuId(mvflinch[i].bar,fightFloor_GetFightType(0)&0xFF,1);
    if(!menu || !menuFightStatusWaitAnimeHP((s32)menu,0))return 0;
    const int n=mvflinch[i].back-mvflinch[i].peak;
    if(at>=mvflinch[i].back-1.f)GSmodelSetAnimFrame(model,at-n/(fmaxf(1.f,floorf(n/20.f))+.5f));
    return 1;
}
static void mvflinch_step(void)
{
    for(int i=0;i<MVFLINCH;i++){
        if(!mvflinch[i].stage || !mvflinch_up(i))continue;
        const gptr model=dxh_model_of_seq(mvflinch[i].seq);
        const f32 at=GSmodelGetAnimFrame(model);
        if(!mvflinch_rocks(i,model,at) && at>=mvflinch[i].peak+3.f)mvflinch_on(i);
    }
}
/* one of them is to come down now; at the end of the move all are on their way who have got near their strongest pose (the script's hold, given back
 * there, may have come before it) */
static void mvflinch_now(gptr seq)
{
    for(int i=0;i<MVFLINCH;i++)if(mvflinch[i].stage && mvflinch[i].seq==seq && mvflinch_up(i))mvflinch_on(i);
}
static void mvflinch_end(void)
{
    for(int i=0;i<MVFLINCH;i++)
        if(mvflinch[i].stage && !mvflinch[i].bar && mvflinch_up(i) && GSmodelGetAnimFrame(dxh_model_of_seq(mvflinch[i].seq))>=fminf(mvflinch[i].peak-1.f,4.f))mvflinch_on(i);
}
/* The others that a move on several has struck feel it with the first one, in the picture of them all. Their HP bars fall one to four seconds after that, each
 * in a view of its own, and there they stood at rest and blinked. Whoever is struck so feels it once more as his bar begins to fall (mvhit_blow, whose sound
 * comes there and only there), until it has fallen. Not one that sleeps, is in his ice, falls already, is out of sight or behind a doll. In a battle of one
 * against one nobody is a further target. COLO_MOVES_FX_AGAIN=0: as before */
static int mvd_further(gptr out);                                /* (host/move_doubles.inc) */
static int mvflinch_may(gptr out)                                /* its hurt motion's section; 0: it cannot be seen to feel it now */
{
    const gptr seq=fightOutPokemon_GetSequencePtr(out),slots=dxh_model_of_seq(seq)?rd32(seq+0x9c):0;
    const int section=mvfx_section(3);
    if(!slots || section<1 || section>16 || !rd32(slots+0xd0*section+4))return 0;
    if(!rd8(seq+6) || (rd8(seq+0x54)&14) || (rd8(seq+0x52) && rd8(seq+0x52)!=section) || fightOutPokemonGetJoutaiMigawariHp(out))return 0;
    return section;
}
/* a tick for each hundredth of the whole bar */
static int mvflinch_ticks(gptr out,s32 hp,s32 to)
{
    Battler b;
    read_battler(out,&b);
    return b.max_hp ? 100*(hp-to)/(s32)b.max_hp : 0;
}
static void mvflinch_more(gptr out,int section,s32 hp,s32 to)
{
    const gptr seq=fightOutPokemon_GetSequencePtr(out);
    for(int go=0;go<2;go++){
        for(int i=0;i<MVFLINCH;i++)
            if(mvflinch[i].stage && mvflinch[i].seq==seq){                  /* (on its way up: this is the one) */
                mvflinch[i].bar=out;mvflinch[i].empty=to>0 ? 0 : g8d_now()+(u32)mvflinch_ticks(out,hp,to);
                return;
            }
        if(!go)mvfx_motion(out,section,"once more, as its bar falls,");
    }
}
static void mvflinch_again(gptr out,gptr dealer,s32 hp,s32 to,u32 flags)
{
    if((flags&0x20) || !dealer || dealer!=mvfx_cast || !mvd_further(out) || dmh_off("COLO_MOVES_FX_AGAIN"))return;
    const int section=mvflinch_may(out);
    if(section)mvflinch_more(out,section,hp,to);
}
/* A Max Move strikes its target in its own pictures; the bar falls after the white, in the battle's view, 40 to 160 ticks later. Mostly the drawn-out hurt
 * motion, which nobody sends on there, lasts so long, and is left as it is. Where the blow comes early (Volt Crash 107 ticks before the bar, G-Max Fireball
 * 119, Max Wyrmwind 152) the target was on its way back or at rest by then, and stood there with its everyday face while up to 300 HP went; for one look in
 * six little is left of the pose long before its way back; and one in ten hardly shows it at all (the giant Cinderace). Such a one feels it once more, and
 * stays in it until the bar has fallen; so does one whose bar lasts longer than its pose. COLO_MOVES_FX_AGAIN=0: as before */
static void mvflinch_late(gptr out,gptr dealer,s32 hp,s32 to,u32 flags)
{
    if((flags&0x20) || !out || !dealer || out==dealer || !g8d_active(dealer) || dmh_off("COLO_MOVES_FX_AGAIN"))return;
    if(dealer!=fightTargetGetPtrAsNowFightType(0x11,0) || out!=fightTargetGetPtrAsNowFightType(0x12,0))return;
    const int section=mvflinch_may(out);
    if(!section)return;
    const gptr seq=fightOutPokemon_GetSequencePtr(out),model=dxh_model_of_seq(seq);
    if(rd8(seq+0x52)==section && rd32(model+0x78)==rd32(rd32(seq+0x9c)+0xd0*section+0x90)){
        const int k=mvflinch_look(seq,model),back=mvflinch_looks[k].back,ticks=mvflinch_ticks(out,hp,to);
        const f32 at=GSmodelGetAnimFrame(model),then=fminf(at+ticks*GSmodelGetAnimRate(model),MVFL_END);       /* (as its bar comes to rest) */
        const int in=at>=0.f && at<=MVFL_END, now=in?mvflinch_looks[k].left[(int)at]:0, end=in?mvflinch_looks[k].left[(int)then]:0;
        const int kept=mvflinch_looks[k].slight ? 101 : 50;                      /* (one that hardly shows it: again in any case) */
        if(mvfx_log())colo_log("moves pose: its bar falls for %d ticks and %08x is at frame %.1f of its hurt motion (on its way back from %d): %d hundredths of its strongest pose, %d then\n",
            ticks,model,(double)at,back,now,end);
        if(now>=kept && end>=kept && (to>0 || at>=back))return;
        if(now>=kept && at<back){                                               /* (it is in it still, and stays there) */
            int i=0;
            mvflinch_new(seq,section);
            while(mvflinch[i].seq!=seq)i++;
            mvflinch[i].stage=2;mvflinch[i].peak=mvflinch_looks[k].peak;mvflinch[i].back=back;
        }
    }
    mvflinch_more(out,section,hp,to);
}
/* A pose that is kept is one that stands. Where the script stops the target's hurt motion (c24, some twelve ticks after the blow) while it is in
 * the air, in a hop, it comes down first, on its way back, and is held where it is down. So does Venusaur, that rears up when it is struck: its hind feet
 * do stand, but under such a body nobody sees them, and it hung in the air with its shadow apart, 40 to 100 ticks long. (Of all 1,461 looks 37 keep
 * their front, or all of them, off the floor at their strongest pose. Drawn one by one, the others stand plainly upon their hind legs: Stantler,
 * Growlithe, Ninetales. That is their games' own flinch, and stays.) */
static int mvpose_landing(const MvActor *a){return a->lands==1;}
static int mvpose_rears(const MvActor *a){return g6_national_species(a->actor)==3;}
/* how far its feet are off the floor in its present pose, in its own heights: all of it, or the front of one that rests on the floor over half its
 * height and more from front to back (its outermost points: host/xd/modelpose.inc). 0: it stands, or it never does. all: how far all of it is,
 * gap: the same in the field's units; from where it rests */
static int mvpt_posed(gptr model);                              /* (host/move_points.inc: one that is out of the picture keeps its last pose) */
static f32 mvpose_aloft(const MvActor *a,f32 *all,f32 *gap)
{
    DcBody b;
    *all=*gap=0.f;
    f32 p[DC_POINTS][3],low=1.e6f,front=1.e6f,ahead=-1.e6f,behind=1.e6f;
    /* (its model may be gone: one that is let down after its move is kept until it stands, and may faint and be freed before that) */
    if(!mvpose_matches(a) || !dc_on() || colo_dynamax_giant_weight(a->model)>.5f || !dc_body(a->model,DC_NOW,0.f,&b))return 0.f;
    const f32 h=b.hi[1]-b.lo[1], rest=fmaxf(b.lo[1],0.f);
    if(!(h>1.f) || rest>.05f*h)return 0.f;
    mvpt_posed(a->model);
    for(int i=0;i<DC_POINTS;i++){p[i][0]=p[i][2]=0.f;p[i][1]=1.e6f;}
    if(!colo_battle_body_poses(a->model,p[0]))return 0.f;
    for(int i=0;i<DC_POINTS;i++){
        if(p[i][1]>1.e5f)continue;
        low=fminf(low,p[i][1]);
        if(b.own[i][1]<.05f*h){ahead=fmaxf(ahead,b.own[i][2]);behind=fminf(behind,b.own[i][2]);}
    }
    if(ahead-behind>=.5f*h)
        for(int i=0;i<DC_POINTS;i++)if(p[i][1]<1.e5f && p[i][2]>.5f*(ahead+behind))front=fminf(front,p[i][1]);
    if(low>1.e5f)return 0.f;
    low=fmaxf(low-rest,0.f);
    *gap=low;*all=low/h;
    return (front<1.e5f ? fmaxf(low,front-rest) : low)/h;
}
/* Who hangs in the air by nature, a bat or a serpent, comes down to the floor now and then while it only waits, so where it rests does not tell:
 * the most that its lowest point was seen over that, in its own heights, while it waits for a blow or its turn. Kept from move to move. */
static struct { gptr model; u32 species; f32 up; } mvpose_waits[8];
static f32 *mvpose_floats(const MvActor *a)
{
    static u32 turn;
    const u32 species=g6_national_species(a->actor);
    for(int i=0;i<8;i++)if(mvpose_waits[i].model==a->model && mvpose_waits[i].species==species)return &mvpose_waits[i].up;
    const u32 i=turn++&7u;
    mvpose_waits[i].model=a->model;mvpose_waits[i].species=species;mvpose_waits[i].up=0.f;
    return &mvpose_waits[i].up;
}
static void mvpose_watch(const MvActor *a)
{
    f32 all,gap;
    if(!mvpose_matches(a) || rd8(a->seq+0x52))return;              /* (its motion is not the one of waiting) */
    f32 *up=mvpose_floats(a);
    mvpose_aloft(a,&all,&gap);
    *up=fmaxf(*up,all);
}
static void mvpose_land(MvActor *a,int f)
{
    const int t=f-a->since, due=a->still && f>=a->still && t>=9;
    if(!mv.tgt_done || mvp.self || a->hit!=a->since || !mvpose_matches(a)){a->lands=0;return;}
    if(a->landed!=a->since+1){a->landed=a->since+1;a->lands=0;}                                 /* (a new motion) */
    if(a->lands>1 || (!a->lands && !due))return;
    if(!a->lands && *mvpose_floats(a)>.05f){a->lands=2;return;}
    f32 all,gap;
    const f32 front=mvpose_aloft(a,&all,&gap), up=mvpose_rears(a)?front:all;
    if(!a->lands){
        if(a->delta[1]>.05f*a->height)return;                       /* (the script itself has it in the air) */
        a->lands=up<=.05f ? 2 : 1;
        a->since_up=f;
        if(a->lands>1)return;
        mvflinch_now(a->seq);
        if(mvfx_log())colo_log("moves pose: move-%u at %d: the target is %.2f of its height over the floor with %s, and comes down\n",mv.nat,f,(double)up,all>.05f?"all of it":"its front");
        return;
    }
    if(up<=.02f || f>=a->since_up+(mvpose_rears(a)?48:16)){          /* (one that does not come down by itself: mvpose_down) */
        a->lands=2;
        if(mvfx_log())colo_log("moves pose: move-%u at %d: it stands (%.2f), %d ticks after the blow\n",mv.nat,f,(double)up,t);
    }
}
/* And who does not come down by itself is let down. A few looks (Taillow, Whimsicott, Tapu Koko, ...) hang a tenth to a quarter of their height over the
 * floor in the pose that the script holds. From the sixteenth tick after the blow on they go down to where they rest, within a quarter of a second,
 * and get back as much of it as their pose comes down of itself: also when the move is over before their motion is (mvpose_draw_after). */
static void mvpose_down(MvActor *a,int f,int ticks)
{
    f32 all=0.f,gap=0.f;
    const int hangs=mv.tgt_done && !mvp.self && a->hit==a->since && a->held && a->held_at<=0.f && f>=a->since+16 && a->delta[1]<=.05f*a->height && mvpose_matches(a) && *mvpose_floats(a)<=.05f;
    if(hangs || a->sunk>0.f)mvpose_aloft(a,&all,&gap);
    if(a->sunk<=0.f){
        if(!hangs || all<=.05f)return;
        if(mvfx_log())colo_log("moves pose: move-%u at %d: the target hangs %.2f of its height over the floor, and is let down\n",mv.nat,f,(double)all);
    }
    const f32 k=1.f-powf(.85f,(f32)ticks);
    a->sunk=gap<=a->sunk ? gap : a->sunk+((hangs ? gap : 0.f)-a->sunk)*k;       /* (struck again, or lifted by the script: given back as gently) */
    if(!hangs && a->sunk<.005f*a->height)a->sunk=0.f;
    a->delta[1]-=a->sunk;
}
static void mvtone_release(void);
static MvActor mvpose_after[2+MVD_MORE];        /* (mvpose_draw_after; two against two: the further targets, too) */
static u32 mvpose_ended;
static int mvpose_four;                 /* that move was one of two against two (mvd_faces) */
static u32 mvpose_holds;                /* its last picture was its own, and may stay up to this tick */
static f32 mvpose_seen[6];              /* where that was taken from, then the last one after it, */
static u32 mvpose_seen_at;              /* and when */
static gptr cmfx_eye(f32 eye[3]);       /* (host/common_fx.inc) */
static int mvpose_view(f32 v[6])        /* the picture's eye now, and the way back from what it looks at */
{
    extern gptr GScameraGetMatrixPtr(gptr camera);
    const gptr camera=cmfx_eye(v),view=camera?GScameraGetMatrixPtr(camera):0;
    for(int k=0;k<3 && view;k++)v[3+k]=rdf32(view+32+4*k);
    return view!=0;
}
/* The first of each picture after a move of two against two. It is the move's own last one still (the script's last view stays, host/gen8_dmxcam.inc and common_fx.inc): whoever is
 * turned stays so. It is taken from somewhere else than the one before it, and not the next of a glide: nobody is turned any more. */
static void mvpose_next(void)
{
    f32 v[6],way=0.f,turn=0.f;
    if(mvpose_seen_at==g8d_now() || !mvpose_view(v))return;
    mvpose_seen_at=g8d_now();
    for(int k=0;k<3;k++){way+=(v[k]-mvpose_seen[k])*(v[k]-mvpose_seen[k]);turn+=v[3+k]*mvpose_seen[3+k];}
    if(way>6.25f || turn<.998f)for(int w=0;w<2+MVD_MORE;w++)mvpose_after[w].turn.from[0]=0.f;
    else if(way<.01f && turn>.99998f && g8d_now()<mvpose_holds)mvpose_ended=g8d_now();
    memcpy(mvpose_seen,v,sizeof v);
}
static void mvpose_leaves(int own)              /* a move of two against two is over; own: its last picture is not the battle's */
{
    mvpose_four=1;mvpose_ended=g8d_now();mvpose_seen_at=mvpose_ended-1;mvpose_holds=own?mvpose_ended+150u:0;
    if(!mvpose_view(mvpose_seen))memset(mvpose_seen,0,sizeof mvpose_seen);
}
/* The game's own signs of one that sleeps or is frozen, letters over its head and ice about it, are two generators of its sequence, and they
 * stay at the place where the battle knows the body: Megahorn pushed a frozen Blastoise back, and its ice hung on in the empty air beside
 * it. They are out of sight while a move has the body further from there than .15 of its height, and for two ticks more: a picture's bodies are
 * made ready in the tick before it (host/move_halves.inc), its particles are not. The game shows them anew at every tick (ModelSequence::Update),
 * also at a move's last ones, when nothing here moves any more: so they are hidden before each drawing, and are back by themselves after that. */
static struct { gptr seq;u32 until; } mvpose_veiled[2+MVD_MORE];
static void mvpose_veil(void)
{
    extern void GSparticleSetGeneratorVisibility(void *generator,u8 on);
    for(u32 k=0;k<sizeof mvpose_veiled/sizeof *mvpose_veiled;k++){
        const gptr seq=mvpose_veiled[k].seq;
        if(!seq)continue;
        if((s32)(mvpose_veiled[k].until-g8d_now())<=0 || !dxh_model_of_seq(seq)){mvpose_veiled[k].seq=0;continue;}
        for(int i=0;i<2;i++){
            const gptr sign=rd32(seq+0xB4+4*i);                               /* (ModelSequence: m_iceGen, m_sleepGen) */
            if(sign)GSparticleSetGeneratorVisibility(G(sign),0);
        }
    }
}
static void mvpose_signs(void)
{
    for(int k=0;k<=mvd.n;k++){
        if(k)mvd_turn(k);
        for(int w=k?1:0;w<2;w++){
            const MvActor *a=&mvp.a[w];
            const f32 *d=a->delta;
            const int i=k?k+1:w;
            if((w && mvp.self) || !mvpose_matches(a) || d[0]*d[0]+d[1]*d[1]+d[2]*d[2]<=.0225f*a->height*a->height)continue;
            if(!mvpose_veiled[i].seq && (rd32(a->seq+0xB4) || rd32(a->seq+0xB8)) && mvfx_log())
                colo_log("moves pose: move-%u at %d: the ice or the sign of sleep of actor %d is out of sight\n",mv.nat,mvp.last,i);
            mvpose_veiled[i].seq=a->seq;mvpose_veiled[i].until=g8d_now()+4;
        }
    }
    mvd_turn(0);
    mvpose_veil();
}
static void mvpose_end(void)
{
    if(mvp.alive){mvpose_pace_end();for(int w=0;w<2;w++)if(mvp.a[w].held)mvpose_speed(w,1.f);mvd_speed_back();}
    mvflinch_end();
    mvtone_release();
    if(mvp.alive){
        f32 eye[3];
        mvpose_four=0;
        if(mvd.on && mvd_faces())mvpose_leaves(mvtime_lens(mvp.last<(int)mv.frames?mvp.last:(int)mv.frames-1,eye));
    }
    for(int w=0;w<2+MVD_MORE && mvp.alive;w++){
        MvActor *b=mvpose_after+w;
        if(w>1 && (!mvpose_four || w-2>=mvd.n)){b->root=0;continue;}
        *b=w<2 ? mvp.a[w] : mvd.more[w-2].a;
        const f32 yaw=remainderf(b->yaw,360.f);
        if(!mvp.enabled || (w==1 && mvp.self) || (fabsf(yaw)<.5f && b->sunk<=0.f) || !mvpose_matches(b)){b->root=0;continue;}
        for(int k=0;k<3;k++){b->scale[k]=1.f;b->angle[k]=0.f;}
        b->turn.from[0]=yaw;mvpose_ended=g8d_now();
    }
    if(mvp.alive && mvfx_log())colo_log("moves pose: move-%u restored, user %u target %u extras %d\n",mv.nat,mv.user_done,mv.tgt_done,mvp.nextra);
    memset(&mvp,0,sizeof mvp);
}
/* How far a standing body goes ahead of its own feet, and how wide it is: by its joints, the very last ones left out
 * (a whisker, the tip of a blade). */
static f32 mvpose_far_joint(f32 *v,int m)
{
    for(int i=1;i<m;i++){const f32 t=v[i];int j=i;while(j>0 && v[j-1]>t){v[j]=v[j-1];j--;}v[j]=t;}
    return v[m-1-(m>=50?m/25:m>8?1:0)];
}
static void mvpose_body(MvActor *a)
{
    /* Some joints of a giant's look stand for nothing on it (the leads of vines and crowns: twice as high as Gigantamax Venusaur
     * itself), so none of its measures goes beyond its mesh (host/gen8_dmxcam.inc; .85: from a mesh's height to its joints'). */
    DcBody giant;
    const int big=a->model && dc_on() && colo_dynamax_giant_weight(a->model)>.5f;
    if(big){
        dc_body(a->model,DC_NOW,0.f,&giant);
        const f32 h=.85f*(giant.hi[1]-giant.lo[1]);
        if(h>1.f && h<a->height){
            G8D_LOG("moves place: a giant is %.1f high by its joints, %.1f by its body\n",(double)a->height,(double)h);
            a->height=h;
        }
    }
    gptr nodes[MAX_POSE_JOINTS];
    static f32 ahead[MAX_POSE_JOINTS],aside[MAX_POSE_JOINTS];
    const int n=a->root?max_pose_tree(a->root,nodes,0,0):0;
    int m=0;
    const f32 ahead0=mvd.on?a->feet[0]>0.f?-1.f:1.f:a->front[0], ahead2=mvd.on?0.f:a->front[2];     /* (two against two: it stands straight, its target may be aside) */
    for(int i=0;i<n;i++){
        const f32 x=rdf32(nodes[i]+0x50)-a->feet[0], z=rdf32(nodes[i]+0x70)-a->feet[2];
        const f32 d=x*ahead0+z*ahead2, e=fabsf(x*ahead2-z*ahead0);
        if(!isfinite(d+e) || fabsf(d)>3.f*a->height+20.f || e>3.f*a->height+20.f)continue;
        ahead[m]=d;aside[m++]=e;
    }
    const f32 r=m>3 ? mvpose_far_joint(ahead,m) : .4f*a->height, w=m>3 ? mvpose_far_joint(aside,m) : .4f*a->height;
    a->reach=mvpose_clamp(r+.05f*a->height,.2f*a->height,1.3f*a->height);
    a->wide=mvpose_clamp(2.f*w,.3f*a->height,3.f*a->height);
    if(big && giant.hi[2]>1.f)a->reach=fminf(a->reach,giant.hi[2]);
    if(big && giant.hi[0]-giant.lo[0]>1.f)a->wide=fminf(a->wide,giant.hi[0]-giant.lo[0]);
}
/* What a ring needs to go round a body (dmxmodel.inc, dm_round): the middle of its mesh, seen from above, at the height of its trunk, and a
 * tenth more than what it reaches from there to the sides, ahead and behind. No more than three quarters of its height: wings
 * and necks reach out of it, as in the games. Measured the first time it is asked for, before the move squeezes it. */
static f32 mvpose_round(MvActor *a,u32 what)
{
    if(!a->rounded){
        DcBody b;
        f32 lo[2]={1e9f,1e9f},hi[2]={-1e9f,-1e9f};
        a->rounded=1;
        if(a->model && a->height>0.f && dc_body(a->model,DC_NOW,0.f,&b)){
            for(int i=0;i<DC_POINTS;i++)if(fabsf(b.own[i][1]-.5f*a->height)<.35f*a->height)
                for(int k=0;k<2;k++){lo[k]=fminf(lo[k],b.own[i][2*k]);hi[k]=fmaxf(hi[k],b.own[i][2*k]);}
            const f32 r=.5f*fmaxf(hi[0]-lo[0],hi[1]-lo[1]), x=.5f*(lo[0]+hi[0]), z=.5f*(lo[1]+hi[1]), c=cosf(b.face), s=sinf(b.face);
            if(hi[0]>lo[0] && hi[1]>lo[1] && isfinite(r)){
                a->round[0]=fminf(1.1f*r,.75f*a->height);a->round[1]=c*x+s*z;a->round[2]=c*z-s*x;
                if(mvfx_log())colo_log("moves pose: a ring round it needs %.2f (its mesh there: %.2f..%.2f across, %.2f..%.2f ahead; %.2f high)\n",
                    (double)a->round[0],(double)lo[0],(double)hi[0],(double)lo[1],(double)hi[1],(double)a->height);
            }
        }
    }
    if(!what)return a->round[0];
    return a->feet[what==1?0:2]+a->delta[what==1?0:2]+a->round[what];
}
/* What the effects about a body are measured by, in our units a centimetre. The games make them in real centimetres for a
 * body of middling size (their few variants for a large one: 1.5 times), whatever the Pokemon; only with bodies from 0.3 m to
 * over 10 m, as ours are, that is too much for the small and nothing for the big, so they follow the body part of the way.
 * A wide body needs as much as a high one. (A giant target: by its height against that of Sword's giants.) */
static f32 mvpose_size(const MvActor *a)
{
    const f32 e=fmaxf(a->height,.7f*a->wide);
    if(mvp.giant && a==&mvp.a[1]){
#ifdef G8D_LEAST            /* (host/gen8_dynamax.inc knows how large Sword has each of its giants) */
        const f32 cm=colo_dynamax_cm(a->model);
        if(cm>0.f)return cm;
#endif
        return mvpose_clamp(e/MV_GIANT_CM,.3f*mvp.body,2.f*mvp.body);
    }
    if(mv.source==7)return mvpose_clamp(e/120.f,mvp.unit,3.f*mvp.unit);          /* (made here, by this measure) */
    const f32 href=dmh_off("COLO_MOVES_FX_HREF")?0.f:dxh_env("COLO_MOVES_FX_HREF",130.f);     /* (a middling body's joints) */
    return href>.5f ? mvp.body*mvpose_clamp(powf(e/(mvp.body*href),.6f),.7f,2.5f) : mvp.body;
}
/* The way a model faces by itself. The battle grid lets all stand straight across, whomever they fight. */
static f32 mvpose_heading(const MvActor *a)
{
    extern void Sequence_GetRotation(gptr seq,gptr rot);
    f32 y=NAN;
    if(a->model && a->seq && dxh.scratch){Sequence_GetRotation(a->seq,dxh.scratch);y=rdf32(dxh.scratch+4);}
    return isfinite(y) ? y : atan2f(a->front[0],a->front[2]);
}
/* c16 puts both out of sight, or back in it, with one command. The packed steps know c14 alone: what they lack comes to them
 * here (Trick's and Switcheroo's cloud has nobody beside it), once for each move. */
static void mvpose_unseen(void)
{
    u32 more=0;
    for(u32 i=mvp.first;i<mvp.stop;i++)more+=mvcues[i].cmd==14;
    u8 *all=more ? realloc(mvt.hide,8u*(mvt.hides+more)) : 0;
    if(!all)return;
    mvt.hide=all;
    for(u32 i=mvp.first;i<mvp.stop;i++){
        const MvCue *q=mvcues+i;
        if(q->cmd!=14 || (mv.nat/10000==1 && !q->who && q->xyz[0]>.5f))continue;       /* (a first turn: host/moves_classic.inc has the user stay away) */
        const u8 step[8]={mv.nat>>8,mv.nat&255u,q->start>>8,q->start&255u,q->who,q->xyz[0]>.5f,0,0};
        int there=0;
        for(u32 k=0;k<mvt.hides && !there;k++)there=!memcmp(all+8*k,step,6);
        if(!there)memcpy(all+8*mvt.hides++,step,8);
    }
}
/* Roar and Whirlwind blow their target out of the picture, and nothing in their scripts brings it back (c14 at 126 and 138): in Sword the next one comes
 * out and "was dragged out!". XD's script for the two goes on with a recall of its own: the body stood there once more, whole and calm, in the light of its
 * ball, and went back into it from there. Whom that script sends off (its bytes, and those of the one that ends a wild battle) stays out of sight once the
 * picture has taken it away, and its recall is left out but for what frees it (host/gen8_dynamax.inc), with the window of its HP. Where the picture alone is
 * played, nobody is sent off, and the move's end brings it back as ever. Dragon Tail and Circle Throw come to the same script after their hit: theirs stands
 * there, and is recalled; but the script begins with the move's picture, and they had it already: the first being over, all of it was seen once more, without
 * a blow (host/moves_fx.inc). COLO_MOVES_FX_SENT=0: as before */
#define S_SENT_OFF 0x80416F45u                                   /* WAZA_Hukitobashi, 29 bytes, and WAZA_HukitobashiFightEnd, 9 */
static gptr mvsent;
static int mvsent_script(void)
{
    const u32 pc=pc_get();
    return pc>=S_SENT_OFF && pc<S_SENT_OFF+38u && !dmh_off("COLO_MOVES_FX_SENT");
}
static int mvsent_stays(gptr seq)
{
    if(!seq || !mvsent_script())return 0;
    if(mvsent!=seq && mvfx_log())colo_log("moves pose: move-%u: %08x is sent off, and stays out of sight\n",mv.nat,seq);
    mvsent=seq;
    return 1;
}
/* 1: nobody is there to go back into its ball, and this step of its recall is left out. Between the first two XD opens the window of its HP */
static int mvsent_gone(gptr out,int mode)
{
    extern u8 dbgMenuFightGetFightPokeStMenuOpenFlag(void);
    extern void dbgMenuFightSetFightPokeStMenuOpenFlag(u8 opens);
    static u8 opens;
    if(!mode && !mvsent_script())mvsent=0;
    if(!mvsent || !out || fightOutPokemon_GetSequencePtr(out)!=mvsent)return 0;
    if(!mode){opens=dbgMenuFightGetFightPokeStMenuOpenFlag();dbgMenuFightSetFightPokeStMenuOpenFlag(0);}
    if(mode==1)dbgMenuFightSetFightPokeStMenuOpenFlag(opens);
    if(mode>3)mvsent=0;
    return mode<4;
}
/* c15: the others on the field are out of sight from a tick to a tick, in the shots they would stand in. A script that says
 * nothing of them leaves them there. (Moves without a script of Sword or Scarlet show the two alone; one that strikes
 * several never hides anybody.) */
static int mvpose_alone(int f)
{
    int told=0,alone=0;
    for(u32 i=mvp.first;i<mvp.stop && !mvp.spread;i++){
        const MvCue *q=mvcues+i;
        if(q->cmd!=15 || (q->axes&(mvp.giant?MVA_NOT_GIANT:MVA_GIANT)))continue;
        told=1;
        if(q->start<=f)alone=q->xyz[0]<.5f;
    }
    return told ? alone : !mvp.spread && !mvp.status && mv.source!=1 && mv.source!=4;
}
/* ... and the effects themselves at a giant target (the cameras keep the measure above). Sword's ordinary moves know no giant, but
 * for ten that have sets of their own for one (condition 62, about 12 times as large) and its afflictions (the _g scripts, 10 to
 * 18 times). In a giant's centimetres the others were a breath at its ankle: Gust could not be seen at all. So they follow
 * the body here as they do at every other target, without the upper end, and fill our picture of the giant (1.6 times its
 * height) no more than Sword's of an ordinary target, five metres high. */
static f32 mvpose_fx(const MvActor *a);
/* Surf and Muddy Water: the user jumps onto the wave and is gone behind its crest. Its way and its hop are measured with the wave then, as the
 * script measures them (the wave is by the size of the body, a body's own ways by the field's: a small one flew half as high again
 * over the crest, a large one sank into it). COLO_MOVES_FX_RIDES=0: the old way. */
static int mvpose_rides(int w)
{
    return !w && (mv.nat==57 || mv.nat==330) && mv.source!=7 && !mvp.self && !dmh_off("COLO_MOVES_FX_RIDES");
}
/* An effect at the end of a turn (host/moves_classic.inc: Leech Seed's drain, a trap, Nightmare, a curse, Ingrain) shows both bodies, and there the .7
 * above, by which a very small one's effects can be seen at all, was too much: the drain's seedlings stood fourteen units before an Alcremie of two and
 * a half and higher than it. They go by the body's own measure, as at one alone in the picture (mvset_small). Curse as it is used is played like it.
 * (50311 and 50904 are Weather Ball's and another move's own kinds.) COLO_MOVES_FX_TINY=0: as it was, here and below. */
static int mvpose_turn_end(void)
{
    return mv.source==1 && ((mv.nat/10000u==5u && mv.nat!=50311u && mv.nat!=50904u) || mv.nat==10174u) && !dmh_off("COLO_MOVES_FX_TINY");
}
/* How far over a point of a body its script lifts something, our units a centimetre: 20 cm over the chest of a body of middling size (130 cm) is
 * a sixth of its height, but by the measure held at .7 a third of a Pikachu's, and Mud-Slap burst over its head. On a body lower than that
 * measure goes by (7.2 of our units; all of it from 5.5 down) the lift is the same share of the body as in the script. */
static f32 mvpose_lift(const MvActor *a,f32 unit)
{
    const f32 own=a->height/130.f, less=mvpose_clamp((7.2f-a->height)/1.7f,0.f,1.f);
    return own>0.f && own<unit && !dmh_off("COLO_MOVES_FX_TINY") ? unit+(own-unit)*less : unit;
}
static f32 mvpose_fx(const MvActor *a)
{
    const f32 e=fmaxf(a->height,.7f*a->wide);
    if((!mvp.giant || a!=&mvp.a[1]) && mvpose_turn_end())return fminf(mvpose_size(a),1.15f*mvp.body*powf(e/(mvp.body*130.f),.6f));
    if(!mvp.giant || a!=&mvp.a[1] || dmh_off("COLO_DYNAMAX_FX_SIZES"))return mvpose_size(a);
    if(mv.source==7)return mvpose_clamp(e/120.f,mvp.unit,3.f*mvp.unit);
    /* (what G-Max Cannonade and Vine Lash leave: the scripts look at the hurt one from near, their picture is 1.87 and 3 metres high, not five. By the
     * other measure the vortex rose under the giant's belly, instead of round it) */
    if(mv.nat==50765u || mv.nat==50773u)return e/(mv.nat==50765u ? 116.f : 185.f);
    return fminf(mvp.body*powf(e/(mvp.body*130.f),.6f),fmaxf(mvp.body,e/310.f));
}
static int mvpt_posed(gptr model);      /* (host/move_points.inc) */
static void mvpt_rests(void);
static f32 mvpt_old(int w,const MvActor *a,u32 point);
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
        mvp.idle=v->launch==-2;             /* (Rollout's ball of light forms round a body that stands upright) */
        if(v->status)mvp.status=1;
        if(v->self)mvp.self=1;
        if(v->spread){mvp.spread=1;mv.flags|=1u;}
        break;
    }
    mvd_bodies();
    mvp.opening=mvp.launch;
    mvp.giant=!mvp.self && mv.tgt && g8d_active(mv.tgt);
    for(int w=0;w<2;w++){
        MvActor *a=&mvp.a[w];
        a->actor=w && !mvp.self ? mv.tgt : mv.user;
        a->seq=a->actor?fightOutPokemon_GetSequencePtr(a->actor):0;
        a->model=dxh_model_of_seq(a->seq);
        a->root=a->model?rd32(a->model+((rd32(a->model)&0x80u)?0x14:0xc)):0;
        if(a->model)mvpt_posed(a->model);       /* (the battle's camera may have left it out of the picture) */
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
        dir[0]=-feet[0];dir[2]=mvd.on?0.f:-feet[2];d=mvpose_len(dir);        /* (two against two: straight over the field, beside its partner) */
        if(d<1.f){dir[0]=d=1.f;dir[2]=0.f;}
        mvp.gap=d>1.f ? 2.f*d : 100.f;
    } else if(side_of_out(mv.user)==side_of_out(mv.tgt)) {
        /* Friendly moves need a field unit even with a very close partner. */
        f32 own=mvpose_len(feet);
        if(2.f*own>mvp.gap)mvp.gap=2.f*own;
        mvp.friends=1;
    }
    if(mvd.wide)mvd_lane(dir,&d);        /* (a move on several: laid straight over the field) */
    for(int k=0;k<3;k++) {
        x->ez[k]=u->front[k]=dir[k]/d;
        t->front[k]=mvp.self?u->front[k]:-u->front[k];
    }
    const f32 field=dxh_env("COLO_MOVES_FX_FIELD",1400.f);
    mvp.unit=mvp.gap/(field>1.f ? field : 1400.f);
    mvp.body=mv.source==7 ? mvp.unit : .1f;
    mvpose_body(u);mvpose_body(t);
    u->heading=mvpose_heading(u);t->heading=mvpose_heading(t);
    mvpose_unseen();
    mv.ug=mvpose_fx(t);
    mvp.home=mv.source==7 ? 1400.f : mv.source==4 ? 700.f : mvp.giant ? MV_GIANT_LANE : 440.f;
    /* The script's field. Partners meet between themselves, side by side, with their own side behind them (Hold Hands). */
    for(int k=0;k<3;k+=2){
        mvp.mid[k]=MVP_BESIDE ? .5f*(u->feet[k]+t->feet[k]) : u->feet[k]+.5f*mvp.gap*u->front[k];
        mvp.fz[k]=-u->front[k];
    }
    if(mvd.wide || (mvd.on && mvp.self))mvp.mid[2]=0.f;      /* (the field's own middle, between the lanes) */
    if(MVP_BESIDE){
        f32 z[3]={-u->front[2],0.f,u->front[0]};
        const f32 s=z[0]*feet[0]+z[2]*feet[2]<0.f?-1.f:1.f;
        for(int k=0;k<3;k++){mvp.fz[k]=s*z[k];mvp.fx[k]=u->front[k];}
    }else{mvp.fx[0]=mvp.fz[2];mvp.fx[2]=-mvp.fz[0];}
    for(int w=0;w<2;w++){
        MvActor *a=&mvp.a[w];
        a->unit=w && mvp.giant ? mvpose_size(a) : mvpose_rides(w) ? mvpose_fx(a) : mvp.body;
        if(!MVP_BESIDE){a->home[2]=mvp.home==MV_GIANT_LANE ? 220.f : .5f*mvp.home;if(w && !mvp.self)a->home[2]-=mvp.home;}
        else for(int k=0;k<3;k+=2){
            a->home[0]+=(a->feet[k]-mvp.mid[k])*mvp.fx[k]/mvp.body;
            a->home[2]+=(a->feet[k]-mvp.mid[k])*mvp.fz[k]/mvp.body;
        }
        memcpy(a->way.from,a->home,sizeof a->home);memcpy(a->way.to,a->home,sizeof a->home);
        a->cm=a->height/a->unit;
        for(int f=0;f<MVP_PAST;f++){memset(mvpose_past[w][f].ours,0,12);memcpy(mvpose_past[w][f].script,a->home,12);}
    }
    mvp.touch=mvpose_clamp(.92f*(u->reach+t->reach),45.f*mvp.body,.8f*mvp.gap);
    if(mvfx_log())colo_log("moves pose: move-%u source %u launch %u hit %u self %d status %d cues %u gap %.2f heights %.2f %.2f reaches %.2f %.2f widths %.2f %.2f touch %.2f unit %.4f sizes %.4f %.4f\n",
        mv.nat,mv.source,mvp.launch,mv.hit,mvp.self,mvp.status,mvp.stop-mvp.first,(double)mvp.gap,(double)u->height,(double)t->height,
        (double)u->reach,(double)t->reach,(double)u->wide,(double)t->wide,(double)mvp.touch,(double)mvp.unit,(double)mvpose_fx(u),(double)mvpose_fx(t));
    mvd_begin();
    mvpt_rests();
}
/* What a way of `whole` by the script's own measure is longer or shorter here (more), at the share u of it: late, but if it is
 * shorter never so late that one would have to go back. */
static f32 mvpose_rest(f32 more,f32 whole,f32 u,f32 late)
{
    if(more<0.f)late=mvpose_clamp(-whole/more,1.f,2.f);
    return more*powf(mvpose_clamp(u,0.f,1.f),late);
}
/* How far apart ours are where the script's two are d. `own`: our units a centimetre about home. */
static f32 mvpose_apart(f32 d,f32 own)
{
    const f32 most=.5f*mvp.gap, way=mvp.home-MV_TOUCH;
    if(d>=mvp.home)return mvp.gap+most*tanhf(own*(d-mvp.home)/most);      /* (the arena ends somewhere) */
    if(d<=MV_TOUCH)return mvp.touch*d/MV_TOUCH;
    return mvp.gap-own*(mvp.home-d)-mvpose_rest(mvp.gap-mvp.touch-own*way,own*way,(mvp.home-d)/way,2.f);
}
/* The same as a way from the other's middle: s in the script's field, v along ours. ahead: +1 where the other faces +z.
 * What lies behind it is no approach: past the touching bodies it is as far as the script says. */
static void mvpose_from(const f32 s[3],f32 ahead,f32 own,f32 v[3])
{
    const f32 d=mvpose_len(s), near=mvp.touch/MV_TOUCH, most=.5f*mvp.gap, over=own*fmaxf(0.f,d-MV_TOUCH);
    const f32 far=s[2]*ahead>=0.f ? mvpose_apart(d,own) : near*fminf(d,MV_TOUCH)+most*tanhf(over/most);
    const f32 along=d>.5f ? far*s[2]/d : 0.f;
    const f32 side=s[0]*(near+(own-near)*mvpose_clamp((d-MV_TOUCH)/(mvp.home-MV_TOUCH),0.f,1.f));
    v[0]=along*mvp.fz[0]+side*mvp.fx[0];v[1]=0.f;v[2]=along*mvp.fz[2]+side*mvp.fx[2];
}
/* What is left of a body's height at a tick: the script flattens the one that is fallen upon (Supercell Slam: to a twentieth). */
static f32 mvpose_flat(int who,int at)
{
    f32 v=1.f;
    for(u32 i=mvp.first;i<mvp.stop;i++){
        const MvCue *q=mvcues+i;
        if(q->start>at)break;
        if(q->who!=who || (q->cmd!=7 && !(q->cmd==5 && !q->relative)))continue;
        const f32 to=q->cmd==5?1.f:q->relative?v*q->xyz[1]:q->xyz[1], t=q->end>q->start?fminf(1.f,(at-q->start)/(f32)(q->end-q->start)):1.f;
        v+=(to-v)*mvpose_ease(q->ease,t);
    }
    return mvpose_clamp(v,.015f,1.f);
}
/* A place of the script for one of the two, as far from its own feet as our field and bodies have it. */
static void mvpose_ground(int w,int start,int end,const f32 p[3],f32 out[3])
{
    MvActor *a=&mvp.a[w],*b=&mvp.a[1-w];
    f32 at[3]={0.f,0.f,0.f}, y=p[1];
    if(mvd.wide)mvd_ground(w,end,p,at);
    else if(mvp.self || mvp.friends){
        const f32 *from=mvp.self?a->feet:mvp.mid, x=p[0]-(mvp.self?a->home[0]:0.f), z=p[2]-(mvp.self?a->home[2]:0.f);
        const f32 far=a->unit*sqrtf(x*x+z*z), most=.6f*mvp.gap;
        /* (partners stand off the middle between them: as far out as its place is nothing is shortened, or the first step of a body drew it to the other) */
        const f32 own=mvp.self ? 0.f : fminf(.8f*most,a->unit*sqrtf(a->home[0]*a->home[0]+a->home[2]*a->home[2]));
        const f32 k=far>own+.01f ? a->unit*(own+(most-own)*tanhf((far-own)/(most-own)))/far : a->unit;
        for(int i=0;i<3;i+=2)at[i]=from[i]+k*(x*mvp.fx[i]+z*mvp.fz[i]);
    }else{
        f32 o[3],there[3],v[3];
        mvpose_track(&b->way,end,o);mvpose_track(b->track,end,there);
        const f32 s[3]={p[0]-o[0],0.f,p[2]-o[2]}, d=mvpose_len(s);
        mvpose_from(s,w?-1.f:1.f,a->unit,v);
        for(int k=0;k<3;k+=2)at[k]=b->feet[k]+there[k]+v[k];
        /* Come down onto the other's body, it rests on it, not in it (Body Press, Supercell Slam). */
        const f32 high=b->height*mvpose_flat(1-w,end)/a->unit;
        f32 was[3];mvpose_track(&a->way,start,was);
        if(d<.8f*MV_TOUCH && was[1]>=y+80.f && y<.6f*high && y>-40.f && !mv.hidden[1-w])
            y=fmaxf(y,.62f*high*sqrtf(1.f-(d/(.8f*MV_TOUCH))*(d/(.8f*MV_TOUCH))));
    }
    /* Below the floor means gone (Phantom Force): a tall body goes as much deeper. A few centimetres are the script's own
     * play with a shot that does not show the feet. */
    if(y<0.f)y=y>-40.f ? 0.f : (y+40.f)*1.15f*fmaxf(1.f,a->cm/250.f);
    /* A user's little hop, of the one that lies on its side as it waits (Slaking; Tail Whip keeps it 35 up for a while): all of its length hung in
     * the air. It heaves itself up a hand's breadth; the small bounces of others (Belly Drum, 20) are hardly lower. */
    if(!w && y>12.f && y<=60.f && g6_national_species(a->actor)==289)y=12.f+.1f*(y-12.f);
    for(int k=0;k<3;k+=2)out[k]=at[k]-a->feet[k];
    out[1]=fminf(a->unit*y,1.3f*mvp.gap);
}
/* How high a point of a body is over its own feet now, by the measure of the one that goes there: the model's joint, or its
 * usual share of the height. */
int colo_move_point_world(u32 run,u32 who,u32 point,f32 *out);
static f32 mvpose_up(int w,u32 node,f32 unit)
{
    const MvActor *b=&mvp.a[w];
    f32 p[3];
    const u32 point=node==40 ? 5 : node==41 ? 4 : node;             /* (Scarlet's front and overhead points) */
    if(!node || node==13 || node==16 || node==32 || node==34)return 0.f;
    if(!colo_move_point_world((u32)mv.r,(u32)w,point,p))return .5f*b->height/unit;
    return mvpose_clamp(p[1]-b->feet[1]-b->delta[1],0.f,1.5f*b->height)/unit;
}
/* No side effect beyond mvp: host/move_timing.inc plays a move through with it before it is shown. */
static void mvpose_event(const MvCue *q)
{
    if((q->who && mvp.self) || q->who>1 || (q->axes&(mvp.giant?MVA_NOT_GIANT:MVA_GIANT)))return;
    const int w=q->who, ref=mvp.self?0:q->ref;
    MvActor *a=&mvp.a[w];
    f32 v[3]={0.f,0.f,0.f};
    if(q->cmd==5){
        /* home again, and for Sword its own size and turn with it; what is still on its way keeps going */
        const int at_once=q->end<=q->start;
        if(!at_once || a->way.end<=q->start){mvpose_key(&a->way,q,a->home);mvpose_key(a->track,q,v);}
        if(q->relative)return;
        if(!at_once || a->track[2].end<=q->start){
            f32 r[3];mvpose_track(a->track+2,q->start,r);
            for(int j=0;j<3;j++){r[j]=fmodf(r[j],360.f);if(r[j]>180.f)r[j]-=360.f;if(r[j]<-180.f)r[j]+=360.f;}
            memcpy(a->track[2].from,r,sizeof r);memcpy(a->track[2].to,r,sizeof r);
            mvpose_key(a->track+2,q,v);a->turning=0;
        }
        if(!at_once || a->turn.end<=q->start){
            f32 r[3];mvpose_track(&a->turn,q->start,r);
            r[0]=remainderf(r[0],360.f);
            memcpy(a->turn.from,r,sizeof r);memcpy(a->turn.to,r,sizeof r);
            mvpose_key(&a->turn,q,v);
        }
        if(!at_once || a->track[1].end<=q->start){v[0]=v[1]=v[2]=1.f;mvpose_key(a->track+1,q,v);}
    }else if(q->cmd==2 || q->cmd==3) {
        const MvActor *b=&mvp.a[ref];
        const f32 side=q->frame==MVF_FIELD ? 1.f : (q->frame==MVF_REF ? ref : w) ? 1.f : -1.f;
        f32 now[3],base[3];
        mvpose_track(&a->way,q->start,now);
        if(q->cmd==2){
            if(q->relative==1)memcpy(base,now,sizeof base);         /* a step from where it is */
            else if(q->relative==2)memcpy(base,a->home,sizeof base);
            else base[0]=base[1]=base[2]=0.f;                       /* a place on the field, from its middle */
        }else if(ref==w){
            memcpy(base,q->node==60 || q->node==16 ? a->home : now,sizeof base);      /* (the ground where it belongs; the others: from where it is) */
            if(q->node==5 || q->node==15)base[1]+=mvpose_up(w,q->node,a->unit);
        }else{
            mvpose_track(&b->way,q->start,base);
            base[1]+=mvpose_up(ref,q->node,a->unit);
            if(q->node==40)base[2]+=side*MV_TOUCH;                  /* Scarlet's own point at the front of the body */
        }
        f32 x=side*q->xyz[0],z=side*q->xyz[2];
        if(mvp.friends && w && q->xyz[2]<0.f){
            /* A partner is struck: away from the user is along the line between the two, not over to the foes (Whirlwind, Hydro Pump). Roar throws
             * it out behind its own side: the script has a row of its own for one on the user's (+2000). */
            if(q->frame==MVF_FIELD)z=q->cmd==2 && z<=-1000.f ? -z : z;
            else if(q->cmd==2 || ref==w){z=x;x=-q->xyz[2];}
        }
        base[0]+=x;base[1]+=q->xyz[1];base[2]+=z;
        for(int j=0;j<3;j++)v[j]=q->axes>>j&1 ? now[j]+q->w*(base[j]-now[j]) : now[j];
        f32 ours[3];
        mvpose_ground(w,q->start,q->end,v,ours);
        mvpose_key(&a->way,q,v);mvpose_key(a->track,q,ours);
    }else if(q->cmd==7) {
        f32 now[3];mvpose_track(a->track+1,q->start,now);
        for(int j=0;j<3;j++)v[j]=mvpose_clamp(q->relative ? now[j]*q->xyz[j] : q->xyz[j],.015f,3.f);
        a->pivot=q->node==15 ? .5f : 0.f;
        mvpose_key(a->track+1,q,v);
    }else if(q->cmd==9){
        /* The script's turns add up, and each of them is still on its way for a tick or more as the next one begins (2 to 25, then 24 to 33). What was left of it got
         * lost: after its turn right round the user of Electrify looked 31 degrees past its target, in one of two against two and of one against one */
        MvTween *t=a->track+2;
        const int under=q->relative && a->turning && t->begin<q->start && t->end>q->start && !dmh_off("COLO_MOVES_FX_FACES");
        a->about=q->node==15;
        if(under && q->end<=q->start){for(int j=0;j<3;j++){t->from[j]+=q->xyz[j];t->to[j]+=q->xyz[j];}return;}
        if(under)memcpy(v,t->to,sizeof v);
        else if(q->relative)mvpose_track(t,q->start,v);
        for(int j=0;j<3;j++)v[j]+=q->xyz[j];
        a->turning=1;
        mvpose_key(t,q,v);
    }else if(q->cmd==10){
        if(mvd.on && mvd.script)return;                 /* (two against two: mvd_look, by the script's commands for four) */
        /* it turns to the other (node 1: to the middle of the other side, 2: of the field) and on by so many degrees. Two against
         * two the one it strikes is not straight across from it. */
        f32 now[3],here[3],there[3]={0.f,0.f,0.f},to[2]={0.f,0.f};
        if(!q->node && ref==w)return;
        mvpose_track(a->track,q->start,here);
        if(!q->node){
            mvpose_track(mvp.a[ref].track,q->start,there);
            for(int k=0;k<2;k++)to[k]=mvp.a[ref].feet[2*k]+there[2*k];
        }else if(q->node==1)to[0]=-a->feet[0];
        for(int k=0;k<2;k++)to[k]-=a->feet[2*k]+here[2*k];
        if(to[0]*to[0]+to[1]*to[1]<.04f*mvp.touch*mvp.touch)for(int k=0;k<2;k++)to[k]=a->front[2*k];     /* (upon each other) */
        mvpose_track(&a->turn,q->start,now);
        v[0]=now[0]+remainderf((atan2f(to[0],to[1])-a->heading)*57.29578f-(a->looks ? a->look.to[0] : 0.f)-now[0],360.f)+q->xyz[1];        /* (the short way round) */
        if(fabsf(v[0])<.5f)v[0]=0.f;
        mvpose_key(&a->turn,q,v);
    }else if(q->cmd==17)a->unshaded=q->xyz[0]<.5f;
}
/* c32: a swing, so far (from, to) and so many turns of it (from, to), along one axis: 0 the field's side, 1 up, 2 along the
 * field, 3 the body's own side, 4 ahead of it (Techno Blast's recoil). Half a turn upward is one hop, twenty of a few
 * centimetres to the side are a body shaking in pain. Two that meet on a tick are one swing: the later. */
static void mvpose_swing(int f,int first)
{
    f32 v[2][5]={{0}};
    for(u32 i=mvp.first;i<mvp.stop;i++){
        const MvCue *q=mvcues+i;
        if(q->start>f)break;
        if(q->cmd!=32 || f>q->end || q->who>1 || q->node>4 || (q->who && mvp.self) || (q->axes&(mvp.giant?MVA_NOT_GIANT:MVA_GIANT)))continue;
        const f32 t=q->end>q->start ? (f-q->start)/(f32)(q->end-q->start) : 1.f;
        v[q->who][q->node]=(q->xyz[0]+(q->xyz[1]-q->xyz[0])*t)*sinf(6.2831853f*(q->xyz[2]+(q->w-q->xyz[2])*t));
    }
    for(int w=first;w<2;w++){
        MvActor *a=&mvp.a[w];
        /* the script's centimetres are for a body of its middling size: a large one swings wider, a small one less */
        const f32 cm=a->unit*(mvpose_rides(w) ? 1.f : mvpose_clamp(sqrtf(a->cm/120.f),.6f,2.f));
        a->delta[1]+=cm*v[w][1];
        for(int k=0;k<3;k+=2)
            a->delta[k]+=cm*(v[w][0]*mvp.fx[k]+v[w][2]*mvp.fz[k]+v[w][3]*(k ? -a->front[0] : a->front[2])+v[w][4]*a->front[k]);
    }
}
/* Surf, Muddy Water: how high in its leap onto the wave the user is at a tick, 0 before and after it, 1 at the top; left: 0 before it, 1 from its
 * fifth tick on (host/move_camera_play.inc) */
static f32 mvpose_leap(int f,f32 *left)
{
    *left=0.f;
    if(!mvpose_rides(0))return 0.f;
    for(u32 i=mvp.first;i<mvp.stop;i++){
        const MvCue *q=mvcues+i;
        if(q->cmd!=32 || q->who || q->node!=1 || q->xyz[0]<100.f || f<=q->start)continue;
        *left=mvpose_clamp((f-q->start)/5.f,0.f,1.f);
        return f<q->end ? sinf(3.14159265f*(f-q->start)/(f32)(q->end-q->start)) : 0.f;
    }
    return 0.f;
}
static f32 mvtime_blow(gptr slots,int section);
static int mvtime_felt(int contact),mvtime_unseen(int t);      /* (host/move_timing.inc) */
static void mvtone_step(int f,int first);
/* one step of the user and its target; first 1: of a further target alone, which has the target's place (host/move_doubles.inc) */
static void mvpose_actors(int prev,int f,int first)
{
    if(first && mvd_spared())return;
    int impact=0;
    const int contact=mv.tfr<mv.frames?mv.tfr:mv.hit, felt=mvtime_felt(contact);      /* (the user's blow, and the target's flinch where that waits for the picture) */
    if(mvp.enabled){
        for(u32 i=mvp.first;i<mvp.stop;i++) {
            const MvCue *q=mvcues+i;
            if(q->start>f)break;
            if(q->start<=prev || (first && !q->who))continue;
            if(q->cmd==18)impact|=q->who && (q->start>=contact || mvp.status) && !mvtime_unseen(q->start);
            else if(q->cmd==24){
                /* the pose to hold is the one a good way into the motion: a reaction has to be seen to begin */
                MvActor *a=&mvp.a[q->who];
                if(q->who ? mvp.self : !mvp.mine && q->start<=contact)continue;     /* (a planned swing keeps its own pace) */
                if(q->xyz[0]>.2f){a->still=0;mvpose_speed(q->who,q->xyz[0]);}
                else if(q->who || !mvp.touches || q->start>contact){if(!a->still && !a->held)a->still=q->who && mvtime_unseen(q->start) ? felt : q->start;}
            }
            else if(q->cmd==23 && (q->who || q->start>mvp.opening)){
                if(!q->who || !mvp.self) {
                    const int section=mv.source==4 ? q->xyz[0]!=1 : mvp.status ? 2 : q->xyz[0]>=38;
                    if(mvpose_matches(mvp.a+q->who) && mvpose_play(mvp.a[q->who].actor,section,"authored")){
                        mvp.a[q->who].since=f;
                        if(!q->who && mvp.touches){
                            /* the blow this one is for: the next time the target is struck */
                            int next=q->start<contact?contact:0;
                            for(u32 j=i+1;j<mvp.stop && !next;j++)
                                if(mvcues[j].cmd==18 && mvcues[j].who && mvcues[j].start>q->start+4)next=mvcues[j].start;
                            if(next)mvpose_pace(mvp.a[0].seq,mvpose_clamp(mvp.strike/(f32)(next-q->start),.75f,2.4f),next);
                        }
                    }
                }
            }else if(q->cmd!=23 && q->cmd<28)mvpose_event(q);
        }
        if(!first && !mv.user_done && f>=(int)mvp.launch && mvpose_matches(&mvp.a[0])) {
            mv.user_done=1;mvp.mine=1;
            const int section=mvp.status?2:mv.ukind==1?0:mv.ukind==2?1:2;
            /* (Leer: it holds still and stares, the script names no motion; a roar would throw the head back and the glint of its
             * eyes would flash in the open mouth) */
            if(mv.nat!=43 && !mvp.idle && mvpose_play(mv.user,section,"user") && mvp.touches && mvp.pace>0.f)
                mvpose_pace(mvp.a[0].seq,mvp.pace,mvp.blow);
            mvp.a[0].since=f;
            /* A charge the script holds until it lets go: our motion throws at a tick of its own, so it is held just before
             * that throw, and the throw comes when the script lets go. */
            if(!mvp.touches && !mvp.idle){
                const gptr slots=rd32(mvp.a[0].seq+0x9c);
                const f32 blow=mvtime_blow(slots,mvfx_varied(slots,section,mv.nat));
                for(u32 i=mvp.first;i<mvp.stop && blow>0.f;i++){
                    const MvCue *q=mvcues+i;
                    if(q->cmd!=24 || q->who || q->xyz[0]>.2f || q->start<f || q->start>contact)continue;
                    mvp.a[0].still=f+(int)(.78f*blow);
                    break;
                }
            }
        }
        if(!first && mvp.paced && f>=mvp.blow)mvpose_pace_end();
        if(impact || (!mv.tgt_done && f>=felt) || (felt>contact && prev<felt && f>=felt))mvpose_contact(f,impact);
        for(int w=first;w<2;w++){
            MvActor *a=&mvp.a[w];
            if(!(f&3) && !(w && mvp.self))mvpose_watch(a);
            if(w)mvpose_land(a,f);
            if(a->still && f>=a->still && f>=a->since+(w?9:6) && !(w && mvpose_landing(a))){mvpose_speed(w,0.f);a->still=0;}
            mvpose_track(a->track,f,a->delta);mvpose_track(a->track+1,f,a->scale);mvpose_track(a->track+2,f,a->angle);
            f32 turn[3];mvpose_track(&a->turn,f,turn);a->yaw=turn[0];
            mvd_look(w,prev,f);
        }
        mvpose_swing(f,first);
        mvtone_step(f,first);
        for(int w=first;w<2;w++){
            /* A fall forward turns about the feet in the script, whose steps are made for a body 120 high: with ours the
             * middle of the body takes the same path. */
            MvActor *a=&mvp.a[w];
            const f32 pitch=a->angle[0]*.01745329252f, more=.5f*a->height-(a->about ? 0.f : 60.f*a->unit);
            if(pitch!=0.f){
                a->delta[1]+=more*(1.f-cosf(pitch));
                for(int k=0;k<3;k+=2)a->delta[k]-=(mvd.on?a->face:a->front)[k]*more*sinf(pitch);
            }
            if(a->pivot>0.f)a->delta[1]+=a->pivot*a->height*(1.f-a->scale[1]);
            if(w)mvpose_down(a,f,f-prev);
            f32 place[3];mvpose_track(&a->way,f,place);
            for(int t=prev<0?0:prev+1;t<=f && t<MVP_PAST;t++){
                memcpy(mvpose_past[mvd_row(w)][t].ours,a->delta,12);memcpy(mvpose_past[mvd_row(w)][t].script,place,12);
            }
        }
    }
}
static void mvpose_step(int f)
{
    const int prev=mvp.last;
    if(f<=prev)return;
    mvflinch_step();
    mvpose_actors(prev,f,0);
    mvd_actors(prev,f);
    if(mvp.hide && mvd.script)mvd_hide(f);                 /* (two against two: by the script's own commands for four) */
    else if(mvp.hide) {
        extern void Sequence_SetVisibility(gptr seq,u32 visible);
        for(u32 i=0;i<mvt.hides;i++){
            const u8 *h=mvt.hide+8*i;
            if(dxh_be16(h)!=mv.nat)continue;
            int at=(s16)dxh_be16(h+2);
            /* Who is shown again is drawn from the next picture on: told a tick before, it is there when the script says (the
             * camera has just cut to it), unless the script takes it away at that very tick. */
            if(h[5] && at>0){
                int gone=0;
                for(u32 j=0;j<mvt.hides && !gone;j++){const u8 *g=mvt.hide+8*j;gone=dxh_be16(g)==mv.nat && (s16)dxh_be16(g+2)==at && g[4]==h[4] && !g[5];}
                at-=!gone;
            }
            /* Shed Tail's prop vanishes at +75. Restore the caster
             * under the last bounce while the 140-tick cue finishes. */
            if(mv.source==4 && mv.nat==880 && !h[4] && h[5] && at==140)at=75;
            if(at<=prev || at>f || h[4]>1 || (h[4] && mvp.self))continue;
            int w=h[4];const MvActor *a=&mvp.a[w];
            if(!mvpose_matches(a))continue;
            if(!h[5] && !mv.hidden[w])dc_aside_back();
            if(!h[5] && !mv.hidden[w] && rd8(a->seq+6)){Sequence_SetVisibility(a->seq,0);mv.hidden[w]=a->seq;}
            if(h[5] && mv.hidden[w]==a->seq){Sequence_SetVisibility(a->seq,1);mv.hidden[w]=0;}
            if(mvfx_log())colo_log("moves pose: move-%u actor %d visibility %d at %d\n",mv.nat,w,h[5],f);
        }
    }
    mvpose_signs();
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
    f32 ax=mvd.on?a->face[0]:a->front[0],az=mvd.on?a->face[2]:a->front[2];      /* (two against two: turned to its target, or not) */
    f32 b[3][3]={{az,0,ax},{0,1,0},{-ax,0,az}};
    f32 local[3][3]={{cz*cy,cz*sy*sx-sz*cx,cz*sy*cx+sz*sx},
                     {sz*cy,sz*sy*sx+cz*cx,sz*sy*cx-cz*sx},
                     {-sy,cy*sx,cy*cx}};
    for(int i=0;i<3;i++)for(int j=0;j<3;j++) {
        f32 v=0;
        for(int k=0;k<3;k++)for(int l=0;l<3;l++)v+=b[i][k]*local[k][l]*a->scale[l]*b[j][l];
        r[i][j]=v;
    }
    if(a->yaw!=0.f){                /* (first of all turned to the one it faces) */
        const f32 c=cosf(a->yaw*rad), s=sinf(a->yaw*rad);
        for(int i=0;i<3;i++){const f32 side=r[i][0], ahead=r[i][2];r[i][0]=side*c-ahead*s;r[i][2]=side*s+ahead*c;}
    }
}
static int cmfx_needs_draw(gptr model);          /* (host/common_fx.inc) */
int colo_move_needs_draw(void *model)
{
    if(model && cmfx_needs_draw((gptr)(uintptr_t)model))return 1;
    if(!model || !mvp.alive || !mvp.enabled || mv.r<0 || !dxr[mv.r].on || dxr[mv.r].mode!=4)return 0;
    const int further=mvd_of_root(0,(gptr)(uintptr_t)model);
    if(further){mvd_turn(further);const int needs=colo_move_needs_draw(model);mvd_turn(0);return needs;}
    if(mvd_needs_draw((gptr)(uintptr_t)model))return 1;      /* (two against two: the others and the trainers) */
    for(int w=0;w<2;w++){
        MvActor *a=&mvp.a[w];
        if((gptr)(uintptr_t)model!=a->model || mv.hidden[w] || (w && mvp.self))continue;
        if(!a->root || !mvpose_matches(a))return 0;
        /* A cut can reveal the other actor immediately, while the frustum
         * test still sees the previous camera. Keep both subjects ready. */
        if(dxr[mv.r].cam)return 1;
        for(int k=0;k<3;k++)if(fabsf(a->delta[k])>.0001f || a->scale[k]!=1.f || a->angle[k]!=0.f || a->yaw!=0.f)return 1;
    }
    return 0;
}

/* The picture that a body's shadow is made from lies round the place where the battle knows the body, and is hardly larger than it
 * (modelShadowRender). One that the script had moved over the field lost a part of its shadow: struck back by 11 units it stood upon bare floor,
 * what was left of the shadow began before its feet, and it seemed to hang in the air. One further off (at its target) had none at all.
 * While a move moves it: the middle of the body as it is drawn now, and how far it reaches from there (colo_dynamax_shadow). One sent far off,
 * up into the sky or out behind the camera, keeps the old place: the two bodies may share one picture, and it would be stretched over both. */
static int mvpose_shade(gptr model,f32 out[4])
{
    if(!model || !mvp.alive || !mvp.enabled || mv.r<0 || !dxr[mv.r].on || dxr[mv.r].mode!=4)return 0;
    const int further=mvd_of_root(0,model);
    if(further){mvd_turn(further);const int is=mvpose_shade(model,out);mvd_turn(0);return is;}
    for(int w=0;w<2;w++){
        const MvActor *a=&mvp.a[w];
        if(a->model!=model || (w && mvp.self) || !a->root || !mvpose_matches(a))continue;
        int moved=a->yaw!=0.f;
        for(int k=0;k<3;k++)moved|=fabsf(a->delta[k])>.0001f || a->scale[k]!=1.f || a->angle[k]!=0.f;
        f32 p[DC_POINTS][3],lo[3]={1.e6f,1.e6f,1.e6f},hi[3]={-1.e6f,-1.e6f,-1.e6f},far=0.f;
        for(int i=0;i<DC_POINTS;i++){p[i][0]=p[i][2]=0.f;p[i][1]=1.e6f;}
        if(!moved || !colo_battle_body_poses(model,p[0]))return 0;
        const f32 c=cosf(rdf32(model+0x28)),s=sinf(rdf32(model+0x28));
        for(int i=0;i<DC_POINTS;i++){
            if(p[i][1]>1.e5f)continue;
            const f32 q[3]={c*p[i][0]+s*p[i][2],p[i][1],c*p[i][2]-s*p[i][0]};
            for(int k=0;k<3;k++){
                p[i][k]=a->feet[k]+a->delta[k]+(a->drawn ? a->drawn_by[k]-a->drawn_at[k]+a->drawn_as[k][0]*q[0]+a->drawn_as[k][1]*q[1]+a->drawn_as[k][2]*q[2] : q[k]);
                lo[k]=fminf(lo[k],p[i][k]);hi[k]=fmaxf(hi[k],p[i][k]);
            }
        }
        for(int k=0;k<3;k++)out[k]=.5f*(lo[k]+hi[k]);
        for(int i=0;i<DC_POINTS;i++){
            if(p[i][1]>1.e5f)continue;
            const f32 d[3]={p[i][0]-out[0],p[i][1]-out[1],p[i][2]-out[2]};
            far=fmaxf(far,d[0]*d[0]+d[1]*d[1]+d[2]*d[2]);
        }
        if(!isfinite(far+out[0]+out[1]+out[2]) || far<=0.f || far>1.e4f)return 0;
        const f32 *from=mvp.a[0].feet,*to=mvp.a[mvp.self ? 0 : 1].feet;
        if(out[1]-a->feet[1]>40.f || hypotf(out[0]-.5f*(from[0]+to[0]),out[2]-.5f*(from[2]+to[2]))>.5f*hypotf(to[0]-from[0],to[2]-from[2])+30.f)return 0;
        out[3]=1.04f*sqrtf(far)+.5f;
        return 1;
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

#include "xd_move_tone.inc"
static void mvtone_step(int f,int first)
{
    MvTone t;
    for(int w=first;w<2;w++)if(!(w && mvp.self) && mvpose_matches(mvp.a+w) && mvtone_now(w,f,&t))mvtone_ready(w,mvp.a[w].actor,mvp.a[w].model);
}
static int mvtone_usum(void *jobj,void *view,u32 flags,u32 mode);
static void mvpose_disp(int w,const MvTone *t,void *jobj,void *view,u32 flags,u32 mode)
{
    static u32 seen[8];
    for(int i=0;i<8 && mvfx_log();i++){
        const u32 key=mode<<8|(flags&255u)|1u<<7;
        if(seen[i]==key)break;
        if(!seen[i]){seen[i]=key;colo_log("moves tone: a body is drawn with flags %x mode %x\n",flags,mode);break;}
    }
    const int tone=t->on>0.f && mvtone_begin(w,mvp.a[w].model,t,!MVTONE_SHADOW(mode));
    __real_HSD_JObjDispAll(jobj,view,flags,mode);
    if(tone)mvtone_end();
    if(t->rim[3]>.004f && !MVTONE_SHADOW(mode))mvrim_draw(w,t->rim,jobj,view,flags,mode);
}
/* the body with all of its joints turned, sized and moved, and then as it was */
static void mvpose_moved(int w,const MvTone *t,const gptr *nodes,int n,const f32 feet[3],f32 r[3][3],const f32 delta[3],
                         void *jobj,void *view,u32 flags,u32 mode)
{
    static u32 saved[MAX_POSE_JOINTS][12];
    for(int i=0;i<n;i++){
        const gptr mat=nodes[i]+0x44;
        for(int j=0;j<12;j++)saved[i][j]=rd32(mat+4*j);
        for(int j=0;j<4;j++){
            f32 p[3];
            for(int k=0;k<3;k++)p[k]=rdf32(mat+4*j+16*k)-(j==3?feet[k]:0);
            for(int k=0;k<3;k++)wrf32(mat+4*j+16*k,r[k][0]*p[0]+r[k][1]*p[1]+r[k][2]*p[2]+(j==3?feet[k]+delta[k]:0.f));
        }
    }
    mvpose_disp(w,t,jobj,view,flags,mode);
    for(int i=0;i<n;i++)for(int j=0;j<12;j++)wr32(nodes[i]+0x44+4*j,saved[i][j]);
}
/* One that still faces its opponent when its move is over (the run ends before the script lets it go) turns back within a
 * quarter of a second; two against two not while the move's last picture stays, and at once with the first one from elsewhere (mvpose_next). */
static int mvpose_draw_after(void *jobj,void *view,u32 flags,u32 mode)
{
    for(int w=0;w<2+MVD_MORE;w++){
        MvActor *a=mvpose_after+w;
        if(!a->root || a->root!=(gptr)(uintptr_t)jobj)continue;
        if(mvpose_four)mvpose_next();
        const f32 last=a->turn.from[0], u=last!=0.f ? fminf((g8d_now()-mvpose_ended)/14.f,1.f) : 1.f;
        if(a->sunk>0.f){f32 all,gap;mvpose_aloft(a,&all,&gap);a->sunk=all>.01f ? fminf(a->sunk,gap) : 0.f;}     /* (let down, until its motion is over) */
        if((u>=1.f && a->sunk<=0.f) || !mvpose_matches(a)){a->root=0;return 0;}
        gptr nodes[MAX_POSE_JOINTS];
        const int n=max_pose_tree(a->root,nodes,0,0);
        if(n<3)return 0;
        for(int i=0;i<n;i++) {
            extern void HSD_JObjSetupMatrixSub(void*);
            if((rd32(nodes[i]+0x14)&0x800040u)==0x40u)HSD_JObjSetupMatrixSub(G(nodes[i]));
        }
        f32 r[3][3];const f32 down[3]={0.f,-a->sunk,0.f};
        const MvTone plain={0};
        a->yaw=last*(1.f-u*u*(3.f-2.f*u));
        mvpose_matrix(a,r);
        mvpose_moved(w,&plain,nodes,n,a->feet,r,down,jobj,view,flags,mode);
        return 1;
    }
    return 0;
}
/* What the move does with a body in its present pose: its joints turned and sized by r about its feet and moved by delta, or 0: nothing. */
static int mvpose_place(int w,MvActor *a,const gptr *nodes,int n,f32 r[3][3],f32 delta[3])
{
    f32 c[3]={0,0,0},drift[3],len2=0.f;
    for(int i=0;i<n;i++)for(int k=0;k<3;k++)c[k]+=rdf32(nodes[i]+0x50+16*k);
    for(int k=0;k<3;k++)c[k]/=(f32)n;
    if(!isfinite(c[0]+c[1]+c[2]))return 0;
    if(!a->ready){memcpy(a->center,c,sizeof c);a->ready=1;}
    for(int k=0;k<3;k++){
        drift[k]=c[k]-a->center[k];len2+=drift[k]*drift[k];delta[k]=a->delta[k];
    }
    /* A large baked-in XD lunge can otherwise move the actor a second time
     * on top of the source's approach and through the target. */
    f32 room=mvpose_clamp(.38f*a->height,3.f,.24f*mvp.gap);
    if(!mvp.self && !mvp.friends && a->delta[1]<.5f*mvp.a[1-w].height){
        /* and where the two bodies already touch, its own lunge has hardly any room left */
        const MvActor *b=&mvp.a[1-w];
        const f32 s[3]={a->feet[0]+a->delta[0]-b->feet[0]-b->delta[0],0.f,a->feet[2]+a->delta[2]-b->feet[2]-b->delta[2]};
        const f32 near=mvpose_clamp((mvpose_len(s)-mvp.touch)/(.25f*mvp.gap),0.f,1.f);
        if(!w)room*=.35f+.65f*near;
    }
    /* Quash's receiver stays in place. Its only cues are a vertical
     * squash and rebound, never a native lunge. Invisible helper joints
     * (e.g. Snivy's retracted vines) can move the mean several body
     * lengths. Leave this stationary receiver on its own feet. */
    const int held=w==1 && mv.source==1 && mv.nat==511;
    /* Partner attacks supply their own contact recoil. Keep the median
     * native retreat near its field anchor without flattening the pose
     * or pulling the articulated limbs back toward the ground. */
    /* (Not a giant's: half of Gigantamax Copperajah's joints lie a quarter of his height behind his feet as he stands, so he slid forward by that for
     * all of the move, into the lens. Only what he moves away from where he stood is taken back, as in every other move. COLO_MOVES_FX_GIANTS=0: as before) */
    if(w==1 && mv.source==7 && !(mvp.giant && !dmh_off("COLO_MOVES_FX_GIANTS"))) {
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
        if(a->yaw!=0.f){
            const f32 c=cosf(a->yaw*.01745329252f), s=sinf(a->yaw*.01745329252f), side=drift[0], ahead=drift[2];
            drift[0]=side*c+ahead*s;drift[2]=ahead*c-side*s;
        }
        for(int k=0;k<3;k++)delta[k]-=amt*drift[k];
    }
    int changed=a->yaw!=0.f;
    for(int j=0;j<3;j++)changed|=fabsf(delta[j])>.0001f || a->angle[j]!=0.f || a->scale[j]!=1.f;
    if(!changed)return 0;
    mvpose_matrix(a,r);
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
    return 1;
}
static void mvpose_ready(const gptr *nodes,int n)
{
    extern void HSD_JObjSetupMatrixSub(void*);
    for(int i=0;i<n;i++)if((rd32(nodes[i]+0x14)&0x800040u)==0x40u)HSD_JObjSetupMatrixSub(G(nodes[i]));
}
/* One that is not in the picture now, as it would be drawn: its motion has just been brought up to date (host/move_points.inc, mvpt_pose). */
static void mvpose_undrawn(int w)
{
    MvActor *a=&mvp.a[w];
    gptr nodes[MAX_POSE_JOINTS];
    f32 r[3][3],delta[3];
    a->drawn=0;
    if(!mvp.enabled || !a->root || mv.r<0 || !dxr[mv.r].on || dxr[mv.r].mode!=4)return;
    const int n=max_pose_tree(a->root,nodes,0,0);
    if(n<3)return;
    mvpose_ready(nodes,n);
    if(!mvpose_place(w,a,nodes,n,r,delta))return;
    memcpy(a->drawn_as,r,sizeof r);memcpy(a->drawn_by,delta,sizeof delta);memcpy(a->drawn_at,a->delta,sizeof delta);a->drawn_yaw=a->yaw;a->drawn=1;
}
static int mvfx_pose_draw(void *jobj,void *view,u32 flags,u32 mode)
{
    if(mv.r==-2)return mvtone_usum(jobj,view,flags,mode);
    if(!mvp.alive && (mvtone_mine[0].model || mvtone_mine[1].model))mvtone_release();
    mvpose_veil();
    if(!mvp.alive)return mvpose_draw_after(jobj,view,flags,mode);
    if(!mvp.enabled || mv.r<0 || !dxr[mv.r].on || dxr[mv.r].mode!=4)return 0;
    const gptr root=(gptr)(uintptr_t)jobj;
    const int further=mvd_of_root(root,0);
    if(further){mvd_turn(further);const int done=mvfx_pose_draw(jobj,view,flags,mode);mvd_turn(0);return done;}
    int w=root==mvp.a[0].root ? 0 : root==mvp.a[1].root ? 1 : -1;
    if(!root || w<0 || (w && mvp.self))return 0;
    MvActor *a=&mvp.a[w];
    if(!mvpose_matches(a)){a->drawn=0;return 0;}
    /* (nor one that the script has taken under the floor, with all of its body: Dive's user, three ticks before it is out of sight) */
    if(MVTONE_SHADOW(mode) && (a->unshaded || a->delta[1]<-a->height))return 1;
    a->drawn=0;
    /* The sequence's visibility bit can lag the rendering pass by one tick.
     * Consume the matching draw immediately, never draw the old full-size pose. */
    if(mv.hidden[w]==a->seq)return 1;
    MvTone tone;
    if(!mvtone_now(w,mvp.last,&tone))tone.on=0.f;
    if(dmh_off("COLO_MOVES_FX_TONE"))tone.on=tone.rim[3]=0.f;
    gptr nodes[MAX_POSE_JOINTS];
    int n=max_pose_tree(root,nodes,0,0);
    if(n<3)goto plain;
    if(w==1 && mv.nat==907 && mv.source==4 && a->yaw==0.f) {
        const f32 pull=mvpose_beam_pull(a,nodes,n);
        if(pull<=.0001f)goto plain;
        /* One rigid horizontal translation, no edits to joint rotations,
         * scales, vertical bounce, sequence position or simulation state. */
        u32 saved[MAX_POSE_JOINTS][2];
        for(int i=0;i<n;i++)for(int j=0;j<2;j++){
            const gptr word=nodes[i]+0x50+32*j;
            saved[i][j]=rd32(word);
            wrf32(word,rdf32(word)+a->front[2*j]*pull);
        }
        mvpose_disp(w,&tone,jobj,view,flags,mode);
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
    mvpose_ready(nodes,n);
    f32 r[3][3],delta[3];
    if(!mvpose_place(w,a,nodes,n,r,delta))goto plain;
    memcpy(a->drawn_as,r,sizeof r);memcpy(a->drawn_by,delta,sizeof delta);memcpy(a->drawn_at,a->delta,sizeof delta);a->drawn_yaw=a->yaw;a->drawn=1;
    mvpose_moved(w,&tone,nodes,n,a->feet,r,delta,jobj,view,flags,mode);
    if(!a->measured && mvfx_log()){
        colo_log("moves pose: move-%u transformed actor %d on %d joints at %d\n",mv.nat,w,n,mvp.last);
        a->measured=1;
    }
    return 1;
plain:
    if(!(tone.on>0.f) && !(tone.rim[3]>.004f))return 0;
    mvpose_disp(w,&tone,jobj,view,flags,mode);
    return 1;
}

/* Only actor-attached particle sets follow the moving skeleton. Ground,
 * camera and group placements keep their own authored trajectories. */
f32 colo_move_actor_set(u32 run,u32 who,u32 component,f32 unit)
{
    if(!mvp.alive || mv.r<0 || (u32)mv.r!=run || who>1 || dxr[mv.r].mode!=4)return unit;
    const MvActor *a=&mvp.a[mvp.self?0:who];
    if(component>15)return mvpose_round(&mvp.a[mvp.self?0:who],component-16);                       /* (16 to 18: a ring round it) */
    if(component==6)return mvp.self || mvp.friends || mvp.home<1.f ? unit : mvp.gap/mvp.home;          /* (6: the way between the two) */
    return component<3 ? a->delta[component] : component==5 ? mvpose_size(a) : mvpose_fx(a);      /* (5: in a giant's own centimetres) */
}

/* The battle grid stores a trainer every third entry. For a spread or
 * field shot, leave every battler available and hide only those trainers.
 * dxh_others(0,0,1) already handles teardown, including an interrupted run. */
static void mvpose_trainers(void)
{
    extern void Sequence_SetVisibility(gptr seq,u32 visible);
    for(int k=0;k<12;k++)if(k%3 && dxh_hidden[k]){dxh_others(0,0,1);break;}     /* (the others are back: mvpose_alone) */
    for(int k=0;k<12;k+=3){
        gptr seq=rd32(0x80478170u+16*(k/3));
        if(!seq || !rd8(seq+6) || (dxh_hidden[k] && dxh_hidden[k]!=seq))continue;
        Sequence_SetVisibility(seq,0);
        dxh_hidden[k]=seq;
    }
}

/* On Sword ordinary attacks the authored c125 locator or c99 body-point
 * emitter lives in its subject's moving frame. Leave ground and absolute
 * shot positions untouched, including Scarlet's independently baked paths.
 * Point 15 is the body itself, 16 the ground below it (shadows, landing dust): that one goes along, never up. */
f32 colo_move_point_offset(u32 run,u32 who,u32 point,u32 axis)
{
    if(!mvp.alive || mv.r<0 || (u32)mv.r!=run || who>1 || axis>2 || point>16 ||
       mv.source!=1 || dxr[mv.r].mode!=4 || (point==16 && axis==1))return 0.f;
    if(!point) {
        /* Glacial Lance's world shots (252..310) use z=-1400 as
         * the impact origin. XD already anchored them to the receiver.
         * Translate the whole flight, retaining the last 200 cm of travel. */
        if(mv.nat!=824 || !who || mvp.self)return 0.f;
        return mvp.a[1].delta[axis]+mvp.a[1].front[axis]*1400.f*mvp.unit;
    }
    return mvp.a[mvp.self?0:who].delta[axis];
}
/* From one body towards the other: z centimetres of the script from the one, where the script has them `far` apart and
 * we `gap`. Near either body by the size of the two (own: our units a centimetre about the first), so that an effect which
 * reaches the other in the script does so here; what is longer here is spread over the way between. For a place counted from
 * a home as the steps of the bodies themselves are; for one before a body as it stands nearly all of it beyond the 2 m that
 * belong to it (the arrows of Spirit Shackle, 1.4 m before the target, are in its shadow). */
static f32 mvpose_lane_of(f32 z,f32 own,f32 far,f32 gap,int home)
{
    const f32 most=.5f*mvp.gap;
    if(z<=0.f || far<20.f || gap<=0.f)return z<0.f ? -most*tanhf((own*fminf(-z,250.f)+mvp.body*fmaxf(0.f,-z-250.f))/most) : own*z;
    if(z>=far)return gap+most*tanhf(mvp.body*(z-far)/most);
    const f32 last=fmaxf(0.f,far-MV_TOUCH), touch=fminf(mvp.touch,gap), there=last>0.f ? gap-touch : 0.f;
    if(z>=last)return there+(gap-there)*(z-last)/(far-last);
    return own*z+mvpose_rest(there-own*last,own*last,z/last,home ? 2.f : 4.f);
}
static f32 mvpose_lane(f32 z,f32 own,f32 far,f32 gap) { return mvpose_lane_of(z,own,far,gap,0); }   /* (the camera looks where such a set is) */
static f32 mvpose_near(f32 d,f32 own)           /* up, or to the side */
{
    const f32 e=fabsf(d), r=own*fminf(e,250.f)+mvp.body*fmaxf(0.f,e-250.f);
    return d<0.f?-r:r;
}
/* Where a set of particles is that the script puts `x y z` centimetres (to the side, up, ahead) from a point of one of the
 * two, in the ticks from..to; `unit` is its own size. 1 and the place (colo_move_set_got), or 0: nothing to say about it.
 * who 2: a place in the field, from its middle in the script's axes (+z to the user's side), all of it as our lane is longer
 * (point 1: in the field of a giant target). Point 32: the ground at the home of that one, wherever it is just now.
 * The point is the joint where it stands on the tick the command begins, for a set on its way too (Sunsteel Strike's aura
 * glides back beside the user, Wicked Blow's dust beside the target it drives off). There the set stays, however its
 * Pokemon goes on; only those that the script lets go along follow their point (mvsets: goes 1). A file that says this itself
 * (dmxplaces.inc, 0x80) gives point | 0x100, and | 0x200 for one that goes along: then the table has no say in it. One that
 * stays far ahead of a body and lets its particles fly back to it is only as far off as they can fly (goes 2). */
static f32 mvset_got[11];     /* where it stands, its measure, how much longer its beam is, led by a limb, how far it leans over (radians), how far a limb has led it;
                               * 10: its measure if that is our lens's (mvset_alone), else 0 */
/* One of the two alone in the picture. What the script puts far before that one while the other is out of sight (Aqua Tail's tail, 420 cm
 * before the target and as long itself; Weather Ball's ball, which falls past the lens), or between it and the lens (Leech Seed's plants),
 * is seen against that body and against the lens, and both go by the body's measure; our longer lane would only take it out of the
 * picture. So its distance goes by the body's own unit, and what flies to it from there (colo_move_set_way) starts where it passes our
 * lens on the tick on which it passes the script's. */
typedef struct { int on,who; s32 from,to; u32 ease,share; f32 z; } MvWay;
static MvWay mvset_way;
/* Where the set asked for next flies to from its place: before whom, in which ticks, with which ease, how much of the way (per cent, 0 all),
 * and how far before that one its goal is, cm. For one call of colo_move_set_find. */
void colo_move_set_way(u32 who,s32 from,s32 to,u32 ease,u32 share,f32 z)
{
    const MvWay q={1,who!=0,from,to,ease,share,z};
    mvset_way=q;
}
/* Whether body w itself is on its way along the field in these ticks: what goes with it goes by the lane, as it does. */
static int mvset_walks(int w,s32 from,s32 to)
{
    for(u32 i=mvp.first;i<mvp.stop;i++){
        const MvCue *q=mvcues+i;
        if(q->who==w && (q->cmd==2 || q->cmd==3) && (q->axes&4) && q->end>q->start && q->start<=to && q->end>=from)return 1;
    }
    return 0;
}
/* Whether it is the user's own body that flies over to the other one (or back) in these ticks, and no shot of its: Take Down, Aqua Jet, Flare Blitz. The
 * scripts take the body away and let a set of effects run in its place, or it runs along with one. So: half way there it does not stand at its place, and the
 * move touches its target (the game's own table) or the script lets the body itself set off (Meteor Assault). A shot's user is out of sight too once the view has
 * gone over to the target, but what it shoots does not touch. port_src/xd/dmxtrail.inc asks: what a body leaves behind it hangs in the air, a shot's trail goes along. */
u32 colo_move_runs(u32 run,s32 from,s32 to)
{
    const u32 nat=mv.nat%10000u;
    const s32 mid=from+(to-from)/2;
    int gone=0,off=0;s32 last=-1;
    if(!mvp.alive || mv.r<0 || (u32)mv.r!=run || mvp.self || !nat)return 0;
    for(u32 i=0;i<mvt.hides;i++){
        const u8 *h=mvt.hide+8*i;
        const s32 at=(s16)dxh_be16(h+2);
        if(dxh_be16(h)==mv.nat && !h[4] && at<=mid && at>=last){gone=!h[5];last=at;}
    }
    for(u32 i=mvp.first;i<mvp.stop;i++){
        const MvCue *q=mvcues+i;
        if(q->who || (q->cmd!=2 && q->cmd!=3) || !(q->axes&4) || q->end<=q->start)continue;
        gone|=q->start<=mid && mid<q->end;
        off|=q->start<=to && q->end>=from && q->xyz[2]>=150.f;
    }
    return gone && (off || (wazaGetStatus(0,nat<355u ? nat : nat+NEW_MOVE,0xD,0)&0xFF));
}
/* Whether body w is out of the picture, or the script takes it out of it within ten ticks. */
static int mvset_gone(int w,s32 f)
{
    int gone=mv.hidden[w]!=0;
    for(u32 i=0;i<mvt.hides && !gone;i++){
        const u8 *h=mvt.hide+8*i;
        const s32 at=(s16)dxh_be16(h+2);
        gone=dxh_be16(h)==mv.nat && h[4]==w && !h[5] && at>f && at<=f+10;
    }
    return gone;
}
/* z: how far before its point of body w the script has it, cm; now: how far ours is before that body's feet, and lead: how far the point itself;
 * own: units a centimetre about that body. How far it is to be instead, or `now`. high: what a centimetre of its height is there, if the lens
 * itself is high up (0: as ever). Taken once (who asks later finds the other one back in sight).
 * lens: a very small body (Mimikyu, 1.4 of our units high) is looked at from nearer than its own measure goes, which is held at .7 so that its
 * effects can be seen at all: Leech Seed's plants, 200 cm before it with the script's lens at 400, stood 14 before it and our lens 12. What
 * the script has between its lens and the body is between ours and it too: at the same share of the way, and it and its size go by that
 * measure (units a centimetre; 0: by the body's), where that one is clearly the smaller. Our lens goes up with a body that hovers (Cutiefly,
 * twice its own height over the floor), so near by the floor before it is under the picture: what the script has on the floor there stands as
 * high as the body begins (mvset_lift), where the picture has it as the script's. */
static f32 mvset_lift;
static f32 mvc_hang(int who,gptr model,f32 h,f32 *tall);       /* (host/move_camera_play.inc) */
static f32 mvset_alone(u32 key,int w,s32 f,s32 till,f32 z,f32 now,f32 lead,f32 own,const MvWay *way,f32 *high,int model,f32 *lens)
{
    extern int colo_move_lens(u32 who,s32 f,f32 *script,f32 *ours);       /* (host/move_camera_play.inc; 2: the picture has no commands of its own) */
    static struct { u32 key; f32 d,high,lens,lift; } kept[64];
    static u32 n;
    f32 s[3],o[3],d;
    int passes=0;
    mvset_lift=0.f;
    for(int i=0;i<64;i++)if(kept[i].key==key){*high=kept[i].high;*lens=kept[i].lens;mvset_lift=kept[i].lift;return kept[i].d>0.f ? kept[i].d : now;}
    d=lead+own*z;*high=*lens=0.f;
    int seen=mvp.giant || z<=0.f || d>=.98f*now || mvset_walks(w,f,till) ? 0 : colo_move_lens((u32)w,f,s,0);
    /* (the place a flight goes to is seen as it gets there: Leech Seed's three seeds leave in a view of both and land where their plants come up) */
    if(!seen && !way->on && till>f && !mvp.giant && z>0.f && d<.98f*now && !mvset_walks(w,f,till))seen=colo_move_lens((u32)w,till,s,0)==1;
    /* (the tail that strikes in Iron Tail and Poison Tail is put there a little before its picture begins, or before the user has gone) */
    const int tail=model && z>300.f && till<=f && !mvp.giant && d<.98f*now && !mvset_walks(w,f,till) && mvset_gone(1-w,f);
    for(s32 i=1;i<=10 && tail && !seen;i++)seen=colo_move_lens((u32)w,f+i,s,0)==1;
    if(!seen || (seen==2 && (mv.source!=1 || mv.hidden[w])) || (!mv.hidden[1-w] && (seen==2 || (!tail && (z>330.f || z>=s[2])))) || dmh_off("COLO_MOVES_FX_ALONE"))d=0.f;
    else if(seen==1 && way->on && way->who==w){
        const s32 last=way->to>way->from ? way->to : way->from;
        for(s32 i=way->from;i<=last && colo_move_lens((u32)w,i,s,0);i++){
            const f32 p=(way->share ? .01f*way->share : 1.f)*(last>way->from ? dmh_ease(way->ease,(f32)(i-way->from)/(last-way->from)) : 1.f), goal=lead+own*way->z;
            if(z+(way->z-z)*p>s[2])continue;
            if(p>.9f || !colo_move_lens((u32)w,i,s,o) || !(o[2]>1.f))break;
            d=i==way->from && z<s[2] ? lead+(o[2]-lead)*z/s[2] : goal+(o[2]-goal)/(1.f-p);
            passes=1;
            if(s[1]>250.f && o[1]>1.f)*high=o[1]/s[1];
            if(mvfx_log())colo_log("moves place: move-%u at %d: it passes the script's lens at %d (%.0f cm ahead, %.0f up), ours is %.1f ahead, %.1f up then\n",
                                   mv.nat,f,i,(double)s[2],(double)s[1],(double)o[2],(double)o[1]);
            break;
        }
    }
    if(!(d<.98f*now)){d=0.f;*high=0.f;}
    if(d>0.f && !passes && !dmh_off("COLO_MOVES_FX_LENS")){
        const s32 first=till>f ? till : f;
        f32 least=0.f;
        for(s32 i=first;i<=first+96;i+=8){
            if(colo_move_lens((u32)w,i,s,o)!=1){if(least>0.f)break;continue;}
            if(z<.95f*s[2] && o[2]-lead>.5f && !(least>0.f && (o[2]-lead)/s[2]>=least))least=(o[2]-lead)/s[2];
        }
        if(least>0.f && least<.85f*own){
            f32 tall;
            *lens=least;d=lead+least*z;
            if(fmaxf(mvp.a[w].height,.7f*mvp.a[w].wide)<=5.5f)mvset_lift=mvc_hang(w,mvp.a[w].model,mvp.a[w].height,&tall);
        }
    }
    if(d>0.f && mvfx_log())colo_log("moves place: move-%u at %d: the %s alone in the picture: %.0f cm before it, %.1f of ours, not %.1f%s (%.4f, its own %.4f)\n",
                                    mv.nat,f,w ? "target" : "user",(double)z,(double)d,(double)now,*lens>0.f ? ", by our lens" : "",(double)*lens,(double)own);
    const u32 i=n++&63u;
    kept[i].key=key;kept[i].d=d;kept[i].high=*high;kept[i].lens=*lens;kept[i].lift=mvset_lift;
    return d>0.f ? d : now;
}
/* A very small target alone in the picture (Mimikyu, Joltik, Cutiefly: under 5.5 of our units). What bursts about it goes by a measure held at
 * .7, for the views of both, where it could hardly be seen else; but our lens goes near by the body's true size, and a burst of a metre was
 * three times as large in the picture as in the script's: nothing but white. While that view lasts (three quarters of a second at least from
 * where the set is put) it goes by the lens's measure (by what the body itself asks for, where the move has no commands of its own and our
 * lens's place is not known here: Energy Ball). own: units a centimetre as they are; 0: as ever. Taken once. */
static f32 mvset_small(u32 key,s32 from,s32 to,f32 own)
{
    extern int colo_move_lens(u32 who,s32 f,f32 *script,f32 *ours);
    extern f32 colo_move_lens_unit(u32 who,s32 f,f32 *script);         /* (host/move_camera_play.inc) */
    static struct { u32 key; f32 unit; } kept[64];
    static u32 n;
    const f32 e=fmaxf(mvp.a[1].height,.7f*mvp.a[1].wide);
    f32 s[3],least=0.f;
    if(mv.source!=1 || mvp.giant || mvp.self || mvp.friends || e>5.5f || dmh_off("COLO_MOVES_FX_LENS"))return 0.f;
    for(int i=0;i<64;i++)if(kept[i].key==key)return kept[i].unit;
    const s32 first=to>from ? to : from<0 ? 0 : from;
    const f32 body=colo_move_lens(1,first,s,0)==2 ? 1.15f*mvp.body*powf(e/(130.f*mvp.body),.6f) : own;
    for(int i=0;i<=5;i++){
        const f32 k=fminf(body,colo_move_lens_unit(1,first+9*i,s));
        if(!(k>0.f) || !(k<.85f*own)){least=0.f;break;}
        if(!i || k<least)least=k;
    }
    const u32 i=n++&63u;
    kept[i].key=key;kept[i].unit=least;
    if(least>0.f && mvfx_log())colo_log("moves place: move-%u at %d: at a very small target alone in the picture, by our lens %.4f, not %.4f\n",mv.nat,from,(double)least,(double)own);
    return least;
}
/* How large a set is that is born at the user's body in the tick `from` and stays there (unit: by the user's own measure). While the user
 * stands in the target and the picture is the target's (Behemoth Bash, Acrobatics), that is the blow: it goes by the target's measure, as
 * the picture does, or a big user's explosion fills it with one colour. Where the script's lens stands farther off than ours by that measure
 * (Behemoth Bash's explosion, seen from 21 m: with a Sylveon its skin lay on our lens), it goes by the lens's: our distance over the script's
 * (dmxshots.inc; 0: not known). Taken once. */
f32 colo_move_set_unit(u32 run,u32 point,s32 from,f32 unit,f32 lens)
{
    extern int colo_move_lens(u32 who,s32 f,f32 *script,f32 *ours);
    static struct { u32 key; f32 unit; } kept[32];
    static u32 n;
    f32 s[3];
    if(!mvp.alive || !mvp.enabled || !mv.source || mv.r<0 || (u32)mv.r!=run || dxr[mv.r].mode!=4 || mvp.self || mvp.friends || mvp.giant || (point&0x200u))return unit;
    const u32 key=((mv.started*0x9e3779b1u)^((u32)from*0x01000193u)^((point&0xffu)<<24)^(mvd.at*0x85ebca6bu))|1u;
    for(int i=0;i<32;i++)if(kept[i].key==key)return kept[i].unit>0.f ? kept[i].unit : unit;
    const int now=mvp.last<0?0:mvp.last<MVP_PAST?mvp.last:MVP_PAST-1, t=from<0?0:from<now?from:now;
    const f32 apart=mvpose_past[mvd_row(0)][t].script[2]-mvpose_past[mvd_row(1)][t].script[2];
    const int in=fabsf(apart)<=110.f && !mv.hidden[1] && colo_move_lens(0,t,s,0)!=1 && !dmh_off("COLO_MOVES_FX_ALONE");
    const u32 i=n++&31u;
    const f32 body=in ? mvpose_fx(&mvp.a[1]) : 0.f;
    kept[i].key=key;kept[i].unit=lens>0.f && lens<body ? lens : body;
    if(in && mvfx_log())colo_log("moves place: move-%u at %d: born at the user's point %u in the target (%.0f cm before it): by %.4f, not %.4f (the target's %.4f, the lens's %.4f)\n",
                                 mv.nat,from,point&0xffu,(double)apart,(double)kept[i].unit,(double)unit,(double)body,(double)lens);
    return in ? kept[i].unit : unit;
}
/* How much broader than by a body's own measure (`unit`) that is which lies on the floor at it and goes on, in the script, past the other one or
 * under the lens: a sea, a lake, a field of ice (cm: how far; dmxplaces.inc, dxq_floor). By the measure of a small user a lake ended half way to
 * the target, and the sea before the lens, that stands farther off when the two do. While the picture shows that one alone it goes by the
 * lens's measure, as far as our lens stands over the script's; where it shows the two, by the way between them, unless it reaches the
 * other one anyhow. It gets no higher. Taken once, as soon as the camera has begun. */
f32 colo_move_set_floor(u32 run,u32 who,s32 from,s32 till,f32 cm,f32 unit)
{
    extern int colo_move_lens_ready(void);                                      /* (host/move_camera_play.inc) */
    extern f32 colo_move_lens_unit(u32 who,s32 f,f32 *script);
    static struct { u32 key; f32 k; } kept[16];
    static u32 n;
    if(!mvp.alive || !mvp.enabled || !mv.source || mv.r<0 || (u32)mv.r!=run || dxr[mv.r].mode!=4 || mvp.self || mvp.friends || mvp.giant || who>1 || mvp.home<1.f || !(unit>0.f))return 1.f;
    const u32 key=((mv.started*0x9e3779b1u)^((u32)from*0x01000193u)^((u32)till*0x10001u)^((u32)(s32)cm<<12)^(who<<30)^(mvd.at*0x85ebca6bu))|1u;
    for(int i=0;i<16;i++)if(kept[i].key==key)return kept[i].k;
    if(!colo_move_lens_ready())return 1.f;
    const f32 lane=mvp.gap/mvp.home;
    f32 best=unit,s[3];
    int both=0;
    for(s32 f=from<0?0:from;f<till-2;f+=4){
        const f32 k=colo_move_lens_unit(who,f,s);
        if(k>0.f)best=fmaxf(best,k);else both=1;
    }
    if(both && cm*unit<mvp.gap+mvp.a[1-who].reach)best=fmaxf(best,lane);
    best=fminf(best,fmaxf(lane,unit));
    const u32 i=n++&15u;
    kept[i].key=key;kept[i].k=best/unit;
    if(mvfx_log())colo_log("moves place: move-%u at %d (to %d): the floor at the %s, %.0f cm far: by %.4f, not %.4f, %s (the way %.4f)\n",
                           mv.nat,from,till,who?"target":"user",(double)cm,(double)best,(double)unit,both?"the picture shows both":"that one alone in the picture",(double)lane);
    return kept[i].k;
}
/* What the script has in the field while its picture shows one of the two alone and the other is out of it. Sword's lens stands metres before
 * that one, with the thing in between; ours stands as far off as the body is large (25 of our units before a Pikachu, where the middle of the
 * field is 56 away), so that the same thing began behind it or went past it as large as the picture: the hexagons of Thousand Waves; the wind
 * of Breaking Swipe, 20 cm behind the script's lens, never came into ours. It is put before that body by the lens's own measure, place and
 * size. from: the tick that decides (the end of a glide), till: how long it is there. Decided once. */
u32 colo_move_set_view(u32 run,s32 from,s32 till,f32 x,f32 y,f32 z)
{
    extern f32 colo_move_lens_unit(u32 who,s32 f,f32 *script);         /* (host/move_camera_play.inc) */
    static struct { u32 key; int w; f32 unit; } kept[32];
    static u32 n;
    if(!mvp.alive || !mvp.enabled || mv.source!=1 || mv.r<0 || (u32)mv.r!=run || dxr[mv.r].mode!=4 || mvp.self || mvp.friends || mvp.giant ||
       fabsf(mvp.home-440.f)>1.f || dmh_off("COLO_MOVES_FX_ALONE"))return 0;
    const u32 key=((mv.started*0x9e3779b1u)^((u32)from*0x01000193u)^((u32)till*0x10001u)^(mvd.at*0x85ebca6bu))|1u;
    int i=0;
    while(i<32 && kept[i].key!=key)i++;
    if(i==32){
        f32 s[3],k=0.f;
        int w=0;
        while(w<2 && !((k=colo_move_lens_unit((u32)w,from,s))>0.f))w++;
        if(w<2){
            const f32 on=w ? z : -z, before=220.f+on, now=.5f*mvp.gap+on*mvp.gap/mvp.home, lens=k*s[2];
            const int out=mv.hidden[1-w] || (on>220.f && mvp.gap-mvp.a[1-w].reach>.8f*lens);          /* (the other one: hidden, or behind both lenses) */
            if(!out || !(before>0.f) || now<1.15f*k*before || now<.5f*lens || !(colo_move_lens_unit((u32)w,till-2>from ? till-2 : from,s)>0.f))k=0.f;
            else if(mvfx_log())colo_log("moves place: move-%u at %d: in the field, the %s alone in the picture, the lens %.0f cm before it: by the lens's %.4f, %.0f cm before it, %.1f of ours, not %.1f\n",
                                        mv.nat,from,w ? "target" : "user",(double)s[2],(double)k,(double)before,(double)(k*before),(double)now);
        }else k=0.f;
        i=(int)(n++&31u);
        kept[i].key=key;kept[i].w=w;kept[i].unit=k;
    }
    const int w=kept[i].w;
    const f32 k=kept[i].unit, on=w ? z+220.f : z-220.f;
    if(!(k>0.f))return 0;
    for(int j=0;j<3;j+=2)mvset_got[j]=mvp.a[w].feet[j]+k*(x*mvp.fx[j]+on*mvp.fz[j]);
    mvset_got[1]=mvp.a[w].feet[1]+k*y;
    mvset_got[3]=k;mvset_got[4]=1.f;mvset_got[5]=mvset_got[6]=0.f;
    return 1;
}
/* Whether body w is out of sight in the tick `from` while the script leads it home (c5): what is set at it then belongs where it arrives
 * (High Jump Kick's dust, two ticks after the way home has begun: it lay at the target's feet). */
static int mvset_led_home(int w,s32 from)
{
    if(!mv.hidden[w] || dmh_off("COLO_MOVES_FX_ALONE"))return 0;
    for(u32 i=mvp.first;i<mvp.stop;i++){
        const MvCue *q=mvcues+i;
        if(q->who==w && q->cmd==5 && q->start<=from && from<q->end)return 1;
    }
    return 0;
}
/* What the script puts once at the user's mouth, eyes, hands or head. Its Pokemon hold still there until the breath is out; ours swing on with
 * motions of other games (Dragon Breath came out of the air above the bowed head, Hydro Cannon's charge stayed behind the hand, Bubble Beam's
 * bubbles beside the body). So it goes along with its joint until the tick `until` (dmxplaces.inc, dxq_limb: the script's next word about it, or
 * its particles are out), as a thing on a short rope: it lets the joint go .08 of the body's height, no farther. Once the body itself has gone
 * its way, or is out of sight, it stays where it was. A muzzle on an arm or another limb (mvpt_limb) carries it as far as the shot; then the limb
 * swings back and the thing stays before the body, and only goes on towards the other one; so does what is put there for the shot itself, up to
 * ten ticks before it (Leafage's flash stood behind its user's back). And a face that turns aside or away from the other one while the shot goes on
 * (Vikavolt's blow spins it round: Bullet Seed's flash went behind it with its jaws) carries it no farther than where it last looked there.
 * w 1: the same for the target, for what burns on where a stream that goes along with its head arrives (Flamethrower), for as long as it does.
 * until | MVL_BLOW: a blow that bursts on and on at the target (Close Combat). The script takes its place once, before the body answers; a
 * Gyarados that rears up at the first of them left the others at the lower end of its body. While they last they go with the struck point
 * wherever the pose itself takes it more than .08 of the body's height away, all of the way from .16 on. The script's own steps of the body
 * (it is driven back) do not take them along, as in the source.
 * For one call of colo_move_set_find. */
enum { MVL_BLOW=0x10000 };
static s32 mvset_limb;
void colo_move_set_limb(s32 until) { mvset_limb=until; }
static int mvpt_limb(int who,const MvActor *a,u32 point);      /* (host/move_points.inc) */
static f32 mvpt_looks(const MvActor *a,int nods);
static u32 mvpt_turned(void);
static int mvtime_touches(u32 nat);                            /* (host/move_timing.inc) */
static void mvpt_shot(s32 from);
static int mvtime_release(int from);                           /* (host/move_timing.inc) */
static int mvset_led(f32 *base,u32 key,u32 run,int w,u32 point,s32 from,s32 until,int now)
{
    static struct { u32 key,turn; f32 by[3],good[3],was[3]; int left,since; } led[48];
    static u32 n;
    const MvActor *a=mvp.a+w;
    const f32 *then=mvpose_past[mvd_row(w)][from<0?0:from].ours, *here=mvpose_past[mvd_row(w)][now].ours;
    f32 p[3],d[3],l=0.f,went=0.f;
    int i=0;
    if(dmh_off("COLO_MOVES_FX_LIMB"))return 0;
    key=(key^(u32)until*0x01000193u)|1u;
    const int blow=until>=MVL_BLOW;
    until&=MVL_BLOW-1;
    while(i<48 && led[i].key!=key)i++;
    if(i==48){i=(int)(n++%48u);memset(led+i,0,sizeof *led);led[i].key=key;}
    for(int k=0;k<3;k++)went+=(here[k]-then[k])*(here[k]-then[k]);
    const int shoots=!w && !blow && (point==2 || point==8), goes=shoots?mvtime_release(from-8):-1, gone=!w && mv.hidden[0];
    const int over=shoots && led[i].turn!=mvpt_turned() && now<until && !gone;      /* (another joint of the user has taken over) */
    if(over){led[i].turn=mvpt_turned();led[i].left=0;led[i].since=now+1;memcpy(led[i].was,led[i].by,sizeof led[i].was);}
    const f32 there=led[i].since ? mvpose_clamp((f32)(now+2-led[i].since)/6.f,0.f,1.f) : 1.f;      /* (it glides over to it in six ticks) */
    const int shot=mvtime_release(from), limb=!blow && (now>shot || shot<=from+10) && mvpt_limb(w,a,point),
              on=!led[i].left && colo_move_point_world(run,(u32)w,point,p);
    f32 ahead=0.f;
    if(on){
        for(int k=0;k<3;k++){d[k]=p[k]-here[k]+then[k]-base[k];l+=d[k]*d[k];}
        l=sqrtf(l);
        const f32 share=blow ? mvpose_clamp(l/(.08f*a->height)-1.f,0.f,1.f) : l>.08f*a->height ? 1.f-.08f*a->height/l : 0.f;
        for(int k=0;k<3;k++)d[k]*=share;
        for(int k=0;k<3;k+=2)ahead+=a->front[k]*(d[k]-led[i].by[k]);
    }
    if(on && over)memcpy(led[i].good,d,sizeof d);
    int away=0;
    if(on && shoots && !over && !limb && goes>=0 && (now>goes || goes<=from+10) && mvpose_matches(a) && !mvtime_touches(mv.nat) && !dmh_off("COLO_MOVES_FX_SWUNG")){
        const f32 faces=mvpt_looks(a,1);
        if(faces>.8f)memcpy(led[i].good,d,sizeof d);
        else{               /* turned aside by 37 degrees or more: as far as it takes the muzzle back from there, the light lets go of it */
            f32 less=0.f;
            for(int k=0;k<3;k+=2)less+=a->front[k]*(led[i].good[k]-d[k]);
            const f32 with=mvpose_clamp(1.f-less/(.15f*a->height),0.f,1.f);
            for(int k=0;k<3;k++)d[k]=led[i].good[k]+(d[k]-led[i].good[k])*with;
            away=with<=0.f || faces<.4f;
            if(away)memcpy(led[i].by,led[i].good,sizeof d);
        }
    }
    if(on && there<1.f){
        if(limb){                      /* (a tail that swings on has been there: to the farthest place that it came to) */
            f32 more=0.f;
            for(int k=0;k<3;k+=2)more+=a->front[k]*(d[k]-led[i].good[k]);
            if(more>0.f)memcpy(led[i].good,d,sizeof d);
            else memcpy(d,led[i].good,sizeof d);
        }
        for(int k=0;k<3;k++)d[k]=led[i].was[k]+(d[k]-led[i].was[k])*there*there*(3.f-2.f*there);
        ahead=0.f;
    }
    const int back=there>=1.f && (away || (limb && on && ahead<-.1f*a->height));
    if(!led[i].left && (now>=until || gone || back || (!blow && sqrtf(went)>.15f*a->height))){
        led[i].left=1;
        l=sqrtf(led[i].by[0]*led[i].by[0]+led[i].by[1]*led[i].by[1]+led[i].by[2]*led[i].by[2]);
        if(l>.02f*a->height && mvfx_log())colo_log("moves place: move-%u at %d: put at the %s's point %u at %d it went along with it by %.2f of its height, and stays (%s)\n",
            mv.nat,now,w?"target":"user",point,from,(double)(l/a->height),now>=until?"as the script has it":gone?"the user is out of sight":away?"the face turns away":back?"the limb swings back":"it goes its way");
    }
    if(!led[i].left && on && (!limb || ahead>0.f || there<1.f))memcpy(led[i].by,d,sizeof d);
    for(int k=0;k<3;k++){base[k]+=led[i].by[k];mvset_got[7+k]=led[i].by[k];}
    return !led[i].left && l>.08f*a->height;
}
static int mxp_ask(u32 run),mxp_point(u32 run,int w,u32 point,f32 *out);       /* (a Max Move, a return: host/max_points.inc) */
static u32 mxp_set_find(u32 run,u32 who,u32 point,s32 from,s32 to,s32 f,const f32 *off,f32 unit);
static int cmfx_owns(u32 run),cmfx_point(u32 run,u32 who,u32 point,f32 *out);  /* (a common effect: host/common_fx.inc) */
static int cmfx_set_find(u32 run,u32 who,u32 point,f32 x,f32 y,f32 z,f32 unit,f32 got[5]);
u32 colo_move_set_find(u32 run,u32 who,u32 point,s32 from,s32 to,s32 f,f32 x,f32 y,f32 z,f32 unit)
{
    const MvWay way=mvset_way;
    const s32 limb=mvset_limb;
    mvset_way.on=0;mvset_limb=0;
    for(int k=5;k<11;k++)mvset_got[k]=0.f;
    if(cmfx_owns(run))return cmfx_set_find(run,who,point,x,y,z,unit,mvset_got);
    if(mxp_ask(run)){const f32 off[3]={x,y,z};return mxp_set_find(run,who,point,from,to,f,off,unit);}
    if(!mvp.alive || mv.r<0 || (u32)mv.r!=run || who>4 || dxr[mv.r].mode!=4)return 0;
    if(who>2){          /* the middle of the user's side (3), of the target's (4), in that side's own axes: c100 with four on the field */
        if(!mvd.on || !mvd.script)return 0;
        const f32 side=who==3?-1.f:1.f, away=MVP_BESIDE?0.f:-side*((point&0xffu) || mvp.home==MV_GIANT_LANE ? who==3?220.f:MV_GIANT_LANE-220.f : .5f*mvp.home);
        x*=side;z=side*z+away;who=2;
    }
    if(who==2){
        /* (partners stand as near to each other as in the script. Before a giant the middle of the field is not halfway: Sword's own
         * table of homes, bin/battle/default_placement, has 220 from it to the user and 1,660 to the giant) */
        extern f32 colo_move_field_unit(f32 lane,int giant,f32 high);      /* (host/move_camera_play.inc: what stands high up stays under the roof) */
        const int usual=(point&0x1000u)!=0, giant=!usual && ((point&0xffu)!=0 || mvp.home==MV_GIANT_LANE);      /* (usual: as without a giant, colo_dynamax_field_alone) */
        const f32 k=MVP_BESIDE ? mvp.body : fminf(mvp.gap/(giant ? MV_GIANT_LANE : usual ? 440.f : mvp.home),colo_move_field_unit(mvp.gap,giant,y));
        const f32 on=giant && !MVP_BESIDE ? (.5f-220.f/MV_GIANT_LANE)*mvp.gap : 0.f;
        for(int j=0;j<3;j+=2)mvset_got[j]=mvp.mid[j]+on*mvp.fz[j]+k*(x*mvp.fx[j]+z*mvp.fz[j]);
        mvset_got[1]=mvp.a[0].feet[1]+k*y;
        mvset_got[3]=k;mvset_got[4]=1.f;
        return 1;
    }
    mvset_got[3]=unit;mvset_got[4]=1.f;
    if(!mvp.enabled || !mv.source || dmh_off("COLO_MOVES_FX_PLACE"))return 0;
    const u32 told_by_file=(point>>8)&3u, blow=point&0x400u, falls=point&0x800u;
    point&=0xffu;
    const MvSet *set=0;
    for(u32 i=0;i<sizeof mvsets/sizeof *mvsets && !set;i++){
        const MvSet *q=mvsets+i;
        if((!told_by_file || q->goes==2) && q->nat==mv.nat && q->from==from && q->who==who && q->point==point && fabsf(.1f*q->was[0]-x)<.6f &&
           fabsf(.1f*q->was[1]-y)<.6f && fabsf(.1f*q->was[2]-z)<.6f)set=q;
    }
    if(set){point=set->to;x=.1f*set->off[0];y=.1f*set->off[1];z=.1f*set->off[2];}
    if(point==34)point=16;                  /* (the ground under the body: it does not go up with it) */
    const int along=told_by_file ? (told_by_file&2u)!=0 : set && set->goes==1;
    const int w=mvp.self?0:(int)who, now=mvp.last<0?0:mvp.last<MVP_PAST?mvp.last:MVP_PAST-1;
    f32 base[3];
    s32 t=f<now?f:now;
    if(!along && t>from)t=from;
    if(t<0)t=0;
    /* what stays: kept from the first time it is asked for */
    static struct { u32 key; f32 p[3],ahead; int home; } spot[128];
    static u32 spots;
    const u32 key=((mv.started&0x3fffu)<<18)^((u32)t<<8)^(who<<7)^(1u<<6)^(point&63u)^(w?mvd.at*0x9e3779b1u:0u);    /* (whose) */
    int at=-1;
    const int stays=!along && t==from;
    /* What bursts where a body is struck bursts at its skin. The hit point of every model lies about in its middle, and in a body
     * of usual size the effect stands out all round it; in a whale or a giant it would burst a body's length behind the one who
     * strikes. So it comes forward until no more than a metre of the effect's own is between it and the front. (A blow on a giant
     * has its own rule below.) */
    const int blown=blow && w && mvp.giant && !mvp.self && !mvp.friends && point && point!=16 && point!=32 && !dmh_off("COLO_DYNAMAX_FX_BLOWS");
    const int struck=w && !blown && !mvp.self && !mvp.friends && (point==5 || point==30 || point==31 || point==33);
    const f32 *to_user=mvd.wide?mvp.a[w].front:mvp.fz;
    if(!w && (point==2 || point==8))mvpt_shot(from);
    f32 ahead_by=0.f;               /* how far before the body's middle the point lies (kept with it: sets of other sizes ask for the same one) */
    int home=point==32;             /* (its place is counted at the body's home) */
    for(int i=0;i<128 && stays && at<0;i++)if(spot[i].key==key)at=i;
    if(at>=0){memcpy(base,spot[at].p,sizeof base);ahead_by=spot[at].ahead;home|=spot[at].home;}
    else if(point==32)memcpy(base,mvp.a[w].feet,sizeof base);
    else{
        if(!colo_move_point_world(run,who,point,base))return 0;
        home=stays && mvset_led_home(w,from);
        const f32 none[3]={0.f,0.f,0.f}, *then=home ? none : mvpose_past[mvd_row(w)][t].ours;
        for(int k=0;k<3;k++)if(k!=1 || point!=16)base[k]+=then[k]-mvpose_past[mvd_row(w)][now].ours[k];
        for(int k=0;k<3;k+=2)ahead_by+=to_user[k]*(base[k]-mvp.a[w].feet[k]-then[k]);
        if(stays){at=(int)(spots++&127u);spot[at].key=key;memcpy(spot[at].p,base,sizeof base);spot[at].ahead=ahead_by;spot[at].home=home;}
    }
    if(limb>from && stays && !home)mvset_got[5]=(f32)mvset_led(base,key,run,w,point,from,limb,now);
    if(blown){
        /* the mark of a blow on a giant: before its body, on the side it comes from (dmxplaces.inc, dxq_blow) */
        const f32 more=fminf(.85f*mvp.a[w].reach,mvp.touch)-ahead_by-unit*fmaxf(0.f,z);      /* (z: how far before it the script has it already) */
        if(more>0.f)for(int k=0;k<3;k+=2)base[k]+=more*to_user[k];
    }
    f32 deep=struck ? mvpose_clamp(mvp.a[w].reach-ahead_by-100.f*unit,0.f,1.5f*mvp.a[w].reach) : 0.f;
    f32 v[2]={0.f,0.f}, high=0.f, rise=0.f;
    if(mvp.self || mvp.friends){
        const f32 *a=mvp.a[w].front, side=mvpose_near(x,unit), ahead=mvpose_lane(z,unit,0.f,0.f);
        v[0]=ahead*a[0]+side*a[2];v[1]=ahead*a[2]-side*a[0];
    }else{
        /* how far ahead the other stands, in the script and here (its side if one has gone past the other: no meeting) */
        const f32 to_other=w?1.f:-1.f;
        const int wr=mvd_row(w),ot=mvd_row(1-w);
        const f32 *o=mvpose_past[ot][t].ours, *m=mvpose_past[wr][t].ours, none[3]={0.f,0.f,0.f};
        const f32 far=to_other*(mvpose_past[ot][t].script[2]-(home?mvp.a[w].home:mvpose_past[wr][t].script)[2]);
        f32 gap=0.f;
        if(home)m=none;
        for(int k=0;k<3;k+=2)gap+=to_other*mvp.fz[k]*(mvp.a[1-w].feet[k]+o[k]-mvp.a[w].feet[k]-m[k]);
        const f32 slant=mvd.wide ? fmaxf(.5f,fabsf(mvp.a[w].front[0]*mvp.fz[0]+mvp.a[w].front[2]*mvp.fz[2])) : 1.f;
        gap/=slant;         /* (two against two: it is turned to the middle of the others, the way to their line is so much longer) */
        f32 on=set && set->goes==2 ? unit*z : mvpose_lane_of(z,unit,far,gap,home);
        if(!set || set->goes!=2){
            /* (counted from this one, or from the one it flies to) */
            const int by=way.on ? way.who : w;
            const f32 before=on+(w || mvd.wide ? ahead_by : -ahead_by), now_=by==w ? before : gap-before;
            const u32 once=(mv.started*0x9e3779b1u)^((u32)from*0x01000193u)^((u32)way.on<<31)^(who<<30)^(point<<24)^(u32)(s32)(z*61.f+y*7.f+x)^(w?mvd.at*0x85ebca6bu:0u);
            f32 lens;
            const f32 d=mvset_alone(once|1u,by,from<0?0:from,to,by==w ? z : far-z,now_,by==w ? before-on : 0.f,by==w ? unit : mvpose_size(&mvp.a[by]),&way,&high,falls!=0,&lens);
            on+=by==w ? d-now_ : now_-d;
            if(by==w && lens>0.f){
                mvset_got[3]=mvset_got[10]=unit=lens;
                if((!point || point==16 || point==32) && y<40.f)rise=mvset_lift;
            }
            else if(w && !way.on && z<=100.f){
                const f32 k=mvset_small(once,from,to,unit);
                if(k>0.f){
                    on=z>0.f ? fminf(on,k*z) : fmaxf(on,k*z);
                    mvset_got[3]=mvset_got[10]=unit=k;
                }
            }
            /* (at the end of a turn what stands before a very small body stands by that body's measure: no part of our longer way comes in) */
            if(z>0.f && z<=250.f && mvpose_turn_end() && unit<.99f*mvpose_size(&mvp.a[w]))on=fminf(on,unit*z);
        }
        /* how much longer a beam from here has to be than it was made, for the two at 440 (also when it is sent at a giant) */
        const f32 made=(mvp.home==MV_GIANT_LANE ? far-MV_GIANT_LANE+440.f : far)-z;
        if(made>60.f && gap>on && unit>0.f)mvset_got[4]=mvpose_clamp((gap-on)/(unit*made),1.f,4.f);
        /* What hangs in the sky over the user (Eternabeam's storm and its ring of beams, 30 m up) is looked up at by a lens far ahead, beyond
         * the target, and its great beam comes straight into that lens (6 cm off its axis after 37 m). The hall holds ours back, so it looks up
         * less steeply (52 degrees, not 66), and the beam passed it by or stood right before it. So that sky hangs from the lens: it stands to
         * ours as the script's to its own, and leans over by the difference of the two. */
        if(!w && y>=2000.f){
            extern f32 colo_move_lens_sky(u32 who,f32* script,f32* ours);       /* (host/move_camera_play.inc) */
            f32 script[3], eye[3];
            const f32 lean=mvpose_clamp(colo_move_lens_sky(0,script,eye),-.6f,.6f);
            if(lean!=0.f){
                const f32 *a=mvd.wide?mvp.a[w].front:mvp.fz, to=mvd.wide?1.f:to_other, k=fminf(unit,mvpose_near(y,unit)/y);
                const f32 before=k*(z-script[2]), above=k*(y-script[1]);
                on=to*((eye[0]-mvp.a[w].feet[0])*a[0]+(eye[2]-mvp.a[w].feet[2])*a[2])+before*cosf(lean)-above*sinf(lean);
                rise=eye[1]-mvp.a[w].feet[1]+before*sinf(lean)+above*cosf(lean)-mvpose_near(y,unit);
                mvset_got[6]=lean;
            }
        }
        const f32 ahead=to_other*on, side=to_other*mvpose_near(x,unit);
        v[0]=ahead*mvp.fz[0]+side*mvp.fx[0];v[1]=ahead*mvp.fz[2]+side*mvp.fx[2];
        if(mvd.wide){           /* along the way it faces itself */
            const f32 *a=mvp.a[w].front, aside=mvpose_near(x,unit);
            v[0]=on*a[0]+aside*a[2];v[1]=on*a[2]-aside*a[0];
        }
    }
    /* (not what stands on the field in front of it or behind it) */
    deep*=mvpose_clamp(z>0.f?(250.f-z)/150.f:(150.f+z)/100.f,0.f,1.f);
    for(int k=0;k<2;k++)v[k]+=deep*to_user[2*k];
    /* (a model, or what glides down, comes on a giant from as far above as it is large: Wrap's rope is ten times as wide while it is
     * 850 cm up; what hangs up there, Thunder's cloud, stays under the roof) */
    /* (over the point where it is struck: every blow, and with it what flies there; from the ground: what stands about the body itself, as Wrap's rope) */
    const int over=w && !mvp.giant && !mvp.self && (point==5 || point==15 || point==30 || point==31 || point==33 ? y>0.f && y<=(blow || mvpose_turn_end() ? 250.f : 45.f) :
                                                    (!point || point==16 || point==32) && y>=10.f && y<=130.f && fabsf(z)<=60.f);
    f32 up=falls && w && mvp.giant ? unit*y : mvpose_near(y,over ? mvpose_lift(&mvp.a[w],unit) : unit);
    if(high>0.f && y>250.f)up=fminf(up,high*y);
    mvset_got[0]=base[0]+v[0];mvset_got[1]=base[1]+up+rise;mvset_got[2]=base[2]+v[1];
    /* What hangs high up (a thundercloud, 20 m over the target) hangs lower here than the size of a big body asks for: it is as much
     * smaller, so that from the ground it looks the same, and the lens is under it, not in it. */
    if(y>250.f && unit>0.f)mvset_got[3]=unit*mvpose_clamp(up/(unit*y),.25f,1.f);
    if(mvfx_log()){
        static u32 told[64],tells;
        const u32 call=((mv.started&0xfffu)<<20)^((u32)from<<11)^(who<<10)^(point<<4)^(u32)(s32)(z*7.f+y*3.f+x);
        int known=0;
        for(int i=0;i<64 && !known;i++)known=told[i]==call;
        if(!known){
            told[tells++&63u]=call;
            colo_log("moves place: move-%u at %d (of %d-%d): %s's point %u%s, off %.0f %.0f %.0f by %.4f: %.1f %.1f %.1f -> %.1f %.1f %.1f; it stands at %.1f %.1f %.1f\n",
                     mv.nat,f,from,to,w?"target":"user",point,along?" goes along":set && set->goes==2?" by its size":"",(double)x,(double)y,(double)z,(double)unit,
                     (double)base[0],(double)base[1],(double)base[2],(double)mvset_got[0],(double)mvset_got[1],(double)mvset_got[2],
                     (double)(mvp.a[w].feet[0]+mvp.a[w].delta[0]),(double)(mvp.a[w].feet[1]+mvp.a[w].delta[1]),(double)(mvp.a[w].feet[2]+mvp.a[w].delta[2]));
            const f32 off=mvpt_old(w,&mvp.a[w],point);
            if(off>=0.f)colo_log("moves place: move-%u at %d: %s's point %u is not in the picture: %.1f from where its last one had it, %.2f of its height\n",
                                 mv.nat,f,w?"target":"user",point,(double)off,(double)(off/fmaxf(.1f,mvp.a[w].height)));
        }
    }
    return 1;
}
/* A blow that goes off inside the body. Its burst stands at a point of the one struck, for every fourth move at the middle, and is tested against the
 * depth of the picture: one to two metres large it shows all round a body of usual size. A large round one had it under its skin: of Outrage at
 * Mamoswine one saw a dim glow over the back, of Dragon Claw at Wailord a few shreds. So the depth test takes such a burst as if it stood before the
 * skin, on the side of our lens; its place and its size in the picture stay. How far: the skin (512 to 1,023 places that stand evenly for it,
 * host/xd/modelhull.inc) is laid over the burst as the lens sees both, on 9 by 9 fields of 24 cm, and the burst comes forward until no more than an
 * eighth of it has the skin before it or closer behind it than the 20 cm in which most of these pictures fade (so a tusk or an arm before it stays before
 * it). (At all 1,438 looks at rest, from all sides and from below to 50 degrees above, at the middle and at the front,
 * at least 85% of a burst is then to be seen by the full mesh; without it less than 70% in 47% of the views at the middle and 37% at the front.)
 * set: whichever of the script's asks, for the log alone. -> by how much, in our units */
static f32 mvset_round;
f32 colo_move_set_skin(u32 run,u32 set,f32 x0,f32 y0,f32 z0,f32 lx,f32 ly,f32 lz,f32 unit)
{
    extern const f32 *colo_model_skin(gptr model,int *n,f32 *wide);
    enum { SIDE=9 };
    static f32 worth[SIDE][SIDE],whole;
    const MvActor *a=&mvp.a[1];
    const f32 at[3]={x0,y0,z0};
    mvset_round=0.f;
    if(!mvp.alive || mv.r<0 || (u32)mv.r!=run || !mvp.enabled || mvp.giant || mvp.self || mvp.friends || !(unit>1.e-6f) || !mvpose_matches(a) ||
       dmh_off("COLO_MOVES_FX_SKIN"))return 0.f;
    f32 d[3]={lx-x0,ly-y0,lz-z0};
    const f32 far=sqrtf(d[0]*d[0]+d[1]*d[1]+d[2]*d[2]), flat=sqrtf(d[0]*d[0]+d[2]*d[2]);
    if(!isfinite(far) || flat<.05f*far || far<1.f)return 0.f;           /* (from right above: no side to count from) */
    for(int k=0;k<3;k++)d[k]/=far;
    const f32 x[3]={d[2]*far/flat,0.f,-d[0]*far/flat}, y[3]={d[1]*x[2]-d[2]*x[1],d[2]*x[0]-d[0]*x[2],d[0]*x[1]-d[1]*x[0]};
    f32 near[SIDE][SIDE],wide=0.f,hidden=0.f,sum=0.f,deep=-1.e9f;
    int n=0;
    const f32 *skin=colo_model_skin(a->model,&n,&wide);
    if(!skin)return 0.f;
    if(whole==0.f)for(int r=0;r<SIDE;r++)for(int c=0;c<SIDE;c++){     /* (what a field of the burst counts: its middle in full, its edge nothing) */
        const f32 u=24.f*(f32)(c-SIDE/2), v=24.f*(f32)(r-SIDE/2);
        worth[r][c]=mvpose_clamp((110.f-sqrtf(u*u+v*v))/60.f,0.f,1.f);
        whole+=worth[r][c];
    }
    for(int r=0;r<SIDE;r++)for(int c=0;c<SIDE;c++)near[r][c]=-1.e9f;
    wide=mvpose_clamp(1.6f*wide/unit,14.f,60.f);
    for(int i=0;i<n;i++,skin+=3){
        f32 q[3]={0.f,0.f,0.f},p[3];
        for(int k=0;k<3;k++)p[k]=skin[k]-a->feet[k];
        for(int k=0;k<3;k++){       /* (as the move draws it, pushed back and shaken: host/move_points.inc, mvpt_key) */
            const f32 to=a->drawn ? a->drawn_by[k]+a->delta[k]-a->drawn_at[k]+a->drawn_as[k][0]*p[0]+a->drawn_as[k][1]*p[1]+a->drawn_as[k][2]*p[2] : p[k];
            const f32 v=(a->feet[k]+to-at[k])/unit;
            q[0]+=v*x[k];q[1]+=v*y[k];q[2]+=v*d[k];
        }
        if(!(q[2]>-20.f) || !(fabsf(q[0])<96.f+wide) || !(fabsf(q[1])<96.f+wide))continue;
        for(int r=0;r<SIDE;r++){
            const f32 v=24.f*(f32)(r-SIDE/2)-q[1], room=wide*wide-v*v;
            for(int c=0;c<SIDE && room>0.f;c++){
                const f32 u=24.f*(f32)(c-SIDE/2)-q[0];
                if(u*u<room && q[2]>near[r][c])near[r][c]=q[2];
            }
        }
    }
    for(int r=0;r<SIDE;r++)for(int c=0;c<SIDE;c++)if(near[r][c]>0.f)hidden+=worth[r][c]/whole;
    while(sum<=.12f*whole){                                       /* (from the field with the nearest skin on, until an eighth has gone by) */
        f32 *top=NULL,w=0.f;
        for(int r=0;r<SIDE;r++)for(int c=0;c<SIDE;c++)if(worth[r][c]>0.f && near[r][c]>-1.e8f && (!top || near[r][c]>*top)){top=&near[r][c];w=worth[r][c];}
        if(!top)return 0.f;
        deep=*top;sum+=w;*top=-1.e9f;
    }
    mvset_round=mvpose_clamp((hidden-.5f)/.2f,0.f,1.f);                 /* (the fields count a tenth more than the full mesh hides) */
    mvset_round*=mvset_round*(3.f-2.f*mvset_round);
    const f32 by=fminf((deep+20.f)*unit,.8f*far);
    if(by>0.f && mvfx_log()){
        static u32 told[32],tells;
        const u32 call=((set*0x9E3779B1u)^(mv.started<<1)^((u32)mvd.at<<28))|1u;
        int known=0;
        for(int i=0;i<32 && !known;i++)known=told[i]==call;
        if(!known){
            told[tells++&31u]=call;
            colo_log("moves skin: move-%u at %d: %.0f%% of a burst at %.1f %.1f %.1f are under its skin (%d places, each %.0f cm round it): tested %.0f cm, %.1f nearer to the lens; what has a back %.2f of that\n",
                     mv.nat,mvp.last,(double)(100.f*hidden),(double)at[0],(double)at[1],(double)at[2],n,(double)wide,(double)(by/unit),(double)by,(double)mvset_round);
        }
    }
    return fmaxf(by,0.f);
}
/* How much of that goes for what has a back to it (a mesh, a ribbon, a card that lies in the script's space): the far side of a ring round a slim
 * body belongs behind it. Nothing while less than two fifths of the burst is hidden, all of it from three fifths on; of the last one asked for */
f32 colo_move_set_skin_round(void){return mvset_round;}
/* its place, (3) our units a centimetre there: the set's own, or the field's for a place in the field, and (4) how many
 * times longer the rest of the way to the other is here than by the set's own size: a beam needs it (dmxplaces.inc); (5) 1 if
 * it goes along with a joint just now (mvset_led), (6) how far it leans over, (7 to 9) by how much it has gone along, and (10) its measure
 * where it stands by our lens's (mvset_alone) */
f32 colo_move_set_got(u32 axis) { return axis<11 ? mvset_got[axis] : 0.f; }
