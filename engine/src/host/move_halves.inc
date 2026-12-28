/* Pictures that are half of a cut (included by moves_fx.inc). COLO_MOVES_FX_HALVES=1: they are shown.
 *
 * Sword runs a move's script at 60 ticks a second and draws every second one, so what it does on two neighbouring ticks comes in one
 * picture: Flamethrower gives the stage its own light back at 77 and changes the view at 78; Encore opens its black sheet at 37 and
 * changes the view, the bodies and the stage's colour at 38. We draw every tick, and the one between was a picture that belongs to neither
 * side: for a sixtieth of a second the old view in full light, or the new one without its dark. The same as a move ends: its view goes a tick
 * before the battle's camera comes, and that picture had its eye with the battle's lens and no trainers yet. Such a picture is left out; the
 * one before it stays (GXPC_SkipNextPresent: nothing else changes, the game goes on beneath). Never more than two on end. */
extern void GXPC_SkipNextPresent(int skip);
enum { MVH_VIEW=1, MVH_BODY=2, MVH_SHEET=4, MVH_STAGE=8, MVH_GONE=16 };
static u32 mvh_run;                 /* how many on end were left out */
/* the step before, with the move's camera on: mvh_run ahead of it; something changed all of the picture; who was hidden; the view, how far it had moved then and in the two before, and how far the picture went with it */
static struct { u32 started,now,run,at,out; s32 f; int all,ends; f32 view[7],by[3],seen; } mvh_was;
/* back: the picture of the step before, not this one's */
static void mvh_leave_out(const char *why,s32 f,int back)
{
    static int off=-1;
    if(off<0)off=getenv("COLO_MOVES_FX_HALVES") && atoi(getenv("COLO_MOVES_FX_HALVES"));
    if(off || mvh_run>=2)return;
    mvh_run++;
    GXPC_SkipNextPresent(back ? 2 : 3);   /* (the copy after next: the next one still brings the picture of the step before) */
    if(mvfx_log())colo_log("moves halves: move-%u: the picture of %d is left out (%s)\n",mv.nat,f,why);
}
/* the view of a script changes at once at this tick */
static int mvh_cut(s32 f)
{
    if(f>=(s32)mv.frames)return 1;                         /* (the battle's own again) */
    const MvcPlay *play=mvc_play_of(mv.nat,mvd.on);
    if(!play)return 0;
    const MvcKey *k=(play->two==2 ? mvd_shots : mvc_keys)+play->first;
    for(int i=0;i<play->count && k[i].from<=f;i++)
        if(k[i].from==f && k[i].to<=f && k[i].kind!=MVK_TURN && k[i].kind!=MVK_SHIFT)return 1;
    return 0;
}
/* everything that changes all of the picture at once at this tick */
static u32 mvh_at(int r,s32 f)
{
    u32 is=mvh_cut(f) ? MVH_VIEW : 0;
    for(u32 i=0;i<mvt.hides;i++){
        const u8 *h=mvt.hide+8*i;
        if(dxh_be16(h)==mv.nat && (s16)dxh_be16(h+2)==f)is|=h[5] ? MVH_BODY : MVH_BODY|MVH_GONE;
    }
    const gptr ke=dmh.on && rd32(dmh.stage+4*(DMH_WORDS*r+DMH_ON)) ? rd32(dmh.stage+4*(DMH_WORDS*r+DMH_KEY)) : 0;
    if(ke){
        const u32 n=rd32(ke+0x28),off=rd32(ke+0x2C),tsize=dxh_rw(r,DX_W_TSIZE);
        for(u32 i=0;i<n;i++){
            const gptr ev=dmh.low+off+0x20*i;
            if((s16)rd16(ev)>f)break;
            if((s16)rd16(ev)!=f || (s16)rd16(ev+2)>f || (rd8(ev+6) && rd8(ev+6)!=tsize))continue;
            switch(rd16(ev+4)){
            case 14: is|=rdf32(ev+0x10)>.5f ? MVH_BODY : MVH_BODY|MVH_GONE; break;
            case 196: case 197: is|=MVH_SHEET; break;
            case 191: case 332: case 333: case 341: is|=MVH_STAGE; break;
            default: break;
            }
        }
    }
    return is;
}
/* a set of effects is taken away at this tick */
static int mvh_ends(int r,s32 f)
{
    const gptr place=dxh_rw(r,DX_W_PLACE),base=dxh_rw(r,DX_W_PLACE_BASE);
    if(!place || !base)return 0;
    const u32 n=rd32(place+0x20),tsize=dxh_rw(r,DX_W_TSIZE);
    const gptr ents=base+rd32(place+0x24);
    for(u32 i=0;i<n && i<256;i++){
        const gptr e=ents+0x50*i;
        if((s16)rd16(e+0x32)==f && (s16)rd16(e+0x30)<f && rd8(e+0x37)!=1 && !(rd8(e+0x36) && rd8(e+0x36)!=tsize))return 1;
    }
    return 0;
}
/* a set of effects begins at this tick */
static int mvh_begins(int r,s32 f)
{
    const gptr place=dxh_rw(r,DX_W_PLACE),base=dxh_rw(r,DX_W_PLACE_BASE);
    if(!place || !base)return 0;
    const u32 n=rd32(place+0x20),tsize=dxh_rw(r,DX_W_TSIZE);
    const gptr ents=base+rd32(place+0x24);
    for(u32 i=0;i<n && i<256;i++){
        const gptr e=ents+0x50*i;
        if((s16)rd16(e+0x30)==f && (s16)rd16(e+0x32)>f && !(rd8(e+0x36) && rd8(e+0x36)!=tsize))return 1;
    }
    return 0;
}
/* A body stands somewhere else than a tick ago. Its place comes a tick after the view: XD makes a picture's bodies ready in the tick before
 * it (High Jump Kick's user, still in the air for a picture after the battle's view was back). */
