/* ---- The game's own 354 moves in the moves table ----
 * Included by moves_fx.inc (its table, run and motions), which asks here wherever it looks a row up or starts one.
 *
 * National 1 to 354 are the game's own ids. From 355 on the id is the number + 20, after XD's 20 Shadow moves (355 to
 * 374), which are nobody's row and keep what they have; so do Z-Moves and Max Moves, whose scripts are others.
 *
 * What a call plays. The later moves borrow a script that calls for the animation (WS_WAZA_EFFECT) once a hit. The game's
 * own scripts call for it wherever a part of it is due, and what a second call shows is the move's kind
 * (fightWazaWzxTypeFunc..., the move's row; colo_waza_wzx_kind): another hit or another target, all of it again (Normal:
 * those go as the later moves' do), or what was left of the one animation (the HP that Giga Drain brings back, Dream
 * Eater, Perish Song on each Pokemon in turn, a Growl's second listener). A row has all of that in its one timeline, so
 * the rest of it is not started again: the script goes on. If the game's own animation played the first part it plays
 * the others too.
 *
 * The animation's turn (0x16002, the script's). A move with two of them has row n for turn 1 and row 10000 + n for turn 0,
 * as the later moves have; without the latter turn 0 is the game's own, never row n. These are the moves that charge (kind
 * Tame: Razor Wind, Fly, Solar Beam, Dig, Skull Bash, Sky Attack, Dive, Bounce: the strike is n), Brick Break (n breaks a
 * screen), Curse (10174 the Ghost's, 174 the others'), Future Sight and Doom Desire (10000 + n the use, n the landing).
 * Fly, Dig, Dive and Bounce leave the user out of reach: the row puts it out of sight, it stays so (the game's own way with
 * Dig and Dive; its Fly and Bounce hang the model over the field instead, series-xd 917), and the strike's row brings it
 * back where Sword's does. Those two turns belong together: one row without the other and both are the game's own.
 *
 * The game's own stays: Substitute and Transform (their animation puts another model in the Pokemon's place: a row has
 * none to put there), and whatever has no row.
 *
 * Rows (national n):  n  the move;  10000+n  the animation's turn 0 of the moves above;  20000+n .. 50000+n  the calls after
 * the first, where they show something else (another hit's, Explosion's on each target);  20311 30311 40311 50311 Weather
 * Ball in the sun, hail, a sandstorm, rain;  in place of the game's own effect by number (colo_moves_fx_effect): 50000+n
 * at the end of a turn (the hurt of a trapping move, of Nightmare, of Curse, Leech Seed, Ingrain, a Wish come true), 60264
 * Focus Punch's tightening of the focus before the turn, 174, 248 and 353 as above.
 *
 * Switches: COLO_MOVES_FX_CLASSIC=0 (every one of the 354 as in 2005), COLO_MOVES_FX_KEEP=20,164,... (these national
 * numbers, old or new, keep the game's own), COLO_MOVES_FX_TEST_MAP=53:424,10019:10566,19:566 (tests: a row number plays
 * another's row, with that one's camera, cues, hides and sound). */
enum { CLASSIC_LAST = 354 };
/* (colo_waza_wzx_kind, series-xd 917: which of the game's functions plays the move) */
enum { WZX_NONE, WZX_NORMAL, WZX_TWO_TURNS, WZX_SCREENS, WZX_DRAIN, WZX_RETURN, WZX_ONCE, WZX_MODEL };
extern u32 colo_waza_wzx_kind(u32 waza);
int colo_moves_fx_start(u32 waza, gptr attacker, gptr defender, u32 hit_index);
static struct {
    gptr first;        /* this use's row was a first turn that ends out of reach: whose */
    gptr leaves;       /* the same of the run that plays: it can outlast its use (move_timing.inc) */
    gptr own;          /* this use plays the game's own animation: whose */
    u32 key;           /* this use's row of a move that has two by the animation's turn: its later calls keep it */
    gptr sky[4];       /* out of sight after a first turn that the game itself would have left hanging over the field */
} classic;
static void classic_new_use(void) { classic.first = classic.own = 0; classic.key = 0; }

