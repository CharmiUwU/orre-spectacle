/* A Pokemon behind its Substitute's doll does its moves itself (XD: the doll does them). As the script's line opens ("X used Y!") the doll
 * goes and the Pokemon stands in its place, does the move, and is behind its doll again right after the attack's last picture; the doll is
 * not broken, and no rule of the battle is touched: only which of the two models stands there.
 *
 * The changes are Scarlet's scenes es015 to es018 ("migawari" out, in, made, broken; Sword has the same four), frame by frame at 60 a second:
 *   out  the one that is seen is pressed flat to .4 of its height by 10, springs to 1.2 by 20, .8 by 30, 1 by 40; the doll is replaced by the
 *        Pokemon at 17, where the smoke begins
 *   in   the Pokemon shrinks to nothing from 7 to 15; the doll is there from 14 and grows from 15 to 31, its height .4 at 20, 1.2 at 30, .8 at
 *        40, 1 at 50; the smoke begins at 10
 *   made    Substitute: the Pokemon is pressed from 8, the doll stands in its place at 14 and springs, .1 at 18, 1.4 at 28, .4 at 38, 1.2 at 48,
 *        .8 at 58, 1 at 68; one smoke at 10, one about its foot at 30
 *   broken  the doll shrinks to nothing from 10 to 17, where its Pokemon stands there and springs as in out; one smoke at 10
 * WHEN the games play out and in is in their program, which can't be read here: that they frame each move of a Pokemon behind its doll, status
 * moves too, is how they are known to look. So is when they go on after a scene: here as soon as nobody moves in it any more, the smoke still
 * hanging (Scarlet's table of battle scenes has a length for raids only: the whole scenes, 90, 90, 90 and 119). The move Substitute has a scene
 * of its own, ew0164, but it is empty: made is what is seen. A Pokemon that comes out of its doll to go back (also by Roar) or to faint is shown
 * as in out: no script says so.
 * The smoke is Scarlet's: common-doll-out, -in, -made and -foot, -broken, if the effects' file has them, else that of Shed Tail (move-880),
 * whose two smokes are es016's but for 31 of the 1,456,672 bytes that the two bakes have.
 *
 * out costs no time: it plays in the line's own still shot of the user. in holds the script until the doll has sprung up and is seen (56 frames: the
 * next line cuts away), with a shot of the user if it isn't in the picture already; made 68, broken 40. A blow whose picture outlasts the lines
 * about it (Close Combat) is over before the doll breaks. The shots are fitted to the Pokemon, but where the doll is half as high again as it
 * (from about 40 cm down) all five have one fitted to the doll: else its head is above the picture, and Scarlet's smoke, which has one size for
 * everybody, fills it. out, left and broken stay in it until the smoke is gone (DOLL_CLEARS after it began), and the line's own shot doesn't take
 * its place (colo_doll_keeps, host/battlespeed.c); "faded!" has one of the Pokemon then. The text after made is about the doll: it has a shot of
 * its size, if its Pokemon is half as high again. A shot takes three steps to load, so it is loaded before the change and starts with it: nobody
 * else is seen in between. Kept as it was: Substitute itself; a move that is known to miss; COLO_BATTLE_SPEED=skip.
 * Only at the move's end does the doll come back after a move that takes its user out of the field or out of reach (U-turn, Fly), calls another
 * one, or goes on to further targets. One that leaves or faints before that doesn't get its doll back (colo_doll_gone).
 *
 * A doll counts for the field's measure (battleGridUpdate) as the Pokemon it stands for, or everybody would jump at each change.
 * Hooks: patches/series-xd/950-xd-substitute.patch: fightSeqExec (colo_doll_command, before each command of the battle's script),
 * fightOutPokemonCreateSequence (colo_doll_aside), fightWazaWzxTypeFuncMigawari (colo_doll_gone, colo_doll_made), battleGridUpdate
 * (colo_doll_class). COLO_DOLL_ATTACK=0: the doll does the moves; COLO_DOLL_FIELD=0: the doll counts by its own size.
 * COLO_DOLL_SCENES=0: made, broken and left as in XD (smoke, the bare floor, smoke); COLO_DOLL_STILL=0: the doll starts at each loss of its Pokemon.
 * COLO_DOLL_LOG=1: each change. */
#if COLO_XD
extern void GSthreadSwitch(void);
extern gptr GSmodelGetScalePtr(gptr model);
extern void GSmodelSetScale(gptr model, gptr scale);
extern void colo_waza_none_started(void);
extern gptr Sequence_LoadWaza(gptr seq, u32 id, u32 kind, u32 flag);
extern void WazaSequence_Start(gptr waza, int camera);

