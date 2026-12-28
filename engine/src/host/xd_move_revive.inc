/* Revival Blessing. XD swaps its FightPokemon records when a member comes
 * out, so the request's party position becomes a stable *entry* before any
 * switches. A choice without a member, an automatic turn or a called move picks the
 * first eligible party position when the move resolves. */
enum { SP11_REVIVE_CHECK = 192, SP11_REVIVE_APPLY, SP11_REVIVE_MSG = 0xE080 };
extern u8 fightPokemonCheckValid(gptr fp);
extern gptr fightPokemonGetNicknamePtr(gptr fp);
extern gptr fightTrainerGetFightPokemonPtrToFightOutPokemonPtr(gptr trainer, gptr fp);
extern void fightOutPokemonInit(gptr out);

/* A fainted member is normally on the bench. In doubles its empty field slot
 * can still reference it until the end-of-turn replacement. Never select a
 * live, unentered, reserved for replacement, egg or snagged member. */
static int sp11_revive_candidate(gptr trainer, gptr fp)
{
    if (!fp || !fightPokemonCheckValid(fp) || (pokemonGetStatus(fp, 0, 0xD2, 0) & 0xFF)) return 0;
    gptr p = fightPokemonGetPokemonPtr(fp);
    if (!p || pokemonBiosGetTamagoFlag(p) || (pokemonGetStatus(p, 0, 0x6E, 0) & 0xFFFF) == 0x19C ||
        (pokemonGetStatus(p, 0, 0x83, 0) & 0xFFFF) || !(pokemonGetStatus(p, 0, 0x87, 0) & 0xFFFF)) return 0;
    gptr out = fightTrainerGetFightPokemonPtrToFightOutPokemonPtr(trainer, fp);
    return !out || (fainted_waiting(out) && (s16)pokemonGetStatus(out, 0, 0x121, 0) < 0);
}

/* Bridge helpers. Entry zero is a real party member. A zero selection in
 * the volatile state therefore means automatic choice. Switch-in and battle
 * start clear it, and a move prevented from executing expires this turn. */
int sp11_revive_entry(gptr trainer, u32 pos)
{
    gptr fp = trainer && pos < 6 ? fightTrainerGetStatus(trainer, 0, 0x45, pos) : 0;
    return sp11_revive_candidate(trainer, fp) ? (s16)pokemonGetStatus(fp, 0, 0xCE, 0) : -1;
}
int sp11_revive_pick(gptr attacker, int entry)
{
    G6Volatile* v = g6vol(attacker);
    if (!v) return 0;
    v->sp11_revive_pick = (u16)(entry + 1);
    v->sp11_revive_turn = (u16)fightFloorGetStatus(0, 0, 0xC, 0);
    return 1;
}

static void sp11_revive_build(u32 n)
{
    (void)n;
    ws_check_attack_allowed();
    ws_x7(SP11_REVIVE_CHECK); ws_to(S_FAILED);
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(5);
    ws_x7(SP11_REVIVE_APPLY); ws_to(S_FAILED_AFTER_ANNOUNCING);
    ws_say(SP11_REVIVE_MSG);
    ws_wait_animation(6);
    ws_jump(S_MOVE_END);
}
static void sp11_revive_cmd(u32 pc, u32 op, gptr attacker, gptr defender)
{
    (void)defender;
    G6Volatile* v = g6vol(attacker);
    gptr trainer = v && alive(attacker) ? g6m_trainer(attacker) : 0;
    int pick = v && v->sp11_revive_turn == (u16)fightFloorGetStatus(0, 0, 0xC, 0) ? (int)v->sp11_revive_pick - 1 : -1;
    if (v) v->sp11_revive_pick = 0;
    for (u32 i = 0; trainer && i < 6; i++) {
        int entry = sp11_revive_entry(trainer, i);
        if (entry < 0 || (pick >= 0 && entry != pick)) continue;
        if (op == SP11_REVIVE_CHECK) {
            sp11_revive_pick(attacker, entry);
            x7_branch(pc, 0);
            return;
        }
        if (op != SP11_REVIVE_APPLY || pick < 0) break;
        gptr fp = fightTrainerGetStatus(trainer, 0, 0x45, i);
        gptr p = fightPokemonGetPokemonPtr(fp);
        gptr empty = fightTrainerGetFightPokemonPtrToFightOutPokemonPtr(trainer, fp);
        /* Retire an already-fainted slot just as XD's Zenmetu check does. The
         * game's next check sends out the newly available member if needed,
         * with the normal ball, hazards and switch-in ability processing. */
        if (empty) fightOutPokemonInit(empty);
        u32 max = pokemonGetStatus(p, 0, 0x87, 0) & 0xFFFF;
        u32 hp = max > 1 ? max / 2 : 1;
        pokemonInitJoutai(p);
        pokemonSetStatus(p, 0, 0x83, 0, hp);
        msgctrlSetValue(0xD, fightPokemonGetNicknamePtr(fp));
        if (logging()) colo_log("gen9: Revival Blessing restored entry %d to %u/%u HP\n", entry, hp, max);
        x7_branch(pc, 0);
        return;
    }
    wr8(wsa(A_RESULT_MESSAGE), 0);
    x7_branch(pc, 1);
}
#include "xd_move_usum.inc"