/* the game's id of a national number, or of a variant of it (n0000 + number) */
static u32 mvfx_game_id(u32 nat) { const u32 n = nat % 10000u; return n <= CLASSIC_LAST ? n : n + 20u; }
/* the move, or a variant of it, is one of the game's own (as colo_moves_fx_start is told it: a game id + n0000) */
static int classic_is(u32 waza) { const u32 id = waza % 10000u; return id >= 1 && id <= CLASSIC_LAST && waza < 65536u; }
static int mvfx_kept(u32 nat)
{
    const char* e = getenv("COLO_MOVES_FX_KEEP");
    for (const char* p = e; p && *p;) {
        char* end;
        const long v = strtol(p, &end, 10);
        if (end == p) break;
        if ((u32)v == nat) return 1;
        p = *end ? end + 1 : end;
    }
    return 0;
}
/* the row that stands for a row number: itself, but for a test's map */
static u32 classic_row(u32 number)
{
    static struct { u16 from, to; } map[128];
    static int n = -1;
    if (n < 0) {
        n = 0;
        for (const char* p = getenv("COLO_MOVES_FX_TEST_MAP"); p && *p && n < 128;) {
            char* end;
            const long from = strtol(p, &end, 10);
            if (end == p || *end != ':') break;
            p = end + 1;
            const long to = strtol(p, &end, 10);
            if (end == p) break;
            if (from > 0 && from < 65536 && to > 0 && to < 65536) { map[n].from = (u16)from; map[n].to = (u16)to; n++; }
            p = *end ? end + 1 : end;
        }
        if (n) colo_log("moves fx: a test's map: %d rows stand for others\n", n);
    }
    for (int i = 0; i < n; i++) if (map[i].from == number) return map[i].to;
    return number;
}
static int classic_has(u32 number) { return mvfx_row(classic_row(number)) != 0; }
/* the first turn leaves the user out of reach, where the second finds it (487, 586: Shadow Force, Phantom Force) */
static int classic_away(u32 id) { return id == 19 || id == 91 || id == 291 || id == 340 || id == 487 || id == 586; }

/* WS_WAZA_EFFECT: the row (the game's id, + n0000 for a variant) this call is for. turn: the animation's own count of it (0x16002), hit: the use's (0x160a1) */
static u32 classic_key(u32 id, u32 turn, u32 hit)
{
    u32 v = 0;
    if (dmh_off("COLO_MOVES_FX_CLASSIC") || !mvfx_load()) return id;
    const u32 kind = colo_waza_wzx_kind(id);
    if (kind == WZX_TWO_TURNS) return turn == 1 ? id : id + 10000u;
    if (kind == WZX_SCREENS || id == 174 || id == 248 || id == 353) {   /* (Brick Break's script counts the screens there: 0 none) */
        if (classic.key % 10000u != id) classic.key = turn ? id : id + 10000u;   /* (each call raises the count) */
        return classic.key;
    }
    if (id == 311) {
        const u32 w = weather_now();
        v = w == 1 ? 2 : w == 4 ? 3 : w == 3 ? 4 : w == 2 ? 5 : 0;   /* sun, hail, sandstorm, rain */
    } else if (hit) {
        for (v = hit < 4 ? hit + 1 : 5; v >= 2 && !classic_has(v * 10000u + id); v--);
        if (v < 2) v = 0;
    }
    return v && classic_has(v * 10000u + id) ? id + v * 10000u : id;
}
/* A drain's script calls for the animation once more when the HP goes back to the user, Trick's when its target has its turn
 * (Switcheroo, Skill Swap, Mimic, Sketch, Dream Eater): odd calls of a use. Of an older move or a newer one, the row has shown
 * that already. (Parental Bond's strike is a blow of its own, whatever its number: with it there are two of both.) */
static int classic_way_back(u32 id, u32 hit)
{
    const u32 kind = colo_waza_wzx_kind(id);
    return (kind == WZX_DRAIN || kind == WZX_RETURN) && (hit & 1u) && !g6m_bond_now;
}
/* A row is there: does this call start it? -1 yes, 0 the game's own animation plays, 1 the row has shown this part already */
static int classic_part(u32 waza, u32 nat, gptr attacker, gptr defender, u32 hit)
{
    const u32 id = waza % 10000u, kind = colo_waza_wzx_kind(id);
    if (dmh_off("COLO_MOVES_FX_CLASSIC") || kind == WZX_MODEL) return 0;
    if (classic_away(id) && (!classic_has(id) || !classic_has(10000u + id))) return 0;
    if (!hit || waza >= 20000u || kind == WZX_NORMAL || kind == WZX_TWO_TURNS || kind == WZX_SCREENS) return -1;
    if ((kind == WZX_DRAIN || kind == WZX_RETURN) && !classic_way_back(id, hit)) return -1;
    if (mvfx_cast != attacker || mv.nat != nat) return classic.own == attacker ? 0 : -1;   /* (Spit Up counts from its stock) */
    if ((mv.flags & 5u) || (mv.r != -1 && defender != mv.tgt)) return -1;   /* (another target: colo_moves_fx_start has these) */
    if (mvfx_log()) colo_log("moves fx: move-%u part %u: its one timeline had it\n", nat, hit);
    mv.mine = 1;
    return 1;
}
/* Sword's scripts have two visibilities: their own (c14, the table's steps) and one that outlasts them (c262: who, shown), by
 * which a first turn puts its user out of reach and the strike gives it back. A Pokemon is in sight while both say so. The
 * table has the first only, so here is what the second changes in it (of its 14 uses in 679 scripts; the others say the same
 * as c14): from this tick on the row's user is out of sight, or not before it. */
