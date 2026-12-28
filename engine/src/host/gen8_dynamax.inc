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
 *   Dynamaxed). A Pokemon with a Gigantamax form Gigantamaxes (always).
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
    gptr k_model;      /* the model k was worked out for, and its `body` row (g8d_look_follow) */
    const f32* k_body;
    gptr next_seq, next_model;   /* its model in another form that stands in its place already, not seen yet (colo_dynamax_replaced) */
    f32 next_k;
    u32 grow_t0, shrink_t0;   /* the step (g8_clock) its growth / its shrinking began */
    u8 cut_on, swap_pending;  /* its entrance plays (Sword's growth keys); its Gigantamax model is made as it hides */
    u8 cut_done;              /* its entrance's moments by the clock done: 1 shown, 2 the cry; its return's: 4 shown */
    u8 ret_on, ret_swap;      /* its return plays (Sword's shrinking keys); its own model to be made as it hides */
    u32 ret_t0;               /* the step its return began */
    gptr ret_model;           /* the giant model that shrinks in it */
    u32 cut_t0;               /* the step of the entrance's Sword frame 0 */
    u8 shrinking;
    u8 swapped;        /* its model is its Gigantamax look's (the add-on pack's form G8D_FORM) */
    u8 placed;         /* it stands where a giant stands (g8d_places) */
    gptr shrink_model;
    u8 down;           /* its faint (Sword's eg_down_ball) or its switch-out (eg_down_switch): 1 it stands a giant until XD's own
                        * faint / recall starts; 2 plays */
    u8 down_switch;    /* (1: its switch-out's, Sword's eg_down_switch: eg_down_ball's frames from 118 on) */
    u8 down_swap;      /* (it falls with its Gigantamax look: its own is made again as it shrinks) */
    u32 down_t0;       /* the step of eg_down_ball's frame 0 */
    gptr down_model;   /* the giant model that falls in it */
    u32 late_max;      /* (knocked out: its own most HP, put back when the change is over: g8d_late_hp) */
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
/* a Mega Stone, an orb, Ultranecrozium Z or a Z-Crystal held (this port's rule: any Mega Stone or orb; Showdown's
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
 * One giant height for every Dynamaxed Pokemon, as Sword draws them (the absolute size is not in Sword's
 * scripts; every Gigantamax model is tagged one size), in joint height (the model's joints'
 * highest less lowest, idle, as port_src/megafx_core.inc measures a Pokemon): COLO_DYNAMAX_HEIGHT, default below. It
 * grows over G8D_GROW retraces as it Dynamaxes, and shrinks back over G8D_SHRINK as it ends (at once as it leaves). */
/* the look's clock: the steps (1/60 s) the game's particles take (GSparticle's pre-update -> colo_pbrfx_update ->
 * colo_dynamax_update), so that fast-forward plays it faster with the battle, as the battle's scripts */
static volatile u32 g8_clock;
static u32 g8d_now(void) { return g8_clock; }
static f32 g8d_cut_curve(const G8DMon* m, f32 f);
static f32 g8d_ret_curve(const G8DMon* m, f32 f);
static void g8d_look_follow(G8DMon* m, gptr model);
static void g8d_cut_clock(void);
static void dxh_update(u32 steps);
static void mvf_step(void);                /* (host/move_fell.inc) */
static void mvflinch_step(void);           /* (host/move_motion.inc) */
static void g8d_places(int fresh);
static void g8p_next_view(void);
static struct { gptr model; f32 low; } g8d_down_by[SLOTS];   /* (how far each giant's drawing is let down: colo_dynamax_let_down) */
void colo_dynamax_update(u32 steps) { g8_clock += steps; cry_soon_step(); g8d_cut_clock(); g8d_places(0); dxh_update(steps); mvf_step(); mvflinch_step(); }
/* a look's idle body in its own units, from its feet, and what its giant is like: the `body` rows of the scale table
 * (host/xd/pokemonscale.c has the same list) */
enum { BODY_K, BODY_BOTTOM, BODY_TOP, BODY_FRONT, BODY_BACK, BODY_LEFT, BODY_RIGHT, BODY_LOWEST, BODY_JOINT, BODY_HOVER, BODY_CM,
       BODY_CLOUD_JOINT, BODY_CLOUD_X, BODY_CLOUD_Y, BODY_CLOUD_Z, BODY_CLOUD_R };
#if COLO_XD
extern f32 colo_model_joint_height(void* model);   /* port_src/xd/megafx.c */
extern const f32* colo_model_body(gptr model);               /* host/xd/pokemonscale.c: by the model, by species and form */
extern const f32* colo_look_body(u32 species, u32 form);     /* (the packs' number of the species: colo_body_species) */
extern u32 colo_body_species(const f32* body);
extern int colo_model_lowest(gptr model, f32* y);            /* the lowest joint that carries a part of it, as last drawn */
extern int colo_model_joint(gptr model, int number, f32* m); /* a joint by its number, 3 x 4 by rows, as last drawn */
extern f32 colo_scale_own(gptr model), colo_scale_factor(gptr model);
#else
static const f32* colo_model_body(gptr model) { (void)model; return 0; }
static const f32* colo_look_body(u32 species, u32 form) { (void)species; (void)form; return 0; }
static u32 colo_body_species(const f32* body) { (void)body; return 0; }
static int colo_model_lowest(gptr model, f32* y) { (void)model; (void)y; return 0; }
static int colo_model_joint(gptr model, int number, f32* m) { (void)model; (void)number; (void)m; return 0; }
static f32 colo_scale_own(gptr model) { (void)model; return 1.0f; }
static f32 colo_scale_factor(gptr model) { (void)model; return 1.0f; }
#endif
extern f32 colo_model_size(gptr model), colo_model_own_size(gptr model);   /* host/pokemonsize.c */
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
    /* (eg_down_switch, the same keys by the frame at which each ends: 0.95 of the giant at 24, 0.37 of it (its own size) at 44, 0.38 at 50, 0.36 at
     * 79, then the collapse. It was its own size at 24 already, in open view: the light, over all of it from about 28, came to a small one) */
    static const Key sw[] = { { 0, 1.0f, 0 }, { 24, 0.95f, 0 }, { 44, 1.0f, 1 }, { 50, 0.38f / 0.37f, 1 }, { 79, 1.0f, 1 } };
    const Key* key = m->down_switch ? sw : ball;
    const u32 n = 5u;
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
        if (m->on && mine != model && m->next_model == model) return m->next_k;
        if (mine != model) continue;
        if (m->on && !m->cut_on && m->k_model != model) g8d_look_follow(m, model);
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
        if (m->on && mine != model && m->next_model == model) return 1.0f;
        if (mine != model || m->k <= 1.001f) continue;
        const f32 now = colo_dynamax_model_scale(model) - 1.0f;   /* (first: it may give it another k) */
        f32 w = now / (m->k - 1.0f);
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
    for (int i = 0; i < SLOTS; i++) if (g8d_down_by[i].model == model) { g8d_down_by[i].model = 0; g8d_down_by[i].low = 0.0f; }
    for (int i = 0; i < SLOTS; i++) if (g8.b[i].k_model == model) g8.b[i].k_model = 0;   /* (the next one may be made at the same address) */
    for (int i = 0; i < SLOTS; i++) if (g8.b[i].next_model == model) g8.b[i].next_model = g8.b[i].next_seq = 0;
    for (int i = 0; i < SLOTS; i++) if (g8.b[i].shrinking && g8.b[i].shrink_model == model) g8.b[i].shrinking = 0;
    for (int i = 0; i < SLOTS; i++) if (g8.b[i].ret_on && g8.b[i].ret_model == model) g8.b[i].ret_model = 0;
    for (int i = 0; i < SLOTS; i++) if (g8.b[i].down && g8.b[i].down_model == model) { g8.b[i].down_model = 0; g8.b[i].down = 0; }
}
/* how many times larger it is drawn as a giant: its look's own number in the scale table (`body` rows: about 100 high for
 * COLO_DYNAMAX_HEIGHT=100, taller or lower as Sword's giant of it is, long and wide ones within what the field holds; the
 * Gigantamax looks too). Without a row, as before: a Gigantamax look by one factor for all (their idle heights 9.6 to
 * 32.3 units, median 22.9), any other model to that height (its joints' height: about 0.85 of its whole height) */
