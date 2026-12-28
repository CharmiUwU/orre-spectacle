/* When the user's blow lands, when its shot leaves it, and when the move is over.
 *
 * The blow. The games start an attack motion at one tick of the move and strike the target at another,
 * and the time between them is the move's, not the Pokemon's: a third of a second in one, two seconds in the next. Played
 * as it comes, a punch was over long before the target felt it, or came after. Each attack motion of a model names the
 * tick of its own blow (+0x14 of its section, seconds), so a move that touches its target starts and paces the motion for
 * the blow to land on the move's hit. Where the move's own camera has left the user by then, the blow lands as it leaves:
 * the swing is seen whole and the cut goes with it. The motion keeps close to its own speed, and starts a little early for
 * it. Where the user is only in the picture for a moment the motion is begun inside its wind-up (the cross-fade,
 * host/motion_blend.inc, takes the pose there). A move of several blows swings once for each. A blow that presses its
 * target flat (Hammer Arm, Slam) is the hit, though the script has the target flinch only as it comes up again.
 *
 * The shot. Sword's motions begin at the act itself: what is thrown, spat or fired leaves within a few ticks of the script's
 * own cue. XD's take some forty ticks to get there, so every shot was gone before the body did it. The motion's release
 * (the same +0x14) is put on the tick the shot leaves (host/move_times.inc). A long charge holds the wind-up, and a beam
 * holds the pose it is fired in for as long as the script does (its c24 stops the user's motion, and lets it go).
 *
 * The end. A move's authored length runs on after the last thing it shows, up to two seconds on the Pokemon standing there.
 * host/move_times.inc has the last tick each move is seen (its pictures with and without its effects compared) and heard;
 * the move is over a third of a second after that, once the Pokemon have come to rest too, and never later than authored.
 * A colour that still glides then, on a Pokemon in the picture or on the stage, is waited for (mvtime_glides).
 * It also has how many particles still lived unseen from then on: should the effects be made anew and let more of them live
 * there, the move waits for those, and nothing is cut that the table does not know.
 *
 * The blind part. Where one sheet of colour covers all of the picture for half a second and more (Electro Drift's last flash,
 * under which the source's user comes home) nobody can see what goes on, so the move's clock runs five times as fast there.
 *
 * COLO_MOVES_FX_TIMING=0: every motion at its own tick and speed. COLO_MOVES_FX_END=0: every move its authored length. */
typedef struct { u16 nat, seen, heard, leave, hit, held, alive; } MvTime;
typedef struct { u16 nat, from, to; } MvBlind;
enum { MVT_BLOW = 0xffff };     /* (leave) no shot: the user strikes the target itself, whatever the rules call it */
enum { MVT_PRESS = 0x8000 };    /* (hit) the blow presses the target flat then; it only flinches as it comes up again */
#include "move_times.inc"
static const MvTime *mvtime_row(u32 nat)
{
    for(u32 k=0;k<sizeof mvtimes/sizeof *mvtimes;k++)if(mvtimes[k].nat==nat)return mvtimes+k;
    return 0;
}
static u32 g6_any_flags(u32 move);
static f32 mvtime_blow(gptr slots,int section)
{
    const gptr s=slots+0xd0*(u32)section;
    if(!slots || section<1 || section>16 || rd32(s)!=4 || rd32(s+4)!=1)return 0.f;
    const f32 t=60.f*rdf32(s+0x14);
    return isfinite(t) && t>=6.f && t<=200.f ? t : 0.f;
}
/* (the game's own row knows every move it has: the port's lists stop at the seventh generation) */
static int mvtime_touches(u32 nat)
{
    const u32 id=mvfx_game_id(nat);
    return (move_flags(id)&FLAG_CONTACT) || (g6_any_flags(id)&G6O_CONTACT) || (wazaGetStatus(0,id,0xd,0)&0xffu);
}
/* a cry: a status move of this kind keeps the roar */
static int mvtime_cries(u32 nat)
{
    const u32 id=mvfx_game_id(nat);
    return (move_flags(id)&FLAG_SOUND) || (g6_any_flags(id)&G6O_SOUND);
}
/* the user's body, or a good part of it, inside this shot */
static int mvtime_in_shot(const f32 *eye,const f32 *at,f32 fov,const f32 *foot,f32 h,f32 radius)
{
    f32 z[3]={at[0]-eye[0],at[1]-eye[1],at[2]-eye[2]};
    f32 n=sqrtf(z[0]*z[0]+z[1]*z[1]+z[2]*z[2]);
    if(n<.01f)return 0;
    for(int k=0;k<3;k++)z[k]/=n;
    const f32 flat=sqrtf(z[0]*z[0]+z[2]*z[2]);
    if(flat<.001f)return 1;
    const f32 x[3]={-z[2]/flat,0.f,z[0]/flat};
    const f32 y[3]={x[1]*z[2]-x[2]*z[1],x[2]*z[0]-x[0]*z[2],x[0]*z[1]-x[1]*z[0]};
    const f32 v[3]={foot[0]-eye[0],foot[1]+.55f*h-eye[1],foot[2]-eye[2]};
    f32 a=0,b=0,c=0;
    for(int k=0;k<3;k++){a+=v[k]*x[k];b+=v[k]*y[k];c+=v[k]*z[k];}
    if(c<.35f*radius)return 0;
    const f32 tangent=tanf(.5f*fov*.01745329252f);
    return fabsf(a)<c*tangent*1.33f+.25f*radius && fabsf(b)<c*tangent+.25f*h;
}
/* a target as well where only a part of it is, of a body that is as high as four fifths of the picture or higher (a giant, or the lens close to it) */
static int mvtime_sees(const f32 *eye,const f32 *at,f32 fov,const f32 *foot,f32 h,f32 radius)
{
    if(mvtime_in_shot(eye,at,fov,foot,h,radius))return 1;
    f32 n=0,c=0;
    for(int k=0;k<3;k++)n+=(at[k]-eye[k])*(at[k]-eye[k]);
    if(n<1.e-4f)return 0;
    for(int k=0;k<3;k++)c+=(at[k]-eye[k])*(foot[k]+(k==1?.55f*h:0.f)-eye[k]);
    c/=sqrtf(n);
    if(!(c>0.f) || h<1.6f*c*tanf(.5f*fov*.01745329252f))return 0;
    if(c<.35f*radius)return 1;                      /* (the lens at its very skin) */
    const f32 low[3]={foot[0],foot[1]-.3f*h,foot[2]},high[3]={foot[0],foot[1]+.3f*h,foot[2]};
    return mvtime_in_shot(eye,at,fov,low,h,radius) || mvtime_in_shot(eye,at,fov,high,h,radius);
}
/* how far a body is from the middle of the picture, 1 at the picture's edge (four to three): its middle, or with its width r the side that is nearer. 9: behind the lens */
static f32 mvtime_off(const f32 *eye,const f32 *to,f32 fov,const f32 *foot,f32 h,f32 r)
{
    f32 z[3]={to[0]-eye[0],to[1]-eye[1],to[2]-eye[2]};
    const f32 n=sqrtf(z[0]*z[0]+z[1]*z[1]+z[2]*z[2]), v[3]={foot[0]-eye[0],foot[1]+.5f*h-eye[1],foot[2]-eye[2]};
    if(n<.01f)return 9.f;
    for(int k=0;k<3;k++)z[k]/=n;
    const f32 flat=hypotf(z[0],z[2]), t=tanf(.5f*fov*.01745329252f)*(v[0]*z[0]+v[1]*z[1]+v[2]*z[2]);
    if(flat<.01f || t<.01f)return 9.f;
    return fmaxf((fabsf(z[0]*v[2]-z[2]*v[0])/flat-r)/(1.3333f*t),(.85f*fabsf(v[1]*flat-z[1]*(v[0]*z[0]+v[2]*z[2])/flat)-(r>0.f?.5f*h:0.f))/t);
}
/* Two against two, a move on one foe: the other foe in a view of the user in which its target is not to be seen looks like the one it is after (Night Daze, Heavy Slam: he
 * stood right behind the user, with the target outside of the picture; Belch: with the target cut by its edge). Is it so for at least half of the time that he is in the
 * picture, he is out of it (move_doubles.inc, mvd_veil): from the cut, or from before he would come in at its edge, until the next cut or until he has gone out there.
 * No eye: the shot is over at f, its first tick after it. COLO_MOVES_FX_FACES=0: he stays */
