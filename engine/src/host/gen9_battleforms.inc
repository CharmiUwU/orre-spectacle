/* ---- the in-battle forms of four later Pokemon, by their abilities (host/gen9_abilities.h:
 * Zero to Hero 279, Gulp Missile 242, Ice Face 249, Hunger Switch 259, the game's numbers: Showdown's + 1). Included at
 * the end of host/gen4.c, after host/gen9_abilities.inc. Pokemon Showdown's generation 9 is the reference (data/abilities.ts
 * zerotohero, gulpmissile, iceface, hungerswitch; data/moves.ts dive's onTryMove and aurawheel's onModifyType).
 *
 * They are battle forms as Aegislash's and Wishiwashi's are (host/gen6_abilities.inc g6_forms, G6Volatile.form): the
 * form's own stats where they differ (Palafin's Hero Form, Eiscue's Noice Face), types unchanged, and the form's model,
 * face and box picture from the pack (FORM entries by the 3DS games' form number: Palafin 1 Hero, Cramorant 1 Gulping
 * and 2 Gorging, Eiscue 1 Noice, Morpeko 1 Hangry). A model is made again by the game's own form check after a move and
 * at the turn's end (Castform's change: "... transformed!"; g6_form_model_change), not while the Pokemon is out of
 * sight (Dive); Eiscue's as the hit breaks its face or the hail mends it (g6_form_scene), Cramorant's at once and without
 * the light (g9b_swap: Sword's script for it, ee035, is empty). The Pokemon is found by its National number (its row may
 * be any of its species' rows), never a Pokemon that has transformed.
 *
 * - Palafin, Zero to Hero: the first time it leaves the field with HP (any switch: its trainer's, U-turn, Flip Turn,
 *   Baton Pass, an Eject Button, Roar...) it is its Hero Form for the rest of the battle, out or not
 *   (formeChange isPermanent); its text (M9A_ZERO_TO_HERO) as it next comes out, once. It comes out already
 *   in that form (its model is made as the Hero's). HP is the same in both forms (base 100).
 * - Cramorant, Gulp Missile: Surf that hits (Showdown: onSourceTryPrimaryHit, before the hit; here after it) or Dive's
 *   first turn changes it from its own form: Gulping (Arrokuda) above half its HP, Gorging (Pikachu) at half or less.
 *   Hit by a damaging move then (not while under water, nor a substitute's hit), it spits: the attacker (if it has HP)
 *   loses a quarter of its most HP (not with Magic Guard), then Defense one stage down (Arrokuda) or paralysis
 *   (Pikachu), and Cramorant is its own form again; also as it switches out (a non-permanent form).
 * - Eiscue, Ice Face: the first physical hit at its Ice Face (not a substitute's; a Mold Breaker's gets past) does no
 *   damage, can't be a critical hit and is neutral; it breaks to the Noice Face (its stats) for the battle, out or not.
 *   The Ice Face comes back as hail starts, or as it comes out in hail.
 * - Morpeko, Hunger Switch: at every turn's end (Showdown's residual, late) it changes Full Belly <-> Hangry Mode; it
 *   comes out in Full Belly Mode. Aura Wheel is Electric in Full Belly Mode and Dark in Hangry Mode (its Speed raise is
 *   the move's own effect: the launcher plays it as Flame Charge's).
 * The battle driver gets each form's name of its own (M9B_BRIDGE_*), the battle shows the plain species name. ---- */
/* (their numbers and the driver's names: host/gen9_battleforms.h) */

/* the forms' stats (G6Form: HP Atk Def SpA SpD Spe; types as their own, unchanged): Palafin-Hero and Eiscue-Noice. Gulping,
 * Gorging and Hangry have their species' stats, so they have no row here (their stats stay the Pokemon's own) */