enum { G8D_FORM = 112 };
#define G8D_LEAST 1.05f
#define G8D_MOST 130.0f   /* (the newest models are true to size: Joltik is 1 unit tall, Cosmoem .9: 83 and 97 times) */
static f32 g8d_within(f32 k) { return k < G8D_LEAST ? G8D_LEAST : k > G8D_MOST ? G8D_MOST : k; }
#define G8P_NEAR 72.0f
#define G8P_AHEAD 14.0f   /* (between its front and the field's middle: g8d_places) */
#if COLO_XD
#include "gen8_dmxwalls.inc"
extern u16 fightFloor_GetFightFloorDataId(gptr floor), fightFloor_GetFightSideFightOutPokemonSideMax(gptr floor);
/* the walls round the field where they are near enough to matter: units from the middle, every 10 degrees (from +x over +z), 255 for
 * none within that. 0: a wide arena */
static const u8* g8d_room_roof(f32* roof)
{
    const u32 row = fightFloor_GetFightFloorDataId(0);
    for (u32 i = 0; i < sizeof g8d_walls / sizeof g8d_walls[0]; i++) if (g8d_walls[i].row == row) { *roof = g8d_walls[i].roof; return g8d_walls[i].at; }
    *roof = 0.0f;
    return 0;
}
static const u8* g8d_room(void) { f32 roof; return g8d_room_roof(&roof); }
/* how far a giant standing at (x, z) reaches through them (under 0: how much room is left): its outline from above taken as an
 * ellipse; its front is to the middle, its left at +z when it stands at -x */
static f32 g8d_past(const u8* room, const f32* b, f32 k, f32 x, f32 z)
{
    const f32 plus = k * b[x < 0.0f ? BODY_LEFT : BODY_RIGHT], minus = k * b[x < 0.0f ? BODY_RIGHT : BODY_LEFT];
    const f32 half = 0.5f * k * (b[BODY_FRONT] + b[BODY_BACK]), wide = 0.5f * (plus + minus), back = 0.5f * k * (b[BODY_BACK] - b[BODY_FRONT]);
    f32 most = -255.0f;
    x += x < 0.0f ? -back : back;
    z += 0.5f * (plus - minus);
    for (int i = 0; i < 24; i++) {
        const f32 a = 0.26179939f * (f32)i, px = x + half * cosf(a), pz = z + wide * sinf(a);
        const u32 at = room[(u32)(atan2f(pz, px) * 5.7295780f + 36.5f) % 36];
        const f32 d = sqrtf(px * px + pz * pz) - (f32)at;
        if (at < 255 && d > most) most = d;
    }
    return most;
}
/* how far from the middle it stands: Sword's place, farther back with a long front, nearer than either where a wall is in its
 * way; *past: how far it is through one there */
static f32 g8d_stand(const u8* room, const f32* b, f32 k, f32 least, int mirrored, f32 z, f32* past)
{
    const f32 front = b[BODY_FRONT] * k + G8P_AHEAD, near = G8P_NEAR * g8d_target_height() / 100.0f;
    f32 d = near > front ? near : front, p = -255.0f;
    if (d < least) d = least;
    for (int n = 0; room; n++) {
        p = g8d_past(room, b, k, mirrored ? -d : d, z);
        if (p <= -2.0f || d <= front || n == 12) break;
        d = d - p - 2.0f > front ? d - p - 2.0f : front;
    }
    if (past) *past = p;
    return d;
}
/* XD's places in doubles are beside the field's middle line, nearer to a small room's walls. There a giant comes nearer to that line, by
 * quarters and no more than it must, while a partner 24 across still finds a place beside it (g8d_places moves that one out to the
 * side). Returns its distance from the line; *past: how far it is through a wall there */
#define G8P_ASIDE 6.0f
static const f32 g8d_partner[7] = { 1.0f, 0.0f, 24.0f, 12.0f, 12.0f, 12.0f, 12.0f };   /* (a body's row: BODY_K ...) */
static f32 g8d_lane(const u8* room, const f32* b, f32 k, f32 least, int mirrored, f32 z, f32* past)
{
    const f32 side = z < 0.0f ? -1.0f : 1.0f, need = k * b[(side < 0.0f) == mirrored ? BODY_LEFT : BODY_RIGHT] + 12.0f + G8P_ASIDE;
    f32 best = 255.0f, lane = z;
    for (int i = 0; i < 5 && best > 0.0f; i++) {
        const f32 at = z * (1.0f - 0.25f * (f32)i), other = at - side * need;
        f32 p;
        g8d_stand(room, b, k, least, mirrored, at, &p);
        if (i && side * other < -side * z) {
            const f32 q = g8d_past(room, g8d_partner, 1.0f, mirrored ? -56.0f : 56.0f, other);
            if (q > p) p = q;
        }
        if (p < best) { best = p; lane = at; }
    }
    if (past) *past = best;
    return lane;
}
/* in a small room it has to fit between the middle and the walls behind and beside it, on either side of the field: down to .6 of
 * its size (.85 for one that is a giant by itself: it stays larger than in a normal battle), and under the roof where that hangs lower
 * than a giant is high (the Treasure Eatery: its head was in the cloth) */
static f32 g8d_room_k(const f32* b, f32 k)
{
    static struct { const f32* b; const u8* room; f32 k, f; int two; } was[8];   /* (asked for many times a picture) */
    static u32 turn;
    f32 roof;
    const u8* room = g8d_room_roof(&roof);
    if (!room) return k;
    const int two = fightFloor_GetFightSideFightOutPokemonSideMax(0) > 1;
    for (int i = 0; i < 8; i++) if (was[i].b == b && was[i].room == room && was[i].k == k && was[i].two == two) return k * was[i].f;
    const f32 least = roof > 0.0f ? fmaxf(0.6f, 1.15f / b[BODY_K]) : b[BODY_K] < 2.4f ? 0.85f : 0.6f;
    f32 f = 1.0f;
    for (; f > least; f -= 0.05f) {
        f32 most = -255.0f;
        if (roof > 0.0f && b[BODY_HOVER] + (b[BODY_TOP] - b[BODY_BOTTOM]) * k * f > roof) continue;
        for (int i = 0; i < (two ? 4 : 2); i++) {
            f32 past;
            if (two) g8d_lane(room, b, k * f, 0.0f, i & 1, i < 2 ? -54.0f : 54.0f, &past);   /* (54: XD's places in doubles) */
            else g8d_stand(room, b, k * f, 0.0f, i & 1, 0.0f, &past);
            if (past > most) most = past;
        }
        if (most <= 0.0f) break;
    }
    if (f < least) f = least;
    was[turn].b = b; was[turn].room = room; was[turn].k = k; was[turn].two = two; was[turn].f = f; turn = (turn + 1) % 8;
    return k * f;
}
#else
static f32 g8d_room_k(const f32* b, f32 k) { (void)b; return k; }
#endif
static f32 g8d_body_k(const f32* b) { return g8d_within(g8d_room_k(b, b[BODY_K] * g8d_target_height() / 100.0f)); }
static f32 g8d_giant_k(G8DMon* m)
{
    m->k = 1.0f; m->grow_t0 = g8d_now(); m->shrinking = 0;   /* (measured at its own size) */
    gptr model = g8d_model_of(m->out);
    m->k_model = model; m->k_body = model ? colo_model_body(model) : 0; m->next_seq = m->next_model = 0;
#if COLO_XD
    f32 h = model ? colo_model_joint_height(G(model)) : 0.0f;
#else
    f32 h = 0.0f;
#endif
    m->h = h;
    const f32* b = model ? colo_model_body(model) : 0;
    if (b) m->h = 0.85f * (b[BODY_TOP] - b[BODY_BOTTOM]);   /* (its body's true height, in joints: m->h * m->k is what stands there) */
    G8D_LOG("gen8: dynamax: model %08x joint height %.2f%s\n", model, (double)m->h, b ? " (its body's row)" : "");
    if (b) return g8d_body_k(b);
    if (m->swapped) return g8d_target_height() / 22.9f;
    return h > 0.5f ? g8d_target_height() * 0.85f / h : 3.0f;
}
/* a giant whose model has been made again in another form: Mimikyu's cloth torn, Aegislash's blade, Wishiwashi's school scattered, Zygarde
 * whole. Sword draws two poses of one body by one measure (Mimikyu 39.0 and 39.0 times its own size, Cramorant 23.6 and 23.6, Aegislash
 * 20.8 and 20.1): so the factor goes with Sword's two, and the giant does not swell or shrink as it changes. Another body is another
 * giant (Wishiwashi alone 97, its school 6) and so is one Sword has no giant of, and a Zoroark found out: its own row's */
