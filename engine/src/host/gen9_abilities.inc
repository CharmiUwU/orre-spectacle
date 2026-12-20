/* The abilities past generation 7 that the port plays (host/gen9_abilities.h: their numbers, 235 on, and text), as
 * Showdown's generation 9 has them, by the same hooks generations 6 and 7's use (host/gen6_abilities.inc,
 * host/gen7_abilities.inc). Included at the end of host/gen4.c. A Pokemon has one by its species' SPAW entry
 * (host/species.c), the launcher's for its Pokemon (src/launcher/src/generations/gen9-abilities.json); and Legends:
 * Z-A's Mega Evolutions their own (host/gen9_megas.h). What each does, and what differs from Showdown, is in
 * gen9-abilities.json's "how".
 *
 * Not here: Eelevate is Levitate to the game's checks (colo_gen4_ability), with Beast Boost's raise from its own
 * number; Libero is Protean's (g6a_move_starts); Dragonize Aerilate's (g6_ate_type); Gorilla Tactics' lock is a
 * Choice item's (colo_gen4_choice); Stalwart's in colo_gen4_redirect. */

static const u16 g9_slicing[] = { G9_SLICING_MOVES }, g9_wind[] = { G9_WIND_MOVES };
static int g9_listed(const u16* list, u32 n, u32 move)
{
    u32 national = g6_national(move);
    for (u32 i = 0; i < n; i++) if (list[i] == national) return 1;
    return 0;
}
static int g9_slicing_move(u32 move) { return g9_listed(g9_slicing, sizeof g9_slicing / sizeof g9_slicing[0], move); }
static int g9_wind_move(u32 move) { return g9_listed(g9_wind, sizeof g9_wind / sizeof g9_wind[0], move); }
static int g9_status_move(u32 move) { return !(wazaGetStatus(0, move, 7, 0) & 0xFFFF); }

/* ---- the state: each slot's (as it came out), each side's faints, what waits for the move's end ---- */
enum { ANN9_SAID = 0x4000, ANN9_PARADOX = 0x8000 };   /* (Volatile.announced, past ANN7_*) */
static struct {
    struct { gptr out; u8 fallen, paradox, boosted; } slot[SLOTS];   /* (paradox: the stat Protosynthesis or Quark Drive raises, 0 none) */
    u8 fallen[2];
    gptr once[12]; u8 nonce;   /* (the Pokemon that have had Intrepid Sword's or Dauntless Shield's raise: once a battle) */
    struct { gptr to, from; u8 stat; s8 by; } later[8]; u8 nlater;   /* (Mirror Armor's and Opportunist's, at the move's end) */
    gptr pierced[SLOTS]; u8 npierced, piercing_drill;
} g9;
static void g9i_battle_start(void);
static void g9a_battle_start(void) { memset(&g9, 0, sizeof g9); g9i_battle_start(); g9b_battle_start(); }
static int g9_slot(gptr out)
{
    for (int i = 0; i < SLOTS; i++) if (g4.b[i].out == out) return i;
    return -1;
}
static gptr s9a_say[M9A_LAST - M9A_FIRST];
static gptr s9b_spit_defense;   /* (Gulp Missile's Arrokuda: the attacker's Defense down one, host/gen9_battleforms.inc) */
static void g9a_build_scripts(void)
{
    for (u32 k = M9A_FIRST; k < M9A_LAST; k++) { gptr start = ws_begin(); build_ability_say(MSG(k), 0); s9a_say[k - M9A_FIRST] = ws_end(start); }
    {   /* the attacker's (0x40), past a substitute (0x20), saying why not (1): Clear Body's, Big Pecks' line */
        gptr start = ws_begin();
        ws_g6_stat_flags(0x61, 2, -1, L(1), L(2));
        ws_end_sequence();
        s9b_spit_defense = ws_end(start);
    }
}
static void g9a_say(gptr out, u32 key)
{
    build_scripts();
    Battler b; read_battler(out, &b);
    u32 ab = raw_ability(out);
    gptr was = fightFloorGetStatus(0, 0, 0x4B, 0);
    fightFloorSetStatus(0, 0, 0x4B, 0, out);
    msgctrlSetValue(0x1C, GSmsgGetGSchar(pokemonTokuseiDataBiosGetName(pokemonTokuseiDataBiosGetPtr(ab ? ab : b.ability))));
    if (key >= M9A_FIRST && key < M9A_LAST) run(s9a_say[key - M9A_FIRST]);
    fightFloorSetStatus(0, 0, 0x4B, 0, was);
}
static int g9_has(gptr out, u32 ability) { return out && alive(out) && fightOutPokemonCheckFightOut(out) == 1 && g6_ability_of(out) == ability; }
/* another Pokemon out than `not` has the ability (the Ruin abilities') */
static int g9_other_has(gptr not, u32 ability)
{
    for (int i = 0; i < SLOTS; i++) { gptr o = g4.b[i].out; if (o && o != not && g9_has(o, ability)) return 1; }
    return 0;
}