static const G6Form g9b_stat_forms[] = {
    { N9B_PALAFIN, { 100, 160, 97, 106, 87, 100 }, { TYPE_WATER, TYPE_WATER }, { TYPE_WATER, TYPE_WATER } },
    { N9B_EISCUE, { 75, 80, 70, 65, 50, 130 }, { TYPE_ICE, TYPE_ICE }, { TYPE_ICE, TYPE_ICE } },
};
static u32 g9b_national(u32 species) { return species ? g6m_national_of(species & 0xFFFF) : 0; }
static int g9b_form_species(u32 species)
{
    u32 n = g9b_national(species);
    return n == N9B_PALAFIN || n == N9B_CRAMORANT || n == N9B_EISCUE || n == N9B_MORPEKO;
}
static int g9b_own(gptr out, u32 national, u32 ability)
{
    return out && colo_gen4_rules() && colo_mechanic(M_ABILITIES) && g9b_national(figthOutPokemonGetPokemonDataId(out)) == national &&
           fightOutPokemonIsUseHensinBuff(out) != 1 && g6_ability_of(out) == ability;
}
/* the form's stats, for a Pokemon in its form (g6_form_of): Hero and Noice only */
static const G6Form* g9b_form_of(gptr out)
{
    u32 n = g9b_national(figthOutPokemonGetPokemonDataId(out));
    for (u32 i = 0; i < sizeof g9b_stat_forms / sizeof g9b_stat_forms[0]; i++) if (g9b_stat_forms[i].species == n) return &g9b_stat_forms[i];
    return 0;
}
/* the form it is in for the whole battle, out or not (Palafin's Hero, Eiscue's Noice: G6Mon), else -1 */
static int g9b_lasting(gptr pokemon, u32 species)
{
    if (g7ash_lasting(pokemon, species) || g7_busted(pokemon, species) || g7_completed(pokemon, species)) return 1;   /* (Ash-Greninja, Mimikyu's Busted Form, Zygarde Complete) */
    u32 n = g9b_national(species);
    if (n != N9B_PALAFIN && n != N9B_EISCUE) return -1;
    G6Mon* mon = pokemon ? g6mon_of_copy(pokemon, 0) : 0;
    if (!mon) return 0;
    return n == N9B_PALAFIN ? (mon->hero ? G9B_HERO : 0) : (mon->noice ? G9B_NOICE : 0);
}
/* the form its model shows: Palafin's and Eiscue's lasting one (so it comes out in it), the others' as G6Volatile has it */
static u32 g9b_model_form(gptr out, const G6Volatile* v)
{
    int lasting = g9b_lasting(fightOutPokemonGetPokemonPtr(out), figthOutPokemonGetPokemonDataId(out));
    if (lasting >= 0) return (u32)lasting;
    return v ? v->form_shown : 0;
}

/* a battle form set: its stats from now (read_battler), its model made again by the game's next form check */
static void g9b_set(gptr out, u32 form, const char* why)
{
    G6Volatile* v = g6vol(out);
    if (!v || v->form == form) return;
    v->form = (u8)form;
    if (logging()) colo_log("gen9: forms2: %08x (#%u) form %u (%s)\n", out, g9b_national(figthOutPokemonGetPokemonDataId(out)), form, why);
}

/* ---- the battle's state: each slot's Pokemon (Zero to Hero: the one that left), the weather last seen (Ice Face), the
 * one whose HUD face waits for its new model (face_out, its old form) ---- */
static struct { G6Mon* slot[SLOTS]; u32 weather; u8 started; gptr face_out; u8 face_old; gptr surf_by; u16 surf_hp; gptr struck, spat; u8 spat_form; } g9b;
static void g9b_battle_start(void)
{
    memset(&g9b, 0, sizeof g9b);
    memset(&g9f_shell, 0, sizeof g9f_shell);   /* (Tera Shell's memory, host/gen6_mega.inc: not the last battle's) */
}

/* the HUD face (colo_fight_out_form_face): the form of the model on the field. One whose form changed and whose model the
 * game's change script hasn't made again yet keeps its old face (Eiscue's Ice Face broken at the hit, the model at the
 * move's end); one waiting in that script (g9b.face_out) too, until the new model is out */
static u32 g9b_face_form(gptr out, const G6Volatile* v)
{
    if (out && g9b.face_out == out) return g9b.face_old;
    int lasting = g9b_lasting(fightOutPokemonGetPokemonPtr(out), figthOutPokemonGetPokemonDataId(out));
    if (lasting >= 0 && v && v->form == (u32)lasting && v->form_shown != v->form) return v->form_shown;
    return g9b_model_form(out, v);
}
static void g9b_face_wait(gptr out, u32 old_form) { g9b.face_out = out; g9b.face_old = (u8)old_form; }
/* the new face loaded into the game's face cache before the change (g6m_load_face_key waits for it) */
static void g9b_face_preload(gptr out)
{
    gptr was = g9b.face_out;
    g9b.face_out = 0;
    gptr pokemon = fightOutPokemonGetPokemonPtr(out);
    u32 species = figthOutPokemonGetPokemonDataId(out) & 0xFFFF;
    u16 key = colo_fight_out_form_face(out, pokemon, species, pokemon ? (pokemonCheckRare(pokemon) & 0xFF) != 0 : 0);
    g9b.face_out = was;
    g6m_load_face_key(key);
}
/* the game's change script has put the new model on the field (fightSeqFightEffect's effect 0: patches/series-xd/871):
 * the HUD shows its face now */
