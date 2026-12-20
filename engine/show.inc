/* The native versus engine owns the battle and validates every move. No helper,
 * network listener, saved team, or external command file is involved at play time. */
typedef struct { int side, slot; const char *action; } OrreAction;
typedef struct {
    const char *title, *start;
    const OrreAction *choices;
    unsigned count;
} OrreBattle;
typedef struct { unsigned id; const char *name; } OrreArena;

#include "orre11_data.inc"

static unsigned orre11_first, orre11_stage, orre11_next;
static const OrreBattle *orre11_current;

unsigned orre11_count(void) { return sizeof orre11_battles / sizeof *orre11_battles; }
unsigned orre11_stage_count(void) { return sizeof orre11_arenas / sizeof *orre11_arenas; }
const char *orre11_title(unsigned i) { return i < orre11_count() ? orre11_battles[i].title : NULL; }
const char *orre11_stage_name(unsigned i) { return i < orre11_stage_count() ? orre11_arenas[i].name : NULL; }
unsigned orre11_stage_id(unsigned i) { return i < orre11_stage_count() ? orre11_arenas[i].id : 0; }

int orre11_select(unsigned first, unsigned stage)
{
    /* Stage 0 rotates, 1..N lock the stadium across battles. */
    if (first >= orre11_count() || stage > orre11_stage_count() || setenv("COLO_NOCARD", "1", 1))
        return 0;
    orre11_first = first;
    orre11_stage = stage;
    orre11_active = 1;
    return 1;
}

static void orre11_begin(void)
{
    unsigned n = (unsigned)hs.battles;
    unsigned i = (orre11_first + n) % orre11_count();
    unsigned arena = orre11_stage ? orre11_stage - 1 : n % orre11_stage_count();
    orre11_current = &orre11_battles[i];
    orre11_next = 0;
    const J *start = j_parse(orre11_current->start);
    if (start) h_start(start);
    if (!hs.want_start) {
        fprintf(stderr, "Cannot start exhibition %u. Check installed 11g packs and rebuild.\n", i + 1);
        exit(1);
    }
    hs.last_arena = hs.arena = orre11_stage_id(arena);
    colo_log("Spectacle: %s in %s\n", orre11_current->title, orre11_stage_name(arena));
}

static void orre11_respond(HReq *r)
{
    if (r->answered || r->applied) return;
    if (hs.forfeit < 0 && orre11_current && orre11_next < orre11_current->count) {
        const OrreAction *a = &orre11_current->choices[orre11_next];
        int slot = r->kind == H_KIND_SWITCH ? -1 : r->slot;
        if (a->side == r->side && a->slot == slot) {
            char buf[768];
            int n = snprintf(buf, sizeof buf, "{\"id\":%d,\"action\":%s}", r->id, a->action);
            const J *c = n > 0 && n < (int)sizeof buf ? j_parse(buf) : NULL;
            if (c) h_choose(c);
            if (r->answered) { orre11_next++; return; }
        }
        colo_log("Spectacle: exhibition diverged at choice %u, ending this demo\n", orre11_next + 1);
    }
    /* The recorded sequence is complete or cannot be played in the current
     * battle state. End through normal game logic, including forced switches. */
    if (hs.forfeit < 0) h_forfeit(1);
    if (!r->answered) h_auto_answer(r);
}
