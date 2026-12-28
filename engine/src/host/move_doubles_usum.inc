/* Ultra Sun's moves in a battle of two against two (host/xd_zfx.inc plays them, port_src/xd/zfx.inc draws them; included by the
 * former). Its scripts have a word of their own for what stands at every target: the fourth of 0x32 (a set of particles), the
 * second of 0x45 (a model). In all of its moves these are the very ones that stand on the target's nodes, and all three models
 * of Dark Void. What a script does to the target (0x02 its place, 0x0d in sight or not, 0x16 its colour, its motions), it does
 * to all of them.
 * So the first target's place, sight and motions are every further one's too, on the same tick; and the drawing is told how far
 * each of them stands from the first one, and who else is in sight (the backdrop covers everybody, the Pokemon come back over it).
 * In a battle of one against one there is nobody here. */
static struct { gptr actor,seq,model,whole; f32 home[2][3],angles[3],scale[3]; u8 visible; } mvd_us[MVD_MORE];
static int mvd_us_n;
/* When a script turns the user (who 0) or the target to the other (its command 0x07) and when it takes him back to his own place and way (0x03, 0x04), in ticks: from .. by. One against
 * one they face one another anyway; two against two the one attacked may stand diagonally opposite. */
#include "move_doubles_looks.inc"      /* mvd_us_looks */
static void mvd_usum_begin(void)
{
    mvd_us_n=0;memset(mvd_us,0,sizeof mvd_us);
    mvd_us_turns=0;
    for(u32 k=0;k<sizeof mvd_us_looks/sizeof *mvd_us_looks && mvd.on && zfx.ordinary && zfx.seq[0]!=zfx.seq[1];k++)mvd_us_turns|=mvd_us_looks[k].nat+20000u==zfx.id;
    for(int k=0;k<mvd.n && mvd.on && zfx.ordinary;k++){
        const gptr out=mvd.more[k].actor,seq=out?fightOutPokemon_GetSequencePtr(out):0,model=dxh_model_of_seq(seq);
        f32 p[3];
        if(!mvd.more[k].hits || !model || !dxh_pos(seq,p))continue;
        const f32 lo=colo_model_joint_span(G(model),0),hi=colo_model_joint_span(G(model),1);
        Sequence_GetRotation(seq,zfx.stage+0xe0);
        Sequence_GetScale(seq,zfx.stage+0xec);
        for(int j=0;j<3;j++){mvd_us[mvd_us_n].angles[j]=rdf32(zfx.stage+0xe0+4*j);mvd_us[mvd_us_n].scale[j]=rdf32(zfx.stage+0xec+4*j);mvd_us[mvd_us_n].home[0][j]=mvd_us[mvd_us_n].home[1][j]=p[j];}
        mvd_us[mvd_us_n].home[1][1]=hi>lo?(lo+hi)*.5f:p[1]+5.f;
        mvd_us[mvd_us_n].actor=out;mvd_us[mvd_us_n].seq=seq;mvd_us[mvd_us_n].model=model;
        mvd_us[mvd_us_n++].visible=!!rd8(seq+6);
    }
}
/* As in the other games' moves (host/move_doubles.inc, mvd_meet): both look at the other one from the first tick on, until its script turns it there, and to the
 * end. (On a field of the move's own the two face each other anyway.) */