static void mvtime_instead(int r,int f,const f32 *eye,const f32 *to,f32 fov,const f32 h[2])
{
    static struct { int from,in[4],n[4]; } shot;       /* (in: since when he is in the picture, and one; n: for how many ticks of that the target is not) */
    const MvcState *state=mvc_state+r;
    if(mvd.wide || mvd.n || mvp.self || !mvd_faces() || mvd_place_of(mvp.a[1].seq)&1)return;      /* (places on the other side are even ones, mvd_place) */
    for(int j=0;j<state->others;j++){
        const gptr seq=state->other[j].seq;
        const f32 *foot=state->other[j].foot, tall=state->other[j].h;
        if(eye && seq!=mvp.a[0].seq && seq!=mvp.a[1].seq && !(mvd_place_of(seq)&1) && mvd_seen(seq,f) && mvtime_off(eye,to,fov,foot,tall,1.1f*state->other[j].r)<1.f){
            f32 off[2];
            for(int w=0;w<2;w++){
                const MvActor *a=mvp.a+w;
                const f32 at[3]={a->feet[0]+a->delta[0],a->feet[1]+a->delta[1],a->feet[2]+a->delta[2]};
                off[w]=mv.hidden[w] || !mvd_seen(a->seq,f)?9.f:mvtime_off(eye,to,fov,at,h[w],.3f*h[w]);
            }
            if(!shot.in[j])shot.in[j]=f+1;
            shot.n[j]+=off[0]<.95f && off[1]>.7f && mvtime_off(eye,to,fov,foot,tall,0)<fminf(.8f,off[1]-.25f);      /* (or the picture's edge cuts it, and he stands well inside) */
            continue;
        }
        const int from=shot.in[j]-1;
        if(from>=0 && f-from>=8 && shot.n[j]>=.5f*(f-from) && mvd_veil.n<MVD_VEILS){
            /* (between two cuts he goes and comes while he is outside of the picture) */
            mvd_veil.v[mvd_veil.n].seq=seq;mvd_veil.v[mvd_veil.n].from=from>shot.from?from-2:from;mvd_veil.v[mvd_veil.n++].to=eye?f+2:f;
            if(mvfx_log())colo_log("moves doubles: move-%u %08x would be in the user's picture from %d to %d instead of the target (%d ticks): it is out of it\n",mv.nat,seq,from,f,shot.n[j]);
        }
        shot.in[j]=shot.n[j]=0;
    }
    if(!eye){memset(&shot,0,sizeof shot);shot.from=f;}
}

/* ---- the plan of one run, made on its first tick ---- */
enum { MVT_TICKS = 900, MVT_SWINGS = 10, MVT_REST = 20 };   /* (MVT_REST: ticks from the last thing seen to the end) */
/* one motion of the user: it starts at `start` with `skip` ticks of it already done, and is at `blow` when the move is at
 * `lands`; with `hold` it waits at the end of its wind-up for as long as there is time to spare, and until `rest` it stays
 * as it was when it let go */
typedef struct { int start,lands; f32 skip,blow,wind; u8 which,hold; int rest; } MvSwing;
static struct {
    int over,from,hit,press;        /* the move is over; the tick from which it can be; the tick it strikes, before the flinch */
    int ahead;                      /* its clock is so many ticks ahead of the time since it began (mvtime_hurry) */
    int waited;                     /* its script has waited for the end */
    int late,soon;                  /* the strike waits for the picture of the one it strikes until then; the tick it had (mvtime_late) */
    int part;                       /* one part of a script (host/move_blows.inc) */
    int back;                       /* whoever was away at its end is back (mvtime_back) */
    u32 alive;                      /* it is over with no more particles than this */
    int n,at,last;                  /* the user's motions, and the next of them; the last tick played */
    MvSwing s[MVT_SWINGS];
    const MvSwing *now;             /* the one that is on its way to its blow */
    gptr model;
    f32 own,fast;
} mve;
/* the move once through with nothing drawn: its own cues, hides and camera */
static struct {
    int last;
    u8 in[2][MVT_TICKS+1];          /* the user, the target: in the picture */
    u8 there[MVT_TICKS+1];          /* the target, as it is drawn: two against two have their own rows of who is away (mvd_hide) */
    u8 moves[MVT_TICKS+1];          /* one of them is on its way somewhere, in the picture */
    u8 cut[MVT_TICKS+1];            /* another shot starts */
    int goes;                       /* the user sets out from its place */
    u16 seen[MVT_TICKS+2];          /* for how many of the ticks before this one the user is in the picture */
    u8 shot[MVT_TICKS+1];           /* it has a picture of its own then, */
    f32 eye[MVT_TICKS+1][3];        /* and from where; */
    f32 way[3];                     /* which way the first of them looks */
} mvq;
/* where the lens of this move is going to be at a tick, as that run through had it (0: not its own picture then) */
static int mvtime_lens(int f,f32 eye[3])
{
    if(mv.r<0 || f<0 || f>mvq.last || !mvq.shot[f])return 0;
    memcpy(eye,mvq.eye[f],12);
    return 1;
}
static int mvd_cut(int f) { return f>0 && f<=mvq.last && mvq.cut[f]; }     /* (move_doubles.inc) one of our shots begins at that tick */

static int mvb_over(int f);      /* (host/move_blows.inc: moves that strike several times) */
static int mvb_from(void);
static void mvtime_new(void)        /* (colo_moves_fx_start: a run has begun) */
{
    const MvTime *row=dmh_off("COLO_MOVES_FX_TIMING")?0:mvtime_row(mv.nat);
    memset(&mve,0,sizeof mve);
    mve.hit=mv.hit;mve.from=mv.frames;mve.last=-1;mve.alive=0xffffffffu;
    const int struck=row?row->hit&~MVT_PRESS:0;
    if(struck && struck<mv.frames){
        mve.hit=struck;mve.press=row->hit!=struck;
        if(mv.tkind && !mve.press)mv.tfr=struck;
    }
    if(mv.source==3){               /* (Ultra Sun's have no actors here: the table has their reactions in it) */
        row=dmh_off("COLO_MOVES_FX_END")?0:mvtime_row(mv.nat);
        if(row && row->seen){
            const int end=row->seen+MVT_REST>row->heard?row->seen+MVT_REST:row->heard;
            if(end<mve.from)mve.from=end;
            if(mve.hit>=(int)mv.frames-3){if(mve.hit>mve.from)mve.hit=mve.from;}
            else if(mve.from<mve.hit+MVT_REST)mve.from=mve.hit+MVT_REST;
        }
    }
}
static int mvtime_ends(void) { return mve.from; }                /* the tick from which the move can be over (host/move_camera_play.inc) */
static int mvtime_hit(void) { return mve.hit-mve.ahead; }
/* the tick the user's blow is for: the target's flinch, or the blow that lays it flat before that */
static int mvtime_strikes(void) { return mve.press?mve.hit:mv.tfr<mv.frames?mv.tfr:mv.hit; }
static void mvtime_waited(void) { mve.waited=1; }
/* (host/move_motion.inc) the tick from which the target feels the blow that is due at `contact`; and is what the script has it feel at t out of the
 * picture, while the strike waits for that? */