typedef struct { s8 from, to; f32 v; u8 ease; } DollKey;        /* ease: 0 even, 1 slowly at first, 2 slowly at last (the scripts' own) */
typedef struct {
    gptr out;                   /* the Pokemon's place in the battle */
    gptr doll, mon;             /* the doll's sequence, also while it is away; the Pokemon's own, while a change runs */
    s8 cls;                     /* the size class of the Pokemon (+0x50) */
    u8 aside, played, wait;     /* the doll is away; this move has been shown; the script waits for the attack's last picture */
    u8 struck;                  /* the strike that the script is at has begun (another one may follow: doll_more) */
    u8 again;                   /* a change of its Pokemon's form has made the doll anew: it is another sequence now */
    u8 ended;                   /* the substitute is over: broken, or its Pokemon came out of it to go back or to faint */
    u8 wide;                    /* its Pokemon comes out in a shot that is fitted to the doll */
    u8 kind, swapped, smoked;   /* the change that runs */
    u32 t0;
    f32 own[2][3];              /* the two models' scale as it was: the doll's, the Pokemon's */
    gptr whole[2];              /* their roots, while they are pressed */
} Doll;
enum { DOLL_OUT = 1, DOLL_IN, DOLL_MADE, DOLL_BROKEN, DOLL_OUT_END = 40, DOLL_IN_GONE = 15, DOLL_IN_END = 50, DOLL_IN_SEEN = 56, DOLL_MADE_SEEN = 68, DOLL_REST = 90, DOLL_CLEARS = 66 /* (a smoke is gone) */ };
static const u8 doll_smokes[] = { 0, 17, 10, 10, 10 }, doll_swaps[] = { 0, 17, 14, 14, 17 }, doll_ends[] = { 0, DOLL_OUT_END, DOLL_IN_END, 68, 40 };     /* (by kind) */
static Doll dolls[4];
static u32 doll_op;             /* the command that the script is at */