static f32 g8d_look_k(const G8DMon* m, const f32* b)
{
    const f32* was = m->k_body;
    if (was && was[BODY_CM] >= 1.0f && b[BODY_CM] >= 1.0f) {
        const f32 r = b[BODY_CM] / (b[BODY_TOP] - b[BODY_BOTTOM]) * (was[BODY_TOP] - was[BODY_BOTTOM]) / was[BODY_CM];
        if (r > 0.7f && r < 1.4f && colo_body_species(was) == colo_body_species(b)) return g8d_within(m->k * r);
    }
    return g8d_body_k(b);
}
static void g8d_look_follow(G8DMon* m, gptr model)
{
    const f32* b = colo_model_body(model);
    const f32 before = m->k;
    m->k_model = model; m->next_seq = m->next_model = 0;
    if (!b || b == m->k_body) return;
    m->k = g8d_look_k(m, b); m->k_body = b; m->h = 0.85f * (b[BODY_TOP] - b[BODY_BOTTOM]);
    G8D_LOG("gen8: dynamax: %08x shows another look (model %08x): drawn %.2f times now, %.2f before\n", m->out, model, (double)m->k, (double)before);
}
#if COLO_XD
/* (game code's: battleGridReplacePokemon, patches/series-xd/920) `made` takes the place of `old` in the grid. In a form's change the old
 * model is still seen for .8 s then (host/xd/form_scene.c), and the light over the two is measured by both: so the new one is a giant and
 * stands as one from here on, not only when it is shown */
void colo_dynamax_replaced(gptr old, gptr made)
{
    extern gptr fightOutPokemon_GetSequencePtr(gptr out);
    const gptr model = made && rd32(made + 8) == 1 ? rd32(made + 0x94) : 0;
    const f32* b = g8_giants && model ? colo_model_body(model) : 0;
    for (int i = 0; b && i < SLOTS; i++) {
        G8DMon* m = &g8.b[i];
        if (!m->on || m->cut_on || !m->out || fightOutPokemon_GetSequencePtr(m->out) != old) continue;
        m->next_seq = made; m->next_model = model; m->next_k = b == m->k_body ? m->k : g8d_look_k(m, b);
    }
}
#endif
/* the factor of a model as a giant: the one it is drawn by, for a giant that is out; else its row's */
static f32 g8d_k_of(gptr model, const f32* b)
{
    for (int i = 0; model && i < SLOTS; i++) {
        const G8DMon* m = &g8.b[i];
        if (m->k_model == model && m->k > 1.0f && (m->on || m->ret_on || m->down || m->shrinking)) return m->k;
        if (m->next_model == model && m->on) return m->next_k;
    }
    return g8d_body_k(b);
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
    const f32 k = g8d_within(g8d_giant_k(m));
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
/* a model of a Pokemon that is, becomes or has just been a giant (from its Dynamax to the end of its return or faint) */
int colo_dynamax_model_is(gptr model)
{
    if (!g8_giants || !model) return 0;
    for (int i = 0; i < SLOTS; i++) {
        const G8DMon* m = &g8.b[i];
        if (!m->on && !m->shrinking && !m->ret_on && !m->down) continue;
        if ((m->down && m->down_model == model) || (m->shrinking && m->shrink_model == model) || (m->ret_on && m->ret_model == model)
                || g8d_model_of(m->out) == model) return 1;
    }
    return 0;
}

/* ---- the gap under a giant that floats ----
 * Larger by its factor a Pokemon that hangs 2 units over the floor hangs 65 over it. Sword's giants do not: the config of each
 * (archive/gpokemon) lets it down. So the drawing alone is let down (the model's root joint, in modelUpdateTransform:
 * patches/series-xd/920-xd-dynamax-body.patch; shadows and all that asks the joints follow, the battle's own place does not
 * change), to the gap its `body` row has for a giant, by how far it is grown. Where a motion takes the body lower than it hangs
 * at rest it is let down that much less, so that nothing goes into the floor. The body is its lowest joint; one that beats its
 * wings in its idle motion has a joint of its trunk in its row instead (LOWEST: 1000 + its number, JOINT how low it may come),
 * or every beat would throw the giant up. */
f32 colo_dynamax_lower(gptr model)   /* (as last drawn) */
{
    for (int i = 0; model && g8_giants && i < SLOTS; i++) if (g8d_down_by[i].model == model) return g8d_down_by[i].low;
    return 0.0f;
}
/* how much larger than its own units a model is drawn at a growth of w (0 its own size, 1 a full giant; under 0: as it is now) */
static f32 g8d_drawn(gptr model, f32 w, f32 k)
{
    const f32 given = rdf32(model + 0x34);
    if (w < 0.0f) return given * colo_model_size(model) * colo_scale_factor(model);
    const f32 p = colo_model_own_size(model), f = colo_scale_own(model);
    return given * (p + (1.0f - p) * w) * (f + (1.0f - f) * w) * (1.0f + (k - 1.0f) * w);
}
static f32 g8d_gap(const f32* b, f32 w, f32 own)   /* (its gap at a growth of w) */
{
    const f32 at_rest = own * b[BODY_BOTTOM];
    return at_rest + (b[BODY_HOVER] * g8d_target_height() / 100.0f - at_rest) * w;
}
f32 colo_dynamax_let_down(gptr model)
{
    if (!g8_giants || !model) return 0.0f;
    const f32 w = colo_dynamax_giant_weight(model);
    const f32* b = w > 0.0f ? colo_model_body(model) : 0;
    int at = -1;
    for (int i = 0; i < SLOTS; i++) if (g8d_down_by[i].model == model) at = i;
    if (!b) { if (at >= 0) g8d_down_by[at].model = 0; return 0.0f; }
    const f32 s = g8d_drawn(model, -1.0f, 0.0f);
    f32 low = s * b[BODY_BOTTOM] - g8d_gap(b, w, g8d_drawn(model, 0.0f, 1.0f));
    if (low > -0.2f && low < 0.2f) low = 0.0f;
    if (low > 0.0f && b[BODY_JOINT] > -0.1f * (b[BODY_TOP] - b[BODY_BOTTOM])) {
        f32 y = 0.0f, j[12];
        const int trunk = b[BODY_LOWEST] >= 1000.0f ? (int)b[BODY_LOWEST] - 1000 : -1;
        const int has = trunk >= 0 ? colo_model_joint(model, trunk, j) : colo_model_lowest(model, &y);
        if (trunk >= 0 && has) y = j[7];
        if (has) {   /* (its lowest point in the picture before, without the letting down) */
            const f32 room = y - rdf32(model + 0x1C) + (at >= 0 ? g8d_down_by[at].low : 0.0f) - s * b[BODY_JOINT] - 0.5f;
            if (room < low) low = room > 0.0f ? room : 0.0f;
        }
    }
    for (int i = 0; at < 0 && i < SLOTS; i++) if (!g8d_down_by[i].model) at = i;
    if (at < 0) at = 0;
    g8d_down_by[at].model = model; g8d_down_by[at].low = low;
    return low;
}
/* the idle body of a battler in the world's units from its feet, as it is drawn now: bottom, top, front, back, left, right;
 * 1 if its look has a row */
static int g8d_box(gptr model, f32 w, f32* out)
{
    const f32* b = model ? colo_model_body(model) : 0;
    if (!b) return 0;
    const f32 k = g8d_k_of(model, b), s = g8d_drawn(model, w, k);
    const f32 low = w < 0.0f ? colo_dynamax_lower(model) : s * b[BODY_BOTTOM] - g8d_gap(b, w, g8d_drawn(model, 0.0f, 1.0f));
    for (int i = 0; i < 6; i++) out[i] = b[BODY_BOTTOM + i] * s - (i < 2 ? low : 0.0f);
    return 1;
}
int colo_dynamax_box(gptr model, f32* out) { return g8d_box(model, -1.0f, out); }
/* (game code's: modelShadowRender) a giant's shadow: the middle of its body in the world and how far it reaches from there, with
 * room for its motions; 0: no giant */
static int mvpose_shade(gptr model, f32 out[4]);   /* (host/move_motion.inc) or of one that a move has taken away from its place */
int colo_dynamax_shadow(gptr model, gptr out)
{
    f32 b[6];
    if (mvpose_shade(model, b)) {
        for (int i = 0; i < 4; i++) wrf32(out + 4 * i, b[i]);
        return 1;
    }
    if (!g8_giants || !model || colo_dynamax_giant_weight(model) <= 0.0f || !g8d_box(model, -1.0f, b)) return 0;
    const f32 yaw = rdf32(model + 0x28), sn = sinf(yaw), cs = cosf(yaw), ahead = 0.5f * (b[2] - b[3]), side = 0.5f * (b[5] - b[4]);
    const f32 high = b[1] - b[0], length = b[2] + b[3], width = b[4] + b[5];
    wrf32(out, rdf32(model + 0x18) + cs * side + sn * ahead);
    wrf32(out + 4, rdf32(model + 0x1C) + 0.5f * (b[0] + b[1]));
    wrf32(out + 8, rdf32(model + 0x20) + cs * ahead - sn * side);
    wrf32(out + 12, 0.6f * sqrtf(high * high + length * length + width * width));
    return 1;
}
int colo_dynamax_box_full(gptr model, f32* out) { return g8d_box(model, 1.0f, out); }   /* (as a full giant, whatever it is now) */
/* one centimetre of Sword's scripts at this giant, in the world's units: what stands here / what Sword's giant of it is */
f32 colo_dynamax_cm(gptr model)
{
    const f32* b = model ? colo_model_body(model) : 0;
    if (!b || b[BODY_CM] < 1.0f) return g8d_target_height() / 2300.0f;
    return g8d_k_of(model, b) * (b[BODY_TOP] - b[BODY_BOTTOM]) / b[BODY_CM];
}

#include "gen8_dmxcloud.inc"   /* (the red clouds over a giant) */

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
    for (int i = 0; i < SLOTS; i++)   /* (made again in the middle of its faint: the new one falls on, before the old one's end is heard of) */
        if (g8.b[i].down && g8.b[i].out == out && g8.b[i].down_model == rd32(old + 0x94)) g8.b[i].down_model = rd32(made + 0x94);
    g8d_places(1);
    Sequence_Free(old);
    Sequence_SetVisibility(made, 1);
    G8D_LOG("gen8: dynamax: %08x's model made again (%08x for %08x)\n", out, made, old);
    return 1;
#else
    (void)out; return 0;
#endif
}

