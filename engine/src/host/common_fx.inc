/* ---- Sword's own versions of the battle's common effects ("mode 5") ----
 * Included by host/gen8_dynamax.inc right after moves_fx.inc: the player, file and runs are gen8_dmxfx.inc's, the measuring of a
 * Pokemon and its motions move_motion.inc's and moves_fx.inc's, its joints move_points.inc's.
 *
 * XD shows a stat that goes up or down, a condition as it is caught and as it acts, healing and the like as a sequence of kind 4,
 * by a number, on the Pokemon it is about; all of them start in WazaSequence_Start (host/battlespeed.c). Where the particle file has
 * Sword's own for it (a key by its name: common-<name>, and common-<name>-g for a Dynamaxed Pokemon), that one plays instead, and
 * the game's sequence goes on beside it without a picture, a sound or a motion of its own (series-xd 923): it keeps the time the
 * battle's script waits for, its camera, and its events (asleep, frozen: what XD draws for as long as they last). No key: XD's own.
 *
 * The time. The sequence is over once the key has played and the message that goes with it has closed, and never later than the
 * game's own would have been: no battle is slower for it, and no script waits for the key itself. With COLO_FAST_STATUS it ends with
 * its message as before. The key plays on to its end beside whatever comes next.
 *
 * Switches: COLO_COMMON_FX=0 (all as in 2005), COLO_COMMON_FX_KEEP=67,2E (these of XD's numbers, hexadecimal, keep the game's own),
 * COLO_COMMON_FX_GAP=0 (the attacker again for some pictures between an attack and the condition it causes: cmfx_gap),
 * COLO_COMMON_FX_SMALL=0 (the light about a small body as wide as about one of 70 cm: cmfx_size), COLO_COMMON_FX_ICE=0 (one block of
 * ice of one size for every body, as in Sword: cmfx_ice), COLO_COMMON_FX_WEATHER=0 (nothing to see as the weather of Primordial Sea, Desolate
 * Land, Orichalcum Pulse and Max Flare begins: cmfx_weather), COLO_COMMON_FX_VALUES=0 (the light of a value goes up or down as the game has
 * it, and none for a line alone: cmfx_way), COLO_COMMON_FX_BERRY=0 (the eaten berry between the face and the camera, and larger for a large body: cmfx_nut),
 * COLO_COMMON_FX_GAIN (the sounds' gain in thousandths; as the moves'), COLO_COMMON_FX_LOG=1 (each sequence of a battle, its parts
 * and how long it took). */
#if COLO_XD
#define CM_LARGE 60.f           /* the size past which the moves' rule lets no effect grow any more (cmfx_size: 2.5 times as large) */
/* the keys: their length in ticks, the tick a Pokemon flinches at (-1: it does not), how long its motion stands still, whether it is
 * one of the whole field, and for those that go round a body how far from its middle they do, in centimetres (from Sword's
 * scripts and files; the last by its pictures) */
typedef struct { const char* name; u16 ticks; s16 flinch, still; u8 field, round; } CmKey;
static const CmKey cm_keys[] = {
    { "common-stat-up", 61, -1, 0, 0, 60 }, { "common-stat-up-g", 61, -1, 0, 0 },
    { "common-stat-down", 61, -1, 0, 0, 60 }, { "common-stat-down-g", 61, -1, 0, 0 },
    { "common-sleep", 115, -1, 0, 0 }, { "common-sleep-g", 114, -1, 0, 0 },
    { "common-poison", 111, 36, 0, 0, 40 }, { "common-poison-g", 111, 33, 0, 0 },
    { "common-burn", 70, 2, 0, 0, 45 }, { "common-burn-g", 70, 2, 0, 0 },
    { "common-freeze", 101, -1, 61, 0, 42 }, { "common-freeze-g", 84, -1, 56, 0 },
    { "common-paralysis", 52, -1, 0, 0, 42 }, { "common-paralysis-g", 52, -1, 0, 0 },
    { "common-confusion", 109, -1, 0, 0 }, { "common-confusion-g", 109, -1, 0, 0 },
    { "common-infatuation", 100, -1, 0, 0 }, { "common-infatuation-g", 100, -1, 0, 0 },
    { "common-heal", 81, -1, 0, 0 }, { "common-heal-g", 103, -1, 0, 0 },
    { "common-pp-heal", 81, -1, 0, 0 }, { "common-pp-heal-g", 103, -1, 0, 0 },
    { "common-cured", 29, -1, 0, 0 }, { "common-weather-hit", 49, 2, 0, 0 },
    { "common-weather-hit-g", 49, 2, 0, 0 }, { "common-hit", 47, 10, 0, 0 },
    { "common-hit-g", 49, 0, 0, 0 }, { "common-blocked", 83, -1, 0, 0 },
    { "common-blocked-g", 83, -1, 0, 0 }, { "common-berry", 150, -1, 0, 0 },
    { "common-berry-g", 131, -1, 0, 0 }, { "common-item-used", 90, -1, 0, 0 },
    { "common-item-used-g", 90, -1, 0, 0 }, { "common-item-given", 91, -1, 0, 0 },
    { "common-item-given-g", 91, -1, 0, 0 }, { "common-shiny", 90, -1, 0, 0 },
    { "common-shiny-g", 90, -1, 0, 0 }, { "common-status-blocked", 61, -1, 0, 0 },
    { "common-status-blocked-g", 78, -1, 0, 0 }, { "common-rain", 160, -1, 0, 1 },
    { "common-hail", 160, -1, 0, 1 }, { "common-sandstorm", 160, -1, 0, 1 },
    { "common-sun", 130, -1, 0, 1 }, { "common-grassy", 240, -1, 0, 1 },
    { "common-misty", 240, -1, 0, 1 }, { "common-electric", 240, -1, 0, 1 },
    { "common-psychic", 240, -1, 0, 1 }, { "common-healing-wish", 221, -1, 0, 0 },
    { "common-lunar-dance", 135, -1, 0, 0 }, { "common-rain-turn", 96, -1, 0, 1 },
    { "common-hail-turn", 96, -1, 0, 1 }, { "common-sandstorm-turn", 96, -1, 0, 1 },
    { "common-sun-turn", 96, -1, 0, 1 },
};
/* XD's numbers whose effect says it all. The others: cmfx_pick */
static const struct { u8 id; const char* key; } cm_rows[] = {
    { 0x26, "common-stat-up" }, { 0x28, "common-stat-up" }, { 0x2A, "common-stat-up" }, { 0x2C, "common-stat-up" },
    { 0x27, "common-stat-down" }, { 0x29, "common-stat-down" }, { 0x2B, "common-stat-down" }, { 0x3C, "common-stat-down" },
    { 0x2D, "common-stat-up" },         /* (Curse by one that is no Ghost: down and up in one, Sword has none for it) */
    { 0x2E, "common-sleep" }, { 0x2F, "common-paralysis" }, { 0x30, "common-freeze" }, { 0x31, "common-burn" },
    { 0x32, "common-poison" }, { 0x33, "common-poison" }, { 0x34, "common-confusion" }, { 0x37, "common-infatuation" },
    { 0x3B, "common-heal" },            /* (Aqua Ring and the like; Ingrain has its move's: moves_classic.inc) */
    { 0xA3, "common-cured" }, { 0xD8, "common-cured" }, { 0x67, "common-shiny" },
    { 0x7D, "common-hail-turn" }, { 0x7E, "common-sandstorm-turn" }, { 0x80, "common-rain-turn" },
    /* (7F, the strong sunlight: the game's own. Sword's is all in the light of its field, its effect alone is a haze over a dark one) */
};
extern gptr GSmsgGetGSchar(u32 key);
/* the bytes of a control code in a message (after its 0xFFFF) */
static u32 cmfx_control(u8 control) { return 1u + (control == 0x07 || control == 0x09 || control == 0x38 || control == 0x53 || control == 0x5B || control == 0x5C); }
/* What the game says without an effect of its own to go with it: the key begins as the message opens. On the Pokemon it names first (0), or
 * on the whole field (1) */
static const struct { u32 message; const char* key; u8 field; } cm_lines[] = {
    { 0x4E5C, "common-infatuation", 0 }, { 0x4F9B, "common-item-used", 0 },                 /* "fell in love!"; "hung on using its Focus Sash!" */
    { 0x4EC8, "common-item-given", 0 }, { 0x4EC9, "common-item-given", 0 },                 /* "obtained ..." (Trick) */
    { 0x4E30, "common-blocked", 0 }, { MSG(M6_PROTECTED), "common-blocked", 0 },            /* "protected itself!", from an attack */
    { MSG(M6_WIDE_GUARD_PROTECTED), "common-blocked", 0 }, { MSG(M6_QUICK_GUARD_PROTECTED), "common-blocked", 0 },
    { MSG(M6_CRAFTY_PROTECTED), "common-blocked", 0 }, { MSG(M6_MAT_BLOCKED), "common-blocked", 0 },
    { MSG(M6_MISTY_PROTECTS), "common-status-blocked", 0 }, { MSG(M6_ELECTRIC_PROTECTS), "common-status-blocked", 0 },
    { 0x4F2C, "common-rain", 1 }, { 0x4F31, "common-sandstorm", 1 }, { 0x4F37, "common-hail", 1 },     /* a move's weather */
    { MSG(M6_ELECTRIC_TERRAIN), "common-electric", 1 }, { MSG(M6_GRASSY_TERRAIN), "common-grassy", 1 },         /* a move's, an ability's, a Max Move's */
    { MSG(M6_MISTY_TERRAIN), "common-misty", 1 }, { MSG(M7_PSYCHIC_TERRAIN), "common-psychic", 1 },
    { MSG(M6Z_PSYCHIC_TERRAIN), "common-psychic", 1 }, { MSG(M9A_SEED_SOWER), "common-grassy", 1 }, { MSG(M9A_HADRON), "common-electric", 1 },
    { MSG(M8D_RAIN), "common-rain", 1 }, { MSG(M8D_SAND), "common-sandstorm", 1 }, { MSG(M8D_HAIL), "common-hail", 1 },     /* a Max Move's weather */
    { MSG(M9A_SAND_SPIT), "common-sandstorm", 1 },
    { MSG(M6A_POISON_TOUCH), "common-poison", 0 }, { MSG(M7_POISONED), "common-poison", 0 }, { MSG(M7_BURNED), "common-burn", 0 },   /* conditions the port only tells */
    { MSG(M7_PARALYZED), "common-paralysis", 0 }, { MSG(M8D_LOVE), "common-infatuation", 0 },
    { MSG(M7_STATUS_CURED), "common-cured", 0 }, { MSG(M7_BURN_HEALED), "common-cured", 0 }, { MSG(M8D_CURED), "common-cured", 0 },
    { MSG(M6A_PICKPOCKET), "common-item-given", 0 }, { MSG(M6A_MAGICIAN), "common-item-given", 0 }, { MSG(M6A_PICKUP), "common-item-given", 0 },
    { MSG(M6A_HARVEST), "common-item-given", 0 }, { MSG(M8D_BERRY), "common-item-given", 0 }, { MSG(M6_RECEIVED), "common-item-given", 0 },
    { MSG(M7_ATTACK_ROSE), "common-stat-up", 0 }, { MSG(M7_SPATK_ROSE), "common-stat-up", 0 }, { MSG(M7_STATS_ROSE), "common-stat-up", 0 },       /* values: Gear Up, Clangorous Soulblaze */
    { MSG(M6I_GEM), "common-item-used", 0 }, { MSG(M6I_RED_CARD), "common-item-used", 0 }, { MSG(0xE032), "common-berry", 0 },       /* (the last: "ate its Berry!", Stuff Cheeks, Teatime) */
};
/* A weather that begins with a line alone, and had nothing to see: heavy rain, extremely harsh sunlight, Max Flare's and Orichalcum Pulse's sun.
 * Sword has one effect for each of the four weathers and none for the extreme ones (battle_misc.prmb: 56 rain, 57 hail, 58 a sandstorm, 59 the
 * sun), XD the same: heavy rain is rain, extremely harsh sunlight the sun. (Delta Stream's winds have nothing in either) */
