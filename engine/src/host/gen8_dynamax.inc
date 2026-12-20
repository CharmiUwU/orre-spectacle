/* ---- Dynamax (generation 8's, Sword and Shield's: a mechanic a player turns on), for XD ----
 * Included by host/gen4.c (at the end, after the others). Sword and Shield are the rules; where a detail had to be
 * looked up, Pokemon Showdown's generation 8 (sim/battle-actions.ts canDynamax, getMaxMove, getActiveMaxMove, runMove,
 * data/conditions.ts dynamax, data/moves.ts maxguard and each Max/G-Max Move) and Sword 1.3.2's own data (each move's
 * Max Move power: bin/pml/waza, host/gen8_maxpower.h; the names and the battle text: host/gen8_dynamax_text.h).
 *
 * - On: generation 4's rules and COLO_DYNAMAX=1 (or the pack's mechanic bit 25, M_DYNAMAX).
 * - A side Dynamaxes once a battle (its trainer's once), with a move, one Pokemon; not Zacian, Zamazenta, Eternatus, nor
 *   one that is Mega Evolved, Primal or Ultra, holds a Mega Stone, an orb or a Z-Crystal, or could Mega Evolve. It
 *   happens after the turn's Mega Evolutions, before the first move (Showdown's runDynamax after megaEvo), fastest
 *   first. Its HP and most HP double (Dynamax Level 10: ratio 1.5 + 10 x 0.05); Minimize's, a substitute and Torment go.
 *   It lasts the turn it began and two more: it ends at the end of the third (after the replacements come out), as it
 *   leaves (switch, U-turn, Eject Button...) or faints, and as the battle ends; its HP then is ceil(HP x most / most
 *   Dynamaxed). A Pokemon with a Gigantamax form Gigantamaxes (always: the owner's rule).
 * - While Dynamaxed: each damaging move is its type's Max Move (the type after -ate, Weather Ball...), or its G-Max Move
 *   when that is of the same type; each status move is Max Guard. A Max Move has its base move's category, Sword's
 *   Max Move power for its base move (G-Max Drum Solo, Fireball, Hydrosnipe 160), never misses, makes no contact, has
 *   no added effect of its base move, hits one foe, priority 0 (Max Guard +4); through Protect and its like it does a
 *   quarter ("couldn't fully protect itself"); Max Guard stops every move but its own list (and the Max Moves),
 *   sharing Protect's chain. After the hit, its effect: stats of each foe down one or of its side up one, a weather,
 *   a terrain; a G-Max Move's own.
 * - It can't flinch; Choice items and Gorilla Tactics neither boost nor lock it; Encore, Disable, Instruct, Skill Swap
 *   and Torment fail at it; Low Kick, Grass Knot, Heat Crash, Heavy Slam, Roar, Whirlwind, Dragon Tail, Circle Throw and
 *   Red Card are blocked by it; the one-hit KO moves don't affect it; Destiny Bond doesn't take it; Behemoth Blade,
 *   Behemoth Bash and Dynamax Cannon do it double. The HP a fraction of most HP takes or gives (weather, poison, burn,
 *   Leech Seed, Leftovers, Life Orb, Rocky Helmet...) is of its most HP before Dynamax (Showdown's baseMaxhp).
 */

#include "gen8_maxpower.h"
extern u32 fightOutPokemonCheckWriteJoutaiDataId(gptr out, u32 joutai);
extern u32 fightOutPokemonCheckFightActionWazaSelect(gptr fop, u32 create);

static int g8d_on(void)
{
    static int env = -1;
    if (env < 0) env = getenv("COLO_DYNAMAX") && !strcmp(getenv("COLO_DYNAMAX"), "1");
    return colo_gen4_rules() && (env || colo_mechanic(M_DYNAMAX));
}
#define G8D_LOG(...) do { if (logging()) colo_log(__VA_ARGS__); } while (0)

/* the National numbers the rules name */
enum { N8_STRUGGLE = 165, N8_PROTECT = 182, N8_LOW_KICK = 67, N8_GRASS_KNOT = 447, N8_HEAT_CRASH = 535, N8_HEAVY_SLAM = 484,
       N8_GUILLOTINE = 12, N8_HORN_DRILL = 32, N8_FISSURE = 90, N8_SHEER_COLD = 329, N8_ENCORE = 227, N8_TORMENT = 259,
       N8_DISABLE = 50, N8_INSTRUCT = 689, N8_SKILL_SWAP = 285, N8_ROAR = 46, N8_WHIRLWIND = 18, N8_DRAGON_TAIL = 525,
       N8_CIRCLE_THROW = 509, N8_BEHEMOTH_BLADE = 781, N8_BEHEMOTH_BASH = 782, N8_DYNAMAX_CANNON = 744,
       N8_SHEDINJA = 292, N8_ZACIAN = 888, N8_ZAMAZENTA = 889, N8_ETERNATUS = 890 };
/* the moves Max Guard lets through (Showdown's maxguard bypassesMaxGuard), by National number */
static const u16 g8d_guard_bypass[] = { 367, 495, 502, 312, 597, 811, 590, 383, 174, 777, 353, 364, 248, 215, 607, 336,
                                        816, 791, 212, 195, 589, 379, 46, 272, 715 };

/* the Gigantamax Pokemon (Sword 1.3.2's, base game and both DLCs), by National number, each with its G-Max Move:
 * Sword's own index (gwazaname, M8D_GMAX_NAME + i) and its type. Meowth only in its own form (not Alolan nor Galarian:
 * their own rows), Urshifu Rapid Strike Style its own row (G-Max Rapid Flow) */
typedef struct { u16 national; u8 gmax, type; } G8Gmax;
static const G8Gmax g8_gmax[] = {
    { 3, 26, TYPE_GRASS }, { 6, 0, TYPE_FIRE }, { 9, 27, TYPE_WATER }, { 12, 1, TYPE_BUG }, { 25, 2, TYPE_ELECTRIC },
    { 52, 3, TYPE_NORMAL }, { 68, 4, TYPE_FIGHTING }, { 94, 5, TYPE_GHOST }, { 99, 24, TYPE_WATER }, { 131, 6, TYPE_ICE },
    { 133, 7, TYPE_NORMAL }, { 143, 8, TYPE_NORMAL }, { 569, 9, TYPE_POISON }, { 809, 23, TYPE_STEEL }, { 812, 28, TYPE_GRASS },
    { 815, 29, TYPE_FIRE }, { 818, 30, TYPE_WATER }, { 823, 11, TYPE_FLYING }, { 826, 15, TYPE_PSYCHIC }, { 834, 10, TYPE_WATER },
    { 839, 16, TYPE_ROCK }, { 841, 19, TYPE_GRASS }, { 842, 20, TYPE_GRASS }, { 844, 17, TYPE_GROUND }, { 849, 12, TYPE_ELECTRIC },
    { 851, 25, TYPE_FIRE }, { 858, 21, TYPE_FAIRY }, { 861, 18, TYPE_DARK }, { 869, 13, TYPE_FAIRY }, { 879, 22, TYPE_STEEL },
    { 884, 14, TYPE_DRAGON }, { 892, 31, TYPE_DARK },
};
enum { G8G_WILDFIRE = 0, G8G_BEFUDDLE, G8G_VOLT_CRASH, G8G_GOLD_RUSH, G8G_CHI_STRIKE, G8G_TERROR, G8G_RESONANCE, G8G_CUDDLE,
       G8G_REPLENISH, G8G_MALODOR, G8G_STONESURGE, G8G_WIND_RAGE, G8G_STUN_SHOCK, G8G_FINALE, G8G_DEPLETION, G8G_GRAVITAS,
       G8G_VOLCALITH, G8G_SANDBLAST, G8G_SNOOZE, G8G_TARTNESS, G8G_SWEETNESS, G8G_SMITE, G8G_STEELSURGE, G8G_MELTDOWN,
       G8G_FOAM_BURST, G8G_CENTIFERNO, G8G_VINE_LASH, G8G_CANNONADE, G8G_DRUM_SOLO, G8G_FIREBALL, G8G_HYDROSNIPE,
       G8G_ONE_BLOW, G8G_RAPID_FLOW, G8G_COUNT };
enum { SP8_MEOWTH_ALOLA = 785, SP8_MEOWTH_GALAR = 1108, SP8_URSHIFU_RAPID = 1152 };   /* (their rows in the pack: data/bridge-tables) */

/* ---- the state ---- */
enum { G8D_TURNS = 3, G8D_RATIO_X100 = 200, G8D_J_PROTECT = 0x2B };
typedef struct {
    gptr out;          /* the Pokemon out (its battle position) */
    gptr pokemon;      /* its own battle copy (the one that goes back to the party), whose most HP is doubled */
    u16 base_max;      /* its most HP before */
    u8 on, turns, gmax, armed, wanted;
    u8 chi;            /* G-Max Chi Strike's critical-hit stages (Showdown's gmaxchistrike layers) */
    u8 trap_turns;     /* G-Max Sandblast's and Centiferno's binding */
    u8 terror;         /* G-Max Terror: can't escape while its user is out */
    gptr terror_by, trap_by;
    u32 guard_turn;    /* the turn its Max Guard stands (g4.total_turns + 1) */
    u16 guard_move;    /* the move it used as that Max Guard (the game keeps it as its last move) */
    u32 guard_last;    /* the turn of its last Max Guard that stood (as guard_turn; kept past the turn's end) */
    f32 k;             /* the look: how many times larger it is drawn as a giant */
    f32 h;             /* its model's own joint height (port_src/xd/megafx.c colo_model_joint_height) */
    u32 grow_t0, shrink_t0;   /* the step (g8_clock) its growth / its shrinking began */
    u8 cut_on, swap_pending;  /* its entrance plays (Sword's growth keys); its Gigantamax model is made as it hides */
    u8 cut_done;              /* its entrance's moments by the clock done: 1 shown, 2 the cry; its return's: 4 shown */
    u8 ret_on, ret_swap;      /* its return plays (Sword's shrinking keys); its own model to be made as it hides */
    u32 ret_t0;               /* the step its return began */
    gptr ret_model;           /* the giant model that shrinks in it */
    u32 cut_t0;               /* the step of the entrance's Sword frame 0 */
    u8 shrinking;
    u8 swapped;        /* its model is its Gigantamax look's (the add-on pack's form G8D_FORM) */
    gptr shrink_model;
    u8 down;           /* its faint (Sword's eg_down_ball) or its switch-out (eg_down_switch): 1 it stands a giant until XD's own
                        * faint / recall starts; 2 plays */
    u8 down_switch;    /* (1: its switch-out's, Sword's eg_down_switch: eg_down_ball's frames from 118 on) */
    u32 down_t0;       /* the step of eg_down_ball's frame 0 */
    gptr down_model;   /* the giant model that falls in it */
} G8DMon;
static struct {
    G8DMon b[SLOTS];
    gptr used[4]; u32 nused;
    u32 turn;          /* the turn whose Dynamaxes have been seen to */
    u8 field[2][4];    /* G-Max Wildfire, Vine Lash, Cannonade, Volcalith's turns on a side */
    u8 steelsurge[2];
} g8;
/* the move being had as a Max Move */
static struct {
    gptr user;
    u16 move, power, name_was_lo, protect_was;
    u32 name_was;
    u8 kind;           /* 1 a Max or G-Max Move, 2 Max Guard */
    u8 type, gmax;     /* (gmax: G-Max index + 1) */
    u8 lent, script_ready, broke, bypass_all, dealt;   /* (dealt: the Max Move's damage was worked out, more than 0) */
    u16 lent_flag_move, lent_flag_was;   /* (a move lent Protect's flag to be stopped by a Max Guard) */
} gd;

static G8DMon* g8d_mon(gptr out)
{
    if (!out) return 0;
    for (int i = 0; i < SLOTS; i++) if (g8.b[i].out == out) return &g8.b[i];
    for (int i = 0; i < SLOTS; i++) if (!g8.b[i].out) { memset(&g8.b[i], 0, sizeof g8.b[i]); g8.b[i].out = out; return &g8.b[i]; }
    return 0;
}
static G8DMon* g8d_active_mon(gptr out)
{
    if (!out) return 0;
    for (int i = 0; i < SLOTS; i++) if (g8.b[i].out == out && g8.b[i].on) return &g8.b[i];
    return 0;
}
static int g8d_active(gptr out) { return g8d_active_mon(out) != 0; }
static gptr g8d_own_copy(gptr out)
{
    extern gptr fightOutPokemon_GetMotoFightPokemonPtr(gptr out);
    extern gptr fightPokemonGetPokemonPtr(gptr fp);
    gptr fp = out ? fightOutPokemon_GetMotoFightPokemonPtr(out) : 0;
    gptr p = fp ? fightPokemonGetPokemonPtr(fp) : 0;
    return p ? p : fightOutPokemonGetPokemonPtr(out);
}
/* a Pokemon's most HP for the fractions Showdown takes of baseMaxhp: its own before Dynamax */
static u32 g8d_base_max_of_copy(gptr pokemon, u32 max)
{
    if (!pokemon) return max;
    for (int i = 0; i < SLOTS; i++) if (g8.b[i].on && g8.b[i].pokemon == pokemon) return g8.b[i].base_max;
    if (!g8d_on()) return max;
    for (int i = 0; i < SLOTS; i++) if (g8.b[i].on && g8.b[i].out && fightOutPokemonGetPokemonPtr(g8.b[i].out) == pokemon) return g8.b[i].base_max;
    return max;
}
static void g8d_battler(gptr out, Battler* b)
{
    b->base_hp = b->max_hp;
    G8DMon* m = g8d_active_mon(out);
    if (!m) return;
    b->base_hp = m->base_max;
    /* (the Choice items neither boost nor lock a Dynamaxed Pokemon: Showdown's choiceband/specs/scarf onModify*,
     * choicelock's onDisableMove) */
    if (b->hold == G4_CHOICE_ATK || b->hold == G4_CHOICE_SPATK || b->hold == G4_CHOICE_SPEED) { b->hold = 0; b->power = 0; }
}
/* the game's own fractions of most HP (fightOutPokemonMaxHpWaruValue, wrapped: tools/link.py): Dynamaxed, of its own
 * most HP before (waru 1, the most HP itself, is left as it is) */
extern u32 __real_fightOutPokemonMaxHpWaruValue(gptr out, u32 waru);
u32 __wrap_fightOutPokemonMaxHpWaruValue(gptr out, u32 waru)
{
    G8DMon* m = (waru & 0xFF) > 1 && g8d_on() ? g8d_active_mon(out) : 0;
    if (!m) return __real_fightOutPokemonMaxHpWaruValue(out, waru);
    u32 v = m->base_max / (waru & 0xFF);
    return v ? v : 1;
}

/* ---- who can ---- */
static int g8d_used(gptr trainer)
{
    for (u32 i = 0; i < g8.nused; i++) if (g8.used[i] == trainer) return 1;
    return 0;
}
static int g8d_side_used(int side)
{
    for (u32 i = 0; i < g8.nused; i++) {
        for (u32 t = 0; t < 2; t++) if (side_ptr(side) && fightSideGetValidFightTrainerPtr(side_ptr(side), t) == g8.used[i]) return 1;
    }
    return 0;
}
static int g8d_species_barred(gptr out)
{
    u32 n = g6m_national(out);
    return n == N8_ZACIAN || n == N8_ZAMAZENTA || n == N8_ETERNATUS;
}
/* a Mega Stone, an orb, Ultranecrozium Z or a Z-Crystal held (the owner's rule: any Mega Stone or orb; Showdown's
 * canDynamax: a Z-Crystal) */