/* ---- the sounds: Sword's own mixes of each Dynamax script (in
 * the file COLO_DYNAMAX_FX), played through the game's own mixer as a sound effect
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
/* the cry under these sounds: louder (COLO_DYNAMAX_CRY_GAIN) */
static volatile u32 g8s_cry_gain;
u32 colo_dynamax_cry_gain(void) { return g8s_cry_gain; }

/* ---- the entrance: Sword's eg_ball01 from frame 400 (the trainer's throw before it is not in this game): the
 * Pokemon goes small and out of sight (440), shows at a hundredth of its giant size (502) and grows on Sword's own
 * keys to its giant size (522-680, eg_ball01's poke_scale, land 123), roars (the cry at 736: a
 * guess, the script has no cry command) and the battle goes on at 880. The camera on it (the Mega Evolution's shot,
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
 * it, so the far giant shot stays (a guess: Sword's eg_ball01 cameras are not played) */
static int dxh_playing_entrance(G8DMon* m);
static f32 dxh_env(const char* name, f32 def);
static int dxh_start(G8DMon* m, const char* key, int mode, gptr tgt);
static void dc_result(gptr target, G8DMon* by);      /* (host/gen8_dmxcam.inc: after a Max Move the one it was aimed at is shown) */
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
static int dxh_playing_move(G8DMon* m);
static gptr g8d_maxwait_pc;
#if COLO_XD
static void mvhit_big(void);        /* (host/move_hits.inc) */
#endif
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
#if COLO_XD
            if (um) dc_result(fightTargetGetPtrAsNowFightType(0x12, 0), um);
#endif
        }
        g8s_next_gain = dxh_env("COLO_DYNAMAX_MOVE_GAIN", 1000.0f) / 1000.0f;   /* (Sword's mix whole; XD's own sound under it muted) */
        g8s_play(key, side_of_out(gd.user) == 0 ? 0 : 1, 0, 100000, 20);
#if COLO_XD
        mvhit_big();
#endif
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
        m->placed = 1; g8d_places(0);   /* (before its shots and its trainer are set about it) */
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
        colo_xd_mega_camera(0);   /* release XD's previous camera for the return */
        dxh_start(m, "return", 2, 0);
        break;
    case G8C_RHIDE:
        if (seq) Sequence_SetVisibility(seq, 0);
        m->placed = 0;                 /* (at XD's place again; its trainer, whom the giant stood in, seen again) */
        dxh_trainer_back(dxh_slot(m));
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
            m->down = 0; m->down_model = 0; m->placed = 0;
            dxh_trainer_back(dxh_slot(m));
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
            colo_cry_soon(p, 0);
            G8D_LOG("gen8: dynamax: cry at Sword frame %d, gain %u/1000\n", f, g8s_cry_gain);
        }
    }
#endif
}
#include "gen8_dmxfx.inc"
#include "moves_fx.inc"   /* (ordinary moves' Sword animations, mode 4) */
#include "common_fx.inc"  /* (the battle's common effects: stats, conditions, healing; mode 5) */
#include "xd/doll_scene.inc"  /* (a Pokemon behind its Substitute's doll does its moves itself) */

/* ---- where a giant stands ----
 * XD stands its Pokemon 35 to 96 units from the middle by their size class: 56 mostly, with giants up to 125 long before and behind
 * that place. Sword stands every giant 1,660 cm from the middle (battle/default_placement), behind its trainer, normal Pokemon 200 to
 * 250: at our 100 units for its median giant's 23 m, that is 72 units. So a giant stands at least there, farther back where its body
 * reaches more than that less G8P_AHEAD to the front (so none reaches over the middle, whoever stands opposite), and beside
 * another Pokemon of its side (doubles) as far out sideways as the two bodies need. It is there from the first picture of its entrance;
 * back at XD's place once it is out of sight in its return, and with its size as it shrinks in its faint or goes back to its ball.
 * It is the battle's own place (Sequence_SetPosition), so moves, effects and cameras follow. battleGridUpdate puts everyone at
 * XD's places again and calls this after it (patches/series-xd/920-xd-dynamax-body.patch); in between it is looked at each step, and a
 * Pokemon that a move's motion has taken away is left alone until it is back. */
