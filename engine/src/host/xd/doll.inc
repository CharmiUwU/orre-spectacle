/* Substitute's doll with a model of its own (host/xd/packs.c): COLO_SUBSTITUTE_MODEL=path of a .pkx as the packs hold them
 * (Colosseum's layout); unset, or a file that is no such model, the disc's doll of 2005
 * (pkx_migawari) as before.
 *
 * The packs can't bring it: their rows are Pokemon, and the doll is row DOLL_MODEL of the game's model table, which only
 * fightOutPokemonCreateSequence asks for (a Pokemon behind its substitute). So it is made as a pack Pokemon's model is: an
 * archive with a handle after the looks' (host/packlooks.c), a file that is empty until the game opens it, a row in
 * GSfsys.toc, and colo_pack_model's answer for that row. Its size class is the disc doll's own, 0, by the rule the game's own
 * Pokemon's new models follow (host/packlooks.c own_fit). It is drawn in its own colours whoever is behind it: the newest
 * games have no shiny doll, and the disc's is no other one either (its swap is the identity). */
static u8* doll_file;
static u32 doll_n;
static u16 doll_handle;   /* its archive's, or 0: the disc's doll */
static int doll_entry, doll_made;

/* its file, read at the start; `models` handles from FIRST_HANDLE are the packs', the looks' come after them */
static void doll_add(u32 models)
{
    static const u8 none[0x20];
    const char* path = getenv("COLO_SUBSTITUTE_MODEL");
    if (!path || !*path) return;
    FILE* f = fopen(path, "rb");
    long n = 0;
    if (f) { fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); }
    if (n > 0 && n <= 0x800000) doll_file = malloc((size_t)n);
    if (doll_file && fread(doll_file, 1, (size_t)n, f) == (size_t)n) doll_n = (u32)n;
    if (f) fclose(f);
    if (!doll_n || !colo_pack_pkx_ok(doll_file, doll_n)) {
        colo_log("substitute doll: %s can't be used: the disc's\n", path);
        free(doll_file); doll_file = NULL; doll_n = 0;
        return;
    }
    u32 k = models;   /* (the first number no archive has) */
    for (u32 i = 0, h; (h = colo_pack_looks_handle(i)) != 0; i++) if (h - FIRST_HANDLE >= k) k = h - FIRST_HANDLE + 1;
    char name[32];
    snprintf(name, sizeof name, "pkx_pack_%u.fsys", k);
    const int e = k < 0x2000 ? colo_disc_add_apart(name, none, sizeof none) : -1;   /* (MODEL_ID's room under FACE_ID) */
    if (e <= 0) { colo_log("substitute doll: no room for its archive: the disc's\n"); return; }
    doll_entry = e; doll_handle = (u16)(FIRST_HANDLE + k);
    put32(doll_file + 0xC, 0);
    colo_log("substitute doll: %s (%u bytes, archive %u)\n", path, doll_n, k);
}

/* The game is opening a file: the doll's archive is made now, once. 1: it was this one. */
static int doll_open(int entry)
{
    if (!doll_entry || entry != doll_entry) return 0;
    if (doll_made) return 1;
    doll_made = 1;
    u32 k = doll_handle - FIRST_HANDLE, xn = 0, n = 0, held_n = 0;
    u8* held = colo_pack_model_hold_tracks(doll_file, doll_n, &held_n);   /* (host/packanims.c) */
    u8* pkx = held ? xd_pkx(held, held_n, 0, &xn) : xd_pkx(doll_file, doll_n, 0, &xn);
    free(held);
    u8* archive = pkx ? model_archive(doll_handle, MODEL_ID(k), pkx, xn, k, &n) : NULL;
    free(pkx);
    if (!archive || !colo_disc_apart_bytes(entry, archive, n)) {
        free(archive);
        colo_log("substitute doll: its model can't be used: the disc's\n");
        doll_handle = 0;
    }
    return 1;
}
