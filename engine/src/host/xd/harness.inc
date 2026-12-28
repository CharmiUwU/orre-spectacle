/* Local exhibition driver for XD. Both teams, choices, and arena assignments
 * come from the generated tables. The battle engine validates each choice. */
#include <fcntl.h>
#include <time.h>

enum { H_TEAM = 6, H_REQS = 8, H_ARENAS = 192 };   /* (the list of arenas: the game's own 44 and every added stage) */
enum { H_ACT_NONE, H_ACT_MOVE, H_ACT_SWITCH, H_ACT_RUN };
enum { H_T_DEFAULT, H_T_FOE0, H_T_FOE1, H_T_ALLY, H_T_SELF };
enum { H_KIND_MOVE, H_KIND_SWITCH };

typedef struct {
    u32 species, level, item, ability, nature, friendship, form;
    int shiny, gender;            /* gender: -1 any, 0 male, 1 female */
    u32 moves[4], nmoves, ivs[6], evs[6];
    u32 shadow;                   /* a Shadow id (XD-001 is 73), 0 for none */
} HMember;

typedef struct {
    int id, side, slot, kind, answered, applied;
    gptr trainer, fop;
    int act, move_slot, pos, target, mega, zmove, dynamax;
} HReq;

static struct {
    int on, inited;
    int hello_sent, ready_sent, want_start, in_battle, setting_up, autoplay, auto_before, forfeit, ended;
    /* the battle asked for (start) and the one being played */
    HMember team[2][H_TEAM];
    int team_n[2], doubles, trainers[2], given_trainers;
    u32 arena, last_arena, bgm, seed;
    char match[64], format[16];
    int battles;
    int next_id, turn_seen, batch_turn, batch_made, batch_done[2];
    int turn_busy, idle_turns, stall_said;   /* (turns on end with no message and no request: h_batch, h_action) */
    HReq req[H_REQS];
    int nreq;
    u32 arenas[H_ARENAS];
    int narenas;
    char shot_dir[400];
    u32 ready_at;
    gptr text;                    /* a message's text, as GSmsgMakeGScharStr fills it in */
} hs = { .forfeit = -1 };

extern u32 VIGetRetraceCount(void);
static void h_pump(void);

/* ---- output ---- */

