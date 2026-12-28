/* Moves that strike several times (included by moves_fx.inc). COLO_MOVES_FX_BLOWS=0: one run of the script for the whole use where it
 * holds all strikes, and the battle's own shot between two strikes, as before; COLO_MOVES_FX_BLOWS_NOT=154,198: so for these alone.
 *
 * Sword's command 265 names, for each hit of the battle, the part of the script that belongs to it: six pairs of ticks, one a
 * hit. Most scripts have the same pair for each (the whole script); nine have one blow after the other (mvblows). Hit n plays its
 * part and nothing else. Each part is whole in itself: it begins with the script's own reset of the camera, no effect, model or
 * colour of one reaches into the next, so a part is a run of its own whose clock begins at the part's first tick.
 * Between two hits of one use (the HP bar, "A critical hit!", an ability) Sword does not go to the battle's own shot: the last
 * picture of the part stays until the next strike starts. The use's last strike lets go of it as any move does; so do a miss, a faint,
 * another effect, the next move, and a time limit. */
enum { MVB_WHOLE=1, MVB_WAIT=600 };
typedef struct { s16 from,to,hit; } MvBlow;
static const struct { u16 nat; u8 n; MvBlow b[6]; } mvblows[]={
    { 154, 5, { { 0,42,22 }, { 44,82,62 }, { 84,122,102 }, { 124,162,142 }, { 164,204,182 } } },                /* Fury Swipes */
    { 167, 3, { { 0,42,10 }, { 44,90,50 }, { 92,131,98 } } },                                                    /* Triple Kick */
    { 198, 5, { { 0,140,78 }, { 200,340,278 }, { 400,540,478 }, { 0,140,78 }, { 200,340,278 } } },               /* Bone Rush */
    { 458, 2, { { 0,59,24 }, { 60,100,64 } } },                                                                  /* Double Hit */
    { 530, 2, { { 0,52,14 }, { 53,102,64 } } },                                                                  /* Dual Chop */
    { 541, 5, { { 0,58,34 }, { 59,92,68 }, { 93,126,102 }, { 127,160,136 }, { 161,203,170 } } },                 /* Tail Slap */
    { 813, 3, { { 0,52,16 }, { 54,118,74 }, { 120,190,140 } } },                                                 /* Triple Axel */
    { 814, 2, { { 0,50,14 }, { 52,120,64 } } },                                                                  /* Dual Wingbeat */
    { 818, 3, { { 0,116,64 }, { 118,184,132 }, { 186,250,200 } } },                                              /* Surging Strikes */
};
/* the whole script for each hit */
static const u16 mvblows_whole[]={ 24,31,42,155,251,292,331,333,350,594,742,751,799,888,911 };
static struct {
    int on;                         /* the run is a strike of such a move */
    int from,to;                    /* its part of the script (to 0: all of it) */
    int more;                       /* the battle has another one for it */
    int bond;                       /* the two are a parent's and its child's (Parental Bond) */
    int again;                      /* this is not the use's first strike */
    int stay;                       /* the tick whose picture stays */
    u32 since;                      /* the battle has gone on: since this tick of the clock */
    u32 asked;                      /* the script has come to the next strike at this tick; without a run it missed */
    u32 first;                      /* the use's first strike: when it began */
    gptr user,tgt[2],model[2];
    u16 nat;
    f32 radius[2],reach[2],wide[2]; /* the two as they stood before the first strike (0: not measured) */
    f32 center[2][3];int ready[2];  /* and where the middle of each was (mvpose_place) */
} mvb;
static int mvb_off(u32 nat)
{
    if(dmh_off("COLO_MOVES_FX_BLOWS"))return 1;
    const char *not=getenv("COLO_MOVES_FX_BLOWS_NOT");
    for(const char *p=not;p && *p;p=strchr(p,',')?strchr(p,',')+1:0)if(strtoul(p,0,10)==nat%10000u)return 1;
    return 0;
}
static int mvb_listed(u32 nat,const MvBlow **parts,int *n)
{
    *parts=0;*n=0;
    if(mvb_off(nat))return 0;
    nat%=10000u;
    for(u32 i=0;i<sizeof mvblows/sizeof *mvblows;i++)if(mvblows[i].nat==nat){*parts=mvblows[i].b;*n=mvblows[i].n;return 1;}
    for(u32 i=0;i<sizeof mvblows_whole/sizeof *mvblows_whole;i++)if(mvblows_whole[i]==nat)return 1;
    return 0;
}
/* the use is over: whatever its last strike has left on the picture goes as soon as that one is through */
static void mvb_let_go(const char *why)
{
    if(mvb.more && mvfx_log())colo_log("moves blows: move-%u lets go: %s\n",mvb.nat,why);
    mvb.more=0;
}
/* the script has come to a move's animation: colo_moves_fx_start follows in this tick, unless it misses */
static void mvb_asks(void) { mvb.asked=g8d_now(); }
/* a strike of the use whose last one plays, or stays on the picture: it starts by itself */
static int mvb_next(gptr attacker,u32 nat,u32 hit_index)
{
    /* (a drain's way back is a cue of its own between a parent's strike and its child's) */
    return mvb.on && mvfx_cast==attacker && mvb.user==attacker && mvb.nat%10000u==nat%10000u && hit_index>mv.hit_index && (!mvb.bond || g6m_bond_now);
}
extern gptr fightOutPokemon_GetFightWazaPtr(gptr out);
/* how many strikes the battle has for this use, this one with it: the game counts them down after each (WS_LOOP) */
static u32 mvb_count(gptr attacker)
{
    extern u8 fightWaza_GetKaisuu(gptr waza);
    const gptr waza=attacker?fightOutPokemon_GetFightWazaPtr(attacker):0;
    return waza?fightWaza_GetKaisuu(waza)&0xFFu:0;
}
/* Beat Up counts none: its command goes through the party (WS_HUKURODATAKI), and ServerWork's first byte is where it looks next. Is there
 * another one for it? Asked as it asks. */