/* ---- Protosynthesis and Quark Drive: in the sun (in Electric Terrain), or from Booster Energy, the Pokemon's best
 * stat (its stages counted: Showdown's getBestStat(false, true)) is chosen as it starts; Speed half again, any other
 * three tenths ---- */
static u32 g9_stat_now(gptr out, const Battler* b, u32 stat)
{
    switch (stat) {
    case 1: return staged(b->stage_atk, b->atk);
    case 2: return staged(b->stage_def, b->def);
    case 4: return staged(b->stage_spa, b->spa);
    case 5: return staged(b->stage_spd, b->spd);
    default: return staged((int)(pokemonGetStatus(out, 0, 0xEA, 0) & 0xFF) - 6, pokemonGetStatus(b->pokemon, 0, 0x8C, 0) & 0xFFFF);
    }
}
static u32 g9_best_stat(gptr out)
{
    Battler b; read_battler(out, &b);
    static const u8 order[5] = { 1, 2, 4, 5, 3 };   /* (Showdown's ties: atk, def, spa, spd, spe) */
    u32 best = 1, value = g9_stat_now(out, &b, 1);
    for (int i = 1; i < 5; i++) { u32 v = g9_stat_now(out, &b, order[i]); if (v > value) { value = v; best = order[i]; } }
    return best;
}
static int g9i_booster(gptr out);   /* (Booster Energy, host/gen9_items.inc when there; else none) */
static int g9_paradox_field(gptr out)
{
    u32 ab = g6_ability_of(out);
    return (ab == AB9_PROTOSYNTHESIS && weather_now() == WEATHER_SUN) || (ab == AB9_QUARK_DRIVE && g6.terrain == G6_TERRAIN_ELECTRIC);
}
static void g9_paradox_check(gptr out)
{
    int i = g9_slot(out);
    if (i < 0 || !alive(out)) return;
    u32 ab = g6_ability_of(out);
    if (ab != AB9_PROTOSYNTHESIS && ab != AB9_QUARK_DRIVE) { g9.slot[i].paradox = 0; g9.slot[i].boosted = 0; return; }
    int field = g9_paradox_field(out);
    if (g9.slot[i].paradox) {
        if (!field && !g9.slot[i].boosted) { g9.slot[i].paradox = 0; g9a_say(out, M9A_PARADOX_ENDS); }
        return;
    }
    int booster = 0;
    if (!field && g9i_booster(out)) { g9.slot[i].boosted = 1; booster = 1; field = 1; }
    if (!field) return;
    g9.slot[i].paradox = (u8)g9_best_stat(out);
    /* (one line: the Booster Energy's own when it did it, else the sun's or the terrain's; it used to say the item's
     * and then "The harsh sunlight activated..." with no sun) */
    g9a_say(out, booster ? M9A_BOOSTER : ab == AB9_PROTOSYNTHESIS ? M9A_PROTOSYNTHESIS : M9A_QUARK_DRIVE);
    if (logging()) colo_log("gen9: %08x's %s raises stat %u\n", out, ab == AB9_PROTOSYNTHESIS ? "Protosynthesis" : "Quark Drive", g9.slot[i].paradox);
}
static u32 g9_paradox_of(gptr out)
{
    int i = g9_slot(out);
    if (i < 0 || !g9.slot[i].paradox) return 0;
    u32 ab = g6_ability_of(out);
    if (ab != AB9_PROTOSYNTHESIS && ab != AB9_QUARK_DRIVE) return 0;
    return g9.slot[i].boosted || g9_paradox_field(out) ? g9.slot[i].paradox : 0;
}

