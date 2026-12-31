
/* Colosseum keeps its heap and REL modules in the first 32 MiB. Use only
 * successfully mapped extra pages, within GX's 64 MiB addressing range.
 * An ordinary resource or an unregistered archive cannot borrow a slot. */
u32 colo_story_model_slot(u32 group, u32 size, u32 slot)
{
    const u32 bytes = 16u << 20;
    if (!group || slot >= 2 || !size || size > bytes ||
        colo_mem_window < COLO_MEM_WINDOW_MIN + (slot + 1) * bytes) return 0;
    for (int i = 0; i < nlooks; ++i) {
        for (int colour = 0; colour < 2; ++colour) {
            if (looks[i].handle[colour] != group) continue;
            return MEM1_BASE + COLO_MEM_WINDOW_MIN + slot * bytes;
        }
    }
    return 0;
}
