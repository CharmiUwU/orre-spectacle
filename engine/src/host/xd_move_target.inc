/* The five single-target techniques in the XD move expansion. The animation
 * always belongs to the selected move, independently of the script helpers. */
enum {
    SP11_TARGET_POWDER = 144, SP11_TARGET_LOCK, SP11_TARGET_SHIFT,
    SP11_TARGET_DOODLE, SP11_TARGET_COPY, SP11_TARGET_SPICY
};
static gptr sp11_target_drops, sp11_target_acquired;

static int sp11_target_powder(gptr attacker, gptr defender)
{
    G6Volatile* target = g6vol(defender);
    if (!target || !alive(defender)) return 0;
    Battler user, other;
    read_battler(attacker, &user);
    read_battler(defender, &other);
    if (has_type(&other, TYPE_GRASS) || ignorable(&user, &other, AB6_OVERCOAT) || g6i_goggles(&other)) return 0;
    u32 species = g6_national_species(defender);
    if (species == 493 || species == 773 || g9f_stellar(defender) ||
        raw_ability(defender) == AB_MULTITYPE || raw_ability(defender) == AB7_RKS_SYSTEM) return 0;
    if (other.types[0] == TYPE_PSYCHIC &&
        (other.types[1] == TYPE_PSYCHIC || other.types[1] == TYPE_NONE || other.types[1] == TYPE_MYSTERY) &&
        (other.type3 == TYPE_NONE || other.type3 == TYPE_PSYCHIC)) return 0;
    fightOutPokemonSetZokuseiDataId(defender, 0, TYPE_PSYCHIC);
    fightOutPokemonSetZokuseiDataId(defender, 1, TYPE_PSYCHIC);
    target->third_type = 0;
    if (logging()) colo_log("sp11: Magic Powder %08x %u/%u -> Psychic\n", defender, other.types[0], other.types[1]);
    return 1;
}

/* Octolock belongs to the two active Pokemon. Switching either one clears
 * the link even when the incoming Pokemon reuses the outgoing one's slot.
 * Ghost and Shed Shell are the shared switch exemptions in colo_gen4_trapped.
 * They do not confer immunity to the two end-of-turn stat changes. */
static gptr sp11_target_locker(gptr out)
{
    Volatile* v = vol(out);
    gptr source = v ? v->sp11_target_locker : 0;
    if (!source) return 0;
    if (alive(source) && fightOutPokemonCheckFightOut(source) == 1 && alive(out)) return source;
    v->sp11_target_locker = 0;
    return 0;
}

static void sp11_target_tick(gptr out)
{
    gptr source = sp11_target_locker(out);
    if (!source || fightTargetGetPtrAsNowFightType(B_ATTACKER, 0) != out) return;
    /* The end-turn pass makes the affected Pokemon the attacker. The
     * original caster remains the source for defensive abilities and items. */
    build_scripts();
    gptr prev = fightFloorGetStatus(0, 0, 0x4B, 0);
    u8 old_stat = rd8(wsa(A_STAT_CHANGE)), old_result = rd8(wsa(A_RESULT));
    g6_stat_source(source);
    run(sp11_target_drops);
    g6_stat_source(0);
    wr8(wsa(A_STAT_CHANGE), old_stat);
    wr8(wsa(A_RESULT), old_result);
    fightFloorSetStatus(0, 0, 0x4B, 0, prev);
    if (logging()) colo_log("sp11: Octolock %08x -> %08x stages Def %d SpD %d\n",
                            source, out, g7_stage(out, 0xE7), g7_stage(out, 0xE9));
}

/* Power Shift is its own reversible effect. Carry it through Baton Pass,
 * retain stage changes on their original stats and stop applying the swap
 * after a form recalculates its base stats. A later Baton Pass still works.
 * Values 1, 2 and 3 are fresh, active and superseded by a form change. */