/* ---- the damage ---- */
/* the power (onBasePower): Sharpness, Punk Rock, Supreme Overlord */
static u32 g9a_power(const Battler* a, const Battler* d, u32 move, u32 type, int physical)
{
    (void)d; (void)type; (void)physical;
    u32 m = 4096;
    if (a->ability == AB9_SHARPNESS && g9_slicing_move(move)) m = chain(m, 6144);
    if (a->ability == AB9_PUNK_ROCK && (g6_any_flags(move) & G6O_SOUND)) m = chain(m, 5325);
    if (a->ability == AB9_SUPREME_OVERLORD) {
        static const u16 by[6] = { 4096, 4506, 4915, 5325, 5734, 6144 };
        int i = g9_slot(a->out);
        if (i >= 0 && g9.slot[i].fallen) m = chain(m, by[g9.slot[i].fallen > 5 ? 5 : g9.slot[i].fallen]);
    }
    return m;
}
/* the attacking stat (onModifyAtk, onModifySpA, and the Ruin abilities' onAnyModify): the user's Gorilla Tactics,
 * Orichalcum Pulse, Hadron Engine, Fire Mane, Protosynthesis or Quark Drive; the target's Purifying Salt against a
 * Ghost move; another's Tablets or Vessel of Ruin */
static u32 g9a_attack(const Battler* a, const Battler* d, u32 type, int physical)
{
    u32 m = 4096;
    if (physical && a->ability == AB9_GORILLA_TACTICS && !g8d_active(a->out)) m = chain(m, 6144);   /* (not Dynamaxed) */
    if (physical && a->ability == AB9_ORICHALCUM_PULSE && weather_now() == WEATHER_SUN) m = chain(m, 5461);
    if (!physical && a->ability == AB9_HADRON_ENGINE && g6.terrain == G6_TERRAIN_ELECTRIC) m = chain(m, 5461);
    if (a->ability == AB9_FIRE_MANE && type == TYPE_FIRE) m = chain(m, 6144);
    { u32 s = g9_paradox_of(a->out); if (s == (physical ? 1u : 4u)) m = chain(m, 5325); }
    if (type == TYPE_GHOST && ignorable(a, d, AB9_PURIFYING_SALT)) m = chain(m, 2048);
    if (a->ability != (physical ? AB9_TABLETS_OF_RUIN : AB9_VESSEL_OF_RUIN) && g9_other_has(a->out, physical ? AB9_TABLETS_OF_RUIN : AB9_VESSEL_OF_RUIN))
        m = chain(m, 3072);
    return m;
}
/* the defending stat: Protosynthesis or Quark Drive; another's Sword or Beads of Ruin */
static u32 g9a_defense(const Battler* a, const Battler* d, int hits_def)
{
    (void)a;
    u32 m = 4096;
    { u32 s = g9_paradox_of(d->out); if (s == (hits_def ? 2u : 5u)) m = chain(m, 5325); }
    if (d->ability != (hits_def ? AB9_SWORD_OF_RUIN : AB9_BEADS_OF_RUIN) && g9_other_has(d->out, hits_def ? AB9_SWORD_OF_RUIN : AB9_BEADS_OF_RUIN))
        m = chain(m, 3072);
    return m;
}
/* the final modifier: Ice Scales (special), Punk Rock (sound moves at it), Mega Sol's sun (its Fire moves half again,
 * Water halved, where the weather isn't sun already), the quarter through protection (Piercing Drill) */