static const struct { u32 message; const char* key; } cm_weather[] = {
    { MSG(M6M_RAIN_START), "common-rain" }, { MSG(M6M_SUN_START), 0 }, { MSG(M8D_SUN), 0 }, { MSG(M9A_ORICHALCUM), 0 },     /* (0: cmfx_sun) */
};
/* What the game says with an effect that shows nothing (0x57) */
static const struct { u32 message; const char* key; } cm_says[] = {
    { 0x4E68, "common-status-blocked" },                    /* (Safeguard keeps a condition off) */
    { MSG(M_WEAKENED), "common-berry" }, { MSG(M_MICLE), "common-berry" }, { MSG(M_CUSTAP), "common-berry" },      /* (berries that are eaten) */
    { MSG(M_POWER_HERB), "common-item-used" }, { MSG(M_QUICK_CLAW), "common-item-used" },
    { MSG(M6A_FELL + 0), "common-stat-down" }, { MSG(M6A_FELL + 1), "common-stat-down" }, { MSG(M6A_FELL + 2), "common-stat-down" },     /* (Gooey, */
    { MSG(M6A_FELL + 3), "common-stat-down" }, { MSG(M6A_FELL + 4), "common-stat-down" }, { MSG(M6A_FELL + 5), "common-stat-down" },     /* Cotton Down, */
    { MSG(M6A_FELL + 6), "common-stat-down" }, { MSG(M6A_HEALER), "common-cured" },         /* Mirror Armor, Room Service) */
    { MSG(M_SNOW_WARNING), "common-hail" }, { MSG(M_TOXIC_ORB), "common-poison" }, { MSG(M_FLAME_ORB), "common-burn" },
};
/* What the battle's script does next, after the command that has started the effect: enough to tell what the effect is for. */
typedef struct {
    u32 anim;                   /* the command's own number of the effect (0: none, or not such a command) */
    u32 message;                /* the message that follows, 0: one that can't be told yet */
    u8 hp, icon, blink, said, silent;       /* the HP bar moves, the condition's sign is drawn anew, the Pokemon blinks; there is a message, or none */
} CmNext;
/* one of the game's own battle messages */
static int cmfx_is_line(u32 message) { return message >= 0x4E20 && message < 0x5020; }
/* the line that WS_PRINT_MESSAGE_FROM_TABLE is about to take from its list, 0: not to be told yet */
static u32 cmfx_listed(gptr list)
{
    if (list < 0x80003100u || list >= 0x81800000u || (list & 3)) return 0;
    const gptr at = list + 4u * rd8(A_RESULT);              /* (WS_MESSAGE_TBL's own index, ServerWork[5]: Protect's list is "protected itself!", "braced itself!", "But it failed!") */
    const u32 native = rd32(at), big = dxh_be32(G(at));
    return cmfx_is_line(native) ? native : cmfx_is_line(big) ? big : 0;
}
static void cmfx_next(CmNext* n)
{
    static const u8 length[256] = { [0x0B] = 2, [0x0C] = 2, [0x0D] = 2, [0x0E] = 1, [0x0F] = 1, [0x10] = 1, [0x11] = 5, [0x12] = 3, [0x13] = 3,
        [0x14] = 5, [0x2F] = 6, [0x36] = 9, [0x3A] = 3, [0x3B] = 1, [0x46] = 7, [0x47] = 10, [0x48] = 1, [0x49] = 4, [0x5D] = 2, [0x65] = 2, [0x66] = 6, [0x67] = 7, [0x99] = 2 };
    memset(n, 0, sizeof *n);
    gptr at = rd32(A_PC);
    u32 op = at ? rd8(at) : 0;
    if (op != 0x46 && op != 0x47 && op != 0x49 && op != 0x65 && op != 0x66 && op != 0x67) { n->silent = 1; return; }
    if (op == 0x46) n->anim = rd8(at + 2);
    for (int i = 0; i < 10; i++) {
        at += length[op];
        op = rd8(at);
        if (op == 0x0C) n->hp = 1;
        else if (op == 0x99) n->icon = 1;
        else if (op == 0x5D) n->blink = 1;
        else if (op == 0x0E || op == 0x10 || op == 0x11 || op == 0x14) {
            if (!n->said && op == 0x11) n->message = dxh_be32(G(at + 1));
            if (!n->said && op == 0x14) n->message = cmfx_listed(dxh_be32(G(at + 1)));
            n->said = 1;
        } else if (op == 0x0B && rd8(at + 1) == 4) { n->silent = !n->said; return; }        /* (it waits for the sequence's end) */
        if (!length[op] || (op >= 0x46 && op <= 0x49) || (op >= 0x65 && op <= 0x67)) return;
    }
}
/* (moves_classic.inc) this is what the script says next */
static int cmfx_next_is(u32 message) { CmNext n; cmfx_next(&n); return n.message == message; }
/* where a battle script lies: the game's own, or one that the port writes (gen4.c, ws_begin: Stealth Rock's and the like) */
static int cmfx_script(gptr at) { return (at >= 0x80003100u && at < 0x817FFF00u) || (ws_area && at - ws_area < SCRIPT_AREA - 32u); }
/* the next text of the script, whatever command it is at: by name, from a list, or as the move's result (WS_WAZAKOUKA_MESSAGE). 0: not to be told */
static u32 cmfx_ahead(void)
{
    /* the commands that may stand between, how long they are (their fightSeq_NextWazaSeq); 0xF9 to 0xFE, WS_STATUS_GET and _SET, are 20 */
    static const u8 length[0x48] = { [0x0A] = 1, [0x0B] = 2, [0x0F] = 1, [0x13] = 3, [0x2F] = 6, [0x30] = 6, [0x31] = 6, [0x34] = 6, [0x35] = 7,
        [0x36] = 9, [0x37] = 6, [0x38] = 7, [0x39] = 9, [0x3A] = 3, [0x3B] = 1, [0x46] = 7, [0x47] = 10 };
    extern u8 fightWazaIsJoutaiDataId(gptr waza, u32 state);
    gptr at = rd32(A_PC);
    int sets = 0;
    for (int i = 0; i < 12; i++) {
        if (!cmfx_script(at)) return 0;
        const u32 op = rd8(at);
        if (op == 0x11) return dxh_be32(G(at + 1));
        if (op == 0x14) return cmfx_listed(dxh_be32(G(at + 1)));
        if (op == 0x10) {                       /* by the signs of the move: 0x45 failed, 0x40 missed (how: ServerWork[6], 0 "X's attack missed!") */
            const gptr waza = pokemonGetStatus(fightTargetGetPtrAsNowFightType(0x11, 0), 0, 0xD9, 0);
            if (!waza || fightWazaIsJoutaiDataId(waza, 0x43) == 1) return 0;
            if (sets || fightWazaIsJoutaiDataId(waza, 0x45) == 1) return 0x4F29;
            return fightWazaIsJoutaiDataId(waza, 0x40) == 1 && !rd8(A_RESULT_MESSAGE) ? 0x4E2F : 0;
        }
        if (op == 0x29) { at = dxh_be32(G(at + 1)); continue; }         /* (it goes on elsewhere) */
        if (op >= 0xF9 && op <= 0xFE) {
            /* the failing script gives the move its sign only here: status 0x3B of the move (7), "it failed" (joutai_data_waza_umakukimaran) */
            if (op == 0xFD && rd8(at + 1) == 7 && dxh_be16(G(at + 10)) == 0x3B && dxh_be32(G(at + 16)) == 0x804E85C8u) sets = 1;
            at += 20;
            continue;
        }
        if (op >= sizeof length || !length[op]) return 0;
        at += length[op];
    }
    return 0;
}
/* XD's effect 0x57 shows nothing: it is the shot and the HP bar of whom the next text is about (fightSeqFightOutPokemonEffect, patches/series-xd/947).
 * The game's failing script, and any move that does not hit (WS_WAZA_EFFECT), ask for whom the move was aimed at. For "But it failed!" and
 * "X's attack missed!" that is the wrong one: a second Max Guard or Stealth Rock showed a Pokemon of the other side for two seconds, which had
 * done nothing yet, as if it had failed. 1: the picture and the bar stay with "X used Y!". Not when the user is gone (Self-Destruct): its
 * empty place says less than whom it missed. COLO_RESULT_CAMERA=0: as the game has it */
int colo_effect_of_user(gptr out)
{
    extern void colo_result_shot(gptr out, int away);
    extern void colo_result_bar(gptr out, int quick);
    extern gptr fightOutPokemon_GetSequencePtr(gptr out);
    const gptr user = fightTargetGetPtrAsNowFightType(0x11, 0), its = user ? fightOutPokemon_GetSequencePtr(user) : 0;
    if (!its || !rd8(its + 6) || !out || out == user || dmh_off("COLO_RESULT_CAMERA")) return 0;
    const u32 text = cmfx_ahead();
    if (getenv("COLO_COMMON_FX_LOG") || getenv("COLO_MOVES_FX_LOG")) {
        const gptr at = rd32(A_PC);
        char s[3 * 28 + 1] = "";
        for (int i = 0; i < 28 && cmfx_script(at); i++) snprintf(s + 3 * i, 4, " %02x", rd8(at + (u32)i));
        colo_log("result shot: the empty effect of %08x (user %08x), the text ahead %x, script %08x:%s\n", out, user, text, at, s);
    }
    if (text != 0x4F29 && text != 0x4E2F && text != 0x4F28) return 0;
    colo_result_shot(user, 0);
    colo_result_bar(user, 0);
    return 1;
}
/* the light of a value that XD shows nothing for (a line alone, or with the empty effect), and it is not wanted */
static int cmfx_untold(const char* key) { return !strncmp(key, "common-stat-", 12) && dmh_off("COLO_COMMON_FX_VALUES"); }
/* the key's name for one of XD's sequences, 0: XD's own is to play */
static const char* cmfx_pick(u32 id, u32 kind, const CmNext* n)
{
    if (kind != 4) {                    /* (a move's, played for something else) */
        switch (n->anim) {
        case 0x0A: case 0x20: return "common-rain";
        case 0x0C: case 0x22: return "common-sandstorm";
        case 0x0D: return "common-hail";
        case 0x19: return "common-hit";                 /* (it hurt itself in its confusion) */
        }
        return 0;
    }
    /* a Berry is seen being eaten, whatever it does: "X's Sitrus Berry restored health!" and the like; the Enigma Berry; Jaboca's and Rowap's
     * (0x39 is as long as that takes) */
    if ((id == 0x39 && n->message >= 0x4F8E && n->message <= 0x4F99) || (id == 0x3B && n->message == MSG(M_RESTORED_USING)) || (id == 0x57 && rd32(A_PC) == s_item_recoil[1]))
        if (g6_is_berry(fightFloorGetStatus(0, 0, 0x56, 0) & 0xFFFF)) return "common-berry";
    if (id == 0x39)                     /* healing, and whatever else an item or an ability does for its Pokemon */
        return n->hp ? "common-heal" : n->icon || n->message == 0x4F93 ? "common-cured" : n->message == 0x4F97 ? "common-pp-heal" :
               n->message == 0x4F98 ? "common-item-used" : "common-berry";
    if (id == 0x58)                     /* hurt: by a sandstorm, hail, the shadowy sky; or by an item, an ability, spikes, itself */
        return n->message == 0x4E81 || n->message == 0x4E82 || n->message == 0x4FF0 || (n->blink && !n->message) ? "common-weather-hit" : "common-hit";
    if (id == 0x3B && n->message == MSG(M_HEALING_WISH)) return "common-healing-wish";
    if (id == 0x3B && n->message == MSG(M_LUNAR_DANCE)) return "common-lunar-dance";
    if (id == 0x57) {                   /* nothing to see, a message */
        for (u32 k = 0; k < sizeof cm_says / sizeof *cm_says; k++) if (cm_says[k].message == n->message) return cmfx_untold(cm_says[k].key) ? 0 : cm_says[k].key;
        return 0;
    }
    for (u32 k = 0; k < sizeof cm_rows / sizeof *cm_rows; k++) if (cm_rows[k].id == id) return cm_rows[k].key;
    return 0;
}

static int cmfx_log(void) { static int on = -1; if (on < 0) { const char* e = getenv("COLO_COMMON_FX_LOG"); on = e && *e ? atoi(e) : 0; } return on; }
static int cmfx_on(void) { static int on = -1; if (on < 0) on = !dmh_off("COLO_COMMON_FX"); return on; }
static int cmfx_kept(u32 id)
{
    for (const char* p = getenv("COLO_COMMON_FX_KEEP"); p && *p;) {
        char* end;
        const long v = strtol(p, &end, 16);
        if (end == p) break;
        if ((u32)v == id) return 1;
        p = *end ? end + 1 : end;
    }
    return 0;
}

/* ---- which way a value went ----
 * The game takes its light's direction from the number of the move's effect, or from the byte of the change that was asked for. Neither knows
 * of Contrary, which turns the change about (Serperior's Leaf Storm: "SP. ATK sharply rose!" under the light of a fall), and for three stages
 * at once and for Anger Point the game has no direction at all (_fightSeqFightEffectStatusUpDown leaves it open). So the light goes by the
 * values themselves: as they were when the last line opened, or after the Pokemon's last light, and as they are now */
