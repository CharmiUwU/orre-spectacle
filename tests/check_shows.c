/* Unit driver for offline selection. Compiled with the checked-out parser and tables.
 * No game entry point, assets, launcher, network or save code is linked. */
#include <assert.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "reader.inc"

typedef struct { int id, side, slot, kind, answered, applied; } HReq;
enum { H_KIND_MOVE, H_KIND_SWITCH };
static struct { int battles, forfeit, want_start; unsigned arena, last_arena; } hs;
static int orre11_active, reject, accepted;
static HReq *request;
#define colo_log(...) ((void)0)

static void h_start(const J *j)
{
    const J *teams = j_get(j, "teams");
    assert(j_len(teams) == 2 && j_get(j, "seed"));
    for (int side = 0; side <= 1; side++) {
        const J *team = j_at(teams, side);
        assert(j_len(team) >= 1 && j_len(team) <= 6);
        for (int i = 0; i < j_len(team); i++) {
            const J *mon = j_at(team, i);
            assert(j_str(mon, "species") && j_len(j_get(mon, "moves")) >= 1);
        }
    }
    hs.want_start = 1;
}

static void h_choose(const J *j)
{
    assert(j_num(j, "id", -1) == request->id);
    const J *a = j_get(j, "action");
    const char *kind = j_str(a, "type");
    assert(kind);
    if (!strcmp(kind, "move")) {
        assert(request->kind == H_KIND_MOVE && j_get(a, "slot"));
        assert(j_num(a, "slot", 4) < 4);
    } else {
        assert(!strcmp(kind, "switch") && j_get(a, "pos"));
    }
    if (!reject) { accepted++; request->answered = 1; }
}
static void h_forfeit(int side) { hs.forfeit = side; }
static void h_auto_answer(HReq *r) { r->answered = 1; }
#include "orre11_show.inc"

#ifdef ORRE_MENU_TEST
int main(int argc, char **argv)
{
    extern int orre11_menu(void);
    assert(argc == 2);
    setenv("ORRE11_PREVIEWS", argv[1], 1);
    unsetenv("SMS_HEADLESS");
    unsetenv("COLO_HEADLESS");
    unsetenv("COLO_NOCARD");
    answer = NSAlertThirdButtonReturn;
    assert(!orre11_menu() && !orre11_active && !getenv("COLO_NOCARD"));
    answer = NSAlertSecondButtonReturn;
    assert(orre11_menu() && !orre11_active && !getenv("COLO_NOCARD"));
    answer = NSAlertFirstButtonReturn;
    assert(orre11_menu() && orre11_active && orre11_first == EXPECTED_BATTLES - 1 && orre11_stage == EXPECTED_STAGES);
    assert(getenv("COLO_NOCARD"));
    printf("Offscreen AppKit picker passed %d battles, %d previews, rotation and all three buttons\n", EXPECTED_BATTLES, EXPECTED_STAGES);
    return 0;
}
#else
int main(void)
{
    unsigned count = orre11_count(), venues = orre11_stage_count();
    assert(count && venues);
    assert(!orre11_select(count, 0) && !orre11_select(0, venues + 1));
    assert(!orre11_active && !orre11_stage_id(venues) && !orre11_title(count));
    for (unsigned i = 0; i < count; i++) {
        assert(orre11_title(i) && orre11_title(i)[0]);
        for (unsigned v = 1; v <= venues; v++) {
            assert(orre11_select(i, v));
            assert(!strcmp(getenv("COLO_NOCARD"), "1"));
            hs.battles = 0;
            hs.want_start = 0;
            orre11_begin();
            assert(hs.want_start && hs.arena == orre11_stage_id(v - 1));
            assert(orre11_current == &orre11_battles[i] && orre11_next == 0);
        }
        hs.forfeit = -1;
        for (unsigned k = 0; k < orre11_current->count; k++) {
            const OrreAction *a = &orre11_current->choices[k];
            HReq r = {10001 + accepted, a->side, a->slot,
                      a->slot < 0 ? H_KIND_SWITCH : H_KIND_MOVE, 0, 0};
            request = &r;
            orre11_respond(&r);
            orre11_respond(&r);
            assert(r.answered && hs.forfeit == -1 && orre11_next == k + 1);
        }
        HReq end = {0};
        orre11_respond(&end);
        assert(end.answered && hs.forfeit == 1);
    }
    assert(orre11_select(count - 1, 0));
    for (unsigned i = 0; i <= venues * 2; i++) {
        hs.battles = i;
        orre11_begin();
        assert(hs.arena == orre11_stage_id(i % venues));
        assert(orre11_current == &orre11_battles[(i + count - 1) % count]);
    }
    for (reject = 0; reject <= 1; reject++) {
        hs.forfeit = -1;
        const OrreAction *a = orre11_current->choices;
        HReq r = {11, reject ? a->side : 1 - a->side, a->slot, H_KIND_MOVE, 0, 0};
        request = &r;
        orre11_respond(&r);
        assert(r.answered && hs.forfeit == 1 && orre11_next == 0);
    }
    printf("%u exhibitions x %u arenas = %u selections, %d choices, wrap and fallback OK\n",
           count, venues, count * venues, accepted);
    return 0;
}
#endif