static u32 g9a_final(const Battler* a, const Battler* d, u32 move, u32 type, u32 e, int physical)
{
    (void)e;
    u32 m = 4096;
    if (!physical && ignorable(a, d, AB9_ICE_SCALES)) m = chain(m, 2048);
    /* Aura Guard (Mega Lucario Z's): contact moves halved (Showdown's onSourceModifyDamage, breakable: Fluffy's half
     * without its Fire part; Long Reach, Protective Pads and a Punching Glove's punch make no contact) */
    if (ignorable(a, d, AB9_AURA_GUARD) && (g6_any_flags(move) & G6O_CONTACT) && !g7a_no_contact(a->out)) m = chain(m, 2048);
    if (ignorable(a, d, AB9_PUNK_ROCK) && (g6_any_flags(move) & G6O_SOUND)) m = chain(m, 2048);
    if (a->ability == AB9_MEGA_SOL && weather_now() != WEATHER_SUN) {
        if (type == TYPE_FIRE) m = chain(m, 6144);
        else if (type == TYPE_WATER) m = chain(m, 2048);
    }
    if (g9.piercing_drill && a->ability == AB9_PIERCING_DRILL)
        for (int i = 0; i < g9.npierced; i++) if (g9.pierced[i] == d->out) { m = chain(m, 1024); break; }
    return m;
}
/* Speed: Protosynthesis's or Quark Drive's half again */
static u32 g9a_speed(gptr out, u32 speed) { return g9_paradox_of(out) == 3 ? speed * 3 / 2 : speed; }
/* Quick Draw: three times in ten, its damaging move goes first in its priority (this turn's own draw for it) */
static int g9a_quick_draw(gptr out)
{
    if (!out || g6_ability_of(out) != AB9_QUICK_DRAW) return 0;
    u32 move = fightOutPokemonGetCmpNimblenessWazaDataId(out) & 0xFFFF;
    return move && !g9_status_move(move) && (colo_gen4_speed_rand(out) >> 7) % 10 < 3;
}
static int g9a_gorilla(gptr out) { return out && g6_ability_of(out) == AB9_GORILLA_TACTICS && !g8d_active(out); }
static int g9a_stalwart(gptr attacker) { return attacker && g6_ability_of(attacker) == AB9_STALWART; }

/* ---- a move at it, before it hits (g6_absorb): Good as Gold (another's status move), Armor Tail (a foe's move of
 * raised priority at it or its partner), Wind Rider (a wind move: Attack up one, as Sap Sipper) ---- */
static gptr g9a_blocks(gptr attacker, gptr defender, u32 move, u32 type, int pp_used)
{
    (void)type;
    if (!attacker || !defender || attacker == defender) return 0;
    Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
    if (ignorable(&a, &d, AB9_GOOD_AS_GOLD) && g9_status_move(move)) { build_scripts(); return s7a_no_effect[pp_used ? 1 : 0]; }
    if (side_of_out(attacker) != side_of_out(defender) && !breaks_mold(a.ability)) {
        int priority = (s8)g6_priority(attacker, move) + g6_priority_bonus(attacker, move);
        gptr p = g6_partner(defender);
        if (priority > 0 && (d.ability == AB9_ARMOR_TAIL || (p && alive(p) && g6_ability_of(p) == AB9_ARMOR_TAIL))) {
            build_scripts();
            return s7a_priority_blocked[pp_used ? 1 : 0];
        }
    }
    if (ignorable(&a, &d, AB9_WIND_RIDER) && g9_wind_move(move) && !g9_status_move(move)) {
        u32 stage = pokemonGetStatus(defender, 0, 0xE6, 0) & 0xFF;
        if (stage >= 12) return pp_used ? S_ABSORB_USELESS_PP : S_ABSORB_USELESS;
        pokemonSetStatus(defender, 0, 0xE6, 0, stage + 1);
        wr8(wsa(A_STAT_CHANGE), 0x11);
        build_scripts();
        return s6a_sap[pp_used];
    }
    return 0;
}
/* statuses: Purifying Salt none, Thermal Exchange no burn (said as Comatose's are) */
static int g9a_status_immune(gptr target, u32 status)
{
    u32 ab = g6_ability_of(target);
    return ab == AB9_PURIFYING_SALT || (ab == AB9_THERMAL_EXCHANGE && status == 3);
}

/* ---- the field: a weather (5 turns, 8 with its rock) or a terrain an ability brings ---- */
static void g9_weather(gptr out, u32 kind)   /* (kind: 1 sun, 3 sandstorm: as gen6_weather_turns has them) */
{
    static const u8 rock[4] = { G4_EXTEND_HAIL, G4_EXTEND_SUN, G4_EXTEND_RAIN, G4_EXTEND_SANDSTORM };
    if (g6m_weather_blocked(out, 0)) { g6m_weather_blocked(out, 1); return; }
    Battler x; read_battler(out, &x);
    for (u32 w = 0x4F; w <= J_HAIL_MOVE + 3; w++) if (fightFloorCheckWriteJoutaiDataId(0, w) != 2) fightFloorInitJoutaiDataId(0, w);
    fightFloorWriteJoutaiDataId(0, J_HAIL_MOVE + kind, 0);
    g4.weather = (u8)(J_HAIL_MOVE + kind);
    g4.weather_extra = x.hold == rock[kind] ? 3 : 0;
    g4.hail_lasts = 0;
    if (logging()) colo_log("gen9: weather %u from %08x's ability, %u turns\n", kind, out, 5 + g4.weather_extra);
}
static int g7i_terrain_extender(gptr out);
static void g9_terrain(gptr out, u32 terrain)
{
    g6.terrain = (u8)terrain;
    g6.terrain_turns = g7i_terrain_extender(out) ? 8 : 5;
}