static int g8d_item_barred(gptr out)
{
    u32 a, b; const char* text; gptr zname;
    u32 item = fightOutPokemonGetSoubiItemDataId(out) & 0xFFFF;
    return item && colo_bridge_item_role(item, &a, &b, &text, &zname) != 0;
}
static int g8d_locked(gptr out);
static int g8d_can(gptr out)
{
    if (!g8d_on() || !out || !alive(out) || g8d_active(out)) return 0;
    gptr trainer = g6m_trainer(out);
    if (!trainer || g8d_used(trainer)) return 0;
    if (g8d_species_barred(out) || g8d_item_barred(out)) return 0;
    if (g6m_form(out) || g6m_can(out)) return 0;   /* (Mega Evolved, Primal or Ultra; or it could Mega Evolve: Rayquaza) */
    return !g8d_locked(out);
}
/* the G-Max Move a Pokemon has (its index + 1), 0 none */
static u32 g8d_gmax_of(gptr out)
{
    if (!out) return 0;
    u32 n = g6m_national(out), row = figthOutPokemonGetPokemonDataId(out) & 0xFFFF;
    if (n == 52 && (row == SP8_MEOWTH_ALOLA || row == SP8_MEOWTH_GALAR)) return 0;
    if (n == 892 && row == SP8_URSHIFU_RAPID) return G8G_RAPID_FLOW + 1;
    for (u32 i = 0; i < sizeof g8_gmax / sizeof g8_gmax[0]; i++) if (g8_gmax[i].national == n) return g8_gmax[i].gmax + 1u;
    return 0;
}
static u32 g8d_gmax_type(u32 gmax)
{
    if (gmax == G8G_RAPID_FLOW + 1) return TYPE_WATER;
    for (u32 i = 0; i < sizeof g8_gmax / sizeof g8_gmax[0]; i++) if (g8_gmax[i].gmax + 1u == gmax) return g8_gmax[i].type;
    return 0xFF;
}

/* ---- the giant: the look (the model drawn larger: host/pokemonsize.c's colo_model_size asks colo_dynamax_model_scale;
 * the battle's shots of it sized to it: patches/series-xd/880-xd-dynamax.patch) ----
 * One giant height for every Dynamaxed Pokemon, as Sword draws them (the absolute size is not in Sword's scripts:
 * sequence/SCRIPTS.md; MODELS: every Gigantamax model is tagged one size), in joint height (the model's joints'
 * highest less lowest, idle, as port_src/megafx_core.inc measures a Pokemon): COLO_DYNAMAX_HEIGHT, default below. It
 * grows over G8D_GROW retraces as it Dynamaxes, and shrinks back over G8D_SHRINK as it ends (at once as it leaves). */
/* the look's clock: the steps (1/60 s) the game's particles take (GSparticle's pre-update -> colo_pbrfx_update ->
 * colo_dynamax_update), so that fast-forward plays it faster with the battle, as the battle's scripts */
static volatile u32 g8_clock;
static u32 g8d_now(void) { return g8_clock; }
static f32 g8d_cut_curve(const G8DMon* m, f32 f);
static f32 g8d_ret_curve(const G8DMon* m, f32 f);
static void g8d_cut_clock(void);
static void dxh_update(u32 steps);
void colo_dynamax_update(u32 steps) { g8_clock += steps; g8d_cut_clock(); dxh_update(steps); }
#if COLO_XD
extern f32 colo_model_joint_height(void* model);   /* port_src/xd/megafx.c */
#endif
enum { G8D_GROW = 60, G8D_SHRINK = 45 };
static u8 g8_giants;   /* any giant drawn now (the fast way out for every other model) */
static f32 g8d_target_height(void)
{
    static f32 h = -1.0f;
    if (h < 0.0f) { const char* e = getenv("COLO_DYNAMAX_HEIGHT"); h = e && atof(e) > 1.0 ? (f32)atof(e) : 40.0f; }
    return h;
}
static gptr g8d_model_of(gptr out)
{
#if COLO_XD
    extern gptr fightOutPokemon_GetSequencePtr(gptr out);
    gptr owner = out ? fightOutPokemon_GetSequencePtr(out) : 0;
    return owner && rd32(owner + 8) == 1 ? rd32(owner + 0x94) : 0;   /* (a ModelSequence's model) */
#else
    (void)out; return 0;
#endif
}
static f32 g8d_ease(f32 t) { if (t <= 0.0f) return 0.0f; if (t >= 1.0f) return 1.0f; return t * t * (3.0f - 2.0f * t); }
/* its faint's size (Sword's eg_down_ball poke_scale keys: the giant until 118, 0.95 of it at 142, then 0.37 of the giant
 * at 162 (here: its own size), 0.38 at 168; Sword's 0.36, 197-216, here its own size again, held until 217 when XD's
 * own faint takes it over at that size (Sword's shot cam_04 kept to 215, while the last burst's smoke clears); Sword's
 * collapse to a point, 217-223, is XD's own recall into the ball), Sword frame f */
enum { G8C_DCRY_F = 155, G8C_DCAM_END_F = 215, G8C_DHAND_F = 217, G8C_DSOUND_END = 216 };
enum { G8C_SW_CAM_END_F = 78, G8C_SW_HAND_F = 80, G8C_SW_SOUND_END = 98 };   /* (its switch-out: g8d_down_play) */
static f32 g8d_down_curve(const G8DMon* m, f32 f)
{
    const f32 k = m->k > 1.0f ? m->k : 1.0f;
    typedef struct { f32 at, v; u8 own; } Key;
    static const Key ball[] = {
        { 118, 1.0f, 0 }, { 142, 0.95f, 0 }, { 162, 1.0f, 1 }, { 168, 0.38f / 0.37f, 1 }, { 197, 1.0f, 1 } };
    /* (eg_down_switch: the giant at 0, 0.37 of it (its own size) at 24, 0.38 at 45, 0.36 at 51-79, then the collapse) */
    static const Key sw[] = { { 0, 1.0f, 0 }, { 24, 1.0f, 1 }, { 45, 0.38f / 0.37f, 1 }, { 79, 1.0f, 1 } };
    const Key* key = m->down_switch ? sw : ball;
    const u32 n = m->down_switch ? 4u : 5u;
    if (f <= key[0].at) return k;
    if (f >= key[n - 1].at) return 1.0f;
    for (u32 i = 1; i < n; i++) {
        if (f > key[i].at) continue;
        const f32 a = key[i - 1].own ? key[i - 1].v : key[i - 1].v * k, b = key[i].own ? key[i].v : key[i].v * k;
        return a + (b - a) * (f - key[i - 1].at) / (key[i].at - key[i - 1].at);
    }
    return 1.0f;
}
f32 colo_dynamax_model_scale(gptr model)
{
    if (!g8_giants || !model) return 1.0f;
    int any = 0;
    for (int i = 0; i < SLOTS; i++) {
        G8DMon* m = &g8.b[i];
        if (!m->on && !m->shrinking && !m->ret_on && !m->down) continue;
        any = 1;
        if (m->down) {
            if (m->down_model == model) return g8d_down_curve(m, (m->down == 2 ? (f32)(g8d_now() - m->down_t0) : 0.0f));
            continue;
        }
        if (m->ret_on) { if (m->ret_model == model) return g8d_ret_curve(m, (f32)(g8d_now() - m->ret_t0)); continue; }
        gptr mine = m->on ? g8d_model_of(m->out) : m->shrink_model;
        if (mine != model) continue;
        if (m->on && m->cut_on) return g8d_cut_curve(m, (f32)(g8d_now() - m->cut_t0));
        if (m->on) return 1.0f + (m->k - 1.0f) * g8d_ease((f32)(g8d_now() - m->grow_t0) / G8D_GROW);
        f32 t = (f32)(g8d_now() - m->shrink_t0) / G8D_SHRINK;
        if (t >= 1.0f) { m->shrinking = 0; return 1.0f; }
        return m->k - (m->k - 1.0f) * g8d_ease(t);
    }
    if (!any) g8_giants = 0;
    return 1.0f;
}
/* how far a model is on its way to its giant size, 0 (its own size) to 1 (a full giant): the Pokemon sizes table's
 * factor (host/xd/pokemonscale.c) fades out by it, so a giant's height stays the Dynamax rule's */
f32 colo_dynamax_giant_weight(gptr model)
{
    if (!g8_giants || !model) return 0.0f;
    for (int i = 0; i < SLOTS; i++) {
        G8DMon* m = &g8.b[i];
        if (!m->on && !m->shrinking && !m->ret_on && !m->down) continue;
        gptr mine = m->down ? m->down_model : m->ret_on ? m->ret_model : m->on ? g8d_model_of(m->out) : m->shrink_model;
        if (mine != model || m->k <= 1.001f) continue;
        f32 w = (colo_dynamax_model_scale(model) - 1.0f) / (m->k - 1.0f);
        return w < 0.0f ? 0.0f : w > 1.0f ? 1.0f : w;
    }
    return 0.0f;
}
/* the size the battle's camera frames it at: its size now, but in its entrance from its showing on the size it grows
 * to (Sword's camera stays where the giant will stand, the Pokemon grows into the picture) */
f32 colo_dynamax_camera_scale(gptr model)
{
    if (!g8_giants || !model) return 1.0f;
    for (int i = 0; i < SLOTS; i++) {
        G8DMon* m = &g8.b[i];
        if (m->on && m->cut_on && g8d_model_of(m->out) == model && (s32)(g8d_now() - m->cut_t0) >= 500) return m->k;
    }
    return colo_dynamax_model_scale(model);
}
/* a model freed (GSmodel's release, by way of host/pokemonsize.c): a shrinking one is done */
void colo_dynamax_model_forget(gptr model)
{
    for (int i = 0; i < SLOTS; i++) if (g8.b[i].shrinking && g8.b[i].shrink_model == model) g8.b[i].shrinking = 0;
    for (int i = 0; i < SLOTS; i++) if (g8.b[i].ret_on && g8.b[i].ret_model == model) g8.b[i].ret_model = 0;
    for (int i = 0; i < SLOTS; i++) if (g8.b[i].down && g8.b[i].down_model == model) { g8.b[i].down_model = 0; g8.b[i].down = 0; }
}
/* how many times larger it is drawn as a giant: a Gigantamax look by one factor for all (Sword gives them one size,
 * their designers' relative sizes kept: MODELS' GMAX.json, idle heights 9.6 to 32.3 units, median 22.9); any other
 * model to the same height as that median one (its joints' height: about 0.85 of its whole height) */
enum { G8D_FORM = 112 };
static f32 g8d_giant_k(G8DMon* m)
{
    m->k = 1.0f; m->grow_t0 = g8d_now(); m->shrinking = 0;   /* (measured at its own size) */
    gptr model = g8d_model_of(m->out);
#if COLO_XD
    f32 h = model ? colo_model_joint_height(G(model)) : 0.0f;
#else
    f32 h = 0.0f;
#endif
    m->h = h;
    G8D_LOG("gen8: dynamax: model %08x joint height %.2f\n", model, (double)h);
    if (m->swapped) return g8d_target_height() / 22.9f;
    return h > 0.5f ? g8d_target_height() * 0.85f / h : 3.0f;
}
/* the tallest giant out now, as drawn (its joints' height times its size now), or 0: the battle camera's fixed
 * shots look up to it (patches/series-xd/880-xd-dynamax.patch) */
enum { G8C_RHIDE_F = 105, G8C_RSHOW_F = 141, G8C_REND_F = 181, G8C_RSOUND_END = 279 };   /* (its return's frames: below, G8C_RSTART) */
f32 colo_dynamax_giant_height(void)
{
    f32 best = 0.0f;
    if (!g8_giants) return 0.0f;
    for (int i = 0; i < SLOTS; i++) {
        G8DMon* m = &g8.b[i];
        const int shrinks = m->ret_on && (s32)(g8d_now() - m->ret_t0) < G8C_RHIDE_F;   /* (its return: framed giant) */
        if (m->down && m->down_model) {   /* (its faint: framed as it is drawn) */
            const f32 k = colo_dynamax_model_scale(m->down_model), h = (m->h > 0.5f ? m->h : 10.0f) * k;
            if (k > 1.01f && h > best) best = h;
            continue;
        }
        if (!m->on && !shrinks) continue;
        gptr model = g8d_model_of(m->out);
        f32 k = shrinks ? m->k : model ? colo_dynamax_model_scale(model) : 1.0f, h = (m->h > 0.5f ? m->h : 10.0f) * k;
        if (k > 1.01f && h > best) best = h;
    }
    return best;
}
static void g8d_look_start(G8DMon* m)
{
    f32 k = g8d_giant_k(m);
    if (k < 1.5f) k = 1.5f;
    if (k > 12.0f) k = 12.0f;
    m->k = k; m->grow_t0 = g8d_now(); m->shrinking = 0;
    g8_giants = 1;
    G8D_LOG("gen8: dynamax: drawn %.2f times (%s)\n", (double)k, m->swapped ? "its Gigantamax look" : "its own model");
}
static void g8d_look_end(G8DMon* m, int at_once)
{
    m->shrink_model = g8d_model_of(m->out);
    m->shrinking = !at_once && m->shrink_model;
    m->shrink_t0 = g8d_now();
}

/* ---- the Gigantamax look: the add-on pack's form G8D_FORM of its row (made by host/gen6_abilities.inc's
 * g6_form_model while it is Gigantamaxed), its face on the HUD too (host/gen6_mega.inc g6m_active_form) ---- */
extern u32 colo_pack_form_model(u32 species, u32 form);
static u32 g8d_gmax_model(gptr out)
{
    return out ? colo_pack_form_model(figthOutPokemonGetPokemonDataId(out) & 0xFFFF, G8D_FORM) : 0;
}
static u32 g8d_model(gptr out, u32 species, u32 model)
{
    if (!g8d_on() || !out) return model;
    G8DMon* m = g8d_mon(out);
    if (!m || !m->on || !m->swapped) return model;
    u32 form = colo_pack_form_model(species & 0xFFFF, G8D_FORM);
    return form ? form : model;
}
static u32 g8d_face_form(gptr out)
{
    if (!g8d_on() || !out) return 0;
    G8DMon* m = g8d_mon(out);
    return m && m->on && m->swapped ? G8D_FORM : 0;
}
#if COLO_XD
extern gptr fightOutPokemon_GetSequencePtr(gptr out);
extern gptr fightOutPokemonCreateSequence(gptr out, u32 weather, u32 rare);
extern void fightOutPokemon_SetSequencePtr(gptr out, gptr seq);
extern void Sequence_Free(gptr seq);
extern void Sequence_SetVisibility(gptr seq, u32 visible);
extern void battleGridReplacePokemon(gptr old, gptr made);
extern void battleGridUpdate(void);
#endif
/* its model made again (g6_form_model's now), where the old one stood, shown; 1 if made */
static int g8d_remake(gptr out)
{
#if COLO_XD
    u32 weather = (u32)fightFloorGetNowTenkouDataId(0, 1) & 0xFF;
    gptr old = out ? fightOutPokemon_GetSequencePtr(out) : 0;
    gptr made = old ? fightOutPokemonCreateSequence(out, weather, 0xFFFFFFFFu) : 0;
    if (!made) return 0;
    battleGridReplacePokemon(old, made);
    battleGridUpdate();
    fightOutPokemon_SetSequencePtr(out, made);
    Sequence_Free(old);
    Sequence_SetVisibility(made, 1);
    G8D_LOG("gen8: dynamax: %08x's model made again (%08x for %08x)\n", out, made, old);
    return 1;
#else
    (void)out; return 0;
#endif
}