void colo_gen6_form_model_swapped(gptr out)
{
    if (out && (figthOutPokemonGetPokemonDataId(out) & 0xFFFF) == 385) g6m_refresh_hud(out);   /* (Castform's of this weather, or its own again: g6m_active_form) */
    if (!out || g9b.face_out != out) return;
    g9b.face_out = 0;
    g6m_refresh_hud(out);
}


/* Cramorant with its prey, and without it again: its model changes between two pictures, where it stands or under water, as in the
 * newest games (Sword's script for the catch, ee035, is empty; the spit's ends with the other model in place). 0: not a Cramorant's, or
 * nothing to change: the game's own check goes on. spits: beaten or not, and the picture is of it */
static int g9b_swap(gptr out, u32 species, int spits)
{
#if COLO_XD
    extern u32 colo_form_swap(gptr out, u32 filmed);   /* host/xd/form_scene.c */
    G6Volatile* v = out ? g6vol(out) : 0;
    if (!v || g9b_national(species) != N9B_CRAMORANT || !(alive(out) || spits) || v->form == v->form_shown || !colo_pack_form_model(species & 0xFFFF, 1)) return 0;
    const u8 was = v->form_shown;
    v->form_shown = v->form;
    g9b_face_wait(out, was);
    g9b_face_preload(out);
    if (!fightOutPokemonGetJoutaiMigawariHp(out) && !colo_form_swap(out, (u32)spits)) { v->form_shown = was; g9b.face_out = 0; return 0; }
    g9b.face_out = 0;
    g6m_refresh_hud(out);
    return 1;
#else
    (void)out; (void)species; (void)spits;
    return 0;
#endif
}

/* Zero to Hero: it left the field with HP */
static void g9b_left(gptr out, gptr pokemon)
{
    if (!pokemon || !(pokemonGetStatus(pokemon, 0, 0x83, 0) & 0xFFFF)) return;
    if (g9b_national(pokemonGetStatus(pokemon, 0, 0x6E, 0)) != N9B_PALAFIN) return;
    if ((pokemonGetTokuseiDataId(pokemon) & 0xFFFF) != AB9_ZERO_TO_HERO && !(out && g6_ability_of(out) == AB9_ZERO_TO_HERO)) return;
    if (out && fightOutPokemonIsUseHensinBuff(out) == 1) return;
    G6Mon* mon = g6mon_of_copy(pokemon, 1);
    if (!mon || mon->hero) return;
    mon->hero = 1;
    mon->hero_said = 0;
    if (logging()) colo_log("gen9: forms2: Palafin %08x left the field: Hero Form for the battle\n", pokemon);
}
/* the battle copy (a FightPokemon's) of the Pokemon a G6Mon is for, in either side's parties, 0 if none */
extern gptr fightTrainerGetStatus(gptr trainer, u32 slot, u32 field, u32 index);
extern gptr fightPokemonGetPokemonPtr(gptr fight_pokemon);
static gptr g9b_copy_of(const G6Mon* m)
{
    for (int side = 0; m && side < 2; side++) {
        for (u32 t = 0; t < 2; t++) {
            gptr trainer = side_ptr(side) ? fightSideGetValidFightTrainerPtr(side_ptr(side), t) : 0;
            for (u32 k = 0; trainer && k < 6; k++) {
                gptr fp = fightTrainerGetStatus(trainer, 0, 0x45, k);
                gptr copy = fp ? fightPokemonGetPokemonPtr(fp) : 0;
                if (copy && g6mon_of_copy(copy, 0) == m) return copy;
            }
        }
    }
    return 0;
}
/* the game's switch-out (colo_gen6_switch_out: its trainer's switch, U-turn, Baton Pass...) */
static void g9b_switch_out(gptr out)
{
    if (!out || !colo_gen4_rules()) return;
    g9b_left(out, fightOutPokemonGetPokemonPtr(out));
}

/* out of sight (Dive's, Dig's, Fly's, Bounce's, Shadow Force's, Sky Drop's turn) */
static int g9b_hidden(gptr out) { return fightOutPokemonIsJoutaiKie(out) || colo_gen4_vanished(out); }