/* ---- after a hit (g6_after_damage): the target's Cotton Down, Steam Engine, Thermal Exchange, Sand Spit, Seed Sower,
 * Toxic Debris; the attacker's Eelevate (a knockout: its best stat up, as Beast Boost) ---- */
static int g9a_after_damage_forms(gptr attacker, gptr defender, int took, u32 type, int physical);
static int g9a_after_damage_own(gptr attacker, gptr defender, int took, u32 type, int physical);
static int g9a_after_damage(gptr attacker, gptr defender, int took, u32 type, int physical) { return g9a_after_damage_forms(attacker, defender, took, type, physical); }
/* Spicy Spray (Mega Scovillain's): any damaging hit on it burns the attacker (Showdown's onDamagingHit:
 * source.trySetStatus('brn', target)), even as it faints; through the game's own contact-status script (Flame Body's,
 * its line naming the ability), after the checks Gulp Missile's paralysis makes: a burn's immunities (Fire type, Water
 * Veil, Water Bubble, Thermal Exchange, Comatose, Purifying Salt), Leaf Guard in sun, Flower Veil, Safeguard, Misty
 * Terrain. Not on itself */

static int g9a_spicy_spray(gptr holder, gptr attacker)
{
    if (!attacker || attacker == holder || fightOutPokemonCheckFightOut(attacker) != 1) return 0;
    Battler a; read_battler(attacker, &a);
    if (!a.hp || a.status || has_type(&a, TYPE_FIRE) || a.ability == AB_WATER_VEIL) return 0;
    int side = side_of_out(attacker);
    if (has_type(&a, TYPE_GRASS) && g6_side_has(attacker, AB6_FLOWER_VEIL)) return 0;
    if (side >= 0 && side <= 1 && fightSideIsJoutaiDataId(side_ptr(side), 0x4B) == 1) return 0;   /* (Safeguard) */
    if (a.ability == AB_LEAF_GUARD_ && weather_now() == WEATHER_SUN) return 0;
    if (g6.terrain == G6_TERRAIN_MISTY && g6_is_grounded(attacker)) return 0;
    if (g9a_status_immune(attacker, 3) || g7a_status_immune(attacker, 3)) return 0;
    wr8(wsa(EFFECT_BYTE), 3 | 0x40);
    wr32(wsa(A_FLAGS), rd32(wsa(A_FLAGS)) | 0x2000);
    run(S_CONTACT_STATUS);
    return 1;
}
static int g9a_after_damage_own(gptr attacker, gptr defender, int took, u32 type, int physical)
{
    int ran = 0;
    Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
    if (!d.hp && a.hp && raw_ability(attacker) == AB9_EELEVATE) { g6a_boost(attacker, g7a_best_stat(attacker), 1); ran = 1; }
    if (!took) return ran;
    u32 ab = raw_ability(defender) == AB9_EELEVATE ? AB9_EELEVATE : g6_ability_of(defender);
    if (ab == AB9_COTTON_DOWN) {
        g9a_say(defender, M9A_COTTON_DOWN);
        for (int i = 0; i < SLOTS; i++) {
            gptr o = g4.b[i].out;
            if (o && o != defender && alive(o) && fightOutPokemonCheckFightOut(o) == 1) g6a_change(o, 3, -1, 0);
        }
        ran = 1;
    }
    if (d.hp) {
        if (ab == AB9_STEAM_ENGINE && (type == TYPE_FIRE || type == TYPE_WATER)) { g6a_boost(defender, 3, 6); ran = 1; }
        if (ab == AB9_THERMAL_EXCHANGE && type == TYPE_FIRE) { g6a_boost(defender, 1, 1); ran = 1; }
    }
    if (ab == AB9_SAND_SPIT && weather_now() != WEATHER_SANDSTORM) {
        g9_weather(defender, 3);
        if (weather_now() == WEATHER_SANDSTORM) { g9a_say(defender, M9A_SAND_SPIT); ran = 1; }
    }
    if (ab == AB9_SEED_SOWER && g6.terrain != G6_TERRAIN_GRASSY) { g9_terrain(defender, G6_TERRAIN_GRASSY); g9a_say(defender, M9A_SEED_SOWER); g7i_seeds(); ran = 1; }
    if (ab == AB9_SPICY_SPRAY) ran |= g9a_spicy_spray(defender, attacker);
    if (ab == AB9_TOXIC_DEBRIS && physical) {
        int side = side_of_out(attacker);
        if (side >= 0 && side <= 1 && g4.toxic_spikes[side] < 2) { g4.toxic_spikes[side]++; g9a_say(defender, M9A_TOXIC_DEBRIS); ran = 1; }
    }
    return ran;
}
static int g9a_after_damage_forms(gptr attacker, gptr defender, int took, u32 type, int physical)
{
    int ran = g9a_after_damage_own(attacker, defender, took, type, physical);
    ran |= g9b_after_damage(attacker, defender, took);   /* (Ice Face said, Gulp Missile: host/gen9_battleforms.inc) */
    return ran;
}