/* ---- the sounds: Sword's own mixes of each Dynamax script (SEQUENCE's sound/mix, baked by tools/dmfx.py into the
 * file COLO_DYNAMAX_FX: CONTRACT-DYNAMAX.md section 5), played through the game's own mixer as a sound effect
 * (port_src/xd/musyx_dsp.c: colo_dynamax_sound_frame), at the Sound effects volume and fast-forward's pace; a piece
 * of one read from the file as it starts, into the port's own memory (not the game's heap) ---- */
enum { G8S_FRAME = 160, G8S_ENTRY = 48 };
static struct { FILE* f; u32 n; u8* table; int tried; } g8s;
static s16* volatile g8s_pcm;
static volatile u32 g8s_frames, g8s_rate, g8s_ch;
static volatile int g8s_on, g8s_busy, g8s_started;
static double g8s_pos;
static s32 g8s_buf[G8S_FRAME * 2];
static u32 g8s_be32(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static u32 g8s_be16(const u8* p) { return (u32)p[0] << 8 | p[1]; }
static int g8s_open(void)
{
    if (g8s.tried) return g8s.f != 0;
    g8s.tried = 1;
    const char* path = getenv("COLO_DYNAMAX_FX");
    FILE* f = path && *path ? fopen(path, "rb") : NULL;
    u8 head[0x20];
    if (!f) return 0;
    if (fread(head, 1, sizeof head, f) != sizeof head || memcmp(head, "DMFX", 4) || g8s_be32(head + 4) != 1 ||
        g8s_be32(head + 8) == 0 || g8s_be32(head + 8) > 4096) { fclose(f); colo_log("gen8: dynamax: %s is no Dynamax sound file\n", path); return 0; }
    u32 n = g8s_be32(head + 8), at = g8s_be32(head + 12);
    u8* table = malloc((size_t)n * G8S_ENTRY);
    fseek(f, (long)at, SEEK_SET);
    if (!table || fread(table, G8S_ENTRY, n, f) != n) { free(table); fclose(f); return 0; }
    g8s.f = f; g8s.n = n; g8s.table = table;
    colo_log("gen8: dynamax: %u sounds in %s\n", n, path);
    return 1;
}
static const u8* g8s_entry(const char* key, int side)
{
    if (!g8s_open()) return 0;
    for (u32 i = 0; i < g8s.n; i++) {
        const u8* e = g8s.table + (size_t)i * G8S_ENTRY;
        if (e[24] == (u8)side && !strncmp((const char*)e, key, 24)) return e;
    }
    return 0;
}
static void g8s_stop(void)
{
    g8s_on = 0;
    for (int spin = 0; __atomic_load_n(&g8s_busy, __ATOMIC_ACQUIRE) && spin < 1000000; spin++) { }
    s16* old = g8s_pcm;
    g8s_pcm = 0;
    free(old);
}
/* the mix `key` of that side (0 the player's, 1 the foe's), Sword frames from..to (60 a second), faded out over its
 * last `fade` frames */
static f32 g8s_next_gain = 1.0f;   /* (the next sound's own gain) */
static volatile int g8s_move;     /* the sound playing is a Max Move's: XD's own sound effects go down under it */
/* port_src/xd/musyx_dsp.c: XD's sound effects' volume (not music, not cries) over 256: while a Max Move's mix plays,
 * COLO_DYNAMAX_XD_SFX (default 0: muted; Sword's mix has the move's whole sound) */
int colo_dynamax_sfx_scale(void)
{
    static int scale = -1;
    if (scale < 0) { const char* e = getenv("COLO_DYNAMAX_XD_SFX"); scale = e && *e ? atoi(e) : 0; if (scale > 256) scale = 256; if (scale < 0) scale = 0; }
    return g8s_move && g8s_on ? scale : 256;
}
static void g8s_play(const char* key, int side, u32 from, u32 to, u32 fade)
{
    const f32 own = g8s_next_gain;
    g8s_next_gain = 1.0f;
    g8s_stop();
    g8s_move = !strncmp(key, "max-", 4) || !strncmp(key, "gmax-", 5);
    const u8* e = g8s_entry(key, side);
    if (!e) { if (g8s.f) colo_log("gen8: dynamax: no sound %s/%d\n", key, side); return; }
    const u32 ch = e[25], rate = g8s_be32(e + 28), off = g8s_be32(e + 32), total = g8s_be32(e + 36);
    u32 s0 = (u32)((u64)from * rate / 60), s1 = (u32)((u64)to * rate / 60);
    if (s1 > total) s1 = total;
    if (ch < 1 || ch > 2 || !rate || s0 >= s1) return;
    const u32 n = s1 - s0, bytes = n * ch * 2;
    s16* pcm = malloc(bytes);
    if (!pcm) return;
    fseek(g8s.f, (long)(off + (u64)s0 * ch * 2), SEEK_SET);
    if (fread(pcm, 1, bytes, g8s.f) != bytes) { free(pcm); return; }
    const u32 in = rate / 100, out = fade * rate / 60;   /* (10 ms in, as it may start inside a sound) */
    /* Z releases this bus when the scene clock finishes. Tick 1 can share
     * the opening retrace and the clock can advance twice. Finish the same
     * ramp two ticks plus one mixer block early, keeping the sample count
     * and immediate stop/free path intact. Other cues can play past a cut. */
    const u32 pad = !from && rate == 32000 && fade == 2 && !strncmp(key, "z-", 2)
                  ? (rate + 29) / 30 + G8S_FRAME : 0;
    const u32 fade_end = n > out + pad ? n - pad : n;
    for (u32 k = 0; k < n; k++) {
        f32 g = own;
        if (from && k < in) g *= (f32)k / in;
        if (out && k + out > fade_end) g *= k < fade_end ? (f32)(fade_end - k) / out : 0.0f;
        for (u32 c = 0; c < ch; c++) { const u8* b = (const u8*)&pcm[k * ch + c]; pcm[k * ch + c] = (s16)((s16)(b[0] | b[1] << 8) * g); }
    }
    g8s_frames = n; g8s_rate = rate; g8s_ch = ch; g8s_pcm = pcm;
    g8s_started = 1;
    __atomic_store_n(&g8s_on, 1, __ATOMIC_RELEASE);
    G8D_LOG("gen8: dynamax: sound %s/%d frames %u-%u (%u samples) at step %u\n", key, side, from, to, n, g8d_now());
}
/* each 5 ms, before the mix (the audio thread): the next 160 samples of the sound playing (0: none plays) */
int colo_dynamax_sound_frame(void)
{
    extern int colo_volume_group(int music);
    extern int colo_effects_tenths(void);
    if (!__atomic_load_n(&g8s_on, __ATOMIC_ACQUIRE)) return 0;
    __atomic_store_n(&g8s_busy, 1, __ATOMIC_RELEASE);
    const s16* pcm = g8s_pcm;
    if (!g8s_on || !pcm) { __atomic_store_n(&g8s_busy, 0, __ATOMIC_RELEASE); return 0; }
    if (g8s_started) { g8s_started = 0; g8s_pos = 0.0; }
    const double step = (double)g8s_rate / 32000.0 * colo_effects_tenths() / 10.0;
    const float gain = (float)colo_volume_group(0) / 256.f;
    const u32 n = g8s_frames, ch = g8s_ch;
    for (int i = 0; i < G8S_FRAME; i++) {
        const u32 k = (u32)g8s_pos;
        const float t = (float)(g8s_pos - k);
        for (u32 c = 0; c < 2; c++) {
            const u32 cc = ch == 2 ? c : 0;
            const float a = k < n ? pcm[k * ch + cc] : 0.0f, b = k + 1 < n ? pcm[(k + 1) * ch + cc] : 0.0f;
            g8s_buf[i * 2 + c] = (s32)((a + (b - a) * t) * gain);
        }
        g8s_pos += step;
    }
    if (g8s_pos >= n) g8s_on = 0;
    __atomic_store_n(&g8s_busy, 0, __ATOMIC_RELEASE);
    return 1;
}
s32 colo_dynamax_sound_bus(int i, int ch) { return i >= 0 && i < G8S_FRAME ? g8s_buf[i * 2 + (ch & 1)] : 0; }
/* the cry under these sounds: louder, as the owner wants it (SEQUENCE's suggestion 1600/1000, COLO_DYNAMAX_CRY_GAIN) */
static volatile u32 g8s_cry_gain;
u32 colo_dynamax_cry_gain(void) { return g8s_cry_gain; }

/* ---- the entrance: Sword's eg_ball01 from frame 400 (the trainer's throw before it is not in this game): the
 * Pokemon goes small and out of sight (440), shows at a hundredth of its giant size (502) and grows on Sword's own
 * keys to its giant size (522-680, scripts/eg_ball01.txt poke_scale, land 123), roars (the cry at 736: SEQUENCE's
 * GUESS, the script has no cry command) and the battle goes on at 880. The camera on it (the Mega Evolution's shot,
 * sized to the giant it grows into: colo_dynamax_camera_scale, patch 880) at 510 and again at 680. Sword frames are
 * 1/60 s, the steps of g8_clock. ---- */
enum { G8C_START, G8C_HIDE, G8C_CAM, G8C_END, G8C_RSTART, G8C_RHIDE, G8C_REND, G8C_MAXSOUND, G8C_MAXWAIT, G8C_GUARD };
/* the return after its three turns: Sword's eg_down_timeout (279 frames): it shrinks on Sword's keys to a hundredth
 * (0-105), is out of sight (its own model made again then), shows at its own size at 141; the battle goes on at 181,
 * the sound (the return mix) plays on to 279 */
enum { G8C_F0 = 0, G8C_FSHRINK = 60, G8C_FHIDE = 96, G8C_FSHOW = 502, G8C_FCAM1 = 510, G8C_FCAM2 = 680, G8C_FCRY = 736,
       G8C_FEND = 1036, G8C_FSOUND_END = 1248 };
static f32 g8d_cut_curve(const G8DMon* m, f32 f)
{
    /* Sword's keys, as fractions of the giant size (its own size is 1/k), with their easing (9, 8: eased; 0: straight) */
    static const struct { f32 at, v; u8 eased; } key[] = {
        { 0, -1.0f, 0 }, { G8C_FSHRINK, -1.0f, 0 }, { G8C_FHIDE, 0.01f, 1 }, { 522, 0.01f, 0 }, { 534, 0.085f, 1 }, { 584, 0.13f, 0 },
        { 599, 0.3f, 1 }, { 649, 0.46f, 0 }, { 660, 0.8f, 1 }, { 680, 1.0f, 1 } };
    const f32 k = m->k > 1.0f ? m->k : 1.0f;
    if (f <= key[0].at) return 1.0f;
    for (u32 i = 1; i < sizeof key / sizeof key[0]; i++) {
        if (f > key[i].at) continue;
        const f32 a = key[i - 1].v < 0.0f ? 1.0f / k : key[i - 1].v, b = key[i].v < 0.0f ? 1.0f / k : key[i].v;
        f32 t = (f - key[i - 1].at) / (key[i].at - key[i - 1].at);
        if (key[i].eased) t = g8d_ease(t);
        return (a + (b - a) * t) * k;
    }
    return k;
}
static f32 g8d_ret_curve(const G8DMon* m, f32 f)
{
    static const struct { f32 at, v; } key[] = {   /* (Sword's, as fractions of the giant size; "33s?" = 0.95) */
        { 0, 1.0f }, { 24, 0.95f }, { 44, 0.37f }, { 50, 0.38f }, { 79, 0.36f }, { 99, 0.03f }, { 105, 0.01f } };
    const f32 k = m->k > 1.0f ? m->k : 1.0f;
    if (f <= 0.0f) return k;
    if (f >= 139.0f) return 1.0f;   /* (Sword's key at 139: its own size, shown at 141) */
    for (u32 i = 1; i < sizeof key / sizeof key[0]; i++) {
        if (f > key[i].at) continue;
        const f32 t = (f - key[i - 1].at) / (key[i].at - key[i - 1].at);
        return (key[i - 1].v + (key[i].v - key[i - 1].v) * t) * k;
    }
    return 0.01f * k;
}
/* the cut-scene's close shot (the Mega's), unless another giant is out: that one would stand between the camera and
 * it, so the far giant shot stays (a GUESS: Sword's eg_ball01 cameras are not played) */
static int dxh_playing_entrance(G8DMon* m);
static f32 dxh_env(const char* name, f32 def);
static int dxh_start(G8DMon* m, const char* key, int mode, gptr tgt);
static void dxh_stop(G8DMon* m, int mode);
static int dxh_slot(G8DMon* m);
static void dxh_trainer_back(int slot);
static int dxh_have_keys(void);
#if COLO_XD
static void xdmax_release(void);
static void dxh_hud(int show);
#endif
static void g8d_cut_camera(const G8DMon* m, gptr seq)
{
    if (dxh_playing_entrance((G8DMon*)m)) return;   /* (Sword's own shots: host/gen8_dmxfx.inc) */
    int other = 0;
    for (int i = 0; i < SLOTS; i++) if (&g8.b[i] != m && g8.b[i].on && g8.b[i].out && g8d_model_of(g8.b[i].out)) other = 1;
    colo_xd_mega_camera(seq && !other ? seq : 0);
}
static int g8_cut_wanted = -1;
static int g8d_cut_enabled(void)
{
    if (g8_cut_wanted < 0) { const char* e = getenv("COLO_DYNAMAX_CUTSCENE"); g8_cut_wanted = !(e && *e == '0'); }
#if COLO_XD
    return g8_cut_wanted;
#else
    return 0;
#endif
}
extern void colo_xd_mega_camera(gptr seq);
extern void pokemonPlayVoice(gptr pokemon);
static int dxh_playing_move(G8DMon* m);
static gptr g8d_maxwait_pc;
static struct { gptr xd, script, wait; } g8d_guard_fx;
static void g8d_cut_command(u32 pc)
{
    const u32 op = rd8(pc + 3);
    if (op == G8C_MAXSOUND) {   /* (the Max Move's sound, Sword's, as its animation starts: its user's side's mix) */
        pc_set(pc + 4);
        static const char* const type_key[19] = { "normal", "fighting", "flying", "poison", "ground", "rock", "bug", "ghost",
            "steel", 0, "fire", "water", "grass", "electric", "psychic", "ice", "dragon", "dark", "fairy" };
        static const char* const gmax_key[G8G_COUNT] = { "wildfire", "befuddle", "voltcrash", "goldrush", "chistrike",
            "terror", "resonance", "cuddle", "replenish", "malodor", "stonesurge", "windrage", "stunshock", "finale",
            "depletion", "gravitas", "volcalith", "sandblast", "snooze", "tartness", "sweetness", "smite", "steelsurge",
            "meltdown", "foamburst", "centiferno", "vinelash", "cannonade", "drumsolo", "fireball", "hydrosnipe", "oneblow",
            "rapidflow" };
        char key[24];
        if (!gd.user || gd.kind != 1) return;
        if (gd.gmax && gd.gmax - 1u < G8G_COUNT) snprintf(key, sizeof key, "gmax-%s", gmax_key[gd.gmax - 1u]);
        else if (gd.type < 19 && type_key[gd.type]) snprintf(key, sizeof key, "max-%s", type_key[gd.type]);
        else return;
        {   /* its particles, from the user to its target */
            extern gptr fightTargetGetPtrAsNowFightType(u32 kind, u32 i);
            G8DMon* um = g8d_active_mon(gd.user);
            if (um) dxh_start(um, key, 3, fightTargetGetPtrAsNowFightType(0x12, 0));
        }
        g8s_next_gain = dxh_env("COLO_DYNAMAX_MOVE_GAIN", 1000.0f) / 1000.0f;   /* (Sword's mix whole; XD's own sound under it muted) */
        g8s_play(key, side_of_out(gd.user) == 0 ? 0 : 1, 0, 100000, 20);
        return;
    }
    if (op == G8C_GUARD) {
        /* This command follows XD's WS_GUARD_SUCCESS_CHECK. A failed guard,
         * and a missing effect, take XD's normal failure or animation path. */
        G8DMon* um = gd.user && gd.kind == 2 ? g8d_active_mon(gd.user) : NULL;
        if (!um || !has_joutai(gd.user, G8D_J_PROTECT) || dxh_start(um, "max-guard", 3, gd.user) < 0) {
            pc_set(g8d_guard_fx.xd + 4);
            return;
        }
        g8s_next_gain = dxh_env("COLO_DYNAMAX_MOVE_GAIN", 1000.0f) / 1000.0f;
        g8s_play("max-guard", side_of_out(gd.user) == 0 ? 0 : 1, 0, 100000, 20);
        G8D_LOG("gen8: dynamax: Max Guard shield replaces status animation %u\n", gd.move);
        pc_set(pc + 4);
        return;
    }
    if (op == G8C_MAXWAIT) {   /* (Sword's shots and particles in place of XD's animation: on while they play) */
        static u32 waited;
        G8DMon* um = gd.user ? g8d_active_mon(gd.user) : 0;
        const gptr wait = gd.kind == 2 ? g8d_guard_fx.wait : g8d_maxwait_pc;
        if (um && dxh_playing_move(um) && waited < 1200u && wait) { waited++; pc_set(wait); return; }
        G8D_LOG("gen8: dynamax: the Max Move's own shots over after %u frames\n", waited);
        waited = 0;
        pc_set(pc + 4);
        return;
    }
    gptr out = fightFloorGetStatus(0, 0, 0x4B, 0);
    G8DMon* m = out ? g8d_mon(out) : 0;
    pc_set(pc + 4);
    if (!m || (!m->on && !m->ret_on)) return;
#if COLO_XD
    gptr seq = fightOutPokemon_GetSequencePtr(out);
    extern u32 colo_retrace_count(void);
    G8D_LOG("gen8: dynamax: entrance step %u at step %u, retrace %u (Sword frame %d)\n", op, g8d_now(), colo_retrace_count(), (int)(g8d_now() - m->cut_t0));
    switch (op) {
    case G8C_START:
        m->cut_on = 1; m->cut_t0 = g8d_now() - G8C_F0; m->cut_done = 0;
        g8s_play(m->gmax ? "entrance-gmax" : "entrance", side_of_out(out) == 0 ? 0 : 1, G8C_F0, G8C_FSOUND_END, 60);
        if (dxh_start(m, m->gmax ? "entrance-gmax" : "entrance", 1, 0) < 0) dxh_hud(1);
        g8d_cut_camera(m, seq);
        break;
    case G8C_HIDE:
        if (m->swap_pending) {   /* (its Gigantamax model made while out of sight; its size for it) */
            m->swap_pending = 0;
            m->swapped = 1; m->swapped = (u8)g8d_remake(out);
            const u32 t0 = m->cut_t0;
            g8d_look_start(m);
            m->cut_on = 1; m->cut_t0 = t0;
            g6m_refresh_hud(out);
            seq = fightOutPokemon_GetSequencePtr(out);
        }
        if (seq) Sequence_SetVisibility(seq, 0);
        break;
    case G8C_CAM:
        g8d_cut_camera(m, seq);
        break;
    case G8C_RSTART:
        m->ret_t0 = g8d_now(); m->cut_done &= ~4u;
        g8s_play("return", side_of_out(out) == 0 ? 0 : 1, 0, G8C_RSOUND_END, 30);
        dxh_trainer_back(dxh_slot(m));
        colo_xd_mega_camera(0);   /* release XD's previous camera for the return */
        dxh_start(m, "return", 2, 0);
        break;
    case G8C_RHIDE:
        if (seq) Sequence_SetVisibility(seq, 0);
        if (m->ret_swap) {   /* (its own model, made while out of sight) */
            m->ret_swap = 0;
            g8d_remake(out);
            seq = fightOutPokemon_GetSequencePtr(out);
            if (seq) Sequence_SetVisibility(seq, 0);
            g6m_refresh_hud(out);
        }
        break;
    case G8C_REND:
        m->ret_on = 0;
        if (seq) Sequence_SetVisibility(seq, 1);
        colo_xd_mega_camera(0);
        break;
    case G8C_END:
        m->cut_on = 0; m->grow_t0 = g8d_now() - G8D_GROW;   /* (its giant size from now) */
        if (seq) Sequence_SetVisibility(seq, 1);
        colo_xd_mega_camera(0);
        xdmax_release();
        g8s_cry_gain = 0;
        break;
    }
#endif
}
/* its showing (502) and its cry (736) by the clock, not by the script: a Gigantamax model made in the entrance holds
 * the script some frames (11 for Charizard), and the picture and the sound keep Sword's time */
static u32 g8d_cry_gain_wanted(void)
{
    static u32 gain = 0;
    if (!gain) { const char* e = getenv("COLO_DYNAMAX_CRY_GAIN"); gain = e && atoi(e) > 0 ? (u32)atoi(e) : 1320; }   /* (1320: the native entrance's, headroom in the battle mix) */
    return gain;
}
static void g8d_cut_clock(void)
{
#if COLO_XD
    if (!g8_giants) return;
    for (int i = 0; i < SLOTS; i++) {   /* (a faint or switch-out whose XD effect never came: its own size, after 10 s) */
        G8DMon* m = &g8.b[i];
        if (m->down == 1 && g8d_now() - m->down_t0 > 600u) {
            G8D_LOG("gen8: dynamax: %08x: no XD %s came: its own size\n", m->out, m->down_switch ? "recall" : "faint");
            m->down = 0; m->down_model = 0;
        }
    }
    for (int i = 0; i < SLOTS; i++) {
        G8DMon* m = &g8.b[i];
        if (m->ret_on && !(m->cut_done & 4) && !m->ret_swap && (s32)(g8d_now() - m->ret_t0) >= G8C_RSHOW_F) {
            m->cut_done |= 4;
            gptr seq = fightOutPokemon_GetSequencePtr(m->out);
            if (seq) Sequence_SetVisibility(seq, 1);
            G8D_LOG("gen8: dynamax: back to its own size at return frame %d\n", (int)(g8d_now() - m->ret_t0));
        }
        if (!m->on || !m->cut_on || m->swap_pending) continue;
        const s32 f = (s32)(g8d_now() - m->cut_t0);
        if (!(m->cut_done & 1) && f >= G8C_FSHOW) {
            m->cut_done |= 1;
            gptr seq = fightOutPokemon_GetSequencePtr(m->out);
            if (seq) Sequence_SetVisibility(seq, 1);
            G8D_LOG("gen8: dynamax: shown at Sword frame %d\n", f);
        }
        if (!(m->cut_done & 2) && f >= G8C_FCRY) {
            m->cut_done |= 2;
            gptr p = fightOutPokemonGetPokemonPtr(m->out);
            g8s_cry_gain = g8d_cry_gain_wanted();
            if (p) pokemonPlayVoice(p);
            G8D_LOG("gen8: dynamax: cry at Sword frame %d, gain %u/1000\n", f, g8s_cry_gain);
        }
    }
#endif
}
#include "gen8_dmxfx.inc"
#include "moves_fx.inc"   /* (MOVES: ordinary moves' Sword animations, mode 4) */
static gptr s8d_entrance, s8d_return;
static void g8d_max_sound_op(void) { ws_x7(S7_DYNAMAX); ws_b(G8C_MAXSOUND); }
static void g8d_build_cut_scripts(void)
{
    static const struct { u32 at, op; } steps[] = {
        { G8C_F0, G8C_START }, { G8C_FHIDE, G8C_HIDE }, { G8C_FCAM1, G8C_CAM }, { G8C_FCAM2, G8C_CAM }, { G8C_FEND, G8C_END } };
    gptr start = ws_begin();
    for (u32 i = 0; i < sizeof steps / sizeof steps[0]; i++) {
        if (i) ws_wait_frames(steps[i].at - steps[i - 1].at);
        ws_x7(S7_DYNAMAX); ws_b(steps[i].op);
    }
    ws_end_sequence();
    s8d_entrance = ws_end(start);
    start = ws_begin();
    ws_x7(S7_DYNAMAX); ws_b(G8C_RSTART);
    ws_wait_frames(G8C_RHIDE_F);
    ws_x7(S7_DYNAMAX); ws_b(G8C_RHIDE);
    ws_wait_frames(G8C_REND_F - G8C_RHIDE_F);
    ws_x7(S7_DYNAMAX); ws_b(G8C_REND);
    ws_end_sequence();
    s8d_return = ws_end(start);
}

/* ---- the HP ---- */
static void g8d_set_hp(gptr out, gptr pokemon, u32 max, u32 hp)
{
    pokemonSetStatus(pokemon, 0, 0x87, 0, max);
    pokemonSetStatus(pokemon, 0, 0x83, 0, hp);
    if (out && fightOutPokemonIsUseHensinBuff(out) == 1) {   /* (transformed: its copy out too) */
        gptr now = fightOutPokemonGetPokemonPtr(out);
        if (now && now != pokemon) { pokemonSetStatus(now, 0, 0x87, 0, max); pokemonSetStatus(now, 0, 0x83, 0, hp); }
    }
}
#if COLO_XD
extern void colo_harness_dynamax(gptr out, int start, const char* reason, u32 turns_left, int gmax);
#else
static void colo_harness_dynamax(gptr out, int start, const char* reason, u32 turns_left, int gmax) { (void)out; (void)start; (void)reason; (void)turns_left; (void)gmax; }
#endif
/* the look (host/xd/dynamaxfx.c, when built; until then none) */
__attribute__((weak)) void colo_dynamax_fx_start(gptr out, int gmax) { (void)out; (void)gmax; }
__attribute__((weak)) void colo_dynamax_fx_end(gptr out, int reason) { (void)out; (void)reason; }
static void g8d_end(G8DMon* m, const char* reason)
{
    if (!m || !m->on) return;
    gptr p = m->pokemon, out = m->out;
#if COLO_XD
    /* Let the preceding move's target HP leave before taking the
       giant's last joint measurements. Keep m->on set while waiting,
       or an intervening draw will reset the body to its normal size. */
    if (!strcmp(reason, "turns") && xdmax_polish() && g8d_cut_enabled() && g8d_model_of(out)
            && dxh_have_keys() && dxh_env("COLO_DYNAMAX_FX_HUD", 1.f) >= .5f)
        fightMenuAllFightOutPokemonCloseStatusMenu(1);
#endif
    m->on = 0; m->cut_on = 0; m->swap_pending = 0;
    if (p && g6m_national(out) != N8_SHEDINJA) {
        u32 hp = pokemonGetStatus(p, 0, 0x83, 0) & 0xFFFF, max = pokemonGetStatus(p, 0, 0x87, 0) & 0xFFFF;
        u32 to = max ? (hp * m->base_max + max - 1) / max : hp;   /* (Showdown's getUndynamaxedHP: rounded up) */
        if (to > m->base_max) to = m->base_max;
        if (!strcmp(reason, "faint")) to = 0;   /* (it faints as its HP is set to 0: g8d_hp_set comes just before) */
        g8d_set_hp(fightOutPokemonGetPokemonPtr(out) == p || fightOutPokemonIsUseHensinBuff(out) == 1 ? out : 0, p, m->base_max, to);
        G8D_LOG("gen8: dynamax: %08x ends (%s): HP %u/%u -> %u/%u\n", out, reason, hp, max, to, m->base_max);
    }
    m->turns = 0;
    if (strcmp(reason, "turns")) dxh_trainer_back(dxh_slot(m));
    /* its faint: it stands a giant until XD's own faint starts (__wrap_fightOutPokemonKizetuEffect), which Sword's
     * eg_down_ball then comes before (g8d_down_play) */
    const int down = (!strcmp(reason, "faint") || !strcmp(reason, "switch")) && g8d_cut_enabled() && g8d_model_of(out) && dxh_have_keys();
    if (down) { m->down = 1; m->down_switch = !strcmp(reason, "switch"); m->down_model = g8d_model_of(out); m->down_t0 = g8d_now(); }
    if (!strcmp(reason, "switch") || !strcmp(reason, "faint")) {   /* (Sword's eg_down_switch / eg_down_ball: their particles and sound) */
        const int side = side_of_out(out) == 0 ? 0 : 1;
        dxh_stop(m, -1);
        if (g8d_cut_enabled() && !down) {
            g8s_play(!strcmp(reason, "switch") ? "return-switch" : "return-faint", side, 0, !strcmp(reason, "switch") ? 350 : 375, 30);
            dxh_start(m, !strcmp(reason, "switch") ? "return-switch" : "return-faint", 2, 0);
        }
    }
    if (!strcmp(reason, "turns") && g8d_cut_enabled() && g8d_model_of(out)) {   /* (its return cut-scene) */
        m->ret_on = 1; m->ret_t0 = g8d_now(); m->ret_model = g8d_model_of(out); m->ret_swap = m->swapped;
        m->swapped = 0; m->shrinking = 0;
        g6m_refresh_hud(out); colo_dynamax_fx_end(out, 0);
        colo_harness_dynamax(out, 0, reason, 0, m->gmax);
        gptr was = fightFloorGetStatus(0, 0, 0x4B, 0);
        fightFloorSetStatus(0, 0, 0x4B, 0, out);
        build_scripts(); run(s8d_return);
        fightFloorSetStatus(0, 0, 0x4B, 0, was);
        return;
    }
    if (m->swapped && !strcmp(reason, "turns")) {   /* (its own model again, giant, then it shrinks) */
        m->swapped = 0;
        g8d_remake(out);
        f32 k = g8d_giant_k(m);
        m->k = k < 1.5f ? 1.5f : k > 12.0f ? 12.0f : k;
    }
    m->swapped = 0;
    g8d_look_end(m, !strcmp(reason, "switch") || !strcmp(reason, "battle_end"));
    if (down) m->shrinking = 0;   /* (its size is its faint's / switch-out's: g8d_down_curve) */
    if (strcmp(reason, "battle_end")) { g6m_refresh_hud(out); colo_dynamax_fx_end(out, !strcmp(reason, "turns") ? 0 : 1); }
    colo_harness_dynamax(out, 0, reason, 0, m->gmax);
}

/* ---- its faint: Sword's eg_down_ball (sequence/scripts/eg_down_ball.txt) up to its frame 216, then XD's own faint
 * at its own size (its recall into the ball, the trainer's recall motion, the HP window, the message): the bursts,
 * Sword's four shots (eg_down_cam_01-04), the giant shrinking to its own size, the cry at 155, the sound from 0
 * (faded out before Sword's 220 sound), the sparkles started before 217 go on round it ---- */
/* its switch-out the same: Sword's eg_down_switch (eg_down_cam_04 from 0, its own size keys) up to its frame 79, then
 * XD's own recall at its own size; no cry; its sound (Sword's 01 at 25) faded out by 98, before Sword's 02 at 179 */
static int g8d_down_cried;   /* (its faint's cry is louder, as the entrance's; back to 1 when XD's own faint is over) */
static void g8d_down_play(G8DMon* m)
{
    const gptr out = m->out;
    const int sw = m->down_switch;
    m->down = 2; m->down_t0 = g8d_now();
    g8s_play(sw ? "return-switch" : "return-faint", side_of_out(out) == 0 ? 0 : 1, 0, sw ? G8C_SW_SOUND_END : G8C_DSOUND_END, 20);
    dxh_start(m, sw ? "return-switch" : "return-faint", 2, 0);
    G8D_LOG("gen8: dynamax: %08x %s: Sword's %s from step %u\n", out, sw ? "goes back" : "faints", sw ? "eg_down_switch" : "eg_down_ball", m->down_t0);
    int cried = sw, spins = 0;
    for (; spins < 4000; spins++) {
        const s32 f = (s32)(g8d_now() - m->down_t0);
        if (!cried && f >= G8C_DCRY_F) {
            cried = 1;
            const gptr p = fightOutPokemonGetPokemonPtr(out);
            g8s_cry_gain = g8d_cry_gain_wanted(); g8d_down_cried = 1;
            if (p) pokemonPlayVoice(p);
            G8D_LOG("gen8: dynamax: its faint's cry at Sword frame %d\n", f);
        }
        if (f >= (sw ? G8C_SW_HAND_F : G8C_DHAND_F) || !m->down_model) break;
        GSthreadSwitch();
    }
    m->down = 0; m->down_model = 0;
    G8D_LOG("gen8: dynamax: XD's own %s from Sword frame %d (%d waits)\n", sw ? "recall" : "faint", (int)(g8d_now() - m->down_t0), spins);
}
extern void __real_fightOutPokemonKizetuEffect(gptr out, u8 mode);
void __wrap_fightOutPokemonKizetuEffect(gptr out, u8 mode)
{
    if (mode == 1)
        for (int i = 0; i < SLOTS; i++) if (g8.b[i].down == 1 && !g8.b[i].down_switch && g8.b[i].out == out) { g8d_down_play(&g8.b[i]); break; }
    __real_fightOutPokemonKizetuEffect(out, mode);
    if (mode == 3 && g8d_down_cried) { g8d_down_cried = 0; g8s_cry_gain = 0; }
}
extern void __real_fightOutPokemonModosuEffect(gptr out, u8 mode);
void __wrap_fightOutPokemonModosuEffect(gptr out, u8 mode)
{
    if (mode == 1)
        for (int i = 0; i < SLOTS; i++) if (g8.b[i].down == 1 && g8.b[i].down_switch && g8.b[i].out == out) { g8d_down_play(&g8.b[i]); break; }
    __real_fightOutPokemonModosuEffect(out, mode);
}

/* ---- the Dynamax ---- */
static void g8d_dynamax(gptr out)
{
    G8DMon* m = g8d_mon(out);
    if (!m || !g8d_can(out)) return;
#if COLO_XD
    /* Let XD slide out the original HP windows while still in its battle
       view. Waiting inside an active camera shot would skip its first keys. */
    if (xdmax_polish() && !dxh_hud_closed && g8d_cut_enabled() && g8d_model_of(out) && dxh_cam_end() > 0
            && dxh_env("COLO_DYNAMAX_FX_HUD", 1.0f) >= 0.5f && dxh_open()) {
        fightMenuAllFightOutPokemonCloseStatusMenu(1);
        /* A partner's weather message can still be closing. XD drops
           _winMsgType before retiring menu 0x53. Wait only for that
           panel, before changing HP or starting either camera clock. */
        extern gptr windowSearchID(s32 id);
        extern void winMsgCloseFight(s32 wait);
        if (windowSearchID(0x53)) {
            winMsgCloseFight(1);
            for (int t = 0; t < 12 && windowSearchID(0x53); ++t) GSthreadSwitch();
        }
        dxh_hud_closed = 1;
        G8D_LOG("gen8: dynamax fx: HP windows closed before the entrance at step %u\n", g8d_now());
    }
#endif
    gptr trainer = g6m_trainer(out);
    if (g8.nused < 4) g8.used[g8.nused++] = trainer;
    m->on = 1; m->turns = 0; m->wanted = m->armed = 0;
    m->gmax = g8d_gmax_of(out) != 0;
    m->pokemon = g8d_own_copy(out);
    /* (Showdown's dynamax onStart: Minimize's mark, a substitute and Torment go) */
    end_joutai(out, 0x23);
    if (fightOutPokemonGetJoutaiMigawariHp(out)) end_joutai(out, 0x14);
    end_joutai(out, 0x1B);
    gptr p = m->pokemon;
    u32 max = pokemonGetStatus(p, 0, 0x87, 0) & 0xFFFF, hp = pokemonGetStatus(p, 0, 0x83, 0) & 0xFFFF;
    m->base_max = (u16)max;
    if (g6m_national(out) != N8_SHEDINJA)
        g8d_set_hp(out, p, max * G8D_RATIO_X100 / 100, hp * G8D_RATIO_X100 / 100);
    G8D_LOG("gen8: dynamax: %08x (species %u) %s: HP %u/%u -> %u/%u\n", out, figthOutPokemonGetPokemonDataId(out) & 0xFFFF,
            m->gmax ? "Gigantamaxes" : "Dynamaxes", hp, max, pokemonGetStatus(p, 0, 0x83, 0) & 0xFFFF, pokemonGetStatus(p, 0, 0x87, 0) & 0xFFFF);
    m->swapped = 0; m->swap_pending = 0; m->cut_on = 0;
    const int cut = g8d_cut_enabled() && g8d_model_of(out);
    if (m->gmax && g8d_gmax_model(out)) {
        if (cut) m->swap_pending = 1;   /* (made as it goes out of sight in its entrance) */
        else { m->swapped = 1; m->swapped = (u8)g8d_remake(out); }
    }
    g8d_look_start(m);
    if (cut) { m->cut_on = 1; m->cut_t0 = g8d_now() - G8C_F0; }   /* (its own size until the entrance's first step) */
    colo_dynamax_fx_start(out, m->gmax);
    g6m_refresh_hud(out);
    colo_harness_dynamax(out, 1, "", G8D_TURNS, m->gmax);
    if (cut) { build_scripts(); run(s8d_entrance); }   /* (the Pokemon is the script's battler, 0x4B) */
}
/* a turn's Dynamaxes, as its first move starts (colo_gen4_move_starts, after the Mega Evolutions), fastest first */
static void g8d_move_starts_turn(void)
{
    if (!g8d_on() || g8.turn == g4.total_turns + 1) return;
    g8.turn = g4.total_turns + 1;
    int any = 0;
    for (int i = 0; i < SLOTS; i++) any |= g8.b[i].out && g8.b[i].wanted;
    if (!any) return;   /* (no speed sort, no roll, in a battle without one) */
    gptr order[SLOTS]; int n = speed_order(order);
    gptr script = fightFloorGetStatus(0, 0, 0x4B, 0);
    for (int i = 0; i < n; i++) {
        G8DMon* m = g8d_mon(order[i]);
        if (m && m->wanted) { m->wanted = 0; fightFloorSetStatus(0, 0, 0x4B, 0, order[i]); g8d_dynamax(order[i]); }
    }
    for (int i = 0; i < SLOTS; i++) g8.b[i].wanted = 0;
#if COLO_XD
    /* Reopen once, even if the next requested transformation was cancelled. */
    if (xdmax_polish() && dxh_hud_closed) dxh_hud(1);
#endif
    fightFloorSetStatus(0, 0, 0x4B, 0, script);
}

/* ---- the Max Moves ---- */
static int g8d_status_move(u32 move) { return !(wazaGetStatus(0, move, 7, 0) & 0xFFFF) && g6_national(move) != N8_STRUGGLE; }
static u32 g8d_max_power(u32 national, u32 gmax)
{
    if (gmax == G8G_DRUM_SOLO + 1 || gmax == G8G_FIREBALL + 1 || gmax == G8G_HYDROSNIPE + 1) return 160;
    return national <= G8_MAXPOWER_TOP && g8_maxpower[national] ? g8_maxpower[national] : 100;
}
/* what `move` is as a Max Move for `out` now: 0 none (not Dynamaxed, Struggle), 1 damaging (*type, *gmax, *power), 2
 * Max Guard */
static int g8d_max_of(gptr out, u32 move, u32* type, u32* gmax, u32* power)
{
    G8DMon* m = g8d_active_mon(out);
    move &= 0xFFFF;
    if (!m || !move || g6_national(move) == N8_STRUGGLE) return 0;
    if (g8d_status_move(move)) return 2;
    u32 t = g6_type_used(out, move, used_type(out, move));   /* (the type after the move's own and the -ate abilities') */
    u32 g = m->gmax ? g8d_gmax_of(out) : 0;
    if (g && g8d_gmax_type(g) != t) g = 0;
    if (type) *type = t;
    if (gmax) *gmax = g;
    if (power) *power = g8d_max_power(g6_national(move), g);
    return 1;
}
static void g8d_sword_animation(void) { g8d_maxwait_pc = ws_area + ws_used; ws_wait_frames(1); ws_x7(S7_DYNAMAX); ws_b(G8C_MAXWAIT); }
static gptr s8d_say[M8D_LAST - M8D_FIRST], s8d_hit, s8d_hit_sword, s8d_stat[8][2][3], s8d_added[8], s8d_hurts[5], s8d_heal, s8d_cured, s8d_steel[3], s8d_cant[3];
static void g8d_build_scripts(void)
{
    g8d_build_cut_scripts();
    for (u32 k = M8D_FIRST; k < M8D_LAST; k++) { gptr start = ws_begin(); build_say(MSG(k)); s8d_say[k - M8D_FIRST] = ws_end(start); }
    { gptr start = ws_begin(); ws_before_move_animation = g8d_max_sound_op; ws_hit(0); ws_before_move_animation = 0; s8d_hit = ws_end(start); }   /* (the game's plain hit: no added effect) */
    {   /* the same with Sword's shots and particles in place of XD's own animation of the move (its camera would take the
         * shots over): a frame's wait while they play */
        gptr start = ws_begin();
        ws_before_move_animation = g8d_max_sound_op; ws_instead_of_move_animation = g8d_sword_animation;
        ws_hit(0);
        ws_before_move_animation = 0; ws_instead_of_move_animation = 0;
        s8d_hit_sword = ws_end(start);
    }
#if COLO_XD
    /* Retain the original Guard check, PP, success counter, message and end.
     * Only replace WS_WAZA_EFFECT / WS_EFFECT_WAIT 0. The former would draw
     * whichever status move became Max Guard on top of the shield. Refuse
     * the splice on any script with a different instruction layout. */
    const gptr guard = rd32(A_EFFECT_TABLE + 111 * 4);
    if (guard && rd8(guard) == 0x00 && rd8(guard + 1) == 0x02 && rd8(guard + 2) == 0x04 &&
        rd8(guard + 3) == 0x79 && rd8(guard + 4) == 0x0a && rd8(guard + 5) == 0x0b &&
        rd8(guard + 6) == 0 && rd8(guard + 7) == 0x14) {
        const gptr start = ws_begin();
        g8d_guard_fx.xd = guard;
        ws_check_attack_allowed(); ws_announce_move(); ws_consume_pp(); ws_b(rd8(guard + 3));
        ws_x7(S7_DYNAMAX); ws_b(G8C_GUARD);
        g8d_guard_fx.wait = ws_area + ws_used;
        ws_wait_frames(1); ws_x7(S7_DYNAMAX); ws_b(G8C_MAXWAIT);
        ws_jump(guard + 7);
        g8d_guard_fx.script = ws_end(start);
    }
#endif
    for (u32 stat = 1; stat <= 7; stat++)   /* a stat of the defender (floor's) one or two up or down, as the game's commands say it */
        for (int dir = 0; dir < 2; dir++)
            for (int by = 1; by <= 2; by++) {
                gptr start = ws_begin();
                ws_g6_stat(0, stat, dir ? -by : by, L(1), L(2));
                ws_end_sequence();
                s8d_stat[stat][dir][by] = ws_end(start);
            }
    static const u8 added[] = { 0, 1 /* sleep */, 2 /* poison */, 0, 0, 5 /* paralysis */, 0, 7 /* confusion */ };
    for (u32 k = 1; k < 8; k++) {
        if (!added[k]) continue;
        gptr start = ws_begin();
        ws_added(added[k] | ME_CERTAIN);
        ws_end_sequence();
        s8d_added[k] = ws_end(start);
    }
    static const u16 hurts[5] = { M8D_WILDFIRE_HURTS, M8D_VINE_LASH_HURTS, M8D_CANNONADE_HURTS, M8D_VOLCALITH_HURTS, M8D_TRAP_HURTS };
    for (int k = 0; k < 5; k++) { gptr start = ws_begin(); build_weather_hurts(MSG(hurts[k])); s8d_hurts[k] = ws_end(start); }
    { gptr start = ws_begin(); build_end_heal(MSG(M8D_HEALED)); s8d_heal = ws_end(start); }
    for (int k = 0; k < 3; k++) {   /* a move announced, its PP used, then stopped: blocked, failed, no effect */
        gptr start = ws_begin();
        ws_announce_move(); ws_consume_pp();
        ws_say(k == 2 ? M8D_NO_EFFECT : k ? M8D_FAILED : M8D_BLOCKED);   /* ({1e}: the target, set as the script is chosen) */
        ws_jump(S_MOVE_END);
        s8d_cant[k] = ws_end(start);
    }
    static const u8 hurt_battlers[3] = { B_DEFENDER, B_ATTACKER, B_SCRIPT };
    for (u32 i = 0; i < 3; i++) { gptr start = ws_begin(); build_hazard_hurts(MSG(M8D_STEEL_BITES), hurt_battlers[i]); s8d_steel[i] = ws_end(start); }
    { gptr start = ws_begin(); ws_refresh_status_icon(B_SCRIPT); build_say(MSG(M8D_CURED)); s8d_cured = ws_end(start); }
}
static void g8d_say(gptr out, u32 key)
{
    build_scripts();
    gptr was = fightFloorGetStatus(0, 0, 0x4B, 0);
    if (out) fightFloorSetStatus(0, 0, 0x4B, 0, out);
    if (key >= M8D_FIRST && key < M8D_LAST) run(s8d_say[key - M8D_FIRST]);
    fightFloorSetStatus(0, 0, 0x4B, 0, was);
}
static void g8d_lend(u32 move, u32 name, int protect_flag)
{
    gd.lent = 1;
    gd.name_was = wazaGetStatus(0, move, 1, 0);
    gd.protect_was = (u16)(wazaGetStatus(0, move, 0xE, 0) & 0xFF);
    if (name) { wazaSetStatus(0, move, 1, 0, name); msgctrlSetValue(0x28, GSmsgGetGSchar(name)); }
    if (protect_flag >= 0) wazaSetStatus(0, move, 0xE, 0, (u32)protect_flag);
}
static void g8d_give_back(void)
{
    if (gd.lent) {
        wazaSetStatus(0, gd.move, 1, 0, gd.name_was);
        wazaSetStatus(0, gd.move, 0xE, 0, gd.protect_was);
        gd.lent = 0;
    }
    if (gd.lent_flag_move) { wazaSetStatus(0, gd.lent_flag_move, 0xE, 0, gd.lent_flag_was); gd.lent_flag_move = 0; }
}
static int g8d_guarded(gptr out)
{
    for (int i = 0; i < SLOTS; i++) if (g8.b[i].out == out && g8.b[i].guard_turn == g4.total_turns + 1 && has_joutai(out, G8D_J_PROTECT)) return 1;
    return 0;
}
static int g8d_bypasses_guard(u32 move)
{
    u32 n = g6_national(move);
    for (u32 i = 0; i < sizeof g8d_guard_bypass / sizeof g8d_guard_bypass[0]; i++) if (g8d_guard_bypass[i] == n) return 1;
    return 0;
}
/* A move starts (g6_move_starts, before its script and before the guards are looked at): a Dynamaxed Pokemon's is its
 * Max Move or Max Guard; any move at a Pokemon behind a Max Guard is stopped by it (Protect's flag lent to it), but
 * those of the guard's list */
static void g8d_move_starts(gptr attacker, u32 move)
{
    g8d_give_back();
    memset(&gd, 0, sizeof gd);
    if (!g8d_on() || !attacker || !move) return;
    move &= 0xFFFF;
    int guard = 0;
    for (int i = 0; i < SLOTS; i++) if (g8.b[i].out && g8.b[i].out != attacker && g8d_guarded(g8.b[i].out)) guard = 1;
    u32 type = 0, gmax = 0, power = 0;
    int kind = g8d_max_of(attacker, move, &type, &gmax, &power);
    if (kind) {
        end_joutai(attacker, 0x11);   /* (no flinch: Showdown's dynamax onTryAddVolatile) */
        gd.user = attacker; gd.move = (u16)move; gd.kind = (u8)kind; gd.script_ready = 1;
        if (kind == 2) {
            g8d_lend(move, MSG(M8D_MAX_GUARD_NAME), -1);
        } else {
            gd.type = (u8)type; gd.gmax = (u8)gmax; gd.power = (u16)power;
            gd.bypass_all = gmax == G8G_ONE_BLOW + 1 || gmax == G8G_RAPID_FLOW + 1;
            u32 name = gmax ? MSG(M8D_GMAX_NAME + gmax - 1) : MSG(M8D_MAX_NAME + (type < 19 ? type : 0));
            g8d_lend(move, name, guard && !gd.bypass_all ? 1 : 0);   /* (through Protect for a quarter; not through a Max Guard) */
        }
        G8D_LOG("gen8: dynamax: %08x uses move %u as %s (type %u, power %u, G-Max %u)\n", attacker, move,
                kind == 2 ? "Max Guard" : "a Max Move", type, power, gmax);
        return;
    }
    if (guard && !g8d_bypasses_guard(move) && !(wazaGetStatus(0, move, 0xE, 0) & 0xFF)) {
        gd.lent_flag_move = (u16)move; gd.lent_flag_was = 0;
        wazaSetStatus(0, move, 0xE, 0, 1);
    }
}
static gptr g8d_effect_override(void)
{
    if (!gd.script_ready || !gd.user || gd.user != fightTargetGetPtrAsNowFightType(0x11, 0)) return 0;
    gd.script_ready = 0;
    build_scripts();
    if (gd.kind == 2) {   /* (Protect's own: its chain); Sword's Max Guard sound and particles on its user */
        G8DMon* um = g8d_active_mon(gd.user);
        const gptr protect = colo_effect_script(wazaGetStatus(0, N8_PROTECT, 9, 0) & 0xFFFF);
        if (um && g8d_cut_enabled()) {
            if (g8d_guard_fx.script && protect == g8d_guard_fx.xd && dxh_have_keys() &&
                dxh_env("COLO_GMAXMOVES_DIRECTOR", 1.0f) > 0.5f && dxh_env("COLO_DYNAMAX_FX_XD_ANIMATION", 0.0f) < 0.5f)
                return g8d_guard_fx.script;
            dxh_start(um, "max-guard", 3, gd.user);
            g8s_next_gain = dxh_env("COLO_DYNAMAX_MOVE_GAIN", 1000.0f) / 1000.0f;
            g8s_play("max-guard", side_of_out(gd.user) == 0 ? 0 : 1, 0, 100000, 20);
        }
        return protect;
    }
    /* Sword's shots and particles play the Max Move (COLO_DYNAMAX_FX_XD_ANIMATION 1: XD's own animation of the move, as
     * before, Sword's particles over it) */
    if (g8d_cut_enabled() && dxh_have_keys() && dxh_env("COLO_DYNAMAX_FX_XD_ANIMATION", 0.0f) < 0.5f && s8d_hit_sword) return s8d_hit_sword;
    return s8d_hit;
}
static int g8d_max_active(gptr attacker) { return gd.user && gd.user == attacker && gd.kind == 1; }
static u32 g8d_power(gptr attacker, u32 power) { return g8d_max_active(attacker) ? gd.power : power; }
static int g8d_no_contact(u32 move) { return gd.user && gd.kind == 1 && (move & 0xFFFF) == gd.move && g4.mover == gd.user; }
/* the damage's end: a quarter through Protect and its like; Behemoth Blade, Behemoth Bash and Dynamax Cannon double at a
 * Dynamaxed target (Showdown's dynamax onSourceModifyDamage) */
static int g8d_behemoth(gptr attacker, gptr defender, u32 move)
{
    if (!g8d_on() || !defender || !g8d_active(defender) || g8d_max_active(attacker)) return 0;
    u32 n = g6_national(move & 0xFFFF);
    return n == N8_BEHEMOTH_BLADE || n == N8_BEHEMOTH_BASH || n == N8_DYNAMAX_CANNON;
}
static u32 g8d_damage(gptr attacker, gptr defender, u32 move, u32 damage)
{
    (void)move;
    if (!g8d_on() || !defender) return damage;
    if (g8d_max_active(attacker) && damage > 0) gd.dealt = 1;   /* (a sleeping user's after-damage pass still runs: not that) */
    if (!g8d_max_active(attacker) || gd.bypass_all || !has_joutai(defender, G8D_J_PROTECT)) return damage;
    gd.broke = 1;
    return modify(damage, 1024);
}
static void g8d_after_hit(gptr attacker, gptr defender)
{
    if (!gd.broke || gd.user != attacker) return;
    gd.broke = 0;
    build_scripts();
    gptr was = fightFloorGetStatus(0, 0, 0x4B, 0);
    fightFloorSetStatus(0, 0, 0x4B, 0, defender);
    run(s8d_say[M8D_BROKEN - M8D_FIRST]);
    fightFloorSetStatus(0, 0, 0x4B, 0, was);
}
/* turn order: Max Guard +4, a Max Move 0, and of the abilities' only what the Max Move itself has (Prankster for Max
 * Guard, Gale Wings for a Flying one); else the move's own (Showdown's getActionSpeed: the Max Move's priority) */
/* Dynamaxed, or Dynamaxing this turn (its move a Max Move in the turn's order and its aim: Showdown's action.maxMove) */
static G8DMon* g8d_as_max(gptr out)
{
    G8DMon* m = g8d_active_mon(out);
    if (m) return m;
    for (int i = 0; i < SLOTS; i++) if (g8.b[i].out == out && g8.b[i].wanted) return &g8.b[i];
    return 0;
}
static int g8d_max_of_as(gptr out, u32 move, u32* type, u32* gmax, u32* power)
{
    G8DMon* m = g8d_as_max(out);
    if (!m) return 0;
    int was = m->on, gmax_was = m->gmax;
    if (!was) { m->on = 1; m->gmax = g8d_gmax_of(out) != 0; }
    int kind = g8d_max_of(out, move, type, gmax, power);
    m->on = (u8)was; m->gmax = (u8)gmax_was;
    return kind;
}
static int g8d_priority(gptr out, u32 move, s32* priority)
{
    if (!g8d_on()) return 0;
    G8DMon* m = g8d_as_max(out);
    if (!m || !move || g6_national(move & 0xFFFF) == N8_STRUGGLE) return 0;
    u32 ab = g6_ability_of(out);
    if (g8d_status_move(move & 0xFFFF)) { *priority = 4 + (ab == AB6_PRANKSTER); return 1; }
    u32 type = 0; g8d_max_of_as(out, move, &type, 0, 0);
    int gale = 0;
    if (ab == AB6_GALE_WINGS && type == TYPE_FLYING) {
        Battler b; read_battler(out, &b);
        gale = !colo_mechanic(M_ABILITIES) || b.hp >= b.max_hp;   /* (generation 7's: at full HP) */
    }
    *priority = gale;
    return 1;
}
/* a Max Move's single target (__wrap_wazaDB_GetRangeId), Max Guard's Protect's own */
static int g8d_range(gptr out, u32 move, u8* range)
{
    extern u8 __real_wazaDB_GetRangeId(u16 id);
    if (!g8d_on() || !g8d_as_max(out) || !move || g6_national(move & 0xFFFF) == N8_STRUGGLE) return 0;
    *range = g8d_status_move(move & 0xFFFF) ? __real_wazaDB_GetRangeId((u16)N8_PROTECT) : 0;
    return 1;
}

/* ---- a Max Move's effect, once it has hit ---- */
/* a script of the effect, run with the move's protect flag off: a Max Move that broke through a protection still has
 * its effect on the protected one (Showdown: the Max Moves' self.onHit boosts, the G-Max Moves' onHit statuses), and
 * the game's stat change command would stop at it ("protected itself!") by the move's own flag */
static void g8d_run_effect(gptr script)
{
    u32 move = gd.move & 0xFFFF, was = move ? wazaGetStatus(0, move, 0xE, 0) & 0xFF : 0;
    if (move && was) wazaSetStatus(0, move, 0xE, 0, 0);
    run(script);
    if (move && was) wazaSetStatus(0, move, 0xE, 0, was);
}
static void g8d_stat(gptr who, u32 stat, int by)
{
    if (!who || !alive(who) || fightOutPokemonCheckFightOut(who) != 1 || !by) return;
    build_scripts();
    extern void fightFloor_SetDefensePokemonPtr(gptr floor, gptr pokemon);
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0), script = fightFloorGetStatus(0, 0, 0x4B, 0);
    fightFloor_SetDefensePokemonPtr(0, who);
    fightFloorSetStatus(0, 0, 0x4B, 0, who);
    g8d_run_effect(s8d_stat[stat][by < 0][by < 0 ? (by < -2 ? 2 : -by) : (by > 2 ? 2 : by)]);
    fightFloor_SetDefensePokemonPtr(0, defender);
    fightFloorSetStatus(0, 0, 0x4B, 0, script);
}
static void g8d_added(gptr who, u32 effect)
{
    if (!who || !alive(who) || fightOutPokemonCheckFightOut(who) != 1 || effect >= 8 || !s8d_added[effect]) return;
    extern void fightFloor_SetDefensePokemonPtr(gptr floor, gptr pokemon);
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0), script = fightFloorGetStatus(0, 0, 0x4B, 0);
    fightFloor_SetDefensePokemonPtr(0, who);
    fightFloorSetStatus(0, 0, 0x4B, 0, who);
    g8d_run_effect(s8d_added[effect]);
    fightFloor_SetDefensePokemonPtr(0, defender);
    fightFloorSetStatus(0, 0, 0x4B, 0, script);
}
/* the Pokemon out on a side, fastest first (Showdown's side.active / foes()) */
static int g8d_side_out(int side, gptr* who)
{
    gptr order[SLOTS]; int n = speed_order(order), k = 0;
    for (int i = 0; i < n; i++) if (side_of_out(order[i]) == side && alive(order[i]) && fightOutPokemonCheckFightOut(order[i]) == 1) who[k++] = order[i];
    return k;
}
static void g8d_weather(gptr out, u32 kind)   /* (kind as gen6_weather_turns: 0 hail, 1 sun, 2 rain, 3 sandstorm) */
{
    static const u8 rock[4] = { G4_EXTEND_HAIL, G4_EXTEND_SUN, G4_EXTEND_RAIN, G4_EXTEND_SANDSTORM };
    static const u8 now_of[4] = { WEATHER_HAIL, WEATHER_SUN, WEATHER_RAIN, WEATHER_SANDSTORM };
    static const u16 say[4] = { M8D_HAIL, M8D_SUN, M8D_RAIN, M8D_SAND };
    if (g6.extreme) return;   /* (an extreme weather stays: Showdown's onAnySetWeather, said by nothing) */
    if (weather_now() == now_of[kind] && !g4.hail_lasts) return;   /* (the same weather: setWeather fails) */
    Battler x; read_battler(out, &x);
    for (u32 w = 0x4F; w <= J_HAIL_MOVE + 3; w++) if (fightFloorCheckWriteJoutaiDataId(0, w) != 2) fightFloorInitJoutaiDataId(0, w);
    fightFloorWriteJoutaiDataId(0, J_HAIL_MOVE + kind, 0);
    g4.weather = (u8)(J_HAIL_MOVE + kind);
    g4.weather_extra = x.hold == rock[kind] ? 3 : 0;
    g4.hail_lasts = 0;
    g8d_say(out, say[kind]);
    G8D_LOG("gen8: dynamax: weather %u, %u turns\n", kind, 5 + g4.weather_extra);
}
static void g7i_seeds(void);
static void g8d_terrain(gptr out, u32 terrain)
{
    static const u16 say[5] = { 0, M6_ELECTRIC_TERRAIN, M6_GRASSY_TERRAIN, M6_MISTY_TERRAIN, 0 };
    if (g6.terrain == terrain) return;
    g6.terrain = (u8)terrain;
    g6.terrain_turns = g7i_terrain_extender(out) ? 8 : 5;
    build_scripts();
    if (terrain == G6_TERRAIN_PSYCHIC) run(g7_say(M7_PSYCHIC_TERRAIN));
    else if (terrain < 5 && say[terrain]) run(g6_say(say[terrain]));
    g7i_seeds();
}
static void g8d_gmax_effect(gptr attacker, gptr defender, u32 gmax);
static void g8d_max_effect(gptr attacker, gptr defender)
{
    G8D_LOG("gen8: dynamax: Max Move effect (type %u, G-Max %u) of %08x\n", gd.type, gd.gmax, attacker);
    int side = side_of_out(attacker);
    gptr own[SLOTS], foes[SLOTS];
    int no = g8d_side_out(side, own), nf = g8d_side_out(!side, foes);
    if (gd.gmax) { g8d_gmax_effect(attacker, defender, gd.gmax - 1u); return; }
    switch (gd.type) {
    case TYPE_NORMAL: for (int i = 0; i < nf; i++) g8d_stat(foes[i], 3, -1); break;     /* Max Strike: Speed */
    case TYPE_FIGHTING: for (int i = 0; i < no; i++) g8d_stat(own[i], 1, 1); break;    /* Max Knuckle: Attack */
    case TYPE_FLYING: for (int i = 0; i < no; i++) g8d_stat(own[i], 3, 1); break;      /* Max Airstream: Speed */
    case TYPE_POISON: for (int i = 0; i < no; i++) g8d_stat(own[i], 4, 1); break;      /* Max Ooze: Sp. Atk */
    case TYPE_GROUND: for (int i = 0; i < no; i++) g8d_stat(own[i], 5, 1); break;      /* Max Quake: Sp. Def */
    case TYPE_STEEL: for (int i = 0; i < no; i++) g8d_stat(own[i], 2, 1); break;       /* Max Steelspike: Defense */
    case TYPE_BUG: for (int i = 0; i < nf; i++) g8d_stat(foes[i], 4, -1); break;       /* Max Flutterby: Sp. Atk */
    case TYPE_GHOST: for (int i = 0; i < nf; i++) g8d_stat(foes[i], 2, -1); break;     /* Max Phantasm: Defense */
    case TYPE_DRAGON: for (int i = 0; i < nf; i++) g8d_stat(foes[i], 1, -1); break;    /* Max Wyrmwind: Attack */
    case TYPE_DARK: for (int i = 0; i < nf; i++) g8d_stat(foes[i], 5, -1); break;      /* Max Darkness: Sp. Def */
    case TYPE_FIRE: g8d_weather(attacker, 1); break;                                   /* Max Flare */
    case TYPE_WATER: g8d_weather(attacker, 2); break;                                  /* Max Geyser */
    case TYPE_ROCK: g8d_weather(attacker, 3); break;                                   /* Max Rockfall */
    case TYPE_ICE: g8d_weather(attacker, 0); break;                                    /* Max Hailstorm */
    case TYPE_ELECTRIC: g8d_terrain(attacker, G6_TERRAIN_ELECTRIC); break;             /* Max Lightning */
    case TYPE_GRASS: g8d_terrain(attacker, G6_TERRAIN_GRASSY); break;                  /* Max Overgrowth */
    case TYPE_PSYCHIC: g8d_terrain(attacker, G6_TERRAIN_PSYCHIC); break;               /* Max Mindstorm */
    case TYPE_FAIRY: g8d_terrain(attacker, G6_TERRAIN_MISTY); break;                   /* Max Starfall */
    }
}
static void g8d_move_ends(gptr attacker)
{
    /* a Dynamaxed Pokemon can't flinch (Showdown's dynamax onTryAddVolatile): one a move made flinch isn't, before it
     * moves (the game's check, _fightSeqAttackPokemonJoutaiCheck) */
    for (int i = 0; i < SLOTS; i++) if (g8.b[i].on && has_joutai(g8.b[i].out, 0x11)) end_joutai(g8.b[i].out, 0x11);
    if (gd.user == attacker && gd.kind == 2 && has_joutai(attacker, G8D_J_PROTECT)) {   /* (Max Guard stands) */
        G8DMon* m = g8d_mon(attacker);
        if (m) { m->guard_turn = m->guard_last = g4.total_turns + 1; m->guard_move = gd.move; }
    }
    /* (only a Max Move that did damage (g8d_damage): asleep, frozen, fully paralysed, stopped by a Max Guard or an
     * immunity it didn't, and its effect doesn't land either: Showdown's self effects come with a hit) */
    if (gd.user == attacker && gd.kind == 1) G8D_LOG("gen8: dynamax: %08x's Max Move ends: hit %u, landed %d\n", attacker, gd.dealt, landed());
    if (gd.user == attacker && gd.kind == 1 && gd.dealt && landed() && alive(attacker)) {
        gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0);
        u32 move = gd.move;
        g8d_give_back();
        (void)move;
        g8d_max_effect(attacker, defender);
    }
    g8d_give_back();
    gd.user = 0;
}