static void sp11_target_shift_stats(gptr out, Battler* b)
{
    Volatile* v = vol(out);
    if (!v || !v->sp11_target_shift || v->sp11_target_shift == 3) return;
    const G6Volatile* state = g6vol(out);
    const G6Mon* mon = g6mon(out);
    u8 form = state ? state->form : 0, mega = mon ? mon->mega : 0;
    if (v->sp11_target_shift == 1) {
        v->sp11_target_form = form;
        v->sp11_target_mega = mega;
        v->sp11_target_shift = 2;
    } else if (form != v->sp11_target_form || mega != v->sp11_target_mega) {
        v->sp11_target_shift = 3;
        return;
    }
    u32 temp = b->atk;
    b->atk = b->def;
    b->def = temp;
}

/* Doodle follows the supplied dex's failroleplay and cantsuppress flags.
 * Alchemy already checks the earlier set of uncopyable abilities, including
 * Battle Bond. The later numeric slots are dex number + 1 in this port. */
static int sp11_target_replaceable(gptr who, u32 copied)
{
    if (!who || !alive(who) || g9i_shielded(who)) return 0;
    u32 old = raw_ability(who);
    if (old == copied || g6_ability_flag(old, G6AF_NO_SUPPRESS)) return 0;
    switch (old) {
    case AB_MULTITYPE: case AB6_ZEN_MODE: case AB6_STANCE_CHANGE:
    case AB7_SCHOOLING: case AB7_DISGUISE: case AB7_SHIELDS_DOWN:
    case AB7_RKS_SYSTEM: case AB7_BATTLE_BOND: case AB7_POWER_CONSTRUCT:
    case AB7_COMATOSE: case 267: case 268: /* As One */
        return 0;
    default:
        return 1;
    }
}

static int sp11_target_doodle(gptr attacker, gptr defender, int apply)
{
    if (!defender || !alive(defender) || side_of_out(attacker) == side_of_out(defender)) return 0;
    u32 copied = raw_ability(defender);
    if (!g6a_alchemy_takes(copied)) return 0;
    switch (copied) {
    case AB9_PROTOSYNTHESIS: case AB9_QUARK_DRIVE:
    case 257: case 267: case 268: case 280: /* Neutralizing Gas, As One, Commander */
    case 302: case 303: case 304: case 305: case 311: /* Embody Aspect, Poison Puppeteer */
        return 0;
    }
    gptr who[2] = { attacker, g6_is_doubles() ? g6_partner(attacker) : 0 };
    int change[2] = { sp11_target_replaceable(who[0], copied), sp11_target_replaceable(who[1], copied) };
    if (!change[0] && !change[1]) return 0;
    if (!apply) return 1;
    gptr prev = fightFloorGetStatus(0, 0, 0x4B, 0);
    for (int i = 0; i < 2; ++i) if (change[i]) {
        Volatile* v = vol(who[i]);
        if (logging()) colo_log("sp11: Doodle %08x ability %u -> %u\n", who[i], raw_ability(who[i]), copied);
        pokemonSetStatus(who[i], 0, 0x100, 0, copied);
        if (v) {
            v->sp11_target_copied = (u16)copied;
            v->announced &= ANN_ITEM;
            if (copied == AB_SLOW_START) { v->slow_start_turn = g4.total_turns + 1; v->slow_start_over = 0; }
            if (copied == AB_TRUANT) v->truant = (g4.total_turns + 1) & 1;
        }
        fightFloorSetStatus(0, 0, 0x4B, 0, who[i]);
        msgctrlSetValue(0x1B, GSmsgGetGSchar(pokemonTokuseiDataBiosGetName(pokemonTokuseiDataBiosGetPtr(copied))));
        run(sp11_target_acquired);
    }
    /* New abilities start together, in speed order, as in g6m_ability_starts. */
    colo_gen4_switch_in(0);
    fightFloorSetStatus(0, 0, 0x4B, 0, prev);
    return 1;
}

/* The ordinary bridge reads the party's ability and unswapped stats.
 * Keep these corrections local to active recipients, without ever reading
 * hidden attributes of the opposing source or changing any battle state. */
