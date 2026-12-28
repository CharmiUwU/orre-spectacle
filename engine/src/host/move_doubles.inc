/* A move in a battle of two against two, as the games' own scripts have it (host/xd_move_doubles.inc, made from them).
 *
 * A move for one: everything runs from this user to this target, whichever two of the four they are; the two turn to each
 * other where the script says so (its c10 and c11; XD's own always look straight ahead, 37 degrees past a target in the
 * other lane), and the other two leave and come back on the script's own ticks (c14, c15, c16, c235).
 * A move on several, or on the field: laid straight over the field, not along the line to the first target. What the script
 * plays once at every target is there once at each, every one of them that will be hit feels it on the same tick with all
 * that the script does to it, and only once; XD's battle script, which takes them one after the other, tells the rest.
 *
 * A further target is played with the very code of the first: for its turn it takes that one's place (mvd_turn).
 * COLO_MOVES_FX_DOUBLES=0: as before. */
static void mvd_swap(int k)
{
    MvdTarget *m=&mvd.more[k-1];
    const MvActor a=mvp.a[1];mvp.a[1]=m->a;m->a=a;
#define MVD_SWAP(x,y) do{ const u32 t_=(u32)(x);(x)=(y);(y)=t_; }while(0)
    MVD_SWAP(mv.tgt,m->actor);MVD_SWAP(mv.hidden[1],m->hidden);MVD_SWAP(mv.hit_index,m->hit_index);
    MVD_SWAP(mv.tgt_done,m->done);MVD_SWAP(mvp.friends,m->friends);MVD_SWAP(mvp.giant,m->giant);
    MVD_SWAP(mvp.self,m->self);
#undef MVD_SWAP
    const f32 t=mvp.touch;mvp.touch=m->touch;m->touch=t;
}
/* the k-th further target takes the first one's place, 0: the first one again */
static void mvd_turn(int k)
{
    if(k==mvd.at)return;
    if(mvd.at)mvd_swap(mvd.at);
    mvd.at=0;
    if(k){mvd_swap(k);mvd.at=(u8)k;}
}
static int mvd_spared(void) { return mvd.at && !mvd.more[mvd.at-1].hits; }

/* ---- who will be hit ----
 * XD's script finds out for one target after the other, long after the blow. What it will find is told before from the same
 * rules, and the number drawn for each of them is drawn now and kept (colo_move_roll). Where two games play
 * one battle nothing is kept, for the other may not show these moves: a target that can be missed
 * then feels it when it is told. */
static struct { gptr user; u32 move; int n; struct { gptr out; s32 roll; } of[MVD_MORE]; } mvd_rolls;
static void mvd_forget(void) { memset(&mvd_rolls,0,sizeof mvd_rolls); }
s32 colo_move_roll(s32 drawn,gptr defender,u32 move)
{
    for(int i=0;i<mvd_rolls.n;i++){
        if(!defender || mvd_rolls.of[i].out!=defender || mvd_rolls.move!=(move&0xffffu) || mvd_rolls.user!=fightTargetGetPtrAsNowFightType(0x11,0))continue;
        mvd_rolls.of[i].out=0;
        if(mvfx_log())colo_log("moves doubles: move-id %u at %08x: %d was drawn for it with the first target's (now %d)\n",move,defender,mvd_rolls.of[i].roll,drawn);
        return mvd_rolls.of[i].roll;
    }
    return drawn;
}
static u32 mvd_rate(gptr o,u32 move)
{
    const u32 effect=wazaGetStatus(0,move,9,0)&0xffffu, w=weather_now();
    if(colo_gen4_special_accuracy(mv.user,o,move)==1 || effect==0x11 || effect==0x4e || (w==WEATHER_RAIN && effect==0x98) || (w==WEATHER_HAIL && move==59))return 0xffff;
    if(!colo_gen4_rules()){const u32 own=wazaGetStatus(0,move,6,0)&0xffu;return own?own:0xffff;}
    Volatile *v=vol(mv.user);const u32 berry=v?v->micle:0;
    const u32 rate=colo_gen4_accuracy(mv.user,o,move,fightOutPokemonGetWazaZokuseiDataId(mv.user)&0xffu);
    if(v)v->micle=berry;            /* (its one use is the script's) */
    return rate;
}
static int mvd_takes(const Battler *a,const Battler *d,u32 move,u32 type,u32 power)
{
    const u32 f=g6_any_flags(move);
    if(type==TYPE_ELECTRIC && (ignorable(a,d,AB_VOLT_ABSORB) || ignorable(a,d,AB_MOTOR_DRIVE) || (colo_mechanic(M_ABILITIES) && ignorable(a,d,AB_LIGHTNING_ROD_))))return 1;
    if(type==TYPE_WATER && power && (ignorable(a,d,AB_WATER_ABSORB) || ignorable(a,d,AB_DRY_SKIN) || (colo_mechanic(M_ABILITIES) && ignorable(a,d,AB_STORM_DRAIN_))))return 1;
    if(type==TYPE_FIRE && power && ignorable(a,d,AB_FLASH_FIRE))return 1;
    if(type==TYPE_GRASS && ignorable(a,d,AB6_SAP_SIPPER))return 1;
    if(power && ignorable(a,d,AB6_TELEPATHY) && side_of_out(a->out)==side_of_out(d->out))return 1;
    if(ignorable(a,d,AB_SOUNDPROOF) && ((move_flags(move)&FLAG_SOUND) || (f&G6O_SOUND)))return 1;
    return (ignorable(a,d,AB6_BULLETPROOF) && (f&G6O_BULLET)) || ((f&G6O_POWDER) && (ignorable(a,d,AB6_OVERCOAT) || g6i_goggles(d))) ||
           (ignorable(a,d,AB9_WIND_RIDER) && g9_wind_move(move));
}
/* The number for a further target, 1 to 100, each as likely. From where the battle's own stream stands, which is only read: the same battle with
 * the same choices then ends the same, however long its pictures are. Mixed so that it says nothing about the numbers the stream gives next
 * (or gave last) to the first target, the critical hit and the damage */