static int mvh_moved(void)
{
    static struct { u32 started; f32 at[2][3]; } was;
    int moved=0;
    for(int w=0;w<2;w++){
        const MvActor *a=mvp.a+w;
        f32 d=0.f;
        for(int k=0;k<3;k++){d+=(a->delta[k]-was.at[w][k])*(a->delta[k]-was.at[w][k]);was.at[w][k]=a->delta[k];}
        if(was.started==mv.started && !mv.hidden[w] && !(w && mvp.self) && sqrtf(d)>.12f*a->height)moved=1;
    }
    was.started=mv.started;
    return moved;
}
/* A body that is shown again in the last ticks of a move (Fire Blast's user, three before its end; Gigaton Hammer's, seven) is so for the battle
 * that goes on. Our view made room for it and jumped: it stays as it was till the end, if the script has no other view there. */
enum { MVH_LATE=12 };
static void mvh_hold(s32 f,f32 *eye,f32 *at,f32 *fov)
{
    static struct { u32 started; s32 last; u32 out; int held; f32 eye[3],at[3],fov; } v;
    static int off=-1;
    if(off<0)off=getenv("COLO_MOVES_FX_HALVES") && atoi(getenv("COLO_MOVES_FX_HALVES"));
    const u32 out=(mv.hidden[0] ? 1u : 0u)|(mv.hidden[1] ? 2u : 0u);
    if(v.started!=mv.started || f<v.last || f>v.last+4){v.started=mv.started;v.held=0;v.out=out;}
    if(!v.held && !off && f>=(s32)mv.frames-MVH_LATE && v.out&~out){
        s32 i=f;
        while(i<(s32)mv.frames && !mvh_cut(i))i++;
        v.held=i>=(s32)mv.frames;
        if(v.held && mvfx_log())colo_log("moves halves: move-%u: the view stays as it was before a body came back at %d\n",mv.nat,f);
    }
    if(v.held){memcpy(eye,v.eye,sizeof v.eye);memcpy(at,v.at,sizeof v.at);*fov=v.fov;}
    else{memcpy(v.eye,eye,sizeof v.eye);memcpy(v.at,at,sizeof v.at);v.fov=*fov;}
    v.last=f;v.out=out;
}
/* The move's camera has just let go. Many a move is over before the length of its script, when nothing more is to be seen (mvtime_over), and that is
 * known only now: what gave the picture back a tick ago (Throat Chop's stage) did so for that one picture. It is still to be copied out. */