/* Max Guard after a Max Guard that stood last turn: the game's Protect counter goes on (WS_GUARD_SUCCESS_CHECK keeps
 * it after Protect, Detect, Endure and the shields by the last move's number, which is the move used as Max Guard):
 * Showdown's stall counter for Max Guard, a stalling move */
static int g8d_guard_chain(u32 last)
{
    if (!g8d_on() || !gd.user || gd.kind != 2) return 0;
    G8DMon* m = g8d_mon(gd.user);
    return m && m->guard_last && m->guard_last == g4.total_turns && (last & 0xFFFF) == m->guard_move;
}
/* the move being used now is a Max Guard (WS_GUARD_SUCCESS_CHECK: then it is Protect, effect 111, whatever its own) */
static int g8d_guard_now(u32 move)
{
    return g8d_on() && gd.user && gd.kind == 2 && (move & 0xFFFF) == gd.move && gd.user == fightTargetGetPtrAsNowFightType(0x11, 0);
}

/* ---- the G-Max Moves' own effects ---- */
/* G-Max Wind Rage's Defog: a side's screens, Mist and Safeguard (the foes' only), its Spikes, Toxic Spikes, Stealth
 * Rock, Sticky Web and G-Max Steelsurge; 1 when anything went */
static int g8d_blow_away(int side, int screens)
{
    gptr s = side >= 0 && side <= 1 ? side_ptr(side) : 0;
    if (!s) return 0;
    int gone = 0;
    static const u16 joutai[] = { J_REFLECT_, J_LIGHT_SCREEN_, J_MIST, J_SAFEGUARD, J_SPIKES };
    for (u32 i = screens ? 0 : 4; i < 5; i++)
        if (fightSideIsJoutaiDataId(s, joutai[i]) == 1) { fightSideInitJoutaiDataId(s, joutai[i]); gone = 1; }
    if (screens && g7.aurora_veil[side]) { g7.aurora_veil[side] = 0; gone = 1; }
    if (g4.toxic_spikes[side]) { g4.toxic_spikes[side] = 0; gone = 1; }
    if (g4.stealth_rock[side]) { g4.stealth_rock[side] = 0; gone = 1; }
    if (g6_clear_web(side)) gone = 1;
    if (g8.steelsurge[side]) { g8.steelsurge[side] = 0; gone = 1; }
    return gone;
}
static int g8d_has_type(gptr out, u32 type) { Battler b; read_battler(out, &b); return has_type(&b, type); }
static void g8d_gmax_effect(gptr attacker, gptr defender, u32 g)
{
    int side = side_of_out(attacker);
    gptr own[SLOTS], foes[SLOTS];
    int no = g8d_side_out(side, own), nf = g8d_side_out(!side, foes);
    G8D_LOG("gen8: dynamax: G-Max effect %u\n", g);
    switch (g) {
    case G8G_WILDFIRE: case G8G_VINE_LASH: case G8G_CANNONADE: case G8G_VOLCALITH: {   /* four turns on the foes' side */
        int k = g == G8G_WILDFIRE ? 0 : g == G8G_VINE_LASH ? 1 : g == G8G_CANNONADE ? 2 : 3;
        if (g8.field[!side][k]) break;
        g8.field[!side][k] = 4;
        static const u16 say[4] = { M8D_FIRE_SURROUNDS, M8D_VINES, M8D_VORTEX, M8D_ROCKS_SURROUND };
        g8d_say(attacker, say[k]);
        break;
    }
    case G8G_BEFUDDLE: {   /* each foe: asleep, poisoned or paralyzed */
        static const u8 pick[3] = { 1, 2, 5 };
        for (int i = 0; i < nf; i++) g8d_added(foes[i], pick[GSrand() % 3]);
        break;
    }
    case G8G_VOLT_CRASH: for (int i = 0; i < nf; i++) g8d_added(foes[i], 5); break;
    case G8G_STUN_SHOCK: for (int i = 0; i < nf; i++) g8d_added(foes[i], GSrand() % 2 ? 5 : 2); break;
    case G8G_MALODOR: for (int i = 0; i < nf; i++) g8d_added(foes[i], 2); break;
    case G8G_GOLD_RUSH: case G8G_SMITE: for (int i = 0; i < nf; i++) g8d_added(foes[i], 7); break;
    case G8G_FOAM_BURST: for (int i = 0; i < nf; i++) g8d_stat(foes[i], 3, -2); break;
    case G8G_TARTNESS: for (int i = 0; i < nf; i++) g8d_stat(foes[i], 7, -1); break;
    case G8G_CHI_STRIKE:   /* each of its side: a critical-hit stage more, up to three (Showdown's gmaxchistrike) */
        for (int i = 0; i < no; i++) { G8DMon* m = g8d_mon(own[i]); if (m && m->chi < 3) { m->chi++; g8d_say(own[i], M8D_CRIT); } }
        break;
    case G8G_FINALE:   /* each of its side: a sixth of its most HP back (Showdown: maxhp, Dynamaxed or not) */
        for (int i = 0; i < no; i++) {
            Battler b; read_battler(own[i], &b);
            if (!b.hp || b.hp >= b.max_hp) continue;
            build_scripts();
            fightFloorSetStatus(0, 0, 0x4B, 0, own[i]);
            run_hp_script(own[i], s8d_heal, -divided((s32)b.max_hp, 6));
        }
        break;
    case G8G_SWEETNESS:   /* each of its side: its status cured */
        for (int i = 0; i < no; i++) {
            static const u8 statuses[] = { J_SLEEP, J_POISON, J_TOXIC, J_BURN, 7, J_PARALYSIS };
            int had = 0;
            for (u32 k = 0; k < sizeof statuses; k++) if (has_joutai(own[i], statuses[k])) { end_joutai(own[i], statuses[k]); had = 1; }
            if (had) { build_scripts(); fightFloorSetStatus(0, 0, 0x4B, 0, own[i]); run(s8d_cured); }
        }
        break;
    case G8G_GRAVITAS:
        if (!g4.gravity) { g4.gravity = 5; g8d_say(attacker, M8D_GRAVITY); }
        break;
    case G8G_RESONANCE:
        if (side >= 0 && side <= 1 && !g7.aurora_veil[side]) {
            Battler a; read_battler(attacker, &a);
            g7.aurora_veil[side] = a.hold == G4_EXTEND_SCREENS ? 8 : 5;
            g8d_say(attacker, M8D_AURORA_VEIL);
        }
        break;
    case G8G_STEELSURGE:
        if (!g8.steelsurge[!side]) { g8.steelsurge[!side] = 1; g8d_say(attacker, M8D_STEEL_FLOATS); }
        break;
    case G8G_STONESURGE:   /* Stealth Rock on the foes' side */
        if (!g4.stealth_rock[!side]) { g4.stealth_rock[!side] = 1; g8d_say(attacker, M8D_ROCKS_FLOAT); }
        break;
    case G8G_MELTDOWN:   /* Torment on each foe (not a Dynamaxed one) */
        for (int i = 0; i < nf; i++) if (!g8d_active(foes[i]) && !has_joutai(foes[i], 0x1B)) { start_joutai(foes[i], 0x1B, 0); g8d_say(foes[i], M8D_TORMENT); }
        break;
    case G8G_TERROR:   /* each foe can't escape while its user is out */
        for (int i = 0; i < nf; i++) {
            G8DMon* m = g8d_mon(foes[i]);
            if (!m || m->terror || g8d_has_type(foes[i], TYPE_GHOST)) continue;
            m->terror = 1; m->terror_by = attacker;
            g8d_say(foes[i], M8D_CANT_ESCAPE);
        }
        break;
    case G8G_SANDBLAST: case G8G_CENTIFERNO: {   /* each foe bound four or five turns (seven with Grip Claw) */
        Battler a; read_battler(attacker, &a);
        int any = 0;
        for (int i = 0; i < nf; i++) {
            G8DMon* m = g8d_mon(foes[i]);
            if (!m || m->trap_turns) continue;
            m->trap_turns = (u8)(a.hold == G4_EXTEND_TRAPPING ? 7 : 4 + GSrand() % 2);
            m->trap_by = attacker;
            any = 1;
        }
        if (any) g8d_say(attacker, g == G8G_SANDBLAST ? M8D_QUICKSAND : M8D_FIERY_VORTEX);
        break;
    }
    case G8G_SNOOZE:   /* half the time, the target grows drowsy (Yawn) */
        if (defender && alive(defender) && GSrand() % 2 && fightOutPokemonCheckWriteJoutaiDataId(defender, 0x26) == 2 &&
            fightOutPokemonIsJoutaiNormal(defender) == 1) {   /* (as the game's Yawn, WS_AKUBI) */
            start_joutai(defender, 0x26, 0);
            g8d_say(defender, M8D_DROWSY);
        }
        break;
    case G8G_DEPLETION:   /* each foe's last move loses 2 PP */
        for (int i = 0; i < nf; i++) {
            Volatile* v = vol(foes[i]);
            u32 last = v ? v->chosen_move : 0;
            gptr p = fightOutPokemonGetPokemonPtr(foes[i]);
            for (u32 s = 0; last && p && s < 4; s++) {
                if ((pokemonGetStatus(p, 0, 0x7F, s) & 0xFFFF) != last) continue;
                u32 pp = pokemonGetStatus(p, 0, 0x80, s) & 0xFF;
                if (!pp) break;
                pokemonSetStatus(p, 0, 0x80, s, pp > 2 ? pp - 2 : 0);
                name_move(0x28, last);
                g8d_say(foes[i], M8D_PP);
                break;
            }
        }
        break;
    case G8G_WIND_RAGE: {   /* Defog's (Showdown's gmaxwindrage: the foes' screens, Mist, Safeguard, both sides' hazards),
                              * and the terrain ends */
        int gone = g8d_blow_away(!side, 1) | g8d_blow_away(side, 0);
        if (g6.terrain) { g6.terrain = 0; g6.terrain_turns = 0; gone = 1; }
        if (gone) g8d_say(attacker, M8D_HAZARDS_GONE);
        break;
    }
    case G8G_CUDDLE: {   /* each foe of the other gender falls in love (Oblivious and Aroma Veil keep it off) */
        u8 sa = fightOutPokemonGetSex(attacker);
        for (int i = 0; i < nf; i++) {
            u8 sf = fightOutPokemonGetSex(foes[i]);
            if (sa == sf || sa == 2 || sf == 2 || has_joutai(foes[i], 0xA) || g6_ability_of(foes[i]) == AB_OBLIVIOUS_ ||
                (colo_mechanic(M_ABILITIES) && g6_side_has(foes[i], AB6_AROMA_VEIL))) continue;
            start_joutai(foes[i], 0xA, fightTargetGetTragetPtrToRelativeHostSideFightTargetId(attacker, fightFloorGetStatus(0, 0, 0x14, 0)));
            g8d_say(foes[i], M8D_LOVE);
        }
        break;
    }
    case G8G_REPLENISH:   /* half the time, each of its side gets the Berry it ate back (as Harvest) */
        if (GSrand() % 2)
            for (int i = 0; i < no; i++) {
                extern void fightOutPokemonDoItemSoubi(gptr pokemon, u32 item, u32 a, u32 b);
                G6Mon* mon = g6mon(own[i]);
                if (!mon || !mon->last_berry || (fightOutPokemonGetSoubiItemDataId(own[i]) & 0xFFFF)) continue;
                u32 berry = mon->last_berry;
                mon->last_berry = 0;
                fightOutPokemonDoItemSoubi(own[i], berry, 1, 1);
                fightFloorSetStatus(0, 0, 0x56, 0, berry);
                g8d_say(own[i], M8D_BERRY);
            }
        break;
    }
    (void)no; (void)nf;
}