static struct { gptr out, its; s8 lit; u8 v[7]; } cm_values[4];           /* (its: the Pokemon that stands there; lit: the way of its last light, till a line about something else) */
static void cmfx_values(gptr out, u8 v[7])
{
    static const u16 field[7] = { 0xE6, 0xE7, 0xEA, 0xE8, 0xE9, 0xEB, 0xEC };           /* (0 to 12, 6: as it is by nature) */
    for (int i = 0; i < 7; i++) v[i] = (u8)pokemonGetStatus(out, 0, field[i], 0);
}
/* 1: they have only risen since then, -1: only fallen; 0: neither, some this way and some that, or not known */
static int cmfx_moved(gptr out)
{
    for (int k = 0; out && k < 4; k++) {
        u8 v[7];
        int up = 0, down = 0;
        if (cm_values[k].out != out) continue;
        if (cm_values[k].its != fightOutPokemonGetPokemonPtr(out)) return 0;        /* (another one stands there now) */
        cmfx_values(out, v);
        for (int i = 0; i < 7; i++) { up |= v[i] > cm_values[k].v[i]; down |= v[i] < cm_values[k].v[i]; }
        return up - down;
    }
    return 0;
}
/* the Pokemon that are out, 0 behind the last */
static void cmfx_all(gptr out[4])
{
    int n = 0;
    memset(out, 0, 4 * sizeof *out);
    for (u32 side = 0; side < 2; side++) for (u32 t = 0; t < 2; t++) for (u32 k = 0; k < 2 && n < 4; k++) {
        const gptr s = fightFloorGetValidFightSidePtr(0, side), trainer = s ? fightSideGetValidFightTrainerPtr(s, t) : 0;
        const gptr its = trainer ? fightTrainerGetValidFightOutPokemonPtr(trainer, k) : 0;
        if (its) out[n++] = its;
    }
}
/* the way of the last light on it, 0 none */
static int cmfx_lit(gptr out)
{
    for (int k = 0; out && k < 4; k++) if (cm_values[k].out == out) return cm_values[k].its == fightOutPokemonGetPokemonPtr(out) ? cm_values[k].lit : 0;
    return 0;
}
/* the values of all that are out are known as they are now; about: the line was about a value, others put the lights' ways out of mind */
static void cmfx_settled(int about)
{
    gptr out[4];
    int lit[4];
    cmfx_all(out);
    for (int k = 0; k < 4; k++) lit[k] = about ? cmfx_lit(out[k]) : 0;
    for (int k = 0; k < 4; k++) {
        cm_values[k].out = out[k];
        cm_values[k].its = out[k] ? fightOutPokemonGetPokemonPtr(out[k]) : 0;
        cm_values[k].lit = (s8)lit[k];
        if (out[k]) cmfx_values(out[k], cm_values[k].v);
    }
}
/* the key of a value's light, turned to the way it really went. The game's light for several values at once (WS_COND_CHG_BIT_CHECK: Bulk Up,
 * Ancient Power) comes before they change: there, and where nothing tells, it is the game's own way, about for one with Contrary */
static const char* cmfx_way(const char* base, gptr out)
{
    static const char* const key[2] = { "common-stat-down", "common-stat-up" };
    if (!base || !out || (strcmp(base, key[0]) && strcmp(base, key[1])) || dmh_off("COLO_COMMON_FX_VALUES")) return base;
    const gptr at = rd32(A_PC);
    const int asked = strcmp(base, key[1]) ? -1 : 1, early = at && rd8(at) == 0x49;
    int way = early ? 0 : cmfx_moved(out);
    if (!way) {
        const gptr by = fightTargetGetPtrAsNowFightType(0x11, 0);
        Battler a;
        way = asked;
        if (g6_ability_of(out) == AB6_CONTRARY) {
            if (by && by != out) read_battler(by, &a);
            if (!by || by == out || !breaks_mold(a.ability)) way = -asked;
        }
    }
    if (way != asked && cmfx_log()) colo_log("common fx: the values of %08x went %s: %s\n", out, way > 0 ? "up" : "down", key[way > 0]);
    for (int k = 0; k < 4; k++) if (cm_values[k].out == out) {
        cm_values[k].its = fightOutPokemonGetPokemonPtr(out);
        cm_values[k].lit = (s8)way;
        cmfx_values(out, cm_values[k].v);
    }
    return key[way > 0];
}
/* the game's own lines about one value: "X's SPEED fell!", "won't go lower!", Mist's (the lists of its WS_CONDCHG) */
static int cmfx_about_value(u32 message)
{
    return (message >= 0x4F13 && message <= 0x4F17) || message == 0x4E56 || message == 0x4E57 || message == 0x4E6C || message == 0x4E6D || message == 0x4EE0;
}
static gptr cmfx_named(u32 message);
/* A value has gone up or down, the line says so, and no light has told it: it comes with the line. (Curse by one that is no Ghost: XD had one effect for
 * its three values, both ways in one, in whose place the move's own picture plays now, moves_classic.inc) */
static const char* cmfx_unlit(u32 message)
{
    if (message < 0x4F13 || message > 0x4F17 || dmh_off("COLO_COMMON_FX_VALUES")) return 0;
    const gptr out = cmfx_named(message), seq = out ? fightOutPokemon_GetSequencePtr(out) : 0;
    const int way = seq && rd8(seq + 6) ? cmfx_moved(out) : 0;
    return !way || way == cmfx_lit(out) ? 0 : way > 0 ? "common-stat-up" : "common-stat-down";
}

/* ---- the runs ---- */
typedef struct { u8 known, told; s8 side; f32 p[3], to[3], deep; } CmSpot;      /* (deep: how far the body stands out from there toward `to`; side: cmfx_nut's camera) */
static struct {
    const CmKey* key;
    MvActor a[2];               /* the Pokemon it is on (and the one opposite, for a key of the whole field) */
    int self, giant, big, large;        /* (big: the key is one made for giants; large: a very big body with one that is not) */
    f32 gap, size;              /* the lane; our units a centimetre about the Pokemon */
    f32 mid[3], fx[3], fz[3];   /* the field's middle and axes (+z to the player's side) */
    f32 ice[3][3], plain;       /* the block of ice that holds the body (iced: cmfx_ice): its middle, half its sizes, both along the body's axes, how much larger it is than that; its unit without it */
    CmSpot spot[2][17];         /* the points its sets stand at, where they were first asked for */
    u8 flinched, held, sign, iced, nut; /* (sign: a sleeper's letters are away; nut: cmfx_nut) */
    f32 way[2];                 /* (from the mouth to the nut) */
    f32 own;
} cmr[DX_RUNS];

static int cmfx_owns(u32 run) { return run < DX_RUNS && dxr[run].on && dxr[run].mode == 5 && cmr[run].key; }
/* the steps it has left. One that keeps an attack's last picture (cmfx_hold) keeps it a little longer than it lasts: what comes next has a
 * view of its own, and between the two the attacker was seen */
static int cmfx_left(int r) { return cmr[r].key->ticks + (dxr[r].cam ? 15 : 0) - (s32)(g8d_now() - dxr[r].t0); }
static int cmfx_live(int r) { return cmr[r].key && cmfx_left(r) > 0; }
static int cmfx_field(int r) { return cmfx_owns((u32)r) && cmr[r].key->field; }       /* (one over the whole field: a terrain's light, the sun's) */
static const CmKey* cmfx_key(const char* name)
{
    for (u32 i = 0; i < sizeof cm_keys / sizeof *cm_keys; i++) if (!strcmp(cm_keys[i].name, name)) return cm_keys + i;
    return 0;
}
/* the Pokemon in the field whose model's sequence this is */
static gptr cmfx_out(gptr owner)
{
    for (u32 side = 0; owner && side < 2; side++) {
        const gptr s = fightFloorGetValidFightSidePtr(0, side);
        for (u32 t = 0; s && t < 2; t++) {
            const gptr trainer = fightSideGetValidFightTrainerPtr(s, t);
            for (u32 k = 0; trainer && k < 2; k++) {
                const gptr out = fightTrainerGetValidFightOutPokemonPtr(trainer, k);
                if (out && fightOutPokemon_GetSequencePtr(out) == owner) return out;
            }
        }
    }
    return 0;
}
static int cmfx_measure(MvActor* a, gptr out)
{
    memset(a, 0, sizeof *a);
    a->actor = out;
    a->seq = out ? fightOutPokemon_GetSequencePtr(out) : 0;
    a->model = dxh_model_of_seq(a->seq);
    if (!a->model || !dxh_pos(a->seq, a->feet)) return 0;
    a->root = rd32(a->model + (rd32(a->model) & 0x80u ? 0x14 : 0xC));
    a->height = colo_model_joint_span(G(a->model), 1) - colo_model_joint_span(G(a->model), 0);
    if (!(a->height > .1f && a->height < 512.f)) a->height = 12.f;
    for (int k = 0; k < 3; k++) a->scale[k] = 1.f;
    return 1;
}
/* What the effects about a body are measured by, our units a centimetre: the moves' rule (mvpose_size, move_motion.inc); those made for
 * giants (common-<name>-g) by the giant's own measure.
 * Sword's scripts know no measure of a body here: a value that falls is a light of 138 cm with rings of 212 cm about everybody, 1.8 and 2.7
 * times as wide as a Pokemon of 70 cm to 1 m, but 5 and 7 times as wide as one of 30. The moves' rule goes no lower than that of a body of
 * 72 cm either (.7), and our lens is nearer to a small one than Sword's (Mimikyu's light was six times as wide as it). So what goes round
 * a smaller body than that (round) goes down with it, by what the body fills, nearly in proportion; the least is a light of 2.8 units, 28 cm */
extern f32 colo_dynamax_cm(gptr model);
static gptr cmfx_eye(f32 eye[3]);
extern int colo_model_reach(gptr model, const f32* at, const f32 (*axis)[3], f32 (*box)[3]);         /* (host/xd/modelhull.inc) */
extern f32 colo_model_held(gptr model, const f32* at, const f32 (*axis)[3], const f32* half);
/* what the body fills to its left and right, down and up, behind and ahead, from its feet: all of it, but where wings or a tail reach further out
 * from head and trunk than half its height, four tenths of the rest */
static void cmfx_axes(const MvActor* a, f32 axis[3][3])
{
    const f32 own[3][3] = { { a->front[2], 0.f, -a->front[0] }, { 0.f, 1.f, 0.f }, { a->front[0], 0.f, a->front[2] } };
    memcpy(axis, own, sizeof own);
}
static int cmfx_fills(const MvActor* a, f32 lo[3], f32 hi[3])
{
    f32 axis[3][3], box[4][3];
    cmfx_axes(a, axis);
    if (!colo_model_reach(a->model, a->feet, axis, box) || !(box[3][1] - box[2][1] > .1f)) return 0;
    const f32 whole = .5f * (box[3][1] - box[2][1]);
    for (int k = 0; k < 3; k++) {
        const f32 back = box[0][k] - box[2][k], on = box[3][k] - box[1][k];
        lo[k] = box[0][k] - (back > whole && k != 1 ? whole + .4f * (back - whole) : back);
        hi[k] = box[1][k] + (on > whole ? whole + .4f * (on - whole) : on);
    }
    return isfinite(lo[0] + lo[1] + lo[2] + hi[0] + hi[1] + hi[2]);
}
static f32 cmfx_small(const MvActor* a, f32 e, f32 of)
{
    f32 lo[3], hi[3];
    if (dmh_off("COLO_COMMON_FX_SMALL") || !cmfx_fills(a, lo, hi)) return .7f;
    e = fmaxf(e, fmaxf(.85f * (hi[1] - lo[1]), .6f * fmaxf(hi[0] - lo[0], hi[2] - lo[2])));
    return mvpose_clamp(.7f * powf(e / of, dxh_env("COLO_COMMON_FX_SMALL", .8f)), .2f, .7f);
}
static f32 cmfx_size(const MvActor* a, int giant, int round)
{
    const f32 body = .1f, e = fmaxf(a->height, .7f * a->wide), href = dmh_off("COLO_MOVES_FX_HREF") ? 0.f : dxh_env("COLO_MOVES_FX_HREF", 130.f);
    if (giant) {
        const f32 cm = colo_dynamax_cm(a->model);
        return cm > 0.f ? cm : mvpose_clamp(e / MV_GIANT_CM, .3f * body, 2.f * body);
    }
    if (round && href > .5f && powf(e / (body * href), .6f) < .7f) return body * cmfx_small(a, e, body * href * .552f);
    return href > .5f ? body * mvpose_clamp(powf(e / (body * href), .6f), .7f, 2.5f) : body;
}
/* The berry that is eaten. Sword has one nut for all of them, 65 x 45 x 45 cm, whatever the Pokemon (its script knows no measure of it: at Haxorus, 1.5 m as
 * it stands, that is two fifths of its height, at Meowth more than all of it); it comes out of the head's point, is held 90 cm before it, the way the
 * Pokemon looks, and is bitten into three times.
 * - Its size: the moves' rule made it up to twice as large for a big body. Here it is no larger than in that Pokemon's own centimetres (the models are true
 *   to size, a unit of theirs is ten; they are drawn by host/xd/pokemonscale.c's factor); about a small body, whose shot is nearer, it goes by the body as
 *   the light of a value does (cmfx_small).
 * - Its place: Sword's, not moved toward the camera as what hides in a head is, but before the muzzle where that reaches further; a giant's before its belly.
 * - Sword has no shot for it: in its battle's view, along the field, one sees the nut's long side beside the face and the bites that come in from one end.
 *   The game's shot for it was from 12 to 72 degrees off the front, by chance, and from before the nut hid the face. Now it is its own from the side
 *   (0x400000 of a sequence's flags: 60 to 78 degrees, for a large body 36 to 66; if its partner stands between it and the camera 30 to 60, or 18 to 48),
 *   the long side is turned to it, the end that is bitten off to the mouth, and where it is still nearer the front than 45 degrees the nut is held as much
 *   further to the other side: beside the face. COLO_COMMON_FX_BERRY=0 */