static s32 mvd_roll(u32 state,u32 draws,u32 place,u32 move)
{
    const u32 in[3]={draws,place,move};
    u32 h=state^0x9e3779b9u;
    for(int i=0;i<4;i++){
        h^=h>>16;h*=0x85ebca6bu;h^=h>>13;h*=0xc2b2ae35u;h^=h>>16;
        if(i<3)h+=(in[i]+1u)*0x9e3779b1u;
    }
    return (s32)(((u64)h*100u)>>32)+1;
}
/* where one stands: 0 and 1 on the first side, 2 and 3 on the other */
static u32 mvd_stands(gptr out)
{
    for(u32 side=0;side<2;side++){
        const gptr s=fightFloorGetValidFightSidePtr(0,side);
        u32 at=2*side;
        for(u32 t=0;s && t<2;t++){
            const gptr trainer=fightSideGetValidFightTrainerPtr(s,t);
            for(u32 k=0;trainer && k<2;k++){
                const gptr o=fightTrainerGetValidFightOutPokemonPtr(trainer,k);
                if(o==out)return at;
                at+=o!=0;
            }
        }
    }
    return 4;
}
static int mvd_will(gptr o,u32 move)
{
    extern u32 wazaDB_GetMamoru(u16 id);
    extern u32 colo_retrace_count(void),colo_fight_rand_state(void);
    extern int colo_online_enabled(void),colo_netcoop_battle(void),colo_harness_wanted(void);
    const u32 power=wazaGetStatus(0,move,7,0)&0xffffu, type=fightOutPokemonGetWazaZokuseiDataId(mv.user)&0xffu;
    if(has_joutai(o,J_PROTECT_6) && (wazaDB_GetMamoru((u16)move)&0xffu)==1)return 0;       /* (Protect, and a guard of its side: g6_move_starts lends it) */
    if(has_joutai(o,0x1f) || has_joutai(o,0x20) || has_joutai(o,0x21))return 0;             /* (up, under the ground or the water: told when it is its turn) */
    Battler a,d;read_battler(mv.user,&a);read_battler(o,&d);
    if(power){u32 e=4;type_chart(&a,&d,move,type,power,0,&e);if(!e)return 0;}
    if(mvd_takes(&a,&d,move,type,power))return 0;
    const u32 rate=mvd_rate(o,move);
    if(rate>=100u)return 1;
    if((colo_online_enabled() && !colo_harness_wanted()) || colo_netcoop_battle() || dmh_off("COLO_MOVES_FX_SPREADROLL") || mvd_rolls.n>=MVD_MORE)return 0;
    u32 at[2]={colo_fight_rand_state(),0};              /* (the battle's own stream goes on as if nothing had been drawn) */
    int own=at[0]!=0;
#if COLO_XD
    { extern int colo_online_rand_state(u32 state[2]); if(!own)own=colo_online_rand_state(at); }    /* (a battle of the driver has online.c's) */
#endif
    if(!own)at[0]=colo_retrace_count();                 /* (a story battle has none of its own: it draws from the pictures' anyway) */
    const s32 roll=mvd_roll(at[0],at[1],mvd_stands(o),move&0xffffu);
    mvd_rolls.user=mv.user;mvd_rolls.move=move&0xffffu;
    mvd_rolls.of[mvd_rolls.n].out=o;mvd_rolls.of[mvd_rolls.n++].roll=roll;
    return roll<=(s32)rate;
}
/* The others XD's script will come to after this one (colo_gen4_spread_next; both foes: WS_WKC_ACT).
 * What the games' scripts call the targets of a move that hurts nobody is everybody it is for: the user's side (Reflect,
 * Aromatherapy, Mat Block: only the foes leave the picture), the foes' (Sticky Web), all of them (Teatime, Gravity: nobody leaves). */
static void mvd_targets(u32 move)
{
    const u32 range=wazaGetStatus(0,move,5,0)&0xffu;
    gptr e[2]={0,0},all[3];
    int n=0;
    mvd_forget();
    const int side=mvd.whom==6 || mvd.whom==12, meant=(mvd.script || mv.source==3) && (side || mvd.whom==8 || mvd.whom==10 || mvd.whom==11);
    if(!meant && (mv.user==mv.tgt || (range!=4 && range!=6)))return;
    if(!meant && range==4 && (rd32(wsa(A_FLAGS))&0x200u))return;                            /* (this is the second one: the first is done) */
    const int foes=meant && side ? 0 : enemies_of(mv.user,e);
    for(int i=0;i<foes && i<2;i++)all[n++]=e[i];
    if(meant ? mvd.whom!=11 : range==6)all[n++]=g6_partner(mv.user);
    for(int i=0;i<n && mvd.n<MVD_MORE;i++){
        const gptr o=all[i];
        int done=!o || o==mv.tgt || o==mv.user || fightOutPokemonCheckFightOut(o)!=1 || !alive(o);
        for(int k=0;k<mvd.n;k++)done|=mvd.more[k].actor==o;
        for(u32 k=0;k<g4.spread_hits && range==6 && !meant;k++)done|=g4.spread_hit[k]==o;
        if(done)continue;
        MvdTarget *m=&mvd.more[mvd.n];
        m->actor=o;m->hit_index=mv.hit_index;
        m->friends=side_of_out(o)==side_of_out(mv.user);m->giant=g8d_active(o)!=0;
        m->hits=meant ? 1 : (u8)mvd_will(o,move);
        mvd.n++;
    }
}

/* ---- the effects ----
 * The run's own copy of its key's placements: with the sets a double battle has instead, with places at the middle of a side,
 * and with one more of every set that the script plays at each target, for each that will be hit. */
static gptr mvd_block[DX_RUNS];
enum { MVD_BLOCK=0x8000 };
static void mvd_put(u8 *p,u32 v) { p[0]=(u8)(v>>24);p[1]=(u8)(v>>16);p[2]=(u8)(v>>8);p[3]=(u8)v; }
static int mvd_is_each(const u8 *e)
{
    const u32 g=dxh_be16(e+0x3a);const int at=(s16)dxh_be16(e+0x30);
    for(u32 i=0;i<sizeof mvd_each/sizeof *mvd_each;i++)
        if(mvd_each[i].nat==mv.nat && mvd_each[i].group==g && (mvd_each[i].at<0 || mvd_each[i].at==at))return 1;
    return 0;
}
static int mvd_which(const u8 *e,const u8 *track)
{
    const u32 g=dxh_be16(e+0x3a);const int at=(s16)dxh_be16(track);
    if(track[4]!=5 || track[7] || track[0x19])return 0;
    for(u32 i=0;i<sizeof mvd_group/sizeof *mvd_group;i++)
        if(mvd_group[i].nat==mv.nat && mvd_group[i].group==g && mvd_group[i].at==at && mvd_group[i].which<2)return 1;
    return 0;
}
static void mvd_places(int r)
{
    const gptr key=dxh_rw(r,DX_W_PLACE),base=dxh_rw(r,DX_W_PLACE_BASE);
    if(!key || !base)return;
    const u8 *k=(const u8*)G(key),*b=(const u8*)G(base),*ent=b+dxh_be32(k+0x24);
    u32 n=dxh_be32(k+0x20),step=0x50;const u32 lists=dxh_be32(k+0x2c);
    int own=0,more=0,change=0;
    for(u32 i=0;i<sizeof mvd_keys/sizeof *mvd_keys && mv.source==1;i++)
        if(mvd_keys[i].nat==mv.nat){own=change=1;b=mvd_rows;ent=b+mvd_keys[i].at;n=mvd_keys[i].n;step=0x54;}
    if(n>MVD_SETS || !mvd.script)return;
    for(int j=0;j<mvd.n;j++)more+=mvd.more[j].hits;
    for(u32 i=0;i<n;i++){
        const u8 *e=ent+step*i;
        if(more && mvd_is_each(e))change=1;
        for(u32 j=0;j<e[0x38] && !change;j++)change=mvd_which(e,b+dxh_be32(e+0x3c)+0x1c*j);
    }
    if(!change)return;
    if(!mvd_block[r] && !(mvd_block[r]=colo_low_alloc(MVD_BLOCK)))return;
    u8 *o=(u8*)G(mvd_block[r]);
    const u32 table=0x30+0x50*MVD_SETS;
    u32 at=table+4*MVD_SETS,m=n;
    memcpy(o,k,0x30);memset(o+table,0,4*MVD_SETS);
    for(u32 i=0;i<n;i++){
        const u8 *e=ent+step*i,*l=0;u8 *d=o+0x30+0x50*i;
        const u32 nt=0x1cu*e[0x38],ns=0x14u*e[0x39],to=own?dxh_be32(e+0x50):lists?dxh_be32(b+lists+4*i):0;
        u32 nl=0;
        if(to){l=b+to;nl=8+0x14u*dxh_be16(l)+0x18u*dxh_be16(l+2)+0x0cu*dxh_be16(l+4);}
        if(at+nt+ns+nl>MVD_BLOCK)return;                /* (the pack's own as they are) */
        memcpy(d,e,0x50);
        memcpy(o+at,b+dxh_be32(e+0x3c),nt);mvd_put(d+0x3c,at);
        for(u32 j=0;j<nt;j+=0x1c)if(mvd_which(e,o+at+j))o[at+j+0x19]=4;
        at+=nt;
        memcpy(o+at,b+dxh_be32(e+0x40),ns);mvd_put(d+0x40,at);at+=ns;
        if(l){memcpy(o+at,l,nl);mvd_put(o+table+4*i,at);at+=nl;}
    }
    for(int j=0;j<mvd.n;j++){
        if(!mvd.more[j].hits)continue;
        for(u32 i=0;i<n && m<MVD_SETS;i++){
            const u8 *e=o+0x30+0x50*i;u8 *d=o+0x30+0x50*m;
            if(!mvd_is_each(e) || (e[0x36] && e[0x36]!=(mvd.more[j].giant?62:63)))continue;
            memcpy(d,e,0x50);d[0x36]=0;
            memcpy(o+table+4*m,o+table+4*i,4);
            mvd.of[m++]=(u8)(j+1);
        }
    }
    mvd_put(o+0x20,m);mvd_put(o+0x24,0x30);mvd_put(o+0x2c,table);
    dxh_w(r,DX_W_PLACE,mvd_block[r]);dxh_w(r,DX_W_PLACE_BASE,mvd_block[r]);
    if(mvfx_log())colo_log("moves doubles: move-%u: %u sets%s, %u more for the further targets\n",mv.nat,n,own?" of a double battle's own":"",m-n);
}
/* the k-th further target's place, front and size are what the player has as the target's (0: the first one's) */
static void mvd_first(int k)
{
    if(k==mvd.at)return;
    mvd_turn(k);
    const MvActor *t=&mvp.a[mvp.self?0:1];
    dxh_v(mv.r,DX_W_TFEET,t->feet);dxh_v(mv.r,DX_W_TEZ,t->front);dxh_f(mv.r,DX_W_THEIGHT,t->height);
    dxh_w(mv.r,DX_W_TSIZE,mvp.giant?62:63);
}
/* the player is about to place this entry (port_src/xd/dmxfx.c), or is through with them (-1) */
void colo_move_for(u32 run,s32 entry)
{
    if(!mvd.n || !mvp.alive || mv.r<0 || (u32)mv.r!=run)return;
    mvd_first(entry>=0 && entry<MVD_SETS ? mvd.of[entry] : 0);
}