static int doll_log(void) { static int on = -1; if (on < 0) { const char* e = getenv("COLO_DOLL_LOG"); on = e ? atoi(e) : 0; } return on; }
static int doll_on(void) { static int on = -1; if (on < 0) on = !dmh_off("COLO_DOLL_ATTACK"); return on; }
static Doll* doll_find(gptr out) { for (int i = 0; out && i < 4; i++) if (dolls[i].out == out) return dolls + i; return 0; }
static Doll* doll_get(gptr out)
{
    Doll* d = doll_find(out);
    for (int i = 0; !d && i < 4; i++) if (!dolls[i].out) { d = dolls + i; memset(d, 0, sizeof *d); d->out = out; }
    return d;
}
static f32 doll_curve(const DollKey* k, int n, f32 v, f32 f)
{
    for (int i = 0; i < n && f > (f32)k[i].from; i++) {
        const f32 t = f >= (f32)k[i].to ? 1.f : (f - (f32)k[i].from) / (f32)(k[i].to - k[i].from);
        v += (k[i].v - v) * (k[i].ease == 1 ? t * t : k[i].ease == 2 ? 1.f - (1.f - t) * (1.f - t) : t);
    }
    return v;
}
static gptr doll_vec(void) { static gptr v; if (!v) v = colo_low_alloc(32); return v; }
static int doll_live(gptr seq)
{
    extern s32 wazaSequenceSysIsValidSequence(gptr seq);
    return seq && (wazaSequenceSysIsValidSequence(seq) & 0xFF) && dxh_model_of_seq(seq);
}
static void doll_own(Doll* d, int i)
{
    const gptr seq = i ? d->mon : d->doll, s = doll_live(seq) ? GSmodelGetScalePtr(dxh_model_of_seq(seq)) : 0;
    for (u32 k = 0; k < 3; k++) d->own[i][k] = s ? rdf32(s + 4 * k) : 1.f;
}
/* pressed or grown about its feet: the body as a whole, not each bone along its own axes (zfx_whole in host/xd_zfx.inc says why) */
static void doll_scale(Doll* d, int i, f32 whole, f32 high)
{
    const gptr v = doll_vec(), seq = i ? d->mon : d->doll;
    if (!v || !doll_live(seq)) return;
    const gptr model = dxh_model_of_seq(seq), root = rd32(model + ((rd32(model) & 0x80u) ? 0x14 : 0xc));
    const u32 flags = root ? rd32(root + 0x14) : 8u;
    if (high != 1.f && !(flags & 8u)) { wr32(root + 0x14, flags | 8u); d->whole[i] = root; }
    else if (high == 1.f && root && d->whole[i] == root) { wr32(root + 0x14, flags & ~8u); d->whole[i] = 0; }
    wrf32(v, d->own[i][0] * whole); wrf32(v + 4, d->own[i][1] * whole * high); wrf32(v + 8, d->own[i][2] * whole);
    GSmodelSetScale(model, v);
}
static void doll_smoke(Doll* d, int f)
{
    /* (each as large for every Pokemon but the making's first, which its script sizes to the user: AdjustScaleTarget) */
    static const CmKey own[4] = { { "common-doll-out", 90, -1, 0, 1, 0.f }, { "common-doll-in", 90, -1, 0, 1, 0.f }, { "common-doll-made", 90, -1, 0, 0, 0.f }, { "common-doll-broken", 119, -1, 0, 1, 0.f } },
                       foot = { "common-doll-foot", 90, -1, 0, 1, 0.f }, tail[2] = { { "move-880", 90, -1, 0, 1, 0.f }, { "move-880", 90, -1, 0, 0, 0.f } };
    if (d->smoked) return;
    if (!dxh_open()) { d->smoked = 1; return; }
    const CmKey* key = own + d->kind - 1;
    if (!dxh_place_key(key->name)) {            /* (Shed Tail's begins with it: the scenes' own begin at 0) */
        if (f < doll_smokes[d->kind]) return;
        key = tail + (d->kind == DOLL_MADE);
    }
    d->smoked = 1;
    const gptr now = fightOutPokemon_GetSequencePtr(d->out);
    if (key == own + DOLL_MADE - 1 && dxh_place_key(foot.name)) cmfx_play(d->out, 0, &foot);            /* (before it: the next one's sound ends this one's, also if it has none) */
    if (d->kind == DOLL_MADE && doll_live(d->mon)) fightOutPokemon_SetSequencePtr(d->out, d->mon);      /* (by the Pokemon's measure, not the doll's) */
    const int run = dxh_place_key(key->name) ? cmfx_play(d->out, 0, key) : -1;
    fightOutPokemon_SetSequencePtr(d->out, now);
    if (doll_log()) colo_log("doll: %08x: %s at %d, run %d\n", d->out, key->name, f, run);
}
/* the change is over, or ends now: whoever stands there is as large as ever */
static void doll_end(Doll* d)
{
    if (!d->kind) return;
    const int comes = d->kind == DOLL_IN || d->kind == DOLL_MADE ? 0 : 1;       /* (who stands there after it: 0 the doll, 1 the Pokemon) */
    const gptr seqs[2] = { d->doll, d->mon };
    doll_scale(d, 0, 1.f, 1.f);
    doll_scale(d, 1, 1.f, 1.f);
    if (doll_live(seqs[!comes])) Sequence_SetVisibility(seqs[!comes], 0);
    if (doll_live(seqs[comes]) && !d->swapped) Sequence_SetVisibility(seqs[comes], 1);
    d->kind = 0;
}
/* once a frame, before it is drawn */
void colo_doll_step(void)
{
    static const DollKey out[] = { { 0, 10, .4f, 0 }, { 10, 20, 1.2f, 1 }, { 20, 30, .8f, 0 }, { 30, 40, 1.f, 0 } },
                         in[] = { { 10, 20, .4f, 0 }, { 20, 30, 1.2f, 1 }, { 30, 40, .8f, 0 }, { 40, 50, 1.f, 0 } },
                         made[] = { { 8, 18, .1f, 0 }, { 18, 28, 1.4f, 2 }, { 28, 38, .4f, 0 }, { 38, 48, 1.2f, 1 }, { 48, 58, .8f, 0 }, { 58, 68, 1.f, 0 } },
                         goes[] = { { 7, 15, .0001f, 0 } }, grows[] = { { 15, 31, 1.f, 2 } }, breaks[] = { { 10, 17, .0001f, 0 } };
    for (Doll* d = dolls; d < dolls + 4; d++) {
        if (!d->kind) continue;
        const s32 f = (s32)(g8d_now() - d->t0);
        const int doll = d->kind == DOLL_IN || d->kind == DOLL_MADE;    /* (it comes; else it goes) */
        if (!doll_live(doll ? d->doll : d->mon) || f >= doll_ends[d->kind]) { doll_end(d); continue; }
        doll_smoke(d, f);
        const f32 high = d->kind == DOLL_IN ? doll_curve(in, 4, 1.f, (f32)f) : d->kind == DOLL_MADE ? doll_curve(made, 6, 1.f, (f32)f) : doll_curve(out, 4, 1.f, (f32)f);
        const gptr comes = doll ? d->doll : d->mon, leaves = doll ? d->mon : d->doll;
        if (f < doll_swaps[d->kind]) Sequence_SetVisibility(comes, 0);
        else if (!d->swapped) { d->swapped = 1; Sequence_SetVisibility(comes, 1); }
        if (doll_live(leaves)) Sequence_SetVisibility(leaves, f < (d->kind == DOLL_IN ? DOLL_IN_GONE : doll_swaps[d->kind]));
        doll_scale(d, 0, d->kind == DOLL_IN ? doll_curve(grows, 1, .01f, (f32)f) : d->kind == DOLL_BROKEN ? doll_curve(breaks, 1, 1.f, (f32)f) : 1.f, high);
        doll_scale(d, 1, d->kind == DOLL_IN ? doll_curve(goes, 1, 1.f, (f32)f) : 1.f, high);
    }
}
/* `made` takes the place of `old`, which goes on standing there out of the field's count */
static void doll_takes(gptr out, gptr old, gptr made)
{
    extern void Sequence_GetPosition(gptr seq, gptr vec), Sequence_SetPosition(gptr seq, gptr vec), Sequence_GetRotation(gptr seq, gptr vec), Sequence_SetRotation(gptr seq, gptr vec);
    const gptr v = doll_vec();
    Sequence_GetRotation(old, v + 16);
    battleGridReplacePokemon(old, made);
    battleGridUpdate();
    Sequence_GetPosition(made, v);
    Sequence_SetPosition(old, v);
    Sequence_SetRotation(old, v + 16);
    fightOutPokemon_SetSequencePtr(out, made);
}
static void doll_begins(Doll* d, u8 kind)
{
    doll_own(d, 0);
    doll_own(d, 1);
    d->kind = kind; d->swapped = d->smoked = 0; d->t0 = g8d_now();
    colo_doll_step();                           /* (its first picture may be drawn before the next frame's turn) */
}
/* a sequence of the game's starts on one of the two (WazaSequence_Start): it would leave out what belongs to one out of sight */
void colo_doll_starts(gptr owner, int now)
{
    static gptr shown;
    if (!now) { if (shown && doll_live(shown)) Sequence_SetVisibility(shown, 0); shown = 0; return; }
    for (Doll* d = dolls; owner && d < dolls + 4; d++)
        if (d->kind && (owner == d->doll || owner == d->mon) && doll_live(owner) && !rd8(owner + 6)) { Sequence_SetVisibility(owner, 1); shown = owner; }
}
static void doll_until(Doll* d, s32 frame) { for (int i = 0; i < 200 && (s32)(g8d_now() - d->t0) < frame; i++) GSthreadSwitch(); }
/* the Pokemon's model is not needed any more: it is behind its doll again */
static void doll_frees(Doll* d)
{
    const gptr mon = d->aside ? 0 : d->mon;
    if (!mon) return;
    doll_end(d);
    d->mon = 0;
    if (doll_live(mon) && mon != fightOutPokemon_GetSequencePtr(d->out)) { Sequence_SetVisibility(mon, 0); Sequence_Free(mon); }
}