static int mvb_beat(gptr attacker)
{
    extern gptr fightFloorGetFightOutPokemonPtrToFightTrainerPtr(gptr floor,gptr out);
    extern gptr fightTrainer_GetHeroPtr(gptr trainer);
    extern u32 heroGetStatus(gptr hero,u32 what,u32 index);
    extern gptr fightTrainerCheckTemotiPokemonFightEntry(gptr trainer,gptr pokemon);
    extern u8 fightPokemonCheckValid(gptr fp);
    extern gptr fightPokemonGetPokemonPtr(gptr fp);
    extern u8 pokemonCheckFightOut(gptr pokemon);
    extern u8 pokemonIsJoutaiNormal(gptr pokemon);
    const gptr trainer=attacker?fightFloorGetFightOutPokemonPtrToFightTrainerPtr(0,attacker):0, hero=trainer?fightTrainer_GetHeroPtr(trainer):0;
    if(!hero)return 0;
    for(u32 i=rd8(wsa(A_RESULT-5u));i<6;i++){
        const gptr entry=fightTrainerCheckTemotiPokemonFightEntry(trainer,heroGetStatus(hero,3,i));
        if(!entry || !fightPokemonCheckValid(entry))continue;
        const gptr p=fightPokemonGetPokemonPtr(entry);
        if(colo_gen6_beat_up_member_ok(attacker,p,pokemonCheckFightOut(p)==1 && pokemonIsJoutaiNormal(p)==1))return 1;
    }
    return 0;
}
/* Parental Bond: the child strikes after its parent, with the whole script again. What can be told before the first has landed of what
 * g6m_parental_bond asks (host/gen6_mega.inc); a move on several is left alone. */