/* The same for a model that stands at every target (Mat Block's mats, Fairy Lock's padlocks; port_src/xd/dmxmodel.inc): after the
 * first one, or after that further one, the next that it stands at takes the first one's place; 0 and the first one again. */
static int mvd_model(u32 run,s32 group,int each)
{
    if(!mvd.on || !mvd.script || mv.source!=1 || !mvp.alive || mv.r<0 || (u32)mv.r!=run)return -1;
    for(u32 i=0;i<sizeof mvd_models/sizeof *mvd_models;i++)
        if(mvd_models[i].nat==mv.nat && mvd_models[i].group==group && mvd_models[i].each==each)return (int)i;
    return -1;
}
u32 colo_move_model_for(u32 run,s32 group,u32 after)
{
    int k=0;
    if(mvd.n && mvd_model(run,group,1)>=0)for(k=(int)after+1;k<=mvd.n && !mvd.more[k-1].hits;)k++;
    if(k>mvd.n)k=0;
    if(k || after)mvd_first(k);
    return (u32)k;
}
/* where the script has a model on the field in a double battle, in cm from its middle, instead of at a Pokemon (Heal Bell's bell) */
f32 colo_move_model_at(u32 run,s32 group,u32 axis)
{
    const int i=mvd_model(run,group,0);
    return i<0?0.f:axis<3?(f32)mvd_models[i].at[axis]:1.f;
}

/* the same for the camera, which has it in its picture of everybody: where it hangs, how high over the ground, half its size */
static int mvd_hung(f32 p[4])
{
    extern u32 colo_move_set_find(u32,u32,u32,s32,s32,s32,f32,f32,f32,f32);
    if(!mvd.on || !mvd.script || mv.source!=1 || !mvp.alive || mv.r<0)return 0;
    for(u32 i=0;i<sizeof mvd_models/sizeof *mvd_models;i++)if(mvd_models[i].nat==mv.nat && !mvd_models[i].each){
        const s16 *at=mvd_models[i].at;
        const f32 own=mvpose_size(&mvp.a[0]);
        if(!colo_move_set_find((u32)mv.r,2,0,0,0,0,at[0],at[1],at[2],own))return 0;
        p[0]=mvset_got[0];p[1]=own*at[1];p[2]=mvset_got[2];p[3]=45.f*own;
        return 1;
    }
    return 0;
}

/* The user of a move on several is turned to the middle of the others: what it throws goes that way, the field and what stands
 * on it do not turn with it (port_src/xd/dmxfx.c). */
u32 colo_move_turned(void) { return mvd.on && mvd.wide && mvp.alive && mv.r>=0; }
u32 colo_move_doubles(void) { return mvd.on && mvp.alive && mv.r>=0; }
f32 colo_move_user_front(u32 axis) { return axis<3 ? mvp.a[0].front[axis] : 0.f; }

/* The user of a move on its own side (Light Screen, Tailwind) has less than a sixth of its partner's height: the picture of the whole side was one of the giant partner,
 * and the user a dot behind the text box. */
static int mvc_place(int i,f32 foot[3],f32 *h,f32 *r);      /* (host/move_camera_play.inc) */
static int mvd_dwarfed(void)
{
    const gptr seq=fightOutPokemon_GetSequencePtr(mv.user);
    for(int i=0;i<4 && seq;i++){
        f32 foot[3],h,other,r;
        if(rd32(0x80478170u+16*(i/2)+4+4*(i&1))==seq)return mvc_place(i,foot,&h,&r) && mvc_place(i^1,foot,&other,&r) && 6*h<other;
    }
    return 0;
}

