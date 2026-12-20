/* Included at the native XD entry point, before the card, renderer or bridge starts.
 * Orre starts build/xd in the game checkout. The build verifies 11g and writes
 * the data directory and settings to a generated header. No external player. */
#include <errno.h>
#include <string.h>
#include <sys/stat.h>
#include "orre11_paths.h"

static int orre11_start(void)
{
    if (getenv("COLO_ONLINE") || getenv("COLO_MULTIPLAYER") || getenv("XD_HARNESS_PORT")) {
        fprintf(stderr, "Orre XD 11g is offline only. Switch Game source back to the release for network play.\n");
        return 0;
    }
    const char *home = getenv("HOME");
    char cards[380];
    if (!home || *home != '/' ||
        snprintf(cards, sizeof cards, "%s/.orre-spectacle-11g", home) >= (int)sizeof cards ||
        (mkdir(cards, 0700) && errno != EEXIST)) {
        fprintf(stderr, "Orre XD 11g could not create its private save directory.\n");
        return 0;
    }
    struct stat st;
    if (lstat(cards, &st) || !S_ISDIR(st.st_mode) || setenv("XDG_DATA_HOME", cards, 1)) return 0;
    /* The launcher's save editor, trades and party edits target the regular card.
     * Their numbered species entries are incompatible with the extended roster. */
    static const char *const blocked[] = {
        "COLO_LINK", "COLO_LINK_FILE", "COLO_STORY_EDITS", "COLO_STORY_TEAMS",
        "COLO_STORY_TEAMS_KEY", "COLO_RANDOMIZER", "COLO_RANDOMIZER_LOG", "COLO_INPUT_ONLY"
    };
    for (size_t i = 0; i < sizeof blocked / sizeof blocked[0]; i++)
        if (unsetenv(blocked[i])) return 0;
    for (size_t i = 0; i < sizeof orre11_settings / sizeof orre11_settings[0]; i++) {
        const char *key = orre11_settings[i][0], *value = orre11_settings[i][1];
        if ((*value == '/' && access(value, R_OK)) || setenv(key, value, 1)) {
            fprintf(stderr, "Orre XD 11g cannot load %s. Restore the data folder and rebuild.\n", key);
            return 0;
        }
    }
    fprintf(stderr, "Orre XD 11g initialized: offline, private card, battle packs ready.\n");
    return 1;
}