static int mvtime_felt(int contact) { return mve.late>contact?mve.late:contact; }
static int mvtime_unseen(int t) { return t<mve.late && t>=0 && t<=mvq.last && !mvq.there[t]; }
/* A use whose run is over before the length it was authored with. What comes within that length belongs to it still, as it
 * did while the key played on: 1 the same strike, 2 a further one. A script that waited for the end is past all that. */
static int mvtime_later(u32 hit_index)
{
    if(!mve.over || mve.waited || g8d_now()-mv.started+(u32)mve.ahead>=mv.frames)return 0;
    if(hit_index<=mv.hit_index)return 1;
    mv.hit_index=hit_index;
    return 2;
}
static int mvtime_back(void)
{
    if(mve.back || (!mv.hidden[0] && !mv.hidden[1]))return 0;
    mve.back=1;
    mvfx_show_all();
    return 1;
}
static int mvtime_brings(void) { return mve.back; }     /* (move_doubles.inc) mvtime_back has brought its two back: this tick, while the camera is still ours */
static int mvtime_over(s32 f)
{
    f+=mve.ahead;
    const int blow=mvb_over(f);
    if(blow>=0)return blow;
    /* (whoever is still away then comes back a tick before the view does: what is drawn follows that mark a tick later, and
     * the battle's own shot would show an empty place first) */
    if(f>=(s32)mv.frames)return !mvtime_back();
    if(mve.over)return 1;
    if(f<mve.from || (mvp.alive && mv.tgt_done && f<mvp.a[1].hit+28))return 0;
    const u32 live=mv.r>=0?dxh_rw(mv.r,DX_W_LIVE):0u;
    if(live>mve.alive || mvtime_back())return 0;
    mve.over=1;
    if(mvfx_log())colo_log("moves time: move-%u over at %d of %u (%u particles)\n",mv.nat,f,mv.frames,live);
    return 1;
}

/* The tick the move is at. There is nothing to be seen while one even sheet covers all of the picture: four ticks more go by
 * with each there. (Its sound goes on in its own time.) */
static s32 mvtime_hurry(s32 f)
{
    f+=mve.ahead;
    if(!dmh_off("COLO_MOVES_FX_END"))
        for(u32 k=0;k<sizeof mvblinds/sizeof *mvblinds;k++){
            const MvBlind *b=mvblinds+k;
            if(b->nat!=mv.nat || f<b->from || f>=b->to)continue;
            const int more=b->to-f<4?b->to-f:4;
            colo_dmxfx_step((u32)more);
            if(mvfx_log() && !mve.ahead)colo_log("moves time: move-%u hurries from %d to %d\n",mv.nat,f,b->to);
            mve.ahead+=more;f+=more;
        }
    return f;
}

/* Two against two (move_doubles.inc, mvd_veil), shot by shot: how much of each body that the view is about has one of the others before
 * it. Nine points of a body, at three heights, against the other as he is drawn (gen8_dmxcam.inc, dc_through); who is outside the picture
 * counts as free. No eye: the shot is over at f, its first tick after it. A giant is not asked here: he is measured by his skin, and only out of the way where the lens
 * finds none past him (host/move_camera_giant.inc, mgv_veils). */