/* ---- stat changes by the game's command (colo_gen6_stat_delta): Mirror Armor turns a foe's drop back on its maker
 * (said and done once the move is over); Opportunist copies a foe's rise, then too. 1: the change doesn't happen ---- */
static void g9_later(gptr to, gptr from, u32 stat, int by)
{
    if (g9.nlater >= sizeof g9.later / sizeof g9.later[0]) return;
    g9.later[g9.nlater].to = to; g9.later[g9.nlater].from = from; g9.later[g9.nlater].stat = (u8)stat; g9.later[g9.nlater++].by = (s8)by;
}
static int g9a_stat_delta(gptr target, gptr source, int delta, u32 stat, int own, int certain)
{
    (void)certain;
    if (delta >= 0 || own || !source || source == target || stat < 1 || stat > 7) return 0;
    Battler s; read_battler(source, &s);
    if (g6_ability_of(target) != AB9_MIRROR_ARMOR || breaks_mold(s.ability)) return 0;
    g9_later(source, target, stat, delta);
    return 1;
}
static void g9a_stat_rose(gptr target, int delta, u32 stat)
{
    if (delta <= 0 || stat < 1 || stat > 7) return;
    for (int i = 0; i < SLOTS; i++) {
        gptr o = g4.b[i].out;
        if (!o || o == target || side_of_out(o) == side_of_out(target) || !g9_has(o, AB9_OPPORTUNIST)) continue;
        g9_later(o, 0, stat, delta);
    }
}
static void g9a_move_ends(void)
{
    int n = g9.nlater;
    g9.nlater = 0;
    for (int i = 0; i < n; i++) {
        gptr to = g9.later[i].to;
        if (!to || !alive(to) || fightOutPokemonCheckFightOut(to) != 1) continue;
        if (g9.later[i].from) {   /* (Mirror Armor: not past a substitute) */
            if (fightOutPokemonGetJoutaiMigawariHp(to)) continue;
            g9a_say(g9.later[i].from, M9A_MIRROR_ARMOR);
            g6a_change(to, g9.later[i].stat, g9.later[i].by, 0);
        } else g6a_boost(to, g9.later[i].stat, g9.later[i].by);   /* (Opportunist) */
    }
    g9a_field_changed();   /* (a move's sun or Electric Terrain: Protosynthesis, Quark Drive) */
    g9b_field();   /* (a move's hail: Hail, Snowscape, Chilly Reception bring Ice Face back at once, host/gen9_battleforms.inc) */
}

/* ---- a move starts: Unseen Fist's and Piercing Drill's contact moves go past the target's protection (Protect's
 * condition taken for the move, as King's Shield's is for a status move: host/gen6_moves.inc g6_move_starts) ---- */
static int g9a_pierces(gptr attacker, u32 move)
{
    u32 ab = g6_ability_of(attacker);
    g9.npierced = 0;
    g9.piercing_drill = ab == AB9_PIERCING_DRILL;
    return (ab == AB9_UNSEEN_FIST || ab == AB9_PIERCING_DRILL) && !g9_status_move(move) && (g6_any_flags(move) & G6O_CONTACT);
}
static void g9a_pierced(gptr o) { if (g9.npierced < SLOTS) g9.pierced[g9.npierced++] = o; }

