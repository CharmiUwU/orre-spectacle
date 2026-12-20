/* Field moves for the XD-only expansion. All four run inside the ordinary
 * scripts. In particular, target 6 for Corrosive Gas already advances to
 * each adjacent battler through colo_gen4_spread_next. */
enum {
    SP11_FIELD_TEA = 128, SP11_FIELD_EAT, SP11_FIELD_COURT,
    SP11_FIELD_GAS, SP11_FIELD_CORRODE, SP11_FIELD_TIDY,
    SP11_FIELD_CLEAR, SP11_FIELD_DOLL, SP11_FIELD_GAS_NAME
};

/* A single ordered list for Teatime or Tidy Up, rebuilt on each use. */
static struct {
    gptr out[SLOTS], previous;
    int n, next;
} sp11_field;

static int sp11_field_live(gptr out)
{
    return out && fightOutPokemonCheckFightOut(out) == 1 && alive(out);
}

/* XD side status field 6 is one of six 16-byte FightJoutai records.
 * Keep the entire record (elapsed turns, layer count, etc.) with the effect.
 * The five transferable native conditions run from Reflect through Mist.
 * Leave Follow Me (0x4d) and the rest of the team state in place. */
static int sp11_field_court(void)
{
    gptr blue = side_ptr(0), red = side_ptr(1);
    if (!blue || !red) return 0;
    int changed = 0;
    for (u32 k = 0; k < 6; ++k) {
        gptr a = fightSideGetStatus(blue, 0, 6, k);
        gptr b = fightSideGetStatus(red, 0, 6, k);
        if (!a || !b) continue;
        u32 id = rd16(a) ? rd16(a) : rd16(b);
        if (id < J_REFLECT_ || id > J_MIST) continue;
        if (rd16(b) && rd16(b) != id) continue;
        if (logging()) colo_log("sp11: Court Change transferred condition %u, counts %u/%u, elapsed %u/%u\n",
                                id, rd8(a+6), rd8(b+6), rd8(a+5), rd8(b+5));
        u8 tmp[16];
        memcpy(tmp, G(a), sizeof tmp);
        memcpy(G(a), G(b), sizeof tmp);
        memcpy(G(b), tmp, sizeof tmp);
        ++changed;
    }
    /* The supplied move's three transferable G-Max residuals are Wildfire,
     * Vine Lash and Cannonade. Volcalith, Lucky Chant and guards stay put. */
    u8* const fields[][2] = {
        { &g4.tailwind[0], &g4.tailwind[1] },
        { &g4.toxic_spikes[0], &g4.toxic_spikes[1] },
        { &g4.stealth_rock[0], &g4.stealth_rock[1] },
        { &g6.sticky_web[0], &g6.sticky_web[1] },
        { &g6.rainbow[0], &g6.rainbow[1] },
        { &g6.sea_of_fire[0], &g6.sea_of_fire[1] },
        { &g6.swamp[0], &g6.swamp[1] },
        { &g7.aurora_veil[0], &g7.aurora_veil[1] },
        { &g8.steelsurge[0], &g8.steelsurge[1] },
        { &g8.field[0][0], &g8.field[1][0] },
        { &g8.field[0][1], &g8.field[1][1] },
        { &g8.field[0][2], &g8.field[1][2] }
    };
    for (u32 i = 0; i < sizeof fields / sizeof fields[0]; ++i) {
        u8 *a = fields[i][0], *b = fields[i][1];
        if (!*a && !*b) continue;
        u8 tmp = *a; *a = *b; *b = tmp;
        ++changed;
    }
    if (changed) {
        /* Light Clay's remaining bonus belongs to its original screen. */
        for (u32 i = 0; i < 2; ++i) {
            u8 tmp = g4.screen_extra[0][i];
            g4.screen_extra[0][i] = g4.screen_extra[1][i];
            g4.screen_extra[1][i] = tmp;
        }
    }
    if (logging()) colo_log("sp11: Court Change transferred %d field effects\n", changed);
    return changed;
}