/* ---- the run ---- */
static void mvd_new(int r,u32 move)
{
    memset(&mvd,0,sizeof mvd);
    mvd_veil.n=0;
    mvd_forget();
    if(!g6_is_doubles() || dmh_off("COLO_MOVES_FX_DOUBLES"))return;
    mvd.on=1;
    mvd.kind=mv.flags&1u?5:0;
    for(u32 i=0;i<sizeof mvd_moves/sizeof *mvd_moves;i++)
        if(mvd_moves[i].nat==mv.nat){mvd.kind=mvd_moves[i].kind;mvd.script=mvd_moves[i].script && (mv.source==1 || mv.source==4);break;}
    if(mv.source==3 && mv.nat==381)mvd.kind=12;           /* (Lucky Chant is in Ultra Sun's scripts alone: all three of its sets at every one of the own side) */
    mvd.whom=mvd.kind;
    if(mvd.whom==12 && mvd_dwarfed()){                    /* (played as in a battle of one against one: the user, and what it puts up, alone) */
        memset(&mvd,0,sizeof mvd);
        if(mvfx_log())colo_log("moves doubles: move-%u by a small one beside a giant: of the user alone\n",mv.nat);
        return;
    }
    if(mv.user==mv.tgt || (mv.flags&2u))mvd.kind=7;
    mvd.wide=mvd.whom==4 || mvd.whom==5 || mvd.whom==8 || (mvd.whom>=10 && mvd.whom<=12) || (mvd.whom==6 && mvd.kind==7);
    if(mvd.script){
        const u32 h=sizeof mvd_hides/sizeof *mvd_hides,t=sizeof mvd_turns/sizeof *mvd_turns;
        while(mvd.hide0<h && mvd_hides[mvd.hide0].nat!=mv.nat)mvd.hide0++;
        for(mvd.hide1=mvd.hide0;mvd.hide1<h && mvd_hides[mvd.hide1].nat==mv.nat;)mvd.hide1++;
        while(mvd.turn0<t && mvd_turns[mvd.turn0].nat!=mv.nat)mvd.turn0++;
        for(mvd.turn1=mvd.turn0;mvd.turn1<t && mvd_turns[mvd.turn1].nat==mv.nat;)mvd.turn1++;
    }
    mvd.back=-1;
    if(mvd.script && mv.source==1){
        for(u32 i=0;i<sizeof mvd_ends/sizeof *mvd_ends;i++)if(mvd_ends[i].nat==mv.nat)mvd.back=mvd_ends[i].at;
    }else if(mvd.script){                   /* (Scarlet's camera is the battle's own again when its others are back) */
        for(u32 i=mvd.hide0;i<mvd.hide1;i++)if(mvd_hides[i].who==15 && mvd_hides[i].shown)mvd.back=mvd_hides[i].at;
    }
    mvd.early=mvd.script ? mvd_opens() : 0;
    mvd.cut=mvd.there=0;
    mvd.cam=1;                              /* (as the dry run has it, move_timing.inc; then mvd_others tells) */
    mvd_targets(move);
    if(r>=0)mvd_places(r);
    if(mvfx_log())colo_log("moves doubles: move-%u for %u%s%s, further targets %u%s%s%s, hide steps %u, turns %u\n",mv.nat,mvd.whom,mvd.wide?" laid over the field":"",mvd.script?"":", no script",
        mvd.n,mvd.n>0?mvd.more[0].hits?" (hit)":" (not hit)":"",mvd.n>1?mvd.more[1].hits?" (hit)":" (not hit)":"",mvd.n>2?mvd.more[2].hits?" (hit)":" (not hit)":"",mvd.hide1-mvd.hide0,mvd.turn1-mvd.turn0);
}
static struct { gptr user,out[1+MVD_MORE]; u16 nat; } mvd_was;
/* it has felt this very move already, on its tick (colo_moves_fx_start: XD's script comes to it only now) */
static int mvd_felt(gptr out)
{
    int k=1+MVD_MORE;
    while(k-->0 && !(out && mvd_was.out[k]==out)){}
    return k>=0 && mvd_was.user==mvfx_cast && mvd_was.nat==mv.nat;
}
/* one of the further targets that has felt this very move, on its tick, with the first one (mvflinch_again) */
static int mvd_further(gptr out)
{
    if(!out || out==mv.tgt || !g6_is_doubles())return 0;
    if(mvd.on){
        for(int k=0;k<mvd.n;k++)if(mvd.more[k].actor==out)return mvd.more[k].done;
        return 0;
    }
    for(int k=1;k<=MVD_MORE;k++)if(mvd_was.out[k]==out)return mvd_was.user==mvfx_cast && mvd_was.nat==mv.nat;
    return 0;
}
static void mvd_over(void)
{
    if(!mvd.on)return;
    memset(&mvd_was,0,sizeof mvd_was);
    mvd_was.user=mv.user;mvd_was.nat=mv.nat;
    if(mv.tgt_done)mvd_was.out[0]=mv.tgt;
    for(int k=0;k<mvd.n;k++)if(mvd.more[k].done)mvd_was.out[1+k]=mvd.more[k].actor;
    mvd.on=mvd.n=mvd.at=mvd.wide=0;
}
/* XD's script has come to one of the others while the move plays: 1, and it feels it now if nobody could know before */
static int mvd_added(gptr out,u32 hit_index)
{
    if(!mvd.on || out==mv.tgt)return 0;
    (void)hit_index;
    for(int k=1;k<=mvd.n;k++){
        MvdTarget *m=&mvd.more[k-1];
        if(m->actor!=out)continue;
        if(!m->hits){
            m->hits=1;
            if(mv.tgt_done){mvd_turn(k);mvpose_contact(mvp.last,0);mvd_turn(0);}
        }
        return 1;
    }
    if(mvp.spread && mv.tgt_done && !mvp.status && mv.tkind)mvpose_play(out,3,"spread");
    return 1;
}

/* ---- the field and the bodies ---- */
static void mvd_straight(const f32 *feet,f32 s[3]) { s[0]=feet[0]>0.f?-1.f:1.f;s[1]=s[2]=0.f; }
/* the lane of a move on several, straight from one side to the other */
static void mvd_lane(f32 dir[3],f32 *d)
{
    const f32 *a=mvp.a[0].feet,*b=mvp.a[1].feet;
    mvd_straight(a,dir);*d=1.f;
    mvp.gap=fmaxf(20.f,mvp.friends || mvp.self ? 2.f*fabsf(a[0]) : fabsf(b[0]-a[0]));
}
/* whether the bodies look at whom they attack, and at who attacks them (mvd_meet); COLO_MOVES_FX_FACES=0: by the script's own turns alone */
static int mvd_faces(void) { return g6_is_doubles() && !dmh_off("COLO_MOVES_FX_FACES"); }
/* a move on several leaves this one out (it has a guard up, it is of a type that cannot be hurt, or the battle does not have the move come to it) */
static int mvd_left_out(gptr o)
{
    if(o==mv.tgt)return mvd_spared();
    for(int k=0;k<mvd.n;k++)if(mvd.more[k].actor==o)return k+1!=mvd.at && !mvd.more[k].hits;        /* (the one at `at` has changed places with the first) */
    return 1;
}
/* the middle of those who stand on the user's side (0) or the other (1: of those the move will strike there); 2: of the field */
static void mvd_middle(int side,f32 p[3])
{
    int n=0;
    p[0]=p[2]=0.f;p[1]=mvp.a[0].feet[1];
    if(side>1)return;
    const int own=side_of_out(mv.user);
    for(int all=!(side==1 && mvd_faces());all<2 && !n;all++)
    for(int i=0;i<SLOTS;i++){
        const gptr o=g4.b[i].out,seq=o?fightOutPokemon_GetSequencePtr(o):0;
        f32 q[3];
        if(!o || !alive(o) || fightOutPokemonCheckFightOut(o)!=1 || (side_of_out(o)==own)!=!side || !dxh_model_of_seq(seq) || !dxh_pos(seq,q))continue;
        if(!all && mvd_left_out(o))continue;
        p[0]+=q[0];p[2]+=q[2];n++;
    }
    if(n){p[0]/=(f32)n;p[2]/=(f32)n;}
    else p[0]=(side?-1.f:1.f)*mvp.a[0].feet[0];
}
/* its place in the script's field: in the middle of its own side's two, 1.5 m to the side of the lane (Sword's own table of
 * places: 1, 1.5 or 1.9 by its size) */
