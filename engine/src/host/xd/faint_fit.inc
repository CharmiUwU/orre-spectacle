/* A pack model's faint: the scene's marks by its own motion (included by host/xd/packs.c).
 *
 * XD's faint scene, the ball's *_downin sequence (a wild Pokemon's: "down"), goes by the marks of the model's slot 10:
 * at the second (+0x10, seconds) the Pokemon is gone, into its ball (its darkening and the ball's light start 1.27 s
 * before; a wild one's picture fades out from it), and the scene lasts until the third (+0x14) at the least. XD's
 * artists set both by each motion: of its 460 Pokemon the second is 1.6 to 4.4 s in (2.9 in the middle), as the body
 * comes to rest, the third 0.7 s later (in the middle). The converters write the same second mark for every model, 2.13
 * s, and the motion's end as the third: a body that is long in falling was dark, then gone, while it still stood or
 * hung in the air.
 *
 * So the motion itself is asked when its fall is over: its joints are placed on every frame (the joint tree and the
 * motion's tracks, by HSD's rules), and it is over once half of them stay within 0.08 of the body's size of where they
 * end, and nine in ten within 0.15 (what breathes or settles after that isn't waited for). The ball's light starts
 * when it has come to rest: the second mark FF_REST after it, never before the one the file has; a file that already waits longer
 * (made with its own marks) stays as it is. A fall longer than FF_FALL plays faster, up to FF_PACE_MOST times, which
 * slot 10's last unused word (+0x48, 0 in every model of XD's own) tells ModelSequence::DoAnimation
 * (patches/series-xd/921-xd-form-and-faint-scenes.patch). Marks are times, bounded by FF_LATEST: no scene waits for a
 * motion to end, so none can wait for ever.
 * COLO_FAINT_FIT=0: the file's marks. COLO_FAINT_FIT_LOG=1: each model's. */
enum { FF_JOINTS = 640, FF_FRAMES = 420, FF_SLOT = 10 };
#define FF_FALL 2.3f          /* s: XD's own bodies come to rest 1.4 to 4.3 s in, half of them by 3.3 */
#define FF_PACE_MOST 1.6f
#define FF_REST 1.5f          /* s from the fall's end to the second mark: the light starts 0.23 s after it, as nine in ten of the packs' own marks have it
                               * (it was 0.9: Krabby, Rattata, Trapinch and some ninety more were lit while they still stood, then fell in it) */
#define FF_AFTER 0.7f         /* s from the second mark to the third (XD's own: 0.7 in the middle) */
#define FF_LATEST 4.4f        /* s: the latest second mark (XD's own: 4.4 but for its last twentieth) */
typedef struct { const u8* d; u32 n; } FfDat;
typedef struct { f32 rest[9]; u32 aobj; s16 parent; } FfJoint;   /* rest: turn, size, place (3 each) */
static f32 ff_f32(const u8* p) { u32 u = be32(p); f32 v; memcpy(&v, &u, 4); return v; }
static int ff_ok(const FfDat* a, u32 at, u32 n) { return at && at <= a->n && n <= a->n - at; }

/* the joints, a parent before its children, and each one's animation: the motion's tree has the joints' shape */
static int ff_tree(const FfDat* a, u32 j, u32 anim, int up, FfJoint* out, int n, int depth)
{
    while (j) {
        if (n < 0 || n >= FF_JOINTS || depth > 80 || !ff_ok(a, j, 0x38)) return -1;
        const int at = n++;
        out[at].parent = (s16)up;
        out[at].aobj = ff_ok(a, anim, 0x14) ? be32(a->d + anim + 8) : 0;
        for (int k = 0; k < 9; k++) out[at].rest[k] = ff_f32(a->d + j + 0x14 + 4 * k);
        const u32 child = be32(a->d + j + 8), below = ff_ok(a, anim, 0x14) ? be32(a->d + anim) : 0;
        if (child) n = ff_tree(a, child, below, at, out, n, depth + 1);
        j = be32(a->d + j + 0xC);
        anim = ff_ok(a, anim, 0x14) ? be32(a->d + anim + 4) : 0;
    }
    return n;
}