/* the game's own shot of a Pokemon that something is said of (0x57 shows nothing else), fitted to the model it has now; `bar`: with its HP bar */
static const CmKey doll_key = { "the doll", 90, -1, 0, 1, 0.f };
static void doll_shot(Doll* d, u8 bar)
{
    extern void fightSeqFightOutPokemonEffect(u16 id, gptr out, u8 wait, u8 open_menu);
    cm_shot = &doll_key;
    fightSeqFightOutPokemonEffect(0x57, d->out, 0, bar);
    cm_shot = 0;
}
/* The same, fitted to the one that comes. Loading it takes three pictures: with the other one gone already they were of somebody else (after a Max Move
 * the giant, for a twentieth of a second). So it is loaded before the change (Sequence_LoadWaza(its model, 0x57, 4, 0)) and begins with it */
static void doll_shows(Doll* d, gptr shot, u8 bar)
{
    extern s32 wazaSequenceSysIsValidWaza(gptr waza);
    extern u32 fightFloor_GetFightType(u32 floor);
    extern void fightMenuFightOutPokemonOpenStatusMenu(gptr out, u32 type, u32 flag);
    extern void fightMenuFightOutPokemonCloseStatusMenuAnotherMine(u32 menu, gptr out, u32 type, u32 wait, u32 flag);
    if (!shot || !(wazaSequenceSysIsValidWaza(shot) & 0xFF)) { doll_shot(d, bar); return; }
    cm_shot = &doll_key;
    WazaSequence_Start(shot, 1);
    cm_shot = 0;
    if (!bar) return;
    const u32 type = fightFloor_GetFightType(0) & 0xFF;
    fightMenuFightOutPokemonOpenStatusMenu(d->out, type, 1);
    fightMenuFightOutPokemonCloseStatusMenuAnotherMine(0, d->out, type, 0, 1);
}

/* (host/battlespeed.c) the line's own shot of the user: it doesn't take the place of the one that is fitted to the doll */
int colo_doll_keeps(gptr waza)
{
    const gptr owner = rd32(waza + 0x24);
    for (const Doll* d = dolls; owner && d < dolls + 4; d++)
        if (d->out && d->wide && d->kind == DOLL_OUT && owner == d->mon && rd8(waza + 0xE) == 4 && rd16(waza + 0xC) == 0x9E) return 1;
    return 0;
}
/* how high the doll is, its Pokemon taken as 1; much: one of the two needs another shot than the other */
#define DOLL_MUCH 1.5f
static f32 doll_high(const Doll* d)
{
    MvActor doll, mon;
    const gptr now = fightOutPokemon_GetSequencePtr(d->out);
    fightOutPokemon_SetSequencePtr(d->out, d->doll);
    int both = cmfx_measure(&doll, d->out);
    fightOutPokemon_SetSequencePtr(d->out, d->mon);
    both = cmfx_measure(&mon, d->out) && both;
    fightOutPokemon_SetSequencePtr(d->out, now);
    if (both && doll_log()) colo_log("doll: %08x: the doll %.2f high, its Pokemon %.2f\n", d->out, (double)doll.height, (double)mon.height);
    return both ? doll.height / mon.height : 1.f;
}

