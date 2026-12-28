/* Whom a move struck has fallen (included by moves_fx.inc). COLO_MOVES_FX_HALVES=1: as before, like the cuts of move_halves.inc.
 *
 * The game's own faint comes three or four ticks after the move's script has let go of the camera, out of the dark and with a shot of its
 * own. For just those pictures the battle's view of him was there, from another side: a flicker before the dark, at every knock-out. The
 * script's last picture stays till the faint's shot begins, or for seven ticks if none does (its user's HP bar, a text first). Nothing
 * but the pictures waits: the battle goes on beneath, and what one hears.
 *
 * The same when the battle has opened its next move already: after a blow with no text it does so a tick or two before the script lets go.
 * That move's shot of its user begins one to three ticks after; till then the picture was the last shot asked for before the script, the
 * old user's ("X used Y!"), with the target's HP bar on it (the target's own shot, COLO_RESULT_CAMERA, had gone with the move). */
enum { MVF_MOST=7, MVF_OPENED=6 };
/* the model of the one whom an attack on one alone has struck, in its script's last ticks; 0: not yet, or no such move. The script's last view of him stays past its end
 * (host/gen8_dmxcam.inc, dc_near_view). COLO_MOVES_FX_STAYS=0: the battle's own view comes at once */
static gptr mvc_last_on(void)
{
    const int f=(int)(g8d_now()-mv.started)+mve.ahead;      /* (a camera's track has no mvc_tick) */
    if(mv.r<0 || (mvc_now_of==mv.started && mvc_now.self) || mvp.self || mvp.status || (mvd.on && mvd.wide) || mv.hidden[1] || !mv.tgt || mv.tgt==mv.user ||
       dmh_off("COLO_MOVES_FX_STAYS"))return 0;
    return f>=mv.hit && f>=mve.from-12 ? dxh_model_of_seq(mvp.a[1].seq) : 0;
}
/* The script's hold on one of its two (0 the user) in this tick: 1 if it draws him otherwise than he stands without it, elsewhere (by: how far from his place), turned, of another size
 * or colour. That goes in one tick with the script */
static int mvc_last_odd(int w,f32 *by,gptr *model)
{
    const MvActor *a=mvp.a+w;
    MvTone t;
    f32 l=0,q=0;
    int odd=0;
    *model=dxh_model_of_seq(a->seq);
    mvtone_now(w,mvp.last,&t);
    for(int k=0;k<3;k++){
        by[k]=a->delta[k];l+=by[k]*by[k];
        odd|=fabsf(a->scale[k]-1)>.06f || fabsf(a->angle[k])>6;
        q=fmaxf(q,fmaxf(fabsf(t.mul[k]-1),fmaxf(fabsf(t.add[k]),t.rim[k]*t.rim[3])));
    }
    return odd || l>.01f*a->height*a->height || (fabsf(a->yaw)>10 && !mvd_keeps(w)) || q>.12f;
}
static struct { u32 tick; int left,next; } mvf;     /* the tick at which the script let go; how many more may be left out; the next move is open */
static int mvf_down(gptr out)
{
    extern gptr fightOutPokemonGetPokemonPtr(gptr out);
    extern u16 pokemonBiosGetHp(gptr pokemon);
    const gptr p=out ? fightOutPokemonGetPokemonPtr(out) : 0;
    return p && !pokemonBiosGetHp(p);
}
/* the model of the one who is struck first, while a move on several has the picture near him and all the way there (host/move_camera_play.inc, mvc_first); 0: it has not. That
 * picture stays past the script's end: host/gen8_dmxcam.inc, dc_near_view */
static gptr mvc_near_on(void)
{
    if(mv.r<0 || !mvd.on || !mvd.wide || mvc_now_of!=mv.started || mvc_now.self || mv.hidden[1])return 0;
    const MvcState *state=mvc_state+mv.r;
    if(state->first!=1 && state->first!=3)return 0;
    return mvc_tick>=state->nears+(state->first==1 ? MVC_CLOSE : MVC_CUT) ? dxh_model_of_seq(mvp.a[1].seq) : 0;
}
/* (port_src/xd/dmxpicture.inc) how much of what a move's script lays of the last picture over the new one is laid: nothing on the way to the one who is struck first, nor near
 * him. The scripts do it to a view that stands still (Blizzard, Boomburst); on that way the picture held four ghosts of him */