static int cmfx_nut(const CmKey* key) { return key && !strncmp(key->name, "common-berry", 12) && !dmh_off("COLO_COMMON_FX_BERRY"); }
static f32 cmfx_cm(gptr model) { return .1f * colo_scale_own(model) * colo_model_own_size(model); }
static void cmfx_aside(gptr seq, const CmKey* key) { if (cmfx_nut(key)) wr32(seq + 8, rd32(seq + 8) | 0x400000u); }
extern f32 colo_model_front(gptr model, const f32* at, const f32* d, f32 r);        /* (host/xd/modelhull.inc) */
static f32 cmfx_muzzle(const MvActor* a, const f32 at[3], f32 unit, int giant)
{
    const f32 half = (giant ? 226.f : 32.6f) * unit, out = colo_model_front(a->model, at, a->front, fmaxf(half, .12f * a->height));
    return isfinite(out) ? mvpose_clamp(giant ? out : out + half - 90.f * unit, 0.f, fmaxf(a->height, a->wide)) : 0.f;
}
/* the Pokemon of one side that are there: where they stand between them, and the first */
static gptr cmfx_side(u32 side, f32 mid[3])
{
    const gptr s = fightFloorGetValidFightSidePtr(0, side);
    gptr first = 0;
    int n = 0;
    memset(mid, 0, 12);
    for (u32 t = 0; s && t < 2; t++) {
        const gptr trainer = fightSideGetValidFightTrainerPtr(s, t);
        for (u32 k = 0; trainer && k < 2; k++) {
            const gptr out = fightTrainerGetValidFightOutPokemonPtr(trainer, k), seq = out ? fightOutPokemon_GetSequencePtr(out) : 0;
            f32 p[3];
            if (!dxh_model_of_seq(seq) || !dxh_pos(seq, p)) continue;
            if (!first) first = out;
            for (int i = 0; i < 3; i++) mid[i] += p[i];
            n++;
        }
    }
    for (int i = 0; n && i < 3; i++) mid[i] /= (f32)n;
    return first;
}
static int cmfx_point(u32 run, u32 who, u32 point, f32* out);
/* What goes round a body (flames, bubbles, the block of ice) stands inside one that is much wider than that (Snorlax), and hardly any of it
 * is seen: how much larger it has to be there, by how far the body stands out from its middle to the front and to the sides, without the
 * longest of them (an arm, a tail). Up to twice as large; 1 for nearly every Pokemon */
static f32 cmfx_round(int r, f32 round)
{
    const MvActor* a = cmr[r].a;
    const f32 to[3][3] = { { a->front[0], 0.f, a->front[2] }, { a->front[2], 0.f, -a->front[0] }, { -a->front[2], 0.f, a->front[0] } };
    f32 p[3], out = 0.f, most = 0.f;
    if (dmh_off("COLO_COMMON_FX_FRONT") || !(round > 0.f) || !cmfx_point((u32)r, 0, 15, p)) return 1.f;
    for (int i = 0; i < 3; i++) {
        const f32 z = colo_model_front(a->model, p, to[i], .6f * round);
        out += z; most = fmaxf(most, z);
    }
    out = .5f * (out - most);
    const f32 larger = mvpose_clamp(.8f * out / round, 1.f, 2.f);
    if (cmfx_log()) colo_log("common fx: the body stands out %.1f (%.1f), the effect goes round at %.1f: %.2f times as large\n", (double)out, (double)most, (double)round, (double)larger);
    return larger;
}
/* the run's own copy of its key's places, with every set by[] times as large to the side, up and ahead */
static int cmfx_stretch(int r, const f32 by[3])
{
    enum { ROOM = 0x400 };
    static gptr block[DX_RUNS];
    const gptr key = dxh_rw(r, DX_W_PLACE), base = dxh_rw(r, DX_W_PLACE_BASE);
    if (!key || !base) return 0;
    const u8 *k = (const u8*)G(key), *b = (const u8*)G(base), *e = b + dxh_be32(k + 0x24);
    const u32 n = dxh_be32(k + 0x20);
    u32 at = 0x30 + 0x50 * n;
    if (!n || n > 8 || dxh_be32(k + 0x2C)) return 0;            /* (none that turns) */
    if (!block[r] && !(block[r] = colo_low_alloc(ROOM))) return 0;
    u8* o = (u8*)G(block[r]);
    memcpy(o, k, 0x30); memcpy(o + 0x30, e, 0x50 * n);
    for (u32 i = 0; i < n; i++, e += 0x50) {
        u8* d = o + 0x30 + 0x50 * i;
        const u32 nt = 0x1Cu * e[0x38], ns = 0x14u * e[0x39];
        if (!ns || at + nt + ns > ROOM) return 0;
        memcpy(o + at, b + dxh_be32(e + 0x3C), nt); mvd_put(d + 0x3C, at); at += nt;
        memcpy(o + at, b + dxh_be32(e + 0x40), ns); mvd_put(d + 0x40, at);
        for (u32 q = at; q < at + ns; q += 0x14) for (int c = 0; c < 3; c++) {
            const f32 v = by[c] * dxh_bef(o + q + 4 + 4 * c);
            u32 bits;
            memcpy(&bits, &v, 4);
            mvd_put(o + q + 4 + 4 * c, bits);
        }
        at += ns;
    }
    mvd_put(o + 0x24, 0x30);
    dxh_w(r, DX_W_PLACE, block[r]); dxh_w(r, DX_W_PLACE_BASE, block[r]);
    return 1;
}
/* The block of ice. Sword has one for every Pokemon, 82 x 79 x 82 cm about the middle of the body, by no measure of it: a body of 70 cm is in it,
 * three in ten of its Pokemon are, and of the others it holds a piece of the belly (their giants have blocks of their own). Here it holds the whole
 * body as it holds the small one there: its middle is the middle of what the body fills, its sizes go by that, none less than half the largest,
 * and it is as much larger as its cut edges ask for (colo_model_held). The body stands still while it is there. COLO_COMMON_FX_ICE=0 */
static void cmfx_ice_middle(const MvActor* a, const f32 mid[3], f32 axis[3][3], f32 at[3])
{
    cmfx_axes(a, axis);
    for (int i = 0; i < 3; i++) at[i] = a->feet[i] + mid[0] * axis[0][i] + mid[1] * axis[1][i] + mid[2] * axis[2][i];
}
static int cmfx_ice(int r)
{
    static const f32 own[3] = { 40.9f, 39.7f, 40.9f };          /* (half of Sword's: its mesh, .85 and 1.2 times as large) */
    const MvActor* a = cmr[r].a;
    f32 lo[3], hi[3], axis[3][3], at[3], *mid = cmr[r].ice[0], *half = cmr[r].ice[1], by[3], most = 0.f;
    if (dmh_off("COLO_COMMON_FX_ICE") || !cmfx_fills(a, lo, hi)) return 0;
    for (int k = 0; k < 3; k++) { half[k] = .5f * (hi[k] - lo[k]); mid[k] = .5f * (hi[k] + lo[k]); most = fmaxf(most, half[k]); }
    for (int k = 0; k < 3; k++) half[k] = fmaxf(half[k], .5f * most);
    mid[1] = fmaxf(mid[1], .8f * half[1]);                      /* (a flat body: not half under the floor) */
    cmfx_ice_middle(a, mid, axis, at);
    const f32 much = mvpose_clamp(1.04f * colo_model_held(a->model, at, axis, half), 1.15f, 1.45f);
    cmr[r].ice[2][0] = much;
    for (int k = 0; k < 3; k++) half[k] *= much;
    const f32 unit = (half[0] + half[1] + half[2]) / (own[0] + own[1] + own[2]);
    for (int k = 0; k < 3; k++) by[k] = half[k] / (own[k] * unit);
    if (!cmfx_stretch(r, by)) return 0;
    cmr[r].plain = cmr[r].size;
    cmr[r].size = unit;
    if (cmfx_log()) colo_log("common fx: the body fills %.1f x %.1f x %.1f (to the side, up, ahead), its middle %.1f %.1f %.1f from the feet; the ice %.1f x %.1f x %.1f, %.2f times as large\n",
                             (double)(hi[0] - lo[0]), (double)(hi[1] - lo[1]), (double)(hi[2] - lo[2]), (double)mid[0], (double)mid[1], (double)mid[2],
                             (double)(2.f * half[0]), (double)(2.f * half[1]), (double)(2.f * half[2]), (double)much);
    return cmr[r].iced = 1;
}
/* Where it stands, and how large (at[3]). It comes no nearer to the camera than four fifths of the way, smaller before one that is close to a
 * large body; 0: it would no longer hold it, it stands before the skin, as it did */
static int cmfx_ice_at(u32 run, f32 at[4])
{
    const f32* half = cmr[run].ice[1];
    f32 axis[3][3], eye[3], n = 0.f, round = 0.f, corner = 0.f;
    cmfx_ice_middle(cmr[run].a, cmr[run].ice[0], axis, at);
    at[3] = cmr[run].size;
    if (!cmfx_eye(eye)) return 1;
    for (int k = 0; k < 3; k++) {
        f32 d = 0.f;
        for (int i = 0; i < 3; i++) d += (eye[i] - at[i]) * axis[k][i];
        n += d * d; round += d * d * half[k] * half[k]; corner += fabsf(d) * half[k];
    }
    /* (how far it reaches to the camera, of what it may: its edges are cut, between a ball and a box) */
    const f32 reach = n > 1.f ? .5f * (sqrtf(round) + corner) / (.8f * n) : 0.f;
    if (reach > 1.f) at[3] /= reach;
    return reach <= cmr[run].ice[2][0];
}
/* a key on one Pokemon, or (foe) on the field between the two sides */
static int cmfx_play(gptr out, gptr foe, const CmKey* key)
{
    MvActor a[2];
    G8DMon* m = g8d_mon(out);
    int room = 0;
    if (!m || !cmfx_measure(a, out) || (foe && !cmfx_measure(a + 1, foe))) return -1;
    for (int i = 0; i < DX_RUNS; i++) if (!dxr[i].on || dxr[i].mode == 5) room = 1;
    if (!room) return -1;                       /* (a move and an entrance: they go first) */
    const int r = dxh_start(m, key->name, 5, foe ? foe : out);
    if (r < 0) return -1;
    memset(cmr + r, 0, sizeof cmr[r]);
    cmr[r].key = key;
    cmr[r].self = !foe;
    cmr[r].giant = g8d_active(foe ? foe : out);
    f32 at[2][3], dir[3] = { -a[0].feet[0], 0.f, -a[0].feet[2] };
    memcpy(at[0], a[0].feet, 12);
    if (foe && cmfx_side((u32)side_of_out(out), at[0]) && cmfx_side((u32)side_of_out(foe), at[1]))
        for (int k = 0; k < 3; k += 2) dir[k] = at[1][k] - at[0][k];
    f32 d = mvpose_len(dir);
    if (d < 1.f) { dir[0] = d = 1.f; dir[2] = 0.f; }
    cmr[r].gap = foe ? d : d > 1.f ? 2.f * d : 100.f;
    for (int k = 0; k < 3; k += 2) {
        a[0].front[k] = dir[k] / d;
        a[1].front[k] = -a[0].front[k];
        cmr[r].mid[k] = at[0][k] + .5f * cmr[r].gap * a[0].front[k];
        cmr[r].fz[k] = -a[0].front[k];
    }
    cmr[r].fx[0] = cmr[r].fz[2]; cmr[r].fx[2] = -cmr[r].fz[0];
    if (!foe) {                                 /* (one alone: as it stands, in a double battle straight ahead and not toward the field's middle) */
        const f32 yaw = rdf32(a[0].model + 0x28), sn = sinf(yaw), cs = cosf(yaw);
        if (isfinite(yaw) && sn * a[0].front[0] + cs * a[0].front[2] > .3f) { a[0].front[0] = sn; a[0].front[2] = cs; }
    }
    for (int w = 0; w < (foe ? 2 : 1); w++) mvpose_body(a + w);
    cmr[r].big = cmr[r].giant && !strcmp(key->name + strlen(key->name) - 2, "-g");
    cmr[r].large = !key->field && !cmr[r].big && fmaxf(a[0].height, .7f * a[0].wide) > CM_LARGE;
    cmr[r].nut = (u8)cmfx_nut(key);
    cmr[r].size = key->field ? .1f : cmfx_size(a, cmr[r].big, key->round || cmr[r].nut);        /* (of the field's, only what hangs on the camera asks for it) */
    /* (Aqua Ring and the like at the end of a turn, on a very small body: by that body's own measure, as mvpose_fx has it for a move's) */
    if (!key->field && !cmr[r].big && !strcmp(key->name, "common-heal") && !dmh_off("COLO_MOVES_FX_TINY"))
        cmr[r].size = fminf(cmr[r].size, .115f * powf(fmaxf(a->height, .7f * a->wide) / 13.f, .6f));
    if (cmr[r].nut && !cmr[r].big) cmr[r].size = fminf(cmr[r].size, cmfx_cm(a->model));
    cmr[r].way[0] = a->front[0]; cmr[r].way[1] = a->front[2];
    memcpy(cmr[r].a, a, sizeof a);
    if ((strcmp(key->name, "common-freeze") || !cmfx_ice(r)) && key->round && !cmr[r].large) cmr[r].size *= cmfx_round(r, key->round * cmr[r].size);
    /* the player's regular pass for a move, its clocks and units: as moves_fx.inc has it */
    dxh_w(r, DX_W_MODE, 3);
    dxh_w(r, DX_W_HDR, (dxh_rw(r, DX_W_HDR) & ~(1u << 31)) | 1u << 26 | 1u << 27 | 1u << 30 | (dmh_off("COLO_GMAXMOVES_FADE") ? 1u << 31 : 0u));
    if (dmh.on) dmh_w(r, DMH_UNITMODE, 1);
    g8s_next_gain = dxh_env("COLO_COMMON_FX_GAIN", dxh_env("COLO_MOVES_FX_GAIN", 1000.0f)) / 1000.0f;
    g8s_play(key->name, side_of_out(out) == 0 ? 0 : 1, 0, strncmp(key->name, "move-", 5) ? 100000 : 70, 2);     /* (to its own end: some sound on after their picture; of a move's, lent to the doll, its smoke's alone) */
    dxh_update(0);
    if (cmfx_log()) {
        extern u32 colo_retrace_count(void);
        colo_log("common fx: %s starts at retrace %u step %u: Pokemon %08x side %d at %.1f %.1f %.1f, %.2f high, %.2f wide, lane %.1f size %.4f front %.2f %.2f%s%s\n", key->name,
                 colo_retrace_count(), g8d_now(), out, side_of_out(out), (double)a[0].feet[0], (double)a[0].feet[1], (double)a[0].feet[2], (double)a[0].height,
                 (double)a[0].wide, (double)cmr[r].gap, (double)cmr[r].size, (double)a[0].front[0], (double)a[0].front[2], cmr[r].giant ? ", a giant" : "", cmr[r].large ? ", large" : "");
    }
    return r;
}