/* ---- Ice Face: the hit (calc6), its critical hit and effectiveness ---- */
static int g9b_ice_blocks(const Battler* a, const Battler* d, int physical)
{
    if (!physical || !d->out || !a->out || a->out == d->out || !g9b_own(d->out, N9B_EISCUE, AB9_ICE_FACE) || !ignorable(a, d, AB9_ICE_FACE)) return 0;
    if (fightOutPokemonGetJoutaiMigawariHp(d->out)) return 0;
    return g9b_lasting(fightOutPokemonGetPokemonPtr(d->out), d->species) == 0;
}
static int g9b_physical(const Battler* a, u32 move, u32 type)
{
    return g7_category(a->out, move, colo_move_category(move, type) & 0xFF) == PHYSICAL;
}
static gptr g9b_iced;   /* (the Eiscue whose Ice Face took the hit, said after it: g9b_after_damage) */
static u32 g9b_ice_face(const Battler* a, const Battler* d, int physical, u32 damage)
{
    if (!damage || !g9b_ice_blocks(a, d, physical)) return damage;
    G6Mon* mon = g6mon(d->out);
    if (!mon) return damage;
    mon->noice = 1;
    g9b_iced = d->out;
    g9b_set(d->out, G9B_NOICE, "Ice Face took the hit");   /* (a multi-hit move's next hits meet the Noice Face) */
    return 0;
}
static int g9b_no_crit(gptr attacker, gptr defender, u32 move)
{
    if (!attacker || !defender) return 0;
    Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
    u32 type = used_type(attacker, move);
    return g9b_ice_blocks(&a, &d, g9b_physical(&a, move, type));
}
/* the game's own effectiveness, for its message (colo_gen4_type_hit): neither super effective nor not very at the Ice Face */
/* a move's damage that didn't come from the formula (WS_HP_DEC: colo_gen4_resist_berry_hit): fixed damage (Seismic Toss,
 * Super Fang, Endeavor, Counter, Metal Burst, Bide), a one-hit KO, Beat Up. Ice Face takes a physical one, Disguise any
 * (Showdown's onDamage: any damage from a move) */
static s32 g9b_hp_block(gptr target, s32 damage)
{
    gptr attacker = g4.mover;
    if (!attacker || !target || attacker == target) return damage;
    u32 move = fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF;
    if (!move || g9_status_move(move)) return damage;
    Battler a, d; read_battler(attacker, &a); read_battler(target, &d);
    s32 was = damage;
    damage = (s32)g7a_disguise(&a, &d, (u32)damage);
    if (damage) damage = (s32)g9b_ice_face(&a, &d, g9b_physical(&a, move, used_type(attacker, move)), (u32)damage);
    if (!damage && logging()) colo_log("gen9: forms2: %08x took move %u's %d (not the formula's) on its decoy\n", target, move, was);
    return damage;
}
/* the hit Ice Face or Disguise took (g6_after_damage): a hit all the same */
static int g9b_decoy_hit(gptr defender) { return defender && (g9b_iced == defender || g7a_disguised == defender); }

static int g9b_neutral_hit(gptr attacker, gptr defender)
{
    if (!attacker || !defender) return 0;
    if (g9b_iced && g9b_iced == defender) return 1;
    if (!g9b_own(defender, N9B_EISCUE, AB9_ICE_FACE)) return 0;
    Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
    u32 move = fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF;
    return g9b_ice_blocks(&a, &d, g9b_physical(&a, move, used_type(attacker, move)));
}
static u32 g9b_effectiveness(const Battler* a, const Battler* d, u32 move, u32 type, u32 e)
{
    if (!e || !a || !d || !a->out || !d->out) return e;
    if (g9b_iced && g9b_iced == d->out) return 4;   /* (the hit it just took: the game asks again for its message) */
    return g9b_ice_blocks(a, d, g9b_physical(a, move, type)) ? 4 : e;
}

/* ---- Aura Wheel's type ---- */
/* (by its form, not the ability: Showdown's onModifyType, species Morpeko-Hangry; a Hangry Morpeko under Gastro Acid stays
 * Hangry) */