static int doll_goes(Doll* d, int shot)
{
    const gptr doll = fightOutPokemon_GetSequencePtr(d->out);
    if (!doll_vec() || !doll_live(doll)) return 0;
    doll_frees(d);
    d->aside = 1;                               /* (what is made now is the Pokemon) */
    const u32 frame = GXPC_FrameCount();
    const gptr mon = fightOutPokemonCreateSequence(d->out, weather_now(), 0xFFFFFFFFu);
    if (!doll_live(mon)) { if (mon) Sequence_Free(mon); d->aside = 0; return 0; }
    Sequence_SetVisibility(mon, 0);             /* (not before its turn) */
    d->doll = doll; d->mon = mon; d->cls = (s8)rd8(mon + 0x50);
    const gptr wide = shot && doll_high(d) > DOLL_MUCH ? Sequence_LoadWaza(doll, 0x57, 4, 0) : 0;
    doll_takes(d->out, doll, mon);
    doll_begins(d, DOLL_OUT);
    d->wide = wide != 0;                        /* (Joltik: the smoke is as large as ever, IsAdjustScale False, and would fill the picture that is fitted to it) */
    if (wide) doll_shows(d, wide, 0);
    if (doll_log()) colo_log("doll: %08x comes out itself at step %u, frame %u (made in %u): doll %08x class %d, Pokemon %08x class %d\n", d->out, g8d_now(), GXPC_FrameCount(), GXPC_FrameCount() - frame, doll, (s8)rd8(doll + 0x50), mon, d->cls);
    return 1;
}
static void doll_returns(Doll* d, const char* why)
{
    static const CmKey stays = { "the doll's return", 90, -1, 0, 1, 0.f };
    const gptr mon = fightOutPokemon_GetSequencePtr(d->out);
    doll_end(d);
    d->aside = d->wait = 0; d->played = 1;
    if (!doll_live(d->doll)) d->doll = fightOutPokemonCreateSequence(d->out, weather_now(), 0xFFFFFFFFu);
    d->again = 0;
    if (!doll_live(d->doll) || !doll_live(mon) || d->doll == mon) return;
    d->mon = mon;
    const int seen = cmfx_seen(d->out), tops = doll_high(d) > DOLL_MUCH;
    if (doll_log()) colo_log("doll: %08x is behind it again at step %u, frame %u (%s)%s\n", d->out, g8d_now(), GXPC_FrameCount(), why, seen ? "" : ", a shot of it");
    const int was = cmfx_let_go();
    if (was != 1) cmfx_late(d->out, &stays, was);       /* (the attack's last picture stays, if it is of the user: as with a line's effect, colo_common_fx_message) */
    const int shot = was && (tops || !(was == 2 && seen));      /* (else the game's shot of the Pokemon, before the doll is there: it is as wide as that needs. Not by cmfx_shown: the camera is still the attack's) */
    const gptr wide = shot && tops ? Sequence_LoadWaza(d->doll, 0x57, 4, 0) : 0;
    if (shot && !tops) { doll_shot(d, 0); cmfx_hold_off(); }
    doll_takes(d->out, mon, d->doll);
    doll_begins(d, DOLL_IN);
    if (shot && tops) { doll_shows(d, wide, 0); cmfx_hold_off(); }
    doll_until(d, DOLL_IN_SEEN);                /* (its model goes later, doll_frees: the shot is still the one that was fitted to it) */
}

/* the Pokemon's own body while it goes behind its doll again: still seen, though the doll stands for it already (host/sleep_eyes.inc) */
static gptr doll_body(gptr out) { const Doll* d = doll_find(out); return d && (d->kind == DOLL_IN || d->kind == DOLL_MADE) && doll_live(d->mon) ? d->mon : 0; }