static void mvh_over(void)
{
    if(mvh_was.started==mv.started && mvh_was.now+1==g8d_now() && mvh_was.all && !mvh_was.run && !mvh_run)
        mvh_leave_out("the move was over with it",mvh_was.f,1);
    mvh_was.started=0;
    mvh_leave_out("the battle's camera comes with the next",(s32)mv.frames,0);
    mvh_run=0;
}
/* The view's step to this tick is a glide's: a command is on its way, or a recorded track (row 7: how far it is; 16 and 17 shake). */
static int mvh_glides(int r,s32 f)
{
    const MvcPlay *play=mvc_play_of(mv.nat,mvd.on);
    if(play){
        const MvcKey *k=(play->two==2 ? mvd_shots : mvc_keys)+play->first;
        for(int i=0;i<play->count && k[i].from<f;i++)if(k[i].to>=f && k[i].kind!=MVK_TURN && k[i].kind!=MVK_SHIFT)return 1;
        return 0;
    }
    u32 kind=0,then=0;
    const f32 *a=mvc_track(dxr+r,f-1,&kind),*b=a ? mvc_track(dxr+r,f,&then) : NULL;
    if(b && !kind && !then){a=b;b=mvc_track(dxr+r,f+1,&then);}      /* (places, tick by tick, do not say where a cut is: does it go on?) */
    if(!b || !kind!=!then)return 0;
    f32 d[3]={0,0,0},other=0.f;
    for(int k=0;k<3;k++){d[0]+=(b[k]-a[k])*(b[k]-a[k]);d[1]+=(b[k+3]-a[k+3])*(b[k+3]-a[k+3]);d[2]+=(a[k]-a[k+3])*(a[k]-a[k+3]);}
    if(!kind)return a[7]==b[7] && sqrtf(d[0])+sqrtf(d[1])>.1f*fmaxf(sqrtf(d[2]),1.f);
    for(int k=8;k<24;k++)if(k!=16 && k!=17)other=fmaxf(other,fabsf(b[k]-a[k]));
    return d[0]+d[1]<1e-4f && other<.01f && fabsf(b[7]-a[7])>.015f;
}
/* Our view makes room for who is there, and it can jump by itself, with no command of the script. A body went a tick ago and the view follows only
 * now (Overheat, Core Enforcer; Sunsteel Strike after its cut, too), or the view had gone ahead and the rest, or the second half of its way, comes
 * now (Behemoth Blade, Thunderclap): that picture was neither. It is still to be copied out. A shake or a fast glide never stops for this. */
static void mvh_follows(int r,s32 f,u32 now)
{
    f32 v[7]={0},d[3]={0,0,0},far=0,old=0;
    v[6]=dxh_rf(r,DX_W_CAM_FOV);
    for(int k=0;k<3;k++){
        v[k]=dxh_rf(r,DX_W_CAM_EYE+k);v[k+3]=dxh_rf(r,DX_W_CAM_AT+k);
        d[0]+=(v[k]-mvh_was.view[k])*(v[k]-mvh_was.view[k]);d[1]+=(v[k+3]-mvh_was.view[k+3])*(v[k+3]-mvh_was.view[k+3]);
        far+=(v[k]-v[k+3])*(v[k]-v[k+3]);old+=(mvh_was.view[k]-mvh_was.view[k+3])*(mvh_was.view[k]-mvh_was.view[k+3]);
    }
    far=fmaxf(sqrtf(far),1.f);old=fmaxf(sqrtf(old),1.f);
    for(int k=0;k<3;k++){const f32 turn=(v[k+3]-v[k])/far-(mvh_was.view[k+3]-mvh_was.view[k])/old;d[2]+=turn*turn;}
    const f32 zoom=fabsf(v[6]-mvh_was.view[6])/40.f, by=(sqrtf(d[0])+sqrtf(d[1]))/far+zoom, before=mvh_was.by[0], quiet=3.f*mvh_was.by[1];
    /* (a cut goes about as far as the lens stands off, .8 and more. A point looked at that only comes nearer on the line of sight does not make the
     * picture jump: Inferno's view, gliding from the user alone to both) */
    const int ahead=before>.8f && before>quiet && mvh_was.seen>.5f, gone=(mvh_was.at&MVH_GONE)!=0, view=(mvh_was.at&MVH_VIEW)!=0;
    int neither=0;
    if(mvh_was.started==mv.started && mvh_was.now+1==g8d_now() && !mvh_run && mvh_was.run<2){
        if(ahead)neither=now || (by>.8f && by>quiet && !mvh_glides(r,f-1));
        else if(mvh_was.all && by>quiet && (view || by>2.f*before))
            neither=(by>.4f && (now || gone)) || ((by>1.2f || (gone && by>(view ? .05f : .2f))) && !mvh_glides(r,f));
        if(!ahead && gone && mvh_was.ends && by>.05f && by>quiet)neither=1;      /* (what ended with the body was still there, seen by the view without it) */
    }
    if(neither){
        mvh_run=mvh_was.run;
        mvh_leave_out(ahead ? "the view was ahead of the rest" : "the view follows only now",mvh_was.f,1);
    }
    memcpy(mvh_was.view,v,sizeof v);mvh_was.by[2]=mvh_was.by[1];mvh_was.by[1]=before;mvh_was.by[0]=by;mvh_was.seen=sqrtf(d[0])/far+sqrtf(d[2])+zoom;
}
/* Room for the climax. In any second the light may go up three times (gx_flash.inc); what goes up a fourth time is shown dimmed. In these
 * moves small flashes had used that up when the great one came, and it was shown at half its light and less. So from a second before it on
 * the light may go up only `most` times: one of the small ones is held down a little instead. A play that has no more than that many there
 * is not touched. In Core Enforcer it is the light that grows and flickers every other tick: there it may not get much lighter from one
 * picture to the next (3). The spans were tried on the recorded light of all plays. */