static u32 g9b_type(gptr attacker, u32 move, u32 type)
{
    if (g6_national(move) != N9B_AURA_WHEEL || !attacker) return type;
    G6Volatile* v = g6vol(attacker);
    return v && v->form == G9B_HANGRY && g9b_national(figthOutPokemonGetPokemonDataId(attacker)) == N9B_MORPEKO ? TYPE_DARK : TYPE_ELECTRIC;
}
/* Aura Wheel fails for any but Morpeko (Mimic, Sketch, Copycat, Assist, Mirror Move: Showdown's onTry, "But it failed!") */
static gptr g9b_cant_use(gptr out, u32 move)
{
    if (!out || !colo_gen4_rules() || g6_national(move & 0xFFFF) != N9B_AURA_WHEEL) return 0;
    if (g9b_national(figthOutPokemonGetPokemonDataId(out)) == N9B_MORPEKO) return 0;
    build_scripts();
    return s7_failed;
}

/* ---- Gulp Missile: the catch ---- */
static void g9b_catch(gptr out, const char* why)
{
    G6Volatile* v = g6vol(out);
    if (!v || v->form || !g9b_own(out, N9B_CRAMORANT, AB9_GULP_MISSILE)) return;
    Battler b; read_battler(out, &b);
    if (!b.hp) return;
    /* (Surf's catch is shown after its first hit, but the games choose the prey from Cramorant's HP as Surf hits,
     * before anything the hit sets off -- a Rowap Berry, Shell Bell -- changes it: Showdown's onSourceTryPrimaryHit) */
    u32 hp = (g9b.surf_by == out && why[0] == 'S') ? g9b.surf_hp : b.hp;
    g9b_set(out, hp * 2 <= b.max_hp ? G9B_GORGING : G9B_GULPING, why);
}
/* a move starts (g6a_move_starts) */
static void g9b_move_starts(gptr attacker, u32 move)
{
    (void)attacker; (void)move;
    g9b_iced = 0;   /* (a hit Ice Face took is the last move's) */
    g9b.surf_by = g9b.struck = g9b.spat = 0;
    g6_relic_sung = 0;
    if (g9b.face_out) { gptr o = g9b.face_out; g9b.face_out = 0; if (alive(o)) g6m_refresh_hud(o); }   /* (a change script that never put its model out) */
}
/* nothing has stopped it (flinch, sleep, freeze, full paralysis, confusion: colo_gen4_move_proceeds): Dive's first turn
 * (Showdown's onTryMove) */
static void g9b_move_proceeds(gptr attacker)
{
    u32 move = attacker ? fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF : 0;
    if (move) g6_stance_change(attacker, move);   /* (host/gen6_abilities.inc) */
    if (attacker && g6_national(move) == N9B_SURF) { Battler b; read_battler(attacker, &b); g9b.surf_by = attacker; g9b.surf_hp = (u16)b.hp; return; }
    if (!attacker || g6_national(move) != N9B_DIVE || g9b_hidden(attacker)) return;   /* (its first turn only) */
    g9b_catch(attacker, "Dive");
}
/* the spit, at the attacker: a quarter of its most HP (Rough Skin's script, the ability's name), then Defense down one or
 * paralysis; Cramorant its own form again */
#if COLO_XD
/* Rough Skin's script in XD: flags (0x36), the burst on the one hurt (0x46) and the wait for it (0x0b), then from here the damage
 * (0x0c), the words and the faint: where it goes on when the prey's own scene has shown the hit */