static void mvtime_veil(int r,int f,const f32 *eye,const f32 *to,f32 fov,const f32 h[2],const f32 radius[2])
{
    static struct { int from; f32 hid[4][2+MVD_MORE]; } shot;
    const MvcState *state=mvc_state+r;
    static DcBody drawn[DC_BODIES];
    static int bodies;
    if(!eye && !f)bodies=dc_bodies(drawn);
    if(!eye){
        for(int j=0;j<state->others;j++){
            f32 most=0;
            for(int w=0;w<2+MVD_MORE;w++)most=fmaxf(most,shot.hid[j][w]);
            /* (a lens that flies past him cuts every tick, by this count: there he stays) */
            const int out=most>=.5f*(f-shot.from) && f-shot.from>=8 && mvd_veil.n<MVD_VEILS;
            if(most>.2f*(f-shot.from) && f>shot.from && mvfx_log())colo_log("moves doubles: move-%u %08x stands before the view of %d to %d (%.0f%%)%s\n",
                mv.nat,state->other[j].seq,shot.from,f,(double)(100.f*most/(f-shot.from)),out?": it is out of it":"");
            if(!out)continue;
            mvd_veil.v[mvd_veil.n].seq=state->other[j].seq;mvd_veil.v[mvd_veil.n].from=shot.from;mvd_veil.v[mvd_veil.n++].to=f;
        }
        memset(&shot,0,sizeof shot);shot.from=f;
        return;
    }
    struct { f32 foot[3],h,r; int there; } b[2+MVD_MORE];
    memset(b,0,sizeof b);
    for(int w=0;w<2+mvd.n;w++){
        const MvActor *a=w<2?&mvp.a[w]:&mvd.more[w-2].a;
        if(w==1 && mvp.self)continue;
        for(int k=0;k<3;k++)b[w].foot[k]=a->feet[k]+(w<2?a->delta[k]:0.f);
        b[w].h=w<2?h[w]:a->height;
        b[w].r=w<2?radius[w]:a->model?mvpose_clamp(colo_model_joint_radius(G(a->model)),.3f*b[w].h,1.5f*b[w].h):.5f*b[w].h;
        b[w].there=!(w<2 && mv.hidden[w]) && mvd_seen(a->seq,f) && b[w].h>0.f && mvtime_in_shot(eye,to,fov,b[w].foot,b[w].h,b[w].r);
    }
    const int of=state->prev.subject;
    for(int j=0;j<state->others;j++){
        const gptr seq=state->other[j].seq;
        int part=seq==mvp.a[0].seq || seq==mvp.a[1].seq;
        for(int k=0;k<mvd.n;k++)part|=mvd.more[k].a.seq==seq;
        if(part || !mvd_seen(seq,f))continue;
        if(mgv_giant(seq))continue;
        const DcBody *he=0;
        for(int k=0;k<bodies;k++)if(drawn[k].seq==seq)he=drawn+k;
        if(!he)continue;
        for(int w=0;w<2+mvd.n;w++){
            if(!b[w].there || ((of==0 || of==1) && b[of].there && w!=of))continue;
            const f32 dx=b[w].foot[0]-eye[0], dz=b[w].foot[2]-eye[2], far=hypotf(dx,dz), half=.5f*fminf(b[w].r,.6f*b[w].h);
            if(far<1.f)continue;
            int n=0;
            for(int i=0;i<9;i++){
                const f32 aside=(i%3-1)*half/far, p[3]={eye[0]+dx-aside*dz,b[w].foot[1]+(.2f+.3f*(i/3))*b[w].h,eye[2]+dz+aside*dx};
                n+=dc_through(he,eye,p,.8f);
            }
            shot.hid[j][w]+=n/9.f;
        }
    }
}
static int mvtime_out(gptr seq,int from,int to)
{
    if(mvd_veil.n>=MVD_VEILS)return 0;
    if(mvfx_log())colo_log("moves doubles: move-%u %08x stands in the way from %d to %d, a giant: he is out of it\n",mv.nat,seq,from,to);
    mvd_veil.v[mvd_veil.n].seq=seq;mvd_veil.v[mvd_veil.n].from=from;mvd_veil.v[mvd_veil.n++].to=to;
    return 1;
}
static void mvtime_through(int r,DxhRun *x,const f32 *feet,int once_more)
{
    static u8 pose[sizeof mvp];
    static MvcState camera;
    const gptr hidden[2]={mv.hidden[0],mv.hidden[1]};
    const int cam=x->cam, last=mv.frames<MVT_TICKS?mv.frames:MVT_TICKS;
    const int out=mvd_veil.n;
    int plays=1;
    mvc_ever.any=mvc_ever.looked=0;
anew:
    memcpy(pose,&mvp,sizeof mvp);camera=mvc_state[r];
    memset(&mvq,0,sizeof mvq);mvq.last=last;mvq.goes=last+1;
    f32 h[2],radius[2],was[2][9],eye0[3]={0},way0[3]={0};
    int shot0=0,step0[2]={0,0};
    for(int w=0;w<2;w++){
        h[w]=mvp.a[w].height;
        radius[w]=mvp.a[w].model?mvpose_clamp(colo_model_joint_radius(G(mvp.a[w].model)),.3f*h[w],1.5f*h[w]):.5f*h[w];
    }
    const int other=mvp.self?0:1;
    u32 at_cue=mvp.first;
    const u8 *hide[32];
    int hides=0;
    const int veils=mvd.on && mvp.hide && !once_more && !dmh_off("COLO_MOVES_FX_VEILS");
    for(u32 i=0;i<mvt.hides && hides<32;i++)
        if(dxh_be16(mvt.hide+8*i)==mv.nat && mvt.hide[8*i+4]<2)hide[hides++]=mvt.hide+8*i;
    for(int f=0;f<=last;f++){
        for(;at_cue<mvp.stop && mvcues[at_cue].start<=f;at_cue++)       /* (its places, sizes and turns; no motions) */
            if(mvcues[at_cue].cmd<18)mvpose_event(mvcues+at_cue);
        for(int w=0;w<2;w++){
            MvActor *a=&mvp.a[w];
            mvpose_track(a->track,f,a->delta);mvpose_track(a->track+1,f,a->scale);mvpose_track(a->track+2,f,a->angle);
        }
        if(mvq.goes>f && mvpose_len(mvp.a[0].delta)>.03f*mvp.gap)mvq.goes=f;
        for(int i=0;i<hides;i++)if((s16)dxh_be16(hide[i]+2)==f)mv.hidden[hide[i][4]]=hide[i][5]?0:mvp.a[hide[i][4]].seq;
        mvp.last=f;
        f32 eye[3],to[3],fov;
        const int shot=mvfx_camera(x,f,feet,h[0],mvp.a[other].feet,h[other],mvp.unit,eye,to,&fov);
        if((mvq.shot[f]=shot!=0))memcpy(mvq.eye[f],eye,12);
        for(int w=0;w<=other;w++){
            f32 foot[3],now[9];
            for(int k=0;k<3;k++){
                foot[k]=mvp.a[w].feet[k]+mvp.a[w].delta[k];
                now[k]=mvp.a[w].delta[k]/h[w];now[3+k]=mvp.a[w].scale[k];now[6+k]=mvp.a[w].angle[k]*.01745f;
            }
            const int inside=!shot || mvtime_in_shot(eye,to,fov,foot,h[w],radius[w]);
            mvq.in[w][f]=!mv.hidden[w] && inside;
            if(w)mvq.there[f]=(mvd.on && mvd.script ? mvd_shown(MVD_TARGET,mvd_place_of(mvp.a[1].seq),f) : !mv.hidden[1]) &&
                (inside || mvtime_sees(eye,to,fov,foot,h[1]*mvp.a[1].scale[1],radius[1]));
            if(!w)mvq.seen[f+1]=mvq.seen[f]+mvq.in[w][f];
            f32 most=0;
            if(f)for(int k=0;k<9;k++)most=fmaxf(most,fabsf(now[k]-was[w][k]));
            /* (a jump of a single tick is no way there: the source sets the scene anew) */
            const int step=most>.004f && most<1.2f;
            if(mvq.in[w][f] && step && step0[w])mvq.moves[f]=1;
            step0[w]=step;
            memcpy(was[w],now,sizeof now);
        }
        if(shot){
            f32 way[3],n=0,turn=0,step=0;
            for(int k=0;k<3;k++){way[k]=to[k]-eye[k];n+=way[k]*way[k];}
            n=n>1.e-6f?1.f/sqrtf(n):0.f;
            for(int k=0;k<3;k++){way[k]*=n;turn+=way[k]*way0[k];step+=(eye[k]-eye0[k])*(eye[k]-eye0[k]);}
            if(f && (!shot0 || turn<.94f || step>.02f*mvp.gap*mvp.gap))mvq.cut[f]=1;
            if(f==mvb_from())memcpy(mvq.way,way,sizeof way);
            memcpy(eye0,eye,sizeof eye0);memcpy(way0,way,sizeof way0);
        } else if(shot0)mvq.cut[f]=1;
        if(veils && (!f || !shot || mvq.cut[f])){mvtime_veil(r,f,0,0,0,h,radius);mvtime_instead(r,f,0,0,0,h);}
        if(veils && shot){mvtime_veil(r,f,eye,to,fov,h,radius);mvtime_instead(r,f,eye,to,fov,h);}
        shot0=shot;
    }
    if(veils){mvtime_veil(r,last+1,0,0,0,h,radius);mvtime_instead(r,last+1,0,0,0,h);}
    for(u32 i=mvp.first;i<mvp.stop;i++){
        const MvCue *q=mvcues+i;
        if(q->cmd==32 && !(q->who && mvp.self))for(int f=q->start;f<=q->end && f<=last;f++)if(mvq.in[q->who?1:0][f])mvq.moves[f]=1;
    }
    memcpy(&mvp,pose,sizeof mvp);mvc_state[r]=camera;
    mv.hidden[0]=hidden[0];mv.hidden[1]=hidden[1];x->cam=cam;
    /* (shots that are no good by the rules of the walls, and which of these are no better without them) */
    if(plays++<3 && mvc_keeps_again(mvc_state+r)){
        mvd_veil.n=out;
        goto anew;
    }
}

/* the section mvpose_play takes, and the tick of its blow or release */
static int mvtime_section(gptr slots,int which)
{
    const int sec=mvfx_varied(slots,which,mv.nat);
    if(!slots || sec<1 || sec>16)return 0;
    return rd32(slots+0xd0*(u32)sec+4) ? sec : sec<3 && rd32(slots+0xd0*(u32)(3-sec)+4) ? 3-sec : 0;
}
static f32 mvtime_wind(gptr slots,int section,f32 blow)
{
    const f32 t=section?60.f*rdf32(slots+0xd0*(u32)section+0x10):0.f;
    return isfinite(t) && t>=8.f && t<=blow-5.f ? t : blow-12.f;
}