/* In addition to the port's existing immovable stones, orbs, weapons,
 * plates and drives, preserve Z-Crystals, Silvally's Memory and the
 * supplied dex's Booster Energy holders. The four later DLC users are
 * excluded by that move's rule. */
static int sp11_field_fixed(gptr out, u32 item)
{
    if (!g6_can_pass_item(out, item) || g6z_crystal(out)) return 1;
    u32 sp = figthOutPokemonGetPokemonDataId(out) & 0xFFFF;
    if (sp == SP_SILVALLY && g7i_memory_of(item) != TYPE_NONE) return 1;
    const G4Item* it = g4_item(item);
    if (it && it->hold == G9_HOLD_BOOSTER_ENERGY) {
        u32 n = g6m_national_of(sp);
        return (n >= 984 && n <= 995) || n == 1005 || n == 1006 || n == 1009 || n == 1010;
    }
    return 0;
}

static int sp11_field_can_tidy(gptr attacker)
{
    int limit = g6_ability_of(attacker) == AB6_CONTRARY ? -6 : 6;
    if (g7_stage(attacker, 0xE6) != limit || g7_stage(attacker, 0xEA) != limit) return 1;
    for (int i = 0; i < sp11_field.n; ++i)
        if (sp11_field_live(sp11_field.out[i]) && substitute(sp11_field.out[i])) return 1;
    for (int s = 0; s < 2; ++s)
        if (g4.toxic_spikes[s] || g4.stealth_rock[s] || g6.sticky_web[s] ||
            fightSideIsJoutaiDataId(side_ptr(s), J_SPIKES) == 1) return 1;
    return 0;
}

static void sp11_field_cmd(u32 pc, u32 op, gptr attacker, gptr defender)
{
    switch (op) {
    case SP11_FIELD_TEA: case SP11_FIELD_TIDY: {
        sp11_field.next = 0;
        sp11_field.n = speed_order(sp11_field.out);
        int can = 0;
        if (op == SP11_FIELD_TEA) {
            for (int i = 0; i < sp11_field.n; ++i)
                can |= sp11_cost_berry(sp11_field.out[i], 0);
        } else can = sp11_field_can_tidy(attacker);
        if (!can) wr8(wsa(A_RESULT_MESSAGE), 0);
        x7_branch(pc, !can);
        return;
    }
    case SP11_FIELD_EAT:
        /* The held-item routine can play nested scripts. Resume at the
         * loop for the next holder only after the current one finishes. */
        while (sp11_field.next < sp11_field.n) {
            gptr out = sp11_field.out[sp11_field.next++];
            if (!sp11_cost_berry(out, 0)) continue;
            u32 item = held_item(out);
            x7_branch(pc, 0);
            sp11_cost_berry(out, 1);
            if (logging()) colo_log("sp11: Teatime %08x ate berry %u, now holds %u\n", out, item, held_item(out));
            return;
        }
        x7_branch(pc, 1);
        return;
    case SP11_FIELD_COURT:
        x7_outcome(pc, !sp11_field_court());
        return;
    case SP11_FIELD_GAS: {
        u32 item = sp11_field_live(defender) ? held_item(defender) : 0;
        if (!item || attacker == defender || sp11_field_fixed(defender, item)) {
            x7_outcome(pc, 1);
            return;
        }
        Battler a, d;
        read_battler(attacker, &a);
        read_battler(defender, &d);
        x7_outcome(pc, ignorable(&a, &d, AB_STICKY_HOLD) ? 2 : 0);
        return;
    }
    case SP11_FIELD_GAS_NAME:
        x7_branch(pc, !g6_is_doubles());
        return;
    case SP11_FIELD_CORRODE: {
        u32 item = held_item(defender);
        fightFloorSetStatus(0, 0, 0x56, 0, item);
        item_removed(defender);   /* Destroyed, never consumed or recoverable. */
        G6Mon* mon = g6mon(defender);
        if (mon && mon->last_berry == item) mon->last_berry = 0;
        if (logging()) colo_log("sp11: Corrosive Gas %08x lost %u, now holds %u\n", defender, item, held_item(defender));
        break;
    }
    case SP11_FIELD_CLEAR: {
        /* Tidy Up names four hazards. Steelsurge and screens survive. */
        int changed = 0;
        for (int s = 0; s < 2; ++s) {
            gptr side = side_ptr(s);
            if (fightSideIsJoutaiDataId(side, J_SPIKES) == 1) {
                fightSideInitJoutaiDataId(side, J_SPIKES); ++changed;
            }
            if (g4.toxic_spikes[s]) { g4.toxic_spikes[s] = 0; ++changed; }
            if (g4.stealth_rock[s]) { g4.stealth_rock[s] = 0; ++changed; }
            changed += g6_clear_web(s);
        }
        sp11_field.previous = fightFloorGetStatus(0, 0, 0x4B, 0);
        if (logging()) colo_log("sp11: Tidy Up cleared %d hazards\n", changed);
        x7_branch(pc, !changed);
        return;
    }
    case SP11_FIELD_DOLL:
        while (sp11_field.next < sp11_field.n) {
            gptr out = sp11_field.out[sp11_field.next++];
            if (!sp11_field_live(out) || !substitute(out)) continue;
            /* Same replacement as XD's return path. Detach the completed
             * ordinary move so the next wait follows the doll's own effect. */
            extern void fightOutPokemonFreeAllSequenceWaza(gptr pokemon);
            mvfx_reset();
            end_joutai(out, 0x14);
            fightOutPokemonFreeAllSequenceWaza(out);
            fightFloorSetStatus(0, 0, 0x4B, 0, out);
            if (logging()) colo_log("sp11: Tidy Up removed %08x's Substitute\n", out);
            x7_branch(pc, 0);
            return;
        }
        fightFloorSetStatus(0, 0, 0x4B, 0, sp11_field.previous);
        x7_branch(pc, 1);
        return;
    }
    pc_set(pc + 3);
}