#if COLO_XD
#define G8P_ASIDE_MOST 70.0f
extern f32 battleGridGetDistance(u32 pokemon);
typedef struct { gptr seq, model; G8DMon* m; int mirrored, still; f32 x, z, w, k, ahead, lane, in, px, pz; const f32* b; } G8Stand;   /* (px, pz: where it stands) */
static struct { gptr seq; f32 at[3], front; } g8p[SLOTS], g8t[4];     /* (front, a trainer: Sword's place for them before their giant) */
static int g8p_near(const f32* p, const f32* q) { return fabsf(p[0] - q[0]) < 0.02f && fabsf(p[2] - q[2]) < 0.02f; }
static int g8p_stands(G8Stand* out)
{
    const f32 d = battleGridGetDistance(1) / 40.0f;   /* (battleGridUpdate's scale for the largest size class out) */
    int n = 0;
    for (int r = 0; r < 4; r++) {
        const gptr row = 0x80478170u + 16 * r;        /* gBattleGrid: {trainer, Pokemon x2, u16 count, u8 at -x, s8 depth} */
        if (!rd32(row)) continue;
        for (int j = 0; j < 2; j++) {
            const gptr seq = rd32(row + 4 + 4 * j);
            if (!seq || rd32(seq + 8) != 1) continue;
            G8Stand* q = &out[n++];
            memset(q, 0, sizeof *q);
            q->seq = seq; q->model = rd32(seq + 0x94); q->mirrored = rd8(row + 14) != 0; q->k = 1.0f;
            q->x = q->mirrored ? -40.0f * d : 40.0f * d;
            q->z = -30.0f * d * (f32)(s8)rd8(row + 15);
            if (rd16(row + 12) == 2) q->z += (j == 0) == q->mirrored ? -30.0f * d : 30.0f * d;
            q->b = q->model ? colo_model_body(q->model) : 0;
            for (int i = 0; i < SLOTS; i++) {
                G8DMon* m = &g8.b[i];
                if (!m->out || !m->placed || !(m->on || m->ret_on || m->down || m->shrinking)) continue;
                const int next = m->on && m->next_seq == seq;   /* (a form's change: the new model stands there already) */
                if (!next && fightOutPokemon_GetSequencePtr(m->out) != seq) continue;
                q->m = m;
                const f32* g = m->on && m->swap_pending && q->b ? colo_look_body(colo_body_species(q->b), G8D_FORM) : 0;
                if (g) q->b = g;   /* (its Gigantamax model comes: its place is for that one) */
                else if (m->on && !m->cut_on && !next && q->model && m->k_model != q->model) g8d_look_follow(m, q->model);
                q->k = g ? g8d_body_k(g) : q->b ? g8d_k_of(q->model, q->b) : m->k;
                q->w = (m->on && (m->cut_on || g8d_cut_enabled())) || m->ret_on ? 1.0f : colo_dynamax_giant_weight(q->model);
            }
        }
    }
    return n;
}
/* how far a body reaches sideways, toward +z (dir 1) or -z: it faces the middle, so on the side at -x its left is at +z */
static f32 g8p_reach(const G8Stand* q, int dir)
{
    if (!q->b) return q->w > 0.0f ? 40.0f * q->w : 8.0f;
    const f32 s = q->w > 0.0f ? 1.0f + (q->k - 1.0f) * q->w : q->model ? g8d_drawn(q->model, 0.0f, 1.0f) : 1.0f;
    return q->b[(dir > 0) == q->mirrored ? BODY_LEFT : BODY_RIGHT] * s;
}
/* ... and its trainer. XD stands them 57 to 156 units from the middle, behind their Pokemon: inside a long giant. Sword stands every trainer
 * 580 cm from the middle (25 units here): behind a Pokemon of normal size (200 to 250), but before their giant, which they have thrown over their
 * shoulder. Its battles of two have no giant beside a normal one; ours do, and there the trainer stood before both of them. A Pokemon stands before its
 * trainer, a giant too: they stay at XD's place, farther back where a giant of their side reaches into it, or beside it, where the
 * arena has the room; without any they are out of sight as long as it stands (dxh_trainer_stand_aside). The entrance's own scene is as in Sword.
 * COLO_DYNAMAX_TRAINER=front: before the giant all the time. */
#define G8P_TRAINER 25.0f
enum { G8P_BEHIND = 150 };        /* (units from the middle: XD's own farthest place for one is 156) */
/* does a trainer at (x, z), x counted from the middle to their own side, stand in this giant's body? Its outline as in g8d_past */
static int g8p_inside(const G8Stand* q, f32 x, f32 z, f32 more, f32* back, f32* wide)
{
    const f32 k = q->b ? q->k : 1.0f, front = q->b ? q->b[BODY_FRONT] * k : 50.0f, behind = q->b ? q->b[BODY_BACK] * k : 40.0f;
    const f32 plus = g8p_reach(q, 1), minus = g8p_reach(q, -1);
    const f32 a = 0.5f * (front + behind) + more, c = 0.5f * (plus + minus) + more, cx = q->px + 0.5f * (behind - front), cz = q->pz + 0.5f * (plus - minus);
    const f32 dx = (x - cx) / a, dz = (z - cz) / c;
    *back = dz * dz < 1.0f ? cx + a * sqrtf(1.0f - dz * dz) : x;       /* (just behind it on this line, and just beside it at this depth) */
    *wide = dx * dx < 1.0f ? c * sqrtf(1.0f - dx * dx) : 0.0f;
    return dx * dx + dz * dz < 1.0f;
}
/* room for a trainer there: no wall of a small arena, no giant of their own side */
static int g8p_free(const u8* room, const G8Stand* all, int n, int mirrored, f32 x, f32 z)
{
    f32 back, wide;
    if (x > (f32)G8P_BEHIND) return 0;
    if (room && g8d_past(room, g8d_partner, 5.0f / 12.0f, mirrored ? -x : x, z) > -1.0f) return 0;
    for (int j = 0; j < n; j++) if (all[j].mirrored == mirrored && all[j].w >= 0.5f && g8p_inside(&all[j], x, z, 4.0f, &back, &wide)) return 0;
    return 1;
}
/* the trainer's place behind (or beside) them all; 0: there is none */
static int g8p_behind(const u8* room, const G8Stand* all, int n, int mirrored, f32 far, f32* x, f32* z)
{
    if (g8p_free(room, all, n, mirrored, far, *z)) { *x = far; return 1; }
    for (int j = 0; j < n; j++) {
        const G8Stand* q = &all[j];
        if (q->mirrored != mirrored || q->w < 0.5f) continue;
        f32 back, wide;
        g8p_inside(q, far, *z, 5.0f, &back, &wide);
        back = fmaxf(back, far);
        if (g8p_free(room, all, n, mirrored, back, *z)) { *x = back; return 1; }
        const f32 mid = q->pz + 0.5f * (g8p_reach(q, 1) - g8p_reach(q, -1)), first = *z >= mid ? 1.0f : -1.0f;
        for (int t = 0; t < 2; t++) {
            const f32 to = mid + (t ? -first : first) * (wide + 1.0f);
            if (g8p_free(room, all, n, mirrored, far, to)) { *x = far; *z = to; return 1; }
        }
    }
    return 0;
}
/* Sword's place for the trainer of a giant that is out: the shots and effects of a Max Move and of the return count from there */
static void g8d_trainer_front(gptr seq, f32* p)
{
    for (int r = 0; r < 4; r++) if (g8t[r].seq == seq && g8t[r].front > 0.0f) p[0] = p[0] < 0.0f ? -g8t[r].front : g8t[r].front;
}
/* One whose partner is gone (it fainted, it was called back) goes to the middle with the battle's next view, not at once: the last one is still
 * seen for some pictures, and a giant that went stood right before its lens. COLO_DYNAMAX_PLACE_WAIT=0: at once */