/* Every tick a blow could land on, at every speed it could have: best is a swing that is seen, lands on the hit and moves
 * as the game made it. A swing out of sight costs most, and speed soon does (a fifth more is hardly seen, half more is a
 * hurry); ten ticks before the hit cost as much as starting twenty before the move's own cue. `most` ticks of the motion
 * may be left out at its start, at a price: only where nothing of the swing would be seen otherwise. */
static f32 mvtime_best(f32 blow,int contact,int launch,int soonest,f32 most,MvSwing *o,f32 *seen)
{
    const int last=contact+2<mvq.last?contact+2:mvq.last;
    f32 best=-99.f;
    for(int k=0;k<=16;k++)for(f32 skip=0.f;skip<=most;skip+=4.f){
        const f32 speed=.85f+.05f*k, quick=logf(speed);              /* .85 to 1.65 */
        const f32 price=.1f*fabsf(quick)+1.6f*quick*quick+.007f*skip+(skip>0.f?.03f:0.f);
        const int length=(int)((blow-skip)/speed+.5f);
        if(length<1)continue;
        for(int t=soonest+length>4?soonest+length:4;t<=contact && t<=last;t++){
            const int from=t-length, a=t-26>from?t-26:from, b=t+2<last?t+2:last;
            const f32 share=(f32)(mvq.seen[b+1]-mvq.seen[a])/(b+1-a);
            const f32 value=share-.004f*(contact-t)-.002f*(from<launch?launch-from:0)-price;
            if(value>best+1.e-4f){best=value;*seen=share;o->start=from;o->lands=t;o->skip=skip;}
        }
    }
    return best;
}
static void mvtime_add(const MvSwing *s) { if(mve.n<MVT_SWINGS)mve.s[mve.n++]=*s; }
/* the first tick from `from` on at which the user lets go of what it shoots, by its motions as they are set (move_motion.inc, mvset_led); -1: it has */
static int mvtime_release(int from)
{
    int at=-1;
    for(int i=0;i<mve.n;i++)if(mve.s[i].blow>0.f && mve.s[i].lands>=from && (at<0 || mve.s[i].lands<at))at=mve.s[i].lands;
    if(mve.n)return at;
    const MvTime *row=mvtime_row(mv.nat);
    const int leave=row && row->leave && row->leave!=MVT_BLOW ? row->leave : (int)mvp.launch;
    return leave>=from ? leave : -1;
}
static void mvtime_ours(void)       /* the user's motions are planned here: none of the script's later cues starts another */
{
#ifdef MV_TOUCH                     /* (the move_motion.inc that plays those for every source, not for Scarlet's alone) */
    mvp.opening=0x7fffffffu;
#endif
}

/* the user goes to its target itself (Sword's c2 and c3, Scarlet's SetTranslation) */
static int mvtime_goes(int contact)
{
    for(u32 i=mvp.first;i<mvp.stop;i++){
        const MvCue *q=mvcues+i;
        if((q->cmd==2 || q->cmd==3) && !q->who && q->ref && q->start<contact)return 1;
    }
    return 0;
}
/* The user's own motions before `until`, as the script starts them. A move that gathers itself, cries out or swings once
 * first and acts with a second motion (Sword's 31 and 32, 30; Scarlet's 4 and 10) plays both: `cry` is the tick of the first,
 * -1 if there is none, `as` which of XD's it is. `again` is the tick of the last, -1 if there is but one, `number` the script's
 * name for it. */
typedef struct { int cry,as,again,number; } MvOwn;
static MvOwn mvtime_own(int until)
{
    MvOwn o={-1,2,-1,0};
    int first=-1,number=0;
    for(u32 i=mvp.first;i<mvp.stop;i++){
        const MvCue *q=mvcues+i;
        if((q->cmd!=23 && q->cmd!=18) || q->who || q->start>=until)continue;
        if(first<0 || q->start<first){first=q->start;number=(int)q->xyz[0];}
        if(q->start>o.again){o.again=q->start;o.number=(int)q->xyz[0];}
    }
    if(o.again<=first)o.again=-1;
    else if(mv.source==4 ? number==4 || number==10 : number>=30 && number<=32)o.cry=first;
    if(mv.source!=4 && number==30)o.as=0;
    return o;
}
static void mvtime_cries_first(int at,int until,int which)
{
    const MvSwing s={at,at,0.f,0.f,0.f,(u8)which,0,0};
    if(at>=0 && until>=at+40)mvtime_add(&s);
}
/* the swing that is seen best, for a blow or a release due at `due` */
static MvSwing mvtime_swing(int which,f32 blow,f32 wind,int due,f32 *seen)
{
    const int launch=(int)mvp.launch, begun=mvb_from(), soonest=launch>begun+24?launch-24:begun;
    MvSwing s={launch,due,0.f,blow,wind,(u8)which,0,0};
    *seen=0.f;
    f32 best=mvtime_best(blow,due,launch,soonest,0.f,&s,seen);
    if(best<-90.f){                               /* no room at any of these: from the first tick, as quick as it takes */
        const f32 rate=fminf(2.4f,blow/fmaxf(1.f,(f32)(due-soonest)));
        s.start=soonest;s.lands=soonest+(int)(blow/rate+.5f);*seen=0.f;
        best=-.1f*logf(rate)-1.6f*logf(rate)*logf(rate)-.004f*abs(due-s.lands);
    }
    if(*seen<.6f){                                /* out of the picture: from any tick, and inside the wind-up */
        MvSwing b=s;f32 share=0.f;
        if(mvtime_best(blow,due,launch,begun,.62f*blow,&b,&share)>best+.1f){s=b;*seen=share;}
    }
    return s;
}
static void mvtime_blows(int which,f32 blow,f32 wind)
{
    const int contact=mvtime_strikes(), launch=(int)mvp.launch;
    if(contact<4)return;
    mvp.touches=1;mvp.strike=blow;
    const MvOwn own=mvtime_own(contact);
    /* the move plays the motion again for its blow: paced there (mvpose_step), which takes a hammer's swing (5) for a shot */
    if(mv.source==4 && own.again>launch && own.number!=5){
        mvp.pace=0.f;
        if(own.cry>=0)mvtime_cries_first(launch,own.again,own.as);
        return;
    }
    f32 seen;
    const MvSwing s=mvtime_swing(which,blow,wind,contact,&seen);
    mvtime_ours();
    /* several blows: Sword's one timeline for all of a move's strikes names the target's reaction to each */
    int strike[MVT_SWINGS],n=0;
    strike[n++]=s.lands;
    if((mv.flags&4u) && mv.source!=4 && mv.source!=5){
        int before=mve.press?mv.tfr:contact;
        for(u32 i=mvp.first;i<mvp.stop && n<MVT_SWINGS;i++){
            const MvCue *q=mvcues+i;
            if(q->cmd==18 && q->who && q->start>=before+20){strike[n++]=q->start;before=q->start;}
        }
    }
    mvtime_cries_first(own.cry,s.start,own.as);
    mvtime_add(&s);
    for(int i=1;i<n;i++){
        const int room=strike[i]-strike[i-1]-5;   /* (what is left of the blow before it is cut short) */
        MvSwing b={strike[i]-(int)(blow+.5f),strike[i],0.f,blow,wind,(u8)which,0,0};
        if(room<blow){
            const f32 speed=mvpose_clamp(blow/fmaxf(1.f,(f32)room),1.f,1.25f);
            b.start=strike[i]-room;b.skip=fmaxf(0.f,blow-speed*room);
        }
        mvtime_add(&b);
    }
    if(mvfx_log())colo_log("moves time: move-%u launch %d hit %d; blow at tick %.0f of its motion: starts %d, speed %.2f, lands %d (in shot %.2f), %.0f left out, %d blows; the user is %s the picture at the hit\n",
        mv.nat,launch,contact,(double)blow,s.start,(double)((blow-s.skip)/fmaxf(1.f,(f32)(s.lands-s.start))),s.lands,(double)seen,(double)s.skip,n,contact<=mvq.last && mvq.in[0][contact]?"in":"out of");
}
/* a motion that starts at `launch` by the script and is due at `lands`, `first` the earliest it may start */
static MvSwing mvtime_due(int launch,int lands,int first,f32 blow,f32 wind,int which)
{
    MvSwing s={lands-(int)(blow+.5f),lands,0.f,blow,wind,(u8)which,0,0};
    if(s.start<first){                            /* no time for all of the wind-up: a little quicker, and begun inside it */
        f32 best=-99.f;
        s.start=first;
        if(s.lands<first+8)s.lands=first+8;
        for(int k=0;k<=13;k++){
            const f32 speed=1.f+.05f*k, skip=fmaxf(0.f,blow-speed*(s.lands-first)), quick=logf(speed);
            const f32 value=-.1f*quick-1.6f*quick*quick-.007f*skip;
            if(value>best){best=value;s.skip=skip;}
        }
    } else if(launch<s.start-8){                  /* it gathers first */
        const int wait=s.start-launch;
        s.start-=wait<75?wait:75;s.hold=1;
    }
    return s;
}
static void mvtime_shot(int which,f32 blow,f32 wind,int leave,int held)
{
    const int launch=(int)mvp.launch;
    for(u32 i=mvp.first;i<mvp.stop;i++){          /* (Scarlet shoots with a motion of its own) */
        const MvCue *q=mvcues+i;
        if(q->cmd==23 && mv.source==4 && !q->who && q->start>launch && q->start<leave)return;
    }
    const MvOwn own=mvtime_own(leave+1);
    const int at=launch+(int)(blow+.5f), cry=own.cry, gone=leave<=mvq.last && !mvq.in[0][leave];
    f32 seen=1.f;
    MvSwing s;
    if(gone)s=mvtime_swing(which,blow,wind,leave,&seen);       /* the camera has left it by then: as a blow */
    else {
        if(at>=leave-5 && at<=leave+5 && held<leave+12 && cry<0)return;  /* it does as it comes */
        s=mvtime_due(cry<0?launch:leave,leave,mvb_from(),blow,wind,which);
        if(held>=s.lands+12)s.rest=held;
    }
    mvtime_ours();
    mvtime_cries_first(cry,s.start,own.as);
    mvtime_add(&s);
    if(mvfx_log())colo_log("moves time: move-%u launch %d, shot leaves at %d; release at tick %.0f of its motion: starts %d, lands %d (in shot %.2f), %.0f left out%s, stays until %d\n",
        mv.nat,launch,leave,(double)blow,s.start,s.lands,(double)seen,(double)s.skip,s.hold?", holds its wind-up":"",s.rest);
}
/* The last tick at which a colour still comes or goes: on one of the two in the picture (the script's commands 28 to 30), or on
 * the stage and before all of the picture (the key's screen commands, as dmxmodel.inc's dm_screen has them: 197 and 196 a sheet,
 * 333, 332 and 341 the stage). One that only stays, or is gone at once, is nothing to wait for. */