/* ---- the turn's end ---- */
/* each Pokemon's (g6_turn_end_battler, with Sea of Fire's): G-Max Wildfire, Vine Lash, Cannonade, Volcalith hurt a sixth
 * of the most HP before Dynamax each Pokemon not of their type; the binding of Sandblast and Centiferno an eighth */
static void g8d_turn_end_battler(gptr out)
{
    if (!g8d_on()) return;
    int side = side_of_out(out);
    if (side < 0 || side > 1) return;
    static const u8 types[4] = { TYPE_FIRE, TYPE_GRASS, TYPE_WATER, TYPE_ROCK };
    for (int k = 0; k < 4; k++) {
        Battler b; read_battler(out, &b);
        if (!g8.field[side][k] || !b.hp || has_type(&b, types[k]) || b.ability == AB_MAGIC_GUARD) continue;
        build_scripts();
        fightFloorSetStatus(0, 0, 0x4B, 0, out);
        static const u8 hurt[4] = { 0, 1, 2, 3 };
        run_hp_script(out, s8d_hurts[hurt[k]], -divided(-(s32)b.base_hp, 6));
    }
    G8DMon* m = g8d_mon(out);
    if (m && m->trap_turns) {
        Battler b; read_battler(out, &b);
        if (!m->trap_by || !alive(m->trap_by) || fightOutPokemonCheckFightOut(m->trap_by) != 1) m->trap_turns = 0;
        else if (b.hp && b.ability != AB_MAGIC_GUARD) {
            if (--m->trap_turns) {
                build_scripts();
                fightFloorSetStatus(0, 0, 0x4B, 0, out);
                run_hp_script(out, s8d_hurts[4], -divided(-(s32)b.base_hp, g6_band_bound(m->trap_by) ? 6 : 8));
            }
        }
    }
}
/* the side's: the four G-Max fields count down */
static void g8d_turn_end_sides(void)
{
    for (int s = 0; s < 2; s++) for (int k = 0; k < 4; k++) if (g8.field[s][k]) g8.field[s][k]--;
}
/* the turn is over, its replacements out (colo_gen4_turn_end_replacements): each Dynamaxed Pokemon has had one more
 * turn; at its third it returns to normal, fastest first (Showdown's endTurn) */