#define MVD_ASIDE 150.f
static void mvd_home(int w)
{
    MvActor *a=&mvp.a[w];
    if(mvd.wide){
        const f32 e=a->feet[0]*mvp.fx[0]+a->feet[2]*mvp.fx[2];
        a->home[0]=fabsf(e)<3.f ? 0.f : e<0.f ? -MVD_ASIDE : MVD_ASIDE;
        a->home[2]=(w && !mvp.friends ? -.5f : .5f)*mvp.home;
    }
    memcpy(a->way.from,a->home,sizeof a->home);memcpy(a->way.to,a->home,sizeof a->home);
    for(int f=0;f<MVP_PAST;f++){memset(mvpose_past[mvd_row(w)][f].ours,0,12);memcpy(mvpose_past[mvd_row(w)][f].script,a->home,12);}
}
static int mvd_fill(gptr out)
{
    MvActor *a=&mvp.a[1];
    memset(a,0,sizeof *a);
    a->actor=out;a->seq=out?fightOutPokemon_GetSequencePtr(out):0;a->model=dxh_model_of_seq(a->seq);
    if(!a->model || !dxh_pos(a->seq,a->feet))return 0;
    a->root=rd32(a->model+((rd32(a->model)&0x80u)?0x14:0xc));
    for(int j=0;j<3;j++)a->scale[j]=a->track[1].to[j]=a->track[1].from[j]=1.f;
    const f32 lo=colo_model_joint_span(G(a->model),0);
    a->height=colo_model_joint_span(G(a->model),1)-lo;
    if(!(a->height>.1f && a->height<512.f))a->height=12.f;
    return 1;
}
/* the angle about the vertical that turns s to d, in degrees */
static f32 mvd_angle(const f32 s[3],const f32 d[3]) { return atan2f(s[2]*d[0]-s[0]*d[2],s[0]*d[0]+s[2]*d[2])/.01745329252f; }
static void mvd_rotate(const f32 s[3],f32 degrees,f32 o[3])
{
    const f32 c=cosf(degrees*.01745329252f),n=sinf(degrees*.01745329252f),x=s[0],z=s[2];
    o[0]=x*c+z*n;o[1]=0.f;o[2]=-x*n+z*c;
}
/* the angle to where a row of the script turns this one: to the other, to the middle of a side, or (32) as it stood */
static int mvd_goal(int w,int goal,f32 *angle)
{
    const MvActor *a=&mvp.a[w];
    f32 s[3],p[3],d[3];
    *angle=0.f;
    if(goal==32)return 1;
    if(goal==1 && !w && mvd.wide && mvd.whom==4 && mvp.friends && mvd_faces())goal=17;      /* (its first target is the user's partner: mvd_opposite) */
    if(goal>=16)mvd_middle(goal-16,p);
    else{
        if(goal>1 || mvp.self || goal==w)return 0;
        for(int k=0;k<3;k++)p[k]=mvp.a[goal].feet[k]+mvp.a[goal].delta[k];
    }
    for(int k=0;k<3;k++)d[k]=k==1?0.f:p[k]-a->feet[k]-a->delta[k];
    if(mvpose_len(d)<2.f && mvd_faces())for(int k=0;k<3;k+=2)d[k]=p[k]-a->feet[k];         /* (upon it, as Bounce has its user while nobody sees it: as from its place) */
    if(mvpose_len(d)<2.f)return 0;
    mvd_straight(a->feet,s);
    *angle=mvd_angle(s,d);
    return 1;
}
static int mvd_opposite(int w);
static int mvd_row_of(u32 i,int w) { return (mvd_turns[i].who==w || mvd_turns[i].who==2) && (!mvd_turns[i].size || mvd_turns[i].size==(mvp.giant?62:63)); }
/* Which way the sets placed on it point: where the script turns it to first. In a move on one other Pokemon that is the line
 * between the two in any case. The user of a move on several that its script leaves as it stands is turned all the same (mvd_meet), and what it throws,
 * and a view of it alone, goes with it. */
static void mvd_aim(int w)
{
    MvActor *a=&mvp.a[w];
    f32 s[3],angle=0.f;
    int own=0;
    mvd_straight(a->feet,s);
    memcpy(a->face,s,sizeof s);
    if(!mvd.wide)return;
    for(u32 i=mvd.turn0;i<mvd.turn1 && !own;i++)
        if(mvd_row_of(i,w) && mvd_turns[i].goal!=32){own=1;if(!mvd_goal(w,mvd_turns[i].goal,&angle))angle=0.f;}
    if(!w && !own && mvd_faces() && mvd_opposite(0)==17 && mvd_goal(0,17,&angle))mvd.aside=1;
    mvd_rotate(s,angle,a->front);
}
/* the cues of a move whose script has the bodies do otherwise with four on the field, instead of the ordinary ones */
static void mvd_bodies(void)
{
    mvcue_list=mvcue_games;
    for(u32 i=0;i<sizeof mvd_ranges/sizeof *mvd_ranges && mvd.on && mvd.script && mv.source==1;i++)
        if(mvd_ranges[i].nat==mv.nat){mvcue_list=mvd_cues;mvp.first=mvd_ranges[i].first;mvp.stop=mvp.first+mvd_ranges[i].count;}
}
/* (mvpose_begin's end) */
static void mvd_begin(void)
{
    if(!mvd.on)return;
    if(mvd.wide){mvd_home(0);if(!mvp.self)mvd_home(1);}
    mvd_aim(0);if(!mvp.self)mvd_aim(1);
    for(int k=1;k<=mvd.n;k++){
        mvd_turn(k);
        if(mvd_fill(mv.tgt)){
            MvActor *a=&mvp.a[1];
            f32 s[3];mvd_straight(a->feet,s);memcpy(a->front,s,sizeof s);memcpy(a->face,s,sizeof s);
            mvpose_body(a);
            a->cm=a->height/mvp.body;
            mvd_home(1);mvd_aim(1);
            mvp.touch=mvpose_clamp(.92f*(mvp.a[0].reach+a->reach),45.f*mvp.body,.8f*mvp.gap);
            mvd_turn(0);
        }else{mvd_turn(0);mvd.more[k-1].hits=0;}
    }
}
/* ---- who looks at whom ----
 * A foe in the other lane stands 37 degrees off the nose of the one that attacks it, and what a move throws goes along the line between the
 * two. The scripts turn the user to its target in two moves of three only, and in some of these long after it has begun to strike: the
 * flames of Flamethrower, the jets of Hydro Pump and the ray of Solar Beam left a body that looked past the target. So the user looks at its target
 * from the first tick on, through its wind-up and the blow and as long as the pictures are the move's own: at once where the first of these begins
 * on that tick, or nobody sees it, and where the move begins in the battle's own picture within MVD_TURNS ticks. (There a turn of the script's stays as
 * it is, if it has come by the time the user begins to act, or for no more than a third of a second it stands there looking elsewhere.) No script turns it
 * back in a picture of ours: a body was seen to swivel on its feet, or stood there for the rest of the move looking past the other. The one that is
 * struck looks at its attacker in the same way. In a move on several the user looks at the middle of those the move will strike. */
enum { MVD_TURNS = 10, MVD_SOON = 22 };
/* What hurts at a turn's end (host/moves_classic.inc: a trap, Nightmare, a curse, Leech Seed's drain) is nobody's attack, and the other one in it is no more
 * than a foe who stands there: there only the script turns them. (The other three are later calls of a move.) */