extern void GXPC_FlashRoom(int most,int ago);
typedef struct { u16 nat,from,to,most; } MvhRoom;
static const MvhRoom mvh_rooms[]={
    {38,24,78,2}, {57,130,189,2}, {87,149,161,0}, {87,147,178,1}, {454,47,82,2}, {455,58,72,2}, {550,114,157,1}, {687,246,293,3},
    {687,299,344,1}, {713,194,238,2}, {795,384,448,1}, {800,122,183,2},
};
static void mvh_room(s32 f)
{
    static int off=-1;
    if(off<0)off=getenv("COLO_FX_FLASH_ROOM") && !atoi(getenv("COLO_FX_FLASH_ROOM"));      /* (=0: without, for comparing) */
    for(u32 i=0;i<sizeof mvh_rooms/sizeof*mvh_rooms && !off;i++)
        if(mvh_rooms[i].nat==mv.nat && f>=mvh_rooms[i].from && f<mvh_rooms[i].to){ GXPC_FlashRoom(mvh_rooms[i].most,f-mvh_rooms[i].from); return; }
}
/* each step of an ordinary move, once its camera is set */
static void mvh_frame(int r,const DxhRun *x,s32 f)
{
    static s32 last;
    if(mv.r==r && mvp.alive)f=mvp.last;      /* (the script's own tick: Electro Drift goes faster under its white sheet; a strike that waits for the next stands still) */
    if(mv.r==r)mvh_room(f);
    if(f==last)return;
    last=f;
    if(!x->cam || mv.r!=r){
        /* (a script that ends with somebody away, as Dig's first turn: he is back with the next picture, and this one has the battle's view without him) */
        if(mv.r==r && mvh_was.started==mv.started && f>=(s32)mv.frames)mvh_over();
        else mvh_run=0;
        return;
    }
    const u32 now=mvh_at(r,f),next=mvh_at(r,f+1);
    const int moved=mvh_moved(),ends=mvh_ends(r,f);
    mvh_follows(r,f,now);
    /* (a body's mark counts if somebody does go or come, not Acrobatics' blinks in its leap; and a rush of three ticks and more, Giga Impact's, is never held at its blow) */
    const u32 out=(mv.hidden[0] ? 1u : 0u)|(mv.hidden[1] ? 2u : 0u), all=now|next;
    const int rush=mvh_was.by[0]>.2f && mvh_was.by[1]>.2f && mvh_was.by[2]>.2f, other=out!=mvh_was.out || mvh_was.started!=mv.started;
    const int parts=now && next && (all&MVH_VIEW || (!rush && (other || all&(MVH_SHEET|MVH_STAGE))));
    mvh_was.out=out;
    mvh_was.started=mv.started;mvh_was.now=g8d_now();mvh_was.run=mvh_run;mvh_was.f=f;
    mvh_was.all=f>1 && (now || ends || mvh_begins(r,f));mvh_was.at=now;mvh_was.ends=ends;
    /* (its first two: the battle's view with the move's lens, or one from another height; Moonlight's first of its own is at 2) */
    if(f<=1)mvh_leave_out("its camera has only begun",f,0);
    else if(f==(s32)mv.frames-2 && (mv.hidden[0] || mv.hidden[1]))mvh_run=0;      /* (he comes back a tick after the end: the two after this one are needed for that) */
    else if(parts)mvh_leave_out("the rest of it comes a tick later",f,0);
    else if(next&MVH_VIEW && (ends || mvh_begins(r,f)))mvh_leave_out("its effects end or begin a tick before the view",f,0);
    else if(now&MVH_VIEW && (mvh_begins(r,f+1) || mvh_ends(r,f+1)))mvh_leave_out("its effects begin or end a tick after the view",f,0);
    else if(now&MVH_VIEW && moved)mvh_leave_out("a body comes to its new place a tick after the view",f,0);
    else mvh_run=0;
}