/* moves after which the user is not there, or not at once: the doll waits for the move's end */
static int doll_late(gptr out, u32 move)
{
    extern u8 wazaDB_GetRangeId(u16 id);
    static const u16 own[] = { 19, 91, 291, 340, 467, 507, 566,             /* Fly, Dig, Dive, Bounce, Shadow Force, Sky Drop, Phantom Force */
                               100, 226, 369, 521, 575, 812, 880, 881,      /* Teleport, Baton Pass, U-turn, Volt Switch, Parting Shot, Flip Turn, Shed Tail, Chilly Reception */
                               118, 119, 214, 267, 274, 382, 383,           /* Metronome, Mirror Move, Sleep Talk, Nature Power, Assist, Me First, Copycat */
                               882,                                         /* Tidy Up (it ends its own user's substitute too) */
                               251 };                                       /* Beat Up (its strikes are counted nowhere: they go through the party) */
    const u32 nat = move >= 355 + NEW_MOVE ? move - NEW_MOVE : move;
    (void)out;
    for (u32 i = 0; i < sizeof own / sizeof *own; i++) if (own[i] == nat) return 1;
    const u32 range = wazaDB_GetRangeId((u16)move) & 0xFF;
    return (range == 4 || range == 6) && (fightFloor_GetFightSideFightOutPokemonSideMax(0) & 0xFFFF) >= 2;      /* (everybody around: its further targets are to come) */
}
/* this use has another strike to come: the game's own count (WS_LOOP takes one off after each), a child after its parent (Parental Bond) */
static int doll_more(gptr out) { return mvb_count(out) > 1 || mvb_bond(out, fightTargetGetPtrAsNowFightType(0x12, 0)); }
/* the parent's strike is over and the child's is to come (what g6m_parental_bond asks): colo_gen4_move_ends, then colo_doll_over */
static int doll_child(gptr out) { return out == g4.mover && !g4.ended && g4.landed && g4.dealt && mvb_bond(out, fightTargetGetPtrAsNowFightType(0x12, 0)); }
/* the one it has struck has no HP left: it falls first */
static int doll_fells(gptr out) { const gptr foe = fightTargetGetPtrAsNowFightType(0x12, 0); return foe && foe != out && !alive(foe); }
static int doll_stands(gptr out) { return fightOutPokemonIsJoutaiDataId(out, 0x14) == 1 && fightOutPokemonGetJoutaiMigawariHp(out) > 0; }

/* it can go behind its doll again: it has one, has not fainted, and is not away in the air or under the ground */
static int doll_back(gptr out) { return doll_stands(out) && alive(out) && !(fightOutPokemonIsJoutaiKie(out) & 0xFFFF); }
/* the doll itself is what stands there (Shed Tail's status comes before its Pokemon has gone, and with another's model) */
static int doll_there(Doll* d)
{
    const gptr seq = d ? fightOutPokemon_GetSequencePtr(d->out) : 0;
    if (!d || !doll_stands(d->out)) return 0;
    if (d->again && doll_live(seq)) d->doll = seq;
    d->again = 0;
    return d->doll && seq == d->doll;
}
/* another Pokemon has come into its place, or it has lost its doll by itself */
static void doll_forgets(Doll* d)
{
    const gptr doll = d->aside ? d->doll : 0, out = d->out;
    doll_end(d);
    doll_frees(d);
    memset(d, 0, sizeof *d);
    if (doll_live(doll) && doll != fightOutPokemon_GetSequencePtr(out)) Sequence_Free(doll);
}