enum { SPIT_HURT = 18, SPIT_FLAGS = 0x00100100 };
static void g9b_spat(gptr cramorant)
{
    g9b_set(cramorant, 0, "spat its prey");
    g9b_swap(cramorant, figthOutPokemonGetPokemonDataId(cramorant) & 0xFFFF, 1);   /* (the hit it spits for can have been its last) */
}
#endif
/* the prey flies at it and strikes, Cramorant without it from then on (host/xd/spit_scene.c); 1: shown, now or before its fall */
static int g9b_spit_seen(gptr cramorant, gptr attacker, u32 form)
{
#if COLO_XD
    extern u32 colo_spit_scene(gptr spitter, gptr target, u32 prey, void (*spat)(gptr));
    extern u32 colo_xd_species(u32 species);
    if (g9b.spat == cramorant) return 1;
    return !(rd32(wsa(A_FLAGS)) & 0x80) && !fightOutPokemonGetJoutaiMigawariHp(cramorant) && rd8(S_ROUGH_SKIN + SPIT_HURT) == 0x0C &&
           colo_spit_scene(cramorant, attacker, form == G9B_GORGING ? 25u : colo_xd_species(926), g9b_spat);
#else
    (void)cramorant; (void)attacker; (void)form;
    return 0;
#endif
}
static void g9b_spit(gptr cramorant, gptr attacker, u32 form)
{
    Battler a; read_battler(attacker, &a);
    gptr waza = pokemonGetStatus(attacker, 0, 0xD9, 0), hurt = S_ROUGH_SKIN;
#if COLO_XD
    if (g9b.spat == cramorant) { colo_xd_mega_camera(fightOutPokemon_GetSequencePtr(attacker)); colo_xd_mega_camera(0); }   /* (one shot of it: the picture is still of the place where Cramorant fell) */
    if (g9b_spit_seen(cramorant, attacker, form)) hurt = S_ROUGH_SKIN + SPIT_HURT;
#endif
    if (a.ability != AB_MAGIC_GUARD) {
        u32 was = wazaGetStatus(waza, 0, 0x2D, 0);
        wazaSetStatus(waza, 0, 0x2D, 0, (u32)-divided(-(s32)a.base_hp, 4));
#if COLO_XD
        if (hurt != S_ROUGH_SKIN) wr32(wsa(A_FLAGS), rd32(wsa(A_FLAGS)) | SPIT_FLAGS);
#endif
        run(hurt);
        wazaSetStatus(waza, 0, 0x2D, 0, was);
        read_battler(attacker, &a);
    }
    if (a.hp && fightOutPokemonCheckFightOut(attacker) == 1) {
        if (form == G9B_GULPING) {
            /* Defense down one through the game's own stat command (as King's Shield's), Cramorant making it: Clear Body,
             * White Smoke, Mist, Big Pecks, Full Metal Body, Clear Amulet, Flower Veil stop it, Mirror Armor sends it back,
             * Defiant answers; not stopped by a substitute (Showdown's boost from the ability) */
            build_scripts();
            g6_stat_source(cramorant);
            run(s9b_spit_defense);
            g6_stat_source(0);
        } else {
            int side = side_of_out(attacker);
            /* (a substitute doesn't stop it; Flower Veil does, for its side's Grass types) */
            if (!a.status && !has_type(&a, TYPE_ELECTRIC) && a.ability != AB_LIMBER &&
                !(has_type(&a, TYPE_GRASS) && g6_side_has(attacker, AB6_FLOWER_VEIL)) &&
                !(side >= 0 && fightSideIsJoutaiDataId(side_ptr(side), 0x4B) == 1) &&
                !(a.ability == 102 /* Leaf Guard */ && weather_now() == WEATHER_SUN) &&
                !(g6.terrain == G6_TERRAIN_MISTY && g6_is_grounded(attacker)) && !g9a_status_immune(attacker, 5) && !g7a_status_immune(attacker, 5)) {
                wr8(wsa(EFFECT_BYTE), 5 | 0x40);
                wr32(wsa(A_FLAGS), rd32(wsa(A_FLAGS)) | 0x2000);
                run(S_CONTACT_STATUS);
            }
        }
    }
    g9b_set(cramorant, 0, "spat its prey");
}
/* one a move of `attacker`'s has hit, with prey in its beak: which (0: none, or it cannot spit) */
static u32 g9b_spits(gptr cramorant, gptr attacker)
{
    if (!attacker || attacker == cramorant || !g9b_own(cramorant, N9B_CRAMORANT, AB9_GULP_MISSILE) || g9b_hidden(cramorant)) return 0;
    G6Volatile* v = g6vol(cramorant);
    const u32 move = fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF, form = g9b.spat == cramorant ? g9b.spat_form : v ? v->form : 0;
    if (!form || g9_status_move(move) || !alive(attacker) || fightOutPokemonCheckFightOut(attacker) != 1) return 0;
    if (logging()) colo_log("gen9: forms2: Cramorant %08x spits its %s at %08x%s\n", cramorant, form == G9B_GORGING ? "Pikachu" : "Arrokuda", attacker,
                            alive(cramorant) ? "" : g9b.spat == cramorant ? ", which it did before its fall" : ", beaten");
    return form;
}
/* a move's damage to it, as the game takes its HP (g6_illusion_hit) */
static void g9b_struck(gptr target) { g9b.struck = target; }
/* it is about to fall (colo_gen6_before_faint): beaten by a move's hit it spits all the same, and first (Showdown's onDamagingHit
 * comes before the faint). An attacker which that would beat as well falls after it as ever, so that who is left stays the same: only
 * the prey strikes here then, and what it does to it comes after the hit (g9b_after_damage) */
