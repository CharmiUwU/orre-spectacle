/* After gen8_dynamax.inc, via xd_zfx.inc. Reuse the game's 32 kHz SFX
 * bus. The selector is negative for a dance and positive for the attack.
 * No volume setting, music stream, or cry voice is replaced here. */
static int z_audio_owns_bus;
static void zaudio_stop(void)
{
    if (!z_audio_owns_bus) return;
    z_audio_owns_bus = 0;
    g8s_stop();
}
static void zaudio_start(int id)
{
    char key[24];
    const char *enabled = getenv("COLO_Z_AUDIO");
    zaudio_stop();
    if (enabled && !strcmp(enabled, "0")) return;
    if (!id) id = -1;
    snprintf(key, sizeof key, "z-%d", id);
    const u8* row = g8s_entry(key, 0);
    if (!row) {
        colo_log("Z audio: no track %s\n", key);
        return;
    }
    u32 frames = g8s_be16(row + 26);
    if (row[25] != 2 || g8s_be32(row + 28) != 32000 || !frames || frames > 7200) return;
    g8s_play(key, 0, 0, frames, 2);
    z_audio_owns_bus = 1;
    if (getenv("COLO_Z_AUDIO_LOG")) {
        extern u32 colo_retrace_count(void);
        colo_log("Z audio: %s frames %u at retrace %u\n", key, frames, colo_retrace_count());
    }
}