f32 colo_moves_smear(u32 r)
{
    if((int)r!=mv.r || !mvd.on || !mvd.wide || mvc_now_of!=mv.started)return 1;
    const MvcState *state=mvc_state+mv.r;
    return (state->first==1 || state->first==3) && mvc_tick>=state->nears ? 0 : 1;
}
/* how much of the picture the move's script has under an even sheet at this tick: its rows 197 (a sheet comes) and 196 (it goes), as port_src/xd/dmxmodel.inc, dm_screen, lays them. black: only a black one counts */
static f32 mvf_sheet(int r,s32 f,int black)
{
    const gptr ke=dmh.on && rd32(dmh.stage+4*(DMH_WORDS*r+DMH_ON)) ? rd32(dmh.stage+4*(DMH_WORDS*r+DMH_KEY)) : 0;
    if(!ke)return 0;
    const u32 n=rd32(ke+0x28),off=rd32(ke+0x2C),tsize=dxh_rw(r,DX_W_TSIZE);
    f32 c[4]={0,0,0,0};
    for(u32 i=0;i<n;i++){
        const gptr ev=dmh.low+off+0x20*i;
        const s32 a=(s16)rd16(ev),b=(s16)rd16(ev+2);
        const u32 is=rd16(ev+4);
        if(a>f)break;
        if((is!=196 && is!=197) || (rd8(ev+6) && rd8(ev+6)!=tsize))continue;
        const f32 t=b>a ? fminf((f32)(f-a)/(f32)(b-a),1) : 1;
        if(is==196){c[3]*=1-t;continue;}
        const int first=c[3]<=0;
        for(int k=0;k<4;k++){const f32 v=rdf32(ev+12+4*k);c[k]=first && k<3 ? v : c[k]+(v-c[k])*t;}
    }
    return !black || c[0]+c[1]+c[2]<.05f ? c[3] : 0;
}
/* A knock-out in the dark. The scripts of Earthquake, Fissure, Bulldoze, Retaliate, Origin Pulse, Shadow Bone and Fell Stinger put the whole picture under black near their end and open it
 * again for their last ticks. The faint comes out of the dark, too: it went dark twice within half a second, and between them the beaten one stood there at rest. As soon as the battle's
 * script waits for nothing but the move's end (WS_EFFECT_WAIT 4: his bar has fallen, what there was to say has been said) and the check for his faint is the next in it, the move is over in
 * its own dark, and that picture stays till the faint's shot (mvf_over). COLO_MOVES_FX_DARK=0: as the scripts have it */
static int mvf_faint_next(void)
{
    const gptr at=rd32(A_PC);
    if(!at || rd8(at)!=0x0B || rd8(at+1)!=4 || !mvf_down(fightTargetGetPtrAsNowFightType(0x12,0)))return 0;
    /* (what the move does to him besides shows nothing at the fallen, Bulldoze's lower speed: WS_TSUIKA_CHECK. An added effect with 0x40 is the user's: recoil) */
    u32 added=rd8(A_EFFECT);
    gptr k=at+2;
    for(int i=0;i<6;i++){
        if(rd8(k)==0x1A && rd8(k+1)==0x12)return 1;
        if(rd8(k)==0x16 && !(added&0x40))k++;
        else if(rd8(k)==0xFF && rd8(k+1)==X6_SHEER_FORCE)k+=6;
        else if(rd8(k)==0x2F && dxh_be32(G(k+1))==A_EFFECT){added=rd8(k+5);k+=6;}
        else break;
    }
    static u32 told;
    if(told!=mv.started && mvfx_log()){
        told=mv.started;
        char s[3*20+1]="";
        for(int i=0;i<20;i++)snprintf(s+3*i,4," %02x",rd8(at+(u32)i));
        colo_log("moves fell: move-%u in its own dark, but the faint is not next (effect %02x):%s\n",mv.nat,rd8(A_EFFECT),s);
    }
    return 0;
}
static void mvf_dark(s32 f)
{
    f+=mve.ahead;
    if(mve.over || mve.from<=f || mv.r<0 || dmh_off("COLO_MOVES_FX_DARK"))return;
    const f32 was=mvf_sheet(mv.r,f-1,1);      /* (the picture that is there) */
    if(was<.75f || (was<.97f && mvf_sheet(mv.r,f,1)>=was) || !mvf_faint_next())return;
    mve.from=f;mve.alive=0xffffffffu;
    if(mvfx_log())colo_log("moves fell: move-%u is over in its own dark at %d of %u: the faint comes out of it\n",mv.nat,f,mv.frames);
}
/* a move's script has let go of the camera. Its user and whom it was meant for (0, 0: this player's move) or whom the battle is at now has no HP left */
static void mvf_over(gptr user,gptr tgt)
{
    static int off=-1;
    if(off<0)off=getenv("COLO_MOVES_FX_HALVES") && atoi(getenv("COLO_MOVES_FX_HALVES"));
    mvf.left=0;
    if(!user){user=mv.user;tgt=mv.tgt;}
    const int fell=mvf_down(tgt) || mvf_down(user) || mvf_down(fightTargetGetPtrAsNowFightType(0x12,0));
    mvf.next=!fell && mvfx_opened>mv.started && g8d_now()-mvfx_opened<=MVF_OPENED;
    if(off || !(fell || mvf.next))return;
    mvf.left=MVF_MOST;mvf.tick=g8d_now();
    if(mvfx_log())colo_log("moves fell: move-%u: its last picture stays till the %s\n",mv.nat,fell ? "faint" : "next move's shot");
}
/* each step of the battle: the copy that comes next still brings the picture of the step before (move_halves.inc) */
static void mvf_step(void)
{
    if(mvf.left<=0 || g8d_now()==mvf.tick)return;
    if(g8d_now()-mvf.tick>MVF_MOST+2u){mvf.left=0;return;}
    mvf.left--;
    GXPC_SkipNextPresent(2);
}
/* a shot of the battle's begins (host/xd/battleshot.inc). The first one, with the end of the script, is the view of him that nobody needs; the next is the
 * faint's. With the next move open there is no such first one */
void colo_moves_fell_shot(void)
{
    if(mvf.left<=0 || (!mvf.next && g8d_now()-mvf.tick<2u))return;
    mvf.left=0;
    GXPC_SkipNextPresent(2);
    if(mvfx_log())colo_log("moves fell: the next shot begins %u ticks after the script's end\n",g8d_now()-mvf.tick);
}