enum { G8P_WAITS = 300 };   /* (steps at most) */
static struct { int there; u32 from; } g8p_side[2];
static u8 g8p_wait[2];      /* the side at +x, at -x */
static void g8p_look(int fresh)
{
    static int on = -1;
    if (on < 0) on = !dmh_off("COLO_DYNAMAX_PLACE_WAIT");
    for (int s = 0; s < 2; s++) {
        int there = 0;
        for (int r = 0; r < 4; r++) {
            const gptr row = 0x80478170u + 16 * r;
            if (rd32(row) && (rd8(row + 14) != 0) == s) there += rd16(row + 12);
        }
        if (fresh || there > g8p_side[s].there || !there) g8p_side[s].from = 0;
        else if (on && there < g8p_side[s].there) g8p_side[s].from = g8d_now() | 1u;
        g8p_side[s].there = there;
        g8p_wait[s] = g8p_side[s].from && g8d_now() - g8p_side[s].from + 1u < G8P_WAITS;
    }
}
static void g8p_next_view(void)     /* (a shot of the battle's camera begins, or a scene with its own) */
{
    if (!g8p_side[0].from && !g8p_side[1].from) return;
    G8D_LOG("gen8: dynamax: the next view at step %u, %u after the one beside it was gone\n", g8d_now(), g8d_now() - (g8p_side[0].from ? g8p_side[0].from : g8p_side[1].from));
    g8p_side[0].from = g8p_side[1].from = 0;
    g8d_places(0);
}
static void g8d_trainers(const G8Stand* all, int n, int fresh, gptr v)
{
    static int before = -1;
    if (before < 0) { const char* e = getenv("COLO_DYNAMAX_TRAINER"); before = e && *e == 'f'; }
    const u8* room = g8d_room();
    const f32 d = battleGridGetDistance(1) / 40.0f;
    for (int r = 0; r < 4; r++) {
        const gptr row = 0x80478170u + 16 * r, seq = rd32(row);
        if (!seq || rd32(seq + 8) != 1) { g8t[r].seq = 0; continue; }
        const int mirrored = rd8(row + 14) != 0;
        if (g8p_wait[mirrored]) continue;
        const f32 far = 65.0f * d, side = mirrored ? -1.0f : 1.0f;
        const f32 home[3] = { side * far, 0.0f, -30.0f * d * (f32)(s8)rd8(row + 15) - (rd16(row + 12) == 1 ? 12.5f * d : 0.0f) };
        f32 x = far, p[3];
        int giant = 0;
        for (int j = 0; j < n; j++) {
            if (all[j].mirrored != mirrored || all[j].w < 0.5f) continue;
            const f32 most = G8P_TRAINER * g8d_target_height() / 100.0f, near = all[j].ahead - 5.0f;
            giant = 1;
            if (x > most) x = most;
            if (x > near) x = near < 8.0f ? 8.0f : near;
        }
        if (!giant && !g8t[r].seq) continue;
        Sequence_GetPosition(seq, v);
        for (int k = 0; k < 3; k++) p[k] = rdf32(v + 4 * k);
        if (!g8p_near(p, home) && !(g8t[r].seq == seq && g8p_near(p, g8t[r].at))) continue;   /* (the entrance or the return has the trainer in its shots) */
        const f32 front = x;
        f32 z = home[2];
        const int clear = !giant || before || g8p_behind(room, all, n, mirrored, far, &x, &z);
        if (!clear) x = far;
        const f32 at[3] = { giant ? side * x : home[0], p[1], z };
        if (!g8p_near(p, at)) {
            for (int k = 0; k < 3; k++) wrf32(v + 4 * k, at[k]);
            Sequence_SetPosition(seq, v);
            if (!fresh) G8D_LOG("gen8: dynamax: trainer %08x stands at (%.1f %.1f)%s\n", seq, (double)at[0], (double)at[2], !giant ? " again" : before ? " in front of its giant" : clear ? " behind its Pokemon" : ": no room behind its giant, out of sight");
        }
        g8t[r].seq = giant ? seq : 0; g8t[r].front = giant && !before ? front : 0.0f;
        for (int k = 0; k < 3; k++) g8t[r].at[k] = at[k];
        for (int i = 0; giant && clear && i < SLOTS; i++) if (dxt[i].seq == seq && dxt[i].hidden && !dxt[i].moved) dxh_trainer_back(i);   /* (clear of it: the trainer can be seen) */
    }
}
static void g8d_places(int fresh)
{
    static gptr v;
    int held = 0;
    g8p_look(fresh);
    for (int i = 0; i < SLOTS; i++) held |= g8p[i].seq != 0;
    for (int i = 0; i < 4; i++) held |= g8t[i].seq != 0;
    if (!g8_giants && !held) return;
    G8Stand all[8];
    const u8* room = g8d_room();
    const int n = g8p_stands(all);
    for (int i = 0; i < SLOTS; i++) {   /* (one that is not out any more) */
        int out = 0;
        for (int j = 0; j < n; j++) out |= all[j].seq == g8p[i].seq;
        if (!out) g8p[i].seq = 0;
    }
    if (!v) v = colo_low_alloc(16);
    if (!v) return;
    for (int i = 0; room && i < n; i++) {   /* (a small room, doubles: g8d_lane) */
        G8Stand* q = &all[i];
        if (q->w <= 0.0f || !q->b || q->z == 0.0f) continue;
        int two = 0;
        for (int j = 0; j < n; j++) two |= j != i && all[j].mirrored == q->mirrored && all[j].w > 0.0f;
        if (two) continue;   /* (two giants on one side: each keeps its own half) */
        q->lane = (g8d_lane(room, q->b, q->k, fabsf(q->x), q->mirrored, q->z, 0) - q->z) * q->w;
        for (int j = 0; j < n; j++) {
            G8Stand* o = &all[j];
            if (j == i || o->mirrored != q->mirrored) continue;
            const int dir = o->z > q->z ? 1 : -1;   /* (from the giant to it) */
            const f32 r = g8p_reach(o, dir), home = g8d_past(room, g8d_partner, r / 12.0f, o->x, o->z);
            const f32 clear = g8p_reach(q, dir) + g8p_reach(o, -dir) + G8P_ASIDE - fabsf(o->z - q->z - q->lane), far = fabsf(o->x);
            f32 most = 0.0f;
            for (f32 x = far; x > 35.0f && most < clear; x = x > 72.5f ? 72.0f : x > 56.5f ? 56.0f : x - 16.0f) {
                f32 out = clear;   /* (as far out as it needs, but not into a wall either; nearer to the middle there may be more room) */
                for (int t = 0; t < 6; t++) {
                    const f32 to = g8d_past(room, g8d_partner, r / 12.0f, o->x < 0.0f ? -x : x, o->z + (f32)dir * out);
                    if (to <= 0.0f || to <= home) break;
                    out = t < 5 ? out * 0.75f : 0.0f;
                }
                if (out <= most + 3.0f && out < clear) continue;
                most = out;
                o->lane = (f32)dir * out * q->w; o->in = (o->x < 0.0f ? far - x : x - far) * q->w;
                o->still = q->w >= 1.0f;
            }
        }
    }
    for (int i = 0; i < n; i++) all[i].z += all[i].lane;   /* (from here on: where it is to stand) */
    for (int i = 0; i < n; i++) {
        G8Stand* q = &all[i];
        int e = -1;
        for (int j = 0; j < SLOTS; j++) if (g8p[j].seq == q->seq) e = j;
        if (g8p_wait[q->mirrored] || (e < 0 && q->w <= 0.0f && q->lane == 0.0f)) continue;
        const f32 home[3] = { q->x, 0.0f, q->z - q->lane }, far = q->x < 0.0f ? -q->x : q->x;
        f32 at[3] = { q->x + q->in, 0.0f, q->z }, front = 0.0f, aside = 0.0f;
        if (q->w > 0.0f) {
            front = q->b ? q->b[BODY_FRONT] * q->k : 50.0f;
            f32 past = 0.0f, dist = q->b ? g8d_stand(room, q->b, q->k, far, q->mirrored, q->z, &past) : front + G8P_AHEAD > far ? front + G8P_AHEAD : far;
            at[0] = (q->x < 0.0f ? -1.0f : 1.0f) * (far + (dist - far) * q->w);
            q->ahead = dist - front; q->px = fabsf(at[0]); q->pz = at[2];
            for (int j = 0; j < n; j++) {
                const G8Stand* o = &all[j];
                if (j == i || o->mirrored != q->mirrored) continue;
                const int dir = o->z > q->z || (o->z == q->z && j > i) ? 1 : -1;   /* (to the other one) */
                f32 more = g8p_reach(q, dir) + g8p_reach(o, -dir) + G8P_ASIDE - fabsf(o->z - q->z);
                if (o->w > 0.0f) more *= 0.5f;
                if (more > G8P_ASIDE_MOST) more = G8P_ASIDE_MOST;
                if (more > fabsf(aside)) aside = -dir * more;
            }
            for (int j = 0; room && q->b && aside != 0.0f && j < 6; j++) {   /* (not into the wall beside it) */
                const f32 to = g8d_past(room, q->b, q->k, q->mirrored ? -dist : dist, q->z + aside);
                if (to <= 0.0f || to <= past) break;
                aside = j < 5 ? aside * 0.7f : 0.0f;
            }
            at[2] += q->w < 0.3f ? aside * q->w / 0.3f : aside;   /* (one as wide without Dynamax: not all at once in the end) */
            q->pz = at[2];
        }
        f32 p[3];
        Sequence_GetPosition(q->seq, v);
        for (int k = 0; k < 3; k++) p[k] = rdf32(v + 4 * k);
        if (!fresh && !g8p_near(p, home) && !(e >= 0 && g8p_near(p, g8p[e].at))) continue;   /* (a move's motion has it) */
        at[1] = p[1];
        if (!g8p_near(p, at)) {
            for (int k = 0; k < 3; k++) wrf32(v + 4 * k, at[k]);
            Sequence_SetPosition(q->seq, v);
            if (q->w <= 0.0f && q->still) G8D_LOG("gen8: dynamax: %08x stands at (%.1f %.1f) beside its giant, XD's place (%.1f %.1f)\n", q->seq, (double)at[0], (double)at[2], (double)home[0], (double)home[2]);
            else if (q->w >= 1.0f || (q->w <= 0.0f && q->lane == 0.0f))
                G8D_LOG("gen8: dynamax: %08x stands at (%.1f %.1f)%s, XD's place (%.1f %.1f); as a giant %.0f to the front, %.0f aside\n", q->seq,
                        (double)at[0], (double)at[2], q->w > 0.0f ? "" : " again", (double)home[0], (double)home[2], (double)front, (double)fabsf(at[2] - home[2]));
        }
        for (int j = 0; e < 0 && j < SLOTS; j++) if (!g8p[j].seq) e = j;
        if (e < 0) continue;
        g8p[e].seq = q->w > 0.0f || q->lane != 0.0f ? q->seq : 0;
        for (int k = 0; k < 3; k++) g8p[e].at[k] = at[k];
    }
    g8d_trainers(all, n, fresh, v);
}
void colo_dynamax_placed(void) { g8d_places(1); }   /* (battleGridUpdate has put everyone at XD's places) */
#else
static void g8d_places(int fresh) { (void)fresh; }
static void g8p_next_view(void) {}
void colo_dynamax_placed(void) {}
#endif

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
    /* knocked out: its bar has just begun to fall (XD's script), and drawn anew it stood at 0 of its own HP at once: it falls to 0 of
     * the giant's, and its own HP is put back when Sword's change is over (g8d_late_hp) */
    const int late = COLO_XD && !strcmp(reason, "faint") && p && g8d_cut_enabled() && g8d_model_of(out) && dxh_have_keys() && dxh_env("COLO_DYNAMAX_LATE_HP", 1.0f) >= 0.5f;
    m->late_max = late ? m->base_max : 0;
    m->on = 0; m->cut_on = 0; m->swap_pending = 0;
    if (p && g6m_national(out) != N8_SHEDINJA) {
        u32 hp = pokemonGetStatus(p, 0, 0x83, 0) & 0xFFFF, max = pokemonGetStatus(p, 0, 0x87, 0) & 0xFFFF;
        u32 to = max ? (hp * m->base_max + max - 1) / max : hp;   /* (Showdown's getUndynamaxedHP: rounded up) */
        if (to > m->base_max) to = m->base_max;
        if (!strcmp(reason, "faint")) to = 0;   /* (it faints as its HP is set to 0: g8d_hp_set comes just before) */
        g8d_set_hp(fightOutPokemonGetPokemonPtr(out) == p || fightOutPokemonIsUseHensinBuff(out) == 1 ? out : 0, p, late ? max : m->base_max, to);
        G8D_LOG("gen8: dynamax: %08x ends (%s): HP %u/%u -> %u/%u\n", out, reason, hp, max, to, m->base_max);
    }
    m->turns = 0;
    /* its faint: it stands a giant until XD's own faint starts (__wrap_fightOutPokemonKizetuEffect), which Sword's
     * eg_down_ball then comes before (g8d_down_play) */
    const int down = (!strcmp(reason, "faint") || !strcmp(reason, "switch")) && g8d_cut_enabled() && g8d_model_of(out) && dxh_have_keys();
    if (down) { m->down = 1; m->down_switch = !strcmp(reason, "switch"); m->down_swap = m->swapped; m->down_model = g8d_model_of(out); m->down_t0 = g8d_now(); }
    else if (strcmp(reason, "turns")) dxh_trainer_back(dxh_slot(m));   /* (a falling one stands on its trainer's place until it is small) */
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
        m->k = g8d_within(g8d_giant_k(m));
    }
    m->swapped = 0;
    g8d_look_end(m, !strcmp(reason, "switch") || !strcmp(reason, "battle_end"));
    if (!down && !m->shrinking) m->placed = 0;
    if (down) m->shrinking = 0;   /* (its size is its faint's / switch-out's: g8d_down_curve) */
    if (strcmp(reason, "battle_end")) { if (!late) g6m_refresh_hud(out); colo_dynamax_fx_end(out, !strcmp(reason, "turns") ? 0 : 1); }
    colo_harness_dynamax(out, 0, reason, 0, m->gmax);
}