static const struct { u16 row; s16 tick; u8 shown; } classic_lasting[] = {
    { 10019, 23, 0 }, { 10091, 72, 0 }, { 10291, 63, 0 }, { 10340, 74, 0 }, { 340, 103, 1 },   /* Fly, Dig, Dive, Bounce */
    { 100, 142, 0 }, { 10566, 123, 0 },                                                         /* Teleport, Phantom Force */
};
static void classic_lasting_steps(void)
{
    enum { MORE = sizeof classic_lasting / sizeof classic_lasting[0] };
    u8* all = realloc(mvt.hide, 8u * (mvt.hides + MORE));
    if (!all) return;
    mvt.hide = all;
    for (u32 k = 0; k < MORE; k++) {
        const u16 row = classic_lasting[k].row;
        const s16 tick = classic_lasting[k].tick;
        const u8* m = mvfx_row(row);
        int there = 0;
        if (!m || m[27] != 1) continue;   /* (Sword's only) */
        for (u32 i = 0; i < mvt.hides; i++) {
            u8* h = all + 8 * i;
            if (dxh_be16(h) != row || h[4] || (s16)dxh_be16(h + 2) < tick) continue;
            h[5] = classic_lasting[k].shown;
            there |= (s16)dxh_be16(h + 2) == tick;
        }
        if (there) continue;
        const u8 step[8] = { row >> 8, row & 0xFF, tick >> 8, tick & 0xFF, 0, classic_lasting[k].shown, 0, 0 };
        memcpy(all + 8 * mvt.hides++, step, 8);
    }
}
static void classic_forget(gptr out) { for (int i = 0; i < 4; i++) if (classic.sky[i] == out) classic.sky[i] = 0; }
static void classic_keep(gptr out) { for (int i = 0; i < 4; i++) if (!classic.sky[i]) { classic.sky[i] = out; break; } }
/* a run is set up (mv has it): the user may have been out of sight since its first turn. The row's own step brings it back; a
 * row without one, or without steps at all (Ultra Sun's), brings it back at once: before that one's player looks who is in
 * sight. (Sky Drop's player hides and shows the two itself.) */
static void classic_started(u32 waza)
{
    extern void Sequence_SetVisibility(gptr seq, u32 visible);
    const gptr seq = fightOutPokemon_GetSequencePtr(mv.user);
    classic.first = classic.leaves = waza / 10000u == 1u && classic_away(waza % 10000u) ? mv.user : 0;
    classic_forget(mv.user);
    if (waza == 100u) { classic.leaves = mv.user; classic_keep(mv.user); }   /* (Teleport: it is gone, and the battle over) */
    if (!seq || rd32(seq + 8) != 1 || rd8(seq + 6) || (mv.source == 3 && !classic_is(waza))) return;
    int back = 0;
    for (u32 i = 0; i < mvt.hides && mv.source != 3 && !dmh_off("COLO_MOVES_FX_HIDE"); i++) {
        const u8* h = mvt.hide + 8 * i;
        if (dxh_be16(h) == mv.nat && !h[4] && h[5] && (s16)dxh_be16(h + 2) < (s32)mv.frames) back = 1;
    }
    if (back) mv.hidden[0] = seq; else Sequence_SetVisibility(seq, 1);
    if (mvfx_log()) colo_log("moves fx: move-%u: its user was out of sight, back %s\n", mv.nat, back ? "at the row's own step" : mv.source == 3 ? "before its player starts" : "now");
}
static void classic_refused(void) { classic.first = classic.leaves = 0; }   /* no run after all: the game's own plays */
/* The first turn is over: who the row has put out of sight stays so. The end of the move's script (WS_WKC_ACT 10 and 11)
 * is the judge of it: still out of reach, or back in sight. (It can come before the run's own end: move_timing.inc.) */