static void doll_command(u32 op)
{
    extern int colo_battle_skips(void);
    extern gptr fightOutPokemon_GetFightWazaPtr(gptr out);
    enum { LINE = 2, LINE2 = 3, ATTACK = 10, WAIT = 11, EFFECT = 22, EFFECT_DIRECT, EFFECT_INDIRECT, LOOP = 40, MOVE_END = 62, ALL_OVER = 74 };       /* (63 ends any script, also a Rocky Helmet's between two strikes) */
    doll_op = op;
    for (Doll* d = dolls; op != LINE && op != LINE2 && d < dolls + 4; d++) {
        if (!d->out || (s32)(g8d_now() - d->t0) <= DOLL_REST) continue;
        if (d->ended) doll_forgets(d);
        else if (d->mon && !d->aside) doll_frees(d);
    }
    if (!doll_on() || (op != LINE && op != LINE2 && op != ATTACK && !dolls[0].out && !dolls[1].out && !dolls[2].out && !dolls[3].out)) return;
    const gptr out = fightTargetGetPtrAsNowFightType(0x11, 0), pc = rd32(A_PC);
    const u32 flags = rd32(A_FLAGS);
    if (!out) return;
    for (Doll* d = dolls; d < dolls + 4; d++)      /* (it went with its Pokemon: U-turn) */
        if (d->out && !d->ended && !doll_stands(d->out) && (d->aside || fightOutPokemon_GetSequencePtr(d->out) != d->doll)) doll_forgets(d);
    for (Doll* d = dolls; (op == LINE || op == LINE2) && !(flags & 0x600) && d < dolls + 4; d++)      /* (whatever ended its move: not later than another one's) */
        if (d->aside && d->out != out && doll_back(d->out)) doll_returns(d, "another one's move begins");
    Doll* d = doll_find(out);
    const u32 move = fightOutPokemonGetUseWazaDataId(out) & 0xFFFF;
    if (doll_log() > 1) colo_log("doll: command %u at %08x, flags %x, %u strikes\n", op, pc, flags, mvb_count(out));
    if (op == LINE || op == LINE2 || op == ATTACK) {
        const gptr waza = fightOutPokemon_GetFightWazaPtr(out);
        const int line = op != ATTACK;
        if (d && line && !(flags & 0x600)) d->played = 0;
        if ((!d || !d->aside) && !(line && (flags & 0x600)) && !(!line && ((flags & 0x80) || (d && d->played && (flags & 0x200)))) && doll_there(d) &&
            !colo_battle_skips() && waza && (fightWazaIsHit(waza) & 0xFF) == 1) {
            const int seen = line || cmfx_seen(out);
            if (doll_goes(d, 1) && !seen && !d->wide) doll_shot(d, 0);      /* (a charging turn has no line before it, so no shot of its user) */
        }
        if (d) d->struck = !line;
        if (!line && d && d->kind) doll_until(d, d->kind != DOLL_OUT ? DOLL_IN_END : d->wide ? doll_smokes[DOLL_OUT] + DOLL_CLEARS : DOLL_OUT_END);
    }
    if (!d || !d->aside) return;
    if (op == LOOP && mvb_count(out) > 1) d->struck = 0;
    if (op == WAIT) { d->wait = rd8(pc + 1) >= 4 && rd8(pc + 1) != 0xFF; return; }
    const int over = op == MOVE_END, now = d->wait || op == EFFECT || op == EFFECT_DIRECT || op == EFFECT_INDIRECT || op == ALL_OVER;
    d->wait = 0;
    if (op == LINE || op == LINE2 || op == ATTACK || !(over || now)) return;
    if (!over && (!(flags & 0x400) || doll_late(out, move) || !d->struck || doll_more(out) || doll_fells(out) || (op == ALL_OVER && rd8(pc + 1) != 0))) return;
    if (over && doll_child(out)) return;
    if (doll_back(out)) doll_returns(d, over ? "the move is over" : "the attack is over");
}
/* the script is about to do a command (fightSeqExec) */
enum { DOLL_OP_MOVE = 10, DOLL_OP_FAINTS = 27, DOLL_OP_BACK = 76, DOLL_OP_TAKEN = 89 };
void colo_doll_command(u32 op)
{
    extern u32 colo_doll_scene(gptr out);
    doll_command(op);
    if (op != DOLL_OP_TAKEN || !doll_on()) return;
    /* Roar, Whirlwind: XD calls back whatever stands there, the doll too (WS_POKEDELACTOR). At a recall the Pokemon is seen first (WS_MODOSU_EFFECT): so here */
    Doll* d = doll_find(fightTargetGetPtrAsNowFightType(rd8(rd32(A_PC) + 1), 0));
    if (d && doll_there(d)) colo_doll_scene(d->out);
}
void colo_doll_over(gptr out)
{
    Doll* d = doll_find(out);
    if (d && d->aside && doll_on() && doll_back(out)) doll_returns(d, "the child's strike is over too");
}

/* a Pokemon behind its doll changes itself, not the doll. `how` 0: Mega Evolution and the like (cmd6_mega_fx); the doll is there again
 * after it, with COLO_DOLL_ATTACK=0 at once, else after the Pokemon's own move, which is what follows, or before another one's. 1: Dynamax
 * (g8d_dynamax), whose rule ends the substitute. 2: the Z-Power that opens its move (g6z_move_proceeds), in that line's shot of it.
 * COLO_DOLL_CHANGE=0: the doll changes, as before */
void colo_doll_leaves(gptr out, int how)
{
    extern int colo_battle_skips(void);
    static int on = -1;
    if (on < 0) on = !dmh_off("COLO_DOLL_CHANGE");
    Doll* d = on ? doll_find(out) : 0;
    const int skips = colo_battle_skips();
    if (!d || (how == 2 && (skips || !doll_on()))) return;
    if (!d->aside && doll_there(d) && doll_goes(d, 0) && how != 2) {
        if (!skips) doll_until(d, DOLL_OUT_END);
        doll_end(d);
    }
    if (how == 1 && d->aside) doll_forgets(d);
}
void colo_doll_comes(gptr out)
{
    Doll* d = doll_find(out);
    if (d && d->aside && !doll_on() && doll_back(out)) doll_returns(d, "its change is over");
}

/* fightOutPokemonCreateSequence: the Pokemon's own model, though it has a doll */
u32 colo_doll_aside(gptr out) { Doll* d = doll_find(out); if (d && !d->aside) d->again = 1; return d && d->aside; }
/* fightWazaWzxTypeFuncMigawari, for a doll that is made or gone (broken, or its Pokemon leaves or faints). 1: the Pokemon stands there itself already */
u32 colo_doll_gone(gptr out)
{
    Doll* d = doll_find(out);
    if (!d) return 0;
    const int aside = d->aside, passed = fightOutPokemonIsJoutaiDataId(out, 0x14) == 1;
    if (!aside) { doll_end(d); doll_frees(d); return 0; }
    if (doll_log()) colo_log("doll: %08x %s\n", out, passed ? "has come in with a doll" : "has lost its doll while it was out itself");
    doll_forgets(d);
    if (passed) return 0;                       /* (Baton Pass, Shed Tail: one is made for it) */
    colo_waza_none_started();
    return 1;
}
/* fightWazaWzxTypeFuncMigawari: a doll is made in its Pokemon's place; or it is over, broken by a blow, or its Pokemon comes out of it to go
 * back or to faint (that is es015 again, as before a move). 1: it is shown here */
