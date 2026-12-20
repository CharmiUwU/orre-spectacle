/* Terapagos's forms (forms job, 2026-12-14), as host/gen6_megas.h's rows (G6Mega), played by the Mega Evolution
 * machinery (host/gen6_mega.inc) after Legends: Z-A's Megas (G6M_ALL). Pokemon Showdown is the reference (data/pokedex.ts
 * Terapagos-Terastal and -Stellar, data/abilities.ts Tera Shift, Tera Shell and Teraform Zero, sim/pokemon.ts
 * runEffectiveness and updateMaxHp, sim/battle-actions.ts terastallize and modifyDamage, data/moves.ts Tera Starstorm).
 *
 * - Terastal Form: Terapagos with Tera Shift becomes it as it first comes out, before any other ability (Tera Shift's
 *   onSwitchIn, priority 2), and stays it for the battle, out or not (formeChange isPermanent). Its row is the table's
 *   Primal-style one (primal 1: g6m_appear changes it as Primal Reversion does), its ability Tera Shell.
 * - Stellar Form: a Terapagos in its Terastal Form can become it once its trainer chooses to, as a Mega Evolution is
 *   chosen (the move window's switch, the bridge's "mega": the trainer's one Mega Evolution of the battle); its ability
 *   Teraform Zero ends the weather and the terrain as it changes. It is Terastallized as the Stellar type: each of its
 *   moves of its own type (Normal) does twice the damage (in place of the same-type half again), every other one a
 *   fifth more (4915/4096), every time (Showdown records no boosted type for Terapagos-Stellar); its Tera Starstorm is
 *   the Stellar type (the game's "???" type, which every type takes neutrally) and physical when its Attack is higher
 *   than its Sp. Atk, as they stand.
 * - Each change gives it the form's most HP, the damage it has taken kept (updateMaxHp); put back as the battle ends.
 * Model and pictures: the launcher's forms.json for 1024 (form 1 Terastal, 2 Stellar: the Scarlet update's
 * pm1130_12_00 and pm1130_13_00), as the Megas'. Their stats, types (Normal 0), ability (the port's numbers:
 * host/gen9_abilities.h), weight (hg). */
enum { G9_FORMS = 2, N_TERAPAGOS = 1024 };
static const G6Mega g9_forms[G9_FORMS] = {
    { 1024, 0, 1, 1, { 95, 95, 110, 105, 110, 85 }, { 0, 0 }, 309, 160, "TERAPAGOS-TERASTAL" },   /* Terapagos-Terastal, Tera Shift, Tera Shell */
    { 1024, 0, 2, 0, { 160, 105, 110, 130, 110, 85 }, { 0, 0 }, 310, 770, "TERAPAGOS-STELLAR" },   /* Terapagos-Stellar, Terastallization, Teraform Zero */
};
/* their names follow Legends: Z-A's Megas' (M9M_NAME + G9_MEGAS on: host/gen6_mega_text.h): plain TERAPAGOS, as the
 * real games name it in battle (and as the HP box has room for); the bridge's names for the two forms are their own
 * (M9F_BRIDGE_*: colo_bridge_mega_name). Their battle text (MSG(0xC20 + n)): {1e} the Pokemon */
enum { M9F_FIRST = 0xC20, M9F_TERA_SHIFT = M9F_FIRST, M9F_STELLAR, M9F_PILL, M9F_PILL_ON, M9F_PILL_R, M9F_PILL_R_ON,
       M9F_BRIDGE_TERASTAL, M9F_BRIDGE_STELLAR, M9F_LAST };
#define G9_FORM_TEXTS \
    { M9M_NAME + G9_MEGAS + 0, "TERAPAGOS" }, \
    { M9M_NAME + G9_MEGAS + 1, "TERAPAGOS" }, \
    { M9F_BRIDGE_TERASTAL, "TERAPAGOS-TERASTAL" }, \
    { M9F_BRIDGE_STELLAR, "TERAPAGOS-STELLAR" }, \
    { M9F_TERA_SHIFT, "{1e} transformed!" }, \
    { M9F_STELLAR, "{1e} has Terastallized{00}into the STELLAR type!" }, \
    { M9F_PILL, "{07:03}TERASTALLIZE" }, \
    { M9F_PILL_ON, "{07:03}TERASTALLIZE" }, \
    { M9F_PILL_R, "{07:03}R: TERASTALLIZE" }, \
    { M9F_PILL_R_ON, "{07:03}R: TERASTALLIZE" },