static int classic_stays_away(void) { return classic.leaves && classic.leaves == mv.user; }
/* That run ends: its user went by a motion of the row (up, or into the ground) that ends with it, so it is hidden from here
 * on and does not stand there again until the script comes to WS_WKC_ACT 10 */
static void classic_ended(void)
{
    extern void Sequence_SetVisibility(gptr seq, u32 visible);
    const gptr seq = classic_stays_away() ? fightOutPokemon_GetSequencePtr(mv.user) : 0;
    classic.leaves = 0;
    if (!seq || rd32(seq + 8) != 1 || !rd8(seq + 6)) return;
    Sequence_SetVisibility(seq, 0);
    if (mvfx_log()) colo_log("moves fx: move-%u: its user stays out of sight from its end on\n", mv.nat);
}

/* (series-xd 917) WS_WKC_ACT 10: the user is out of reach in the air. The game's own first turn has hung it there; a row has not:
 * 1 = it goes out of sight, as with Dig and Dive */
int colo_moves_fx_away(gptr out)
{
    if (!out || mvfx_cast != out || classic.first != out) return 0;
    classic_forget(out);
    classic_keep(out);
    return 1;
}
/* The game's own animation plays now (WS_WAZA_EFFECT, own 1) or the Pokemon faints (WS_KIZETSU): it does so in sight */
void colo_moves_fx_back(gptr out, int own)
{
    extern void Sequence_SetVisibility(gptr seq, u32 visible);
    if (own) classic.own = out;
    mvb_let_go(own ? "the game's own animation" : "a faint");
    for (int i = 0; i < 4; i++) {
        if (!out || classic.sky[i] != out) continue;
        const gptr seq = fightOutPokemon_GetSequencePtr(out);
        classic.sky[i] = 0;
        if (seq && rd32(seq + 8) == 1) Sequence_SetVisibility(seq, 1);
    }
}
/* who a Pokemon that something of the other side still holds shows as the one who did it: a living foe */
static gptr classic_foe(gptr of)
{
    extern gptr fightTargetGetPtr(u32 kind, gptr pokemon, u32 side);
    extern u32 fightFloor_GetFightType(u32 floor);
    const u32 type = fightFloor_GetFightType(0) & 0xFF;
    const gptr foe = fightTargetGetPtr(0xF, of, type);
    return foe && (fightOutPokemonCheckFightOut(foe) & 0xFF) == 1 ? foe : fightTargetGetPtr(0x10, of, type);
}
/* A row at a turn's end is about one of them, `who`: he is hurt, or takes root, or dreams badly. The bar of whom the turn's end had been about before stood over
 * it until the blow (75 ticks of Whirlpool; all of Nightmare and Ingrain, whose text is said after them), and the picture after it was the battle's last one, of
 * both or of the other: "JOLTIK absorbed nutrients with its roots!" over Lugia. So his bar comes with the row, and his picture after it (mvfx_struck). Not
 * the bar in Future Sight and Doom Desire: they begin with the one who foresaw it, and his comes with the blow, as in a move's own turn. COLO_TURN_VIEWS=0:
 * as before. (The views of the rows themselves: mvc_turn_view, host/move_camera_play.inc) */
static int mvfx_turn_row(u32 row, gptr user, gptr who)
{
    extern void colo_result_bar(gptr out, int quick);
    extern void colo_result_bar_next(gptr out);
    mvfx_about = dmh_off("COLO_TURN_VIEWS") ? 0 : who;
    const int plays = colo_moves_fx_start(row, user, who, 0);
    if (plays != 1) mvfx_about = 0;
    if (!mvfx_about) return plays;
    if (row > 50000u) colo_result_bar(who, 0); else colo_result_bar_next(who);
    return 1;
}
/* The later games' texts at a turn's end that are said without an effect (build_say), and so stood over whatever the waiting camera was at: the back of a
 * Groudon at "The battlefield returned to normal.", the foe at "X's TAUNT wore off!". 1: about the whole field or a side; 0x11, 0x19: about the one the script
 * has there (host/battlespeed.c, turn_said). COLO_TURN_VIEWS=0: as before */