static void g8d_turn_end(void)
{
    if (!g8d_on()) return;
    for (int i = 0; i < SLOTS; i++) if (g8.b[i].out) g8.b[i].guard_turn = 0;
    int any = 0;
    for (int i = 0; i < SLOTS; i++) {
        G8DMon* m = &g8.b[i];
        if (!m->on) continue;
        if (!alive(m->out) || fightOutPokemonCheckFightOut(m->out) != 1) { g8d_end(m, "faint"); continue; }
        if (++m->turns >= G8D_TURNS) any = 1;
    }
    if (!any) return;
    gptr order[SLOTS]; int n = speed_order(order);
    for (int i = 0; i < n; i++) {
        G8DMon* m = g8d_active_mon(order[i]);
        if (m && m->turns >= G8D_TURNS) g8d_end(m, "turns");
    }
}

/* ---- leaving, fainting, the battle's end ---- */
static void g8d_switch_out(gptr out)
{
    G8DMon* m = g8d_mon(out);
    if (!m) return;
    if (m->on) g8d_end(m, "switch");
    m->chi = 0; m->trap_turns = 0; m->terror = 0; m->terror_by = m->trap_by = 0; m->guard_turn = m->guard_last = 0;
    for (int i = 0; i < SLOTS; i++) {   /* (G-Max Terror's hold ends as its user leaves; the binding as its binder does) */
        if (g8.b[i].terror_by == out) { g8.b[i].terror = 0; g8.b[i].terror_by = 0; }
        if (g8.b[i].trap_by == out) { g8.b[i].trap_turns = 0; g8.b[i].trap_by = 0; }
    }
}
static void g8d_hp_set(gptr target, s32 to)
{
    if (to > 0 || !g8d_on()) return;
    G8DMon* m = g8d_active_mon(target);
    if (m) g8d_end(m, "faint");
    if (m) { m->chi = 0; m->trap_turns = 0; m->terror = 0; }
}
void colo_gen8_battle_over(void)
{
    for (int i = 0; i < SLOTS; i++) if (g8.b[i].on) g8d_end(&g8.b[i], "battle_end");
    for (int i = 0; i < SLOTS; i++) { g8.b[i].down = 0; g8.b[i].down_model = 0; }
    if (g8d_down_cried) { g8d_down_cried = 0; g8s_cry_gain = 0; }
    dxh_reset();
}
static void g8d_battle_start(void) { dxh_reset(); memset(&g8, 0, sizeof g8); memset(&gd, 0, sizeof gd); g8_giants = 0; }