/* one track on every frame (HSD's fobj.c: key codes, packed values, the slopes between two keys) */
enum { FF_CON = 1, FF_LIN, FF_SPL0, FF_SPL, FF_SLP, FF_KEY };
static f32 ff_num(const u8* p, u32 n, u32* at, u8 form)
{
    static const u8 size[8] = { 4, 2, 2, 1, 1, 0, 0, 0 };
    const u32 k = form >> 5, len = size[k];
    if (!len || *at + len > n) { *at = n + 1; return 0; }
    const u8* q = p + *at;
    const f32 den = (f32)(1u << (form & 0x1F));
    *at += len;
    switch (k) {
    case 0: { const u32 u = (u32)q[3] << 24 | (u32)q[2] << 16 | (u32)q[1] << 8 | q[0]; f32 v; memcpy(&v, &u, 4); return v; }
    case 1: return (f32)(s16)(q[1] << 8 | q[0]) / den;
    case 2: return (f32)(u16)(q[1] << 8 | q[0]) / den;
    case 3: return (f32)(s8)q[0] / den;
    default: return (f32)q[0] / den;
    }
}
static int ff_track(const FfDat* a, u32 f, f32* v, int frames)
{
    const u32 len = be32(a->d + f + 4), ad = be32(a->d + f + 0x10);
    const f32 start = ff_f32(a->d + f + 8);
    const u8 fv = a->d[f + 0xD], fs = a->d[f + 0xE];
    if (!ff_ok(a, ad, len)) return 0;
    const u8* p = a->d + ad;
    u32 at = 0;
    f32 p1 = 0, d0 = 0, d1 = 0, pos = 0, wait = 0;
    int last = 0, first = 1, next = 0;
    while (at < len) {
        u8 b = p[at++];
        const int op = b & 0xF;
        u32 count = ((b >> 4) & 7) + 1u;
        for (u32 shift = 3; (b & 0x80) && at < len && shift < 24; shift += 7) { b = p[at++]; count += (u32)(b & 0x7F) << shift; }
        if (!op || op > FF_KEY) break;
        for (; count && at <= len; count--) {
            f32 val = 0, slope = 0;
            u32 w = 0;
            if (op != FF_SLP) val = ff_num(p, len, &at, fv);
            if (op == FF_SPL || op == FF_SLP) slope = ff_num(p, len, &at, fs);
            if (at > len) return 0;
            if (op == FF_SLP) { d0 = d1; d1 = slope; last = FF_SLP; continue; }
            for (u32 shift = 0; at < len && shift < 28; shift += 7) { const u8 c = p[at++]; w |= (u32)(c & 0x7F) << shift; if (!(c & 0x80)) break; }
            const int way = last;
            const f32 p0 = p1;
            p1 = val;
            if (op == FF_SPL) { d0 = d1; d1 = slope; }
            else if (op == FF_SPL0 || way != FF_SLP) { d0 = d1; d1 = 0; }
            if (!first) {
                for (; next < frames && (f32)next - start < pos + wait; next++) {
                    const f32 t = (f32)next - start - pos;
                    if (t <= 0 || way == FF_CON || way == FF_KEY || wait <= 0) { v[next] = p0; continue; }
                    const f32 s = t / wait;
                    if (way == FF_LIN) { v[next] = p0 + (p1 - p0) * s; continue; }
                    const f32 s2 = s * s, s3 = s2 * s;
                    v[next] = (2 * s3 - 3 * s2 + 1) * p0 + (3 * s2 - 2 * s3) * p1 + (s3 - 2 * s2 + s) * wait * d0 + (s3 - s2) * wait * d1;
                }
                pos += wait;
            }
            first = 0; wait = (f32)w; last = op;
        }
    }
    if (first) return 0;
    for (; next < frames; next++) v[next] = p1;
    return 1;
}
static int ff_less(const void* a, const void* b) { const f32 x = *(const f32*)a, y = *(const f32*)b; return (x > y) - (x < y); }