static int mvb_bond(gptr attacker,gptr defender)
{
    if(!colo_gen4_rules() || g6m_bond_now || !attacker || !defender || defender==attacker || !alive(attacker) || !alive(defender) ||
            g6_ability_of(attacker)!=AB6_PARENTAL_BOND)return 0;
    const u32 move=fightOutPokemonGetUseWazaDataId(attacker)&0xFFFF, national=g6_national(move);
    const u32 power=wazaGetStatus(0,move,7,0)&0xFFFF, range=wazaGetStatus(0,move,5,0)&0xFF;
    if(mvb_off(national) || national==742 || range==4 || range==6 || g6m_bond_skips(national))return 0;
    /* (these charge first: no blow is dealt then, and none follows; the rules' own list ends with generation 7) */
    if(national==669 || national==800 || national==905)return 0;
    return power>1 || (power==1 && (national==732 || national==741 || national==912));
}
/* Does the battle have another strike after this one? One that takes the last of the target's HP is the last. */
static int mvb_more(gptr attacker,gptr defender)
{
    extern s32 fightWaza_GetDamage(gptr waza);
    if(mvb_count(attacker)<2 && !mvb_bond(attacker,defender) && !(mvb.nat%10000u==251u && mvb_beat(attacker)))return 0;
    const gptr waza=fightOutPokemon_GetFightWazaPtr(attacker);
    if(!waza)return 0;
    if(mvb.bond && fightWaza_GetDamage(waza)<=0)return 0;       /* (False Swipe at the last HP: the child strikes after a blow that took some) */
    const gptr p=defender && defender!=attacker?fightOutPokemonGetPokemonPtr(defender):0;
    return !p || (s32)fightOutPokemonGetJoutaiMigawariHp(defender)>0 || fightWaza_GetDamage(waza)<(s32)(pokemonGetStatus(p,0,0x83,0)&0xFFFF);
}
/* colo_moves_fx_start: mv is filled from the row. again: mvb_next said so */
static void mvb_new(u32 hit_index,int again)
{
    const MvBlow *parts;
    int n;
    again=again && mvb.on;
    /* (a use that strikes once, by the battle's own rules, shows its whole script) */
    const int bond=again?mvb.bond:mvb_count(mv.user)<2 && mvb_bond(mv.user,mv.tgt);
    const int on=(mvb_listed(mv.nat,&parts,&n) && (again || mvb_count(mv.user)>1 || (mv.nat%10000u==251u && mvb_beat(mv.user)))) || bond;
    if(!on || !again)memset(&mvb,0,sizeof mvb);
    mvb.from=mvb.to=mvb.more=mvb.stay=0;mvb.since=mvb.asked=0;
    if(!on)return;
    if(!mvb.on){mvb.on=1;mvb.first=g8d_now();}
    mvb.user=mv.user;mvb.nat=mv.nat;mvb.bond=bond;mvb.again=again;
    mvb.more=mvb_more(mv.user,mv.tgt);
    mv.flags&=~4u;                  /* (one timeline that holds all strikes: no more) */
    if(!n || bond)return;
    const MvBlow b=parts[hit_index%(u32)n];
    if(b.from>=(int)mv.frames)return;
    mvb.from=b.from;mvb.to=b.to<(int)mv.frames?b.to:(int)mv.frames-1;
    mv.hit=mv.tfr=(u16)b.hit;
}
/* ... after mvtime_new: the run begins at the part's first tick, and its player goes no further than its last */
static void mvb_started(int r)
{
    if(!mvb.on)return;
    if(mvb.to){
        mve.hit=mv.tfr=mv.hit;mve.press=0;mve.ahead=mvb.from;mve.part=1;
        if(r>=0){
            dxh_w(r,DX_W_START,(u32)mvb.from|(dxh_rw(r,DX_W_START)&0x10000u));dxh_w(r,DX_W_FRAME,(u32)mvb.from);
            dxh_w(r,DX_W_ON,1u|(u32)(mvb.to+1)<<16);
        }
    }
    if(mvfx_log())colo_log("moves blows: move-%u strike %u: %d to %d, hit at %d, %s\n",mv.nat,mv.hit_index,mvb.from,mvb.to?mvb.to:mv.frames,
        mve.hit,mvb.more?"another follows":"the last");
}
/* ... after mvpose_begin: what lies before the part is not its own */
static void mvb_begun(void)
{
    if(!mvb.on)return;
    if(mvb.to){
        const int launch=mvb.from+(int)mvp.launch%(mvb.to-mvb.from+1);
        mvp.last=mvb.from-1;
        if(mvb.from)mvp.launch=mvp.opening=(u32)(launch<mv.hit-4?launch:mvb.from);
    }
    for(int w=0;w<(mvp.self?1:2);w++){      /* (a later strike would measure them in the middle of a motion) */
        MvActor *a=&mvp.a[w];
        if(mvb.tgt[w]!=a->actor || mvb.model[w]!=a->model){mvb.tgt[w]=a->actor;mvb.model[w]=a->model;mvb.reach[w]=a->reach;mvb.wide[w]=a->wide;mvb.radius[w]=0.f;mvb.ready[w]=0;}
        else {
            a->reach=mvb.reach[w];a->wide=mvb.wide[w];
            /* (a body is kept near where its middle was at first: Fearow, still high up from its last swoop, stayed there) */
            if(mvb.ready[w]){memcpy(a->center,mvb.center[w],sizeof a->center);a->ready=1;}
        }
    }
    mv.ug=mvpose_fx(&mvp.a[mvp.self?0:1]);
}
/* mvfx_camera, on its first tick: how far a body reaches round its feet */
static f32 mvb_radius(int w,gptr out,f32 r)
{
    if(!mvb.on || w<0 || w>1 || !out || mvb.tgt[w]!=out)return r;
    if(!(mvb.radius[w]>0.f))mvb.radius[w]=r;
    return mvb.radius[w];
}
static int mvb_from(void) { return mvb.on?mvb.from:0; }
static int mvb_again(void) { return mvb.on && mvb.again; }
/* a view of both closes in on the target at the tick of the blow: at the use's last one, if there are several (-1: it does not) */
static int mvb_push(int push) { return !mvb.on || !mvb.to ? push : mvb.more ? -1 : mv.hit+10; }
/* the picture that stays: before the script's own way back to the battle's shot at its very end */
static int mvb_stay(void)
{
    if(mvb.to)return mvb.to;
    int f=(int)mv.frames-1;
    for(int k=0;k<4 && f>1;k++)if(mvd_cut((int)mv.frames-1-k))f=(int)mv.frames-2-k;
    return f;
}
/* the tick of a run's pictures: it stands at the part's end, and while the battle has another strike to give */
static int mvb_clock(int f)
{
    if(!mvb.on)return f;
    for(int w=0;w<2;w++)if(!mvb.ready[w] && mvp.a[w].ready && mvb.model[w]==mvp.a[w].model){memcpy(mvb.center[w],mvp.a[w].center,sizeof mvb.center[w]);mvb.ready[w]=1;}
    const int last=mvb.to?mvb.to:mvb.more?mvb_stay():0x7fffffff;
    return f<last?f:last;
}
/* mvtime_over, f with its lead: is this strike through? -1: the move's own rule says. The target's flinch is seen, and whoever is
 * away comes back a tick before the view does */
static int mvb_over(int f)
{
    if(!mvb.on || !mvb.to)return -1;
    if(mvb.more)return f>=mvb.to;
    return f>=mvb.to && f>=mv.hit+28 && !mvtime_back();
}
/* the strike is through, and its picture stays: the run lives on */
static int mvb_holds(void)
{
    if(!mvb.on || !mvb.more)return 0;
    const u32 now=g8d_now();
    if(!mvb.since)mvb.since=now;
    if(mvb.asked && now>mvb.asked+1u){mvb_let_go("the next strike missed");return 0;}
    if(now-mvb.since>MVB_WAIT){mvb_let_go("nothing more came");return 0;}
    return 1;
}
/* the sound of a part ends with it, unless nothing of the script comes after */
static u32 mvb_sound(u32 end) { return mvb.on && mvb.to && mvb.to+1<(int)mv.frames ? (u32)mvb.to+2u : end; }