static int mvd_aftermath(void) { return mv.nat/10000u==5u && mv.nat!=50003u && mv.nat!=50311u && mv.nat!=50904u; }
/* What this one is to look at, as a goal of the tables; -1: nothing (a move on itself, the own side or the field). A move on all others begins on the user's
 * partner where the first foe has a guard up or cannot be hurt (Earthquake, with a bird over there): its user looks at the foes all the same. */
static int mvd_opposite(int w)
{
    if(mvp.self || mvd.kind==7 || mvd_aftermath())return -1;
    if(!mvd.wide)return 1-w;
    if((side_of_out(mv.user)==side_of_out(mv.tgt) && (w || mvd.whom!=4)) || (mvd.whom!=4 && mvd.whom!=5 && mvd.whom!=11))return -1;
    if(!w && mvpose_rides(0))return -1;             /* (on a wave it looks the way the wave goes, along the field) */
    return w ? (mvd.whom==11 ? -1 : 0) : 17;
}
/* from: the first tick that is played (a later strike of several begins in the middle of the script, turned as the one before it was); acts: by
 * then it has to look there; until: and up to then it does; shown: it is in the battle's own picture as the move begins */
static void mvd_meet(int w,int from,int acts,int until,int shown)
{
    MvActor *a=&mvp.a[w];
    const int goal=mvd_opposite(w);
    int before=-1,own=-1,soon=0;
    f32 angle;
    if(goal<0 || !mvd_faces() || !mvpose_matches(a))return;
    a->faces=until;
    for(u32 i=mvd.turn0;i<mvd.turn1;i++){
        const int at=mvd_turns[i].from,by=mvd_turns[i].to;
        if(!mvd_row_of(i,w) || mvd_turns[i].goal==32)continue;
        if(at<from || (before<0 && mvb_again()))before=mvd_turns[i].goal;
        else if(own<0 && at<=until){own=mvd_turns[i].goal;soon=at<=acts && by<=acts+MVD_TURNS && by<=from+MVD_SOON && (at==from || by>at+1 || mvd_cut(at));}
    }
    if(before<0 && soon && shown)return;
    if(before<0)before=own<0 ? goal : own;          /* (in a move on several its script may have it look at one of them) */
    if(!mvd_goal(w,before,&angle))return;
    a->look.from[0]=0.f;a->look.to[0]=angle;a->look.begin=from;a->look.end=from+(shown?MVD_TURNS:0);a->look.curve=mv.source==4?15:3;      /* (the sine, both ways) */
    a->looks=1;
    if(mvfx_log())colo_log("moves doubles: move-%u: %s %d looks at %s from %d on (it acts at %d), %.0f degrees%s\n",mv.nat,w?"target":"user",mvd.at,before==17?"the middle of them":"the other",from,acts,(double)angle,shown?", in the picture":"");
}
/* it is turned to whom it has to look at, and stays so as long as the move's last picture does (host/move_motion.inc, mvpose_draw_after) */
static int mvd_keeps(int w)
{
    const int goal=mvd.on && mvd_faces() ? mvd_opposite(w) : -1;
    f32 angle;
    return goal>=0 && mvd_goal(w,goal,&angle) && fabsf(remainderf(mvp.a[w].yaw-angle,360.f))<10.f;
}
/* c10, c11, c6: this body turns, about its own feet, to another or to the middle of several, and back */
static void mvd_look(int w,int prev,int f)
{
    MvActor *a=&mvp.a[w];
    if(!mvd.on)return;
    f32 v[3],eye[3];
    for(u32 i=mvd.turn0;i<mvd.turn1;i++){
        const int at=mvd_turns[i].from;
        f32 goal;
        if(at<=prev || at>f || !mvd_row_of(i,w) || !mvd_goal(w,mvd_turns[i].goal,&goal))continue;
        if(mvd_turns[i].goal==32 && mvd_faces() && (at<=a->faces || mvtime_lens(at,eye)))continue;
        mvpose_track(&a->look,at,v);
        f32 by=fmodf(goal-v[0],360.f);
        if(by>180.f)by-=360.f;
        if(by<-180.f)by+=360.f;
        a->look.from[0]=v[0];a->look.to[0]=v[0]+by+mvd_turns[i].more;a->look.begin=at;a->look.end=mvd_turns[i].to;a->look.curve=mvd_turns[i].ease;
        a->looks=mvd_turns[i].goal!=32;
    }
    /* (the script leaves it to the battle to turn it back: with the camera. A last picture of ours stays to the end: then it turns back after that, mvpose_draw_after) */
    if(a->looks && f>=(int)mv.frames-14 && f>=a->look.end && !(mvd_faces() && mvtime_lens((int)mv.frames-1,eye))){
        mvpose_track(&a->look,f,v);
        a->look.from[0]=fmodf(v[0],360.f);
        if(a->look.from[0]>180.f)a->look.from[0]-=360.f;
        if(a->look.from[0]<-180.f)a->look.from[0]+=360.f;
        a->look.to[0]=0.f;a->look.begin=f;a->look.end=f+12;a->look.curve=0;a->looks=0;
    }
    mvpose_track(&a->look,f,v);
    if(mvd.script)a->yaw=v[0];              /* (a move without a script for four keeps the turn of the actors' own steps, */
    else a->yaw+=v[0];                      /* counted from where it looks: mvpose_event, c10) */
    f32 s[3];mvd_straight(a->feet,s);
    mvd_rotate(s,a->yaw,a->face);
}
/* A place of the script for a body in a move on several: along the field as far from the other side's line as our field has it,
 * to the side by its own size about its home and by the lanes' distance from there to the middle of the field. */
static void mvd_ground(int w,int end,const f32 p[3],f32 at[3])
{
    const MvActor *a=&mvp.a[w],*b=&mvp.a[1-w];
    const f32 own=w ? mvp.body : a->unit, off=a->feet[0]*mvp.fx[0]+a->feet[2]*mvp.fx[2], dx=p[0]-a->home[0], e=fabsf(dx);
    f32 side=own*e, along;
    if(dx*a->home[0]<0.f){const f32 u=fminf(e,MVD_ASIDE)/MVD_ASIDE;side=own*fminf(e,MVD_ASIDE)+(fabsf(off)-own*MVD_ASIDE)*u*u+fabsf(off)/MVD_ASIDE*fmaxf(0.f,e-MVD_ASIDE);}
    if(dx<0.f)side=-side;
    if(mvp.friends || mvp.self)along=mvpose_clamp(own*(p[2]-a->home[2]),-.6f*mvp.gap,.6f*mvp.gap);
    else{
        f32 o[3];mvpose_track(&b->way,end,o);
        const f32 z=p[2]-o[2], ahead=w?-1.f:1.f;
        const f32 there=(b->feet[0]-a->feet[0])*mvp.fz[0]+(b->feet[2]-a->feet[2])*mvp.fz[2];
        along=there+(z*ahead>=0.f ? ahead*mvpose_apart(fabsf(z),own) : -ahead*mvp.touch/MV_TOUCH*fminf(fabsf(z),2.f*MV_TOUCH));
    }
    for(int k=0;k<3;k+=2)at[k]=a->feet[k]+along*mvp.fz[k]+side*mvp.fx[k];
}
/* every further target through this step, by the first one's own code */
static void mvd_actors(int prev,int f)
{
    for(int k=1;k<=mvd.n;k++){mvd_turn(k);mvpose_actors(prev,f,1);}
    mvd_turn(0);
}
static int mvd_of_root(gptr root,gptr model)
{
    for(int k=0;k<mvd.n && mvd.on;k++)if(!mvd.at && mvd.more[k].a.actor && ((root && mvd.more[k].a.root==root) || (model && mvd.more[k].a.model==model)))return k+1;
    return 0;
}
static void mvd_speed_back(void)
{
    for(int k=1;k<=mvd.n;k++){mvd_turn(k);if(mvp.a[1].held)mvpose_speed(1,1.f);}
    mvd_turn(0);
}