/* the frame the fall of motion `motion` of an archive is over by, -1 when it can't be told; its length in *length */
static int ff_fall(const u8* dat, u32 dat_n, u32 motion, f32* length)
{
    if (dat_n < 0x20) return -1;
    const u32 data = be32(dat + 4), relocs = be32(dat + 8), publics = be32(dat + 0xC), externs = be32(dat + 0x10);
    if (data > dat_n - 0x20 || relocs > dat_n / 4 || publics > 64 || externs > 64) return -1;
    FfDat a = { dat + 0x20, data };
    const u64 table = 0x20ull + data + 4ull * relocs, names = table + 8ull * (publics + externs);
    u32 scene = 0;
    for (u32 i = 0; i < publics; i++) {
        if (table + 8 * i + 8 > dat_n) return -1;
        const u64 name = names + be32(dat + table + 8 * i + 4);
        if (name + 11 <= dat_n && !memcmp(dat + name, "scene_data", 11)) scene = be32(dat + table + 8 * i) + 1;
    }
    if (!scene || !ff_ok(&a, scene, 4)) return -1;
    u32 at = be32(a.d + scene - 1);                      /* (the scene can be the block's first word: ff_ok's 0 is no link) */
    if (at + 4 > data) return -1;
    at = be32(a.d + at);
    if (at + 8 > data) return -1;
    const u32 root = be32(a.d + at), list = be32(a.d + at + 4);
    if (!ff_ok(&a, list, 4 * motion + 4)) return -1;
    for (u32 i = 0; i <= motion; i++) if (!be32(a.d + list + 4 * i)) return -1;
    FfJoint* joint = calloc(FF_JOINTS, sizeof *joint);
    if (!joint) return -1;
    const int n = ff_tree(&a, root, be32(a.d + list + 4 * motion), -1, joint, 0, 0);
    f32 end = 0;
    for (int i = 0; i < n; i++) if (ff_ok(&a, joint[i].aobj, 0x10) && ff_f32(a.d + joint[i].aobj + 4) > end) end = ff_f32(a.d + joint[i].aobj + 4);
    *length = end;
    const int frames = end >= 2.0f && end < FF_FRAMES - 1 ? (int)end + 1 : 0;
    f32 (*world)[12] = n > 2 && frames ? malloc(sizeof *world * (size_t)n * (size_t)frames) : NULL;
    f32* val = world ? malloc(sizeof(f32) * 9u * (size_t)frames) : NULL;
    f32* away = world ? malloc(sizeof(f32) * (size_t)n) : NULL;
    int over = -1;
    if (val && away) {
        for (int i = 0; i < n; i++) {
            for (int k = 0; k < 9; k++) for (int f = 0; f < frames; f++) val[k * frames + f] = joint[i].rest[k];
            u32 f = ff_ok(&a, joint[i].aobj, 0x10) ? be32(a.d + joint[i].aobj + 8) : 0;
            for (int guard = 0; f && guard < 32 && ff_ok(&a, f, 0x14); guard++, f = be32(a.d + f)) {
                const u8 kind = a.d[f + 0xC];            /* turn 1-3, place 5-7, size 8-10 */
                const int k = kind >= 1 && kind <= 3 ? kind - 1 : kind >= 5 && kind <= 7 ? kind + 1 : kind >= 8 && kind <= 10 ? kind - 5 : -1;
                if (k >= 0) ff_track(&a, f, val + k * frames, frames);
            }
            for (int t = 0; t < frames; t++) {
                f32 r[9], m[12];
                for (int k = 0; k < 9; k++) r[k] = val[k * frames + t];
                const f32 sx = sinf(r[0]), cx = cosf(r[0]), sy = sinf(r[1]), cy = cosf(r[1]), sz = sinf(r[2]), cz = cosf(r[2]);
                m[0] = cy * cz * r[3]; m[1] = (sx * sy * cz - cx * sz) * r[4]; m[2] = (cx * sy * cz + sx * sz) * r[5]; m[3] = r[6];
                m[4] = cy * sz * r[3]; m[5] = (sx * sy * sz + cx * cz) * r[4]; m[6] = (cx * sy * sz - sx * cz) * r[5]; m[7] = r[7];
                m[8] = -sy * r[3]; m[9] = sx * cy * r[4]; m[10] = cx * cy * r[5]; m[11] = r[8];
                f32* w = world[(size_t)i * frames + t];
                if (joint[i].parent < 0) { memcpy(w, m, sizeof m); continue; }
                const f32* p = world[(size_t)joint[i].parent * frames + t];
                for (int y = 0; y < 3; y++) {
                    for (int x = 0; x < 4; x++) w[4 * y + x] = p[4 * y] * m[x] + p[4 * y + 1] * m[4 + x] + p[4 * y + 2] * m[8 + x];
                    w[4 * y + 3] += p[4 * y + 3];
                }
            }
        }
        f32 size = 0;   /* the body's: a stray joint (a lid, an effect's place) far from it left out */
        for (int k = 0; k < 3; k++) {
            for (int i = 0; i < n; i++) away[i] = world[(size_t)i * frames][4 * k + 3];
            qsort(away, (size_t)n, sizeof *away, ff_less);
            const f32 wide = away[n - 1 - n / 25] - away[n / 25];
            size = fmaxf(size, k == 1 ? wide : 0.6f * wide);
        }
        if (size > 1e-4f && size < 1e6f) {
            over = 0;
            for (int t = frames - 2; t >= 0 && !over; t--) {
                for (int i = 0; i < n; i++) {
                    const f32 *u = world[(size_t)i * frames + t], *e = world[(size_t)i * frames + frames - 1];
                    const f32 x = u[3] - e[3], y = fmaxf(u[7], 0) - fmaxf(e[7], 0), z = u[11] - e[11], d = sqrtf(x * x + y * y + z * z);
                    away[i] = isfinite(d) && (u[7] > 0 || e[7] > 0) ? d : 0;   /* (what sinks into the floor isn't seen to move) */
                }
                qsort(away, (size_t)n, sizeof *away, ff_less);
                if (away[n / 2] > 0.08f * size || away[n * 9 / 10] > 0.15f * size) over = t + 1;
            }
        }
    }
    free(away); free(val); free(world); free(joint);
    return over;
}