static void g9b_falls(gptr out)
{
    const int hit = g9b.struck == out;
    g9b.struck = 0;
    const gptr attacker = hit ? fightTargetGetPtrAsNowFightType(0x11, 0) : 0;
    const u32 form = attacker ? g9b_spits(out, attacker) : 0;
    if (!form) return;
    Battler a; read_battler(attacker, &a);
    const u32 flags = rd32(wsa(A_FLAGS)), effect = rd8(wsa(EFFECT_BYTE));
    const gptr was = fightFloorGetStatus(0, 0, 0x4B, 0);
    if (a.ability == AB_MAGIC_GUARD || (s32)a.hp > -divided(-(s32)a.base_hp, 4)) g9b_spit(out, attacker, form);
#if COLO_XD
    else if (g9b_spit_seen(out, attacker, form)) { extern void colo_spit_drops(void); colo_spit_drops(); g9b.spat = out; g9b.spat_form = (u8)form; }
#endif
    wr32(wsa(A_FLAGS), flags); wr8(wsa(EFFECT_BYTE), (u8)effect);
    fightFloorSetStatus(0, 0, 0x4B, 0, was);
}

/* ---- after a hit (g9a_after_damage): Ice Face said, the Surf catch, the spit ---- */
static int g9b_after_damage(gptr attacker, gptr defender, int took)
{
    int ran = 0;
    if (g9b_iced == defender) {
        g9b_iced = 0;
        g9a_say(defender, M9A_ICE_FACE);
        ran = 1;
    }
    /* the look the hit broke, now: Ice Face's, Disguise's (said by host/gen7_abilities.inc just before) */
    const u32 hit = defender ? figthOutPokemonGetPokemonDataId(defender) & 0xFFFF : 0;
    if ((hit == SP_MIMIKYU || g9b_national(hit) == N9B_EISCUE) && g6_form_scene(defender)) { run(s6a_change_over); ran = 1; }
    /* (only a Surf that went ahead this turn: a fully paralyzed, flinched or sleeping Cramorant's move still ends
     * through the game's after-damage step, with the last turn's hit still marked) */
    if (attacker != defender && g9b.surf_by == attacker && g6_national(fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF) == N9B_SURF) {
        g9b_catch(attacker, "Surf");
        g9b_swap(attacker, figthOutPokemonGetPokemonDataId(attacker) & 0xFFFF, 0);
    }
    const u32 prey = took ? g9b_spits(defender, attacker) : 0;
    if (prey) { g9b_spit(defender, attacker, prey); ran = 1; }
    g9b.struck = g9b.spat = 0;
    return ran;
}

/* ---- Ice Face back: as hail starts (the weather seen changes to hail), or as it comes out in hail ---- */
static void g9b_ice_back(gptr out)
{
    if (!g9b_own(out, N9B_EISCUE, AB9_ICE_FACE) || !alive(out)) return;
    G6Mon* mon = g6mon(out);
    if (!mon || !mon->noice) return;
    mon->noice = 0;
    g9b_set(out, 0, "Ice Face back in the hail");
    const int shown = g6_form_scene(out);
    g9a_say(out, M9A_ICE_FACE_BACK);
    if (shown) run(s6a_change_over);
}
static void g9b_field(void)
{
    u32 w = weather_now();
    if (w == WEATHER_HAIL && g9b.weather != WEATHER_HAIL && g9b.started)
        for (int i = 0; i < SLOTS; i++) if (g4.b[i].out && fightOutPokemonCheckFightOut(g4.b[i].out) == 1) g9b_ice_back(g4.b[i].out);
    g9b.weather = w;
    g9b.started = 1;
}

/* ---- as they come out (g9a_appear): who left each slot (Zero to Hero), the lasting forms put on, Palafin's line,
 * Eiscue's Ice Face in hail ---- */