/* ---- who is seen ---- */
enum { MVD_USER, MVD_TARGET, MVD_OTHER, MVD_TRAINER };
/* Sword has its giants stand far behind the field, and its lens passes before them. Here a giant stands in his partner's row, and the
 * view from over there at the target was of his back alone (Rock Slide, from tick 50 to its end; on the other side of the lane it was
 * the same: mvc_beset). Whoever takes no part in the move and stands before those that a view of ours is about, over most of it, is
 * out of that view, from cut to cut, as the scripts have the others out of most of theirs. The dry run finds them (mvtime_veil);
 * nobody who is struck is ever one. COLO_MOVES_FX_VEILS=0: as before. */
static int mvd_veiled(gptr seq,int f)
{
    for(int i=0;i<mvd_veil.n && mvp.hide;i++)if(mvd_veil.v[i].seq==seq && f>=mvd_veil.v[i].from && f<mvd_veil.v[i].to)return 1;
    return 0;
}
static int mvd_row_for(u32 i,int role,int place)
{
    const int who=mvd_hides[i].who;
    if(who==16)return role<=MVD_OTHER;
    if(who==15)return role==MVD_OTHER;
    if(who==17)return role==MVD_TRAINER;
    return who<2 ? role==who : role<=MVD_OTHER && who==place;
}
/* Shown at tick f, as the script has it. Who comes back is drawn from the next picture on: told a tick before (the camera
 * has just cut to it), unless the script takes it away on that very tick (as in mvpose_step). Its c262 is a second word on
 * the matter, which outlasts it: one that its first turn has taken out of reach is in sight again only when both say so.
 * Most scripts have the others back on the tick on which they go back to the battle's own view (mvd_ends). Our last shot
 * mostly stays to the end of the move instead, and a foe popped up in it, before the cut (Fly's first turn: in the empty
 * field): then they come with the cut, which is the end. In the same way they leave with our first own view where that begins
 * before the script's (mvd_opens): the lens stands beside one alone then, and a giant partner had it go over its head, to look
 * straight down (Close Combat, Aura Sphere). And whom it takes away on the way from the battle's view to one of them, just before
 * it is there, leaves with our cut where that glide is one (Dragon Breath): else a partner vanished in the close-up. */
static void mvd_alone(int f,int to)
{
    if(!mvd.on || (mvd.there==to && mvd.cut<=f))return;
    mvd.cut=f;mvd.there=to;
}
/* Our picture cuts where the script glides, a little before or after it takes the others away or has them back: they go and come
 * with that cut then. Else a foe vanished out of a shot that stayed (Acrobatics: 8 ticks before the cut to the target), or popped
 * up in it (Astral Barrage: one tick after). 0: no cut within MVD_NEAR ticks. */
enum { MVD_NEAR = 12 };
static int mvd_with(int at,int back)
{
    if(mvd_cut(at))return at;
    for(int k=1;k<=MVD_NEAR && back;k++)if(mvd_cut(at-k))return at-k;
    for(int k=1;k<=MVD_NEAR;k++)if(mvd_cut(at+k))return at+k;
    return 0;
}
/* the shot of that tick stays to the end */
static int mvd_last_shot(int at)
{
    for(int k=at;k<=(int)mv.frames;k++)if(mvd_cut(k))return 0;
    return 1;
}
/* whether the script has an even sheet over the whole picture at that tick: who goes or comes under it need not wait for our next cut (Calm Mind takes everybody
 * away in its black; a giant partner's wing stood on the black stage for five ticks more) */
static f32 mvf_sheet(int r,s32 f,int black);       /* (host/move_fell.inc) */
static int mvd_covered(int at)
{
    static struct { u32 key; int at,is; } was[8];
    static u32 n;
    const u32 key=(mv.started<<10)^mv.nat^((u32)mv.r<<28);
    if(mv.r<0 || dmh_off("COLO_MOVES_FX_COVERED"))return 0;
    for(int i=0;i<8;i++)if(was[i].key==key && was[i].at==at)return was[i].is;
    const u32 i=n++&7u;
    was[i].key=key;was[i].at=at;
    return was[i].is=mvf_sheet(mv.r,at,0)>=.97f;
}
static int mvd_shown(int role,int place,int f)
{
    int on=1,lasts=1;
    for(u32 i=mvd.hide0;i<mvd.hide1;i++)
        if(mvd_hides[i].who==20+role && mvd_hides[i].at-(mvd_hides[i].shown && mvd_hides[i].at>0)<=f)lasts=mvd_hides[i].shown;
    if(!lasts)return 0;
    for(u32 i=mvd.hide0;i<mvd.hide1;i++){
        int at=mvd_hides[i].at;
        if(!mvd_row_for(i,role,place) || (mvd_hides[i].size && mvd_hides[i].size!=(mvp.giant?62:63)))continue;
        if(role==MVD_OTHER && !mvd_hides[i].shown && at<=mvd.early && (mvd.cam || !f))at=0;
        if(role==MVD_OTHER && !mvd_hides[i].shown && mvd.cam && mvd.there>0 && at>mvd.cut && at<=mvd.there+2)at=mvd.cut;
        if(role==MVD_OTHER && mvd_hides[i].shown && mvd.cam && mvd.back>0 && at>=mvd.back-1 && at<=mvd.back+1 && mvd_holds(at) && f<(int)mv.frames)continue;
        if(role==MVD_OTHER && mvd.cam && at>0 && at==mvd_hides[i].at && !mvd_covered(at)){
            const int with=mvd_with(at,mvd_hides[i].shown);
            if(with)at=with;
            else if(mvd_hides[i].shown && at>=(int)mv.frames-40 && mvd_last_shot(at) && f<(int)mv.frames)continue;       /* (and with the last one, the battle's: mvd_closes) */
        }
        if(mvd_hides[i].shown && at>0){
            int gone=0;
            for(u32 j=mvd.hide0;j<mvd.hide1 && !gone;j++)gone=mvd_hides[j].at==mvd_hides[i].at && !mvd_hides[j].shown && mvd_row_for(j,role,place);
            at-=!gone;
        }
        if(at<=f)on=mvd_hides[i].shown;
    }
    return on;
}
static int mvd_place(gptr seq,int slot)
{
    for(int i=0;i<SLOTS;i++){
        const gptr o=g4.b[i].out;
        if(o && fightOutPokemon_GetSequencePtr(o)==seq)return (side_of_out(o)==side_of_out(mv.user)?3:4)+2*(slot-1);
    }
    return 0;
}
static int mvd_place_of(gptr seq)
{
    for(int k=0;k<12;k++)if(k%3 && seq && rd32(0x80478170u+16*(k/3)+4*(k%3))==seq)return mvd_place(seq,k%3);
    return 0;
}
/* the user and the targets */
static void mvd_hide(int f)
{
    extern void Sequence_SetVisibility(gptr seq,u32 visible);
    if(f>=(int)mv.frames)return;
    for(int k=0;k<=mvd.n;k++){
        mvd_turn(k);
        for(int w=k?1:0;w<2;w++){
            const MvActor *a=&mvp.a[w];
            if((w && mvp.self) || (!w && mvfx_hurt_row) || !mvpose_matches(a))continue;     /* (mvfx_hurt_row: colo_moves_fx_start has taken him out) */
            const int on=mvd_shown(w?MVD_TARGET:MVD_USER,mvd_place_of(a->seq),f);
            if(!on && !mv.hidden[w])dc_aside_back();
            if(!on && !mv.hidden[w] && rd8(a->seq+6)){Sequence_SetVisibility(a->seq,0);mv.hidden[w]=a->seq;}
            else if(on && mv.hidden[w]==a->seq){Sequence_SetVisibility(a->seq,1);mv.hidden[w]=0;}
            else continue;
            if(mvfx_log())colo_log("moves doubles: move-%u %s %d %s at %d\n",mv.nat,w?"target":"user",k,on?"shown":"hidden",f);
        }
    }
    mvd_turn(0);
}
static int mvd_seen(gptr seq,int f)
{
    int role=seq==mvp.a[1].seq && !mvp.self ? MVD_TARGET : seq==mvp.a[0].seq ? MVD_USER : MVD_OTHER;
    for(int k=0;k<mvd.n;k++)if(mvd.more[k].a.seq==seq)role=MVD_TARGET;
    if(role==MVD_OTHER && mvd_veiled(seq,f))return 0;
    if(!mvd.script)return role!=MVD_OTHER || mvp.spread || mvp.status;
    return !mvp.hide || mvd_shown(role,mvd_place_of(seq),f);
}
static int mvd_ours(gptr seq)
{
    int is=mvd.on && seq && (mv.hidden[0]==seq || mv.hidden[1]==seq);
    for(int k=0;k<mvd.n && seq;k++)is|=mvd.more[k].hidden==seq;
    for(int k=0;k<12 && mvd.on && seq;k++)is|=dxh_hidden[k]==seq;
    return is;
}
static int mvd_there(gptr seq)
{
    if(mvp.last<0)return rd8(seq+6);
    return (rd8(seq+6) || mvd_ours(seq)) && mvd_seen(seq,mvp.last);
}
/* A further target whom the script has back just after our cut counts in that view from its first tick on, as the first target
 * does: else the view of both was one of the user and the first, and jumped as the other came (Diamond Storm, 4 ticks). */