int colo_turn_text(u32 message)
{
    static const u16 all[] = { M_TRICK_ROOM_ENDS, M_GRAVITY_ENDS, M6_TERRAIN_ENDS, M6_WONDER_ROOM_ENDS, M6_MAGIC_ROOM_ENDS, M6_MUD_SPORT_ENDS, M6_WATER_SPORT_ENDS,
                                M6_RAINBOW_ENDS, M6_SEA_OF_FIRE_ENDS, M6_SWAMP_ENDS, M7_AURORA_VEIL_ENDS };
    static const u16 his[] = { M_TAUNT_ENDS, M_MAGNET_RISE_ENDS, M_HEAL_BLOCK_ENDS, M_HEAL_BLOCKED, M_EMBARGO_ENDS };
    if (dmh_off("COLO_TURN_VIEWS")) return 0;
    for (u32 i = 0; i < sizeof all / sizeof *all; i++) if (message == MSG(all[i])) return 1;
    for (u32 i = 0; i < sizeof his / sizeof *his; i++) if (message == MSG(his[i])) return B_ATTACKER;
    return message == MSG(M6_TELEKINESIS_ENDS) ? 0x19 : 0;     /* (whom the text names, the floor's 0x4B) */
}
/* What Sword plays between two texts of a move, as a row of its own: 20712 (ew712_only), what Spectral Thief steals runs over the floor to its user before
 * the blow. The script waits for its end (ws_wait_animation). COLO_MOVES_FX_THEFT=0, or no such row in the table: the text alone, as before */
static void mvfx_scene(u32 row, gptr user, gptr target)
{
    if (dmh_off("COLO_MOVES_FX_THEFT") || !user || !target || !mvfx_load() || !mvfx_row(row)) return;
    mvfx_new_use();
    colo_moves_fx_start(row + 20u, user, target, 0);
}
/* WS_FIGHT_EFFECT, the game's effects by number (0x100 + n: WS_STATUS_EFFECT2, a state's): some are a move's, played outside
 * its own turn. 1 = a row plays instead.
 * who: the Pokemon the effect is on; attacker, defender: the script's two */
static int cmfx_next_is(u32 message);      /* (host/common_fx.inc) */
/* the row of a G-Max move's hurt at a turn's end while its script runs (g8d_hurts, host/gen8_dynamax.inc); 0: the port's other hurts borrow the same number */
static u32 mvfx_hurt_row;
static int mvfx_turn_has(u32 row)
{
    return mvfx_load() && (classic_is(row) ? !dmh_off("COLO_MOVES_FX_CLASSIC") && classic_has(row)
                                           : row % 10000u >= 375u && row <= 65535u && mvfx_row(row - 20u));   /* (a later trap: the number + 20) */
}
int colo_moves_fx_effect(u32 effect, gptr who, gptr attacker, gptr defender)
{
    extern u16 fightOutPokemonGetIdBuffJoutaiDataId(gptr out, u32 state);
    u32 row = 0;
    gptr user = who, target = who;
    mvb_let_go("another effect");
    if (!who || !mvfx_load()) return 0;
    switch (effect) {
    case 0x06:   /* a trapping move hurts, one of the later ones too: the state (0xE) knows which. The trapper is on the other side */
        row = 50000u + fightOutPokemonGetIdBuffJoutaiDataId(who, 0xE); user = classic_foe(who); break;
    case 0x117: row = 50171; user = classic_foe(who); break;   /* (WS_STATUS_EFFECT2's state) Nightmare hurts */
    case 0x118: row = 50174; user = classic_foe(who); break;   /* a Ghost's curse does */
    case 0x0E: row = 50073; user = defender; break;   /* Leech Seed: the script's second is the one it feeds */
    case 0x12: row = 248; user = attacker; break;
    case 0x13: row = 353; user = attacker; target = defender; break;
    case 0x14: row = 60264; break;
    case 0x15: row = cmfx_next_is(0x4ECE) ? 50275 : 0; break;     /* "absorbed nutrients with its roots!" (the port's own healing borrows the number: Aqua Ring, a terrain's, a wish come true) */
    case 0x16: row = 50273; break;
    case 0x18: row = mvfx_hurt_row; user = classic_foe(who); break;
    case 0x1A: row = (fightOutPokemonGetUseWazaDataId(who) & 0xFFFF) == 174 ? 174 : 0; break;
    default: return 0;
    }
    if (!mvfx_turn_has(row)) return 0;
    if (!user || (fightOutPokemonCheckFightOut(user) & 0xFF) != 1) user = target;
    mvfx_new_use();
    return effect == 0x14 || effect == 0x1A ? colo_moves_fx_start(row, user, target, 0) : mvfx_turn_row(row, user, target);
}