u32 colo_doll_scene(gptr out)
{
    extern int colo_battle_skips(void);
    static int on = -1;
    if (on < 0) on = !dmh_off("COLO_DOLL_SCENES");
    const gptr old = fightOutPokemon_GetSequencePtr(out);
    const int taken = doll_op == DOLL_OP_TAKEN, made = !taken && fightOutPokemonIsJoutaiDataId(out, 0x14) == 1, leaves = taken || doll_op == DOLL_OP_FAINTS || doll_op == DOLL_OP_BACK;
    Doll* d;
    if (!on || colo_battle_skips() || !doll_vec() || !doll_live(old) || !(d = doll_get(out))) return 0;
    doll_end(d);
    doll_frees(d);
    memset(d, 0, sizeof *d);
    d->out = out; d->aside = taken;             /* (its status goes with it later: what is made now is the Pokemon) */
    const gptr now = fightOutPokemonCreateSequence(out, weather_now(), 0xFFFFFFFFu);
    if (!doll_live(now)) { if (now) Sequence_Free(now); memset(d, 0, sizeof *d); return 0; }
    Sequence_SetVisibility(now, 0);             /* (not before its turn) */
    d->doll = made ? now : old; d->mon = made ? old : now; d->again = 0;
    d->cls = (s8)rd8(d->mon + 0x50);
    const f32 high = doll_high(d);
    const int tops = high > DOLL_MUCH, small = made && doll_op == DOLL_OP_MOVE && high < 1.f / DOLL_MUCH;
    const gptr shot = !made || tops ? Sequence_LoadWaza(tops ? d->doll : now, 0x57, 4, 0) : 0;          /* (as large as the higher one needs) */
    while (!made && colo_moves_fx_wait(4) == 1) GSthreadSwitch();               /* (as the script waits for an attack's end: it has a limit of its own) */
    const int seen = made && cmfx_seen(out);
    if (doll_log()) colo_log("doll: %08x: it is %s at step %u, frame %u%s\n", out, made ? "made" : leaves ? "left" : "broken", g8d_now(), GXPC_FrameCount(), seen ? "" : ", a shot of it");
    cmfx_let_go();
    if (made && !seen && !tops) doll_shot(d, 0);        /* (fitted to the Pokemon, before the doll is there) */
    d->aside = d->ended = !made;
    doll_takes(out, old, now);
    const u8 kind = made ? DOLL_MADE : leaves ? DOLL_OUT : DOLL_BROKEN;
    doll_begins(d, kind);
    if (!made || tops) doll_shows(d, shot, !made && !leaves);
    cmfx_hold_off();
    doll_until(d, made ? DOLL_MADE_SEEN : tops ? doll_smokes[kind] + DOLL_CLEARS : DOLL_OUT_END);
    if ((small || (tops && kind == DOLL_BROKEN)) && d->out == out) { doll_shot(d, 0); cmfx_hold_off(); }    /* ("made a SUBSTITUTE!", "faded!": in the other's shot the one it is about is a dot) */
    colo_waza_none_started();                   /* (the script waits for nothing else) */
    return 1;
}
/* only the Pokemon behind it loses HP (hail, poison, recoil, a drain): the doll sits still */
int colo_doll_still(gptr out)
{
    static int on = -1;
    if (on < 0) on = !dmh_off("COLO_DOLL_STILL");
    const Doll* d = doll_find(out);
    return on && out && doll_stands(out) && !(d && d->aside);
}

void colo_doll_made(gptr out, gptr old, gptr made)
{
    Doll* d = doll_find(out);
    if (fightOutPokemonIsJoutaiDataId(out, 0x14) != 1) { if (d) memset(d, 0, sizeof *d); return; }
    if (!doll_live(old) || !doll_live(made) || !(d = doll_get(out))) return;
    memset(d, 0, sizeof *d);
    d->out = out; d->doll = made; d->cls = (s8)rd8(old + 0x50);
}
/* battleGridFindMaxModelSize: whom the field is measured by */
s32 colo_doll_class(gptr seq, s32 own)
{
    static int on = -1;
    if (on < 0) on = !dmh_off("COLO_DOLL_FIELD");
    for (int i = 0; on && seq && i < 4; i++) if (dolls[i].out && dolls[i].doll == seq) return dolls[i].cls;
    return own;
}
/* the battle ends or begins: what nobody has any more goes (unless the game has given all of it back already) */
static void doll_reset(void)
{
    for (Doll* d = dolls; d < dolls + 4; d++) if (d->out) doll_forgets(d);
    memset(dolls, 0, sizeof dolls);
}
#endif