static int mvd_due(gptr seq)
{
    int cut=mvp.last;
    while(cut>0 && cut>mvp.last-MVD_NEAR && !mvd_cut(cut))cut--;
    if(!mvd.on || !mvd_cut(cut))return 0;
    for(int k=0;k<mvd.n;k++)
        for(int f=mvp.last+1;f<=cut+MVD_NEAR && mvd.more[k].a.seq==seq;f++)if(mvd_seen(seq,f))return 1;
    return 0;
}
/* A move is over: XD queues a picture's models a tick before it, so whom the last shot left out is shown again first, and the
 * camera goes on the next tick (as after a Max Move, dxh_update). Else the battle's first picture was without them. */
static int mvd_closes(int r)
{
    if(!mvd.on || mv.r!=r || mvd.closed)return 0;
    if(mvfx_live(r) && !mvtime_brings())return 0;      /* (a user still away (Fly, Dig) comes back a tick before the end: all the others then, too) */
    mvd.closed=1;
    mvfx_show_all();
    dxh_others(0,0,1);
    return 1;
}
/* XD draws whom the last picture's camera could see (GSmodel.cpp, _modelPreUpdate): after a cut a partner and the trainers were
 * a picture late, and after the last one, back to the battle's view, too. */
static int mvd_needs_draw(gptr model)
{
    int near=mvd.closed || mvp.last<1;
    if(!mvd.on)return 0;
    for(int k=0;k<=5 && !near;k++)near=mvd_cut(mvp.last+k);          /* (the next tick's; a move that hurries takes five at once) */
    for(int k=0;k<12 && near;k++){
        const gptr seq=rd32(0x80478170u+16*(k/3)+4*(k%3));
        if(seq && rd8(seq+6) && dxh_model_of_seq(seq)==model)return 1;
    }
    return 0;
}
static void mvd_show_all(void)
{
    extern void Sequence_SetVisibility(gptr seq,u32 visible);
    for(int k=0;k<mvd.n;k++){
        MvdTarget *m=&mvd.more[k];
        if(m->hidden && m->actor && fightOutPokemon_GetSequencePtr(m->actor)==m->hidden)Sequence_SetVisibility(m->hidden,1);
        m->hidden=0;
    }
}
/* Whom the script takes away with our next cut leaves a tick before it, as whoever comes back is told a tick before: the game settles
 * whom a picture holds before the move's own tick (_modelPreUpdate), and hidden on the tick of the cut he still stood in the first
 * picture after it (Meteor Mash, 58: the other foe, small behind the comet). Not where the move's clock stands still just there. */
static int mvd_leaves(int place,int f)
{
    return mvd.cam && mvd_cut(f+1) && mvb_clock(f+1)==f+1 && !mvd_shown(MVD_OTHER,place,f+1);
}
/* the trainers and who takes no part. The trainers are out of our own shots, as in a battle of one against one, and out of the
 * battle's as long as the script has them so; the others go by the script alone. Without one (Ultra Sun, Z-A, Let's Go) they
 * leave for our camera in a move for one, as before. */
static void mvd_others(int cam,int f)
{
    extern void Sequence_SetVisibility(gptr seq,u32 visible);
    const int over=f>=(int)mv.frames;
    mvd.cam=cam!=0;
    for(int k=0;k<12;k++){
        const gptr seq=rd32(0x80478170u+16*(k/3)+4*(k%3));
        int on=1;
        for(int j=0;j<mvd.n && seq;j++)if(mvd.more[j].a.seq==seq)on=2;
        if(seq && (seq==mvp.a[0].seq || seq==mvp.a[1].seq))on=2;
        if(on==1 && !over && seq){
            if(!(k%3))on=!cam && (!mvd.script || !mvp.hide || mvd_shown(MVD_TRAINER,0,f));
            else if(mvd.script){const int place=mvd_place(seq,k%3);on=!mvp.hide || (mvd_shown(MVD_OTHER,place,f) && !mvd_leaves(place,f));}
            else on=!(cam && !mvp.spread && !mvp.status);
            /* (told a tick before the cut, both ways, as mvd_leaves) */
            if(k%3 && cam && mvd_veiled(seq,mvd_cut(f+1) && mvb_clock(f+1)==f+1?f+1:f))on=0;
        }
        if(on){
            if(dxh_hidden[k]){
                if(mvfx_log() && k%3)colo_log("moves doubles: move-%u %08x is back at %d\n",mv.nat,dxh_hidden[k],f);
                Sequence_SetVisibility(dxh_hidden[k],1);dxh_hidden[k]=0;
            }
            continue;
        }
        if(dxh_hidden[k]==seq){if(rd8(seq+6))Sequence_SetVisibility(seq,0);continue;}
        dc_aside_back();
        if(dxh_hidden[k] || !rd8(seq+6))continue;
        Sequence_SetVisibility(seq,0);dxh_hidden[k]=seq;
        if(mvfx_log() && k%3)colo_log("moves doubles: move-%u %08x takes no part: away at %d\n",mv.nat,seq,f);
    }
}