/* the key of this name on this Pokemon (or on the field, if it is one of those): the one that plays, 0: none, XD's own */
static const CmKey* cmfx_start(gptr out, const char* base)
{
    extern int colo_battle_skips(void);         /* host/battlespeed.c: COLO_BATTLE_SPEED=skip */
    const CmKey* key = 0;
    if (!out || !base || colo_battle_skips()) return 0;
    if (g8d_active(out)) {
        char name[32];
        snprintf(name, sizeof name, "%s-g", base);
        if (dxh_place_key(name)) key = cmfx_key(name);
    }
    if (!key && dxh_place_key(base)) key = cmfx_key(base);
    if (!key) return 0;
    if (key->field) {
        f32 p[3];
        const gptr ours = cmfx_side(0, p), theirs = cmfx_side(1, p);
        return cmfx_play(ours && theirs ? ours : out, ours && theirs ? theirs : 0, key) < 0 ? 0 : key;
    }
    return cmfx_play(out, 0, key) < 0 ? 0 : key;
}

#if COLO_XD
int colo_doll_still(gptr out);          /* (host/xd/doll_scene.inc: it is behind its Substitute) */
#else
#define colo_doll_still(out) 0
#endif
/* the Pokemon's own part: it flinches, or stands still */
static void cmfx_motion(int r, int f)
{
    const CmKey* key = cmr[r].key;
    MvActor* a = cmr[r].a;
    if (!mvpose_matches(a)) { cmr[r].held = 0; return; }
    const int frozen = rd8(a->seq + 0x54) & 4, quiet = dmh_off("COLO_MOVES_FX_MOTIONS");
    if (key->flinch >= 0 && !cmr[r].flinched && f >= key->flinch) {
        cmr[r].flinched = 1;
        if (!frozen && !quiet && rd8(a->seq + 6) && !colo_doll_still(a->actor)) mvfx_motion(a->actor, mvfx_section(3), key->name);
    }
    if (key->still && !cmr[r].held && f < key->still && !frozen && !quiet) {
        cmr[r].own = GSmodelGetAnimRate(a->model);
        if (isfinite(cmr[r].own) && cmr[r].own > 0.f) { cmr[r].held = 1; GSmodelSetAnimRate(a->model, 0.f); }
    } else if (cmr[r].held && f >= key->still) {
        if (GSmodelGetAnimRate(a->model) == 0.f) GSmodelSetAnimRate(a->model, cmr[r].own);
        cmr[r].held = 0;
    }
}
/* A sleeper has a sign of the game's own for as long as it sleeps, letters over its head (ModelSequence::Sleep; Sword's effect is a short one).
 * It is away while Sword's letters rise, and begins anew when they are over, if it still sleeps */
static void cmfx_sign(int r, int over)
{
    extern void GSparticleDestroyGenerator(gptr generator, u8 now);
    extern void Sequence_SetStatus(gptr seq, u8 status);
    const gptr seq = cmr[r].a[0].seq;
    if (strncmp(cmr[r].key->name, "common-sleep", 12) || !mvpose_matches(cmr[r].a) || rd32(seq + 8) != 1) return;
    if (over) {
        if (cmr[r].sign && (rd8(seq + 0x54) & 2) && rd8(seq + 6)) Sequence_SetStatus(seq, 1);
        cmr[r].sign = 0;
    } else if (rd32(seq + 0xB8)) {
        GSparticleDestroyGenerator(rd32(seq + 0xB8), 1);
        wr32(seq + 0xB8, 0);
        cmr[r].sign = 1;
    }
}
/* each step (dxh_update, after the words every run has) */
static void cmfx_frame(int r, s32 f)
{
    if (!cmr[r].key) return;
    const MvActor *u = cmr[r].a, *t = cmr[r].a + (cmr[r].self ? 0 : 1);
    const f32 *way = cmr[r].way, ex[3] = { u->front[2], 0.f, -u->front[0] }, nx[3] = { way[0], 0.f, way[1] }, nz[3] = { -way[1], 0.f, way[0] };
    const int nut = cmr[r].nut && !cmr[r].big;                  /* (its long side to the shot from the side, and the end that is bitten off at the mouth) */
    dxh_v(r, DX_W_EX, nut ? nx : ex); dxh_v(r, DX_W_EZ, nut ? nz : u->front);
    dxh_v(r, DX_W_FEET, u->feet); dxh_v(r, DX_W_OG, u->feet);
    dxh_v(r, DX_W_TFEET, t->feet); dxh_v(r, DX_W_TEZ, t->front);
    dxh_f(r, DX_W_HNOW, u->height); dxh_f(r, DX_W_HFULL, u->height); dxh_f(r, DX_W_THEIGHT, t->height);
    dxh_f(r, DX_W_UG, cmr[r].size);
    dxh_w(r, DX_W_TSIZE, cmr[r].giant ? 62 : 63);
    cmfx_motion(r, f);
    cmfx_sign(r, 0);
}
/* a run is over (dxh_free) */
static void cmfx_released(int r)
{
    if (cmr[r].key) cmfx_sign(r, 1);
    if (dxr[r].cam) { dxh_w(r, DX_W_CAM_ON, 2); dxr[r].cam = 0; colo_dmxfx_camera(); dxh_others(0, 0, 1); }     /* (another run takes its place: cmfx_hold) */
    if (cmr[r].held && mvpose_matches(cmr[r].a) && GSmodelGetAnimRate(cmr[r].a[0].model) == 0.f) GSmodelSetAnimRate(cmr[r].a[0].model, cmr[r].own);
    if (cmr[r].key && cmfx_log()) colo_log("common fx: %s over at tick %d\n", cmr[r].key->name, (int)(g8d_now() - dxr[r].t0));
    memset(cmr + r, 0, sizeof cmr[r]);
}
/* the player asks (move_points.inc, move_motion.inc): a point of the body, and where a set stands that is x y z centimetres (to the
 * side, up, ahead) from one. It stays where its point was when it began; the Pokemon's flinch does not take it along */
static int cmfx_point(u32 run, u32 who, u32 point, f32* out)
{
    const int w = cmr[run].self ? 0 : who == 1;
    return mvpt_world(2 + 2 * (int)run + w, cmr[run].a + w, point, out);
}
/* the game's camera now, and where it stands */
static gptr cmfx_eye(f32 eye[3])
{
    extern gptr GScameraGetActiveCamera(void);
    extern void GScameraGetPosition(gptr camera, gptr position);
    const gptr camera = GScameraGetActiveCamera();
    if (!camera || !dxh.scratch) return 0;
    GScameraGetPosition(camera, dxh.scratch);
    for (int k = 0; k < 3; k++) eye[k] = rdf32(dxh.scratch + 4 * k);
    return camera;
}
/* its picture shows the Pokemon: the middle of it, and not from far away */
static int cmfx_shown(gptr out)
{
    extern gptr GScameraGetMatrixPtr(gptr camera);
    extern void GScameraGetPerspective(gptr camera, gptr fov, gptr aspect, gptr near, gptr far);
    MvActor a;
    f32 v[3];
    const gptr camera = cmfx_eye(v), view = camera ? GScameraGetMatrixPtr(camera) : 0;
    if (!view || !cmfx_measure(&a, out)) return 1;
    GScameraGetPerspective(camera, dxh.scratch, dxh.scratch + 4, 0, 0);
    for (int k = 0; k < 3; k++)
        v[k] = rdf32(view + 16 * k) * a.feet[0] + rdf32(view + 16 * k + 4) * (a.feet[1] + .5f * a.height) + rdf32(view + 16 * k + 8) * a.feet[2] + rdf32(view + 16 * k + 12);
    const f32 half = -v[2] * tanf(.5f * .017453293f * rdf32(dxh.scratch));      /* half the picture's height there */
    return half > 0.f && fabsf(v[1]) < .8f * half && fabsf(v[0]) < .8f * rdf32(dxh.scratch + 4) * half && fmaxf(a.height, 3.f) > .15f * half;
}
/* An attack's last picture stays for the effect of the line that follows, if the Pokemon is in it: until the effect is over or something
 * else has a shot to show. A shot of the game's own is loaded first, three or four pictures, and they were of the attacker again. Some
 * lines open with the blow (a Focus Sash) while the shots go on: then it is the picture these end with. shown: 0 not in it, 1 as far as
 * can be told yet, 2 it stays in any case */