void sp11_target_live_state(gptr out, u32* ability, u32 stats[5])
{
    for (int i = 0; i < SLOTS; i++) {
        const Volatile* v = &g4.b[i];
        if (!out || v->out != out) continue;
        if (v->sp11_target_copied && raw_ability(out) == v->sp11_target_copied)
            *ability = v->sp11_target_copied;
        if (v->sp11_target_shift == 1 || v->sp11_target_shift == 2) {
            u32 temp = stats[0];
            stats[0] = stats[1];
            stats[1] = temp;
        }
        return;
    }
}

static void sp11_target_cmd(u32 pc, u32 op, gptr attacker, gptr defender)
{
    switch (op) {
    case SP11_TARGET_POWDER:
        x7_outcome(pc, !sp11_target_powder(attacker, defender));
        return;
    case SP11_TARGET_LOCK: {
        Volatile* v = vol(defender);
        int fail = !v || !alive(defender) || defender == attacker || sp11_target_locker(defender);
        if (!fail) v->sp11_target_locker = attacker;
        x7_outcome(pc, fail);
        return;
    }
    case SP11_TARGET_SHIFT: {
        Volatile* v = vol(attacker);
        if (v) {
            v->sp11_target_shift = !v->sp11_target_shift;
            Battler user;
            read_battler(attacker, &user);  /* remember this form immediately */
            if (logging()) colo_log("sp11: Power Shift %08x Atk %u Def %u active %u\n",
                                    attacker, user.atk, user.def, v->sp11_target_shift != 0);
        }
        x7_outcome(pc, !v);
        return;
    }
    case SP11_TARGET_SPICY:
        if (logging()) colo_log("sp11: Spicy Extract %08x stages Atk %d Def %d\n",
                                defender, g7_stage(defender, 0xE6), g7_stage(defender, 0xE7));
        pc_set(pc + 3);
        return;
    case SP11_TARGET_DOODLE:
        x7_branch(pc, !sp11_target_doodle(attacker, defender, 0));
        return;
    case SP11_TARGET_COPY:
        pc_set(pc + 3);
        sp11_target_doodle(attacker, defender, 1);
        return;
    }
    pc_set(pc + 3);
}

static void sp11_target_build(u32 n)
{
    switch (n) {
    case 750:
        g7_build_aimed(SP11_TARGET_POWDER, 0xE050, 1);
        break;
    case 753:
        g7_build_aimed(SP11_TARGET_LOCK, 0xE051, 1);
        /* A second entry after the move's unconditional jumps. Each drop
         * uses the native stage checks and messages. Protect and Substitute
         * on later turns cannot stop an already attached lock. */
        sp11_target_drops = ws_area + ws_used;
        ws_g6_stat_flags(0x61, 2, -1, L(1), L(2));
        ws_g6_stat_flags(0x61, 5, -1, L(3), L(4));
        ws_end_sequence();
        break;
    case 829:
        g7_build_self(SP11_TARGET_SHIFT, M_POWER_TRICK);
        break;
    case 858:
        /* The two changes have independent limits and ability checks. */
        ws_check_attack_allowed();
        ws_sub_blocked(S_FAILED);
        ws_check_accuracy(S_HIT_MISS, 0);
        ws_announce_move(); ws_consume_pp();
        ws_play_move_animation(); ws_wait_animation(5);
        ws_g6_stat(0, 1, 2, L(1), L(2));
        ws_g6_stat(0, 2, -2, L(3), L(4));
        ws_x7(SP11_TARGET_SPICY);
        ws_jump(S_MOVE_END);
        break;
    case 867:
        ws_check_attack_allowed();
        ws_sub_blocked(S_FAILED);
        ws_check_accuracy(S_HIT_MISS, 0);
        ws_x7(SP11_TARGET_DOODLE); ws_to(S_FAILED);
        ws_announce_move(); ws_consume_pp();
        ws_play_move_animation(); ws_wait_animation(5);
        ws_x7(SP11_TARGET_COPY);
        ws_wait_animation(6);
        ws_jump(S_MOVE_END);
        sp11_target_acquired = ws_area + ws_used;
        build_say(MSG(0xE052));
        break;
    }
}