static struct { u8 on,shown; int until; } mvd_us_meets[2];
static void mvd_usum_meet(void)
{
    const int struck=mv.tfr<mv.frames ? mv.tfr : (int)zfx.hit;
    int first=struck;               /* (the user's first motion) */
    for(u32 k=0;k<zfx.nactions;k++){const u8 *a=zfx.actions+16*k;if(dxh_be32(a+4)==2 && !dxh_be32(a+8) && dxh_be16(a)<first)first=dxh_be16(a);}
    memset(mvd_us_meets,0,sizeof mvd_us_meets);
    if(!mvd.on || !mvd_faces() || !zfx.ordinary || zfx.field || zfx.seq[0]==zfx.seq[1])return;
    for(int i=0;i<2;i++){
        const int acts=i ? struck-2*MVD_TURNS : mve.n ? mve.s[0].start : first;
        int own=0,until=(int)zfx.frames;
        if(mvd_opposite(i)<0)continue;
        for(u32 k=0;k<sizeof mvd_us_looks/sizeof *mvd_us_looks;k++){
            if(mvd_us_looks[k].nat+20000u!=zfx.id || mvd_us_looks[k].who!=i || !mvd_us_looks[k].to)continue;
            own|=mvd_us_looks[k].at<=acts && mvd_us_looks[k].by<=acts+MVD_TURNS && mvd_us_looks[k].by<=MVD_SOON;
            if(mvd_us_looks[k].by<until)until=mvd_us_looks[k].by;
        }
        mvd_us_meets[i].shown=zfx.visible[i] && (zfx.opens || !zfx.ncam);
        if(own && mvd_us_meets[i].shown)continue;
        mvd_us_meets[i].on=1;mvd_us_meets[i].until=until;
        mvd_us_turns=1;
        if(zfx.log)colo_log("moves doubles: move-%u: %s looks at %s from the first tick on (it acts at %d), until %d\n",mv.nat,i?"target":"user",mvd_opposite(i)==17?"the middle of them":"the other",acts,until);
    }
}
/* how far one of the two is turned past the way he stands at this tick, to look at the other; one who looks there to the end is turned back after it (mvd_usum_stays) */
static f32 mvd_usum_look(int i)
{
    const u32 n=sizeof mvd_us_looks/sizeof *mvd_us_looks,f=zfx.frame;
    f32 part=0;
    for(u32 k=0;k<n;k++){
        if(mvd_us_looks[k].nat+20000u!=zfx.id || mvd_us_looks[k].who!=i || mvd_us_looks[k].at>f)continue;
        if(!mvd_us_looks[k].to && zfx.ncam && mvd_faces())continue;         /* (nobody turns back in a picture of the move's own) */
        const u32 at=mvd_us_looks[k].at,by=mvd_us_looks[k].by,next=k+1<n && mvd_us_looks[k+1].nat==mvd_us_looks[k].nat && mvd_us_looks[k+1].who==i && mvd_us_looks[k+1].at<f ? mvd_us_looks[k+1].at : f;
        part=by>at ? part+(mvd_us_looks[k].to-part)*fminf(1.f,(f32)(next-at)/(f32)(by-at)) : mvd_us_looks[k].to;
    }
    if(mvd_us_meets[i].on && (int)f<mvd_us_meets[i].until){
        const f32 u=mvd_us_meets[i].shown ? fminf(1.f,(f32)(f+1)/(f32)MVD_TURNS) : 1.f;
        part=fmaxf(part,u*u*(3.f-2.f*u));
    }
    f32 x=zfx.home[2][0]-zfx.home[0][0],z=zfx.home[2][2]-zfx.home[0][2],p[3];
    if(!i && mvd_opposite(0)==17){mvd_middle(1,p);x=p[0]-zfx.home[0][0];z=p[2]-zfx.home[0][2];}
    return part>0.f && x*x+z*z>1.f ? part*remainderf(atan2f(x,z)+(i?3.14159265f:0.f)-zfx.angles[i][1],6.2831853f) : 0.f;
}
/* The move is over (zfx_done): its last view stays by itself till the battle's next shot, and whoever looks at the other one in it does so until then
 * (host/move_motion.inc, mvpose_draw_after). w: 0 the user, 1 the target, 2.. a further one, who has the target's place in zfx by now */