static struct { gptr out; const CmKey* key; u32 view[7], until; u8 shown, on, gap; } cm_late;  /* (gap, until: cmfx_gap) */
static u16 cm_who;              /* who stands in an attack's picture, of the battle's twelve places (a trainer and two Pokemon each) */
static u32 cm_drawn;            /* until this step everybody shown is drawn, whatever the last picture's camera could see */
/* the attack's last picture so far: whose shots, 1 + its run. in (two against two, its last step): 1 nobody is let in again, 2 everybody */
static struct { u32 view[7]; u8 run, in; } cm_last;
static gptr cmfx_place(int k) { const gptr seq = rd32(0x80478170u + 16 * (k / 3) + 4 * (k % 3)); return seq && rd8(seq + 6) ? seq : 0; }
static void cmfx_view_of(int r, u32 view[7], int back)
{
    for (u32 i = 0; i < 7; i++) {
        const u32 w = i < 3 ? DX_W_CAM_EYE + i : i < 6 ? DX_W_CAM_AT + i - 3 : DX_W_CAM_FOV;
        if (back) dxh_w(r, w, view[i]); else view[i] = dxh_rw(r, w);
    }
}
static void cmfx_view(int r, int back) { cmfx_view_of(r, cm_late.view, back); }
static int cmfx_seen(gptr out)
{
    const gptr seq = out ? fightOutPokemon_GetSequencePtr(out) : 0;
    return seq && rd8(seq + 6) && cmfx_shown(out);
}
/* The attack's end shows everybody again: in the picture that stays nobody comes in */
static void cmfx_alone(void)
{
    extern void Sequence_SetVisibility(gptr seq, u32 visible);
    const gptr its = cm_late.out ? fightOutPokemon_GetSequencePtr(cm_late.out) : 0;
    for (int k = 0; k < 12; k++) {
        const gptr seq = cmfx_place(k);
        if (!seq || cm_who >> k & 1 || seq == its || (dxh_hidden[k] && dxh_hidden[k] != seq)) continue;
        Sequence_SetVisibility(seq, 0);
        dxh_hidden[k] = seq;
    }
}
/* (move_motion.inc) XD draws whom the last picture's camera could see: nobody may be missing in a picture that stays, nor in the first after it */
static int cmfx_needs_draw(gptr model)
{
    if (!cm_late.on && cm_late.shown != 2 && (s32)(cm_drawn - g8d_now()) < 0) return 0;
    for (int k = 0; k < 12; k++) if (cmfx_place(k) && dxh_model_of_seq(cmfx_place(k)) == model) return 1;
    return 0;
}
/* The script goes on one step before the attack's own shots let the camera go. When a line is the next thing it asks for, they let go
 * now: so what the game's own camera shows is seen (a user, whose target the line is about), and a new shot is not taken back a step
 * later. 0: shots of an attack that still goes on; 2: some have let go now, or a picture that stayed for another line */
static void cmfx_hold_off(void);
static int cmfx_let_go(void)
{
    int was = 1;
    if (cm_late.gap > DX_RUNS) cmfx_hold_off();         /* (Ultra Sun's: the battle's own view as it rests) */
    if (cm_late.gap) {                      /* (the picture stands between the attack and this line) */
        dxh_w(cm_late.gap - 1, DX_W_CAM_ON, 2); cm_late.gap = 0;
        colo_dmxfx_camera();
        return 2;
    }
    for (int r = 0; r < DX_RUNS; r++) {
        DxhRun* x = &dxr[r];
        if (!x->on || !x->cam) continue;
        cmfx_view(r, 0);
        if (x->mode == 4 ? mv.r == r && !mvtime_over((s32)(g8d_now() + 1 - mv.started)) : x->mode != 5 && (x->mode != 3 || !dxh_rw(r, DX_W_DONE))) return 0;
        was = 2;
        dxh_w(r, DX_W_CAM_ON, 2); x->cam = 0;
        colo_dmxfx_camera();
        dxh_hud(1);
    }
    return was;
}
static void cmfx_late(gptr out, const CmKey* key, int sure) { cm_late.out = out; cm_late.key = key; cm_late.shown = sure ? 2 : (u8)cmfx_seen(out); cm_late.on = 0; }
/* it goes now */
static void cmfx_hold_off(void)
{
    if (cm_late.on || cm_late.shown == 2) { dxh_others(0, 0, 1); cm_drawn = g8d_now() + 1; }
    for (int r = 0; cm_late.on && r < DX_RUNS; r++) {
        if (cm_late.gap ? r != cm_late.gap - 1 : dxr[r].mode != 5 || !dxr[r].cam) continue;
        dxh_w(r, DX_W_CAM_ON, 2);
        if (!cm_late.gap) dxr[r].cam = 0;
        colo_dmxfx_camera();
    }
    memset(&cm_late, 0, sizeof cm_late);
}
/* The battle's script is about to show something on a Pokemon with a shot of its own: it is at that command (whose sequence is being
 * loaded), or still at its wait for the attack's end and gets there without a step in between. line: or it says one that a key goes with */
static int cmfx_follows(int line)
{
    gptr at = rd32(A_PC);
    for (int i = 0; at && i < 8; i++) {
        const u32 op = rd8(at), n = rd8(at + 1);
        if (op == 0x0B && n >= 4 && !i) at += 2;        /* (the wait) */
        else if (op == 0x2F) at += 6;                   /* (a value is set: which condition, which stat) */
        else if (op == 0x48) at++;
        else if (op == 0xE1) at += 2;                   /* (Natural Cure's turn, before Roar's target is called back) */
        else if (op == 0x46) {
            const u32 effect = rd8(at + 2);
            return effect == 1 || effect == 7 || effect == 9 || effect == 0x0E || effect == 0x15 || effect == 0x17 || effect == 0x18 ||
                   effect == 0x1A || effect == 0x1B || effect == 0x23 || effect == 0x24;
        } else if (op == 0x11 && line) {
            const u32 message = dxh_be32(G(at + 1));
            for (u32 k = 0; k < sizeof cm_lines / sizeof *cm_lines; k++) if (cm_lines[k].message == message) return !cm_lines[k].field;
            return 0;
        } else return op == 0x17 || op == 0x49 || op == 0x59 || (op >= 0x65 && op <= 0x67);     /* (a move's condition; a stat; Roar's target goes back; a condition's own) */
    }
    return 0;
}
/* Between an attack and what comes of it (Toxic: "is badly poisoned!") XD loads the sequence that shows it, four or five pictures, and
 * the battle's own view, of the attacker, was seen in them. The attack's last picture stays until that sequence begins (or a message
 * opens, or the script goes on to something else: colo_common_fx_step) */
static int cmfx_gaps(void) { static int on = -1; if (on < 0) on = cmfx_on() && !dmh_off("COLO_COMMON_FX_GAP"); return on; }
static u16 cmfx_there(void) { u16 who = 0; for (int i = 0; i < 12; i++) if (cmfx_place(i)) who |= (u16)(1u << i); return who; }
static void cmfx_gap(int k)
{
    if (cm_last.in == 2) cm_who = cmfx_there();
    memset(&cm_late, 0, sizeof cm_late);
    memcpy(cm_late.view, cm_last.view, sizeof cm_late.view);
    cm_late.on = 1; cm_late.gap = (u8)(k + 1); cm_late.until = g8d_now() + 40u;
    cmfx_view(k, 1);
    dxh_w(k, DX_W_CAM_ON, 1);
    cmfx_alone();
    if (cmfx_log()) colo_log("common fx: the attack's last picture stays at step %u, the script at %02x %02x %02x, with %03x\n", g8d_now(), rd8(rd32(A_PC)), rd8(rd32(A_PC) + 1), rd8(rd32(A_PC) + 2), cm_who);
}
/* (xd_zfx.inc) A move of Ultra Sun's player ends: its last view stays by itself till the next shot, but whom it had kept out of it stood in it
 * again (a Wailord before the lens). 1: they stay away as in a gap (gap: DX_RUNS + 1, no run's camera). seq, seen: its user and target,
 * and whether it showed them last; with neither in sight (a cube stood for the user) both come back */
static int cmfx_rests(const gptr seq[2], const u8 seen[2])
{
    if (!cmfx_gaps() || cm_late.out || cm_late.on || !cmfx_follows(1)) return 0;
    for (int i = 0; i < DX_RUNS; i++) if (dxr[i].on && dxr[i].cam) return 0;
    cm_who = 0;
    for (int k = 0; k < 12; k++) {
        const gptr one = rd32(0x80478170u + 16 * (k / 3) + 4 * (k % 3));
        const int its = one && (one == seq[0] || one == seq[1]);
        if (its ? seq[0] == seq[1] || seen[one == seq[1]] || !(seen[0] | seen[1]) : cmfx_place(k) != 0) cm_who |= (u16)(1u << k);
    }
    memset(&cm_late, 0, sizeof cm_late);
    cm_late.on = 1; cm_late.gap = DX_RUNS + 1; cm_late.until = g8d_now() + 40u;
    if (cmfx_log()) colo_log("common fx: the move's last view stays at step %u, the script at %02x %02x %02x, with %03x\n", g8d_now(), rd8(rd32(A_PC)), rd8(rd32(A_PC) + 1), rd8(rd32(A_PC) + 2), cm_who);
    return 1;
}
/* each step of it; 0: something else has the camera or its run now */
static int cmfx_gap_on(void)
{
    const int k = cm_late.gap - 1;
    int other = 0;
    for (int i = 0; i < DX_RUNS; i++) other |= dxr[i].on && (dxr[i].cam || (i == k && dxr[i].mode != 4));
    if (!other) { cmfx_alone(); return 1; }
    if (k < DX_RUNS && (!dxr[k].on || !dxr[k].cam)) dxh_w(k, DX_W_CAM_ON, 0);
    memset(&cm_late, 0, sizeof cm_late);
    return 0;
}
/* (gen8_dmxfx.inc: each step, just before the camera is set) */
static void cmfx_hold(void)
{
    const int gaps = cmfx_gaps();
    int r = DX_RUNS - 1, shots = -1, closed = 0;
    if (cm_late.gap && cmfx_gap_on()) return;
    for (int k = 0; k < DX_RUNS; k++) {
        const DxhRun* x = &dxr[k];
        if (!x->on || !x->cam || x->mode < 3 || x->mode > 4) continue;
        closed = x->mode == 4 ? mvd.on && mvd.closed : x->closing;              /* (its last step: everybody is shown again) */
        if (closed && gaps && cm_last.run == k + 1 && !cm_late.out) {
            cm_last.in = cmfx_follows(1) ? 1 : 2;
            if (cm_last.in == 1) cmfx_alone();
        }
        if (closed) continue;
        cm_who = cmfx_there();
        if (x->mode != 4) continue;
        cm_last.run = (u8)(k + 1); cm_last.in = 0;
        cmfx_view_of(k, cm_last.view, 0);
    }
    if (cm_last.run && !(dxr[cm_last.run - 1].on && dxr[cm_last.run - 1].cam)) {        /* (its shots have ended in this step) */
        const int k = cm_last.run - 1;
        int go = gaps && !cm_late.out && dxh_rw(k, DX_W_CAM_ON) == 2 && (cm_last.in == 1 || cmfx_follows(0));
        if (dxr[k].on && !(mv.r == k && (s32)(g8d_now() - mv.started) + mve.ahead >= (s32)mv.frames)) go = 0;      /* (only for a while) */
        for (int i = 0; i < DX_RUNS; i++) if (dxr[i].on && dxr[i].cam) go = 0;
        if (go) cmfx_gap(k);
        memset(&cm_last, 0, sizeof cm_last);
        if (go) return;
    }
    if (!cm_late.out) return;
    while (r >= 0 && !(cmfx_owns(r) && cmr[r].key == cm_late.key && cmr[r].a[0].actor == cm_late.out)) r--;
    for (int k = 0; k < DX_RUNS; k++) if (k != r && dxr[k].on && dxr[k].cam) shots = k;
    if (r >= 0 && shots < 0 && cm_late.on) {
        if (cmfx_left(r) > 1) cmfx_alone();
        else dxh_others(0, 0, 1);                       /* (its last step: who is shown now is drawn from the next picture on) */
        return;
    }
    if (r >= 0 && shots >= 0 && !cm_late.on) {
        cmfx_view(shots, 0);
        if (closed && cm_late.shown) cmfx_alone();
        return;
    }
    if (r < 0 || cm_late.on || !cm_late.shown) {        /* over, another attack's shots, or it isn't in the picture */
        if (r >= 0 && cm_late.on) { dxh_w(r, DX_W_CAM_ON, 0); dxr[r].cam = 0; dxh_others(0, 0, 1); }
        memset(&cm_late, 0, sizeof cm_late);
        return;
    }
    for (int k = 0; k < DX_RUNS; k++) dxh_w(k, DX_W_CAM_ON, k == r);
    cmfx_view(r, 1);
    dxr[r].cam = 1; cm_late.on = 1;
    cmfx_alone();
    if (cmfx_log()) colo_log("common fx: %s: the last picture stays from tick %d, with %03x\n", cm_late.key->name, (int)(g8d_now() - dxr[r].t0), cm_who);
}
/* Out of the body, straight at the camera that shows it. The point where a body is struck or shielded (5) is on its front in Sword's
 * models; the joint that stands for it here is in its middle, where a round one (Blissey) hides all of a small hit. What stands in the
 * middle of a body, or on the floor under it, goes round it to some 40 or 60 cm (kept): a big one hides all of that too, so it stands that
 * much before it, and at least half the way. What is about the head (6: a sleeper's letters, an item) comes out of the head alone.
 * The body: its reach, width and height as half the axes of an egg, no deeper than it is high; or (skin > 0) its outermost points about
 * the way to the camera, asked for once in each shot (the body breathes).
 * A very big one (large 1, Wailord: Sword shows none so big) hides every point: what stands at any of them goes to its skin, but not nearer
 * to the camera than a third of the way; a giant's (large 2) may come as near, its shots stand close before it */