static void sp11_field_build(u32 n)
{
    enum { AGAIN = 32, DONE, STICKY, BLOCKED };
    if (n == 756) { g7_build_self(SP11_FIELD_COURT, 0xE040); return; }
    ws_check_attack_allowed();
    if (n == 810) {
        ws_sub_blocked(L(BLOCKED));
        ws_check_accuracy(S_HIT_MISS, 0);
        ws_x7(SP11_FIELD_GAS); ws_b(0); ws_to(L(BLOCKED)); ws_to(L(STICKY));
    } else {
        ws_x7(n == 752 ? SP11_FIELD_TEA : SP11_FIELD_TIDY);
        ws_to(S_FAILED);
    }
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(5);
    if (n == 810) {
        ws_x7(SP11_FIELD_CORRODE);
        ws_say(0xE041);
        ws_wait_animation(6);
        ws_jump(S_MOVE_END);
        /* One target may be immune while the attack still succeeds on
         * the others. Scope that result to the named battler in doubles. */
        ws_label(BLOCKED);
        ws_x7(SP11_FIELD_GAS_NAME); ws_to(S_FAILED);
        ws_announce_move();
        ws_consume_pp();
        ws_wait_frames(0x20);
        ws_say(0xE044);
        ws_jump(S_MOVE_END);
        ws_label(STICKY);
        ws_announce_move();
        ws_consume_pp();
        ws_jump(S_STICKY_HOLD);
        return;
    }
    ws_wait_animation(6);
    if (n == 752) {
        ws_label(AGAIN);
        ws_x7(SP11_FIELD_EAT); ws_to(L(DONE));
        ws_jump(L(AGAIN));
        ws_label(DONE);
    } else {
        ws_x7(SP11_FIELD_CLEAR); ws_to(L(AGAIN));
        ws_say(0xE042);
        ws_label(AGAIN);
        ws_x7(SP11_FIELD_DOLL); ws_to(L(DONE));
        ws_play_animation(0x19, 2, 0);  /* appointed battler, XD Substitute change */
        ws_say(0xE043);
        ws_wait_animation(6);
        ws_jump(L(AGAIN));
        ws_label(DONE);
        ws_g6_stat(1, 1, 1, L(1), L(2));
        ws_g6_stat(1, 3, 1, L(3), L(4));
    }
    ws_jump(S_MOVE_END);
}