/* ---- its faint: Sword's eg_down_ball up to its frame 216, then XD's own faint
 * at its own size (its recall into the ball, the trainer's recall motion, the HP window, the message): the bursts,
 * Sword's four shots (eg_down_cam_01-04), the giant shrinking to its own size, the cry at 155, the sound from 0
 * (faded out before Sword's 220 sound), the sparkles started before 217 go on round it ---- */
/* its switch-out the same: Sword's eg_down_switch (eg_down_cam_04 from 0, its own size keys) up to its frame 79, then
 * XD's own recall at its own size; no cry; its sound (Sword's 01 at 25) faded out by 98, before Sword's 02 at 179 */
static int g8d_down_cried;   /* (its faint's cry is louder, as the entrance's; back to 1 when XD's own faint is over) */
extern void fightOutPokemonFreeAllSequenceWaza(gptr out);
extern void __real_fightOutPokemonKizetuEffect(gptr out, u8 mode);
extern void __real_fightOutPokemonModosuEffect(gptr out, u8 mode);
/* a Gigantamax look falls only until it shrinks: its own look is made again then, in the smoke (eg_down_scale_down from 128 and 136;
 * a switch-out's under the ball of light, which is over all of it from about 28 to 34; the new one stands there four to six frames after it
 * is asked for: at the first frame the other look, and the ball in its hands, were gone in open view), at the size the other one has, and
 * shrinks on; XD's own faint or recall is of its own look, as after the ordinary return. XD has loaded that effect on the model that goes,
 * so it is loaded again on the new one. */