typedef struct { char* p; size_t n, cap; } HBuf;
static void hb_need(HBuf* b, size_t more)
{
    if (b->n + more + 1 <= b->cap) return;
    size_t cap = b->cap ? b->cap : 4096;
    while (cap < b->n + more + 1) cap *= 2;
    b->p = realloc(b->p, cap);
    b->cap = cap;
}
static void hb_add(HBuf* b, const char* s, size_t n) { hb_need(b, n); memcpy(b->p + b->n, s, n); b->n += n; b->p[b->n] = 0; }
static void hb_printf(HBuf* b, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
static void hb_printf(HBuf* b, const char* fmt, ...)
{
    char small[512];
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(small, sizeof small, fmt, args);
    va_end(args);
    if (n < 0) return;
    if (n < (int)sizeof small) { hb_add(b, small, (size_t)n); return; }
    hb_need(b, (size_t)n);
    va_start(args, fmt);
    vsnprintf(b->p + b->n, (size_t)n + 1, fmt, args);
    va_end(args);
    b->n += (size_t)n;
}
static void hb_str(HBuf* b, const char* s)
{
    hb_add(b, "\"", 1);
    for (const unsigned char* c = (const unsigned char*)(s ? s : ""); *c; c++) {
        if (*c == '"' || *c == '\\') { char e[2] = {'\\', (char)*c}; hb_add(b, e, 2); }
        else if (*c < 0x20) hb_printf(b, "\\u%04x", *c);
        else hb_add(b, (const char*)c, 1);
    }
    hb_add(b, "\"", 1);
}
static void hb_free(HBuf* b) { free(b->p); b->p = NULL; b->n = b->cap = 0; }

static void h_emit(HBuf* b)
{
    if (getenv("XD_HARNESS_LOG"))
        colo_log("harness: > %.*s%s\n", b->n > 600 ? 600 : (int)b->n, b->p, b->n > 600 ? "..." : "");
    hb_free(b);
}

static int h_choose_id = -1;   /* (the request a choose answers: its errors name it, as a reply can come after the next request) */
static void h_error(const char* cmd, const char* message)
{
    HBuf b = {0};
    hb_add(&b, "{\"ev\":\"error\",\"cmd\":", 20); hb_str(&b, cmd);
    hb_add(&b, ",\"message\":", 11); hb_str(&b, message);
    if (!strcmp(cmd, "choose") && h_choose_id >= 0) { char t[24]; int n = snprintf(t, sizeof t, ",\"id\":%d", h_choose_id); hb_add(&b, t, (u32)n); }
    hb_add(&b, "}", 1);
    h_emit(&b);
}

/* ---- a small JSON reader: a line's values in a pool, kept until the next line ---- */

enum { JNULL, JBOOL, JNUM, JSTR, JARR, JOBJ };
typedef struct J { int t; double n; const char* s; const char* key; struct J* first; struct J* next; } J;
enum { J_POOL = 4096, J_TEXT = 1 << 17 };
static J jpool[J_POOL];
static int jcount;
static char jtext[J_TEXT];
static size_t jtextn;
static const char* jp;
static int jok;

static J* j_new(int t)
{
    if (jcount >= J_POOL) { jok = 0; static J none; memset(&none, 0, sizeof none); return &none; }
    J* v = &jpool[jcount++];
    memset(v, 0, sizeof *v);
    v->t = t;
    return v;
}
static void j_ws(void) { while (*jp == ' ' || *jp == '\t' || *jp == '\r' || *jp == '\n') jp++; }
static void j_put(char c) { if (jtextn < J_TEXT - 1) jtext[jtextn++] = c; else jok = 0; }
static const char* j_string(void)
{
    const char* start = jtext + jtextn;
    jp++;
    while (*jp && *jp != '"') {
        char c = *jp++;
        if (c != '\\') { j_put(c); continue; }
        char e = *jp ? *jp++ : 0;
        if (e == 'n') j_put('\n');
        else if (e == 't') j_put('\t');
        else if (e == 'r') j_put('\r');
        else if (e == 'b' || e == 'f') j_put(' ');
        else if (e == 'u') {
            unsigned cp = 0;
            for (int k = 0; k < 4; k++) { int d = *jp ? hex_digit(*jp) : -1; if (d < 0) { jok = 0; break; } cp = cp * 16 + (unsigned)d; jp++; }
            if (cp < 0x80) j_put((char)cp);
            else if (cp < 0x800) { j_put((char)(0xC0 | cp >> 6)); j_put((char)(0x80 | (cp & 0x3F))); }
            else { j_put((char)(0xE0 | cp >> 12)); j_put((char)(0x80 | ((cp >> 6) & 0x3F))); j_put((char)(0x80 | (cp & 0x3F))); }
        } else j_put(e);
    }
    if (*jp != '"') jok = 0; else jp++;
    j_put(0);
    return start;
}
static J* j_value(int depth)
{
    j_ws();
    if (!*jp || depth > 24) { jok = 0; return j_new(JNULL); }
    if (*jp == '{' || *jp == '[') {
        int obj = *jp == '{';
        J* v = j_new(obj ? JOBJ : JARR);
        J** tail = &v->first;
        jp++;
        j_ws();
        if (*jp == (obj ? '}' : ']')) { jp++; return v; }
        while (jok) {
            const char* key = NULL;
            if (obj) {
                j_ws();
                if (*jp != '"') { jok = 0; break; }
                key = j_string();
                j_ws();
                if (*jp != ':') { jok = 0; break; }
                jp++;
            }
            J* kid = j_value(depth + 1);
            kid->key = key;
            *tail = kid; tail = &kid->next;
            j_ws();
            if (*jp == ',') { jp++; continue; }
            if (*jp == (obj ? '}' : ']')) { jp++; break; }
            jok = 0;
        }
        return v;
    }
    if (*jp == '"') { J* v = j_new(JSTR); v->s = j_string(); return v; }
    if (!strncmp(jp, "true", 4)) { jp += 4; J* v = j_new(JBOOL); v->n = 1; return v; }
    if (!strncmp(jp, "false", 5)) { jp += 5; return j_new(JBOOL); }
    if (!strncmp(jp, "null", 4)) { jp += 4; return j_new(JNULL); }
    char* end = NULL;
    double n = strtod(jp, &end);
    if (end == jp) { jok = 0; return j_new(JNULL); }
    jp = end;
    J* v = j_new(JNUM);
    v->n = n;
    return v;
}
static J* j_parse(const char* text)
{
    jcount = 0; jtextn = 0; jp = text; jok = 1;
    J* v = j_value(0);
    return jok ? v : NULL;
}
static const J* j_get(const J* o, const char* key)
{
    if (!o || o->t != JOBJ) return NULL;
    for (const J* k = o->first; k; k = k->next) if (k->key && !strcmp(k->key, key)) return k;
    return NULL;
}
static double j_num(const J* o, const char* key, double fallback)
{
    const J* v = j_get(o, key);
    return v && (v->t == JNUM || v->t == JBOOL) ? v->n : fallback;
}
static int j_flag(const J* o, const char* key) { const J* v = j_get(o, key); return v && (v->t == JBOOL || v->t == JNUM) && v->n != 0; }
static const char* j_str(const J* o, const char* key) { const J* v = j_get(o, key); return v && v->t == JSTR ? v->s : NULL; }
static int j_len(const J* a) { int n = 0; for (const J* k = a && a->t == JARR ? a->first : NULL; k; k = k->next) n++; return n; }
static const J* j_at(const J* a, int i) { for (const J* k = a && a->t == JARR ? a->first : NULL; k; k = k->next) if (!i--) return k; return NULL; }

/* ---- the game's names ---- */

extern gptr GSmsgMakeGScharStr(gptr dst, s32 size, u32 key);
extern gptr pokemonDataBiosGetPtr(u32 species);
extern u32 pokemonDataBiosGetName(gptr data);
extern u32 pokemonDataBiosGetZokuseiDataId(gptr data, u32 index);
extern u32 pokemonDataBiosGetSexRatio(gptr data);
extern gptr wazaDataBiosGetPtr(u32 move);
extern u32 wazaDataBiosGetName(gptr data);
extern u32 wazaDataBiosGetPp(gptr data);
extern u32 itemDataBiosGetName(gptr data);
extern gptr pokemonTokuseiDataBiosGetPtr(u32 ability);
extern u32 pokemonTokuseiDataBiosGetName(gptr data);
extern gptr fightFloorDataBiosGetPtr(u32 row);
extern u32 fightFloorDataBiosGetName(gptr data);
extern u32 fightFloorDataBiosGetFloorDataId(gptr data);
extern u32 fightFloorDataBiosGetTikeiDataId(gptr data);
extern u32 zokuseiBiosGetName(u32 type);
extern u32 wazaDB_GetRangeId(u32 move);
extern u8 __real_wazaDB_GetRangeId(u16 move);   /* (the game's own: host/gen6_zmove.inc wraps it for Z-Moves) */
extern int colo_gen6_z_single(gptr out, u32 move, int wanted);
static u32 h_range(u32 move) { return __real_wazaDB_GetRangeId((u16)move) & 0xFF; }
extern u32 GXPC_FrameCount(void);
/* the moments of a battle in the log, with the display frame they came at (SMS_GX_DUMP_EVERY's frame_N numbers) */
static void h_mark(const char* what) { colo_log("harness: frame %u (retrace %u): %s\n", (unsigned)GXPC_FrameCount(), (unsigned)VIGetRetraceCount(), what); }
#define POKEMON_DATA_NUMBER 0x804EA634u    /* pokemon_data_number: the address of the species rows' count */
#define FIGHT_FLOOR_DATA_NUMBER 0x804E8978u
#define TOKUSEI_DATA_NUMBER 0x804E83B8u
#define FIGHT_ACTION_TURN 0x80413C20u      /* fight_action_data_turn */
#define FIGHT_ACTION_WAZA 0x80413B98u      /* fight_action_data_waza */
enum { H_ITEMS = 1024, H_ABILITIES = 322 /* host/gen4.c's ABILITY_END: host/gen9_abilities.h AB9_END */, MOVE_STRUGGLE = 165 };

static u32 h_count(gptr number) { gptr p = rd32(number); return p ? rd32(p) : 0; }
static u32 h_species_rows(void) { return h_count(POKEMON_DATA_NUMBER); }
static u32 h_move_rows(void) { gptr count = rd32(0x804E87F0u); return count ? rd32(count) : 0; }

/* a code point to UTF-8 */
static void h_utf8(HBuf* b, u32 c)
{
    char o[4]; size_t n;
    if (c < 0x80) { o[0] = (char)c; n = 1; }
    else if (c < 0x800) { o[0] = (char)(0xC0 | c >> 6); o[1] = (char)(0x80 | (c & 0x3F)); n = 2; }
    else { o[0] = (char)(0xE0 | c >> 12); o[1] = (char)(0x80 | ((c >> 6) & 0x3F)); o[2] = (char)(0x80 | (c & 0x3F)); n = 3; }
    hb_add(b, o, n);
}
/* the bytes a control code's arguments take (GSmsg.cpp's _msgCtrlArgBytes) */
static u32 h_ctrl_args(u32 ctrl) { return ctrl == 7 || ctrl == 9 || ctrl == 56 || ctrl == 82 || ctrl == 83 || ctrl == 84 || ctrl == 91 || ctrl == 92 ? 1 : ctrl == 8 ? 4 : 0; }
/* The game's text at `t` (big-endian, a control code's argument bytes may leave the letters after it on odd addresses) as
 * plain UTF-8: a control code left in (a new line, a new page, a colour, a wait) is a space, and spaces are not doubled. */
static void h_text(HBuf* b, gptr t, u32 most)
{
    size_t start = b->n;
    int space = 1;
    for (u32 at = 0; t && at + 1 < most;) {
        u32 c = (u32)rd8(t + at) << 8 | rd8(t + at + 1);
        at += 2;
        if (!c) break;
        if (c == 0xFFFF) {
            u32 ctrl = rd8(t + at);
            at += 1 + h_ctrl_args(ctrl);
            c = ' ';
        }
        if (c == ' ' || c == 0x3000) { if (!space) hb_add(b, " ", 1); space = 1; continue; }
        space = 0;
        h_utf8(b, c);
    }
    while (b->n > start && b->p[b->n - 1] == ' ') b->p[--b->n] = 0;
}
static void h_msg(HBuf* b, u32 key) { if (key) h_text(b, GSmsgGetGSchar(key), 400); }
/* a name, into a caller's buffer */
static const char* h_name(char* out, size_t room, u32 key)
{
    HBuf b = {0};
    h_msg(&b, key);
    snprintf(out, room, "%s", b.p ? b.p : "");
    hb_free(&b);
    return out;
}
static u32 h_species_name(u32 id) { gptr d = id && id < h_species_rows() ? pokemonDataBiosGetPtr(id) : 0; return d ? pokemonDataBiosGetName(d) : 0; }
static u32 h_move_name(u32 id) { gptr d = id && id < h_move_rows() ? wazaDataBiosGetPtr(id) : 0; return d ? wazaDataBiosGetName(d) : 0; }
static u32 h_item_name(u32 id) { gptr d = id && id < H_ITEMS ? itemDataBiosGetPtr(id) : 0; return d ? itemDataBiosGetName(d) : 0; }
static u32 h_ability_name(u32 id) { gptr d = id && id < H_ABILITIES ? pokemonTokuseiDataBiosGetPtr(id) : 0; return d ? pokemonTokuseiDataBiosGetName(d) : 0; }
static u32 h_type_name(u32 id) { return zokuseiBiosGetName(id & 0xFF); }

/* names compared without case, spaces and punctuation; the gender signs as M and F */
static void h_norm(const char* s, char* out, size_t room)
{
    size_t n = 0;
    for (const unsigned char* c = (const unsigned char*)s; *c && n + 1 < room; c++) {
        if (c[0] == 0xE2 && c[1] == 0x99 && (c[2] == 0x80 || c[2] == 0x82)) { out[n++] = c[2] == 0x80 ? 'F' : 'M'; c += 2; continue; }
        if (c[0] == 0xC3 && (c[1] == 0xA9 || c[1] == 0x89)) { out[n++] = 'E'; c++; continue; }   /* é */
        if (*c < 0x80 && isalnum(*c)) out[n++] = (char)toupper(*c);
    }
    out[n] = 0;
}
/* the Generation 3 spellings the game keeps for moves later renamed */
static const char* const MOVE_ALIASES[][2] = {
    {"HIGHJUMPKICK", "HIJUMPKICK"}, {"FEINTATTACK", "FAINTATTACK"}, {"SMELLINGSALTS", "SMELLINGSALT"}, {"VISEGRIP", "VICEGRIP"},
    {"SANDATTACK", "SANDATTACK"}, {"SELFDESTRUCT", "SELFDESTRUCT"}, {"SOFTBOILED", "SOFTBOILED"},
};
typedef u32 (*HNameOf)(u32 id);

/* Proper names (XD_HARNESS_NAMES, a text file): lines of a kind letter
 * (s species, m move, i item, a ability), a name as h_norm has it, and the game's id, tab-separated: "Precipice Blades"
 * for PRECIP.BLADE, "Rotom-Wash" for its row. Asked before the game's own names. */
typedef struct { char kind; char key[39]; u32 id; } HAlias;
static HAlias* h_aliases;
static size_t h_naliases;
static void h_load_names(void)
{
    const char* path = getenv("XD_HARNESS_NAMES");
    FILE* f = path && path[0] ? fopen(path, "r") : NULL;
    if (!f) { if (path && path[0]) colo_log("harness: no names file %s\n", path); return; }
    char line[160];
    size_t room = 0;
    while (fgets(line, sizeof line, f)) {
        char kind, key[64]; unsigned id;
        if (sscanf(line, "%c\t%63[^\t]\t%u", &kind, key, &id) != 3 || strlen(key) >= sizeof h_aliases[0].key) continue;
        if (h_naliases == room) { room = room ? room * 2 : 1024; h_aliases = realloc(h_aliases, room * sizeof *h_aliases); }
        HAlias* a = &h_aliases[h_naliases++];
        a->kind = kind; snprintf(a->key, sizeof a->key, "%s", key); a->id = id;
    }
    fclose(f);
    colo_log("harness: %zu proper names from %s\n", h_naliases, path);
}
static u32 h_alias(char kind, const char* want)
{
    for (size_t i = 0; i < h_naliases; i++) if (h_aliases[i].kind == kind && !strcmp(h_aliases[i].key, want)) return h_aliases[i].id;
    return 0;
}
/* does a wanted name read as the game's shortening of it? PRECIP.BLADE for PRECIPICEBLADES: each part of the game's
 * name, split at its full stops, found in order, the first at the start */
static int h_shortening(const char* text, const char* want)
{
    if (!strchr(text, '.')) return 0;
    char part[64];
    const char* at = want;
    int first = 1;
    for (const char* t = text; *t;) {
        const char* end = strchr(t, '.');
        size_t n = end ? (size_t)(end - t) : strlen(t);
        char raw[64];
        snprintf(raw, sizeof raw, "%.*s", (int)(n < 63 ? n : 63), t);
        h_norm(raw, part, sizeof part);
        if (part[0]) {
            const char* hit = strstr(at, part);
            if (!hit || (first && hit != want)) return 0;
            at = hit + strlen(part);
            first = 0;
        }
        t = end ? end + 1 : t + n;
    }
    return !first;
}
/* the id of a name (or a number as it is) in a table of `rows`: a proper name of XD_HARNESS_NAMES, else the game's own
 * name (the first of two equal ones), else a shortening of the game's; 0 for none */
static u32 h_find_kind(char kind, const J* v, HNameOf name_of, u32 rows, const char* const (*aliases)[2], size_t naliases)
{
    if (!v) return 0;
    if (v->t == JNUM) return v->n >= 1 && v->n < rows ? (u32)v->n : 0;
    if (v->t != JSTR || !v->s[0]) return 0;
    char want[64], have[64], text[96];
    h_norm(v->s, want, sizeof want);
    u32 named = kind ? h_alias(kind, want) : 0;
    if (named && named < rows) return named;
    for (size_t i = 0; i < naliases; i++) if (!strcmp(want, aliases[i][0])) snprintf(want, sizeof want, "%s", aliases[i][1]);
    u32 short_id = 0;
    for (u32 id = 1; id < rows; id++) {
        u32 key = name_of(id);
        if (!key) continue;
        h_norm(h_name(text, sizeof text, key), have, sizeof have);
        if (have[0] && !strcmp(have, want)) return id;
        if (!short_id && h_shortening(text, want)) short_id = id;
    }
    return short_id;
}
#define h_find(v, name_of, rows, aliases, n) h_find_kind(h_kind_of(name_of), v, name_of, rows, aliases, n)
static u32 h_species_name(u32 id);
static u32 h_move_name(u32 id);
static u32 h_item_name(u32 id);
static u32 h_ability_name(u32 id);
static char h_kind_of(HNameOf f) { return f == h_species_name ? 's' : f == h_move_name ? 'm' : f == h_item_name ? 'i' : f == h_ability_name ? 'a' : 0; }

static const char* const NATURES[25] = {"Hardy", "Lonely", "Brave", "Adamant", "Naughty", "Bold", "Docile", "Relaxed", "Impish", "Lax",
    "Timid", "Hasty", "Serious", "Jolly", "Naive", "Modest", "Mild", "Quiet", "Bashful", "Rash", "Calm", "Gentle", "Sassy", "Careful", "Quirky"};
static const char* const STATS[6] = {"hp", "atk", "def", "spa", "spd", "spe"};
static const char* const WEATHER[8] = {"none", "sun", "rain", "sandstorm", "hail", "shadow_sky", "weather6", "weather7"};
/* VS MODE's heroes (online.c's look lines): Wes, Brendan, May, Red, Leaf, Michael */
static const char* const HEROES[LOOK_HEROES] = {"Wes", "Brendan", "May", "Red", "Leaf", "Michael"};

/* ---- arenas: rows of fight_floor_data ---- */

/* VS Mode venues followed by the additional battlefields. */
static const u16 ARENA_ROWS[] = {0x24, 0x26, 0x25, 0x3C, 0x3D, 0x3E,
    5, 7, 8, 9, 10, 11, 12, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 34, 35, 39,
    42, 43, 44, 45, 46, 47, 48, 49, 50, 53, 54, 55, 56, 63};
static const u16 STAGE_ROWS[STAGES] = {0x24, 0x26, 0x25, 0x3C, 0x3D, 0x3E};

extern void colo_stages_sync(void);              /* host/xd/stages.c: added battle stages' rows, after the game's own */
extern const char* colo_stages_name(u32 row);
static void h_arenas(void)
{
    colo_stages_sync();
    if (hs.narenas) return;
    const char* e = getenv("XD_HARNESS_ARENAS");
    for (const char* p = e; p && *p && hs.narenas < H_ARENAS;) {
        char* end = NULL;
        unsigned long n = strtoul(p, &end, 0);
        if (end == p) break;
        hs.arenas[hs.narenas++] = (u32)n;
        p = *end ? end + 1 : end;
    }
    if (!hs.narenas)
        for (size_t i = 0; i < sizeof ARENA_ROWS / sizeof ARENA_ROWS[0]; i++) hs.arenas[hs.narenas++] = ARENA_ROWS[i];
}
static void h_arena_json(HBuf* b, u32 row)
{
    gptr d = row < h_count(FIGHT_FLOOR_DATA_NUMBER) ? fightFloorDataBiosGetPtr(row) : 0;
    hb_printf(b, "{\"id\":%u", row);
    if (d) {
        char name[96];
        hb_printf(b, ",\"floor\":%u,\"terrain\":%u,\"name\":", fightFloorDataBiosGetFloorDataId(d) & 0xFFFF, fightFloorDataBiosGetTikeiDataId(d) & 0xFF);
        const char* added = colo_stages_name(row);
        if (added) hb_str(b, added); else hb_str(b, h_name(name, sizeof name, fightFloorDataBiosGetName(d)));
        if (added) hb_printf(b, ",\"added\":true");
    }
    for (int i = 0; i < STAGES; i++) if (STAGE_ROWS[i] == row) hb_printf(b, ",\"stage\":%d", i);
    hb_add(b, "}", 1);
}

static int orre11_active;
static void orre11_respond(HReq*);
int colo_harness_wanted(void) { return orre11_active; }

/* Trainers with models of their own instead of the built-in heroes, in the exhibitions only: XD's own story and its VS MODE have nobody from here.
 * COLO_TRAINER_LIST names a file with a pair on each line, "first side,second side" (# begins a remark). It is read again before every battle: a line a
 * battle, one after another from any of them on, so that others stand there each time. A line with only the word "random" is no battle: with it every battle
 * takes two of all the names in the list by chance. A name is a folder with a battle.pkx in COLO_MASTERS_DIR (or in the folder masters beside the list). A
 * side left empty keeps its built-in hero, as does one whose file is not there. Served as an online player's own (host/xd/online.c, look_file). */
const char* colo_trainer_list(void)
{
    const char* file = colo_harness_wanted() ? getenv("COLO_TRAINER_LIST") : NULL;
    return file && *file ? file : NULL;
}
static const char* h_trainer_folder(void)
{
    static char folder[1100];
    const char* set = getenv("COLO_MASTERS_DIR");
    const char* list = colo_trainer_list();
    const char* slash = list ? strrchr(list, '/') : NULL;
    if (set || !slash) return set;
    snprintf(folder, sizeof folder, "%.*s/masters", (int)(slash - list), list);
    return folder;
}
/* the next line of the list that says something, without its blanks and its remark; 0: there is none */
static int h_trainer_next(FILE* f, char* line, int size)
{
    while (fgets(line, size, f)) {
        char* to = line;
        for (const char* c = line; *c && *c != '#'; c++) if ((unsigned char)*c > ' ') *to++ = *c;
        *to = 0;
        if (*line) return 1;
    }
    return 0;
}
/* a number below n by chance; in a test run (COLO_DETERMINISTIC) from the battle's seed and how many came before it, so that it repeats */
static u32 h_trainer_chance(u32 n, u32 draw)
{
    if (!colo_det) return arc4random_uniform(n);
    u32 x = o.seed + (u32)hs.battles * 0x9E3779B9u + draw * 0x7F4A7C15u;
    x = (x ^ x >> 16) * 0x85EBCA6Bu;
    x = (x ^ x >> 13) * 0xC2B2AE35u;
    return (x ^ x >> 16) % n;
}
/* The list says "random": two different ones of all its names as `line`, however often each is in it. `last` (",first,second,"): the two of the battle before stay away while there
 * are more than four names. A single one stands on the first side. Returns how many names there are. */
static u32 h_trainer_two(FILE* f, char* line, int size, const char* last)
{
    char **name = NULL, *rest, *one;
    u32 n = 0, m = 0;
    while (h_trainer_next(f, line, size)) {
        if (!strcmp(line, "random")) continue;
        for (rest = line; (one = strsep(&rest, ","));) {
            u32 k = 0;
            while (k < n && strcmp(name[k], one)) k++;
            if (!*one || k < n) continue;
            char** more = realloc(name, (n + 1) * sizeof *name);
            if (more) name = more;
            if (more && (name[n] = strdup(one))) n++;
        }
    }
    for (u32 k = 0; k < n; k++) {              /* (to the front: who may stand there now) */
        char as[516];
        snprintf(as, sizeof as, ",%s,", name[k]);
        if (n > 4 && strstr(last, as)) continue;
        one = name[m]; name[m++] = name[k]; name[k] = one;
    }
    if (m) {
        const u32 a = h_trainer_chance(m, 0);
        one = name[a]; name[a] = name[m - 1]; name[m - 1] = one;
        snprintf(line, (size_t)size, "%s,%s", one, m > 1 ? name[h_trainer_chance(m - 1, 1)] : "");
    }
    for (u32 k = 0; k < n; k++) free(name[k]);
    free(name);
    return n;
}
/* the two of the battle that begins, "first,second"; NULL: the list names nobody */
static const char* h_trainer_line(const char* file)
{
    static char line[512];
    static u32 at;
    static int begun;
    char last[sizeof line + 2];
    FILE* f = fopen(file, "r");
    if (!f) { colo_log("harness: no list of trainers at %s\n", file); return NULL; }
    snprintf(last, sizeof last, ",%s,", line);
    u32 n = 0;
    int by_chance = 0;
    while (h_trainer_next(f, line, sizeof line)) if (strcmp(line, "random")) n++; else by_chance = 1;
    rewind(f);
    if (by_chance) n = h_trainer_two(f, line, sizeof line, last);
    else if (n) {
        if (!begun) { begun = 1; at = o.seed % n; }
        for (u32 k = at++ % n + 1; k; k--) h_trainer_next(f, line, sizeof line);
    }
    fclose(f);
    return n ? line : NULL;
}
static void h_trainer_models(void)
{
    const char* file = colo_trainer_list();
    const char* list = file ? h_trainer_line(file) : NULL;
    const char* root = h_trainer_folder();
    for (int side = 0; list && side < 2; side++) {
        const char* comma = strchr(list, ',');
        const int n = comma ? (int)(comma - list) : (int)strlen(list);
        char path[sizeof o.look[0].file];
        const int fits = n > 0 && root ? snprintf(path, sizeof path, "%s/%.*s/battle.pkx", root, n, list) : 0;
        FILE* f = fits > 0 && fits < (int)sizeof path ? fopen(path, "rb") : NULL;
        if (f) { fclose(f); snprintf(o.look[side].file, sizeof o.look[side].file, "%s", path); colo_log("harness: side %d's trainer is %s\n", side, path); }
        else if (n > 0) colo_log("harness: side %d's trainer %.*s has no battle file; the built-in one is used\n", side, n, list);
        list = comma ? comma + 1 : NULL;
    }
}

static void h_init(void)
{
    if (hs.inited) return;
    hs.inited = 1;
    if (!colo_harness_wanted()) return;
    hs.on = 1;
    hs.autoplay = getenv("XD_HARNESS_AUTO") != NULL;
    hs.trainers[0] = LOOK_MICHAEL; hs.trainers[1] = 0;   /* (Michael and Wes) */
    const char* t = getenv("XD_HARNESS_TRAINERS");
    if (t) { int a = -1, b = -1; if (sscanf(t, "%d,%d", &a, &b) == 2 && a >= 0 && a < LOOK_HEROES && b >= 0 && b < LOOK_HEROES) { hs.trainers[0] = a; hs.trainers[1] = b; } }
    hs.text = colo_low_alloc(1024);
    h_load_names();
    /* Offline exhibitions never open a socket. */
    /* online.c's battle, with no other game */
    o.enabled = 1;
    o.sock = -1;
    o.configured = 1;
    o.side = 0;
    o.level = 50;
    o.size = TEAM;
    o.stage = 0;
    o.rules = (Rules){1};
    for (int i = 0; i < 2; i++) o.hero[i] = colo_low_alloc(HERO_SIZE + 8);
    o.pokemon = colo_low_alloc(0x100);
    o.name = colo_low_alloc(64);
    o.nickname = colo_low_alloc(2 * (NICKNAME + 1));
    colo_log("harness: XD offline exhibitions\n");
}

/* ---- the battle as the game holds it ---- */

extern gptr fightTrainer_GetFightPokemonPtr(gptr trainer, u32 index);
extern gptr fightOutPokemon_GetMotoFightPokemonPtr(gptr fop);
extern gptr fightOutPokemon_GetFightPokemonPtr(gptr fop);
extern u32 fightOutPokemonCheckFightOut(gptr fop);
extern u32 fightOutPokemonCheckCanOutOkWazaBanme(gptr fop, u32 banme, u32 init_keep, gptr out_item_waza);
extern u32 fightOutPokemonCheckFightActionWazaSelect(gptr fop, u32 create);
extern u32 fightOutPokemonCheckIrekaeReserveFightPokemon(gptr fop, gptr fp);
extern u32 fightFloorCheckFightActionFightOutPokemonIrekaeSelect(gptr floor, gptr fop, gptr out);
extern u32 fightFloor_GetTurnCount(gptr floor);
extern u32 fightFloor_GetFightType(gptr floor);
extern u32 fightFloorGetNowTenkouDataId(gptr floor, u32 check_ability);
extern u32 fightOutPokemonGetZokuseiDataId(gptr fop, u32 index);
extern u32 fightOutPokemon_GetAbicntPhyAtk(gptr fop);
extern u32 fightOutPokemon_GetAbicntPhyDef(gptr fop);
extern u32 fightOutPokemon_GetAbicntSpeAtk(gptr fop);
extern u32 fightOutPokemon_GetAbicntSpeDef(gptr fop);
extern u32 fightOutPokemon_GetAbicntNimbleness(gptr fop);
extern u32 fightOutPokemon_GetAbicntAverage(gptr fop);
extern u32 fightOutPokemon_GetAbicntAvoid(gptr fop);
extern s32 fightOutPokemonGetJoutaiMigawariHp(gptr fop);
extern s32 fightTrainerTimeOutSelectIrekaeFightPokemon(gptr trainer);
extern u32 pokemon_GetPokemonDataId(gptr pokemon);
extern u32 pokemon_GetPokemonWazaDataId(gptr pokemon, u32 slot);
extern u32 pokemon_GetPokemonWazaPp(gptr pokemon, u32 slot);
extern u32 pokemon_GetHp(gptr pokemon);
extern u32 pokemon_GetMaxHp(gptr pokemon);
extern u32 pokemon_GetPhyAtk(gptr pokemon);
extern u32 pokemon_GetPhyDef(gptr pokemon);
extern u32 pokemon_GetSpeAtk(gptr pokemon);
extern u32 pokemon_GetSpeDef(gptr pokemon);
extern u32 pokemon_GetNimbleness(gptr pokemon);
extern u32 pokemonBiosGetLevel(gptr pokemon);
extern u32 pokemonCheckValid(gptr pokemon);
extern u32 pokemonGetTokuseiDataId(gptr pokemon);
extern u32 pokemonGetSoubiItemDataId(gptr pokemon);
extern u32 pokemonGetJoutaiDataId(gptr pokemon);
extern u32 pokemonGetSex(gptr pokemon);
extern u32 pokemonCheckRare(gptr pokemon);
/* Shadow Pokemon (a start member's "shadow") */
extern void pokemonBiosSetDarkpokemonDataId(gptr pokemon, u32 id);
extern u32 pokemonBiosGetDarkpokemonDataId(gptr pokemon);
extern u32 pokemonIsDarkPokemon(gptr pokemon);
extern u32 pokemonGetDarkPokemonLevel(gptr pokemon);
extern gptr deckGetDeckDarkPokemon(u32 id);
extern u32 darkPokemonBiosGetTemotiDarkWaza(u32 id, s32 index);
extern u32 fightPokemon_GetDarkOutFlag(gptr fp);
extern void fightPokemon_SetDarkOutFlag(gptr fp, u32 on);
enum { H_KIND_CALL = 5, H_KIND_SIGHTING = 16 };   /* FightKindData's callFlag and doHizukiMiyaburiFlag (online.c's KIND_*) */
static u32 h_shadow_of(gptr pokemon) { return pokemon && (pokemonIsDarkPokemon(pokemon) & 0xFF) ? pokemonBiosGetDarkpokemonDataId(pokemon) & 0xFFFF : 0; }
/* host/gen6_mega.inc and gen6_zmove.inc, for this driver */
extern u32 colo_bridge_form(gptr out, gptr pokemon, u32 species, gptr* name);
extern u32 colo_bridge_mega_now(gptr out, int* primal);
extern u32 colo_bridge_can_mega(gptr out);
extern gptr colo_bridge_mega_name(u32 mega);
extern int colo_bridge_mega_stats(gptr out, u32* ability, u32 stats[5]);
extern int colo_bridge_mega_stats_in_party(gptr pokemon, u32* ability, u32 stats[5], u32 types[2]);
extern int colo_bridge_battle_form_stats(gptr out, u32 stats[5]);   /* (Palafin's Hero, Eiscue's Noice: host/gen9_battleforms.inc) */
extern int colo_bridge_battle_form_stats_in_party(gptr pokemon, u32 stats[5]);
extern gptr colo_bridge_z_name(gptr out, u32 slot, int* status_move);
extern int colo_gen6_z_possible(gptr out);
/* host/gen8_dynamax.inc, for this driver (all of it only while Dynamax is on: colo_bridge_dynamax_on) */
extern int colo_bridge_dynamax_on(void);
extern int colo_gen8_dynamax_possible(gptr out);
extern int colo_gen8_dynamax_armed(gptr out, int on);
extern int colo_bridge_dynamax_state(gptr out, u32* turns_left, int* gmax, u32* base_max);
extern int colo_bridge_dynamax_side_used(int side);
extern gptr colo_bridge_max_move(gptr out, u32 slot, int as_if, u32* power, int* guard);
extern int colo_bridge_max_single(gptr out, u32 move, int as_if);
extern int colo_bridge_dynamax_conditions(int side, u32 turns[5]);
extern u32 colo_bridge_terrain(u32* turns);
extern int colo_bridge_max_guard_barred(gptr out);

/* Revival Blessing: optional choice of a fainted member, by the same
 * physical party positions as the switch list. The battle stores its entry. */
enum { SP11_REVIVE_MOVE = 863 + 20 };
extern int sp11_revive_entry(gptr trainer, u32 pos);
extern int sp11_revive_pick(gptr attacker, int entry);

static int h_fainted(gptr pokemon) { return !pokemon || !pokemonCheckValid(pokemon) || !(pokemon_GetHp(pokemon) & 0xFFFF); }
static gptr h_out(gptr trainer, u32 slot)
{
    gptr fop = trainer ? fightTrainerGetValidFightOutPokemonPtr(trainer, slot) : 0;
    return fop && (fightOutPokemonCheckFightOut(fop) & 0xFF) ? fop : 0;
}
static gptr h_party(gptr trainer, u32 pos) { return trainer && pos < TEAM ? fightTrainer_GetFightPokemonPtr(trainer, pos) : 0; }
/* the Pokemon out that a party member is (its own record or the changed copy it is out as), or 0 */
static gptr h_out_of(gptr trainer, gptr fp)
{
    gptr pokemon = fp ? fightPokemonGetPokemonPtr(fp) : 0;
    for (u32 j = 0; j < 2; j++) {
        gptr fop = h_out(trainer, j);
        if (!fop) continue;
        if (fightOutPokemon_GetMotoFightPokemonPtr(fop) == fp || fightOutPokemon_GetFightPokemonPtr(fop) == fp) return fop;
        if (pokemon && fightOutPokemonGetPokemonPtr(fop) == pokemon) return fop;
    }
    return 0;
}
int xd_ash_live_reserve(gptr trainer, gptr defeated)
{
    if (!trainer) return 0;
    const gptr original = fightOutPokemon_GetMotoFightPokemonPtr(defeated);
    const gptr current = fightOutPokemon_GetFightPokemonPtr(defeated);
    for (u32 i = 0; i < TEAM; i++) {
        gptr fp = h_party(trainer, i);
        if (!fp || fp == original || fp == current) continue;
        gptr out = h_out_of(trainer, fp);
        if (out == defeated) continue;
        if (!h_fainted(out ? fightOutPokemonGetPokemonPtr(out) : fightPokemonGetPokemonPtr(fp))) return 1;
    }
    return 0;
}
static int h_pos_of(gptr trainer, gptr fop)
{
    gptr moto = fightOutPokemon_GetMotoFightPokemonPtr(fop), now = fightOutPokemon_GetFightPokemonPtr(fop), pokemon = fightOutPokemonGetPokemonPtr(fop);
    for (u32 i = 0; i < TEAM; i++) {
        gptr fp = h_party(trainer, i);
        if (fp && (fp == moto || fp == now || fightPokemonGetPokemonPtr(fp) == pokemon)) return (int)i;
    }
    return -1;
}
/* a party member that can come in: alive, not out, and not the one another of the trainer's Pokemon is changing to */
static int h_can_come_in(gptr trainer, u32 pos, gptr except)
{
    gptr fp = h_party(trainer, pos);
    gptr pokemon = fp ? fightPokemonGetPokemonPtr(fp) : 0;
    if (h_fainted(pokemon) || h_out_of(trainer, fp)) return 0;
    for (u32 j = 0; j < 2; j++) {
        gptr fop = fightTrainerGetValidFightOutPokemonPtr(trainer, j);
        if (fop && fop != except && (fightOutPokemonCheckIrekaeReserveFightPokemon(fop, fp) & 0xFF)) return 0;
    }
    return 1;
}
static int h_trapped(gptr fop) { return fop && (fightFloorCheckFightActionFightOutPokemonIrekaeSelect(0, fop, 0) & 0xFF) != 0; }
static int h_struggles(gptr fop) { return (fightOutPokemonCheckFightActionWazaSelect(fop, 0) & 0xFF) == 1; }
static u32 h_max_pp(u32 move, gptr pokemon, u32 slot)
{
    gptr d = move ? wazaDataBiosGetPtr(move) : 0;
    u32 base = d ? wazaDataBiosGetPp(d) & 0xFF : 0;
    u32 ups = pokemon ? pokemonGetStatus(pokemon, 0, 0x81, slot) & 0xFF : 0;
    return base + base * (ups > 3 ? 3 : ups) / 5;
}
static const char* h_status(u32 id)
{
    switch (id & 0xFFFF) {
    case 3: return "poison"; case 4: return "toxic"; case 5: return "paralysis"; case 6: return "burn"; case 7: return "freeze"; case 8: return "sleep";
    default: return "none";
    }
}
static void h_types(HBuf* b, gptr fop, u32 species)
{
    u32 t[2];
    gptr d = pokemonDataBiosGetPtr(species);
    for (u32 k = 0; k < 2; k++) t[k] = fop ? fightOutPokemonGetZokuseiDataId(fop, k) & 0xFF : d ? pokemonDataBiosGetZokuseiDataId(d, k) & 0xFF : 0;
    char name[32];
    hb_add(b, ",\"types\":[", 10);
    hb_str(b, h_name(name, sizeof name, h_type_name(t[0])));
    if (t[1] != t[0]) { hb_add(b, ",", 1); hb_str(b, h_name(name, sizeof name, h_type_name(t[1]))); }
    hb_add(b, "]", 1);
}
/* the Mega Evolution a Pokemon out could have now, its name */
static void h_mega_fields(HBuf* b, gptr fop)
{
    u32 mega = fop ? colo_bridge_can_mega(fop) : 0;
    hb_printf(b, ",\"can_mega\":%s", mega ? "true" : "false");
    if (mega) { HBuf t = {0}; h_text(&t, colo_bridge_mega_name(mega), 64); hb_add(b, ",\"mega_species\":", 16); hb_str(b, t.p ? t.p : ""); hb_free(&t); }
    hb_printf(b, ",\"can_zmove\":%s", fop && colo_gen6_z_possible(fop) ? "true" : "false");
    if (fop && colo_bridge_dynamax_on()) {   /* (Dynamax) */
        u32 turns = 0, base = 0; int gmax = 0;
        int on = colo_bridge_dynamax_state(fop, &turns, &gmax, &base), can = !on && colo_gen8_dynamax_possible(fop);
        hb_printf(b, ",\"can_dynamax\":%s", can ? "true" : "false");
        if (can || on) hb_printf(b, ",\"gigantamax\":%s", gmax ? "true" : "false");
        if (on) hb_printf(b, ",\"dynamaxed\":true,\"dynamax_turns_left\":%u", turns);
    }
}
/* a move slot's Max Move (Dynamax on, and the Pokemon Dynamaxed or able to): its name, power, targets; 1 when written */
static int h_max_disabled(gptr fop, gptr pokemon, u32 k, int guard)
{
    if (!(pokemon_GetPokemonWazaPp(pokemon, k) & 0xFF)) return 1;
    /* (Showdown's maxMoveDisabled: Max Guard under Taunt or with an Assault Vest) */
    return guard && colo_bridge_max_guard_barred(fop);
}
static void h_moves(HBuf* b, gptr pokemon, gptr fop, int with_check)
{
    char name[64];
    hb_add(b, ",\"moves\":[", 10);
    int first = 1;
    int zs = fop && colo_gen6_z_possible(fop);
    u32 dturns = 0, dbase = 0; int dgmax = 0;
    int dyn_now = fop && colo_bridge_dynamax_on() && colo_bridge_dynamax_state(fop, &dturns, &dgmax, &dbase);
    int dyn_can = fop && !dyn_now && colo_bridge_dynamax_on() && colo_gen8_dynamax_possible(fop);
    for (u32 k = 0; k < 4; k++) {
        u32 move = pokemon_GetPokemonWazaDataId(pokemon, k) & 0xFFFF;
        if (!move) continue;
        hb_printf(b, "%s{\"slot\":%u,\"id\":%u,\"name\":", first ? "" : ",", k, move);
        hb_str(b, h_name(name, sizeof name, h_move_name(move)));
        hb_printf(b, ",\"pp\":%u,\"max_pp\":%u", pokemon_GetPokemonWazaPp(pokemon, k) & 0xFF, h_max_pp(move, pokemon, k));
        int max_guard = 0; u32 max_power = 0;
        gptr max_name = dyn_now || dyn_can ? colo_bridge_max_move(fop, k, 1, &max_power, &max_guard) : 0;
        int max_off = max_name ? h_max_disabled(fop, pokemon, k, max_guard) : 0;
        if (with_check) hb_printf(b, ",\"disabled\":%s", (dyn_now ? max_off : fightOutPokemonCheckCanOutOkWazaBanme(fop, k, 0, 0) & 0xFF) ? "true" : "false");
        if (max_name) {
            HBuf t = {0};
            h_text(&t, max_name, 64);
            hb_add(b, ",\"maxmove\":", 11); hb_str(b, t.p ? t.p : ""); hb_free(&t);
            hb_printf(b, ",\"max_power\":%u,\"max_disabled\":%s", max_power, max_off ? "true" : "false");
        }
        int zkind = 0;   /* (1 a damaging Z-Move, 2 a status move's Z-Power) */
        if (zs) {
            int status = 0;
            gptr zname = colo_bridge_z_name(fop, k, &status);
            zkind = zname ? 1 : status ? 2 : 0;
            if (zname || status) {
                HBuf t = {0};
                if (status) { hb_add(&t, "Z-", 2); h_msg(&t, h_move_name(move)); }
                else h_text(&t, zname, 64);
                hb_add(b, ",\"zmove\":", 9); hb_str(b, t.p ? t.p : ""); hb_free(&t);
            }
        }
        if (with_check && fop) {
            /* the targets a move can be aimed at: a single target's (range 0), else the game's own ([]); and as its
             * Z-Move (ztargets): a damaging Z-Move is aimed at one target, whatever its move's range */
            gptr trainer = fightFloorGetFightOutPokemonPtrToFightTrainerPtr(0, fop);
            int side = trainer ? side_of(trainer) : 0;
            if (move == SP11_REVIVE_MOVE && !dyn_now) {
                hb_printf(b, ",\"revive_targets\":[");
                int count = 0;
                for (u32 i = 0; i < TEAM; i++) if (sp11_revive_entry(trainer, i) >= 0)
                    hb_printf(b, "%s%u", count++ ? "," : "", i);
                hb_add(b, "]", 1);
            }
            for (int z = 0; z < 3; z++) {
                if (z == 1 && !zkind) continue;
                if (z == 2 && !max_name) break;
                /* (a Max Move: one foe; Max Guard: none. While Dynamaxed, "targets" is the Max Move's too) */
                int max_aim = z == 2 || (z == 0 && dyn_now && max_name);
                int single = max_aim ? !max_guard : h_range(move) == 0 || (z && zkind == 1 && colo_gen6_z_single(fop, move, 1));
                if (z == 2) hb_add(b, ",\"maxtargets\":[", 15);
                else hb_add(b, z ? ",\"ztargets\":[" : ",\"targets\":[", z ? 13 : 12);
                int n = 0;
                if (single) {
                    for (u32 j = 0; j < 2; j++) if (h_out(trainer_of(1 - side), j)) hb_printf(b, "%s\"foe%u\"", n++ ? "," : "", j);
                    for (u32 j = 0; j < 2 && !max_aim; j++) { gptr ally = h_out(trainer, j); if (ally && ally != fop) hb_printf(b, "%s\"ally\"", n++ ? "," : ""); }
                }
                hb_add(b, "]", 1);
            }
        }
        hb_add(b, "}", 1);
        first = 0;
    }
    hb_add(b, "]", 1);
}

extern void sp11_target_live_state(gptr out, u32* ability, u32 stats[5]);
extern int xd_ash_music_on(void);
void colo_harness_ash_music(int on,const char* reason)
{
    if (!hs.on || !hs.in_battle || hs.ended) return;
    HBuf b={0};
    hb_printf(&b,"{\"ev\":\"ash_music\",\"match\":");
    hb_str(&b,hs.match);
    hb_printf(&b,",\"active\":%s,\"reason\":",on?"true":"false");
    hb_str(&b,reason);
    hb_add(&b,"}",1);
    h_emit(&b);
}

static void h_state(void)
{
    HBuf b = {0};
    char name[96];
    hb_add(&b, "{\"ev\":\"state\",\"match\":", 22); hb_str(&b, hs.match);
    if (xd_ash_music_on()) hb_printf(&b,",\"ash_music\":true");
    hb_printf(&b, ",\"turn\":%u,\"weather\":\"%s\",\"result\":%u,\"sides\":[", fightFloor_GetTurnCount(0) & 0xFFFF,
              WEATHER[fightFloorGetNowTenkouDataId(0, 0) & 7], fightGetFightResultId() & 0xFFFF);
    if (colo_bridge_dynamax_on()) {   /* (Max Moves make terrain) */
        static const char* const TERRAIN[5] = { "none", "electric", "grassy", "misty", "psychic" };
        u32 tturns = 0, terrain = colo_bridge_terrain(&tturns);
        /* (the opening "{...,\"sides\":[" is written: the fields go in before it, so the buffer is rewound) */
        if (b.n >= 10 && !memcmp(b.p + b.n - 10, ",\"sides\":[", 10)) {
            b.n -= 10;
            hb_printf(&b, ",\"terrain\":\"%s\",\"terrain_turns\":%u,\"sides\":[", TERRAIN[terrain < 5 ? terrain : 0], tturns);
        }
    }
    for (int side = 0; side < 2; side++) {
        gptr trainer = trainer_of(side);
        hb_add(&b, side ? ",{\"name\":" : "{\"name\":", side ? 9 : 8); hb_str(&b, o.names[side]);
        hb_add(&b, ",\"active\":[", 11);
        int first = 1;
        for (u32 j = 0; j < 2; j++) {
            gptr fop = h_out(trainer, j);
            if (!fop) continue;
            hb_printf(&b, "%s%d", first ? "" : ",", h_pos_of(trainer, fop));
            first = 0;
        }
        hb_add(&b, "],\"party\":[", 11);
        first = 1;
        for (u32 i = 0; trainer && i < TEAM; i++) {
            gptr fp = h_party(trainer, i);
            gptr own = fp ? fightPokemonGetPokemonPtr(fp) : 0;
            if (!own || !(pokemonCheckValid(own) & 0xFF)) continue;
            u32 species = pokemon_GetPokemonDataId(own) & 0xFFFF;
            gptr fop = h_out_of(trainer, fp);
            gptr live = fop ? fightOutPokemonGetPokemonPtr(fop) : 0;
            gptr p = live && (pokemonCheckValid(live) & 0xFF) ? live : own;
            u32 now = pokemon_GetPokemonDataId(p) & 0xFFFF, hp = pokemon_GetHp(p) & 0xFFFF;
            int primal = 0;
            u32 mega = fop ? colo_bridge_mega_now(fop, &primal) : 0;
            gptr form_name = 0;
            u32 form = colo_bridge_form(fop, p, now, &form_name);
            hb_printf(&b, "%s{\"pos\":%u,\"entry\":%d,\"species_id\":%u,\"dex\":%u,\"species\":", first ? "" : ",", i, (s16)fightPokemon_GetEntryId(fp),
                      species, pokemonGetStatus(0, species, 0x65, 0) & 0xFFFF);
            first = 0;
            hb_str(&b, h_name(name, sizeof name, h_species_name(species)));
            hb_printf(&b, ",\"level\":%u,\"hp\":%u,\"max_hp\":%u,\"fainted\":%s,\"status\":\"%s\",\"status_id\":%u,\"item_id\":%u,\"item\":",
                      pokemonBiosGetLevel(p) & 0xFF, hp, pokemon_GetMaxHp(p) & 0xFFFF, hp ? "false" : "true", h_status(pokemonGetJoutaiDataId(p)),
                      pokemonGetJoutaiDataId(p) & 0xFFFF, pokemonGetSoubiItemDataId(p) & 0xFFFF);
            hb_str(&b, h_name(name, sizeof name, h_item_name(pokemonGetSoubiItemDataId(p) & 0xFFFF)));
            u32 ability = pokemonGetTokuseiDataId(p) & 0xFFFF;
            /* (in a Mega or Primal form: the form's ability and stats, which the battle uses, not the Pokemon's own) */
            u32 form_ability = 0, form_stats[5] = { 0 };
            int in_form = mega && fop && colo_bridge_mega_stats(fop, &form_ability, form_stats);
            /* (and one that left the field in such a form keeps it, as its name here and the summary do) */
            u32 form_types[2] = { 0 };
            int in_form_away = !fop && colo_bridge_mega_stats_in_party(p, &form_ability, form_stats, form_types);
            if (in_form_away) in_form = 1;
            if (in_form && form_ability) ability = form_ability;
            /* (Palafin's Hero Form and Eiscue's Noice Face: the form's stats, out or not; types and ability their own) */
            if (!in_form && (fop ? colo_bridge_battle_form_stats(fop, form_stats) : colo_bridge_battle_form_stats_in_party(p, form_stats))) in_form = 1;
            if (!in_form) {
                form_stats[0] = pokemon_GetPhyAtk(p) & 0xFFFF;
                form_stats[1] = pokemon_GetPhyDef(p) & 0xFFFF;
            }
            if (fop && hp) sp11_target_live_state(fop, &ability, form_stats);
            hb_printf(&b, ",\"ability_id\":%u,\"ability\":", ability);
            hb_str(&b, h_name(name, sizeof name, h_ability_name(ability)));
            u32 sex = pokemonGetSex(p) & 0xFF;
            hb_printf(&b, ",\"gender\":\"%s\",\"shiny\":%s,\"out\":%s,\"now_species_id\":%u,\"now_species\":", sex == 0 ? "M" : sex == 1 ? "F" : "N",
                      pokemonCheckRare(own) & 0xFF ? "true" : "false", fop ? "true" : "false", now);
            {
                HBuf t = {0};
                if (mega && fop) h_text(&t, colo_bridge_mega_name(mega), 64);
                else if (form_name) h_text(&t, form_name, 64);
                else h_msg(&t, h_species_name(now));
                hb_str(&b, t.p ? t.p : "");
                hb_free(&t);
            }
            hb_printf(&b, ",\"changed\":%s", now != species || mega ? "true" : "false");
            if (h_shadow_of(own)) hb_printf(&b, ",\"shadow\":%u", h_shadow_of(own));
            if (mega && fop) hb_printf(&b, ",\"form\":\"%s\"", primal ? "primal" : "mega");
            else if (form) { HBuf t = {0}; if (form_name) h_text(&t, form_name, 64); hb_add(&b, ",\"form\":", 8); hb_str(&b, t.p ? t.p : ""); hb_free(&t); }
            if (form) hb_printf(&b, ",\"form_id\":%u", form & 0xFFFF);
            if (in_form)
                hb_printf(&b, ",\"stats\":{\"hp\":%u,\"atk\":%u,\"def\":%u,\"spa\":%u,\"spd\":%u,\"spe\":%u}", pokemon_GetMaxHp(p) & 0xFFFF,
                          form_stats[0], form_stats[1], form_stats[2], form_stats[3], form_stats[4]);
            else
            hb_printf(&b, ",\"stats\":{\"hp\":%u,\"atk\":%u,\"def\":%u,\"spa\":%u,\"spd\":%u,\"spe\":%u}", pokemon_GetMaxHp(p) & 0xFFFF,
                      form_stats[0], form_stats[1], pokemon_GetSpeAtk(p) & 0xFFFF, pokemon_GetSpeDef(p) & 0xFFFF,
                      pokemon_GetNimbleness(p) & 0xFFFF);
            if (in_form_away) {
                hb_add(&b, ",\"types\":[", 10);
                hb_str(&b, h_name(name, sizeof name, h_type_name(form_types[0])));
                if (form_types[1] != form_types[0]) { hb_add(&b, ",", 1); hb_str(&b, h_name(name, sizeof name, h_type_name(form_types[1]))); }
                hb_add(&b, "]", 1);
            } else
            h_types(&b, fop, now);
            if (fop && colo_bridge_dynamax_on()) {
                u32 turns = 0, base = 0; int gmax = 0;
                if (colo_bridge_dynamax_state(fop, &turns, &gmax, &base)) {
                    u32 mx = pokemon_GetMaxHp(p) & 0xFFFF;
                    hb_printf(&b, ",\"dynamax\":{\"turns_left\":%u,\"gigantamax\":%s,\"base_max_hp\":%u,\"base_hp\":%u}", turns,
                              gmax ? "true" : "false", base, mx ? (hp * base + mx - 1) / mx : hp);
                }
            }
            if (fop) {
                #define ST(f) ((int)(f(fop) & 0xFF) - 6)
                hb_printf(&b, ",\"boosts\":{\"atk\":%d,\"def\":%d,\"spa\":%d,\"spd\":%d,\"spe\":%d,\"acc\":%d,\"eva\":%d}", ST(fightOutPokemon_GetAbicntPhyAtk),
                          ST(fightOutPokemon_GetAbicntPhyDef), ST(fightOutPokemon_GetAbicntSpeAtk), ST(fightOutPokemon_GetAbicntSpeDef),
                          ST(fightOutPokemon_GetAbicntNimbleness), ST(fightOutPokemon_GetAbicntAverage), ST(fightOutPokemon_GetAbicntAvoid));
                #undef ST
                s32 sub = fightOutPokemonGetJoutaiMigawariHp(fop);
                if (sub > 0) hb_printf(&b, ",\"substitute_hp\":%d", sub);
                h_mega_fields(&b, fop);
            }
            h_moves(&b, p, fop, 0);
            hb_add(&b, "}", 1);
        }
        hb_add(&b, "]", 1);
        if (colo_bridge_dynamax_on()) {
            hb_printf(&b, ",\"dynamax_used\":%s", colo_bridge_dynamax_side_used(side) ? "true" : "false");
            static const char* const COND[5] = { "gmax_wildfire", "gmax_vinelash", "gmax_cannonade", "gmax_volcalith", "gmax_steelsurge" };
            u32 turns[5] = { 0 };
            if (colo_bridge_dynamax_conditions(side, turns)) {
                hb_add(&b, ",\"conditions\":{", 15);
                int nc = 0;
                for (int c = 0; c < 5; c++) if (turns[c]) hb_printf(&b, "%s\"%s\":%u", nc++ ? "," : "", COND[c], turns[c]);
                hb_add(&b, "}", 1);
            }
        }
        hb_add(&b, "}", 1);
    }
    hb_add(&b, "]}", 2);
    h_emit(&b);
}

/* ---- requests ---- */

static HReq* h_req(int id) { for (int i = 0; i < hs.nreq; i++) if (hs.req[i].id == id) return &hs.req[i]; return NULL; }
/* 1: a choice is asked for that has not come yet (host/xd_mouth.inc) */
int colo_harness_waits(void) { for (int i = 0; i < hs.nreq; i++) if (!hs.req[i].answered && !hs.req[i].applied) return 1; return 0; }
static void h_drop_answered(void)
{
    int k = 0;
    for (int i = 0; i < hs.nreq; i++) if (!hs.req[i].applied) hs.req[k++] = hs.req[i];
    hs.nreq = k;
}

static void h_request_json(const HReq* r)
{
    HBuf b = {0};
    hb_printf(&b, "{\"ev\":\"request\",\"id\":%d,\"side\":%d", r->id, r->side);
    if (r->kind == H_KIND_MOVE) {
        gptr pokemon = fightOutPokemonGetPokemonPtr(r->fop);
        hb_printf(&b, ",\"slot\":%d,\"pos\":%d,\"kind\":\"move\"", r->slot, h_pos_of(r->trainer, r->fop));
        if (h_struggles(r->fop)) {
            char name[32];
            hb_add(&b, ",\"moves\":[{\"slot\":-1,\"id\":165,\"name\":", 37);
            hb_str(&b, h_name(name, sizeof name, h_move_name(MOVE_STRUGGLE)));
            hb_add(&b, ",\"pp\":1,\"max_pp\":1,\"disabled\":false,\"targets\":[]}]", 50);
        } else h_moves(&b, pokemon, r->fop, 1);
        int trapped = h_trapped(r->fop);
        hb_add(&b, ",\"switches\":[", 13);
        int first = 1;
        for (u32 i = 0; i < TEAM && !trapped; i++) if (h_can_come_in(r->trainer, i, r->fop)) { hb_printf(&b, "%s%u", first ? "" : ",", i); first = 0; }
        hb_printf(&b, "],\"trapped\":%s", trapped ? "true" : "false");
        h_mega_fields(&b, r->fop);
    } else {
        hb_add(&b, ",\"kind\":\"switch\",\"moves\":[],\"switches\":[", 40);
        int first = 1;
        for (u32 i = 0; i < TEAM; i++) if (h_can_come_in(r->trainer, i, 0)) { hb_printf(&b, "%s%u", first ? "" : ",", i); first = 0; }
        hb_add(&b, "]", 1);
    }
    hb_add(&b, "}", 1);
    h_emit(&b);
}

static unsigned h_rand(void) { static unsigned s = 0x1234567u; s = s * 1103515245u + 12345u ^ VIGetRetraceCount(); return s >> 8; }

/* automatic play's answer (and a forfeiting side's): a usable move at a random foe, now and then a switch */
static void h_auto_answer(HReq* r)
{
    r->answered = 1;
    r->mega = r->zmove = r->dynamax = 0;
    if (hs.forfeit == r->side && r->kind == H_KIND_MOVE) { r->act = H_ACT_RUN; return; }
    int choices[TEAM], n = 0;
    for (u32 i = 0; i < TEAM; i++) if (h_can_come_in(r->trainer, i, r->kind == H_KIND_MOVE ? r->fop : 0)) choices[n++] = (int)i;
    if (r->kind == H_KIND_SWITCH) { r->act = H_ACT_SWITCH; r->pos = n ? choices[h_rand() % (unsigned)n] : -1; return; }
    int moves[4], m = 0;
    gptr pokemon = fightOutPokemonGetPokemonPtr(r->fop);
    for (u32 k = 0; k < 4; k++) if ((pokemon_GetPokemonWazaDataId(pokemon, k) & 0xFFFF) && !(fightOutPokemonCheckCanOutOkWazaBanme(r->fop, k, 0, 0) & 0xFF)) moves[m++] = (int)k;
    if (n && !h_trapped(r->fop) && !h_struggles(r->fop) && (!m || h_rand() % 12 == 0)) { r->act = H_ACT_SWITCH; r->pos = choices[h_rand() % (unsigned)n]; return; }
    r->act = H_ACT_MOVE;
    r->move_slot = m ? moves[h_rand() % (unsigned)m] : 0;
    r->target = h_rand() % 2 ? H_T_FOE0 : H_T_FOE1;
    r->mega = getenv("XD_HARNESS_AUTO_MEGA") != NULL;
}

static HReq* h_open(int kind, gptr trainer, int side, int slot, gptr fop)
{
    if (hs.nreq >= H_REQS) h_drop_answered();
    if (hs.nreq >= H_REQS) return NULL;
    HReq* r = &hs.req[hs.nreq++];
    memset(r, 0, sizeof *r);
    r->id = ++hs.next_id;
    r->kind = kind; r->trainer = trainer; r->side = side; r->slot = slot; r->fop = fop;
    r->pos = -1;
    hs.turn_busy = 1;
    return r;
}
static void h_post(HReq* r)
{
    if (orre11_active) { orre11_respond(r); return; }
    h_request_json(r);
    if (hs.autoplay || hs.forfeit >= 0) h_auto_answer(r);
}

/* the battle as it is, and the requests still open */
static void h_resend(void)
{
    if (!hs.in_battle || !o.fighting) return;
    h_state();
    for (int i = 0; i < hs.nreq; i++) if (!hs.req[i].answered && !hs.req[i].applied) h_request_json(&hs.req[i]);
}

/* the turn's requests, both trainers' at the first choice of a turn */
static void h_batch(void)
{
    u32 turn = fightFloor_GetTurnCount(0) & 0xFFFF;
    if (hs.batch_made && hs.batch_turn == (int)turn && !(hs.batch_done[0] && hs.batch_done[1])) return;
    /* (a turn in which the game said nothing and asked nothing was an idle one: h_action's watch) */
    if (hs.batch_made && hs.batch_turn != (int)turn) { hs.idle_turns = hs.turn_busy ? 0 : hs.idle_turns + 1; hs.turn_busy = 0; }
    hs.batch_made = 1; hs.batch_turn = (int)turn; hs.batch_done[0] = hs.batch_done[1] = 0;
    for (int i = 0; i < hs.nreq; i++) if (hs.req[i].kind == H_KIND_MOVE) hs.req[i].applied = 1;   /* (an earlier turn's, left) */
    h_drop_answered();
    HReq* made[4];
    int n = 0;
    for (int side = 0; side < 2; side++) {
        gptr trainer = trainer_of(side);
        for (u32 j = 0; j < (hs.doubles ? 2u : 1u); j++) {
            gptr fop = h_out(trainer, j);
            if (!fop || !(fightOutPokemonCheckFightActionSelect(fop, 0) & 0xFF)) continue;   /* (held to its move) */
            HReq* r = h_open(H_KIND_MOVE, trainer, side, (int)j, fop);
            if (r) made[n++] = r;
        }
    }
    h_state();
    for (int i = 0; i < n; i++) h_post(made[i]);
}

static gptr h_target(const HReq* r, u32 move)
{
    u32 type = fightFloor_GetFightType(0) & 0xFF;
    gptr aim = fightSeqSelectDefensePokemonPtr(r->fop, move, type, 0, 1, 0, -1);
    int z_single = (r->zmove && colo_gen6_z_single(r->fop, move, 1)) ||   /* (a damaging Z-Move: one target) */
                   (colo_bridge_dynamax_on() && colo_bridge_max_single(r->fop, move, r->dynamax));   /* (a Max Move: one foe) */
    if (h_range(move) != 0 && !z_single) return aim;
    gptr named = 0;
    if (z_single && r->target == H_T_DEFAULT) {   /* (none named: the first foe standing) */
        named = h_out(trainer_of(1 - r->side), 0);
        if (!named) named = h_out(trainer_of(1 - r->side), 1);
    }
    if (r->target == H_T_FOE0 || r->target == H_T_FOE1) named = h_out(trainer_of(1 - r->side), r->target == H_T_FOE1 ? 1 : 0);
    else if (r->target == H_T_ALLY) named = h_out(r->trainer, (u32)(1 - r->slot));
    return named ? named : aim;
}

/* a side gives in: its trainer's actions are dropped and the Pokemon runs (the game's RUN) */
static void h_give_in(gptr trainer, int side, gptr fop)
{
    colo_log("harness: side %d gives in\n", side);
    for (u32 j = 0; j < 2; j++) { gptr f = fightTrainerGetValidFightOutPokemonPtr(trainer, j); if (f) fightOutPokemonInitFightActionBuff(f); }
    fightOutPokemonCreateFightAction(fop, 0, 8, 0, FIGHT_ACTION_TURN, 0);
    o.gave_in = side;
    pokemonSetStatus(fop, 0, 0x120, 0, 0);
}

/* the answer made the game's action */
static void h_apply(HReq* r)
{
    gptr fop = r->fop;
    r->applied = 1;
    if (r->act == H_ACT_RUN) { h_give_in(r->trainer, r->side, fop); return; }
    if (!(fightOutPokemonCheckFightActionSelect(fop, 1) & 0xFF)) { colo_log("harness: side %d slot %d is held to its move\n", r->side, r->slot); return; }
    fightOutPokemonInitFightActionBuff(fop);
    if (r->act == H_ACT_SWITCH) {
        gptr fp = h_party(r->trainer, (u32)r->pos);
        fightOutPokemonCreateFightAction(fop, 0, 9, 0, FIGHT_ACTION_TURN, fp ? (s16)fightPokemon_GetEntryId(fp) : -1);
    } else if (h_struggles(fop)) {
        fightOutPokemonCheckFightActionWazaSelect(fop, 1);
    } else {
        u32 slot = (u32)r->move_slot;
        u32 move = pokemon_GetPokemonWazaDataId(fightOutPokemonGetPokemonPtr(fop), slot) & 0xFFFF;
        gptr aim = h_target(r, move);
        u32 type = fightFloor_GetFightType(0) & 0xFF;
        if (r->mega) colo_gen6_mega_armed(fop, 1);
        if (r->zmove) colo_gen6_z_armed(fop, 1);
        if (r->dynamax) colo_gen8_dynamax_armed(fop, 1);   /* (host/gen8_dynamax.inc) */
        fightOutPokemonCreateFightActionAttackWaza(fop, 0, 0x13, 0, FIGHT_ACTION_WAZA, (s32)move, fightTargetGetTragetPtrToRelativeHostSideFightTargetId(aim, type),
                                                   (s8)slot, 0);
    }
    pokemonSetStatus(fop, 0, 0x120, 0, 0);
}

static int h_side_waiting(int side, int kind)
{
    for (int i = 0; i < hs.nreq; i++) if (hs.req[i].side == side && hs.req[i].kind == kind && !hs.req[i].answered && !hs.req[i].applied) return 1;
    return 0;
}
static void h_wait(int side, int kind)
{
    extern void colo_xd_wait_view(void);                /* (battleCamera.cpp) */
    for (int ticks = 0; h_side_waiting(side, kind); ticks++) {
        if (ticks % 45 == 44 && kind == H_KIND_SWITCH) colo_xd_wait_view();   /* (U-turn, an Eject Button: the recall's own view stood still until the answer) */
        h_pump();
        GSthreadSwitch();
    }
}

/* fightTrainerSelectFightAction: this trainer's actions, from the answers given */
extern void fightSetFightResultId(u16 id);
enum { H_IDLE_SAY = 4, H_IDLE_END = 8 };
static u32 h_action(gptr trainer)
{
    int side = side_of(trainer);
    int test_bug = getenv("XD_HARNESS_TEST_HELD_BUG") != NULL;   /* (a test of the watch below: the held action is not made) */
    h_batch();
    /* The watch on a battle that has stopped moving: turns on end in which the game opened no message and asked for no
     * choice (every Pokemon out held to a move that never comes: a battle could go on like that without end).
     * After H_IDLE_SAY such turns it is said ("stalled"; a forfeit ends the battle from here, below); after
     * H_IDLE_END the battle is ended as the game's own turn limit ends one, a draw (fightMain's fightSetFightResultId(7)) */
    if (hs.idle_turns >= H_IDLE_SAY && !hs.stall_said) {
        hs.stall_said = 1;
        colo_log("harness: %d turns with no message and no choice (turn %u)\n", hs.idle_turns, fightFloor_GetTurnCount(0) & 0xFFFF);
        HBuf b = {0};
        hb_printf(&b, "{\"ev\":\"stalled\",\"turn\":%u,\"idle_turns\":%d}", fightFloor_GetTurnCount(0) & 0xFFFF, hs.idle_turns);
        h_emit(&b);
    }
    if (hs.idle_turns >= H_IDLE_END && hs.forfeit < 0) {
        if (!fightGetFightResultId()) {
            colo_log("harness: %d turns with no message and no choice: the battle is ended as a draw\n", hs.idle_turns);
            fightSetFightResultId(RESULT_DRAW);
        }
        return 1;
    }
    /* A Pokemon held to its move (a two-turn move's second turn, Outrage, Rollout, Uproar, Bide: the game's conditions
     * 0x12 and 0x22) is not asked, and its action is not last turn's: fightTrainerSelectFightAction has just cleared
     * the trainer's actions. The game's menu and its AI make the held action as they pass the Pokemon
     * (fightOutPokemonCheckFightActionSelect's create: fightMenuFightTrainerGcHeroOpenMenu, fightTrainerAiSelectFightAction);
     * here that is ours to do. Without it the held Pokemon never moved again and was never asked again. */
    for (u32 j = 0; j < (hs.doubles ? 2u : 1u) && !test_bug; j++) {
        gptr fop = h_out(trainer, j);
        if (!fop || (fightOutPokemonCheckFightActionSelect(fop, 0) & 0xFF)) continue;
        fightOutPokemonCheckFightActionSelect(fop, 1);
        colo_log("harness: side %d slot %u goes on with the move it is held to\n", side, (unsigned)j);
    }
    /* a Pokemon to choose for that the turn's first look left out (it was held then), asked now */
    for (u32 j = 0; j < (hs.doubles ? 2u : 1u); j++) {
        gptr fop = h_out(trainer, j);
        if (!fop || !(fightOutPokemonCheckFightActionSelect(fop, 0) & 0xFF)) continue;
        int asked = 0;
        for (int i = 0; i < hs.nreq; i++) asked |= hs.req[i].kind == H_KIND_MOVE && hs.req[i].fop == fop && !hs.req[i].applied;
        if (!asked) { HReq* r = h_open(H_KIND_MOVE, trainer, side, (int)j, fop); if (r) { h_state(); h_post(r); } }
    }
    h_wait(side, H_KIND_MOVE);
    /* (slot order, as the menus choose) */
    for (int slot = 0; slot < 2; slot++)
        for (int i = 0; i < hs.nreq; i++) {
            HReq* r = &hs.req[i];
            if (r->kind == H_KIND_MOVE && r->side == side && r->slot == slot && r->answered && !r->applied) h_apply(r);
        }
    h_drop_answered();
    /* a forfeit asked for while the side had no choice open (its Pokemon held to their moves): it gives in all the same */
    if (hs.forfeit == side && o.gave_in != side) {
        gptr fop = h_out(trainer, 0);
        if (!fop) fop = h_out(trainer, 1);
        if (fop) h_give_in(trainer, side, fop);
    }
    hs.batch_done[side] = 1;
    return 1;
}

/* fightTrainerSelectIrekaeFightPokemon: the party member that comes in (its entry id), from the answers given */
static s32 h_irekae(gptr trainer)
{
    int side = side_of(trainer);
    int any = 0;
    for (u32 i = 0; i < TEAM; i++) any |= h_can_come_in(trainer, i, 0);
    if (!any) return fightTrainerTimeOutSelectIrekaeFightPokemon(trainer);
    for (int i = 0; i < hs.nreq; i++) if (hs.req[i].kind == H_KIND_SWITCH && hs.req[i].side == side) hs.req[i].applied = 1;   /* (replaced) */
    h_drop_answered();
    HReq* r = h_open(H_KIND_SWITCH, trainer, side, -1, 0);
    if (!r) return fightTrainerTimeOutSelectIrekaeFightPokemon(trainer);
    int id = r->id;
    h_state();
    h_post(r);
    h_wait(side, H_KIND_SWITCH);
    r = h_req(id);
    s32 entry = -1;
    if (r && r->pos >= 0 && h_can_come_in(trainer, (u32)r->pos, 0)) entry = (s16)fightPokemon_GetEntryId(h_party(trainer, (u32)r->pos));
    if (r) r->applied = 1;
    h_drop_answered();
    if (entry < 0) entry = fightTrainerTimeOutSelectIrekaeFightPokemon(trainer);
    colo_log("harness: side %d sends in entry %d\n", side, entry);
    return entry;
}

static void h_choose(const J* c)
{
    const J* action = j_get(c, "action");
    h_choose_id = (int)j_num(c, "id", -1);
    if (!hs.in_battle) { h_error("choose", "no battle is running"); return; }
    if (!action || action->t != JOBJ) { h_error("choose", "action is needed"); return; }
    HReq* r = h_req((int)j_num(c, "id", -1));
    if (!r || r->answered || r->applied) { h_error("choose", "no request is open with that id"); return; }
    const char* type = j_str(action, "type");
    if (r->kind == H_KIND_SWITCH || (type && !strcmp(type, "switch"))) {
        int pos = (int)j_num(action, "pos", -1);
        if (r->kind == H_KIND_MOVE && h_trapped(r->fop)) { h_error("choose", "that Pokemon cannot switch out now"); return; }
        if (pos < 0 || pos >= TEAM || !h_can_come_in(r->trainer, (u32)pos, r->kind == H_KIND_MOVE ? r->fop : 0)) { h_error("choose", "that party member cannot come in"); return; }
        for (int i = 0; i < hs.nreq; i++) {
            const HReq* q = &hs.req[i];
            if (q != r && q->side == r->side && q->answered && !q->applied && q->act == H_ACT_SWITCH && q->pos == pos) {
                h_error("choose", "the other Pokemon is already changing to that one");
                return;
            }
        }
        r->act = H_ACT_SWITCH; r->pos = pos; r->answered = 1;
        return;
    }
    if (!type || strcmp(type, "move")) { h_error("choose", "action type must be move or switch"); return; }
    r->mega = j_flag(action, "mega");
    r->zmove = j_flag(action, "zmove");
    r->dynamax = 0;
    u32 dturns = 0, dbase = 0; int dgmax = 0;
    int dyn_now = colo_bridge_dynamax_on() && colo_bridge_dynamax_state(r->fop, &dturns, &dgmax, &dbase);
    if (j_flag(action, "dynamax") && !dyn_now) {
        if (!colo_bridge_dynamax_on() || !colo_gen8_dynamax_possible(r->fop)) { h_error("choose", "that Pokemon cannot Dynamax now"); return; }
        if (r->mega || r->zmove) { h_error("choose", "Dynamax cannot go with Mega Evolution or a Z-Move"); return; }
        r->dynamax = 1;
    }
    if (dyn_now && (r->mega || r->zmove)) { h_error("choose", "Dynamax cannot go with Mega Evolution or a Z-Move"); return; }
    const char* target = j_str(action, "target");
    r->target = !target ? H_T_DEFAULT : !strcmp(target, "foe0") ? H_T_FOE0 : !strcmp(target, "foe1") ? H_T_FOE1 : !strcmp(target, "ally") ? H_T_ALLY : H_T_DEFAULT;
    if (h_struggles(r->fop)) { r->act = H_ACT_MOVE; r->move_slot = 0; r->answered = 1; return; }
    int slot = (int)j_num(action, "slot", -1);
    if (slot < 0 || slot > 3) { h_error("choose", "move slot must be 0 to 3"); return; }
    u32 move = pokemon_GetPokemonWazaDataId(fightOutPokemonGetPokemonPtr(r->fop), (u32)slot) & 0xFFFF;
    if (!move) { h_error("choose", "there is no move in that slot"); return; }
    if (r->dynamax || dyn_now) {   /* (its Max Move's own rule: Showdown's maxMoveDisabled) */
        u32 power = 0; int guard = 0;
        gptr pokemon = fightOutPokemonGetPokemonPtr(r->fop);
        if (colo_bridge_max_move(r->fop, (u32)slot, 1, &power, &guard) && h_max_disabled(r->fop, pokemon, (u32)slot, guard)) {
            h_error("choose", "that Max Move cannot be used now");
            return;
        }
    } else if (fightOutPokemonCheckCanOutOkWazaBanme(r->fop, (u32)slot, 0, 0) & 0xFF) { h_error("choose", "that move cannot be used now"); return; }
    if (!fightSeqSelectDefensePokemonPtr(r->fop, move, fightFloor_GetFightType(0) & 0xFF, 0, 1, 0, -1) && h_range(move) != 5) {
        h_error("choose", "the move has no target now");
        return;
    }
    const J* revive = j_get(action, "revive_pos");
    if (revive) {
        if (move != SP11_REVIVE_MOVE || r->dynamax || dyn_now ||
            revive->t != JNUM || !(revive->n >= 0 && revive->n < TEAM) || revive->n != (int)revive->n) {
            h_error("choose", "revive_pos requires Revival Blessing and a party position");
            return;
        }
        int entry = sp11_revive_entry(r->trainer, (u32)revive->n);
        if (entry < 0 || !sp11_revive_pick(r->fop, entry)) {
            h_error("choose", "that party member cannot be revived");
            return;
        }
    }
    r->act = H_ACT_MOVE; r->move_slot = slot; r->answered = 1;
}

/* ---- the teams ---- */

static int h_lookup_nature(const J* v)
{
    if (!v) return -1;
    if (v->t == JNUM) return (int)v->n % 25;
    if (v->t != JSTR) return -1;
    char want[32], have[32];
    h_norm(v->s, want, sizeof want);
    for (int i = 0; i < 25; i++) { h_norm(NATURES[i], have, sizeof have); if (!strcmp(want, have)) return i; }
    return -1;
}
static int h_stat(const J* v, int k, int fallback)
{
    if (!v) return fallback;
    if (v->t == JNUM) return (int)v->n;
    double n = j_num(v, STATS[k], -1);
    if (n < 0) {   /* (Showdown's long names too) */
        static const char* const LONG[6] = {"hp", "attack", "defense", "special-attack", "special-defense", "speed"};
        n = j_num(v, LONG[k], fallback);
    }
    return (int)n;
}

/* the form a member asks for: a number (the 3DS games' form number) or a word for the common ones */
static int h_form(const J* v)
{
    if (!v || v->t == JNULL) return 0;
    if (v->t == JNUM) return v->n >= 0 && v->n < 255 ? (int)v->n : -1;
    if (v->t != JSTR) return -1;
    char want[32];
    h_norm(v->s, want, sizeof want);
    if (!want[0] || !strcmp(want, "NORMAL") || !strcmp(want, "BASE")) return 0;
    if (!strcmp(want, "ALOLA") || !strcmp(want, "ALOLAN")) return 1;
    return -1;
}

/* ---- Zacian and Zamazenta : holding the Rusted Sword / Rusted Shield (host/gen9_items.h
 * G9_RUSTED_SWORD, G9_RUSTED_SHIELD: the port's 0x339, 0x33A) each is its Crowned form for the whole battle, its Iron
 * Head Behemoth Blade / Behemoth Bash, as Showdown makes them at the battle's start (sim/battle.ts, team validation's
 * Crowned rule); a Crowned one without its item is its base form, Behemoth Blade / Bash Iron Head again. The forms are
 * rows of their own (the expansion's: Zacian-Crowned and Zamazenta-Crowned), found as the row of that National
 * number with the Steel type (the Hero's base rows are Fairy and Fighting alone). ---- */
enum { H_RUSTED_SWORD = 0x339, H_RUSTED_SHIELD = 0x33A, H_TYPE_STEEL = 8,
       N_IRON_HEAD = 442, N_BEHEMOTH_BLADE = 781, N_BEHEMOTH_BASH = 782 };
static u32 h_national(u32 species) { return species ? pokemonGetStatus(0, species & 0xFFFF, 0x65, 0) & 0xFFFF : 0; }
static int h_steel(u32 species)
{
    gptr d = pokemonDataBiosGetPtr(species);
    return d && ((pokemonDataBiosGetZokuseiDataId(d, 0) & 0xFF) == H_TYPE_STEEL || (pokemonDataBiosGetZokuseiDataId(d, 1) & 0xFF) == H_TYPE_STEEL);
}
/* the row of a National number's base (steel 0) or Crowned (steel 1) form, 0 for none */
static u32 h_crowned_row(u32 national, int steel)
{
    static u32 found[2][2];
    u32 k = national == 889;
    if (!found[k][steel]) {
        for (u32 row = 1, rows = h_species_rows(); row < rows; row++)
            if (h_national(row) == national && h_steel(row) == steel) { found[k][steel] = row; break; }
    }
    return found[k][steel];
}
static u32 h_game_move(u32 national) { return colo_xd_move(national >= 355 ? national + 3 : national); }   /* (host/gen6_moves.inc g6_national's reverse) */
static void h_crowned(HMember* out)
{
    u32 national = h_national(out->species);
    if (national != 888 && national != 889) {
        if (out->item == colo_xd_item(H_RUSTED_SWORD) || out->item == colo_xd_item(H_RUSTED_SHIELD))
            colo_log("harness: a Rusted item on row %u (National %u): no form change\n", (unsigned)out->species, (unsigned)national);
        return;
    }
    u32 own = colo_xd_item(national == 888 ? H_RUSTED_SWORD : H_RUSTED_SHIELD);
    int crowned = out->item == own;
    u32 row = h_crowned_row(national, crowned);
    if (!row) { colo_log("harness: #%u: no %s row (item %u, its own %u)\n", (unsigned)national, crowned ? "Crowned" : "base", (unsigned)out->item, (unsigned)own); return; }
    u32 iron = h_game_move(N_IRON_HEAD), behemoth = h_game_move(national == 888 ? N_BEHEMOTH_BLADE : N_BEHEMOTH_BASH);
    u32 from = crowned ? iron : behemoth, to = crowned ? behemoth : iron;
    int has_to = 0;
    for (u32 i = 0; i < out->nmoves; i++) has_to |= out->moves[i] == to;
    for (u32 i = 0; i < out->nmoves; i++) {
        if (out->moves[i] != from) continue;
        if (has_to) { for (u32 j = i + 1; j < out->nmoves; j++) out->moves[j - 1] = out->moves[j]; out->nmoves--; i--; }
        else { out->moves[i] = to; has_to = 1; }
    }
    if (row != out->species) colo_log("harness: #%u %s: row %u for %u\n", (unsigned)national, crowned ? "Crowned (its Rusted item)" : "its base form (no Rusted item)", (unsigned)row, (unsigned)out->species);
    out->species = row;
    out->form = 0;
}

/* ---- Palafin: it always starts in its Zero Form; Zero to Hero makes it the Hero in the
 * battle (host/gen9_battleforms.inc). A set asking for the Hero's row (the expansion's Palafin-Hero) plays as Palafin's
 * own row, the first of its National number. ---- */
static void h_palafin_zero(HMember* out)
{
    if (h_national(out->species) != 964) return;
    static u32 zero;
    if (!zero) for (u32 row = 1, rows = h_species_rows(); row < rows; row++) if (h_national(row) == 964) { zero = row; break; }
    if (!zero || zero == out->species) return;
    colo_log("harness: Palafin: row %u for %u (it starts in its Zero Form)\n", (unsigned)zero, (unsigned)out->species);
    out->species = zero;
    out->form = 0;
}

/* ---- Bonsly and Munchlax: XD has a row of its own for each (413 and 414, its Poke Spots' and its story's), before the packs'
 * rows of the same names, so the first of two equal names, and the names tables made from them, led a team to XD's. Munchlax's
 * is a shell: no base stats, no abilities, no face picture; Bonsly's has other base stats than its own; both show the disc's
 * models. A team's are the pack's rows (their National numbers', as host/mechanics.c numbers them), if a pack has them. ---- */
enum { XD_OWN_BONSLY = 413, XD_OWN_MUNCHLAX = 414, N_BONSLY = 438, N_MUNCHLAX = 446, PACK_SPECIES = 26 };
extern int colo_pokemon_packs_species(u32 id);
static void h_poke_spot(HMember* out)
{
    if (out->species != XD_OWN_BONSLY && out->species != XD_OWN_MUNCHLAX) return;
    const u32 row = colo_xd_species((out->species == XD_OWN_BONSLY ? N_BONSLY : N_MUNCHLAX) + PACK_SPECIES);
    if (!colo_pokemon_packs_species(row)) return;
    colo_log("harness: row %u for XD's own %u\n", (unsigned)row, (unsigned)out->species);
    out->species = row;
}

static int h_member(const J* m, HMember* out, char* why, size_t room)
{
    memset(out, 0, sizeof *out);
    const J* sp = j_get(m, "species");
    out->species = h_find(sp, h_species_name, h_species_rows(), NULL, 0);
    if (!out->species) { snprintf(why, room, "species not known to this game: %s", sp && sp->t == JSTR ? sp->s : "?"); return 0; }
    h_poke_spot(out);   /* (Bonsly and Munchlax: the pack's, not XD's Poke Spots') */
    int level = (int)j_num(m, "level", 50);
    out->level = (u32)(level < 1 ? 1 : level > 100 ? 100 : level);
    const J* it = j_get(m, "item");
    if (it && !(it->t == JNULL || (it->t == JSTR && !it->s[0]))) {
        out->item = h_find(it, h_item_name, H_ITEMS, NULL, 0);
        if (!out->item) { snprintf(why, room, "item not known to this game: %s", it->t == JSTR ? it->s : "?"); return 0; }
    }
    out->ability = (u32)j_num(m, "ability", 0);
    if (out->ability > 2) out->ability = 0;
    int nature = h_lookup_nature(j_get(m, "nature"));
    out->nature = nature < 0 ? 25 : (u32)nature;   /* (25: any) */
    out->shiny = j_flag(m, "shiny");
    const char* g = j_str(m, "gender");
    out->gender = !g || !g[0] ? -1 : (g[0] == 'M' || g[0] == 'm') ? 0 : (g[0] == 'F' || g[0] == 'f') ? 1 : -1;
    int form = h_form(j_get(m, "form"));
    const char* fname = j_str(m, "form");
    if (fname && fname[0] && sp && sp->t == JSTR) {
        /* a form by its name: its own row, as XD_HARNESS_NAMES has it ("Rotom" and "wash": Rotom-Wash's) */
        char key[64], f[32], k2[96];
        h_norm(sp->s, key, sizeof key); h_norm(fname, f, sizeof f);
        snprintf(k2, sizeof k2, "%s%s", key, f);
        if (strlen(k2) < 64) {
            u32 row = h_alias('s', k2);
            if (!row && form == 1) { snprintf(k2, sizeof k2, "%sALOLA", key); row = h_alias('s', k2); }
            if (row && row < h_species_rows()) { out->species = row; if (form < 0) form = 0; }
        }
    }
    if (form < 0) { snprintf(why, room, "form not known to this game: %s", fname ? fname : "?"); return 0; }
    out->form = (u32)form;
    double shadow = j_num(m, "shadow", 0);
    if (shadow != 0 && (shadow < 1 || shadow > 0xFFFF || !deckGetDeckDarkPokemon((u32)shadow))) {
        snprintf(why, room, "shadow id not known to this game: %g", shadow);
        return 0;
    }
    out->shadow = (u32)shadow;
    out->friendship = (u32)j_num(m, "friendship", 255);
    if (out->friendship > 255) out->friendship = 255;
    const J* moves = j_get(m, "moves");
    if (!moves || moves->t != JARR || j_len(moves) < 1 || j_len(moves) > 4) { snprintf(why, room, "moves must be a list of 1 to 4"); return 0; }
    for (int k = 0; k < j_len(moves); k++) {
        const J* mv = j_at(moves, k);
        u32 id = h_find(mv, h_move_name, h_move_rows(), MOVE_ALIASES, sizeof MOVE_ALIASES / sizeof MOVE_ALIASES[0]);
        if (!id) { snprintf(why, room, "move not known to this game: %s", mv && mv->t == JSTR ? mv->s : "?"); return 0; }
        int again = 0;
        for (u32 i = 0; i < out->nmoves; i++) again |= out->moves[i] == id;
        if (!again) out->moves[out->nmoves++] = id;
    }
    for (int k = 0; k < 6; k++) {
        int iv = h_stat(j_get(m, "ivs"), k, 31), ev = h_stat(j_get(m, "evs"), k, 0);
        out->ivs[k] = (u32)(iv < 0 ? 0 : iv > 31 ? 31 : iv);
        out->evs[k] = (u32)(ev < 0 ? 0 : ev > 255 ? 255 : ev);
    }
    h_crowned(out);   /* (Zacian and Zamazenta: Crowned with their Rusted item) */
    h_palafin_zero(out);   /* (Palafin: its Zero Form to start) */
    return 1;
}

/* a personality with the member's nature, gender and shininess, from the battle's stream */
static u32 h_personality(const HMember* m, u32 trainer)
{
    gptr d = pokemonDataBiosGetPtr(m->species);
    u32 ratio = d ? pokemonDataBiosGetSexRatio(d) & 0xFF : 0xFF;
    u32 tx = (trainer >> 16) ^ (trainer & 0xFFFF), pid = 0;
    for (u32 n = 0; n < 4000000u; n++) {
        u32 lo = next_random(), hi = next_random();
        if (m->shiny) hi = (tx ^ lo ^ (next_random() & 7)) & 0xFFFF;
        pid = hi << 16 | lo;
        int shiny = ((tx ^ hi ^ lo) & 0xFFFF) < 8;
        if (shiny != m->shiny) continue;
        if (m->nature < 25 && pid % 25 != m->nature) continue;
        if (m->gender >= 0 && ratio != 0 && ratio < 0xFE && ((pid & 0xFF) < ratio ? 1 : 0) != m->gender) continue;
        break;
    }
    return pid;
}

static void h_make(gptr p, const HMember* m, int side)
{
    gptr attest = gamedataGetStatus(0, 1);
    memset(G(p), 0, POKEMON_SIZE);
    pokemonCreate(p, m->species, m->level, attest);
    if (m->form) { wr8(p + 0xC1, 'F'); wr8(p + 0xC1 + 1, 'V'); wr8(p + 0xC1 + 2, (u8)m->form); }   /* (online.c's put_look) */
    u32 trainer = 0x30390000u + (u32)side * 0x1111u;
    pokemonSetStatus(p, 0, 0x75, 0, trainer);
    pokemonSetStatus(p, 0, 0x6F, 0, h_personality(m, trainer));
    pokemonSetStatus(p, 0, 0xB7, 0, m->ability == 1 && pokemonGetStatus(0, m->species, 0x17, 1) ? 1 : 0);
    colo_pokemon_set_hidden(p, m->ability == 2 && colo_species_hidden_of(colo_rules_species(m->species)));
    pokemonSetStatus(p, 0, 0x82, 0, m->item);
    pokemonSetStatus(p, 0, 0x99, 0, m->friendship);
    for (u32 k = 0; k < 6; k++) { pokemonSetStatus(p, 0, 0x93 + k, 0, m->ivs[k]); pokemonSetStatus(p, 0, 0x8D + k, 0, m->evs[k]); }
    for (u32 k = 0; k < 4; k++) {
        if (k >= m->nmoves) { pokemonWazaInit(p, k); continue; }
        pokemonWazaCreate(p, k, m->moves[k]);
        pokemonSetStatus(p, 0, 0x81, k, 3);
        pokemonSetStatus(p, 0, 0x80, k, h_max_pp(m->moves[k], p, k));
    }
    if (m->shadow) {
        /* a Shadow Pokemon: the game's own for that id (its Shadow moves are the disc's DDPK row's, in their slots; the
         * other slots keep the start's moves, shown since its heart gauge is empty) */
        pokemonBiosSetDarkpokemonDataId(p, m->shadow);
        colo_log("harness: side %d %u is Shadow id %u (shadow %u, heart level %u), its Shadow moves %u %u %u %u\n", side,
                 (unsigned)m->species, (unsigned)m->shadow, (unsigned)(pokemonIsDarkPokemon(p) & 0xFF), (unsigned)(pokemonGetDarkPokemonLevel(p) & 0xFF),
                 (unsigned)(darkPokemonBiosGetTemotiDarkWaza(m->shadow, 0) & 0xFFFF), (unsigned)(darkPokemonBiosGetTemotiDarkWaza(m->shadow, 1) & 0xFFFF),
                 (unsigned)(darkPokemonBiosGetTemotiDarkWaza(m->shadow, 2) & 0xFFFF), (unsigned)(darkPokemonBiosGetTemotiDarkWaza(m->shadow, 3) & 0xFFFF));
    }
    pokemonResetBasisStatus(p);
}

static void h_build_team(int side)
{
    gptr hero = o.hero[side];
    const char* name = o.names[side];
    for (int i = 0; i < 16; i++) { wr16(o.name + (u32)i * 2, name[i] == '_' ? ' ' : (u8)name[i]); if (!name[i]) break; }
    wr16(o.name + 30, 0);
    memset(G(hero), 0, HERO_SIZE);
    heroCreate(hero, o.name, 0);
    for (int j = 0; j < hs.team_n[side]; j++) {
        h_make(o.pokemon, &hs.team[side][j], side);
        heroAddPokemon(hero, o.pokemon);
        log_pokemon(side, j, o.pokemon);
    }
}

/* the battle the start asked for, put in VS MODE's work as online.c's colo_online_versus puts its one */
static void h_set_up(void)
{
    /* (the count of numbers given starts anew too: move_doubles.inc works out who a move on several hits from both, so
     * that a battle goes the same way whatever was played before it) */
    o.rng = o.seed; o.draws = 0; o.building = 1;
    for (int side = 0; side < 2; side++) h_build_team(side);
    o.building = 0; o.built = 1;
    o.size = hs.team_n[0] > hs.team_n[1] ? hs.team_n[0] : hs.team_n[1];
    o.rules.doubles = hs.doubles;
    o.stage = 0;
    for (int i = 0; i < STAGES; i++) if (STAGE_ROWS[i] == hs.arena) o.stage = i;
    { extern void colo_stages_card_row(u32 row); colo_stages_card_row(hs.arena); }   /* (host/xd/stages.c: an added stage's name on VS MODE's cards) */
    for (int side = 0; side < 2; side++) { o.look[side].given = 1; o.look[side].hero = hs.trainers[side]; o.look[side].file[0] = 0; }
    h_trainer_models();
    wr32(CB + CB_MODE, 0);
    wr32(CB + CB_STATE, o.rules.doubles ? 1 : 0);
    wr32(CB + CB_RULE_TYPE, 0);
    wr32(CB + CB_SELECTION, (u32)o.stage);
    wr32(CB + CB_FLOOR_SELECT, (u32)o.stage);
    wr8(CB + CB_NAME_INDEX, 0);
    wr32(CB + CB_VERSUS, VERSUS_PLAYERS);
    for (int i = 0; i < 2; i++) {
        gptr t = CB + CB_TRAINER_ORG + (u32)i * TRAINER_SIZE;
        menuCBBios_InitTrainerFromHero(t, o.hero[i], TRAINER_XD_HERO);
        wr16(t + T_PLAYER, (u16)i);
        wr32(t + T_CONTROLLER, (u32)i + 1);
        wr32(t + T_VERSUS, (u32)i);
    }
    for (int i = 2; i < 4; i++) wr32(CB + CB_TRAINER_ORG + (u32)i * TRAINER_SIZE + T_CONTROLLER, 0);
    gptr rule = CB + CB_RULE;
    wr16(rule + RULE_COUNT, (u16)o.size);
    wr16(rule + RULE_COUNT_OFF, 0);
    menuCB_InitBattle(CB);
    for (int i = 0; i < 2; i++) {
        toolentryTaisenInitPokemonOrder(i);
        for (int k = 0; k < hs.team_n[i]; k++) toolentryTaisenSetEtnryPokemonOrder(i, k);
        toolentryTaisenEntryPokemon(i);
    }
    {
        u32 kind = fightEncountDataBiosGetFightKind(fightEncountDataBiosGetPtr(o.rules.doubles ? ENCOUNTER_DOUBLE : ENCOUNTER_SINGLE));
        gptr k = fightKindDataBiosGetPtr(kind);
        u32 sighting = k ? rd8(k + H_KIND_SIGHTING) : 0;
        set_kind(kind);   /* (its Reverse Mode flag, KIND_HYPER_MODE, is 0: a Shadow Pokemon never goes into Reverse Mode) */
        /* no Snag Machine sighting scene for a Shadow Pokemon sent out (the hero's model and "...!" text, story battles') */
        if (k) wr8(k + H_KIND_SIGHTING, 0);
        colo_log("harness: fight kind %u: Reverse Mode %u, sighting scene %u (now 0), Call %u\n", (unsigned)kind,
                 k ? (unsigned)rd8(k + KIND_HYPER_MODE) : 0u, (unsigned)sighting, k ? (unsigned)rd8(k + H_KIND_CALL) : 0u);
    }
    /* each battle anew */
    o.fighting = 0; o.over_at = 0; o.winner = -1; o.gave_in = -1; o.aborted = 0; o.time_up = 0; o.clock = 0; o.clock_from = 0;
    memset(o.rested, 0, sizeof o.rested);
    hs.turn_seen = 0; hs.batch_made = 0; hs.nreq = 0; hs.ended = 0;
    hs.turn_busy = 0; hs.idle_turns = 0; hs.stall_said = 0;
    hs.in_battle = 1;
    hs.want_start = 0;
    hs.setting_up = 0;
    colo_log("harness: battle %s set up: %s, arena %u, %d vs %d Pokemon, seed %u, trainers %s and %s\n", hs.match, hs.format, hs.arena,
             hs.team_n[0], hs.team_n[1], o.seed, HEROES[hs.trainers[0]], HEROES[hs.trainers[1]]);
}

static void h_start(const J* c)
{
    if (hs.in_battle || hs.want_start || hs.setting_up) { h_error("start", "a battle is already running"); return; }
    const J* teams = j_get(c, "teams");
    if (!teams || teams->t != JARR || j_len(teams) != 2) { h_error("start", "teams must be a list of two teams"); return; }
    const char* format = j_str(c, "format");
    int doubles = format && !strcmp(format, "doubles");
    int least = doubles ? 2 : 1;
    char why[160];
    static HMember team[2][H_TEAM];
    int count[2];
    for (int side = 0; side < 2; side++) {
        const J* t = j_at(teams, side);
        count[side] = j_len(t);
        if (!t || t->t != JARR || count[side] < least || count[side] > H_TEAM) {
            snprintf(why, sizeof why, "a team needs %d to 6 Pokemon", least);
            h_error("start", why);
            return;
        }
        for (int k = 0; k < count[side]; k++) if (!h_member(j_at(t, k), &team[side][k], why, sizeof why)) { h_error("start", why); return; }
    }
    int trainers[2] = {hs.trainers[0], hs.trainers[1]};
    const J* tr = j_get(c, "trainers");
    for (int side = 0; tr && tr->t == JARR && side < 2 && side < j_len(tr); side++) {
        const J* v = j_at(tr, side);
        int hero = -1;
        if (v->t == JNUM && v->n >= 0 && v->n < LOOK_HEROES) hero = (int)v->n;
        else if (v->t == JSTR) {
            char want[32], have[32];
            h_norm(v->s, want, sizeof want);
            for (int i = 0; i < LOOK_HEROES; i++) { h_norm(HEROES[i], have, sizeof have); if (!strcmp(want, have)) hero = i; }
        }
        if (hero < 0) { snprintf(why, sizeof why, "trainer not known to this game: %s", v->t == JSTR ? v->s : "?"); h_error("start", why); return; }
        trainers[side] = hero;
    }
    memcpy(hs.team, team, sizeof team);
    hs.team_n[0] = count[0]; hs.team_n[1] = count[1];
    hs.doubles = doubles;
    snprintf(hs.format, sizeof hs.format, "%s", doubles ? "doubles" : "singles");
    hs.trainers[0] = trainers[0]; hs.trainers[1] = trainers[1];
    h_arenas();
    const J* arena = j_get(c, "arena");
    if (arena && arena->t == JNUM) hs.arena = (u32)arena->n;
    else {
        hs.arena = hs.arenas[h_rand() % (unsigned)hs.narenas];
        for (int guard = 0; guard < 16 && hs.narenas > 1 && hs.arena == hs.last_arena; guard++) hs.arena = hs.arenas[h_rand() % (unsigned)hs.narenas];
    }
    hs.last_arena = hs.arena;
    hs.bgm = (u32)j_num(c, "bgm", 0);
    o.seed = j_get(c, "seed") ? (u32)j_num(c, "seed", 0) : (u32)(h_rand() ^ (h_rand() << 12));
    hs.seed = o.seed;
    const J* names = j_get(c, "names");
    for (int side = 0; side < 2; side++) {
        const J* v = j_at(names, side);
        const char* given = v && v->t == JSTR && v->s[0] ? v->s : side ? "RED" : "BLUE";
        size_t n = 0;
        for (const unsigned char* ch = (const unsigned char*)given; *ch && n < 10; ch++) if (*ch >= 0x20 && *ch < 0x7F) o.names[side][n++] = (char)*ch;
        o.names[side][n] = 0;
    }
    snprintf(hs.match, sizeof hs.match, "%s", j_str(c, "match") ? j_str(c, "match") : "m");
    hs.want_start = 1;
    hs.ready_sent = 0;
    colo_log("harness: start %s taken\n", hs.match);
    h_mark("start taken");
}

/* ---- the commands ---- */

static void h_hello(void)
{
    HBuf b = {0};
    char id[8] = {0};
    colo_disc_read(id, 0, 6);
    h_arenas();
    hb_add(&b, "{\"ev\":\"hello\",\"bridge\":2,\"game\":", 32); hb_str(&b, id);
    hb_add(&b, ",\"shadow\":true", 14);   /* (a start member may be a Shadow Pokemon) */
    hb_printf(&b, ",\"species_rows\":%u,\"move_rows\":%u,\"ability_rows\":%u,\"levels\":\"each\",\"trainers\":[", h_species_rows(), h_move_rows(), (u32)H_ABILITIES);
    for (int i = 0; i < LOOK_HEROES; i++) { if (i) hb_add(&b, ",", 1); hb_str(&b, HEROES[i]); }
    hb_add(&b, "],\"arenas\":[", 12);
    for (int i = 0; i < hs.narenas; i++) { if (i) hb_add(&b, ",", 1); h_arena_json(&b, hs.arenas[i]); }
    hb_add(&b, "]}", 2);
    h_emit(&b);
    hs.hello_sent = 1;
}

static int h_table_info(const char* which);
static void h_table(const char* which)
{
    if (h_table_info(which)) return;
    HBuf b = {0};
    char name[96];
    if (!strcmp(which, "arenas")) {
        colo_stages_sync();
        hb_add(&b, "{\"ev\":\"table\",\"name\":\"arenas\",\"rows\":[", 38);
        for (u32 i = 0; i < h_count(FIGHT_FLOOR_DATA_NUMBER); i++) { if (i) hb_add(&b, ",", 1); h_arena_json(&b, i); }
        hb_add(&b, "]}", 2);
        h_emit(&b);
        return;
    }
    if (!strcmp(which, "heap")) {
        /* the game's OSAlloc heaps as they stand (read only): HeapArray's descriptors {size, free list, used list} and
         * each free cell {prev, next, size}; "current" is __OSCurrHeap, the heap rooms, models and effects come from */
        gptr heaps = rd32(0x804EAA80u);
        hb_printf(&b, "{\"ev\":\"table\",\"name\":\"heap\",\"current\":%d,\"heaps\":[", (int)rd32(0x804E80F8u));
        for (int h = 0, n = 0; heaps && h < 16; h++) {
            s32 size = (s32)rd32(heaps + 12u * (u32)h);
            if (size <= 0) continue;
            u32 free = 0, largest = 0, cells = 0;
            for (gptr c = rd32(heaps + 12u * (u32)h + 4); c && cells < 100000; c = rd32(c + 4), cells++) {
                u32 sz = rd32(c + 8);
                free += sz;
                if (sz > largest) largest = sz;
            }
            hb_printf(&b, "%s{\"id\":%d,\"size\":%d,\"free\":%u,\"largest\":%u,\"free_cells\":%u}", n++ ? "," : "", h, (int)size, free, largest, cells);
        }
        hb_add(&b, "]}", 2);
        h_emit(&b);
        return;
    }
    if (!strcmp(which, "trainers")) {
        hb_add(&b, "{\"ev\":\"table\",\"name\":\"trainers\",\"rows\":[", 40);
        for (int i = 0; i < LOOK_HEROES; i++) { hb_printf(&b, "%s[%d,", i ? "," : "", i); hb_str(&b, HEROES[i]); hb_add(&b, "]", 1); }
        hb_add(&b, "]}", 2);
        h_emit(&b);
        return;
    }
    int species = !strcmp(which, "species"), moves = !strcmp(which, "moves"), abilities = !strcmp(which, "abilities");
    const char* table = species ? "species" : moves ? "moves" : abilities ? "abilities" : "items";
    HNameOf name_of = species ? h_species_name : moves ? h_move_name : abilities ? h_ability_name : h_item_name;
    u32 rows = species ? h_species_rows() : moves ? h_move_rows() : abilities ? (u32)H_ABILITIES : (u32)H_ITEMS;
    hb_add(&b, "{\"ev\":\"table\",\"name\":", 21); hb_str(&b, table); hb_add(&b, ",\"rows\":[", 9);
    int first = 1;
    for (u32 i = 1; i < rows; i++) {
        u32 key = name_of(i);
        if (!key || !h_name(name, sizeof name, key)[0]) continue;
        hb_printf(&b, "%s[%u,", first ? "" : ",", i);
        hb_str(&b, name);
        if (species) {
            gptr d = pokemonDataBiosGetPtr(i);
            hb_printf(&b, ",%u", pokemonGetStatus(0, i, 0x65, 0) & 0xFFFF);   /* (the National Dex number) */
            (void)d;
        }
        hb_add(&b, "]", 1);
        first = 0;
    }
    hb_add(&b, "]}", 2);
    h_emit(&b);
}

/* ---- fact tables from the game's own rows (species_info, moves_info, items_info): what the rules the game runs
 * make of each row now ---- */
extern u32 pokemonDataBiosGetTokuseiDataId(gptr data, u32 index);
extern u32 pokemonDataBiosGetBasisMaxHp(gptr data);
extern u32 pokemonDataBiosGetBasisPhyAtk(gptr data);
extern u32 pokemonDataBiosGetBasisPhyDef(gptr data);
extern u32 pokemonDataBiosGetBasisSpeAtk(gptr data);
extern u32 pokemonDataBiosGetBasisSpeDef(gptr data);
extern u32 pokemonDataBiosGetBasisNimbleness(gptr data);
extern u32 pokemonDataBiosGetWeight(gptr data);
extern u32 wazaDB_GetIryoku(u32 move);
extern u32 wazaDB_GetAvg(u32 move);
extern u32 wazaDB_GetPp(u32 move);
extern u32 wazaDB_GetPri(u32 move);
extern u32 wazaDB_GetZokuseiDataId(u32 move);
extern u32 wazaCheckDarkWaza(u32 move);
extern u32 colo_move_category_shown(u32 move);
extern u32 colo_rules_move(u32 move);
extern u32 colo_rules_item(u32 item);
extern u32 colo_species_hidden(u32 species);
extern gptr itemDataBiosGetPtr(u32 item);
extern u32 itemDataBiosGetKind(gptr data);
extern u32 itemDataBiosGetItemSoubiDataId(gptr data);
extern u32 itemDataBiosGetItemEffectParam(gptr data, u32 index);
extern int colo_bridge_item_role(u32 item, u32* a, u32* b, const char** text, gptr* zname);

static void h_named_text(HBuf* b, const char* field, gptr text)
{
    hb_printf(b, ",\"%s\":", field);
    HBuf t = {0};
    if (text) h_text(&t, text, 64);
    hb_str(b, t.p ? t.p : "");
    hb_free(&t);
}
/* a field with a name by its message key */
static void h_named(HBuf* b, const char* field, u32 key)
{
    hb_printf(b, ",\"%s\":", field);
    HBuf t = {0};
    if (key) h_msg(&t, key);
    hb_str(b, t.p ? t.p : "");
    hb_free(&t);
}
static int h_table_info(const char* which)
{
    int species = !strcmp(which, "species_info"), moves = !strcmp(which, "moves_info"), items = !strcmp(which, "items_info");
    if (!species && !moves && !items) return 0;
    HBuf b = {0};
    char name[96];
    hb_add(&b, "{\"ev\":\"table\",\"name\":", 21); hb_str(&b, which); hb_add(&b, ",\"rows\":[", 9);
    int first = 1;
    HNameOf name_of = species ? h_species_name : moves ? h_move_name : h_item_name;
    u32 rows = species ? h_species_rows() : moves ? h_move_rows() : (u32)H_ITEMS;
    for (u32 i = 1; i < rows; i++) {
        u32 key = name_of(i);
        if (!key || !h_name(name, sizeof name, key)[0]) continue;
        hb_printf(&b, "%s{\"id\":%u,\"game_name\":", first ? "" : ",", i);
        hb_str(&b, name);
        first = 0;
        if (species) {
            gptr d = pokemonDataBiosGetPtr(i);
            u32 t0 = pokemonDataBiosGetZokuseiDataId(d, 0) & 0xFF, t1 = pokemonDataBiosGetZokuseiDataId(d, 1) & 0xFF;
            hb_printf(&b, ",\"dex\":%u,\"rules_id\":%u,\"type_ids\":[%u,%u]", pokemonGetStatus(0, i, 0x65, 0) & 0xFFFF, colo_rules_species(i), t0, t1);
            h_named(&b, "type0", h_type_name(t0)); h_named(&b, "type1", h_type_name(t1));
            hb_printf(&b, ",\"stats\":{\"hp\":%u,\"atk\":%u,\"def\":%u,\"spa\":%u,\"spd\":%u,\"spe\":%u}",
                      pokemonDataBiosGetBasisMaxHp(d) & 0xFFFF, pokemonDataBiosGetBasisPhyAtk(d) & 0xFFFF, pokemonDataBiosGetBasisPhyDef(d) & 0xFFFF,
                      pokemonDataBiosGetBasisSpeAtk(d) & 0xFFFF, pokemonDataBiosGetBasisSpeDef(d) & 0xFFFF, pokemonDataBiosGetBasisNimbleness(d) & 0xFFFF);
            extern u32 colo_species_wide(u32 species, u32 slot);   /* (an ability past generation 7: host/species.c SPAW) */
            u32 a[3] = {pokemonDataBiosGetTokuseiDataId(d, 0) & 0xFF, pokemonDataBiosGetTokuseiDataId(d, 1) & 0xFF, colo_species_hidden(i) & 0xFFFF};
            for (u32 k = 0; k < 2; k++) if (colo_species_wide(i, k)) a[k] = colo_species_wide(i, k);
            hb_printf(&b, ",\"ability_ids\":[%u,%u,%u]", a[0], a[1], a[2]);
            h_named(&b, "ability0", h_ability_name(a[0])); h_named(&b, "ability1", h_ability_name(a[1])); h_named(&b, "ability2", h_ability_name(a[2]));
            hb_printf(&b, ",\"gender_ratio\":%u,\"weight\":%u}", pokemonDataBiosGetSexRatio(d) & 0xFF, pokemonDataBiosGetWeight(d) & 0xFFFF);
        } else if (moves) {
            u32 type = wazaDB_GetZokuseiDataId(i) & 0xFF, cat = colo_move_category_shown(i);
            hb_printf(&b, ",\"rules_id\":%u,\"type_id\":%u", colo_rules_move(i), type);
            h_named(&b, "type", h_type_name(type));
            hb_printf(&b, ",\"power\":%u,\"accuracy\":%u,\"pp\":%u,\"priority\":%d,\"category\":\"%s\",\"category_id\":%u,\"range\":%u,\"shadow\":%s}",
                      wazaDB_GetIryoku(i) & 0xFFFF, wazaDB_GetAvg(i) & 0xFF, wazaDB_GetPp(i) & 0xFF, (int)(s8)(wazaDB_GetPri(i) & 0xFF),
                      cat == 1 ? "physical" : cat == 2 ? "special" : cat == 3 ? "status" : "by_type", cat, wazaDB_GetRangeId(i) & 0xFF,
                      (wazaCheckDarkWaza(i) & 0xFF) == 1 ? "true" : "false");
        } else {
            gptr d = itemDataBiosGetPtr(i);
            hb_printf(&b, ",\"rules_id\":%u,\"kind\":%u,\"held_effect\":%u,\"param\":%u", colo_rules_item(i), itemDataBiosGetKind(d) & 0xFF,
                      itemDataBiosGetItemSoubiDataId(d) & 0xFFFF, itemDataBiosGetItemEffectParam(d, 0) & 0xFF);
            u32 x = 0, y = 0; const char* text = 0; gptr zname = 0;
            int role = colo_bridge_item_role(i, &x, &y, &text, &zname);
            if (role >= 1 && role <= 3) {
                hb_printf(&b, ",\"role\":\"%s\",\"species_dex\":%u,\"form\":%u,\"form_name\":", role == 1 ? "mega_stone" : role == 2 ? "orb" : "ultra_burst", x, y);
                hb_str(&b, text ? text : "");
            } else if (role == 4) {
                hb_add(&b, ",\"role\":\"z_crystal\"", 19);
                if (x == 0xFF) hb_printf(&b, ",\"z_move_national\":%u,\"z_species_dex\":%u", y & 0xFFFF, y >> 16); else { hb_printf(&b, ",\"z_type_id\":%u", x); h_named(&b, "z_type", h_type_name(x)); }
                h_named_text(&b, "z_move", zname);
            }
            hb_add(&b, "}", 1);
        }
    }
    hb_add(&b, "]}", 2);
    h_emit(&b);
    return 1;
}

extern void GXPC_CaptureNext(const char* path);

static void h_forfeit(int side)
{
    if (hs.forfeit < 0) hs.auto_before = hs.autoplay;
    hs.forfeit = side;
    colo_log("harness: forfeit asked for side %d\n", side);
    for (int i = 0; i < hs.nreq; i++) if (!hs.req[i].answered && !hs.req[i].applied) h_auto_answer(&hs.req[i]);
}

#include "orre11_show.inc"
static void h_pump(void) {}

/* ---- the game's moments ---- */

/* A Shadow Pokemon is known as one from the start on both sides: its fight Pokemon's dark out flag, which the game sets
 * for the player's own when it is sent out (and host/shadowaura.c's aura follows), is set for the other side's too,
 * where the game would only set it in a story battle's Snag Machine sighting. */
static void h_shadow_known(void)
{
    for (int side = 0; side < 2; side++) {
        gptr trainer = trainer_of(side);
        if (!trainer || (fightTrainerIsGcHero(trainer) & 0xFF)) continue;
        for (u32 i = 0; i < TEAM; i++) {
            gptr fp = h_party(trainer, i);
            gptr own = fp ? fightPokemonGetPokemonPtr(fp) : 0;
            if (!own || !(pokemonCheckValid(own) & 0xFF) || !h_shadow_of(own) || (fightPokemon_GetDarkOutFlag(fp) & 0xFF)) continue;
            fightPokemon_SetDarkOutFlag(fp, 1);
            colo_log("harness: side %d party %u: Shadow id %u known as one\n", side, (unsigned)i, (unsigned)h_shadow_of(own));
        }
    }
}

/* each retrace (online.c's colo_online_retrace): a turn's end, the battle's end */
static void h_retrace(void)
{
    h_pump();
    if (!hs.in_battle || !o.fighting || hs.ended) return;
    h_shadow_known();
    u16 result = fightGetFightResultId();
    if (result) {
        extern void xd_ash_music_reset(void);
        xd_ash_music_reset();
        hs.ended = 1;
        int left[2];
        for (int side = 0; side < 2; side++) {
            left[side] = 0;
            gptr trainer = trainer_of(side);
            for (u32 i = 0; i < TEAM; i++) { gptr fp = h_party(trainer, i); if (fp && !h_fainted(fightPokemonGetPokemonPtr(fp))) left[side]++; }
        }
        int winner = o.gave_in >= 0 ? 1 - o.gave_in : result == RESULT_WON ? 0 : result == RESULT_LOST ? 1 : result == RESULT_DRAW ? -1
                   : left[0] && !left[1] ? 0 : left[1] && !left[0] ? 1 : -1;
        int forfeit = hs.forfeit >= 0 ? hs.forfeit : o.gave_in;
        o.winner = winner;
        o.over_at = VIGetRetraceCount();
        h_state();
        HBuf b = {0};
        hb_add(&b, "{\"ev\":\"battle_end\",\"match\":", 27); hb_str(&b, hs.match);
        if (winner < 0) hb_add(&b, ",\"winner\":null", 14); else hb_printf(&b, ",\"winner\":%d", winner);
        hb_printf(&b, ",\"turns\":%d,\"result\":%u,\"left\":[%d,%d]", hs.turn_seen, result, left[0], left[1]);
        if (forfeit >= 0) hb_printf(&b, ",\"forfeit\":%d", forfeit);
        hb_add(&b, "}", 1);
        h_emit(&b);
        h_mark("battle_end");
        colo_log("harness: battle %s over: result %u, winner %d, left %d and %d, %d turns\n", hs.match, result, winner, left[0], left[1], hs.turn_seen);
        if (hs.forfeit >= 0) { hs.forfeit = -1; hs.autoplay = hs.auto_before; }
        hs.nreq = 0;
        hs.battles++;
        return;
    }
    int turn = (int)(fightFloor_GetTurnCount(0) & 0xFFFF);
    if (turn != hs.turn_seen) {
        if (hs.turn_seen > 0) {
            HBuf b = {0};
            hb_printf(&b, "{\"ev\":\"turn_end\",\"turn\":%d}", turn);
            h_emit(&b);
            h_state();
        }
        hs.turn_seen = turn;
    }
}

/* the battle begins (colo_online_build_teams, as its trainers come in) */
static void h_battle_begins(void)
{
    if (o.fighting) return;   /* (once a battle: it is asked as each trainer comes in) */
    h_mark("battle_start");
    HBuf b = {0};
    hb_add(&b, "{\"ev\":\"battle_start\",\"match\":", 29); hb_str(&b, hs.match);
    hb_add(&b, ",\"format\":", 10); hb_str(&b, hs.format);
    hb_add(&b, ",\"arena\":", 9); h_arena_json(&b, hs.arena);
    hb_printf(&b, ",\"seed\":%u,\"trainers\":[", hs.seed);
    hb_str(&b, HEROES[hs.trainers[0]]); hb_add(&b, ",", 1); hb_str(&b, HEROES[hs.trainers[1]]);
    hb_add(&b, "]}", 2);
    h_emit(&b);
    o.fighting = 1;
    for (int side = 0; side < 2; side++) {
        gptr t = trainer_of(side);
        colo_log("harness: side %d trainer %s the player's (GC hero) side\n", side, t && (fightTrainerIsGcHero(t) & 0xFF) ? "is" : "is not");
    }
    h_shadow_known();
    o.rng = o.seed ^ 0x5bd1e995u;
    o.stream = 1;
}

/* host/gen8_dynamax.inc: a Pokemon Dynamaxes (start 1) or returns to normal (reason turns, switch, faint, battle_end) */
void colo_harness_dynamax(gptr out, int start, const char* reason, u32 turns_left, int gmax)
{
    if (!hs.on || !hs.in_battle || !out || hs.ended) return;
    gptr trainer = fightFloorGetFightOutPokemonPtrToFightTrainerPtr(0, out);
    if (!trainer) return;
    gptr p = fightOutPokemonGetPokemonPtr(out);
    char name[96];
    HBuf b = {0};
    if (start) {
        hb_printf(&b, "{\"ev\":\"dynamax\",\"side\":%d,\"pos\":%d,\"species\":", side_of(trainer), h_pos_of(trainer, out));
        hb_str(&b, h_name(name, sizeof name, h_species_name(pokemon_GetPokemonDataId(p) & 0xFFFF)));
        hb_printf(&b, ",\"gigantamax\":%s,\"turn\":%u,\"turns_left\":%u,\"max_hp\":%u,\"hp\":%u}", gmax ? "true" : "false",
                  fightFloor_GetTurnCount(0) & 0xFFFF, turns_left, pokemon_GetMaxHp(p) & 0xFFFF, pokemon_GetHp(p) & 0xFFFF);
    } else {
        hb_printf(&b, "{\"ev\":\"dynamax_end\",\"side\":%d,\"pos\":%d,\"reason\":\"%s\",\"turn\":%u,\"hp\":%u,\"max_hp\":%u}", side_of(trainer),
                  h_pos_of(trainer, out), reason, fightFloor_GetTurnCount(0) & 0xFFFF, pokemon_GetHp(p) & 0xFFFF, pokemon_GetMaxHp(p) & 0xFFFF);
    }
    h_emit(&b);
}

/* host/battlespeed.c's winMsgOpenFight wraps: a battle message, as it opens */
void colo_harness_message(u32 message)
{
    extern void colo_trainer_message(u32 message);   /* (host/xd_mouth.inc: a command, a call back) */
    if (hs.on && hs.in_battle && message) colo_trainer_message(message);
    if (!hs.on || !hs.in_battle || !message || hs.ended) return;
    if (!GSmsgMakeGScharStr(hs.text, 400, message)) return;
    HBuf t = {0};
    h_text(&t, hs.text, 800);
    if (!t.p || !t.p[0]) { hb_free(&t); return; }
    HBuf b = {0};
    hb_printf(&b, "{\"ev\":\"message\",\"turn\":%u,\"id\":%u,\"text\":", fightFloor_GetTurnCount(0) & 0xFFFF, message);
    hb_str(&b, t.p);
    hb_add(&b, "}", 1);
    hb_free(&t);
    hs.turn_busy = 1;
    h_emit(&b);
}

/* menuCB_Battle: the battle's floor and music, the start's */
u32 colo_online_floor(u32 floor) { return hs.on && hs.match[0] ? hs.arena : floor; }
u32 colo_online_bgm(u32 bgm) { return hs.on && hs.match[0] && hs.bgm ? hs.bgm : bgm; }

/* wait for a start, sending hello and ready */
/* (ready is timed on the wall clock, not in retraces or frames: nothing that slows the game's clock can hold it back) */
static double h_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + t.tv_nsec / 1e9; }
static void h_wait_for_start(void)
{
    const double ready_at = h_now() + (hs.battles ? 3.0 : 0.0);
    hs.ready_at = VIGetRetraceCount() + (hs.battles ? 180 : 0);
    while (!hs.want_start) {
        h_pump();
        /* not once the start is taken: h_pump above clears ready_sent with it, and a ready sent here would
           leave ready_sent set, so the next results screen would never say ready */
        if (!hs.ready_sent && !hs.want_start && h_now() >= ready_at) {
            if ((s32)(VIGetRetraceCount() - hs.ready_at) < 0)
                colo_log("harness: ready on the wall clock, %d retraces early (the game's clock is behind)\n", (int)(hs.ready_at - VIGetRetraceCount()));
            hs.ready_sent = 1;
            if (orre11_active) { orre11_begin(); break; }
            HBuf b = {0}; hb_add(&b, "{\"ev\":\"ready\"}", 14); h_emit(&b); h_mark("ready");
        }
        GSthreadSwitch();
    }
    hs.setting_up = 1;
}

/* VS MODE's menu floor, the first time: its backdrop and music until the first start */
static void h_first_battle(void)
{
    menuTopOpenFlashBack();
    menuCB_FlashStart(1);
    soundOpenPlay(SOUND_VS_MENU, 0, 0xFF);
    colo_log("harness: waiting in VS MODE for the first start\n");
    h_wait_for_start();
    h_set_up();
}

/* menuCB_BattleResult: the result stays up until the next start, which goes round again (0xB1) */
static s32 h_results(void)
{
    h_mark("results screen");
    hs.in_battle = 0;
    hs.nreq = 0;
    colo_log("harness: on the results screen\n");
    h_wait_for_start();
    return 0xB1;
}