static void mvd_usum_stays(int w,gptr out)
{
    const int i=w>0;
    MvActor *a=mvpose_after+w;
    const gptr model=zfx.actor[i];
    const u32 tick=zfx.frame;
    if(!mvd.on || !mvd_faces() || !zfx.ordinary || zfx.field || zfx.seq[0]==zfx.seq[1])return;
    if(!w){memset(mvpose_after,0,sizeof mvpose_after);mvpose_leaves(zfx.ncam!=0);}
    if(tick>=zfx.frames)zfx.frame=zfx.frames-1;
    const f32 yaw=mvd_us_turns ? mvd_usum_look(i)*57.29578f : 0.f;
    zfx.frame=tick;
    if(!model || fabsf(yaw)<.5f)return;
    a->actor=out;a->seq=zfx.seq[i];a->model=model;a->root=rd32(model+((rd32(model)&0x80u)?0x14:0xc));
    for(int k=0;k<3;k++){a->feet[k]=zfx.home[2*i][k];a->scale[k]=1.f;}
    a->front[2]=a->face[2]=1.f;a->turn.from[0]=yaw;
}
/* place, size and sight as the first target's at this tick; back: as they were before the move */
static void mvd_usum_actors(int back)
{
    if(!mvd_us_n || zfx.seq[0]==zfx.seq[1])return;
    const gptr seq=zfx.seq[1],actor=zfx.actor[1],whole=zfx.whole[1];const int shown=zfx.shown[1];
    const f32 high=zfx.heights[1],far=zfx.radius[1];
    f32 home[2][3],p[2][3],angles[3],scale[3];
    memcpy(scale,zfx.scale[1],sizeof scale);
    memcpy(home,zfx.home[2],sizeof home);memcpy(p,zfx.p[2],sizeof p);memcpy(angles,zfx.angles[1],sizeof angles);
    for(int k=0;k<mvd_us_n;k++){
        const gptr one=mvd_us[k].seq;
        if(fightOutPokemon_GetSequencePtr(mvd_us[k].actor)!=one)continue;
        zfx.seq[1]=one;zfx.actor[1]=mvd_us[k].model;zfx.whole[1]=mvd_us[k].whole;memcpy(zfx.scale[1],mvd_us[k].scale,sizeof scale);
        memcpy(zfx.home[2],mvd_us[k].home,sizeof home);memcpy(zfx.angles[1],mvd_us[k].angles,sizeof angles);
        if(back)mvd_usum_stays(2+k,mvd_us[k].actor);
        zfx_pose(1,back);
        mvd_us[k].whole=zfx.whole[1];
        const int on=mvd_us[k].visible && (back || shown);
        if(!!rd8(one+6)!=on)Sequence_SetVisibility(one,on);
    }
    zfx.seq[1]=seq;zfx.actor[1]=actor;zfx.whole[1]=whole;zfx.shown[1]=shown;
    zfx.heights[1]=high;zfx.radius[1]=far;memcpy(zfx.scale[1],scale,sizeof scale);
    memcpy(zfx.home[2],home,sizeof home);memcpy(zfx.p[2],p,sizeof p);memcpy(zfx.angles[1],angles,sizeof angles);
}
/* they feel it with the first one, and not once more when XD's script comes to them */
static void mvd_usum_feel(int section)
{
    for(int k=0;k<mvd_us_n;k++){
        const gptr one=mvd_us[k].seq,secs=rd32(one+0x9c);
        if(fightOutPokemon_GetSequencePtr(mvd_us[k].actor)!=one || !secs || !rd32(secs+0xd0*(u32)section+4))continue;
        Sequence_DoAnimation(one,section);
        mvflinch_new(one,section);
        for(int j=0;j<mvd.n;j++)if(mvd.more[j].actor==mvd_us[k].actor)mvd.more[j].done=1;
    }
}
/* who stays in sight beside the user in a move that takes the others out of it: its target, or the partner a move on the own side is for */
static gptr mvd_usum_with(gptr seq) { return zfx.ordinary && mvd_us_n && seq==zfx.seq[0] ? mvd_us[0].seq : seq; }
static void mvd_usum_stage(gptr s)
{
    u32 m=0,are=0;
    for(int k=0;k<mvd_us_n;k++)for(int j=0;j<6;j++)wrf32(s+0x110+24*(u32)k+4*(u32)j,mvd_us[k].home[j/3][j%3]-zfx.home[2+j/3][j%3]);
    for(u32 k=0;k<12 && zfx.ordinary && mvd.on && m<3;k++){
        const gptr seq=k%3?rd32(0x80478170u+16*(k/3)+4*(k%3)):0,model=dxh_model_of_seq(seq);
        if(!model || seq==zfx.seq[0] || seq==zfx.seq[1] || !rd8(seq+6))continue;
        for(int j=0;j<mvd_us_n && zfx.seq[0]!=zfx.seq[1];j++)if(mvd_us[j].seq==seq)are|=1u<<m;
        wr32(s+0x158+4*m++,model);
    }
    wr32(s+0x100,(u32)mvd_us_n);wr32(s+0x104,m);wr32(s+0x108,are);wr32(s+0x10c,zfx.id==20464);
}