/* ---- as it comes out: the Ruin abilities said, Intrepid Sword and Dauntless Shield (once a battle), Orichalcum Pulse's
 * sun, Hadron Engine's Electric Terrain, Supreme Overlord's count of its side's faints, Protosynthesis and Quark
 * Drive ---- */
static void g9a_appear(gptr* order, int n)
{
    static const struct { u16 ability, message; } ruin[] = {
        { AB9_TABLETS_OF_RUIN, M9A_RUIN_ATK }, { AB9_SWORD_OF_RUIN, M9A_RUIN_DEF }, { AB9_VESSEL_OF_RUIN, M9A_RUIN_SPA }, { AB9_BEADS_OF_RUIN, M9A_RUIN_SPD } };
    for (int k = 0; k < n; k++) {
        gptr out = order[k];
        Volatile* v = vol(out);
        int i = g9_slot(out);
        if (!v || i < 0 || !alive(out)) continue;
        if (g9.slot[i].out != out) { g9.slot[i].out = out; g9.slot[i].paradox = 0; g9.slot[i].boosted = 0; g9.slot[i].fallen = 0; }
        if (v->announced & ANN9_SAID) continue;
        v->announced |= ANN9_SAID;
        g9.slot[i].paradox = 0; g9.slot[i].boosted = 0;
        u32 ab = g6_ability_of(out);
        int side = side_of_out(out);
        g9.slot[i].fallen = side >= 0 && side <= 1 ? g9.fallen[side] : 0;
        for (u32 r = 0; r < sizeof ruin / sizeof ruin[0]; r++) if (ab == ruin[r].ability) g9a_say(out, ruin[r].message);
        if (ab == AB9_INTREPID_SWORD || ab == AB9_DAUNTLESS_SHIELD) {
            gptr p = fightOutPokemonGetPokemonPtr(out);
            int had = 0;
            for (int j = 0; j < g9.nonce; j++) if (g9.once[j] == p) had = 1;
            if (!had) {
                if (g9.nonce < sizeof g9.once / sizeof g9.once[0]) g9.once[g9.nonce++] = p;
                g6a_boost(out, ab == AB9_INTREPID_SWORD ? 1 : 2, 1);
            }
        }
        if (ab == AB9_ORICHALCUM_PULSE && weather_now() != WEATHER_SUN) {
            g9_weather(out, 1);
            if (weather_now() == WEATHER_SUN) g9a_say(out, M9A_ORICHALCUM);
        }
        if (ab == AB9_HADRON_ENGINE && g6.terrain != G6_TERRAIN_ELECTRIC) { g9_terrain(out, G6_TERRAIN_ELECTRIC); g9a_say(out, M9A_HADRON); g7i_seeds(); }
        if (ab == AB9_SUPREME_OVERLORD && g9.slot[i].fallen) g9a_say(out, M9A_OVERLORD);
        if (ab == AB9_SPECIAL_ORDER) g6a_boost(out, 4, 1);   /* (Mega Tatsugiri's: Sp. Atk up one each time it comes out, and as it Mega Evolves) */
    }
    for (int i = 0; i < SLOTS; i++) if (g4.b[i].out && fightOutPokemonCheckFightOut(g4.b[i].out) == 1) g9_paradox_check(g4.b[i].out);
    g9i_appear(order, n);   /* (Room Service: host/gen9_items.inc) */
    g9b_appear(order, n);   /* (Zero to Hero, Ice Face: host/gen9_battleforms.inc) */
}
/* a faint: its side's count (Supreme Overlord's) */
static void g9a_fainted(gptr gone)
{
    int side = side_of_out(gone);
    if (side >= 0 && side <= 1 && g9.fallen[side] < 255) g9.fallen[side]++;
}
/* each Pokemon's end of the turn, and each move's end: Protosynthesis and Quark Drive start or end with the field */
static void g9a_turn_end(gptr out) { g9_paradox_check(out); g9b_turn_end(out); }   /* (Hunger Switch, Ice Face: host/gen9_battleforms.inc) */
static void g9a_field_changed(void)
{
    g9b_field();   /* (hail starting: Ice Face, host/gen9_battleforms.inc) */
    for (int i = 0; i < SLOTS; i++) if (g4.b[i].out && fightOutPokemonCheckFightOut(g4.b[i].out) == 1) g9_paradox_check(g4.b[i].out);
}
#if !G9_ITEMS
static int g9i_booster(gptr out) { (void)out; return 0; }
#endif