static void cmfx_before(const MvActor* a, CmSpot* s, f32 at[3], f32 kept, int level, f32 skin, int large)
{
    f32 eye[3], d[3], to[3], n = 0.f, far = 0.f, turned = 0.f;
    if (dmh_off("COLO_COMMON_FX_FRONT") || !cmfx_eye(eye)) return;
    for (int k = 0; k < 3; k++) {
        d[k] = k == 1 && level ? 0.f : eye[k] - at[k]; n += d[k] * d[k];
        to[k] = eye[k] - s->p[k]; far += to[k] * to[k];
    }
    n = sqrtf(n); far = sqrtf(far);
    if (!isfinite(n) || n < 1.f || !(far > 1.f)) return;
    for (int k = 0; k < 3; k++) { d[k] /= n; to[k] /= far; turned += to[k] * s->to[k]; }
    f32 deep = 0.f;
    if (skin > 0.f) {
        if (turned < .94f) { s->deep = colo_model_front(a->model, s->p, to, skin); s->told = 0; memcpy(s->to, to, sizeof s->to); }
        deep = s->deep;
    }
    if (!(deep > 0.f)) {
        if ((skin > 0.f && kept < 0.f) || !(a->reach > .1f && a->wide > .1f)) return;       /* (of the head: only by its own skin) */
        const f32 ahead = (d[0] * a->front[0] + d[2] * a->front[2]) / a->reach, aside = 2.f * (d[0] * a->front[2] - d[2] * a->front[0]) / a->wide;
        const f32 up = 2.f * d[1] / a->height;
        deep = 1.f / sqrtf(ahead * ahead + aside * aside + up * up);
        if (large != 1) deep = fminf(deep, .5f * a->height);
    }
    const f32 out = large ? fminf(deep, n - .35f * far) : fminf(skin > 0.f ? deep - fminf(fmaxf(kept, 0.f), .5f * deep) : deep - kept, .4f * n);
    if (!(out > 0.f)) return;
    for (int k = 0; k < 3; k++) at[k] += d[k] * out;
    if (cmfx_log() && !s->told) { s->told = 1; colo_log("common fx: %.1f before the body (its half %.1f), %.1f from the camera, at %.1f %.1f %.1f\n", (double)out, (double)deep, (double)n, (double)at[0], (double)at[1], (double)at[2]); }
}
static int cmfx_set_find(u32 run, u32 who, u32 point, f32 x, f32 y, f32 z, f32 unit, f32 got[5])
{
    got[4] = 1.f;
    if (who == 2) {                         /* (the field: 1 is a giant target's) */
        point &= 0xFF;
        extern f32 colo_move_field_unit(f32 lane, int giant, f32 high);     /* (host/move_camera_play.inc) */
        const f32 k = fminf(cmr[run].gap / (point ? MV_GIANT_LANE : 440.f), colo_move_field_unit(cmr[run].gap, point != 0, y));
        const f32 on = point ? (.5f - 220.f / MV_GIANT_LANE) * cmr[run].gap : 0.f;
        for (int j = 0; j < 3; j += 2) got[j] = cmr[run].mid[j] + on * cmr[run].fz[j] + k * (x * cmr[run].fx[j] + z * cmr[run].fz[j]);
        got[1] = cmr[run].a[0].feet[1] + k * y;
        got[3] = k;
        return 1;
    }
    const int w = cmr[run].self ? 0 : who == 1;
    const f32* front = cmr[run].a[w].front;
    point &= 0xFF;                          /* (the marks of colo_move_set_find: nobody walks here, so nothing goes along) */
    if (point == 34) point = 16;            /* (the ground under it) */
    if (point == 32) point = 0;             /* (the ground at its home) */
    if (point > 16) point = 5;              /* (30, 31: the front of the body too, one that does not go along; in the moves' table it is the mouth) */
    if (point == 15 && cmr[run].iced) {     /* (the block that holds the body) */
        f32 at[4];
        if (cmfx_ice_at(run, at)) { memcpy(got, at, sizeof at); return 1; }
        unit = cmr[run].plain;
    }
    CmSpot* s = &cmr[run].spot[w][point];
    if (!s->known) {
        if (!cmfx_point(run, who, point, s->p)) return 0;
        if (point == 15) {                      /* (the hip of a long low body, Gyarados', lies on the floor: half of what goes round it would be under it) */
            const f32 low = cmr[run].a[w].feet[1] + (cmr[run].big ? .33f * cmr[run].a[w].height : fminf(50.f * unit, .5f * cmr[run].a[w].height));  /* (a giant's: as Sword's own) */
            if (s->p[1] < low) s->p[1] = low;
        }
        if (point == 5 && cmr[run].big) {       /* (a giant's joint for it may hang low, lying Snorlax's at a quarter of its height: Sword has it at 0.41, most bodies at half) */
            const f32 low = cmr[run].a[w].feet[1] + .4f * cmr[run].a[w].height;
            if (s->p[1] < low) s->p[1] = low;
        }
        f32 mid[3];
        if (point == 0 && cmr[run].large && cmfx_point(run, who, 5, mid) && mid[1] - 90.f * unit > s->p[1]) s->p[1] = mid[1] - 90.f * unit;  /* (as high as the shot) */
        if (cmr[run].nut) s->deep = cmfx_muzzle(cmr[run].a + w, s->p, unit, cmr[run].big);
        s->known = 1;
        if (cmfx_log()) colo_log("common fx: %s: point %u at %.1f %.1f %.1f, a centimetre is %.4f, %.1f further ahead\n", cmr[run].key->name, point, (double)s->p[0], (double)s->p[1], (double)s->p[2], (double)unit, (double)s->deep);
    }
    const f32* p = s->p;
    got[0] = p[0] + unit * (z * front[0] + x * front[2]);
    got[1] = p[1] + unit * y;
    got[2] = p[2] + unit * (z * front[2] - x * front[0]);
    got[3] = unit;
    const MvActor* a = cmr[run].a + w;
    if (cmr[run].nut) {
        f32 eye[3], turn = 0.f;
        const f32 ahead = unit * z + s->deep, aside = unit * x;
        if (!cmr[run].big && cmfx_eye(eye)) {
            const f32 d[2] = { eye[0] - p[0], eye[2] - p[2] }, off = atan2f(d[0] * front[2] - d[1] * front[0], d[0] * front[0] + d[1] * front[2]);
            if (!s->side || fabsf(off) > .2f) s->side = off < 0.f ? -1 : 1;
            turn = -s->side * fmaxf(.7854f - fabsf(off), 0.f);
        }
        const f32 to = ahead * cosf(turn) - aside * sinf(turn), by = ahead * sinf(turn) + aside * cosf(turn);
        const f32 d[2] = { to * front[0] + by * front[2], to * front[2] - by * front[0] }, far = sqrtf(d[0] * d[0] + d[1] * d[1]);
        got[0] = p[0] + d[0];
        got[2] = p[2] + d[1];
        if (far > 1.e-3f && isfinite(far)) for (int k = 0; k < 2; k++) cmr[run].way[k] = d[k] / far;
        return 1;
    }
    if (cmr[run].large) cmfx_before(a, s, got, 0.f, 0, 40.f * unit, 1);
    else if (point == 5) cmfx_before(a, s, got, 0.f, 0, 0.f, cmr[run].big ? 2 : 0);
    else if (point == 6) cmfx_before(a, s, got, -1.f, 0, cmr[run].big ? .12f * a->height : 30.f * unit, cmr[run].big ? 2 : 0);
    else if (cmr[run].big) return 1;
    else if (point == 15) cmfx_before(a, s, got, 40.f * unit, 0, 40.f * unit, 0);
    else if (point == 0 || point == 16) cmfx_before(a, s, got, 60.f * unit, 1, 0.f, 0);
    return 1;
}

/* ---- the game's sequences ---- */
extern u32 colo_battle_msgs_closed(void);       /* host/battlespeed.c: how many battle messages have closed */
extern int colo_battle_msg_up(void);
enum { CM_SEQS = 8 };
static struct {
    gptr seq;
    u32 id, kind, t0, closed;
    int quiet;                  /* the key plays in its place */
    s32 ticks, own;             /* the key's length, and at most how long the game's own is */
    u8 silent;                  /* no message goes with it */
} cms[CM_SEQS];
static int cmfx_seq(gptr seq)
{
    for (int i = 0; i < CM_SEQS; i++) if (seq && cms[i].seq == seq) return i;
    return -1;
}
/* how long the game's own sequence is, in ticks: until its timer runs out (a camera part of kind 0; most have one), or else as long as
 * its Pokemon's motion (WazaSequence::GetTime, 3) or its longest part, which only it knows: four seconds at most */
static s32 cmfx_own(gptr seq)
{
    const gptr owner = rd32(seq + 0x24), slots = owner && rd32(owner + 8) == 1 ? rd32(owner + 0x9C) : 0;
    const u32 sec = rd8(seq + 0x13);
    f32 t = rdf32(seq + 4);
    for (gptr e = rd32(seq + 0x20); e; e = rd32(e + 0x24))
        if (rd32(e + 0xC) == 1 && !rd32(e + 0x30)) {
            const f32 end = rdf32(e + 0x1C) + rdf32(e + 0x34);
            if (end > 0.f && end < 20.f) return (s32)(60.f * end + .5f);
        }
    if (slots && sec && sec <= 16) {
        const s32 n = (s32)rd32(slots + 0xD0 * sec + 4);
        if (n >= 0 && n < 8) t += rdf32(slots + 0xD0 * sec + 0xC + 4 * (u32)(n + 1));
    }
    return t > 0.f && t < 20.f ? (s32)(60.f * t + .5f) : 240;
}
/* (the log) a message's words, " (..)" */
static const char* cmfx_words(u32 message, char* out, u32 size)
{
    const gptr text = message ? GSmsgGetGSchar(message) : 0;
    u32 n = 0;
    out[0] = 0;
    if (!text) return out;
    out[n++] = ' '; out[n++] = '(';
    for (u32 at = 0; at < 0x200 && n + 6 < size;) {
        const u16 c = rd16(text + at);
        if (!c) break;
        at += 2;
        if (c != 0xFFFF) { out[n++] = c < 0x7F ? (char)c : '?'; continue; }
        const u8 control = rd8(text + at);
        at += cmfx_control(control);
        if (control) n += (u32)snprintf(out + n, size - n, "{%02x}", control);
        else out[n++] = ' ';
    }
    out[n++] = ')'; out[n] = 0;
    return out;
}
static void cmfx_watch(gptr seq, int camera)
{
    char line[900];
    int n = snprintf(line, sizeof line, "common fx: sequence %x kind %u on %08x at step %u: section %u flags %08x camera %d(%x) time0 %.2f own %d:",
                     rd16(seq + 0xC), rd8(seq + 0xE), rd32(seq + 0x24), g8d_now(), rd8(seq + 0x13), rd32(seq + 8), camera, rd32(seq + 0x1C), (double)rdf32(seq + 4),
                     cmfx_own(seq));
    for (gptr e = rd32(seq + 0x20); e && n < 700; e = rd32(e + 0x24)) {     /* (a part's own text is up to 200 long: past the end of `line` the next one would be written behind it) */
        const u32 kind = rd32(e + 0xC);
        n += snprintf(line + n, sizeof line - (size_t)n, " %u@%.2f", kind, (double)rdf32(e + 0x1C));
        if (kind == 1) n += snprintf(line + n, sizeof line - (size_t)n, "(%u %.2f)", rd32(e + 0x30), (double)rdf32(e + 0x34));
        if (kind == 6 || kind == 5) n += snprintf(line + n, sizeof line - (size_t)n, "(%x)", rd32(e + 0x30));
        if (kind == 4) {                /* its colours: from, to, seconds */
            const gptr keys = rd8(e + 0x40) ? rd32(e + 0x34) : 0, fx = rd32(e + 0x30);
            n += snprintf(line + n, sizeof line - (size_t)n, "(type %u, %.2f s, %08x %08x %08x", rd8(e + 0x41), (double)rdf32(e + 0x38), fx ? rd32(fx + 0x10) : 0, fx ? rd32(fx + 0x14) : 0, fx ? rd32(fx + 0x18) : 0);
            for (u32 k = 0; keys && k < rd8(e + 0x3C) && k < 8 && n < 800; k++)
                n += snprintf(line + n, sizeof line - (size_t)n, "; %02x%02x%02x%02x %02x%02x%02x%02x %.2f", rd8(keys + 16 * k), rd8(keys + 16 * k + 1), rd8(keys + 16 * k + 2), rd8(keys + 16 * k + 3),
                              rd8(keys + 16 * k + 4), rd8(keys + 16 * k + 5), rd8(keys + 16 * k + 6), rd8(keys + 16 * k + 7), (double)rdf32(keys + 16 * k + 8));
            n += snprintf(line + n, sizeof line - (size_t)n, ")");
        }
    }
    colo_log("%s\n", line);
}
/* (COLO_COMMON_FX_LOG=2: all the game's battle messages, once) */
static void cmfx_list(void)
{
    static int done;
    char text[200];
    if (done || cmfx_log() < 2) return;
    done = 1;
    for (u32 m = 0x4E20; m < 0x5020; m++) if (cmfx_words(m, text, sizeof text)[0]) colo_log("common fx: line %x%s\n", m, text);
}
/* the key plays in the sequence's place */
static void cmfx_quiet(int i, gptr seq, const CmKey* key, int silent)
{
    cms[i].seq = seq; cms[i].id = rd16(seq + 0xC); cms[i].kind = rd8(seq + 0xE); cms[i].t0 = g8d_now();
    cms[i].quiet = 1;
    cms[i].ticks = key->ticks;
    cms[i].own = cmfx_own(seq);
    cms[i].silent = (u8)silent;
    cms[i].closed = colo_battle_msgs_closed();
}
static const CmKey* cm_shot;    /* a sequence is being started for its camera alone, with this key */
static gptr cm_sun;             /* the sequence of a sun that has just begun (cmfx_sun) */
/* a sequence of the game's is about to start in a battle (WazaSequence_Start) */
void colo_common_fx_begin(gptr seq, int camera)
{
    const u32 id = rd16(seq + 0xC), kind = rd8(seq + 0xE);
    int i = cmfx_seq(seq);
    if (seq == cm_sun) cm_sun = 0;              /* (another one where the sun's was) */
    if (camera || cm_late.gap || (kind == 4 && cm_late.on && cmfx_out(rd32(seq + 0x24)) != cm_late.out)) cmfx_hold_off();
    if (i >= 0) memset(cms + i, 0, sizeof cms[i]);              /* (played again, or another one where that was) */
    for (int k = 0; i < 0 && k < CM_SEQS; k++) if (!cms[k].seq) i = k;
    if (cmfx_log()) { cmfx_list(); cmfx_watch(seq, camera); }
    if (i < 0) return;
    if (cmfx_log()) { cms[i].seq = seq; cms[i].id = id; cms[i].kind = kind; cms[i].t0 = g8d_now(); }
    if (!cmfx_on() || (kind == 4 && cmfx_kept(id)) || !dxh_open()) return;
    CmNext next;
    if (cm_shot) {                              /* (only for its camera: the key plays already) */
        if (cmfx_log()) colo_log("common fx: the shot for %s\n", cm_shot->name);
        cmfx_aside(seq, cm_shot);
        cmfx_quiet(i, seq, cm_shot, 1);
        return;
    }
    cmfx_next(&next);
    const char* base = cmfx_pick(id, kind, &next);
    if (id != 0x2D) base = cmfx_way(base, cmfx_out(rd32(seq + 0x24)));          /* (Curse: both ways at once) */
    if (cmfx_log()) {
        char text[96];
        colo_log("common fx: asked by effect %x, message %x%s%s%s%s%s: %s\n", next.anim, next.message, cmfx_words(next.message, text, sizeof text), next.hp ? ", HP" : "",
                 next.icon ? ", its sign" : "", next.blink ? ", it blinks" : "", next.silent ? ", no message" : "", base ? base : "XD's own");
    }
    const CmKey* key = cmfx_start(base ? cmfx_out(rd32(seq + 0x24)) : 0, base);
    if (key) { cmfx_aside(seq, key); cmfx_quiet(i, seq, key, next.silent); }
}
/* the Pokemon a message is about: the first it names */
static gptr cmfx_named(u32 message)
{
    const gptr text = GSmsgGetGSchar(message);
    for (u32 at = 0; text && at < 0x200;) {
        const u16 c = rd16(text + at);
        if (!c) break;
        at += 2;
        if (c != 0xFFFF) continue;
        const u8 control = rd8(text + at);
        const u32 who = control == 0x0F ? 0x11 : control == 0x10 ? 0x12 : control == 0x12 ? 0x16 : control == 0x1E ? 0x19 : 0;   /* (fightFloorDB.cpp, their targets) */
        if (who) return fightTargetGetPtrAsNowFightType(who, 0);
        at += cmfx_control(control);
    }
    return 0;
}
/* The sun begins: the game's own light of it, the one each turn's end shows (its sequence 0x7F), over the picture that is there, without its shot.
 * (Sword's is all in the light of its field, its effect alone a haze over a dark one) */