/* ---- the rules at a Dynamaxed target ---- */
/* a move that fails or is stopped at a Dynamaxed target (g6_cant_use's caller asks before the move's script):
 * 1 "blocked by the power of Dynamax" (the weight moves, the phazing ones), 2 "But it failed!" (Encore, Disable,
 * Instruct, Skill Swap, Torment), 3 "It doesn't affect..." (the one-hit KO moves), 0 none */
static int g8d_target_rule(gptr attacker, gptr defender, u32 move)
{
    if (!g8d_on() || !defender || !g8d_active(defender) || g8d_max_active(attacker)) return 0;
    u32 n = g6_national(move & 0xFFFF);
    if (n == N8_LOW_KICK || n == N8_GRASS_KNOT || n == N8_HEAT_CRASH || n == N8_HEAVY_SLAM) return 1;
    if (n == N8_ROAR || n == N8_WHIRLWIND) return 1;   /* (Dragon Tail and Circle Throw hit, then are blocked: cmd6_drag) */
    if (n == N8_ENCORE || n == N8_DISABLE || n == N8_INSTRUCT || n == N8_TORMENT) return 2;
    if (n == N8_SKILL_SWAP) return 2;
    if (n == N8_GUILLOTINE || n == N8_HORN_DRILL || n == N8_FISSURE || n == N8_SHEER_COLD) return 3;
    return 0;
}
/* Skill Swap fails from a Dynamaxed user too */
static int g8d_user_rule(gptr attacker, u32 move)
{
    return g8d_on() && g8d_active(attacker) && g6_national(move & 0xFFFF) == N8_SKILL_SWAP;
}
/* (g6_cant_use: the move's script in place of its own) */
static gptr g8d_cant_use(gptr out, u32 move)
{
    if (!g8d_on()) return 0;
    int rule = g8d_user_rule(out, move) ? 2 : g8d_target_rule(out, fightTargetGetPtrAsNowFightType(0x12, 0), move);
    if (!rule) return 0;
    build_scripts();
    G8D_LOG("gen8: dynamax: move %u stopped at a Dynamaxed one (%d)\n", move, rule);
    fightFloorSetStatus(0, 0, 0x4B, 0, fightTargetGetPtrAsNowFightType(0x12, 0));
    return s8d_cant[rule - 1];
}
/* Destiny Bond doesn't take a Dynamaxed Pokemon (Showdown's destinybond onFaint) */
int colo_gen8_destiny_bond_spares(gptr source) { return g8d_on() && g8d_active(source); }
/* Red Card can't send out a Dynamaxed one (onDragOut) */
int colo_gen8_drag_blocked(gptr out) { return g8d_on() && g8d_active(out); }
/* G-Max Terror, Sandblast, Centiferno: can't escape */
int colo_gen8_trapped(gptr out)
{
    if (!g8d_on()) return 0;
    G8DMon* m = g8d_mon(out);
    return m && (m->terror || m->trap_turns) && !g8d_has_type(out, TYPE_GHOST);
}
/* the critical-hit stages G-Max Chi Strike has given */
static u32 g8d_crit_stages(gptr out) { G8DMon* m = g8d_on() ? g8d_mon(out) : 0; return m ? m->chi : 0; }
/* G-Max Steelsurge as a Pokemon comes out: Steel's effectiveness against it of an eighth of its most HP */
static int g8d_steelsurge(gptr out, u32* damage, gptr* script, int variant)
{
    *script = s8d_steel[variant < 3 ? variant : 2];
    int side = side_of_out(out);
    if (!g8d_on() || side < 0 || side > 1 || !g8.steelsurge[side]) return 0;
    Battler b; read_battler(out, &b);
    if (!b.hp || b.ability == AB_MAGIC_GUARD) return 0;
    u32 e = matchup(TYPE_STEEL, b.types[0], b.types[1]);   /* 4 neutral; 0, 1, 2, 8 or 16 (as Stealth Rock's) */
    if (b.type3 != TYPE_NONE && b.type3 != b.types[0] && b.type3 != b.types[1]) e = e * matchup(TYPE_STEEL, b.type3, b.type3) / 4;
    if (!e) return 0;
    *damage = b.base_hp * e / 32;
    if (!*damage) *damage = 1;
    return 1;
}