static int mvtime_glides(int from)
{
    const int r=mv.r>=0 && mv.r<DX_RUNS?mv.r:0;
    int last=0;
    for(int w=0;w<=(mvp.self?0:1);w++){
        MvTone was,now;
        mvtone_now(w,from,&was);
        for(int f=from+1;f<=mvq.last;f++){
            f32 most=0;
            mvtone_now(w,f,&now);
            for(int k=0;k<3;k++){
                most=fmaxf(most,fmaxf(fabsf(now.mul[k]-was.mul[k]),fabsf(now.add[k]-was.add[k])));
                most=fmaxf(most,fabsf(now.rim[k]*now.rim[3]-was.rim[k]*was.rim[3]));
            }
            if(most>.002f && mvq.in[w][f] && f>last)last=f;
            was=now;
        }
    }
    const gptr key=dmh.on && rd32(dmh.stage+4*(u32)(DMH_WORDS*r+DMH_ON))?rd32(dmh.stage+4*(u32)(DMH_WORDS*r+DMH_KEY)):0;
    if(!key)return last;
    const u32 n=rd32(key+0x28),at=rd32(key+0x2c),tsize=dxh_rw(r,DX_W_TSIZE);
    f32 is[3][4]={{0}};                           /* the sheet, the stage's colour, what is taken off the stage's own */
    for(u32 i=0;i<n;i++){
        const gptr ev=dmh.low+at+0x20*i;
        const int a=(s16)rd16(ev),b=(s16)rd16(ev+2),cmd=rd16(ev+4);
        if((rd8(ev+6) && rd8(ev+6)!=tsize) || (cmd!=197 && cmd!=196 && cmd!=333 && cmd!=332 && cmd!=341))continue;
        const int times=cmd==333 && rd8(ev+8), what=cmd==197 || cmd==196?0:times?2:1;
        const f32 k=cmd==196 || cmd==341 || (cmd==332 && !rd8(ev+10))?0.f:rdf32(ev+0x18);
        f32 to[4],most=0;
        for(int j=0;j<3;j++)to[j]=times?1.f-mvpose_clamp(rdf32(ev+0xc+4*(u32)j)/.3f+1.f-k,0.f,1.f):k*rdf32(ev+0xc+4*(u32)j);
        to[3]=times?0.f:k;
        for(int j=0;j<4;j++){most=fmaxf(most,fabsf(to[j]-is[what][j]));is[what][j]=to[j];}
        if(b>a && most>.02f && b>last)last=b;
    }
    return last;
}
/* ---- the strike waits for the picture of the one it strikes ----
 * A few scripts strike while the one who is struck is out of the picture: Dragon Pulse's target feels it at 107, but the view stays with the user,
 * who goes on shooting, until 130. Sword lowers the HP bar by a command of its own, much later (185: at 220 there). Ours falls with the blow: it had
 * come to its end before the beam came to anybody. So the strike (the bar, the thud, the blink, the flinch) waits until the target has come into the
 * picture to stay, and for the script's own blow on it: at once if a set of effects burns on it by then, else as the first of them begins or
 * the next command hurts it (Blast Burn's pillars). Where neither comes, the scene has no blow to show (Misty Explosion: the two are back when all is
 * over), and the strike stays where it was. So does the user's own blow, which is planned before, and every view (mv.hit).
 * A blow that presses its target flat is seen as it comes down, hammer or tail and the burst on the very place; it is only the flat body that the
 * script leaves out of that picture (Wood Hammer, Slam, Dragon Hammer). Sword's own bar falls there too, for the two hammers (at 120, the body away
 * from 100 to 142; at 72, away from 50 to 86): no wait for these. A part of a script (host/move_blows.inc) has its target in the picture.
 * COLO_MOVES_FX_LATE=0: as before */