static void g9b_appear(gptr* order, int n)
{
    for (int i = 0; i < SLOTS; i++) {
        gptr out = g4.b[i].out;
        G6Mon* m = out && fightOutPokemonCheckFightOut(out) == 1 ? g6mon(out) : 0;
        if (g9b.slot[i] && g9b.slot[i] != m) {
            int still = 0;   /* (one still out in another slot: Ally Switch) */
            for (int j = 0; j < SLOTS; j++) if (g4.b[j].out && fightOutPokemonCheckFightOut(g4.b[j].out) == 1 && g6mon(g4.b[j].out) == g9b.slot[i]) still = 1;
            if (!still) g9b_left(0, g9b_copy_of(g9b.slot[i]));
        }
        g9b.slot[i] = m;
    }
    for (int k = 0; k < n; k++) {
        gptr out = order[k];
        if (!out || !alive(out)) continue;
        G6Volatile* v = g6vol(out);
        int lasting = g9b_lasting(fightOutPokemonGetPokemonPtr(out), figthOutPokemonGetPokemonDataId(out));
        if (v && lasting >= 0 && v->form != (u32)lasting) { v->form = (u8)lasting; v->form_shown = (u8)lasting; }
        if (g9b_own(out, N9B_PALAFIN, AB9_ZERO_TO_HERO)) {
            G6Mon* mon = g6mon(out);
            if (mon && mon->hero && !mon->hero_said) {
                mon->hero_said = 1;
                g6m_refresh_hud(out);
                g9a_say(out, M9A_ZERO_TO_HERO);
            }
        }
        if (weather_now() == WEATHER_HAIL) g9b_ice_back(out);
    }
    g9b_field();
}
/* ---- each Pokemon's end of the turn (late): Hunger Switch; the weather (Ice Face) ---- */
static void g9b_turn_end(gptr out)
{
    if (g9b.face_out) { gptr o = g9b.face_out; g9b.face_out = 0; if (alive(o)) g6m_refresh_hud(o); }   /* (as at a move's start) */
    g9b_field();
    if (!g9b_own(out, N9B_MORPEKO, AB9_HUNGER_SWITCH) || !alive(out)) return;
    G6Volatile* v = g6vol(out);
    if (v) g9b_set(out, v->form ? 0 : G9B_HANGRY, "Hunger Switch");
}

/* ---- for the battle driver (host/gen6_mega.inc colo_bridge_form, host/xd/harness.inc) ---- */
static gptr g9b_bridge_name(u32 species, u32 form)
{
    u32 n = g9b_national(species), key = 0;
    if (!form) return 0;
    if (n == N9B_PALAFIN) key = M9B_BRIDGE_HERO;
    else if (n == N9B_CRAMORANT) key = form == G9B_GORGING ? M9B_BRIDGE_GORGING : M9B_BRIDGE_GULPING;
    else if (n == N9B_EISCUE) key = M9B_BRIDGE_NOICE;
    else if (n == N9B_MORPEKO) key = M9B_BRIDGE_HANGRY;
    return key ? GSmsgGetGSchar(MSG(key)) : 0;
}
/* the stats of a Pokemon out in Palafin's Hero or Eiscue's Noice form (Attack, Defense, Sp. Atk, Sp. Def, Speed), 0 else */
int colo_bridge_battle_form_stats(gptr out, u32 stats[5])
{
    if (!out || !colo_gen4_rules()) return 0;
    G6Volatile* v = g6vol(out);
    const G6Form* f = v && v->form ? g9b_form_of(out) : 0;
    if (v && v->form && (figthOutPokemonGetPokemonDataId(out) & 0xFFFF) == SP_GRENINJA_BOND)
        f = g6_form_of(out);
    if (!f) return 0;
    gptr pokemon = fightOutPokemonGetPokemonPtr(out);
    u32 level = figthOutPokemonGetLevel(out);
    for (u32 i = 0; i < 5; i++) stats[i] = g6_stat_from(pokemon, level, f->stats[1 + i], 1 + i);
    return 1;
}
/* the same for one not out: Palafin's Hero and Eiscue's Noice last the battle */
int colo_bridge_battle_form_stats_in_party(gptr pokemon, u32 stats[5])
{
    if (!pokemon || !colo_gen4_rules() || !side_ptr(0) || !side_ptr(1)) return 0;
    u32 species = pokemonGetStatus(pokemon, 0, 0x6E, 0) & 0xFFFF;
    if (g9b_lasting(pokemon, species) <= 0) return 0;
    u32 n = g9b_national(species);
    const G6Form* f = 0;
    for (u32 i = 0; i < sizeof g9b_stat_forms / sizeof g9b_stat_forms[0]; i++) if (g9b_stat_forms[i].species == n) f = &g9b_stat_forms[i];
    if (species == SP_GRENINJA_BOND)
        for (u32 i = 0; i < sizeof g6_forms / sizeof g6_forms[0]; i++)
            if (g6_forms[i].species == species) { f = &g6_forms[i]; break; }
    if (!f) return 0;
    u32 level = pokemonGetStatus(pokemon, 0, 0x7A, 0) & 0xFF;
    for (u32 i = 0; i < 5; i++) stats[i] = g6_stat_from(pokemon, level, f->stats[1 + i], 1 + i);
    return 1;
}