/* ---- the choice ---- */
/* held to its move (Outrage's, a charging or recharging one, Bide's...), or with no move but Struggle: no Dynamax
 * offered (Showdown's canDynamax: not with a locked move) */
static int g8d_locked(gptr out)
{
    return !(fightOutPokemonCheckFightActionSelect(out, 0) & 0xFF) || (fightOutPokemonCheckFightActionWazaSelect(out, 0) & 0xFF) == 1;
}
int colo_gen8_dynamax_possible(gptr out) { return g8d_can(out); }
int colo_gen8_dynamax_armed(gptr out, int on)
{
    G8DMon* m = out && g8d_on() ? g8d_mon(out) : 0;
    if (!m) return 0;
    if (on >= 0) m->armed = on && g8d_can(out) ? 1 : 0;
    return m->armed;
}
/* a trainer's choice for a Pokemon is made (colo_online_note_waza, _note_action, with Mega Evolution's): it Dynamaxes
 * with its move when its player switched it on */
void colo_gen8_dynamax_chosen(gptr out, int is_move)
{
    G8DMon* m = out && g8d_on() ? g8d_mon(out) : 0;
    if (!m) return;
    m->wanted = is_move && m->armed && g8d_can(out);
    if (is_move) m->armed = 0;
    if (m->wanted) G8D_LOG("gen8: dynamax: %08x will Dynamax\n", out);
}
int colo_gen8_dynamax_wanted(gptr out) { G8DMon* m = out && g8d_on() ? g8d_mon(out) : 0; return m && m->wanted; }
void colo_gen8_dynamax_want(gptr out) { G8DMon* m = out && g8d_on() ? g8d_mon(out) : 0; if (m && g8d_can(out)) m->wanted = 1; }

/* ---- for the bridge (host/xd/harness.inc) ---- */
int colo_bridge_dynamax_on(void) { return g8d_on(); }
/* a Pokemon out: Dynamaxed (1), its turns left, whether it is Gigantamax (or would be), its most HP before */
int colo_bridge_dynamax_state(gptr out, u32* turns_left, int* gmax, u32* base_max)
{
    G8DMon* m = g8d_active_mon(out);
    *gmax = out && g8d_gmax_of(out) != 0;
    if (!m) { *turns_left = 0; *base_max = 0; return 0; }
    *turns_left = m->turns < G8D_TURNS ? G8D_TURNS - m->turns : 0;
    *base_max = m->base_max;
    *gmax = m->gmax;
    return 1;
}
int colo_bridge_dynamax_side_used(int side) { return g8d_on() && g8d_side_used(side); }
/* what a move slot would be as a Max Move for this Pokemon (Dynamaxed, or as if it were: `as_if`): its name, power;
 * 0 for none (Struggle) */
gptr colo_bridge_max_move(gptr out, u32 slot, int as_if, u32* power, int* guard)
{
    *power = 0; *guard = 0;
    if (!g8d_on() || !out || slot > 3) return 0;
    gptr pokemon = fightOutPokemonGetPokemonPtr(out);
    u32 move = pokemon ? pokemonGetStatus(pokemon, 0, 0x7F, slot) & 0xFFFF : 0;
    if (!move || g6_national(move) == N8_STRUGGLE) return 0;
    G8DMon* m = g8d_mon(out);
    if (!m) return 0;
    int was = m->on, gmax_was = m->gmax;
    if (!was && as_if) { m->on = 1; m->gmax = g8d_gmax_of(out) != 0; }
    u32 type = 0, gmax = 0, p = 0;
    int kind = g8d_max_of(out, move, &type, &gmax, &p);
    m->on = (u8)was; m->gmax = (u8)gmax_was;
    if (!kind) return 0;
    if (kind == 2) { *guard = 1; return GSmsgGetGSchar(MSG(M8D_MAX_GUARD_NAME)); }
    *power = p;
    return GSmsgGetGSchar(gmax ? MSG(M8D_GMAX_NAME + gmax - 1) : MSG(M8D_MAX_NAME + (type < 19 ? type : 0)));
}
/* Max Guard can't be chosen under Taunt or with an Assault Vest (Showdown's maxMoveDisabled) */
int colo_bridge_max_guard_barred(gptr out)
{
    Battler b; read_battler(out, &b);
    return has_joutai(out, 0x30) || g6_holds(&b, G6_HOLD_ASSAULT_VEST);
}
/* a side's G-Max fields (Wildfire, Vine Lash, Cannonade, Volcalith: turns left) and Steelsurge (1 laid); 1 if any */
int colo_bridge_dynamax_conditions(int side, u32 turns[5])
{
    if (side < 0 || side > 1) return 0;
    int any = 0;
    for (int k = 0; k < 4; k++) any |= (turns[k] = g8.field[side][k]) != 0;
    any |= (turns[4] = g8.steelsurge[side]) != 0;
    return any;
}
/* the terrain on the field (G6_TERRAIN_*: 0 none, 1 electric, 2 grassy, 3 misty, 4 psychic) and its turns left */
u32 colo_bridge_terrain(u32* turns) { *turns = g6.terrain ? g6.terrain_turns : 0; return g6.terrain; }
/* the bridge's targets for a Max Move: one foe */
int colo_bridge_max_single(gptr out, u32 move, int as_if)
{
    if (!g8d_on() || !out || !move || g6_national(move & 0xFFFF) == N8_STRUGGLE) return 0;
    if (!g8d_active(out) && !as_if) return 0;
    return !g8d_status_move(move & 0xFFFF);
}