enum { MVT_STAYS = 12 };        /* (ticks in the picture: most of the bar's fall) */
/* the sets of effects on the target: f if one of them is there and stays as long, else the tick at which the next begins (-1: none does) */
static int mvtime_burns(int r,int f)
{
    const gptr key=dxh_rw(r,DX_W_PLACE),base=dxh_rw(r,DX_W_PLACE_BASE);
    if(!key || !base)return -1;
    const u8 *k=(const u8*)G(key),*b=(const u8*)G(base),*e=b+dxh_be32(k+0x24);
    const u32 n=dxh_be32(k+0x20),size=dxh_rw(r,DX_W_TSIZE);
    int next=-1;
    for(u32 i=0;i<n && i<256;i++,e+=0x50){
        const int from=(s16)dxh_be16(e+0x30),to=(s16)dxh_be16(e+0x32);
        int on=0;
        for(u32 j=0;j<e[0x38] && !on;j++){const u8 *track=b+dxh_be32(e+0x3c)+0x1c*j;on=track[4]==5 && track[6]==1;}
        if(!on || to<=from || (e[0x36] && e[0x36]!=size))continue;
        if(from<=f && to>=f+MVT_STAYS)return f;
        if(from>f && (next<0 || from<next))next=from;
    }
    return next;
}
static void mvtime_late(int r)
{
    const int hit=mve.hit,last=mvq.last<(int)mv.frames-1?mvq.last:(int)mv.frames-1;
    if(mve.part || mve.press || !mv.tkind || mvp.self || mvp.status || hit>=(int)mv.frames-3 || dmh_off("COLO_MOVES_FX_LATE"))return;
    int f=hit,n=0;
    while(f<=last && f<=hit+MVT_STAYS && mvq.there[f])f++;
    if(f>last || f>hit+MVT_STAYS)return;
    const int gone=f;
    for(f=hit;f<=last && n<MVT_STAYS;f++)n=mvq.there[f]?n+1:0;
    if(n<MVT_STAYS)return;                          /* (it is not seen again) */
    const int seen=f-n;
    if(gone>hit && seen-gone<=MVT_STAYS)return;     /* (there at the blow, and the lens only goes by it: Submission) */
    f=seen;
    if((n=mvtime_burns(r,f))!=f){
        for(u32 i=mvp.first;i<mvp.stop;i++)
            if(mvcues[i].cmd==18 && mvcues[i].who && mvcues[i].start>=f && (n<0 || mvcues[i].start<n))n=mvcues[i].start;
        f=n;
    }
    if(f<0 || f>last || !mvq.there[f])return;
    mve.soon=hit;mve.late=mve.hit=f;
    if(mvfx_log())colo_log("moves time: move-%u strikes at %d, not at %d: its target is in the picture from %d\n",mv.nat,f,hit,seen);
}
/* the last thing seen, and a moment more; a cut that would show nothing new ends the move instead. `lands`: the blow or the
 * climax of the user's motion, where it is not planned here */