static void cmfx_sun(gptr out)
{
    extern gptr Sequence_LoadWaza(gptr seq, u32 id, u32 kind, u32 flag);
    extern void WazaSequence_Start(gptr waza, int camera);
    extern int colo_battle_skips(void);
    const gptr seq = out && !colo_battle_skips() ? fightOutPokemon_GetSequencePtr(out) : 0;
    const gptr waza = seq && rd8(seq + 6) ? Sequence_LoadWaza(seq, 0x7F, 4, 0) : 0;
    if (waza) WazaSequence_Start(waza, 0);
    cm_sun = waza;
    if (cmfx_log()) colo_log("common fx: the sun begins at step %u: %08x of %08x\n", g8d_now(), waza, out);
}
/* its light is over after some eighty steps, and the sequence goes on to a hundred and fifty: a battle that waits for it (Orichalcum Pulse) stood
 * still for a second and a half after the line had closed. So it ends with the last of its parts that can be seen, once the line is gone */
static void cmfx_sun_over(void)
{
    extern void WazaSequence_Stop(gptr seq);
    if (!cm_sun || colo_battle_msg_up()) return;
    for (gptr e = rd32(cm_sun + 0x20); e; e = rd32(e + 0x24)) {
        const u32 kind = rd32(e + 0xC), state = rd32(e + 0x18);         /* (battlespeed.c, parts_over: 1, 5 and 6 are its camera, sound and events) */
        if (kind != 1 && kind != 5 && kind != 6 && state != 2 && state != 0xFFFFFFFFu) return;
    }
    const gptr seq = cm_sun;
    cm_sun = 0;
    if (cmfx_log()) colo_log("common fx: the sun has been seen at step %u: its sequence ends\n", g8d_now());
    WazaSequence_Stop(seq);
}
/* a line says that a weather begins, and nothing else shows it: 1. On the one it comes from (the script's own Pokemon) */
static int cmfx_weather(u32 message)
{
    for (u32 k = 0; k < sizeof cm_weather / sizeof *cm_weather; k++) {
        if (cm_weather[k].message != message) continue;
        f32 p[3];
        if (!dxh_open() || dmh_off("COLO_COMMON_FX_WEATHER")) return 0;
        const gptr first = cmfx_side(0, p), its = fightFloorGetStatus(0, 0, 0x4B, 0);
        if (cm_weather[k].key) cmfx_start(first, cm_weather[k].key);
        else cmfx_sun(its ? its : first);
        return 1;
    }
    return 0;
}
/* the move that is being made has its own weather in the picture for a while yet, and the line comes at its beginning (Snowscape and Chilly
 * Reception: twenty ticks of 240 are gone, a snow of their own is falling): not a second one over it */
static int cmfx_own_weather(void)
{
    const int left = mv.r >= 0 && dxr[mv.r].on && dxr[mv.r].mode == 4 ? (int)mv.frames - (int)(g8d_now() - mv.started) : 0;
    if (left > 40 && cmfx_log()) colo_log("common fx: move-%u's own weather goes on for %d ticks\n", mv.nat, left);
    return left > 40;
}
/* a battle message opens (winMsgOpenFight and its like). The game shows nothing with these, so its camera may be on another Pokemon (in
 * love: on the one whose move it was): then it takes the game's shot for a Pokemon that something is said of (0x57, an attack that fails) */
static void cmfx_line(u32 message)
{
    const char* name = 0;
    int field = 0;
    f32 p[3];
    if (cmfx_weather(message)) { cmfx_hold_off(); return; }
    for (u32 k = 0; !name && k < sizeof cm_lines / sizeof *cm_lines; k++)
        if (cm_lines[k].message == message && !cmfx_untold(cm_lines[k].key)) { name = cm_lines[k].key; field = cm_lines[k].field; }
    if (!name) name = cmfx_unlit(message);
    if (!name) { if (cm_late.gap) cmfx_hold_off(); return; }
    if (!dxh_open()) return;
    const gptr out = field ? cmfx_side(0, p) : cmfx_named(message);
    const int seen = cmfx_seen(out);                            /* (in an attack's last picture, too) */
    if (message >= 0x4F2C && message <= 0x4F37 && cmfx_own_weather()) { cmfx_hold_off(); return; }
    const CmKey* key = cmfx_start(out, cmfx_way(name, out));
    if (!key || field) { cmfx_hold_off(); return; }
    const int was = cmfx_let_go();
    if (was != 1) cmfx_late(out, key, was);                     /* (if there will be a shot, until that begins) */
    if (!was || (was == 2 && seen)) return;
    if (!cmfx_shown(out)) {
        extern void fightSeqFightOutPokemonEffect(u16 id, gptr out, u8 wait, u8 open_menu);
        cm_shot = key;
        fightSeqFightOutPokemonEffect(0x57, out, 0, 1);
        cm_shot = 0;
    }
    cmfx_hold_off();
}
void colo_common_fx_message(u32 message)
{
    if (!cmfx_on()) return;
    cmfx_line(message);
    gptr out[4];
    cmfx_all(out);
    for (int k = 0; cmfx_log() && k < 4; k++) {         /* (a test's view: a value that changed without a light) */
        char text[96];
        const int way = cmfx_moved(out[k]);
        if (way && way != cmfx_lit(out[k])) colo_log("common fx: the values of %08x went %s with nothing to see before line %x%s\n", out[k], way > 0 ? "up" : "down", message, cmfx_words(message, text, sizeof text));
    }
    cmfx_settled(cmfx_about_value(message));
}
/* (WazaSequence::Start, Update, ApplyStop: series-xd 923) the key plays in this one's place */
u32 colo_common_fx_quiet(gptr seq) { const int i = cmfx_seq(seq); return i >= 0 && cms[i].quiet; }
/* and it isn't over yet */
u32 colo_common_fx_holds(gptr seq)
{
    const int i = cmfx_seq(seq);
    if (i < 0) return 0;
    const s32 f = (s32)(g8d_now() - cms[i].t0);
    if (f >= cms[i].own) return 0;
    if (f < cms[i].ticks || colo_battle_msg_up()) return 1;
    return !cms[i].silent && colo_battle_msgs_closed() == cms[i].closed;     /* (its message is still to come) */
}
static void cmfx_over(int i, const char* how)
{
    if (cmfx_log()) colo_log("common fx: sequence %x kind %u%s over after %d steps (%s)\n", cms[i].id, cms[i].kind, cms[i].quiet ? " (quiet)" : "", (int)(g8d_now() - cms[i].t0), how);
    memset(cms + i, 0, sizeof cms[i]);
}
void colo_common_fx_over(gptr seq) { const int i = cmfx_seq(seq); if (seq == cm_sun) cm_sun = 0; if (i >= 0) cmfx_over(i, "stopped"); }
/* once a frame (a test's view: the length of the game's own) */
void colo_common_fx_step(void)
{
    extern s32 wazaSequenceSysIsValidWaza(gptr seq);
    extern s32 WazaSequence_IsActive(gptr seq);
    if (cm_sun && !((wazaSequenceSysIsValidWaza(cm_sun) & 0xFF) && (WazaSequence_IsActive(cm_sun) & 0xFF))) cm_sun = 0;
    cmfx_sun_over();
    if (cm_late.out && !cm_late.on && cm_late.shown < 2) cm_late.shown = (u8)cmfx_seen(cm_late.out);   /* (the attack's picture that has just been drawn) */
    if (cm_late.gap && ((s32)(g8d_now() - cm_late.until) >= 0 || !cmfx_follows(0))) {
        if (cmfx_log()) colo_log("common fx: the script is at %02x at step %u: the battle's own view again\n", rd8(rd32(A_PC)), g8d_now());
        cmfx_hold_off();
    } else if (cm_late.gap) { cmfx_alone(); colo_dmxfx_camera(); }
    for (int i = 0; i < CM_SEQS; i++)
        /* (one the key plays for ends as the game stops it, which is when its late events happen: quietStop) */
        if (cms[i].seq && (!(wazaSequenceSysIsValidWaza(cms[i].seq) & 0xFF) || (!cms[i].quiet && !(WazaSequence_IsActive(cms[i].seq) & 0xFF)))) cmfx_over(i, "ended");
}
/* the battle ends */
static void doll_reset(void);           /* (host/xd/doll_scene.inc) */
static void cmfx_reset(void)
{
    doll_reset();
    if (cm_late.gap) cmfx_hold_off();
    memset(cms, 0, sizeof cms); memset(&cm_late, 0, sizeof cm_late); memset(&cm_last, 0, sizeof cm_last);
    cm_drawn = 0;
}
#endif