/* slot 10 of a model as XD has it (`x`, its archive at `dat`) */
static void faint_fit(u8* x, const u8* dat, u32 dat_n)
{
    static int on = -1, say;
    if (on < 0) {
        const char* e = getenv("COLO_FAINT_FIT"); on = !e || !*e || atoi(e) != 0;
        e = getenv("COLO_FAINT_FIT_LOG"); say = e && *e && atoi(e) != 0;
    }
    u8* e = x + X_HEAD + FF_SLOT * ENTRY;
    if (!on || be32(e + 4) < 1 || be32(e + 0x8C) != 1) return;
    const f32 mark = ff_f32(e + 0x10), last = ff_f32(e + 0x14);
    f32 end = 0;
    const int fall = ff_fall(dat, dat_n, be32(e + 0x90), &end);
    if (fall < 0) { if (say) colo_log("faint: species %u: motion %u can't be read, its marks stay %.2f %.2f\n", x[0x18] << 8 | x[0x19], be32(e + 0x90), (double)mark, (double)last); return; }
    const f32 s = (f32)fall / 30.0f;
    f32 pace = s / FF_FALL;
    pace = pace < 1.0f ? 1.0f : pace > FF_PACE_MOST ? FF_PACE_MOST : pace;
    f32 at = s / pace + FF_REST;
    if (at > FF_LATEST) at = FF_LATEST;
    if (at < mark) at = mark;
    f32 over = last < at + FF_AFTER && last > at + 0.3f ? last : at + FF_AFTER;
    putf(e + 0x10, at); putf(e + 0x14, over);
    if (pace > 1.0f) putf(e + 0x48, pace);
    if (say) colo_log("faint: species %u: motion %u of %.0f frames is down by frame %d: marks %.2f %.2f -> %.2f %.2f, pace %.2f\n",
                      x[0x18] << 8 | x[0x19], be32(e + 0x90), (double)end, fall, (double)mark, (double)last, (double)at, (double)over, (double)pace);
}