static void mvtime_end(const MvTime *row,int lands)
{
    if(!row || !row->seen || dmh_off("COLO_MOVES_FX_END"))return;
    const int contact=mvtime_felt(mv.tfr<mv.frames?mv.tfr:mv.hit);
    int last=row->seen, end=row->seen+MVT_REST;
    #define MVT_SEEN(f,rest) do { const int f_=(f), e_=f_+(rest); if(f_>last)last=f_; if(e_>end)end=e_; } while(0)
    if(row->heard>end)end=row->heard;
    for(int f=0;f<=mvq.last;f++)if(mvq.moves[f])MVT_SEEN(f,12);
    const int glides=mvtime_glides(row->seen);
    if(glides>row->seen)MVT_SEEN(glides,12);
    if(mv.tkind && !mvp.status && !mvp.self){
        MVT_SEEN(contact+8,MVT_REST);
        for(u32 i=mvp.first;i<mvp.stop;i++)
            if(mvcues[i].cmd==18 && mvcues[i].who && mvcues[i].start>=contact)MVT_SEEN(mvcues[i].start+8,MVT_REST);
    }
    for(int i=0;i<mve.n;i++)if(mve.s[i].lands<=mvq.last && mvq.in[0][mve.s[i].lands])MVT_SEEN(mve.s[i].lands+6,MVT_REST);
    if(!mve.n && lands>=0 && lands<=mvq.last && mvq.in[0][lands])MVT_SEEN(lands+6,MVT_REST);
    #undef MVT_SEEN
    /* (a move that strikes nobody has its hit on its last tick: the script goes on when all of it is over) */
    const int struck=mve.hit<(int)mv.frames-3?mve.hit+MVT_REST:0;
    if(end<struck)end=struck;
    int cut=0;
    for(int f=last+6;f<=end && f<=mvq.last && !cut;f++)if(mvq.cut[f] && f>struck)cut=f;
    if(cut)end=cut;
    if(end<mve.from){mve.from=end;mve.alive=row->alive+row->alive/4u+6u;}
    if(mve.hit>mve.from)mve.hit=mve.from;
    if(mvfx_log())colo_log("moves time: move-%u can end at %d of %u: seen until %d, heard until %d, last %d%s\n",
        mv.nat,mve.from,mv.frames,row->seen,row->heard,last,cut?", at the cut":"");
}
/* two against two: from when on the user has to look at its target, and the target at the user (host/move_doubles.inc, mvd_meet) */
static void mvtime_faces(void)
{
    if(!mvd.on || mvp.self)return;
    const int from=mvb_from(), struck=mvtime_felt(mvtime_strikes());
    int battles=from>mvq.last || !mvq.shot[from];           /* the battle's own picture goes on, or ours is hardly another */
    f32 seen[6];
    if(!battles && mvpose_view(seen)){
        f32 way=0.f,turn=0.f;
        for(int k=0;k<3;k++){way+=(seen[k]-mvq.eye[from][k])*(seen[k]-mvq.eye[from][k]);turn-=seen[3+k]*mvq.way[k];}
        battles=way<25.f && turn>.995f;
    }
    int acts=mve.n?mve.s[0].start:mvp.launch<mv.frames?(int)mvp.launch:struck, until=struck;
    for(int i=0;i<mve.n;i++)if(mve.s[i].lands>until)until=mve.s[i].lands;
    if(mvq.goes<acts)acts=mvq.goes;
    mvd_meet(0,from,acts>from?acts:from,until+8,battles && !mvb_again() && !mv.hidden[0]);
    acts=struck-2*MVD_TURNS;
    for(int k=0;k<=mvd.n;k++){
        mvd_turn(k);
        mvd_meet(1,from,acts>from?acts:from,until+8,battles && !mvb_again() && !mv.hidden[1]);
    }
    mvd_turn(0);
}
static void mvtime_plan(int r,DxhRun *x,const f32 *feet)
{
    const MvTime *row=mvtime_row(mv.nat);
    struct timespec began,done;
    if(mvfx_log())clock_gettime(CLOCK_MONOTONIC,&began);
    dxh_w(r,DX_W_TSIZE,mv.tgt && g8d_active(mv.tgt)?62:63);      /* (which camera keys are read) */
    mvtime_through(r,x,feet,0);
    if(mvd.on && mvp.hide && !dmh_off("COLO_MOVES_FX_VEILS") && mgv_once_more(mvtime_out))mvtime_through(r,x,feet,1);
    int lands=-1;
    if(!dmh_off("COLO_MOVES_FX_TIMING") && mvp.enabled && !mvp.idle && mvpose_matches(&mvp.a[0])){     /* (idle: the script keeps it standing) */
        const gptr slots=rd32(mvp.a[0].seq+0x9c);
        const int leave=row?row->leave:0, own=mvp.status?2:mv.ukind==1?0:mv.ukind==2?1:2;
        /* a status move that throws or spits does it with the special motion: its own is a roar */
        const int shot=leave && leave!=MVT_BLOW, which=shot && own==2 && !mvtime_cries(mv.nat)?1:own, sec=mvtime_section(slots,which);
        const f32 blow=sec?mvtime_blow(slots,sec):0.f, wind=blow>0.f?mvtime_wind(slots,sec,blow):0.f;
        const int contact=mvtime_strikes();
        if(blow>0.f){
            if(shot)mvtime_shot(which,blow,wind,leave,row->held);
            else if(!mvp.status && !mvp.self && mv.tkind &&
                    (leave==MVT_BLOW || (mvtime_touches(mv.nat) && (mv.ukind==1 || mvtime_goes(contact)))))
                mvtime_blows(which,blow,wind);
        }
        if(mve.n)mv.user_done=1;                  /* (mvtime_step plays them) */
        else if(mvp.launch<mv.frames)lands=(int)mvp.launch+(blow>0.f?(int)(blow+.5f):42);
    }
    mvtime_late(r);
    mvtime_end(row,lands);
    mvtime_faces();
    if(mvfx_log()){
        clock_gettime(CLOCK_MONOTONIC,&done);
        colo_log("moves time: move-%u planned in %.2f ms\n",mv.nat,1.e3*(double)(done.tv_sec-began.tv_sec)+1.e-6*(double)(done.tv_nsec-began.tv_nsec));
    }
}
/* a planned motion has just started on this model */
static void mvtime_take(const MvSwing *s,gptr model)
{
    extern f32 GSmodelGetAnimRate(gptr model);
    extern void GSmodelSetAnimFrame(gptr model,f32 frame);
    mve.model=model;mve.own=GSmodelGetAnimRate(model);mve.now=0;mve.fast=0.f;
    if(!isfinite(mve.own) || mve.own<=0.f || s->lands<=s->start)return;
    if(s->skip>0.f)GSmodelSetAnimFrame(model,s->skip*mve.own);
    mve.now=s;
}
/* and each tick it is brought to its blow on time, then goes on at its own speed */
static void mvtime_drive(int f)
{
    extern f32 GSmodelGetAnimRate(gptr model);
    extern f32 GSmodelGetAnimFrame(gptr model);
    extern void GSmodelSetAnimRate(gptr model,f32 rate);
    const MvSwing *s=mve.now;
    if(!s)return;
    if(f>=s->lands){
        if(mve.fast>0.f && fabsf(GSmodelGetAnimRate(mve.model)-mve.fast)>=1.e-4f){mve.now=0;return;}     /* (another plays it now) */
        /* a few ticks on, what it lets go with is at its widest: that pose stays */
        mve.fast=f<s->lands+5 || f>=s->rest ? mve.own : .05f*mve.own;
        GSmodelSetAnimRate(mve.model,mve.fast);
        if(f>=s->rest)mve.now=0;
        return;
    }
    const f32 done=GSmodelGetAnimFrame(mve.model)/mve.own, need=s->blow-done, left=(f32)(s->lands-f);
    f32 k=mvpose_clamp(need/left,.5f,2.4f);
    if(s->hold && need<left-.5f)                  /* the wind-up takes its time, then waits */
        k=done<s->wind ? mvpose_clamp((s->wind-done)/fmaxf(1.f,left-(s->blow-s->wind)),.45f,1.f) : .06f;
    mve.fast=mve.own*k;
    GSmodelSetAnimRate(mve.model,mve.fast);
}
/* the user's planned motions (after mvpose_step) */
static void mvtime_step(int f)
{
    const int prev=mve.last;
    mve.last=f;
    if(!mvp.enabled)return;
    /* the target's first start at a move that strikes it much later (mvpose_step takes the reactions from the strike on) */
    const int hit=mve.late?mve.soon:mve.hit;
    if(hit>(int)mv.hit+39 && !mv.tgt_done && !mvp.self && !mvp.status)
        for(u32 i=mvp.first;i<mvp.stop && mvcues[i].start<=f;i++)
            if(mvcues[i].cmd==18 && mvcues[i].who && mvcues[i].start>prev && mvcues[i].start>=mv.hit && f<hit-39 &&
               mvpose_matches(&mvp.a[1]))mvpose_play(mv.tgt,3,"target");
    if(!mve.n || !mvpose_matches(&mvp.a[0]))return;
    for(;mve.at<mve.n && f>=mve.s[mve.at].start;mve.at++){
        const MvSwing *s=mve.s+mve.at;
        mve.now=0;
        if(mvpose_play(mv.user,s->which,"user"))mvtime_take(s,mvp.a[0].model);
    }
    mvtime_drive(f);
    if(mve.now){                                  /* (mvpose_pace_end, should the move end before) */
        const MvSwing *s=mve.now;
        mvp.paced=mve.model;mvp.own=mve.own;mvp.fast=mve.fast;mvp.blow=s->lands>s->rest?s->lands:s->rest;
    }
}

/* ---- Ultra Sun's player (host/xd_zfx.inc) times its actors by a list of its own ----
 * Each entry is 16 bytes: u16 tick, u16, u32 kind (2: a motion), u32 actor, u32 value (1: the attack). The user's first
 * attack is moved to the tick that brings it to its blow or its release when that is due (host/move_times.inc). */
static void mvtime_usum(u8 *actions,u32 n,gptr slots)
{
    const MvTime *row=dmh_off("COLO_MOVES_FX_TIMING")?0:mvtime_row(mv.nat);
    const int which=mv.ukind==1?0:mv.ukind==2?1:2, sec=slots?mvfx_varied(slots,which,mv.nat):0;
    if(!row || !row->leave || row->leave==MVT_BLOW || sec<1 || sec>16 || !rd32(slots+0xd0*(u32)sec+4))return;
    const f32 blow=mvtime_blow(slots,sec);
    if(!(blow>0.f))return;
    for(u32 i=0;i<n;i++){
        u8 *a=actions+16*i;
        if(dxh_be32(a+4)!=2 || dxh_be32(a+8) || dxh_be32(a+12)!=1)continue;
        const int launch=dxh_be16(a);
        /* (not before the user is shown again, where it is hidden first) */
        int first=0;
        for(u32 j=0;j<n;j++){
            const u8 *b=actions+16*j;
            if(dxh_be32(b+4)==1 && !dxh_be32(b+8) && dxh_be32(b+12) && dxh_be16(b)<=launch && dxh_be16(b)>first)first=dxh_be16(b);
        }
        mve.s[0]=mvtime_due(launch,row->leave,first,blow,mvtime_wind(slots,sec,blow),which);
        mve.n=1;
        a[0]=(u8)(mve.s[0].start>>8);a[1]=(u8)mve.s[0].start;
        if(mvfx_log())colo_log("moves time: move-%u launch %d, due at %d; blow at tick %.0f of its motion: starts %d, %.0f left out%s\n",
            mv.nat,launch,row->leave,(double)blow,mve.s[0].start,(double)mve.s[0].skip,mve.s[0].hold?", holds its wind-up":"");
        return;
    }
}
/* its motion has just started: 1 if it is one of ours */
static int mvtime_usum_starts(int start,gptr model)
{
    if(!mve.n || mve.now || start!=mve.s[0].start || !model)return 0;
    mvtime_take(mve.s,model);
    return 1;
}