enum { G8C_DSWAP_F = 139, G8C_SW_SWAP_F = 25, G8C_DSMALL_F = 162, G8C_SW_SMALL_F = 44 };
static void g8d_down_own_look(G8DMon* m)
{
    m->down_swap = 0;
    fightOutPokemonFreeAllSequenceWaza(m->out);
    const u32 t0 = m->down_t0;
    const int made = g8d_remake(m->out);
    if (made) m->k = g8d_within(g8d_giant_k(m));
    m->down_t0 = t0;
    if (m->down_switch) __real_fightOutPokemonModosuEffect(m->out, 0); else __real_fightOutPokemonKizetuEffect(m->out, 0);
    G8D_LOG("gen8: dynamax: %08x falls on with its own look%s at Sword frame %d\n", m->out, made ? "" : " (not made)", (int)(g8d_now() - t0));
}
static void g8d_late_hp(G8DMon* m)
{
    const u32 max = m->late_max;
    if (!max) return;
    m->late_max = 0;
    const gptr p = m->pokemon, out = m->out;
    if (!p) return;
    const u32 hp = pokemonGetStatus(p, 0, 0x83, 0) & 0xFFFF;
    const int here = out && (fightOutPokemonGetPokemonPtr(out) == p || fightOutPokemonIsUseHensinBuff(out) == 1);
    g8d_set_hp(here ? out : 0, p, max, hp > max ? max : hp);
    if (here) g6m_refresh_hud(out);
}
static void g8d_down_play(G8DMon* m)
{
    const gptr out = m->out;
    const int sw = m->down_switch;
    m->down = 2; m->down_t0 = g8d_now();
    g8s_play(sw ? "return-switch" : "return-faint", side_of_out(out) == 0 ? 0 : 1, 0, sw ? G8C_SW_SOUND_END : G8C_DSOUND_END, 20);
    dxh_start(m, sw ? "return-switch" : "return-faint", 2, 0);
    G8D_LOG("gen8: dynamax: %08x %s: Sword's %s from step %u\n", out, sw ? "goes back" : "faints", sw ? "eg_down_switch" : "eg_down_ball", m->down_t0);
    int cried = sw, small = 0, spins = 0;
    for (; spins < 4000; spins++) {
        const s32 f = (s32)(g8d_now() - m->down_t0);
        if (!cried && f >= G8C_DCRY_F) {
            cried = 1;
            const gptr p = fightOutPokemonGetPokemonPtr(out);
            g8s_cry_gain = g8d_cry_gain_wanted(); g8d_down_cried = 1;
            colo_cry_soon(p, 0);
            G8D_LOG("gen8: dynamax: its faint's cry at Sword frame %d\n", f);
        }
        if (m->down_swap && f >= (sw ? G8C_SW_SWAP_F : G8C_DSWAP_F)) g8d_down_own_look(m);
        if (!small && f >= (sw ? G8C_SW_SMALL_F : G8C_DSMALL_F)) { small = 1; dxh_trainer_back(dxh_slot(m)); }
        if (f >= (sw ? G8C_SW_HAND_F : G8C_DHAND_F) || !m->down_model) break;
        GSthreadSwitch();
    }
    if (!small) dxh_trainer_back(dxh_slot(m));
    m->down = 0; m->down_model = 0; m->placed = 0;
    g8d_late_hp(m);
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
#if COLO_XD
/* XD's faint script: WS_KIZETSU (the fall), WS_VOICE (its cry), "X fainted!". A giant has cried in Sword's part already; the second cry had to wait until
 * the first was over (both are streamed from one archive), and the text after it too: three seconds for Cetitan's, till the ball had taken her */
extern void __real_WS_VOICE(void);
void __wrap_WS_VOICE(void)
{
    extern void fightSeq_NextWazaSeq(s32 size);
    if (!g8d_down_cried) { __real_WS_VOICE(); return; }
    fightSeq_NextWazaSeq(2);
}
#endif
extern void __real_fightOutPokemonModosuEffect(gptr out, u8 mode);
void __wrap_fightOutPokemonModosuEffect(gptr out, u8 mode)
{
    if (mvsent_gone(out, mode)) return;   /* (host/move_motion.inc: Roar has blown it away) */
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
    if (fightOutPokemonGetJoutaiMigawariHp(out)) {
#if COLO_XD
        extern void colo_doll_leaves(gptr out, int how);   /* (host/xd/doll_scene.inc: the giant is the Pokemon, not its doll) */
        colo_doll_leaves(out, 1);
#endif
        end_joutai(out, 0x14);
    }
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
    m->placed = !cut;   /* (with the entrance: from its first picture) */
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
static u16 g8d_trap_rows[SLOTS];     /* the row of the trap that binds it, Sandblast's or Centiferno's (a picture's matter only) */
/* build_weather_hurts for a hurt with a row of its own: as the game's own trap hurts do it (0x80417643), the HP go at the row's blow and the text is
 * said there, and the script waits for the rest of the picture after them */
static void build_row_hurts(u32 message)
{
    ws_set_word_bits(A_FLAGS, 0x1100120);
    ws_play_animation(B_ATTACKER, 0x18, 0);
    ws_wait_animation(0);
    ws_apply_damage_and_update_hp(B_ATTACKER);
    ws_print_message(message);
    ws_wait_message(0x40);
    ws_animate_damage(B_ATTACKER);
    ws_wait_hp_animation(B_ATTACKER);
    ws_wait_animation(6);
    ws_handle_fainted_battler(B_ATTACKER, 0, 0);
    ws_check_battle_result_and_switch(0);
    ws_clear_word_bits(A_FLAGS, 0x1100120);
    ws_end_sequence();
}
static gptr s8d_say[M8D_LAST - M8D_FIRST], s8d_hit, s8d_hit_sword, s8d_stat[8][2][3], s8d_added[8], s8d_hurts[5], s8d_row_hurts[5], s8d_heal, s8d_cured, s8d_steel[3], s8d_cant[3];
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
    for (int k = 0; k < 5; k++) { gptr start = ws_begin(); build_row_hurts(MSG(hurts[k])); s8d_row_hurts[k] = ws_end(start); }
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
    { gptr start = ws_begin(); ws_refresh_status_icon(B_NAMED); build_say(MSG(M8D_CURED)); s8d_cured = ws_end(start); }
}
/* One that fell to a Max Move is gone before the move's effect is said, so "An electric current runs across the battlefield!" stood for more than a second
 * over the bare floor where it had lain, beside a small trainer. The picture goes to the one the text is of, or who brought the terrain or the weather.
 * COLO_TURN_VIEWS=0: as before */
static int g8d_fell;
static void g8d_after_fall(gptr out)
{
#if COLO_XD
    extern void colo_result_shot(gptr out, int away);
    extern void colo_result_bar_next(gptr out);
    if (!g8d_fell || !out || dmh_off("COLO_TURN_VIEWS")) return;
    g8d_fell = 0;
    colo_result_shot(out, 0);
    colo_result_bar_next(out);
#else
    (void)out;
#endif
}
static void g8d_say(gptr out, u32 key)
{
    build_scripts();
    g8d_after_fall(out);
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
/* Whether a status that a G-Max Move brings takes: not on one that has one already, not against its type, nor its ability (its side's, the terrain's).
 * The games say nothing then, for it is no status move (Showdown's trySetStatus says "immune" for those alone). XD's own command, which an effect that is
 * certain goes through, said "It doesn't affect ..." right after the move's damage: G-Max Volt Crash at Joltik. */
static int g8d_added_takes(gptr who, u32 effect)
{
    if (effect == 7) return g6_ability_of(who) != AB_OWN_TEMPO_6;
    Battler t; read_battler(who, &t);
    if (t.status || (effect == 5 && has_type(&t, TYPE_ELECTRIC) && colo_mechanic(M_ELECTRIC_PARALYSIS)) ||
        (effect == 2 && (has_type(&t, TYPE_POISON) || has_type(&t, TYPE_STEEL)))) return 0;
    const u32 ab = g6_status_ability(who, effect, g6_ability_of(who));
    return effect == 1 ? ab != AB_INSOMNIA_6 && ab != 72 /* Vital Spirit */ : effect == 2 ? ab != AB_IMMUNITY_6 : effect == 5 ? ab != AB_LIMBER_6 : 1;
}
static void g8d_added(gptr who, u32 effect)
{
    if (!who || !alive(who) || fightOutPokemonCheckFightOut(who) != 1 || effect >= 8 || !s8d_added[effect] || !g8d_added_takes(who, effect)) return;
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
    g8d_after_fall(out);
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
#if COLO_XD
    dc_result(0, 0);
#endif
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
        g8d_fell = defender && !alive(defender);
        g8d_max_effect(attacker, defender);
        g8d_fell = 0;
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
            g8d_trap_rows[m - g8.b] = g == G8G_SANDBLAST ? 50328 : 50083;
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
/* one of the hurts that G-Max moves leave (k: s8d_hurts'). Sword has a picture of its own for three of them, eg773_0003_turn, eg765_0009_turn and
 * eg770_0839_turn: the rows 50000 + the number of its Max Move. Sandblast's and Centiferno's say what Sand Tomb and Fire Spin say, and hurt as these do
 * (50328, 50083). Wildfire's is nowhere in its files, so it stays the common hit; COLO_GMAX_TURNS=2 has Fire Spin's there. 0: all as before */
static void g8d_hurts(gptr out, int k, u32 row, s32 change)
{
    const char* e = getenv("COLO_GMAX_TURNS");
    if (k == 0 && e && *e == '2') row = 50083;
    mvfx_hurt_row = row && !dmh_off("COLO_GMAX_TURNS") && mvfx_turn_has(row) ? row : 0;
    run_hp_script(out, (mvfx_hurt_row ? s8d_row_hurts : s8d_hurts)[k], change);
    mvfx_hurt_row = 0;
}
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
        static const u16 rows[4] = { 0, 50773 + 20, 50765 + 20, 50770 + 20 };
        g8d_hurts(out, k, rows[k], -divided(-(s32)b.base_hp, 6));
    }
    G8DMon* m = g8d_mon(out);
    if (m && m->trap_turns) {
        Battler b; read_battler(out, &b);
        if (!m->trap_by || !alive(m->trap_by) || fightOutPokemonCheckFightOut(m->trap_by) != 1) m->trap_turns = 0;
        else if (b.hp && b.ability != AB_MAGIC_GUARD) {
            if (--m->trap_turns) {
                build_scripts();
                fightFloorSetStatus(0, 0, 0x4B, 0, out);
                g8d_hurts(out, 4, g8d_trap_rows[m - g8.b], -divided(-(s32)b.base_hp, g6_band_bound(m->trap_by) ? 6 : 8));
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
    g8d_late_hp(m);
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
#if COLO_XD
    /* (its end sets its HP to 0: its bar opens before that. A blow on one target alone opens it only now, and it stood there with 0 at once) */
    if (m) mvfx_bar(target, g4.hp_flags);
#endif
    if (m) g8d_end(m, "faint");
    if (m) { m->chi = 0; m->trap_turns = 0; m->terror = 0; }
}
void colo_gen8_battle_over(void)
{
    for (int i = 0; i < SLOTS; i++) if (g8.b[i].on) g8d_end(&g8.b[i], "battle_end");
    for (int i = 0; i < SLOTS; i++) { g8d_late_hp(&g8.b[i]); g8.b[i].down = 0; g8.b[i].down_model = 0; }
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

/* ---- for the battle driver (host/xd/harness.inc) ---- */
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
/* the driver's targets for a Max Move: one foe */
int colo_bridge_max_single(gptr out, u32 move, int as_if)
{
    if (!g8d_on() || !out || !move || g6_national(move & 0xFFFF) == N8_STRUGGLE) return 0;
    if (!g8d_active(out) && !as_if) return 0;
    return !g8d_status_move(move & 0xFFFF);
}
