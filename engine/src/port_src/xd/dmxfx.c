/* Dynamax's particle effects, Sword's own (MPTC version 2 records), played in XD:
 * births, shapes and steps, the look of a particle, its
 * picture, its geometry and shade, and the sets' places,
 * drawn with GX in the particle pass of the battle's camera, as port_src/xd/megafx.c draws the Mega Evolution.
 *
 * The host (host/gen8_dynamax.inc, host/gen8_dmxfx.inc) loads a key's file (its pictures borrowed from the game's heap,
 * at full size or half), writes each run's stage (host/gen8_dmxfx_share.h: where the trainer, the giant and its target
 * are, the units, the camera) and calls colo_dmxfx_step with the steps the game's particles take (1/60 s, Sword's
 * frame). The particles and emitters live in the port's own memory (colo_dmxfx_work), not the game's heap.
 *
 * Colours: Sword's colour scale goes up to 60 (6.4 in display space) and its frame is HDR. GX stops at 1, so a colour
 * over 1 is divided by its largest channel (its hue kept) and the rest is added on in extra additive passes, up to
 * DX_W_HDR (default 2.5 times): bright hues stay their hue instead of clipping to white.
 *
 * Compiled like game code (befix): the files and this file's own state are read and written as the console would. */
#include "dolphin/types.h"
#include "dolphin/gx/GXVert.h"
#include "../../host/gen8_dmxfx_share.h"

static inline void GXEnd(void) {}

extern double sqrt(double x);
extern double sin(double x);
extern double cos(double x);
extern double fmod(double x, double y);
static f32 dx_sqrt(f32 x) { return x > 0.0f ? (f32)sqrt((double)x) : 0.0f; }
static f32 dx_sin(f32 x) { return (f32)sin((double)x); }
static f32 dx_cos(f32 x) { return (f32)cos((double)x); }
static f32 dx_floor(f32 x) { s32 i = (s32)x; return (f32)(x < (f32)i ? i - 1 : i); }
static f32 dx_fmod1(f32 x) { return x - dx_floor(x); }
static f32 dx_abs(f32 x) { return x < 0.0f ? -x : x; }
static f32 dx_clamp01(f32 x) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }
#define DX_TAU 6.2831853f

typedef struct { u32 w[8]; } DxTexObj;   /* GXTexObj */
typedef struct { u8 r, g, b, a; } DxColor;
extern void HSD_CObjGetViewingMtx(void* cobj, f32 mtx[3][4]);
extern void HSD_StateInvalidate(u32 state);
extern void HSD_FogSet(void* fog);
extern void GXLoadPosMtxImm(f32 mtx[3][4], u32 id);
extern void GXSetCurrentMtx(u32 id);
extern void GXClearVtxDesc(void);
extern void GXSetVtxDesc(s32 attr, s32 type);
extern void GXSetVtxAttrFmt(s32 fmt, s32 attr, s32 cnt, s32 type, u8 frac);
extern void GXBegin(s32 type, s32 vtxfmt, u16 nverts);
extern void GXSetNumChans(u8 num);
extern void GXSetChanCtrl(s32 chan, u8 enable, s32 amb_src, s32 mat_src, u32 light_mask, s32 diff_fn, s32 attn_fn);
extern void GXSetNumTexGens(u8 num);
extern void GXSetTexCoordGen2(u32 dst_coord, u32 func, u32 src_param, u32 mtx, u8 normalize, u32 pt_texmtx);
extern void GXSetNumTevStages(u8 num);
extern void GXSetNumIndStages(u32 num);
extern void GXSetTevDirect(u32 stage);
extern void GXSetTevOrder(u32 stage, u32 coord, u32 map, u32 color);
extern void GXSetTevColorIn(u32 stage, u32 a, u32 b, u32 c, u32 d);
extern void GXSetTevAlphaIn(u32 stage, u32 a, u32 b, u32 c, u32 d);
extern void GXSetTevColorOp(u32 stage, u32 op, u32 bias, u32 scale, u8 clamp, u32 out);
extern void GXSetTevAlphaOp(u32 stage, u32 op, u32 bias, u32 scale, u8 clamp, u32 out);
extern void GXSetTevSwapMode(u32 stage, u32 ras_sel, u32 tex_sel);
extern void GXSetTevSwapModeTable(u32 table, u32 red, u32 green, u32 blue, u32 alpha);
extern void GXSetTevKAlphaSel(u32 stage, u32 sel);
extern void GXSetBlendMode(s32 type, s32 src, s32 dst, s32 op);
extern void GXSetZMode(u32 enable, u32 func, u32 update);
extern void GXSetZCompLoc(u8 before_tex);
extern void GXSetAlphaCompare(s32 comp0, u8 ref0, s32 op, s32 comp1, u8 ref1);
extern void GXSetAlphaUpdate(u8 update);
extern void GXSetCullMode(s32 mode);
extern void GXInitTexObj(DxTexObj* obj, void* image, u16 width, u16 height, u32 format, u32 wrap_s, u32 wrap_t, u8 mipmap);
extern void GXInitTexObjLOD(DxTexObj* obj, u32 min_filt, u32 mag_filt, f32 min_lod, f32 max_lod, f32 lod_bias,
                            u8 bias_clamp, u8 do_edge_lod, u32 max_aniso);
extern void GXLoadTexObj(DxTexObj* obj, u32 id);
extern void GXInvalidateTexAll(void);

/* the host's (host/gen8_dmxfx.inc) */
extern u8* colo_dmxfx_stage(void);              /* DX_RUNS stages of DX_STAGE_WORDS words */
extern u8* colo_dmxfx_work(u32 size);           /* zeroed memory of the port's own, kept */
extern void colo_dmxfx_note(u32 what, u32 a, u32 b, u32 c);

#define U8(p, o) (*(u8*)((u8*)(p) + (o)))
#define S16(p, o) (*(s16*)((u8*)(p) + (o)))
#define U16(p, o) (*(u16*)((u8*)(p) + (o)))
#define S32(p, o) (*(s32*)((u8*)(p) + (o)))
#define U32(p, o) (*(u32*)((u8*)(p) + (o)))
#define F32(p, o) (*(f32*)((u8*)(p) + (o)))
#define SW(r, w) (((u32*)(r))[(w)])
#define SF(r, w) (((f32*)(r))[(w)])

/* ---- the record ---- */
enum {
    R_PARENT = 0x020, R_FIRST_CHILD = 0x022, R_CHILD_COUNT = 0x024, R_MESH = 0x026, R_TEX = 0x028, R_BILLBOARD = 0x030,
    R_FOLLOW = 0x031, R_VOLUME = 0x032, R_BLEND = 0x033, R_OUT_MODE = 0x034, R_DEPTH_TEST = 0x035, R_DEPTH_WRITE = 0x036,
    R_COLOR_PROC = 0x038, R_ALPHA_PROC = 0x039, R_TEX_CBLEND = 0x03A, R_TEX_ABLEND = 0x03C, R_TEX_CIN = 0x03E,
    R_TEX_AIN = 0x041, R_PRIM_CIN = 0x046, R_PRIM_AIN = 0x047, R_SHADER_TYPE = 0x048, R_COLOR_TYPE = 0x049,
    R_ALPHA_TYPE = 0x04B, R_N_COLOR_KEYS = 0x04D, R_N_ALPHA_KEYS = 0x04F, R_N_SCALE_KEYS = 0x051, R_CURVE_LOOP = 0x053,
    R_CURVE_LOOP_RAND = 0x058, R_ONE_TIME = 0x05D, R_INFINITE = 0x05E, R_ROT_AXES = 0x05F, R_ROT_REV_RAND = 0x062,
    R_ARC_TYPE = 0x066, R_SWEEP_START_RANDOM = 0x067, R_LATITUDE_DIR = 0x068, R_PRIM_EMIT = 0x069, R_WORLD_GRAVITY = 0x06A, R_FADE_EMIT = 0x06B,
    R_FADE_ALPHA = 0x06C, R_FADE_IN_ALPHA = 0x06D, R_FADE_IN_SCALE = 0x06E, R_FLUC = 0x072, R_INHERIT = 0x076,
    R_WRAP = 0x07E, R_PAT_TYPE = 0x087, R_UV_REPEAT = 0x08A, R_INV_RAND = 0x08D, R_UV_CHANNEL = 0x093,
    R_PAT_LOOP_RAND = 0x099, R_FRESNEL_ON = 0x09E, R_NEAR_ON = 0x09F, R_FAR_ON = 0x0A0, R_TEX_GAMMA = 0x0A2,
    R_EMIT_START = 0x0A8, R_EMIT_DURATION = 0x0AC, R_EMIT_STEP = 0x0B0, R_LIFE = 0x0B4, R_LIFE_RAND = 0x0B8,
    R_FADE_TIME = 0x0BC, R_FADE_IN_TIME = 0x0C0, R_DIV_CIRCLE = 0x0C4, R_DIV_LINE = 0x0CC, R_CURVE_PERIOD = 0x0D4,
    R_TEX_PAT_NUM = 0x0E8, R_TEX_PAT_PERIOD = 0x0F4, R_TEX_PAT_RAND = 0x100, R_TEX_PAT_TABLE = 0x10C, R_RATE = 0x16C,
    R_POS_RAND = 0x170, R_EM_TRANS = 0x174, R_EM_TRANS_RAND = 0x180, R_EM_ROT = 0x18C, R_EM_ROT_RAND = 0x198,
    R_EM_SCALE = 0x1A4, R_EM_COLOR0 = 0x1B0, R_EM_COLOR1 = 0x1C0, R_RADIUS = 0x1D0, R_FORM_SCALE = 0x1DC,
    R_SWEEP_START = 0x1E8, R_SWEEP_LONG = 0x1EC, R_SWEEP_LAT = 0x1F0, R_CALIBER = 0x1F4, R_SURFACE_RAND = 0x1F8, R_LINE_CENTER = 0x1FC,
    R_LINE_LENGTH = 0x200, R_VEL_ALL = 0x204, R_VEL_DIR_SCALE = 0x208, R_VEL_DIR = 0x20C, R_VEL_DIR_ANGLE = 0x218,
    R_VEL_XZ = 0x21C, R_VEL_DIFFUSION = 0x220, R_VEL_RAND_PCT = 0x22C, R_MOMENTUM_RAND = 0x234, R_GRAVITY = 0x238,
    R_AIR_RES = 0x244, R_SIZE = 0x248, R_SIZE_RAND_PCT = 0x254, R_ADD_VEL_TO_SCALE = 0x260, R_PIVOT = 0x264,
    R_ROT_INIT = 0x26C, R_ROT_INIT_RAND = 0x278, R_ROT_ADD = 0x284, R_ROT_ADD_RAND = 0x290, R_ROT_REGIST = 0x29C,
    R_COLOR = 0x2A0, R_COLOR_SCALE = 0x2C0, R_ALPHA_THRESHOLD = 0x2C4, R_FRESNEL = 0x2CC, R_NEAR_ALPHA = 0x2DC,
    R_FAR_ALPHA = 0x2E4, R_FLUC_AMP = 0x2F0, R_FLUC_CYCLE = 0x2F8, R_FLUC_PHASE_RAND = 0x300, R_FLUC_PHASE = 0x308,
    R_INHERIT_RATE = 0x310, R_CURVES = 0x318, R_UV = 0x618, R_F_RAND = 0x710, R_F_SPIN = 0x720, R_F_CONV = 0x72C,
    R_ANIM = 0x73C
};
enum { EA_ES, EA_ER, EA_ET, EA_TR, EA_SL, EA_SS, EA_C0, EA_C1, EA_A0, EA_PL, EA_OV, EA_DV, EA_GV };

/* ---- the run's state, in the port's memory ---- */
#define DX_POOL 16384     /* particles alive at once (4,096 until the effect files kept Sword's own rates) */
#define DX_INST 4096      /* emitter instances (each living parent particle runs its own children's) */
#define DX_SETS 64        /* sets of one key playing at once */
#define DX_KIDS 16        /* move-795 has 15. Keep a live count for the common zero-child case. */
typedef struct {
    s16 next, inst;
    s32 age, life;
    f32 pos[3], vel[3], size[3], tscale;
    union {
        struct {             /* (the combiner path's) */
            f32 rot[3], rotv[3], phase[2], loopoff[5];
            f32 uvr[3][5];   /* per slot: scroll rand xy, scale rand xy, rot rand */
        };
        struct {             /* (dmxfields.inc's) its place and speed at its birth, the ground's knocks */
            f32 pos0[3], vel0[3];
            s32 hits;
            u32 took;        /* what it has of its parent's: 1 the turn, 2 colours or alphas */
            f32 turn[3], c0[4], c1[4];
        } x;
    };
    u8 pick[2], cell[3], flip[3], has_bm, nkid;
    s16 strip;               /* (dmxribbon.inc) its ribbon's number + 1 */
    s16 kid[DX_KIDS];
    f32 bm[3][4];            /* the emitter's matrix at its birth (follow 1, 2) */
    f32 rnd[4];              /* (dmxlayer.inc) its four random numbers, as Sword's: every random look comes from them */
    f32 last[3];             /* where it was a step ago */
    s32 mark;                /* (dmxtrail.inc) the step of its set's way at which it was let out; -1: before that had flown; -2: it stays there */
} DxP;
typedef struct {
    u8 on, stopped, orphan, shrinks;
    u16 rec, set;            /* its record (in the blob), its set instance */
    s16 next;                /* next in its list (a set's tops, a particle's kids, an emitter's orphans) */
    s16 parent_p;            /* its parent particle (-1 none) */
    s16 first_p, last_p;     /* its particles, oldest first */
    s16 orphans;             /* its children whose parent particle died */
    s16 pad2;
    s32 time, stop_time, div_counter;
    f32 acc, trans[3], rot[3];
    f32 m[3][4];             /* its matrix this frame */
    f32 om[3][4];            /* (an orphan) its dead parent's last matrix */
    /* (dmxfields.inc) */
    u8 ready, pass, bends, pad3; /* 1 once its first step has come; the pass it is drawn in (dxf_pass); 1: it shows the picture behind it, bent */
    u32 seed, born, bursts;  /* the number its chances start from; its particles and its emissions so far */
    s32 wait, due;           /* steps until it starts (a child's: its share of its parent's life); the time of its next emission */
    f32 way;                 /* (by distance) what is left of the way since the last one */
    f32 pm[3][4];            /* its matrix a step ago */
    f32 left[15];            /* (an orphan that still lets out particles) what they take over: dxf_look */
    s32 mark;                /* (an orphan, dmxtrail.inc) its dead parent's */
} DxInst;
typedef struct {
    u8 on, stopped, frozen, hung;   /* (hung: on the camera) */
    u16 entry;               /* its DMPL set entry (index in the key) */
    u16 pset;                /* its MPTC set */
    s16 tops;                /* its top emitter instances */
    s16 horn;                /* 1: Megahorn's light, on the user's own horn (dxq_horned) */
    u32 rng, seed;           /* (seed: the same for all its life) */
    f32 m[3][4];             /* its place this frame */
    f32 fpos[3];             /* (frozen) where it stays */
    f32 unit;                /* world units a Sword centimetre at its place */
    f32 aim[3];              /* (dxq_aims) the direction a command has given it, */
    f32 was[3];              /* and where it was a step ago */
    u16 aimed, seen;         /* which command that was: 1 the first of its list, 0 none yet; 1: `was` holds */
    f32 along, slim;         /* (a beam drawn by the layer) what its places are spread by along it; its width's scale by that; 0: none */
    f32 fore;                /* (dxq_skin) by how much the depth test takes its burst nearer to the lens (dmxlayer.inc, dxl_forth): the cards that turn to it */
    f32 round;               /* and what of it has a back: meshes, ribbons, cards that do not turn to the lens, what is strewn round the body */
    f32 shell[2];            /* (dxq_dome) a sky that closes round its own middle: how wide, and how high over its place that is; 0: not looked at yet, below 0: it has none */
    f32 more[3];             /* (dmxtrail.inc) what this step of its way is longer than the script's */
    s16 way;                 /* and the way it has come: its number + 1 */
    s32 leaves, lands;       /* the ticks at which it has left the mouth and at which it arrives */
    u8 stays;                /* at this step: its trail stays where it is let out, and is filled (a stream's, a running body's) */
    f32 jet;                 /* the most times over that it has let out more than the file says; 0: it has not */
} DxSet;
/* (dmxribbon.inc) the ways particles have come: a ribbon's points in blocks of 16, up to eight to a ribbon */
#define DXR_STRIPS 512
#define DXR_BLOCKS 512
#define DXR_PER 16
typedef struct { f32 p[3], w, a[3]; s32 mark; } DxrPoint;  /* place, width, the emitter's y axis, the step it was left at (as DxP's) */
typedef struct { s16 blk[8], next; u8 n, head, cap, gap; } DxrStrip;       /* head: its newest point, of cap in a ring */
/* (dmxtrail.inc) the ways that sets have flown, step by step: what was let out at a step older than the last 128 stays where it is */
#define DXT_WAYS 48
#define DXT_STEPS 128
typedef struct {
    f32 p[3], s, e;          /* where the set was then; how long its way was up to there, and by how much longer than the script's */
    f32 goes[2];             /* how far what was let out there comes along: 0 not at all, 1 all the way (a piece; a ribbon's point) */
    f32 at[2][3], by[2][3];  /* where it has come to since, and by what in the last step */
    s32 seg[2];              /* between which two steps of the way that is */
} DxtMark;
typedef struct {
    u32 of;                  /* whose it is: 1 + run * DX_SETS + set; 0: nobody's */
    s32 n, first, flew;      /* its last step, the first that counts (a set put somewhere else begins anew), the last at which it flew */
    f32 flown, floor;        /* how far it has flown, by the script; how high the floor is under it */
    DxtMark mark[DXT_STEPS]; /* (step k at k % DXT_STEPS) */
} DxtWay;
static s32 dxt_now = -1;     /* the step at which the set stepped now lets out what it lets out; */
static s32 dxt_near, dxt_ends;                             /* in how many ticks it has left the mouth (0: it has), and arrives */
static f32 dxt_fill = 1.0f;  /* (a stream, a running body) how many times as much it lets out at this step */
typedef struct {
    s32 frame;
    u32 nsets, peak, dropped, started;
    DxSet set[DX_SETS];
    f32 view[3][4];          /* the last pass's view */
    f32 step[3][4];          /* the view its sets were placed with: what hangs on the camera is drawn with that one */
    f32 campos[3], camright[3], camup[3], camfwd[3];
    f32 dunit;               /* the stage's unit now (world units a Sword unit): near / far fades in Sword units */
    f32 edge[2];             /* (dmxshots.inc) half the picture's width and height at a depth of 1; 0: not known */
    f32 lens, shot;          /* (dmxshots.inc) our lens over the script's; world units a centimetre of the script's shot has here (0: not known) */
    u8 have_view, cam_held;
    u16 passes;              /* (bits) the passes its emitters are drawn in */
} DxRun;
typedef struct {
    DxP pool[DX_POOL];
    DxInst inst[DX_INST];
    DxRun run[DX_STAGES];
    DxrStrip strip[DXR_STRIPS];
    DxrPoint point[DXR_BLOCKS * DXR_PER];
    DxtWay way[DXT_WAYS];
    s16 block_next[DXR_BLOCKS];
    s16 free_p, free_i, free_strip, free_block;
    u8 ready, pad[3];
} DxWork;

static DxWork* dx_w(void)
{
    DxWork* w = (DxWork*)colo_dmxfx_work(sizeof(DxWork));
    s32 i;
    if (!w) return 0;
    if (!w->ready) {
        for (i = 0; i < DX_POOL; i++) w->pool[i].next = (s16)(i + 1 < DX_POOL ? i + 1 : -1);
        for (i = 0; i < DX_INST; i++) w->inst[i].next = (s16)(i + 1 < DX_INST ? i + 1 : -1);
        for (i = 0; i < DXR_STRIPS; i++) {
            u32 k;
            w->strip[i].next = (s16)(i + 1 < DXR_STRIPS ? i + 1 : -1);
            for (k = 0; k < 8; k++) w->strip[i].blk[k] = -1;
        }
        for (i = 0; i < DXR_BLOCKS; i++) w->block_next[i] = (s16)(i + 1 < DXR_BLOCKS ? i + 1 : -1);
        w->free_strip = 0; w->free_block = 0;
        w->free_p = 0; w->free_i = 0; w->ready = 1;
    }
    return w;
}
static u8* dx_stage(u32 run) { u8* s = colo_dmxfx_stage(); return s ? s + 4 * DX_STAGE_WORDS * run : 0; }

/* 1 while a run is stepped or drawn whose particles are drawn as their own games draw them (dmxlayer.inc): a move's, and
 * every other key whose file has the scripts' own commands (dx_scripted) */
static u32 dx_exact;
extern u32 colo_fx_layer_on(void);
/* a key of the ordinary kind by its name: a move's (move-...), or one of the battle's common effects (common-...: host/common_fx.inc) */
static u32 dx_prefix(const u8* r, const char* prefix);
static u32 dx_ordinary_key(const u8* key) { return key && (dx_prefix(key, "move-") || dx_prefix(key, "common-")); }
static u32 dx_is_move(u8* st)
{
    return SW(st, DX_W_MODE) == 3 && dx_ordinary_key((u8*)SW(st, DX_W_PLACE));
}
/* its file has the scripts' own commands (header flag 0x100): placements, sizes and turns are the scripts' own */
static u32 dx_scripted(u8* st)
{
    u8* blob = (u8*)SW(st, DX_W_BLOB);
    return blob && (U32(blob, 0x2C) & 0x100u);
}
/* ... and it is a Max Move's, the entrance's or a return's */
static u32 dx_max_script(u8* st) { return dx_scripted(st) && !dx_is_move(st); }

/* ---- small maths: 3x4 matrices, rows, translation in column 3 (as GX's) ---- */
static void dx_ident(f32 m[3][4]) { u32 i, j; for (i = 0; i < 3; i++) for (j = 0; j < 4; j++) m[i][j] = i == j ? 1.0f : 0.0f; }
static void dx_mul(f32 a[3][4], f32 b[3][4], f32 o[3][4])
{
    f32 t[3][4];
    u32 i, j;
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 4; j++) t[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j] + (j == 3 ? a[i][3] : 0.0f);
    }
    for (i = 0; i < 3; i++) for (j = 0; j < 4; j++) o[i][j] = t[i][j];
}
static void dx_xform(f32 m[3][4], const f32* v, f32* o)
{
    f32 x = v[0], y = v[1], z = v[2];
    o[0] = m[0][0] * x + m[0][1] * y + m[0][2] * z + m[0][3];
    o[1] = m[1][0] * x + m[1][1] * y + m[1][2] * z + m[1][3];
    o[2] = m[2][0] * x + m[2][1] * y + m[2][2] * z + m[2][3];
}
static void dx_xdir(f32 m[3][4], const f32* v, f32* o)
{
    f32 x = v[0], y = v[1], z = v[2];
    o[0] = m[0][0] * x + m[0][1] * y + m[0][2] * z;
    o[1] = m[1][0] * x + m[1][1] * y + m[1][2] * z;
    o[2] = m[2][0] * x + m[2][1] * y + m[2][2] * z;
}
static f32 dx_len(const f32* v) { return dx_sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
static void dx_unit(f32* v) { f32 n = dx_len(v); if (n > 1e-9f) { v[0] /= n; v[1] /= n; v[2] /= n; } }
static void dx_cross(const f32* a, const f32* b, f32* o)
{
    f32 x = a[1] * b[2] - a[2] * b[1], y = a[2] * b[0] - a[0] * b[2], z = a[0] * b[1] - a[1] * b[0];
    o[0] = x; o[1] = y; o[2] = z;
}
static f32 dx_dot(const f32* a, const f32* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
/* rotation X then Y then Z (R = Rz Ry Rx: a guess of Sword's order) */
static void dx_euler(f32 rx, f32 ry, f32 rz, f32 r[3][3])
{
    f32 cx = dx_cos(rx), sx = dx_sin(rx), cy = dx_cos(ry), sy = dx_sin(ry), cz = dx_cos(rz), sz = dx_sin(rz);
    r[0][0] = cz * cy; r[0][1] = cz * sy * sx - sz * cx; r[0][2] = cz * sy * cx + sz * sx;
    r[1][0] = sz * cy; r[1][1] = sz * sy * sx + cz * cx; r[1][2] = sz * sy * cx - cz * sx;
    r[2][0] = -sy;     r[2][1] = cy * sx;                r[2][2] = cy * cx;
}
/* A script's turn: about z first, then x, then y (R = Ry Rx Rz). Proof: scripts that write one turn for
 * each side of the field, which lie half a turn about y apart: ew781 (0,0,20) and (180,0,-160), ew413 (90,0,0) and
 * (90,180,0), (-25,0,5) and (-25,180,5). Of the six orders only this one makes all three pairs the same picture. */
static void dx_turned(const f32* rot, f32 r[3][3])
{
    f32 cx = dx_cos(rot[0]), sx = dx_sin(rot[0]), cy = dx_cos(rot[1]), sy = dx_sin(rot[1]), cz = dx_cos(rot[2]), sz = dx_sin(rot[2]);
    r[0][0] = cy * cz + sy * sx * sz; r[0][1] = sy * sx * cz - cy * sz; r[0][2] = sy * cx;
    r[1][0] = cx * sz;                r[1][1] = cx * cz;                r[1][2] = -sx;
    r[2][0] = cy * sx * sz - sy * cz; r[2][1] = sy * sz + cy * sx * cz; r[2][2] = cy * cx;
}
static void dx_srt(const f32* s, const f32* rot, const f32* t, f32 m[3][4])
{
    f32 r[3][3];
    u32 i, j;
    dx_euler(rot[0], rot[1], rot[2], r);
    for (i = 0; i < 3; i++) { for (j = 0; j < 3; j++) m[i][j] = r[i][j] * s[j]; m[i][3] = t[i]; }
}
/* the inverse of a 3x3 (gravity in world axes into an emitter's); 0 when singular */
static s32 dx_solve3(f32 m[3][4], const f32* b, f32* x)
{
    f32 a = m[0][0], bb = m[0][1], c = m[0][2], d = m[1][0], e = m[1][1], f = m[1][2], g = m[2][0], h = m[2][1], i = m[2][2];
    f32 A = e * i - f * h, B = -(d * i - f * g), C = d * h - e * g, det = a * A + bb * B + c * C, inv;
    if (dx_abs(det) < 1e-12f) return 0;
    inv = 1.0f / det;
    x[0] = (A * b[0] + (-(bb * i - c * h)) * b[1] + (bb * f - c * e) * b[2]) * inv;
    x[1] = (B * b[0] + (a * i - c * g) * b[1] + (-(a * f - c * d)) * b[2]) * inv;
    x[2] = (C * b[0] + (-(a * h - bb * g)) * b[1] + (a * e - bb * d) * b[2]) * inv;
    return 1;
}

static f32 dx_rand(u32* s) { *s = *s * 1664525u + 1013904223u; return (f32)(*s >> 8) * (1.0f / 16777216.0f); }
static f32 dx_rand2(u32* s) { return dx_rand(s) * 2.0f - 1.0f; }
static s32 dx_randn(u32* s, s32 n) { s32 k = n > 0 ? (s32)(dx_rand(s) * (f32)n) : 0; return k >= n ? (n > 0 ? n - 1 : 0) : k; }
static f32 dx_gauss(u32* s)
{
    f32 u = dx_rand(s), v = dx_rand(s);
    if (u < 1e-7f) u = 1e-7f;
    {
        extern double log(double x);
        return (f32)sqrt(-2.0 * log((double)u)) * dx_cos(DX_TAU * v);
    }
}
static void dx_randdir(u32* s, f32* d) { d[0] = dx_gauss(s); d[1] = dx_gauss(s); d[2] = dx_gauss(s); dx_unit(d); }

/* ---- the file ---- */
static u8* dx_rec(u8* blob, u32 i) { return blob + U32(blob, 0x14) + U32(blob, 0x28) * i; }
static u8* dx_pset(u8* blob, u32 i) { return blob + U32(blob, 0x0C) + 0x40 * i; }
static u8* dx_mesh(u8* blob, s32 i) { return i >= 0 && (u32)i < U32(blob, 0x20) ? blob + U32(blob, 0x24) + 0x20 * i : 0; }

/* curve c (0 colour 0, 1 alpha 0, 2 colour 1, 3 alpha 1, 4 scale), n keys, at t: linear between keys, held outside */
static void dx_curve(u8* r, u32 c, u32 n, f32 t, f32* out, u32 comps)
{
    f32* k = (f32*)(r + R_CURVES + 128 * c);
    u32 i, j;
    if (n == 0) return;
    if (n == 1 || t <= k[3]) { for (j = 0; j < comps; j++) out[j] = k[j]; return; }
    for (i = 1; i < n; i++) {
        if (t <= k[4 * i + 3]) {
            f32 a = k[4 * (i - 1) + 3], b = k[4 * i + 3], f = (t - a) / (b - a > 1e-6f ? b - a : 1e-6f);
            for (j = 0; j < comps; j++) out[j] = k[4 * (i - 1) + j] * (1.0f - f) + k[4 * i + j] * f;
            return;
        }
    }
    for (j = 0; j < comps; j++) out[j] = k[4 * (n - 1) + j];
}
/* an emitter animation track (EA*) at the emitter's time: 1 and out when the record has one for that target */
static s32 dx_anim(u8* r, u32 target, s32 time, f32* out)
{
    u32 k;
    for (k = 0; k < 8; k++) {
        f32* tr = (f32*)(r + R_ANIM + 144 * k);
        u32 n, i;
        f32 t = (f32)time;
        if (tr[0] < 0.0f || (u32)tr[0] != target) continue;
        n = (u32)tr[2];
        if (n == 0) return 0;
        if (n > 8) n = 8;
        if (tr[1] != 0.0f && tr[4 + 4 * (n - 1) + 3] > 0.0f) {
            f32 L = tr[4 + 4 * (n - 1) + 3];
            t = t - dx_floor(t / L) * L;
        }
        if (t <= tr[4 + 3]) { out[0] = tr[4]; out[1] = tr[5]; out[2] = tr[6]; return 1; }
        for (i = 1; i < n; i++) {
            f32* a = tr + 4 + 4 * (i - 1);
            f32* b = tr + 4 + 4 * i;
            if (t <= b[3]) {
                f32 f = (t - a[3]) / (b[3] - a[3] > 1e-6f ? b[3] - a[3] : 1e-6f);
                out[0] = a[0] * (1.0f - f) + b[0] * f; out[1] = a[1] * (1.0f - f) + b[1] * f; out[2] = a[2] * (1.0f - f) + b[2] * f;
                return 1;
            }
        }
        { f32* b = tr + 4 + 4 * (n - 1); out[0] = b[0]; out[1] = b[1]; out[2] = b[2]; }
        return 1;
    }
    return 0;
}

/* ---- emitters ---- */
static u32 dxl_bends(u8* blob, u32 rec);     /* (dmxlayer.inc) */
static u32 dxf_pass(DxWork* w, u8* blob, u32 rec, s16 parent_p);
static s16 dx_new_inst(DxWork* w, u8* blob, u32 rec, u32 set, s16 parent_p, u32* rng)
{
    s16 i = w->free_i;
    DxInst* e;
    u8* r;
    u32 k;
    if (i < 0 || rec >= U32(blob, 0x10)) return -1;   /* (a record the file does not have: none) */
    e = &w->inst[i];
    w->free_i = e->next;
    r = dx_rec(blob, rec);
    e->on = 1; e->stopped = 0; e->orphan = 0; e->shrinks = 0;
    e->rec = (u16)rec; e->set = (u16)set; e->next = -1; e->parent_p = parent_p;
    e->first_p = e->last_p = -1; e->orphans = -1;
    e->time = 0; e->stop_time = 0; e->div_counter = 0; e->acc = 0.0f; e->wait = 0; e->ready = 0; e->mark = -1;
    e->pass = (u8)dxf_pass(w, blob, rec, parent_p);
    e->bends = (u8)dxl_bends(blob, rec);
    for (k = 0; k < 3; k++) {
        e->trans[k] = F32(r, R_EM_TRANS + 4 * k) + F32(r, R_EM_TRANS_RAND + 4 * k) * dx_rand2(rng);
        e->rot[k] = F32(r, R_EM_ROT + 4 * k) + F32(r, R_EM_ROT_RAND + 4 * k) * dx_rand2(rng);
    }
    dx_ident(e->m);
    return i;
}
static void dx_free_particle(DxWork* w, s16 pi);
static void dx_free_inst(DxWork* w, s16 ii)
{
    DxInst* e = &w->inst[ii];
    s16 p = e->first_p, o = e->orphans;
    while (p >= 0) { s16 n = w->pool[p].next; dx_free_particle(w, p); p = n; }
    while (o >= 0) { s16 n = w->inst[o].next; dx_free_inst(w, o); o = n; }
    e->on = 0;
    e->next = w->free_i;
    w->free_i = ii;
}
static void dxr_drop(DxWork* w, DxP* p);     /* (dmxribbon.inc) */
static void dx_free_particle(DxWork* w, s16 pi)
{
    DxP* p = &w->pool[pi];
    u32 k;
    if (p->strip) dxr_drop(w, p);
    for (k = 0; k < p->nkid; k++) if (p->kid[k] >= 0) { dx_free_inst(w, p->kid[k]); p->kid[k] = -1; }
    p->next = w->free_p;
    w->free_p = pi;
}

static void dx_local_matrix(DxInst* e, u8* r, f32 m[3][4])
{
    f32 s[3], rot[3], t[3], v[3];
    u32 k;
    for (k = 0; k < 3; k++) { s[k] = S16(r, 0x20) >= 0 && (U8(r, 0xA5) & 128) ? 1.0f : F32(r, R_EM_SCALE + 4 * k);   /* (as dxf_local: a child's own scale is not used) */ rot[k] = e->rot[k]; t[k] = e->trans[k]; }
    if (dx_anim(r, EA_ES, e->time, v)) { s[0] = v[0]; s[1] = v[1]; s[2] = v[2]; }
    if (dx_anim(r, EA_ER, e->time, v)) { rot[0] = v[0] * 0.017453293f; rot[1] = v[1] * 0.017453293f; rot[2] = v[2] * 0.017453293f; }
    if (dx_anim(r, EA_ET, e->time, v)) { t[0] = v[0]; t[1] = v[1]; t[2] = v[2]; }
    dx_srt(s, rot, t, m);
}

static u32 dx_emit_count(DxInst* e, u8* r)
{
    s32 t = e->time, start = S32(r, R_EMIT_START), step = S32(r, R_EMIT_STEP);
    f32 rate = F32(r, R_RATE), v[3];
    u32 n;
    if (e->stopped && U8(r, R_FADE_EMIT)) return 0;
    if (e->orphan) return 0;
    if (step < 1) step = 1;
    if (t < start) return 0;
    if (U8(r, R_ONE_TIME) && t >= start + S32(r, R_EMIT_DURATION)) return 0;
    if ((t - start) % step) return 0;
    if (dx_anim(r, EA_TR, e->time, v)) rate = v[0];
    e->acc += rate;
    n = e->acc > 0.0f ? (u32)e->acc : 0;
    e->acc -= (f32)n;
    return n;
}

/* where a particle is born and its outward direction, in the emitter's space (a guess in places) */
static void dx_shape_point(DxInst* e, u8* r, u8* blob, u32* rng, f32* pos, f32* d)
{
    f32 R[3], ss[3], a0, sl = F32(r, R_SWEEP_LONG);
    u32 vt = U8(r, R_VOLUME), k;
    for (k = 0; k < 3; k++) R[k] = F32(r, R_RADIUS + 4 * k);
    if (dx_anim(r, EA_SS, e->time, ss)) { R[0] *= ss[0]; R[1] *= ss[1]; R[2] *= ss[2]; }
    a0 = F32(r, R_SWEEP_START) + (U8(r, R_SWEEP_START_RANDOM) ? dx_rand(rng) * DX_TAU : 0.0f);
    pos[0] = pos[1] = pos[2] = 0.0f;
    if (vt == 0) { dx_randdir(rng, d); return; }
    if (vt == 1 || vt == 2 || vt == 3) {
        f32 ang, kk = 1.0f;
        if (vt == 2) {
            s32 n = S32(r, R_DIV_CIRCLE);
            s32 full = dx_abs(sl - DX_TAU) < 1e-3f;
            if (n < 1) n = 1;
            ang = a0 + sl * (f32)(e->div_counter % n) / (f32)(full ? n : (n - 1 > 0 ? n - 1 : 1));
            e->div_counter++;
        } else ang = a0 + dx_rand(rng) * sl;
        d[0] = dx_cos(ang); d[1] = 0.0f; d[2] = dx_sin(ang);
        if (vt == 3) { f32 c = 1.0f - F32(r, R_CALIBER); kk = dx_sqrt(c * c + dx_rand(rng) * (1.0f - c * c)); }
        for (k = 0; k < 3; k++) pos[k] = d[k] * R[k] * kk;
        return;
    }
    if (vt >= 4 && vt <= 7) {
        f32 kk = 1.0f;
        if (vt == 5 || vt == 6) {
            s32 n = vt == 5 ? 8 : 64, i = e->div_counter % n;
            f32 z = 1.0f - 2.0f * ((f32)i + 0.5f) / (f32)n, phi = (f32)i * 2.399963f, s = dx_sqrt(1.0f - z * z);
            e->div_counter++;
            d[0] = s * dx_cos(phi); d[1] = z; d[2] = s * dx_sin(phi);
        } else {
            f32 lat = F32(r, R_SWEEP_LAT), cl = dx_cos(lat), z = cl + dx_rand(rng) * (1.0f - cl), phi = a0 + dx_rand(rng) * sl;
            f32 s = dx_sqrt(1.0f - z * z), t;
            u32 ax = U8(r, R_LATITUDE_DIR);
            d[0] = s * dx_cos(phi); d[1] = z; d[2] = s * dx_sin(phi);
            if (ax == 3) d[1] = -d[1];
            else if (ax == 0 || ax == 1) { t = d[1] * (ax == 0 ? 1.0f : -1.0f); d[1] = d[0]; d[0] = t; }
            else if (ax == 4 || ax == 5) { t = d[1] * (ax == 4 ? 1.0f : -1.0f); d[1] = d[2]; d[2] = t; }
        }
        if (vt == 7) { f32 c = 1.0f - F32(r, R_CALIBER); kk = dx_sqrt(c * c + dx_rand(rng) * (1.0f - c * c)); }
        for (k = 0; k < 3; k++) pos[k] = d[k] * R[k] * kk;
        return;
    }
    if (vt == 8 || vt == 9) {
        f32 ang = a0 + dx_rand(rng) * sl, kk = 1.0f;
        d[0] = dx_cos(ang); d[1] = 0.0f; d[2] = dx_sin(ang);
        if (vt == 9) { f32 c = 1.0f - F32(r, R_CALIBER); kk = dx_sqrt(c * c + dx_rand(rng) * (1.0f - c * c)); }
        pos[0] = d[0] * R[0] * kk; pos[1] = dx_rand2(rng) * R[1]; pos[2] = d[2] * R[2] * kk;
        return;
    }
    if (vt == 10 || vt == 11) {
        for (k = 0; k < 3; k++) pos[k] = dx_rand2(rng);
        if (vt == 10) pos[dx_randn(rng, 3)] = dx_rand(rng) < 0.5f ? -1.0f : 1.0f;
        for (k = 0; k < 3; k++) { pos[k] *= R[k]; d[k] = pos[k]; }
        if (dx_len(d) > 1e-9f) dx_unit(d); else { d[0] = 0.0f; d[1] = 1.0f; d[2] = 0.0f; }
        return;
    }
    if (vt == 12 || vt == 13) {
        f32 f, z;
        if (vt == 13) {
            s32 n = S32(r, R_DIV_LINE);
            if (n < 1) n = 1;
            f = n > 1 ? ((f32)(e->div_counter % n) + 0.5f) / (f32)n - 0.5f : 0.0f;
            e->div_counter++;
        } else f = dx_rand(rng) - 0.5f;
        z = F32(r, R_LINE_CENTER) + f * F32(r, R_LINE_LENGTH);
        pos[2] = z; d[0] = 0.0f; d[1] = 0.0f; d[2] = z >= 0.0f ? 1.0f : -1.0f;
        return;
    }
    if (vt == 14) {
        pos[0] = dx_rand2(rng) * R[0]; pos[2] = dx_rand2(rng) * R[2]; d[0] = 0.0f; d[1] = 1.0f; d[2] = 0.0f;
        return;
    }
    if (vt == 15) {
        u8* me = dx_mesh(blob, S16(r, R_MESH));
        if (me && U32(me, 0)) {
            u32 n = U32(me, 0), i;
            f32* v;
            if (U8(r, R_PRIM_EMIT) == 1) { i = (u32)e->div_counter % n; e->div_counter++; }
            else i = (u32)dx_randn(rng, (s32)n);
            v = (f32*)(blob + U32(me, 8)) + 10 * i;
            for (k = 0; k < 3; k++) { pos[k] = v[k] * R[k]; d[k] = v[3 + k]; }
            if (dx_len(d) > 1e-9f) dx_unit(d); else { d[0] = pos[0]; d[1] = pos[1]; d[2] = pos[2]; dx_unit(d); }
            return;
        }
    }
    d[0] = 0.0f; d[1] = 1.0f; d[2] = 0.0f;
}

static s16 dx_emit_one(DxWork* w, DxInst* e, u8* r, u8* blob, u32* rng)
{
    s16 pi = w->free_p;
    DxP* p;
    f32 pos[3], n[3], dirv[3], v[3], ang, all_v, dv, life, u;
    u32 k, s;
    if (pi < 0) return -1;
    p = &w->pool[pi];
    w->free_p = p->next;
    dx_shape_point(e, r, blob, rng, pos, n);
    if (F32(r, R_POS_RAND) != 0.0f) {
        f32 rd[3], m = F32(r, R_POS_RAND) * dx_rand(rng);
        dx_randdir(rng, rd);
        for (k = 0; k < 3; k++) pos[k] += rd[k] * m;
    }
    for (k = 0; k < 3; k++) { pos[k] *= F32(r, R_FORM_SCALE + 4 * k); dirv[k] = F32(r, R_VEL_DIR + 4 * k); }
    dx_unit(dirv);
    ang = F32(r, R_VEL_DIR_ANGLE) * 0.017453293f;
    if (ang > 0.0f) {
        f32 a[3], b[3], ref[3] = { 1.0f, 0.0f, 0.0f }, z, phi, s2;
        if (dx_abs(dirv[0]) >= 0.9f) { ref[0] = 0.0f; ref[1] = 1.0f; }
        dx_cross(dirv, ref, a); dx_unit(a);
        dx_cross(dirv, a, b);
        z = dx_cos(ang) + dx_rand(rng) * (1.0f - dx_cos(ang));
        phi = dx_rand(rng) * DX_TAU;
        s2 = dx_sqrt(1.0f - z * z);
        for (k = 0; k < 3; k++) dirv[k] = dirv[k] * z + (a[k] * dx_cos(phi) + b[k] * dx_sin(phi)) * s2;
    }
    all_v = F32(r, R_VEL_ALL);
    if (dx_anim(r, EA_OV, e->time, v)) all_v = v[0];
    dv = F32(r, R_VEL_DIR_SCALE);
    if (dx_anim(r, EA_DV, e->time, v)) dv = v[0];
    for (k = 0; k < 3; k++) p->vel[k] = n[k] * all_v + dirv[k] * dv;
    if (F32(r, R_VEL_XZ) != 0.0f) {
        f32 xz[3];
        xz[0] = pos[0]; xz[1] = 0.0f; xz[2] = pos[2];
        if (dx_len(xz) > 1e-6f) { dx_unit(xz); for (k = 0; k < 3; k++) p->vel[k] += xz[k] * F32(r, R_VEL_XZ); }
    }
    for (k = 0; k < 3; k++) p->vel[k] += dx_rand2(rng) * F32(r, R_VEL_DIFFUSION + 4 * k);
    u = 1.0f - dx_rand(rng) * F32(r, R_VEL_RAND_PCT) / 100.0f;
    for (k = 0; k < 3; k++) { p->vel[k] *= u; p->pos[k] = pos[k]; }
    life = (f32)S32(r, R_LIFE);
    if (dx_anim(r, EA_PL, e->time, v)) life = v[0];
    life = life * (1.0f - dx_rand(rng) * (f32)S32(r, R_LIFE_RAND) / 100.0f);
    p->life = (s32)(life + 0.5f);
    if (p->life < 1) p->life = 1;
    if (U8(r, R_INFINITE)) p->life = 0x3FFFFFFF;
    p->age = 0;
    p->tscale = 1.0f + dx_rand2(rng) * F32(r, R_MOMENTUM_RAND);
    for (k = 0; k < 3; k++) {
        f32 ax = U8(r, R_ROT_AXES + k) ? 1.0f : 0.0f, sg = 1.0f;
        p->rot[k] = (F32(r, R_ROT_INIT + 4 * k) + dx_rand(rng) * F32(r, R_ROT_INIT_RAND + 4 * k)) * ax;
        if (U8(r, R_ROT_REV_RAND + k)) sg = dx_rand(rng) < 0.5f ? -1.0f : 1.0f;
        p->rotv[k] = (F32(r, R_ROT_ADD + 4 * k) + dx_rand(rng) * F32(r, R_ROT_ADD_RAND + 4 * k)) * sg * ax;
    }
    u = dx_rand(rng);
    for (k = 0; k < 3; k++) p->size[k] = F32(r, R_SIZE + 4 * k) * (1.0f - u * F32(r, R_SIZE_RAND_PCT + 4 * k) / 100.0f);
    for (k = 0; k < 2; k++) { s32 nk = U8(r, R_N_COLOR_KEYS + k); p->pick[k] = (u8)dx_randn(rng, nk > 0 ? nk : 1); }
    for (k = 0; k < 5; k++) p->loopoff[k] = dx_rand(rng) * (f32)U8(r, R_CURVE_LOOP_RAND + k);
    for (s = 0; s < 3; s++) {
        f32* uvd = (f32*)(r + R_UV + 80 * s);
        p->uvr[s][0] = dx_rand2(rng) * uvd[4]; p->uvr[s][1] = dx_rand2(rng) * uvd[5];
        p->uvr[s][2] = dx_rand2(rng) * uvd[10]; p->uvr[s][3] = dx_rand2(rng) * uvd[11];
        p->uvr[s][4] = dx_rand2(rng) * uvd[14];
        { s32 nr = S32(r, R_TEX_PAT_RAND + 4 * s); p->cell[s] = (u8)dx_randn(rng, nr > 0 ? nr : 1); }
        p->flip[s] = (u8)((U8(r, R_INV_RAND + 2 * s) && dx_rand(rng) < 0.5f ? 1 : 0) |
                          (U8(r, R_INV_RAND + 2 * s + 1) && dx_rand(rng) < 0.5f ? 2 : 0));
    }
    for (k = 0; k < 2; k++) p->phase[k] = dx_rand(rng) * F32(r, R_FLUC_PHASE_RAND + 4 * k) + F32(r, R_FLUC_PHASE + 4 * k);
    if (dx_exact) for (k = 0; k < 4; k++) p->rnd[k] = dx_rand(rng);
    p->has_bm = 0; p->mark = -1;
    p->nkid = 0;
    p->next = -1;
    return pi;
}

static void dx_particle_matrix(DxInst* e, u8* r, DxP* p, f32 out[3][4])
{
    f32 t[3][4];
    dx_ident(t);
    t[0][3] = p->pos[0]; t[1][3] = p->pos[1]; t[2][3] = p->pos[2];
    dx_mul(p->has_bm && U8(r, R_FOLLOW) == 1 ? p->bm : e->m, t, out);
}

static u32 dx_prefix(const u8* r, const char* prefix);
#include "dmxfields.inc"

/* one 1/60 s step of an emitter instance and its children */
static void dx_step_inst(DxWork* w, DxRun* run, s16 ii, f32 world[3][4], u8* blob, u32 pset_first, u32* rng)
{
    DxInst* e = &w->inst[ii];
    u8* r = dx_rec(blob, e->rec);
    f32 local[3][4], g[3], v[3], spin0 = F32(r, R_F_SPIN), conv3 = F32(r, R_F_CONV + 12);
    u32 n, divn, i, k;
    s16 pi, prev = -1;
    if (dxf_on(r)) { dxf_step(w, run, ii, world, blob, pset_first, rng); return; }
    dx_local_matrix(e, r, local);
    dx_mul(world, local, e->m);
    n = dx_emit_count(e, r);
    divn = U8(r, R_VOLUME) == 2 ? (u32)S32(r, R_DIV_CIRCLE) : 1;
    if (divn < 1) divn = 1;
    for (i = 0; i < n * divn; i++) {
        s16 q = dx_emit_one(w, e, r, blob, rng);
        DxP* p;
        if (q < 0) { run->dropped++; break; }
        p = &w->pool[q];
        if (U8(r, R_FOLLOW) == 1 || U8(r, R_FOLLOW) == 2) {
            u32 a, b;
            for (a = 0; a < 3; a++) for (b = 0; b < 4; b++) p->bm[a][b] = e->m[a][b];
            p->has_bm = 1;
        }
        if (e->parent_p >= 0 && U8(r, R_INHERIT)) {
            DxP* pp = &w->pool[e->parent_p];
            for (k = 0; k < 3; k++) p->vel[k] += pp->vel[k] * F32(r, R_INHERIT_RATE);
        }
        /* Trick-or-Treat stores its pumpkin mesh at half the size of the
         * parent halo. Inherit that randomized size once at spawn. */
        if (e->parent_p >= 0 && U8(r, R_INHERIT + 1) && dx_prefix(r, "pumpkin") && !r[7] &&
            dx_prefix(dx_pset(blob, run->set[e->set].pset), "ew567_bg_01")) {
            for (k = 0; k < 3; k++) p->size[k] *= w->pool[e->parent_p].size[k];
        }
        p->inst = ii;
        for (k = 0; k < DX_KIDS && (s32)k < S16(r, R_CHILD_COUNT); k++) {
            /* (first_child is the file's own record number, the set's first record already
               in it; adding pset_first again would read records of other sets or past the file) */
            s16 c = S16(r, R_FIRST_CHILD) >= 0 ? dx_new_inst(w, blob, (u32)S16(r, R_FIRST_CHILD) + k, e->set, q, rng) : -1;
            if (c < 0) { run->dropped++; break; }
            p->kid[p->nkid++] = c;
        }
        if (e->last_p >= 0) w->pool[e->last_p].next = q; else e->first_p = q;
        e->last_p = q;
    }
    for (k = 0; k < 3; k++) g[k] = F32(r, R_GRAVITY + 4 * k);
    if (dx_anim(r, EA_GV, e->time, v)) { g[0] = v[0]; g[1] = v[1]; g[2] = v[2]; }
    if (U8(r, R_WORLD_GRAVITY) && U8(r, R_FOLLOW) == 0) { f32 x[3]; if (dx_solve3(e->m, g, x)) { g[0] = x[0]; g[1] = x[1]; g[2] = x[2]; } }
    pi = e->first_p;
    while (pi >= 0) {
        DxP* p = &w->pool[pi];
        s16 nx = p->next;
        f32 ts = p->tscale, air = F32(r, R_AIR_RES);
        extern double pow(double x, double y);
        for (k = 0; k < 3; k++) p->last[k] = p->pos[k];
        for (k = 0; k < 3; k++) p->vel[k] += g[k] * ts;
        if (air != 1.0f) { f32 a = ts == 1.0f ? air : (f32)pow((double)air, (double)ts); for (k = 0; k < 3; k++) p->vel[k] *= a; }
        if (F32(r, R_F_RAND + 12) > 0.0f) for (k = 0; k < 3; k++) p->vel[k] += dx_rand2(rng) * F32(r, R_F_RAND + 4 * k) * 0.125f;
        for (k = 0; k < 3; k++) p->pos[k] += p->vel[k] * ts;
        if (spin0 != 0.0f) {
            u32 axis = (u32)F32(r, R_F_SPIN + 4);
            f32 c = dx_cos(spin0 * ts), s = dx_sin(spin0 * ts), x = p->pos[0], y = p->pos[1], z = p->pos[2];
            if (axis == 0) { p->pos[1] = y * c - z * s; p->pos[2] = y * s + z * c; }
            else if (axis == 1) { p->pos[0] = x * c + z * s; p->pos[2] = -x * s + z * c; }
            else { p->pos[0] = x * c - y * s; p->pos[1] = x * s + y * c; }
            if (F32(r, R_F_SPIN + 8) != 0.0f) {
                f32 o[3];
                o[0] = p->pos[0]; o[1] = p->pos[1]; o[2] = p->pos[2];
                o[axis < 3 ? axis : 2] = 0.0f;
                dx_unit(o);
                for (k = 0; k < 3; k++) p->pos[k] += o[k] * F32(r, R_F_SPIN + 8);
            }
        }
        if (conv3 != 0.0f) for (k = 0; k < 3; k++) p->pos[k] += (F32(r, R_F_CONV + 4 * k) - p->pos[k]) * conv3 * ts;
        for (k = 0; k < 3; k++) p->rot[k] += p->rotv[k] * ts;
        if (F32(r, R_ROT_REGIST) != 1.0f) {
            f32 a = ts == 1.0f ? F32(r, R_ROT_REGIST) : (f32)pow((double)F32(r, R_ROT_REGIST), (double)ts);
            for (k = 0; k < 3; k++) p->rotv[k] *= a;
        }
        p->age++;
        if (p->age >= p->life) {
            /* its children's particles live on where it was (a guess): orphans of this emitter */
            f32 pm[3][4];
            dx_particle_matrix(e, r, p, pm);
            for (k = 0; k < p->nkid; k++) {
                s16 c = p->kid[k];
                if (c < 0) continue;
                p->kid[k] = -1;
                if (w->inst[c].first_p >= 0 || w->inst[c].orphans >= 0) {
                    DxInst* ce = &w->inst[c];
                    u32 a, b;
                    ce->orphan = 1;
                    ce->parent_p = -1;
                    for (a = 0; a < 3; a++) for (b = 0; b < 4; b++) ce->om[a][b] = pm[a][b];
                    ce->next = e->orphans;
                    e->orphans = c;
                } else dx_free_inst(w, c);
            }
            if (prev >= 0) w->pool[prev].next = nx; else e->first_p = nx;
            if (e->last_p == pi) e->last_p = prev;
            dx_free_particle(w, pi);
        } else prev = pi;
        pi = nx;
    }
    /* children of the live particles, then the orphans */
    for (pi = e->first_p; pi >= 0; pi = w->pool[pi].next) {
        DxP* p = &w->pool[pi];
        f32 pm[3][4];
        if (p->kid[0] < 0 && p->kid[1] < 0) continue;
        dx_particle_matrix(e, r, p, pm);
        for (k = 0; k < p->nkid; k++) if (p->kid[k] >= 0) dx_step_inst(w, run, p->kid[k], pm, blob, pset_first, rng);
    }
    {
        s16 o = e->orphans, oprev = -1;
        while (o >= 0) {
            DxInst* ce = &w->inst[o];
            s16 nx = ce->next;
            dx_step_inst(w, run, o, ce->om, blob, pset_first, rng);
            if (ce->first_p < 0 && ce->orphans < 0) {
                if (oprev >= 0) w->inst[oprev].next = nx; else e->orphans = nx;
                ce->next = -1;
                dx_free_inst(w, o);
            } else oprev = o;
            o = nx;
        }
    }
    e->time++;
}
static void dx_stop_inst(DxWork* w, s16 ii)
{
    DxInst* e = &w->inst[ii];
    s16 pi;
    if (!e->stopped) { e->stopped = 1; e->stop_time = e->time; }
    for (pi = e->first_p; pi >= 0; pi = w->pool[pi].next) {
        u32 k;
        for (k = 0; k < w->pool[pi].nkid; k++) if (w->pool[pi].kid[k] >= 0) dx_stop_inst(w, w->pool[pi].kid[k]);
    }
}
static u32 dx_count_inst(DxWork* w, s16 ii, u32* live)
{
    DxInst* e = &w->inst[ii];
    u32 n = 1;
    s16 pi, o;
    for (pi = e->first_p; pi >= 0; pi = w->pool[pi].next) {
        u32 k;
        (*live)++;
        for (k = 0; k < w->pool[pi].nkid; k++) if (w->pool[pi].kid[k] >= 0) n += dx_count_inst(w, w->pool[pi].kid[k], live);
    }
    for (o = e->orphans; o >= 0; o = w->inst[o].next) n += dx_count_inst(w, o, live);
    return n;
}

/* What hangs on the lens lives in the lens's space. In the source its particles stay before the lens even where their emitter lets go of
 * them (follow 1, 2): Glare's two bars of shadow lie 16 cm before the lens for 140 ticks while the script's lens goes a metre forward;
 * Retaliate's frame, let out once at 92, lasts to 292 over three cuts. Here they were born into the world, and a lens on its way back
 * from a blow left the crystals of Ice Punch behind it. So the places they were born with go along with the lens, step by step. */
static void dx_along_inst(DxWork* w, s16 ii, f32 by[3][4])
{
    DxInst* e = &w->inst[ii];
    s16 pi, o;
    u32 k;
    dx_mul(by, e->pm, e->pm);
    if (e->orphan) dx_mul(by, e->om, e->om);
    for (pi = e->first_p; pi >= 0; pi = w->pool[pi].next) {
        DxP* p = &w->pool[pi];
        if (p->has_bm) dx_mul(by, p->bm, p->bm);
        if (p->strip) {                                   /* (its ribbon: the places it has come by) */
            const DxrStrip* l = &w->strip[p->strip - 1];
            u32 b;
            for (k = 0; k < 8; k++) if (l->blk[k] >= 0) for (b = 0; b < DXR_PER; b++) {
                DxrPoint* q = &w->point[l->blk[k] * DXR_PER + b];
                dx_xform(by, q->p, q->p);
                dx_xdir(by, q->a, q->a);
            }
        }
        for (k = 0; k < p->nkid; k++) if (p->kid[k] >= 0) dx_along_inst(w, p->kid[k], by);
    }
    for (o = e->orphans; o >= 0; o = w->inst[o].next) dx_along_inst(w, o, by);
}
static u32 dx_lens_way(DxRun* run, f32 was[3][4], f32 by[3][4])   /* from where it stood at the last step to where it stands now; 0: it stands still */
{
    u32 i, j, k, moved = 0;
    for (i = 0; i < 3; i++) for (j = 0; j < 4; j++) {
        if (run->step[i][j] != was[i][j]) moved = 1;
        by[i][j] = 0.0f;
        for (k = 0; k < 3; k++) by[i][j] += run->step[k][i] * (j < 3 ? was[k][j] : was[k][3] - run->step[k][3]);
    }
    return moved;
}

/* ---- placement (scene.Placement, with XD's trainer, giant and target: host/gen8_dmxfx.inc fills the stage) ---- */
static const f32 dx_frac[9] = { 0.0f, 0.45f, 0.7f, 0.25f, 0.9f, 0.5f, 0.5f, 0.5f, 0.5f };   /* Origin Waist upper lower Head */
#define DX_GIANT_FROM 450
#define DX_BALL_R 3.8f
#define DX_GIANT_BALL_R 40.0f
static f32 dx_ball_scale(s32 f)
{
    f32 g = DX_GIANT_BALL_R / DX_BALL_R;
    if (f <= 245) return 1.0f;
    if (f >= 280) return g;
    return 1.0f + (g - 1.0f) * (f32)(f - 245) / 35.0f;
}
/* a point given in the stage's axes (Sword units) about an origin, in XD's world */
static void dx_stage_point(u8* st, u32 ow, f32 unit, const f32* v, f32* out)
{
    u32 k;
    for (k = 0; k < 3; k++)
        out[k] = SF(st, ow + k) + unit * (SF(st, DX_W_EX + k) * v[0] + SF(st, DX_W_EY + k) * v[1] + SF(st, DX_W_EZ + k) * v[2]);
}
extern u32 colo_move_turned(void);                          /* (host/move_doubles.inc) */
extern f32 colo_move_user_front(u32 axis);
typedef struct { f32 p[3]; f32 ax[3][3]; f32 unit, extra; u8 cam, kind; } DxPose;   /* ax[world][local x y z] */
static void dx_axes_stage(u8* st, DxPose* o)
{
    u32 k;
    for (k = 0; k < 3; k++) { o->ax[k][0] = SF(st, DX_W_EX + k); o->ax[k][1] = SF(st, DX_W_EY + k); o->ax[k][2] = SF(st, DX_W_EZ + k); }
}
/* a move's who frame (scene.who_frame): 0 the user (its feet, z toward the target), 1 the target (z toward the user) */
static void dx_who(u8* st, u32 who, f32* o, f32 ax[3][3], f32* h)
{
    f32 ez[3], ey[3] = { 0.0f, 1.0f, 0.0f }, ex[3];
    u32 k;
    for (k = 0; k < 3; k++) {
        o[k] = who ? SF(st, DX_W_TFEET + k) : SF(st, DX_W_FEET + k);
        ez[k] = who ? SF(st, DX_W_TEZ + k) : SF(st, DX_W_EZ + k);
    }
    if (!who && dx_exact && colo_move_turned()) for (k = 0; k < 3; k++) ez[k] = colo_move_user_front(k);     /* (a double battle: turned to the middle of the others) */
    dx_cross(ey, ez, ex);
    for (k = 0; k < 3; k++) { ax[k][0] = ex[k]; ax[k][1] = ey[k]; ax[k][2] = ez[k]; }
    *h = who ? SF(st, DX_W_THEIGHT) : SF(st, DX_W_HNOW);
}
/* (scene.POINT_H: a move's point ids as fractions of the who's height) */
static f32 dx_point_h(u32 pt)
{
    if (pt == 0 || pt == 15 || pt == 32) return 0.0f;
    if (pt == 6) return 0.7f;
    if (pt == 8) return 0.9f;
    return 0.5f;
}
/* (the move models: dmxmodel.inc, included before the drawing) */
static u32 dm_cur_ri;   /* (the run whose sets are placed now: dx_run_step) */
static s32 dm_group_pose(u32 ri, u32 group, s32 f, DxPose* o);
static u32 dm_sets_in_target_units(u32 ri);
static u32 dm_busy(u32 ri, s32 f);
static s32 dm_fade_left(u32 ri, s32 f);
/* The placements' tracks are 0x1C bytes apart ('>hhBBBBfffhBBB3x'); read
   0x20 apart, every set's second and later tracks (its glides: Chi Strike's falling hand, One Blow's fist, the
   rising roots..) are 4, 8, 12.. bytes off. The host sets DX_W_HDR bit 27 for moves and returns only (the
   entrance, mode 1, keeps the reading it was made with). */
static u32 dx_trk_stride = 0x20;
/* (DX_W_HDR bit 26, moves only) a ground place's offset in the smaller of its unit and the field's
   (the user-target distance / Sword's 1,400; gmm_uf in gen8_dmxfx.inc); the effect's size keeps its unit */
static u32 dx_field_unit = 0;
/* How a run is read, before its steps and again before its drawing (there are two runs, and the last one drawn need not be
 * the next one stepped). A file with the scripts' own commands has its tracks 0x1C bytes apart whatever its key is. */
static void dx_run_modes(u8* st)
{
    const u32 hdr = SW(st, DX_W_HDR), own = dx_scripted(st);
    dx_exact = colo_fx_layer_on() && (own || dx_is_move(st));
    dx_trk_stride = own || ((hdr >> 27) & 1) ? 0x1C : 0x20;
    dx_field_unit = (hdr >> 26) & 1;
}
/* How many of our units a centimetre of the script is, at the user or at its target, in a Max Move or a return. The host
 * says it (a giant: our height of one / Sword's; a Pokemon of normal size: we are true to size); until it does, a target
 * of normal size counts by its height / 120, as before. */
static f32 dx_unit_of(u8* st, u32 who)
{
    const f32 h = SF(st, DX_W_THEIGHT);
    if (!who) return SF(st, DX_W_UG);
    if (SF(st, DX_W_TUNIT) > 0.0f) return SF(st, DX_W_TUNIT);
    return SW(st, DX_W_TSIZE) != 62 && h > 0.0f ? h / 120.0f : SF(st, DX_W_UG);
}
/* one track state's place at frame f (scene.Placement.state_pos, with XD's trainer, giant and target) */
static u32 dx_prefix(const u8* r, const char* prefix);
/* What the scripts hang to the side of the picture stands at a share of the half width of one of 16:9. In ours, which is narrower,
 * it keeps that share: the speech bubbles of Confide and Parting Shot hung half outside. Near the middle nothing moves (the two
 * eyes of Spectral Thief keep their distance). x, z: the script's centimetres to the side and ahead. */
static f32 dx_smooth(f32 t);
static f32 dx_beside(const DxRun* run, f32 x, f32 z)
{
    const f32 tall = run->edge[1] * (run->lens > 0.0f ? run->lens : 1.0f), narrow = run->edge[1] > 0.0f ? run->edge[0] / run->edge[1] * (9.0f / 16.0f) : 0.0f;
    if (!(z > 0.0f) || !(tall > 0.0f) || narrow < 0.4f || narrow >= 1.0f) return x;
    return x * (1.0f - (1.0f - narrow) * dx_smooth((dx_abs(x) / (z * tall * (16.0f / 9.0f)) - 0.25f) * 4.0f));
}
static void dx_state_pos(DxRun* run, u8* st, u8* tr, s32 f, DxPose* o, const u8* set)
{
    u32 kind = U8(tr, 4), node = U8(tr, 5), k;
    f32 off[3], ut = SF(st, DX_W_UT), ug = SF(st, DX_W_UG);
    s32 mode = (s32)SW(st, DX_W_MODE);
    for (k = 0; k < 3; k++) off[k] = F32(tr, 8 + 4 * k);
    /* These C115 tracks have zero camera depth. The three Room floors
     * share the origin of their walls. The two attacks place a ground ring
     * below the hit. A floor through the lens cuts the actor in two. */
    u32 floor = mode == 3 && kind == 8 && off[2] == 0.0f &&
        (dx_prefix(set, "ew433_planes_floor") || dx_prefix(set, "ew472_planes_floor") ||
         dx_prefix(set, "ew478_planes_floor") || dx_prefix(set, "ew720_shock") ||
         dx_prefix(set, "ew781_last_field"));
    if (floor) kind = 5;
    o->extra = 1.0f; o->cam = 0; o->kind = (u8)kind;
    dx_axes_stage(st, o);
    if (mode == 3 && kind == 8 && off[2] == 0.0f && dx_prefix(set, "ew756_Court")) {
        /* Court Change's mirrored groups straddle the field. A
         * zero-depth camera anchor places one behind the lens. */
        const f32 center[3] = { 0.0f, 3.0f * off[1], 700.0f };
        dx_stage_point(st, DX_W_FEET, ug, center, o->p);
        o->unit = ug;
        return;
    }
    if (kind == 8) {   /* the camera's space: x right, y up, z ahead; its axes right, up, back */
        off[0] = dx_beside(run, off[0], off[2]);
        for (k = 0; k < 3; k++) {
            o->p[k] = run->campos[k] + ug * (run->camright[k] * off[0] + run->camup[k] * off[1] + run->camfwd[k] * off[2]);
            o->ax[k][0] = run->camright[k]; o->ax[k][1] = run->camup[k]; o->ax[k][2] = -run->camfwd[k];
        }
        if (mode == 1 && f < DX_GIANT_FROM) {
            for (k = 0; k < 3; k++)
                o->p[k] = run->campos[k] + ut * (run->camright[k] * off[0] + run->camup[k] * off[1] + run->camfwd[k] * off[2]);
            o->unit = ut;
        } else o->unit = ug;
        o->cam = 1;
        return;
    }
    if (mode == 3) {   /* a move: the who's frame (user or target), its point or node */
        u32 who = (floor || U8(tr, 6) == 1) ? 1 : 0;
        f32 org[3], h, fr;
        if ((kind == 9 || kind == 6) && dm_group_pose(dm_cur_ri, (u32)(s32)S16(tr, 0x14), f, o)) {   /* (a move model's object) */
            const u32 own = dx_max_script(st);      /* (its size there is its object's, plain centimetres) */
            if (own || (dx_exact && dx_scripted(st))) ug = o->unit;     /* (an ordinary move: whose measure, dm_group_pose has said) */
            for (k = 0; k < 3; k++) o->p[k] += ug * (o->ax[k][0] * off[0] + o->ax[k][1] * off[1] + o->ax[k][2] * off[2]);
            o->unit = ug;
            if (!own && U8(tr, 0x16) && SW(st, DX_W_TSIZE) == 62) o->extra = 1500.0f / 120.0f;
            return;
        }
        if (kind == 6) { who = 1; fr = 0.0f; }          /* (another set's place: a guess, the target's ground) */
        else if (kind == 9) { who = 1; fr = 0.5f; }     /* (a joint of a move's model: a guess, the target's middle) */
        else if (kind == 1 || kind == 4 || kind == 3) fr = dx_frac[node < 9 ? node : 1];
        else fr = dx_point_h(U8(tr, 7));
        dx_who(st, who, org, o->ax, &h);
        {   /* (a normal-size target's sets in its own Sword units, its height / 120, as Sword's shots and the
             * move models; COLO_GMAXMOVES_UNIT=1 or 2 keeps the giant's unit) */
            if (who == 1 && dm_sets_in_target_units(dm_cur_ri) && SW(st, DX_W_TSIZE) != 62 && h > 0.0f) ug = h / 120.0f;
            if (who == 1 && SF(st, DX_W_TUNIT) > 0.0f) ug = SF(st, DX_W_TUNIT);     /* (a Max Move: also at a giant) */
        }
        /* These opening plumes have ground offsets but belong to
         * the caster. Match the caster's bounded unit in either size
         * pairing, preserving the receiver's wind, boost and hit. */
        if (!who && kind == 5 &&
            ((dx_prefix(set, "ew0913_roar") && !set[11]) ||
             (dx_prefix(set, "ew0913_aura") && !set[11]) ||
             (dx_prefix(set, "ew810_injection") && !set[15]))) {
            extern f32 colo_move_actor_set(u32,u32,u32,f32);
            ug=colo_move_actor_set(dm_cur_ri,0,3,ug);
        }
        if (kind == 1 || kind == 3 || kind == 4) {
            extern f32 colo_move_actor_set(u32,u32,u32,f32);
            ug=colo_move_actor_set(dm_cur_ri,who,3,ug);
            for(k=0;k<3;k++)org[k]+=colo_move_actor_set(dm_cur_ri,who,k,0.f);
        } else if(kind==5 && U8(tr,7)<15 && (U8(tr,7)>0 || (who==1 && S16(tr,0)>=252 && S16(tr,0)<=310))) {
            extern f32 colo_move_point_offset(u32,u32,u32,u32);
            for(k=0;k<3;k++)org[k]+=colo_move_point_offset(dm_cur_ri,who,U8(tr,7),k);
        }
        {
            f32 up = ug;
            if (dx_field_unit && kind == 5) {
                f32 d[3], uf;
                for (k = 0; k < 3; k++) d[k] = SF(st, DX_W_FEET + k) - SF(st, DX_W_TFEET + k);
                d[1] = 0.0f; uf = dx_len(d) / 1400.0f;
                if (uf > 0.0f && uf < up) up = uf;
            }
            for (k = 0; k < 3; k++)
                o->p[k] = org[k] + o->ax[k][1] * h * fr + up * (o->ax[k][0] * off[0] + o->ax[k][1] * off[1] + o->ax[k][2] * off[2]);
            /* Axe Kick. The -220 cm drop at contact cancels the foot's
             * +2.2 m local lift at the set scale of 100. Match the mesh
             * unit on Y only. Keep horizontal travel in field units. */
            if (kind == 5 && who && U8(tr, 7) == 8 && dx_prefix(set, "ew0853_foot") && !set[11])
                o->p[1] += (ug - up) * off[1];
        }
        o->unit = ug;
        /* The two family forms span 5.68 and 6.45 units across a 1.94-unit joint height.
         * Enlarge the shield itself. Keep the original forward offset and camera scale. */
        if (!who) {
            extern int colo_dmxfx_family_shield(u32 run);
            if (colo_dmxfx_family_shield(dm_cur_ri)) {
                o->unit *= 1.96f;
                for (k = 0; k < 3; ++k)
                    o->p[k] += h * (0.25f * o->ax[k][1] - 0.13f * o->ax[k][0]);
            }
        }
        /* (a giant who's effects x 1500 / 120: the user always, the target when a giant) */
        if (U8(tr, 0x16) && (who == 0 || SW(st, DX_W_TSIZE) == 62))
            o->extra = 1500.0f / 120.0f * (who && SF(st, DX_W_TUNIT) > 0.0f ? SF(st, DX_W_UG) / SF(st, DX_W_TUNIT) : 1.0f);
        return;
    }
    if ((kind == 3 || kind == 4) && (node == 5 || node == 6)) {   /* the trainer's right hand, the ball in it */
        f32 hand[3] = { -35.0f, 105.0f, 15.0f };
        for (k = 0; k < 3; k++) hand[k] += off[k];
        dx_stage_point(st, DX_W_OT, ut, hand, o->p);
        o->unit = ut;
        return;
    }
    if (kind == 1 || kind == 4) {   /* a node of the Pokemon (the ball's while it is held; the giant's once thrown) */
        if (mode == 1 && f >= 200 && f < DX_GIANT_FROM && node >= 1 && node <= 3) {
            f32 b[3] = { -35.0f, 105.0f + DX_BALL_R * dx_ball_scale(f), 15.0f };
            for (k = 0; k < 3; k++) b[k] += off[k];
            dx_stage_point(st, DX_W_OT, ut, b, o->p);
            o->unit = ut; o->extra = U8(tr, 0x16) ? dx_ball_scale(f) : 1.0f;
            return;
        }
        {
            f32 h = SF(st, DX_W_HNOW), unit = (mode == 1 && f < DX_GIANT_FROM) ? ut : ug;
            for (k = 0; k < 3; k++) o->p[k] = SF(st, DX_W_FEET + k) + SF(st, DX_W_EY + k) * h * dx_frac[node < 9 ? node : 1];
            for (k = 0; k < 3; k++)
                o->p[k] += unit * (SF(st, DX_W_EX + k) * off[0] + SF(st, DX_W_EY + k) * off[1] + SF(st, DX_W_EZ + k) * off[2]);
            o->unit = unit;
            /* the growing giant's nodes take its size (its height over a normal Pokemon's, 120) */
            if (U8(tr, 0x16) && (node == 2 || node == 3) && mode == 1 && f >= DX_GIANT_FROM && ug > 0.0f) o->extra = h / (120.0f * ug);
            /* (a return's giant bones x 120, a guess) */
            if (U8(tr, 0x16) && (node == 2 || node == 3) && mode == 2) o->extra = 120.0f;
            return;
        }
    }
    /* the ground under the Pokemon (entrance, returns) */
    {
        f32 unit = mode == 1 && f < DX_GIANT_FROM ? ut : ug;
        for (k = 0; k < 3; k++)
            o->p[k] = SF(st, DX_W_FEET + k) + unit * (SF(st, DX_W_EX + k) * off[0] + SF(st, DX_W_EY + k) * off[1] + SF(st, DX_W_EZ + k) * off[2]);
        o->unit = unit;
    }
}
#include "dmxplaces.inc"
#include "dmxtrail.inc"
/* the set's matrix at frame f: its track, its scale ramps, its turn */
static void dx_set_matrix(DxRun* run, u8* st, u8* pbase, u8* ent, DxSet* s, s32 f, f32 m[3][4])
{
    u32 nt = U8(ent, 0x38), ns = U8(ent, 0x39), i, k, have = 0;
    u8* tracks = pbase + U32(ent, 0x3C);
    u8* scales = pbase + U32(ent, 0x40);
    f32 sc[3] = { 1.0f, 1.0f, 1.0f }, rot[3], R[3][3];
    u32 tsize = SW(st, DX_W_TSIZE);
    const u32 script = dxq_on(st);      /* (its commands are the script's own: dmxplaces.inc) */
    /* Grass Knot: its four bursts stand at 80 to 160 per cent of the way to the point that a blow strikes, so they climbed through the body and
     * ended over the head behind it. The script's target falls over that knot; ours only leans back, and nobody saw what had tripped it. They
     * stay at its feet. */
    const u32 knot = script && tsize != 62 && dx_prefix(ent, "ew447_df_hit");
    u32 own = 0, whose = 2, who;         /* (whose point its last place was: 0 the user's, 1 the target's, 2 nobody's) */
    f32 far = 1.0f, flat = 1.0f;
    f32 road[3], at = 0.0f, lies = 0.0f; /* (dmxtrail.inc) the way between the two, and where on the script's its places lie */
    const f32 lane_cm = script && colo_move_trails() ? dxt_lane(st, road) : 0.0f;
    DxPose cur, nw;
    s->along = s->slim = 0.0f;
    s->more[0] = s->more[1] = s->more[2] = 0.0f; s->stays = 0;
    cur.unit = SF(st, DX_W_UG); cur.extra = 1.0f; cur.cam = 0; cur.kind = 5;
    cur.p[0] = cur.p[1] = cur.p[2] = 0.0f;
    dx_axes_stage(st, &cur);
    for (i = 0; i < nt; i++) {
        u8* tr = tracks + dx_trk_stride * i;
        s32 a = S16(tr, 0), b = S16(tr, 2), till = f;
        if (U8(tr, 0x18) && U8(tr, 0x18) != tsize) continue;
        if (a > f && have) break;
        if (script) {   /* let go later on (c110's -1): from that tick on it stays, until the next command */
            if (U8(tr, 4) == 2) continue;
            for (k = i + 1; k < nt; k++) {
                u8* q = tracks + dx_trk_stride * k;
                if (U8(q, 4) != 2 || (U8(q, 0x18) && U8(q, 0x18) != tsize)) continue;
                if (S16(q, 0) < till) till = S16(q, 0);
                break;
            }
        }
        if (U8(tr, 4) == 2) {   /* release: it stays where it is (most likely) */
            if (!s->frozen && a <= f && have) { s->frozen = 1; s->fpos[0] = cur.p[0]; s->fpos[1] = cur.p[1]; s->fpos[2] = cur.p[2]; }
            continue;
        }
        who = U8(tr, 4) != 5 ? 2 : U8(tr, 6) == 1;
        if (script) dxq_pos(run, st, tr, f, till, &nw, ent);
        else dx_state_pos(run, st, tr, f, &nw, ent);
        if (script && have && nw.kind == 5 && (U8(tr, 5) & 0x87) > 0x80) {
            /* a command that sets not all axes: on the others it stays where it was (the ring of Shadow Claw is on the floor) */
            f32 d[3];
            u32 c;
            for (k = 0; k < 3; k++) d[k] = nw.p[k] - cur.p[k];
            for (c = 0; c < 3; c++) if (U8(tr, 5) >> c & 1) {
                f32 too = nw.ax[0][c] * d[0] + nw.ax[1][c] * d[1] + nw.ax[2][c] * d[2] - nw.unit * F32(tr, 8 + 4 * c);
                for (k = 0; k < 3; k++) nw.p[k] -= nw.ax[k][c] * too;
            }
        }
        if (knot) {
            f32 org[3], ax[3][3], h, up = 0.0f;
            dx_who(st, 1, org, ax, &h);
            for (k = 0; k < 3; k++) up += (nw.p[k] - org[k]) * ax[k][1];
            for (k = 0; k < 3; k++) nw.p[k] += ax[k][1] * (0.2f * h - up);
        }
        if (lane_cm > 0.0f) lies = dxt_at(st, tr, &nw, at, have, lane_cm);
        if (script && have && U8(tr, 0x17)) {       /* (eased, and only so much of the way: Gyro Ball's half) */
            f32 t = dxq_share(a, b, till, U8(tr, 0x1A));
            if (U8(tr, 0x1B)) t *= 0.01f * (f32)U8(tr, 0x1B);
            if (knot && t > 1.0f) t = 1.0f;
            if (lane_cm > 0.0f) lies = dxt_glide(s, ent, tr, &cur, &nw, road, at, lies, f, till);
            for (k = 0; k < 3; k++) nw.p[k] = cur.p[k] + (nw.p[k] - cur.p[k]) * t;
            if ((cur.kind == 9 || whose + who == 1 || dx_prefix(ent, "ew073_df_main")) && dx_is_move(st)) nw.unit = cur.unit + (nw.unit - cur.unit) * dx_clamp01(t);      /* (from the user, or a thing at it, to the target: it takes that one's measure on the way) */
            if (cur.extra < 1.0f || nw.extra < 1.0f) nw.extra = cur.extra + (nw.extra - cur.extra) * t;     /* (what comes down from the sky grows back: dxq_pos) */
        } else if (have && U8(tr, 0x17) && b > a && f < b) {
            f32 t = (f32)(f - a) / (f32)(b - a);
            for (k = 0; k < 3; k++) nw.p[k] = cur.p[k] * (1.0f - t) + nw.p[k] * t;
        } else s->more[0] = s->more[1] = s->more[2] = 0.0f;
        cur = nw; at = lies;
        have = 1; whose = who;
    }
    if (script && have) dxq_sky(st, tracks, nt, tsize, &cur);
    if (script && have && cur.extra < 1.0f) { cur.unit *= cur.extra; cur.extra = 1.0f; }     /* (its fades and its forces go by the size it is drawn in) */
    /* Power Trick's two c99 tracks coincide at the feet. DMPL lacks
     * their mirrored c118 sweeps and shared lift. Offset the two orbs
     * after the glide so they rejoin the body flash on the last beat. */
    if (!script && have && cur.kind == 5 && SW(st, DX_W_MODE) == 3 && dx_prefix(ent, "ew379_bullet_")) {
        const f32 phase = f < 90 ? 0.25f * dx_clamp01((f - 60) / 30.0f)
                                 : 0.25f + 0.75f * dx_clamp01((f - 90) / 55.0f);
        const f32 side = (U16(ent, 0x3A) == 8 ? 80.0f : -80.0f) * dx_sin(DX_TAU * phase);
        const f32 rise = 100.0f * dx_sin(0.5f * DX_TAU * dx_clamp01((f - 90) / 39.0f));
        for (k = 0; k < 3; ++k) cur.p[k] += cur.ax[k][0] * cur.unit * side;
        cur.p[1] += 0.5f * SF(st, DX_W_HNOW) + cur.unit * rise;
    }
    if (s->frozen) { cur.p[0] = s->fpos[0]; cur.p[1] = s->fpos[1]; cur.p[2] = s->fpos[2]; }
    for (i = 0; i < ns; i++) {
        u8* x = scales + 0x14 * i;
        s32 a = S16(x, 0), b = S16(x, 2);
        if (U8(x, 0x10) && U8(x, 0x10) != tsize) continue;
        if (U8(x, 0x12)) {       /* (above 1: from that tick on, over 40 ticks, while the view goes from the user to the target) */
            own = U8(x, 0x12);
            if (own > 1) { far = dx_clamp01((f - (s32)own) / 40.0f); far = far * far * (3.0f - 2.0f * far); }
        }
        if (f >= b) { for (k = 0; k < 3; k++) sc[k] = F32(x, 4 + 4 * k); }
        else if (f >= a) {
            f32 t = (f32)(f - a) / (f32)(b - a > 1 ? b - a : 1);
            if (script) t = dxq_share(a, b, f, U8(x, 0x11));
            for (k = 0; k < 3; k++) sc[k] = sc[k] * (1.0f - t) + F32(x, 4 + 4 * k) * t;
        }
    }
    /* Teatime. The 24.64-unit pot and 18.61-unit cup use the
     * same mesh units. The pot's second c104 key is a percentage.
     * Preserve the 0.01 start and 18..36 ramp to a 2.5 multiplier. */
    if (!script && SW(st, DX_W_MODE) == 3 && ns == 2 && dx_prefix(ent, "ew752_pot") &&
        !ent[9] && F32(scales, 0x18) == 250.0f) {
        for (k = 0; k < 3; ++k)
            sc[k] = 0.01f + (sc[k] - 0.01f) * (2.49f / 249.99f);
    }
    for (k = 0; k < 3; k++) rot[k] = F32(ent, 0x44 + 4 * k) * 0.017453293f;
    if (script) {
        u8* lists = dxq_lists(st, pbase, s->entry);
        if (lists) {
            dxq_turns(lists, tsize, f, rot);
            if (have && !s->frozen) {
                dx_turned(rot, R);
                dxq_arcs(lists, tsize, f, &cur, R);
                dxq_aims(st, lists, tsize, f, s, &cur, rot);
            }
        }
        s->horn = 0;
        if (have && !s->frozen && nt && dx_is_move(st)) dxq_horned(st, ent, tracks, f, s, &cur, rot, sc);
    }
    if (SW(st, DX_W_MODE) == 3 && cur.kind == 8 && dx_prefix(ent, "ew756_Court")) {
        /* Both c104 scales in the selected branch are 3. Group 1's
         * scale precedes its first placement. Resolve that early key
         * and apply the paired c108 half-turn missing from DMPL. */
        sc[0] = sc[1] = sc[2] = 3.0f;
        if (!ent[11] || (ent[11] == '_' && ent[12] == 'B' && !ent[13])) {
            const f32 t = dx_clamp01(((f32)f - 105.0f) / 55.0f);
            rot[1] += 0.5f * DX_TAU * t * t * (3.0f - 2.0f * t);
        }
    }
    /* Scarlet and Z-A only, as marked by their converter in the DMPL group.
     * The local mesh points along +Z after its own rotation. An ordinary
     * effect's width follows the target's size. Its length must follow the
     * actual 3-D separation between the muzzle and the impact point. */
    if (SW(st, DX_W_MODE) == 3 && nt && (U8(tracks, 4) == 5 || U8(tracks, 4) == 1) && (U16(ent, 0x3A) & 0xC000u) == 0x4000u) {
        u8* key = (u8*)SW(st, DX_W_PLACE);
        if (key && key[0]=='m' && key[1]=='o' && key[2]=='v' && key[3]=='e' && key[4]=='-') {
            u32 tag = U16(ent, 0x3A) & 0xF000u;
            if (tag == 0x4000u || tag == 0x5000u) {
                const u32 tail = tag == 0x5000u;
                f32 p[3], h, basis[3][3], z[3], x[3], y[3], up[3] = {0.0f, 1.0f, 0.0f};
                f32 len, unit = cur.unit * cur.extra;
                dx_who(st, tail ? 0 : 1, p, basis, &h);
                p[1] += h * (tail ? 0.70f : 0.50f);
                for (k = 0; k < 3; ++k) z[k] = tail ? cur.p[k] - p[k] : p[k] - cur.p[k];
                len = dx_len(z);
                if (len > 1.e-5f && unit > 1.e-7f) {
                    dx_unit(z);
                    if (dx_abs(z[1]) > 0.999f) { up[0] = 1.0f; up[1] = 0.0f; }
                    dx_cross(up, z, x); dx_unit(x);
                    dx_cross(z, x, y);
                    for (k = 0; k < 3; ++k) { cur.ax[k][0] = x[k]; cur.ax[k][1] = y[k]; cur.ax[k][2] = z[k]; }
                    sc[2] *= len / (100.0f * unit);
                    if (dx_exact) {
                        /* Scarlet lengthens the set along its own y ("SetLengthScale"), for a mesh is scaled in its own axes before
                         * it is turned. The converter had put that number on z for the combiner path. Back again; what stands or
                         * flies along the beam is spread over its present length: the game's two stand 6 m apart. */
                        const f32 wide = sc[1];
                        f32 way = sc[2];
                        u32 id = 0, q;
                        for (q = 5; key[q] >= '0' && key[q] <= '9'; ++q) id = id * 10 + key[q] - '0';
                        /* (Blood Moon's script stretches by the distance over 6 m a mesh that is 8.8 m long: it goes on behind the
                         * target. So do the two others of its kind; that rest is as long as the bodies are large, not as our lane) */
                        if (id == 851 || id == 901 || id == 907) {
                            const f32 mesh = id == 851 ? 8.5f : id == 901 ? 8.835f : 8.86f;
                            way = (len / unit + (mesh - 6.0f) * wide) / mesh;
                        }
                        s->along = tail || id == 876 || id == 30906 ? way : wide * len / (600.0f * unit);
                        s->slim = s->along > 1.e-9f ? wide / s->along : 0.0f;
                        sc[1] = id == 30906 ? wide : way;
                        sc[2] = wide;
                    }
                }
            } else if (tag == 0x6000u) {
                /* Twin Beam charge. Rotate both starts by 400 degrees over 39 ticks. */
                rot[1] += 6.98131701f * dx_clamp01((f32)(f - S16(ent, 0x30) - 1) / 39.0f);
            }
        }
    }
    /* What the user looses and what crosses the way to the other one by its own speed: sand, gas, snow, scales (byte 0x12
     * of its scale). In Sword the two stand 440 cm apart, and so far it flies. A set at a body counts by that
     * body's own measure, in which our way is two to four times as long, and it ended half way. So its places are spread along its way,
     * from where it starts to the middle of the other one; no size changes (dxl_frame). Icy Wind and Frost Breath show the user alone
     * first: their breath leaves its mouth as thick as in the source, and its way grows while the view goes over to the target. */
    if (own && script && have && cur.kind == 5 && SW(st, DX_W_MODE) == 3) {
        const f32 lane = colo_move_actor_set(dm_cur_ri, 0, 6, 0.0f), unit = cur.unit * cur.extra;
        f32 from[3], to[3], basis[3][3], z[3], h, gap, fore = 0.0f, src, ours;
        dx_who(st, 0, from, basis, &h);
        dx_who(st, 1, to, basis, &h);
        z[0] = to[0] - from[0]; z[1] = 0.0f; z[2] = to[2] - from[2];
        gap = dx_len(z);
        if (lane > 0.0f && gap > 1.0f && unit > 1.e-7f) {
            dx_unit(z);
            for (k = 0; k < 3; k += 2) fore += (cur.p[k] - from[k]) * z[k];
            src = (gap / lane) * unit - fore; ours = gap - fore;
            if (src > 0.25f * (gap / lane) * unit && ours > src) {
                const f32 much = 1.0f + (ours / src - 1.0f) * far;
                s->along = sc[2] * much; s->slim = 1.0f / much;
            }
        }
    }
    if (!own && script && have && nt && cur.kind == 5 && dx_is_move(st)) {      /* (pins, seeds and snow that fly there by themselves: dmxplaces.inc) */
        const f32 cm = dxq_flies(ent);
        u8* lists = cm > 0.0f ? dxq_lists(st, pbase, s->entry) : 0;
        if (cm > 0.0f) dxq_shoot(S16(tracks, 0), f, cm, lists && U16(lists, 4), sc[2], &cur, s);
    }
    if (script && have && cur.kind == 5 && SW(st, DX_W_MODE) == 3) {      /* (a floor that reaches the other one: broader, not higher) */
        const f32 cm = dxq_floor(ent);
        if (cm > 0.0f) flat = colo_move_set_floor(dm_cur_ri, U8(tracks, 6) == 1, S16(ent, 0x30), S16(ent, 0x32), cm, cur.unit * cur.extra);
    }
    if (script && have && nt && tsize == 62 && cur.kind == 5 && s->on && !s->frozen && dx_is_move(st)) cur.unit *= dxq_dome((u8*)SW(st, DX_W_BLOB), s, ent, tracks, scales, &cur);
    s->unit = cur.unit;
    s->hung = cur.cam;
    s->fore = have && nt && dx_is_move(st) ? dxq_skin(run, tracks, nt, tsize, f, ent, &cur, s->fore) : 0.0f;
    s->round = s->fore > 0.0f ? s->fore * colo_move_set_skin_round() : 0.0f;
    if (script) dx_turned(rot, R); else dx_euler(rot[0], rot[1], rot[2], R);
    {
        u32 a, b;
        for (a = 0; a < 3; a++) {
            for (b = 0; b < 3; b++) {
                f32 v = cur.ax[a][0] * R[0][b] + cur.ax[a][1] * R[1][b] + cur.ax[a][2] * R[2][b];
                m[a][b] = v * (b == 2 && s->along > 0.0f ? s->along : sc[b]) * (b == 1 ? 1.0f : flat) * cur.unit * cur.extra;
            }
            m[a][3] = cur.p[a];
        }
    }
}

/* ---- the run ---- */
static void dx_run_clear(DxWork* w, DxRun* run)
{
    u32 i;
    for (i = 0; i < DX_SETS; i++) {
        DxSet* s = &run->set[i];
        s16 t;
        if (!s->on) continue;
        t = s->tops;
        while (t >= 0) { s16 n = w->inst[t].next; dx_free_inst(w, t); t = n; }
        s->on = 0;
    }
    run->nsets = 0;
}
/* When a set ends. What stands with the user ends in the scripts one to eight ticks after the shot has gone over to the target (the
 * user itself is gone at once): Sword's two shots are 19 to 50 m apart, nobody sees it there. Our two stand nearer, and the rest of
 * a flood lay before the lens for those ticks (Max Ooze at a small target): here it ends with the shot. */
static s32 dx_set_end(u8* st, u8* pbase, u8* ent)
{
    const s32 end = S16(ent, 0x32), cut = (s32)SW(st, DX_W_CUT);
    if (dx_exact && SW(st, DX_W_MODE) == 3 && cut > 0 && end > cut && end <= cut + 8 && S16(ent, 0x30) < cut && U8(ent, 0x38)) {
        u8* t = pbase + U32(ent, 0x3C);
        if (U8(t, 4) == 5 && U8(t, 6) == 0) return cut - 2;     /* (the picture goes over a step before, and what is drawn was stepped before that) */
    }
    return end;
}
static u8 dx_started[DX_STAGES];
extern void colo_move_for(u32 run, s32 entry);              /* (host/move_doubles.inc) */
static void dxl_start(u32 ri);
static f32 dx_len3(f32 a, f32 b, f32 c) { f32 v[3]; v[0] = a; v[1] = b; v[2] = c; return dx_len(v); }
extern u32 colo_dynamax_goes_home(u32 run, s32 from);       /* (host/max_points.inc) */
extern u32 colo_dynamax_aura_past(u32 part);   /* host/gen8_dmxaura.inc */
static void dx_run_step(DxWork* w, u32 ri)
{
    DxRun* run = &w->run[ri];
    u8* st = dx_stage(ri);
    u8* blob = (u8*)SW(st, DX_W_BLOB);
    u8* place = (u8*)SW(st, DX_W_PLACE);
    u8* pbase = (u8*)SW(st, DX_W_PLACE_BASE);
    u32 n = U32(place, 0x20), i, live = 0, insts = 0, any = 0;
    s32 f = run->frame;
    /* The upper half of DX_W_ON is the tick after the last that this run has (0: all of them; host/move_blows.inc: a part of a script whose
     * picture stays). From there on nothing starts or ends any more, what lives lives out, and the frame stands. */
    const s32 none = (s32)(SW(st, DX_W_ON) >> 16);
    const u32 waits = none && f >= none;
    u8* ents = pbase + U32(place, 0x24);
    u32 tsize = SW(st, DX_W_TSIZE);
    u32 best = 0xFFFF, best_n = 0;
    f32 best_p[3] = { 0.0f, 0.0f, 0.0f }, best_s = 0.0f;
    f32 stood[3][4], along[3][4], home[3][4];
    u32 went, goes = 0;
    { u32 a, b; for (a = 0; a < 3; a++) for (b = 0; b < 4; b++) { stood[a][b] = run->step[a][b]; run->step[a][b] = run->view[a][b]; } }
    went = dx_exact && f > 0 && run->have_view ? dx_lens_way(run, stood, along) : 0;
    if (dx_exact && SW(st, DX_W_MODE) == 2) {        /* a return: the way its light has gone home since the last step (host/max_points.inc) */
        static f32 at[DX_STAGES][3];
        u32 a, b;
        for (a = 0; a < 3; a++) {
            const f32 now = SF(st, DX_W_FEET + a);
            for (b = 0; b < 3; b++) home[a][b] = a == b ? 1.0f : 0.0f;
            home[a][3] = now - at[ri][a];
            at[ri][a] = now;
            if (home[a][3] != 0.0f && f > 0) goes = 1;
        }
    }
    dm_cur_ri = ri;
    /* start the sets whose frame it is */
    if (waits) f = none - 1;
    for (i = 0; i < n && i < DX_SETS; i++) {
        u8* ent = ents + 0x50 * i;
        DxSet* s = &run->set[i];
        if (waits || s->on || U8(ent, 0x37) == 1 || S16(ent, 0x30) != f) continue;
        if (U8(ent, 0x36) && U8(ent, 0x36) != tsize) continue;
        if (dx_prefix(ent, "eg_cmn_G_Wall")) continue;     /* (a Max Raid's wall: every battle script shows it
             only under the condition 64, a target behind one, and there are no raids here) */
        {
            u32 k, nset = U32(blob, 0x08), ps;
            for (ps = 0; ps < nset; ps++) {
                u8* pse = dx_pset(blob, ps);
                for (k = 0; k < 47 && pse[k] == ent[k] && ent[k]; k++) {}
                if (k < 48 && pse[k] == ent[k]) break;
            }
            if (ps >= nset) continue;
            s->on = 1; s->stopped = 0; s->frozen = 0; s->aimed = s->seen = 0; s->way = 0; s->jet = 0.0f; dxt_now = -1; dxt_near = 0; dxt_fill = 1.0f; s->fore = s->shell[0] = 0.0f; s->entry = (u16)i; s->pset = (u16)ps; s->tops = -1;
            s->rng = SW(st, DX_W_SEED) * 2654435761u + i * 40503u + 1u;
            s->seed = s->rng;
            {
                u8* pse = dx_pset(blob, ps);
                u32 first = U16(pse, 0x30), cnt = U16(pse, 0x32), j;
                s16 last = -1;
                for (j = 0; j < cnt; j++) {
                    s16 e;
                    if (S16(dx_rec(blob, first + j), R_PARENT) != -1) continue;
                    e = dx_new_inst(w, blob, first + j, i, -1, &s->rng);
                    if (e < 0) break;
                    if (last >= 0) w->inst[last].next = e; else s->tops = e;
                    last = e;
                }
                /* Begun so many ticks into the effect (the second last number of the script's command 95: 2 to 255 in the
                 * byte that is 1 for an entry without particles): Rock Slide's stones fall from 84 on and hit at 59, a storm rages
                 * when its shot begins. It is stepped so far here, at its first place, before anybody sees it. (A giant's own: host/gen8_dmxaura.inc) */
                const u32 past = ri >= DX_RUNS ? colo_dynamax_aura_past(U16(ent, 0x3A) & 0xFFF) : U8(ent, 0x37) > 1 ? U8(ent, 0x37) : 0;
                if (past) {
                    f32 m[3][4];
                    s16 t;
                    if (dx_exact) colo_move_for(ri, (s32)i);
                    dx_set_matrix(run, st, pbase, ent, s, f, m);
                    for (j = 0; j < past; j++)
                        for (t = s->tops; t >= 0; t = w->inst[t].next) dx_step_inst(w, run, t, m, blob, first, &s->rng);
                    if (dx_exact) colo_move_for(ri, -1);
                }
            }
            run->started++;
        }
    }
    /* stop, end, step */
    for (i = 0; i < n && i < DX_SETS; i++) {
        u8* ent = ents + 0x50 * i;
        DxSet* s = &run->set[i];
        f32 m[3][4];
        s16 t;
        if (!s->on) continue;
        if (f >= dx_set_end(st, pbase, ent)) {   /* its end: removed */
            t = s->tops;
            while (t >= 0) { s16 nx = w->inst[t].next; dx_free_inst(w, t); t = nx; }
            s->on = 0;
            continue;
        }
        {
            s32 stp = (s32)S16(ent, 0x34);
            if (!s->stopped && (waits || SW(st, DX_W_STOP) || (stp >= 0 && f >= stp))) {
                s->stopped = 1;
                for (t = s->tops; t >= 0; t = w->inst[t].next) dx_stop_inst(w, t);
            }
        }
        if (dx_exact) colo_move_for(ri, (s32)i);     /* (a double battle: whose this set is, if the script plays it at every target) */
        dx_set_matrix(run, st, pbase, ent, s, f, m);
        dxt_now = -1; dxt_near = 0; dxt_fill = 1.0f;
        if (S16(ent, 0x30) != f) dxt_step(w, ri, i, st, blob, s, f, m);  /* (what it has left behind on its way: dmxtrail.inc) */
        { u32 a, b; for (a = 0; a < 3; a++) for (b = 0; b < 4; b++) s->m[a][b] = m[a][b]; }
        if (went && s->hung && S16(ent, 0x30) != f)        /* (one that has begun just now, and what it was stepped ahead, stands with today's lens) */
            for (t = s->tops; t >= 0; t = w->inst[t].next) dx_along_inst(w, t, along);
        if (goes && S16(ent, 0x30) != f && colo_dynamax_goes_home(ri, S16(ent, 0x30)))
            for (t = s->tops; t >= 0; t = w->inst[t].next) dx_along_inst(w, t, home);
        {
            u8* pse = dx_pset(blob, s->pset);
            for (t = s->tops; t >= 0; t = w->inst[t].next) dx_step_inst(w, run, t, m, blob, U16(pse, 0x30), &s->rng);
        }
        {
            u32 before = live;
            for (t = s->tops; t >= 0; t = w->inst[t].next) insts += dx_count_inst(w, t, &live);
            if (live - before >= best_n) {   /* (a test's view: the busiest set) */
                best_n = live - before; best = i;
                for (t = 0; t < 3; t++) best_p[t] = m[t][3];
                best_s = dx_len3(m[0][0], m[1][0], m[2][0]);
            }
        }
        any = 1;
    }
    if (dx_exact) colo_move_for(ri, -1);
    if (!waits) run->frame++;
    if (live > run->peak) run->peak = live;
    SW(st, DX_W_FRAME) = (u32)run->frame;
    SW(st, DX_W_LIVE) = live;
    SW(st, DX_W_PEAK) = run->peak;
    SW(st, DX_W_EMITTERS) = insts;
    SW(st, DX_W_DROPPED) = run->dropped;
    SW(st, DX_W_SETS) = run->started;
    SW(st, DX_W_DBG_SET) = best; SW(st, DX_W_DBG_N) = best_n;
    for (i = 0; i < 3; i++) SF(st, DX_W_DBG_P + i) = best_p[i];
    SF(st, DX_W_DBG_S) = best_s;
    {   /* done: no set left to start, none playing */
        u32 later = 0, last = 1;
        s32 left = 0;
        for (i = 0; i < n && i < DX_SETS; i++) {
            u8* ent = ents + 0x50 * i;
            if (U8(ent, 0x37) != 1 && S16(ent, 0x30) >= run->frame && !(U8(ent, 0x36) && U8(ent, 0x36) != tsize)) later = 1;
            if (run->set[i].on && dx_set_end(st, pbase, ent) - run->frame > left) left = dx_set_end(st, pbase, ent) - run->frame;
        }
        if (ri < DX_RUNS && dm_fade_left(ri, run->frame) > left) left = dm_fade_left(ri, run->frame);   /* (the script's white or black still opens) */
        if (left > 0) any = 1;
        if (left > 1) last = 0;
        SW(st, DX_W_LEFT) = (u32)left;
        SW(st, DX_W_LAST) = last && !later && !(ri < DX_RUNS && dm_busy(ri, run->frame + 1));
        if (!any && !later && !(ri < DX_RUNS && dm_busy(ri, run->frame))) SW(st, DX_W_DONE) = 1;   /* (and no move model to come or alive) */
    }
}

/* the steps of the game's particles (1/60 s each) */
void colo_dmxfx_step(u32 steps)
{
    DxWork* w;
    u32 ri, k;
    u8* st0 = colo_dmxfx_stage();
    if (!st0) return;
    for (ri = 0; ri < DX_STAGES; ri++) if (SW(dx_stage(ri), DX_W_ON) || dx_started[ri]) break;
    if (ri == DX_STAGES) return;
    if (!(w = dx_w())) return;
    for (ri = 0; ri < DX_STAGES; ri++) {
        u8* st = dx_stage(ri);
        DxRun* run = &w->run[ri];
        u32 first = 0;
        if (!SW(st, DX_W_ON)) {
            if (dx_started[ri]) { dx_run_clear(w, run); dx_started[ri] = 0; }
            continue;
        }
        dx_run_modes(st);
        if (!dx_started[ri]) {
            dx_run_clear(w, run);
            run->frame = (s32)(SW(st, DX_W_START) & 0xFFFF);
            first = SW(st, DX_W_START) >> 16 & 1;
            run->peak = run->dropped = run->started = 0;
            run->have_view = 0;
            run->passes = 0;
            SW(st, DX_W_DONE) = SW(st, DX_W_LAST) = SW(st, DX_W_LEFT) = SW(st, DX_W_FREE) = 0;
            dx_started[ri] = 1;
            if (dx_exact) dxl_start(ri);
        }
        if (SW(st, DX_W_DONE)) continue;
        /* (first: camera, bodies and HP count from the tick the move began, and one has gone by when its effects are stepped for the first time: all
         * that is drawn from here lagged a picture behind them, so at every cut one picture had the shot before's effects, sheet and stage
         * colour in the new view: Hydro Pump's jet across its target, Encore's dark arena bright. They catch up at once) */
        for (k = 0; k < steps + first && k < 8; k++) dx_run_step(w, ri);
    }
}

/* ---- drawing (in TEV stages) ---- */
static u8 dx_u8(f32 x) { return (u8)(x <= 0.0f ? 0 : x >= 1.0f ? 255 : (u32)(x * 255.0f + 0.5f)); }

/* fade: the emitter's alpha (em_color0.a, its EA track, its fade in / out on a stop) and the alpha fluctuation. For
 * alpha processes 0 / 1 (a times A0) it is folded into a0, as Sword's. For 2, 3 and 4 A0 is a THRESHOLD the texture's
 * alpha is measured against (2(a + A0 - 1), (a - A0) A1, sat(4 (a - A0)) A1: how Sword thins smoke over its life), so a
 * fade folded into it lowered the threshold: a stopped emitter's smoke turned SOLID while it faded instead of
 * going. There the fade multiplies the process's result (COLO_GMAXMOVES_FADE=0: as before) */
typedef struct { f32 c0[3], a0, c1[3], a1, size[3], fade; } DxLook;
static u32 dx_fade_fix = 1;
/* The eye inside a camera-facing sprite: Sword's shots pass through smoke that its custom programs thin
 * (erosion, soft particles), which the combiner cannot do; a sprite whose middle is nearer the eye than 0.7 of its
 * half-size (it then covers 2.5 times the picture or more) fades out, gone at 0.3. Moves and returns only (the host
 * sets it; COLO_GMAXMOVES_NEARFADE=0 off); polygons (billboard 3, 4) and meshes are left as they are. */
static u32 dx_near_fade = 0;
static f32 dx_tt(u8* r, DxP* p, u32 ci, f32 t)
{
    if (U8(r, R_CURVE_LOOP + ci)) {
        s32 per = S32(r, R_CURVE_PERIOD + 4 * ci);
        if (per < 1) per = 1;
        return dx_fmod1((f32)p->age / (f32)per + p->loopoff[ci]);
    }
    return t;
}
static f32 dx_emitter_alpha(DxInst* e, u8* r)
{
    f32 a = 1.0f;
    if (U8(r, R_FADE_IN_ALPHA) && S32(r, R_FADE_IN_TIME) > 0) { f32 x = (f32)e->time / (f32)S32(r, R_FADE_IN_TIME); a *= x < 1.0f ? x : 1.0f; }
    if (e->stopped && U8(r, R_FADE_ALPHA)) {
        s32 ft = S32(r, R_FADE_TIME);
        f32 x;
        if (ft < 1) ft = 1;
        x = 1.0f - (f32)(e->time - e->stop_time) / (f32)ft;
        a *= x > 0.0f ? x : 0.0f;
    }
    return a;
}
static void dx_look(DxInst* e, u8* r, DxP* p, DxLook* L)
{
    f32 t = (f32)p->age / (f32)(p->life > 0 ? p->life : 1), ec0[4], ec1[4], v[3], ea;
    u32 k, c;
    for (c = 0; c < 2; c++) {
        u32 typ = U8(r, R_COLOR_TYPE + c), n = U8(r, R_N_COLOR_KEYS + c);
        f32* col = c ? L->c1 : L->c0;
        if (typ == 2 && n > 0) dx_curve(r, 2 * c, n, dx_tt(r, p, 2 * c, t), col, 3);
        else if (typ == 3 && n > 0) { f32* kk = (f32*)(r + R_CURVES + 128 * 2 * c) + 4 * (p->pick[c] < n ? p->pick[c] : n - 1); col[0] = kk[0]; col[1] = kk[1]; col[2] = kk[2]; }
        else { col[0] = F32(r, R_COLOR + 16 * c); col[1] = F32(r, R_COLOR + 16 * c + 4); col[2] = F32(r, R_COLOR + 16 * c + 8); }
        typ = U8(r, R_ALPHA_TYPE + c); n = U8(r, R_N_ALPHA_KEYS + c);
        if (typ == 2 && n > 0) { f32 a; dx_curve(r, 2 * c + 1, n, dx_tt(r, p, 2 * c + 1, t), &a, 1); if (c) L->a1 = a; else L->a0 = a; }
        else if (c) L->a1 = F32(r, R_COLOR + 16 + 12); else L->a0 = F32(r, R_COLOR + 12);
    }
    for (k = 0; k < 4; k++) { ec0[k] = F32(r, R_EM_COLOR0 + 4 * k); ec1[k] = F32(r, R_EM_COLOR1 + 4 * k); }
    if (dx_anim(r, EA_C0, e->time, v)) { ec0[0] = v[0]; ec0[1] = v[1]; ec0[2] = v[2]; }
    if (dx_anim(r, EA_C1, e->time, v)) { ec1[0] = v[0]; ec1[1] = v[1]; ec1[2] = v[2]; }
    if (dx_anim(r, EA_A0, e->time, v)) ec0[3] = v[0];
    ea = dx_emitter_alpha(e, r);
    for (k = 0; k < 3; k++) { L->c0[k] *= ec0[k]; L->c1[k] *= ec1[k]; }
    L->fade = ec0[3] * ea;
    L->a1 *= ec1[3];
    for (k = 0; k < 3; k++) L->size[k] = p->size[k];
    if (U8(r, R_N_SCALE_KEYS)) { f32 sc[3]; dx_curve(r, 4, U8(r, R_N_SCALE_KEYS), dx_tt(r, p, 4, t), sc, 3); for (k = 0; k < 3; k++) L->size[k] *= sc[k]; }
    if (dx_anim(r, EA_SL, e->time, v)) {
        for (k = 0; k < 3; k++) { f32 b = F32(r, R_SIZE + 4 * k); L->size[k] *= b != 0.0f ? v[k] / b : v[k]; }
    }
    if (U8(r, R_FADE_IN_SCALE) && S32(r, R_FADE_IN_TIME) > 0) {
        f32 x = (f32)p->age / (f32)S32(r, R_FADE_IN_TIME);
        if (x < 1.0f) for (k = 0; k < 3; k++) L->size[k] *= x;
    }
    if (U8(r, R_FLUC) || U8(r, R_FLUC + 1) || U8(r, R_FLUC + 2)) {
        for (k = 0; k < 2; k++) {
            u32 on = k == 0 ? U8(r, R_FLUC) : (U8(r, R_FLUC + 1) || U8(r, R_FLUC + 2));
            f32 cyc = F32(r, R_FLUC_CYCLE + 4 * k), m;
            if (!on) continue;
            if (cyc < 1e-3f) cyc = 1e-3f;
            m = 1.0f - F32(r, R_FLUC_AMP + 4 * k) * (0.5f - 0.5f * dx_cos(DX_TAU * ((f32)p->age / cyc + p->phase[k])));
            if (k == 0) L->fade *= m;
            else {
                if (U8(r, R_FLUC + 1)) L->size[0] *= m;
                L->size[1] *= m;
            }
        }
    }
}

/* corner uv -> texture uv for slot s: a 2x3 matrix (its order is a guess) */
static void dx_uvm(u8* r, DxP* p, u32 s, f32 out[2][3], f32* rep)
{
    f32* u = (f32*)(r + R_UV + 80 * s);
    f32 age = (f32)p->age, scx, scy, sx, sy, rot, c, sn, dx, dy, cx, cy, ru, rv, fu, fv;
    u32 pt = U8(r, R_PAT_TYPE + s), cell = 0;
    s32 num = S32(r, R_TEX_PAT_NUM + 4 * s), per = S32(r, R_TEX_PAT_PERIOD + 4 * s);
    u8* table = r + R_TEX_PAT_TABLE + 32 * s;
    static const f32 reps[4][2] = { { 1, 1 }, { 2, 1 }, { 1, 2 }, { 2, 2 } };
    f32 a[2][3], b[2][3];
    scx = u[0] + p->uvr[s][0] + u[2] * age;
    scy = u[1] + p->uvr[s][1] + u[3] * age;
    sx = u[6] + p->uvr[s][2] + u[8] * age;
    sy = u[7] + p->uvr[s][3] + u[9] * age;
    rot = u[12] + p->uvr[s][4] + u[13] * age;
    ru = reps[U8(r, R_UV_REPEAT + s) & 3][0]; rv = reps[U8(r, R_UV_REPEAT + s) & 3][1];
    dx = u[16] > 1.0f ? u[16] : 1.0f; dy = u[17] > 1.0f ? u[17] : 1.0f;
    if (per < 1) per = 1;
    if (pt == 1 && num > 0) { s32 i = (s32)((f32)p->age / (f32)(p->life > 0 ? p->life : 1) * (f32)num); cell = table[i < num - 1 ? i : num - 1]; }
    else if (pt == 2 && num > 0) { s32 i = p->age / per; cell = table[i < num - 1 ? i : num - 1]; }
    else if (pt == 3 && num > 0) cell = table[(p->age / per + (U8(r, R_PAT_LOOP_RAND + s) ? p->cell[s] : 0)) % num];
    else if (pt == 4) cell = p->cell[s];
    cx = (f32)(cell % (u32)dx); cy = (f32)((cell / (u32)dx) % (u32)dy);
    fu = (p->flip[s] & 1) ? -1.0f : 1.0f; fv = (p->flip[s] & 2) ? -1.0f : 1.0f;
    rep[0] = ru; rep[1] = rv;
    /* T (flip) -> C (centre) -> S (1/scale) -> R -> Ci (back + scroll) -> D (cell) */
    {
        f32 isx = sx != 0.0f ? 1.0f / sx : 1.0f, isy = sy != 0.0f ? 1.0f / sy : 1.0f;
        c = dx_cos(rot); sn = dx_sin(rot);
        /* x' = fu*x + (fu<0 ? ru : 0) - ru/2 ; y' likewise; then scaled, rotated, moved */
        a[0][0] = fu; a[0][1] = 0.0f; a[0][2] = (fu < 0.0f ? ru : 0.0f) - ru * 0.5f;
        a[1][0] = 0.0f; a[1][1] = fv; a[1][2] = (fv < 0.0f ? rv : 0.0f) - rv * 0.5f;
        b[0][0] = c * isx * a[0][0]; b[0][1] = -sn * isy * a[1][1]; b[0][2] = c * isx * a[0][2] - sn * isy * a[1][2] + ru * 0.5f + scx;
        b[1][0] = sn * isx * a[0][0]; b[1][1] = c * isy * a[1][1]; b[1][2] = sn * isx * a[0][2] + c * isy * a[1][2] + rv * 0.5f - scy;
        out[0][0] = b[0][0] / dx; out[0][1] = b[0][1] / dx; out[0][2] = b[0][2] / dx + cx / dx;
        out[1][0] = b[1][0] / dy; out[1][1] = b[1][1] / dy; out[1][2] = b[1][2] / dy + cy / dy;
    }
}

/* the emitter's GX state: TEV stages for the texture slots, the colour and alpha processes, the blend */
enum { CC_CPREV = 0, CC_APREV = 1, CC_C0 = 2, CC_A0 = 3, CC_C1 = 4, CC_A1 = 5, CC_TEXC = 8, CC_TEXA = 9, CC_RASC = 10,
       CC_RASA = 11, CC_ONE = 12, CC_ZERO = 15, CA_APREV = 0, CA_A0 = 1, CA_A1 = 2, CA_TEXA = 4, CA_RASA = 5, CA_KONST = 6,
       CA_ZERO = 7, TEV_PREV = 0, TEV_REG0 = 1, TEV_REG1 = 2 };
static u32 dx_wrap(u32 w) { return w == 1 ? 1 : w == 2 ? 0 : 2; }   /* Sword 0 mirror 1 repeat 2 clamp 3 mirror once */
static u32 dx_slots(u8* r, u8* blob, u8* tex[3])
{
    u32 s, n = 0;
    for (s = 0; s < 3; s++) {
        s16 ti = S16(r, R_TEX + 2 * s);
        tex[s] = 0;
        if (ti < 0 || (u32)ti >= U32(blob, 0x18)) continue;
        tex[s] = blob + U32(blob, 0x1C) + 0x20 * (u32)ti;
        if (!U32(tex[s], 8)) { tex[s] = 0; continue; }
        n++;
    }
    return n;
}
static void dx_stage_tex(u32 st, u32 s)
{
    GXSetTevOrder(st, s, s, 0xFF);
    GXSetTevDirect(st);
}
static u32 dx_prefix(const u8* r, const char* prefix)
{
    u32 i;
    for (i = 0; i < 32 && prefix[i]; ++i) if (r[i] != (u8)prefix[i]) return 0;
    return 1;
}
#include "dmxshade.inc"
#include "dmxordinary.inc"
static u32 dx_dbg_mode;
static void dx_material(u8* r, u8* blob, u8* tex[3], u32 pass_blend)
{
    DxTexObj obj;
    u32 s, st = 0, first = 3, start, ntg = 0;
    u32 shader = U8(r, R_SHADER_TYPE), cp = U8(r, R_COLOR_PROC), ap = U8(r, R_ALPHA_PROC);
    u32 blend = U8(r, R_BLEND), om = U8(r, R_OUT_MODE);
    for (s = 0; s < 3; s++) {
        if (!tex[s]) continue;
        GXInitTexObj(&obj, (u8*)blob + U32(tex[s], 8), U16(tex[s], 0), U16(tex[s], 2), U8(tex[s], 4),
                     dx_wrap(U8(r, R_WRAP + 2 * s)), dx_wrap(U8(r, R_WRAP + 2 * s + 1)), 0);
        GXInitTexObjLOD(&obj, 1, 1, 0.0f, 0.0f, 0.0f, 0, 0, 0);
        GXLoadTexObj(&obj, s);
        GXSetTexCoordGen2(s, 1, 4 + s, 60, 0, 125);
        if (s + 1 > ntg) ntg = s + 1;
        if (first == 3) first = s;
    }
    dx_style = (dxo_flags & DXO_CLOUD) ? DX_SIMPLE : dx_material_style(r, tex);
    if (dxo_flags & (DXO_ATLAS | DXO_CLOUD)) shader = 0;
    if (dx_style == DX_FEATHER || dx_style == DX_SPARK || (dxo_flags & (DXO_EDGE | DXO_RADIAL | DXO_AURA))) {
        /* Shader 2 skips the distortion source in slot zero. For the
         * ground fade this leaves both visible textures in slots 1,2. */
        u32 slot = (dxo_flags & DXO_AURA) ? 0 : 2;
        u32 offset = dx_style == DX_SPARK || (dxo_flags & DXO_RADIAL) ? DX_MASK_SIZE : 0;
        dx_prepare_mask();
        GXInitTexObj(&obj, dx_page + DX_VERTEX_BYTES * DX_VERTEX_COUNT + offset, 64, 64, 1, 0, 0, 0);
        GXInitTexObjLOD(&obj, 1, 1, 0.0f, 0.0f, 0.0f, 0, 0, 0);
        GXLoadTexObj(&obj, slot);
        GXSetTexCoordGen2(slot, 1, 4 + slot, 60, 0, 125);
        ntg = 3;
    }
    GXSetNumTexGens((u8)ntg);
    if (dx_style == DX_RAMP || dx_style == DX_DEBRIS) { st = dx_ramp_tev(); goto blend_result; }
    if (dx_erosion(dx_style)) { st = dx_erosion_tev(); goto blend_result; }
    if (shader == 1) first = 3;   /* refraction: no colour from the slots (drawn as a multiply) */
    start = first;
    if (shader == 2 && first == 0) start = tex[1] ? 1 : (tex[2] ? 2 : 3);   /* distortion: slot 0 only bends (not done) */
    /* the slots */
    if (start == 3) {
        GXSetTevOrder(st, 0xFF, 0xFF, 0xFF);
        GXSetTevDirect(st);
        GXSetTevSwapMode(st, 0, 0);
        GXSetTevKAlphaSel(st, 0);
        GXSetTevColorIn(st, CC_ZERO, CC_ZERO, CC_ZERO, CC_ONE);
        GXSetTevAlphaIn(st, CA_ZERO, CA_ZERO, CA_ZERO, CA_KONST);
        GXSetTevColorOp(st, 0, 0, 0, 1, TEV_PREV);
        GXSetTevAlphaOp(st, 0, 0, 0, 1, TEV_PREV);
        st++;
    } else {
        u32 began = 0;
        for (s = start; s < 3; s++) {
            u32 cin = U8(r, R_TEX_CIN + s), ain = U8(r, R_TEX_AIN + s), gam = U8(r, R_TEX_GAMMA + s);
            u32 X, Aarg, inv_c = cin == 4, inv_a = ain == 3, swap;
            u32 cb = s ? U8(r, R_TEX_CBLEND + s - 1) : 0, ab = s ? U8(r, R_TEX_ABLEND + s - 1) : 0;
            if (!tex[s]) continue;
            if (s == 1 && (dxo_flags & DXO_CLOUD)) cin = 1;
            if (s == 2 && (dxo_flags & DXO_COLUMN)) ab = 0;
            if (cin > 4) cin = 0;
            if (ain > 3) ain = 0;
            /* the swap table: 0 rgba, 1 (r g b r): alpha from red, 2 (r r r a), 3 (r r r r) */
            swap = (cin == 2 ? 2 : 0) + (ain == 1 ? 1 : 0);
            X = cin == 1 ? CC_ONE : (cin == 3 || cin == 4) ? CC_TEXA : CC_TEXC;
            Aarg = ain == 2 ? CA_KONST : CA_TEXA;
            if (gam && cin == 1) gam = 0;
            if (!began) {
                dx_stage_tex(st, s);
                GXSetTevSwapMode(st, 0, swap);
                GXSetTevKAlphaSel(st, 0);
                if (inv_c) GXSetTevColorIn(st, CC_ONE, CC_ZERO, CC_TEXA, CC_ZERO);
                else if (gam) GXSetTevColorIn(st, X, CC_ONE, X, CC_ZERO);
                else GXSetTevColorIn(st, CC_ZERO, CC_ZERO, CC_ZERO, X);
                if (inv_a) GXSetTevAlphaIn(st, CA_KONST, CA_ZERO, CA_TEXA, CA_ZERO);
                else GXSetTevAlphaIn(st, CA_ZERO, CA_ZERO, CA_ZERO, Aarg);
                GXSetTevColorOp(st, 0, 0, 0, 0, TEV_PREV);
                GXSetTevAlphaOp(st, 0, 0, 0, 0, TEV_PREV);
                st++;
                if (inv_c && gam) {   /* ((1-a) then bent) */
                    GXSetTevOrder(st, 0xFF, 0xFF, 0xFF); GXSetTevDirect(st); GXSetTevSwapMode(st, 0, 0);
                    GXSetTevColorIn(st, CC_CPREV, CC_ONE, CC_CPREV, CC_ZERO);
                    GXSetTevAlphaIn(st, CA_ZERO, CA_ZERO, CA_ZERO, CA_APREV);
                    GXSetTevColorOp(st, 0, 0, 0, 0, TEV_PREV); GXSetTevAlphaOp(st, 0, 0, 0, 0, TEV_PREV);
                    st++;
                }
                began = 1;
                continue;
            }
            /* the next slots: blended into what is there (0 times, 1 plus, 2 minus) */
            dx_stage_tex(st, s);
            GXSetTevSwapMode(st, 0, swap);
            GXSetTevKAlphaSel(st, 0);
            {
                u32 aop = ab == 2 ? 1 : 0;
                if (ab == 0) { if (inv_a) GXSetTevAlphaIn(st, CA_APREV, CA_ZERO, CA_TEXA, CA_ZERO); else GXSetTevAlphaIn(st, CA_ZERO, CA_APREV, Aarg, CA_ZERO); }
                else { if (inv_a) GXSetTevAlphaIn(st, CA_KONST, CA_ZERO, CA_TEXA, CA_APREV); else GXSetTevAlphaIn(st, Aarg, CA_ZERO, CA_ZERO, CA_APREV); }
                GXSetTevAlphaOp(st, aop, 0, 0, (dxo_flags & DXO_HALO) != 0, TEV_PREV);
            }
            if (!gam) {
                u32 cop = cb == 2 ? 1 : 0;
                if (cb == 0) { if (inv_c) GXSetTevColorIn(st, CC_CPREV, CC_ZERO, CC_TEXA, CC_ZERO); else GXSetTevColorIn(st, CC_ZERO, CC_CPREV, X, CC_ZERO); }
                else { if (inv_c) GXSetTevColorIn(st, CC_ONE, CC_ZERO, CC_TEXA, CC_CPREV); else GXSetTevColorIn(st, X, CC_ZERO, CC_ZERO, CC_CPREV); }
                GXSetTevColorOp(st, cop, 0, 0, 0, TEV_PREV);
                st++;
            } else {
                /* the input bent into REG1 here, then blended in the next stage */
                if (inv_c) GXSetTevColorIn(st, CC_ONE, CC_ZERO, CC_TEXA, CC_ZERO);
                else GXSetTevColorIn(st, X, CC_ONE, X, CC_ZERO);
                GXSetTevColorOp(st, 0, 0, 0, 0, TEV_REG1);
                st++;
                if (inv_c) {
                    GXSetTevOrder(st, 0xFF, 0xFF, 0xFF); GXSetTevDirect(st); GXSetTevSwapMode(st, 0, 0);
                    GXSetTevColorIn(st, CC_C1, CC_ONE, CC_C1, CC_ZERO);
                    GXSetTevAlphaIn(st, CA_ZERO, CA_ZERO, CA_ZERO, CA_APREV);
                    GXSetTevColorOp(st, 0, 0, 0, 0, TEV_REG1); GXSetTevAlphaOp(st, 0, 0, 0, 0, TEV_PREV);
                    st++;
                }
                GXSetTevOrder(st, 0xFF, 0xFF, 0xFF); GXSetTevDirect(st); GXSetTevSwapMode(st, 0, 0);
                if (cb == 0) GXSetTevColorIn(st, CC_ZERO, CC_CPREV, CC_C1, CC_ZERO);
                else GXSetTevColorIn(st, CC_C1, CC_ZERO, CC_ZERO, CC_CPREV);
                GXSetTevAlphaIn(st, CA_ZERO, CA_ZERO, CA_ZERO, CA_APREV);
                GXSetTevColorOp(st, cb == 2 ? 1 : 0, 0, 0, 0, TEV_PREV); GXSetTevAlphaOp(st, 0, 0, 0, 0, TEV_PREV);
                st++;
            }
        }
    }
    /* colour 1 and alpha 1 (the second channel) into REG0 */
    if (cp == 2 || cp == 3 || ap == 1 || ap == 3 || ap == 4 || (ap == 2 && dx_fade_fix)) {
        GXSetTevOrder(st, 0xFF, 0xFF, 5);
        GXSetTevDirect(st); GXSetTevSwapMode(st, 0, 0);
        GXSetTevColorIn(st, CC_ZERO, CC_ZERO, CC_ZERO, CC_RASC);
        GXSetTevAlphaIn(st, CA_ZERO, CA_ZERO, CA_ZERO, CA_RASA);
        GXSetTevColorOp(st, 0, 0, 0, 1, TEV_REG0);
        GXSetTevAlphaOp(st, 0, 0, 0, 1, TEV_REG0);
        st++;
    }
    /* colour 0 and alpha 0 (the first channel): the processes */
    GXSetTevOrder(st, 0xFF, 0xFF, 4);
    GXSetTevDirect(st); GXSetTevSwapMode(st, 0, 0);
    if (shader == 1) GXSetTevColorIn(st, CC_ZERO, CC_ZERO, CC_ZERO, CC_RASC);
    else if (cp == 0) GXSetTevColorIn(st, CC_ZERO, CC_ZERO, CC_ZERO, CC_RASC);
    else if (cp == 2) GXSetTevColorIn(st, CC_C0, CC_RASC, CC_CPREV, CC_ZERO);
    else if (cp == 3) GXSetTevColorIn(st, CC_ZERO, CC_RASC, CC_CPREV, CC_C0);
    else GXSetTevColorIn(st, CC_ZERO, CC_CPREV, CC_RASC, CC_ZERO);
    GXSetTevColorOp(st, 0, 0, 0, 1, TEV_PREV);
    if (ap == 2) { GXSetTevAlphaIn(st, CA_RASA, CA_ZERO, CA_ZERO, CA_APREV); GXSetTevAlphaOp(st, 0, 2, 0, 1, TEV_PREV); }
    else if (ap == 3) { GXSetTevAlphaIn(st, CA_RASA, CA_ZERO, CA_ZERO, CA_APREV); GXSetTevAlphaOp(st, 1, 0, 0, 1, TEV_PREV); }
    else if (ap == 4) { GXSetTevAlphaIn(st, CA_RASA, CA_ZERO, CA_ZERO, CA_APREV); GXSetTevAlphaOp(st, 1, 0, 2, 1, TEV_PREV); }
    else { GXSetTevAlphaIn(st, CA_ZERO, CA_APREV, CA_RASA, CA_ZERO); GXSetTevAlphaOp(st, 0, 0, 0, 1, TEV_PREV); }
    st++;
    if (ap == 1 || ap == 2 || ap == 3 || ap == 4) {
        GXSetTevOrder(st, 0xFF, 0xFF, 0xFF); GXSetTevDirect(st); GXSetTevSwapMode(st, 0, 0);
        GXSetTevColorIn(st, CC_ZERO, CC_ZERO, CC_ZERO, CC_CPREV);
        if (ap == 2) { GXSetTevAlphaIn(st, CA_ZERO, CA_ZERO, CA_ZERO, CA_APREV); GXSetTevAlphaOp(st, 0, 2, 1, 1, TEV_PREV); }
        else { GXSetTevAlphaIn(st, CA_ZERO, CA_APREV, CA_A0, CA_ZERO); GXSetTevAlphaOp(st, 0, 0, 0, 1, TEV_PREV); }
        GXSetTevColorOp(st, 0, 0, 0, 1, TEV_PREV);
        st++;
        if (ap == 2 && dx_fade_fix) {   /* (its fade: times REG0's alpha) */
            GXSetTevOrder(st, 0xFF, 0xFF, 0xFF); GXSetTevDirect(st); GXSetTevSwapMode(st, 0, 0);
            GXSetTevColorIn(st, CC_ZERO, CC_ZERO, CC_ZERO, CC_CPREV);
            GXSetTevAlphaIn(st, CA_ZERO, CA_APREV, CA_A0, CA_ZERO); GXSetTevAlphaOp(st, 0, 0, 0, 1, TEV_PREV);
            GXSetTevColorOp(st, 0, 0, 0, 1, TEV_PREV);
            st++;
        }
    }
    if (dx_style == DX_FEATHER || dx_style == DX_SPARK || (dxo_flags & (DXO_EDGE | DXO_RADIAL | DXO_AURA))) {
        dx_combiner(st, (dxo_flags & DXO_AURA) ? 0 : 2, 0xFF, 1);
        if (dx_style == DX_SPARK) {
            /* The authored hit atlas already supplies the pointed silhouette.
             * Its core radiates additively and the tips fade into the impact. */
            GXSetTevColorIn(st, CC_CPREV, CC_ONE, CC_TEXA, CC_ZERO);
            blend = 1;
        } else GXSetTevColorIn(st, CC_ZERO, CC_ZERO, CC_ZERO, CC_CPREV);
        GXSetTevAlphaIn(st, CA_ZERO, CA_APREV, CA_TEXA, CA_ZERO);
        if (dxo_flags & DXO_DECAL) GXSetTevAlphaOp(st, 0, 0, 2, 1, TEV_PREV);
        ++st;
    }
blend_result:
    /* the blend */
    {
        u32 mode = shader == 1 ? 3 : blend;   /* 0 normal 1 add 2 subtract 3 multiply 4 screen 5 premultiplied */
        if (mode == 5) mode = om == 1 ? 1 : om == 2 ? 2 : 0;
        if (pass_blend == 1 && (mode == 0 || mode == 1)) mode = 1;   /* (the extra passes of a colour over 1) */
        if (mode == 2 || mode == 3 || mode == 4) {   /* (subtract, multiply, screen want the source times its alpha) */
            GXSetTevOrder(st, 0xFF, 0xFF, 0xFF); GXSetTevDirect(st); GXSetTevSwapMode(st, 0, 0);
            if (mode == 3) GXSetTevColorIn(st, CC_ONE, CC_CPREV, CC_APREV, CC_ZERO);   /* 1 - a + a c */
            else GXSetTevColorIn(st, CC_ZERO, CC_CPREV, CC_APREV, CC_ZERO);
            GXSetTevAlphaIn(st, CA_ZERO, CA_ZERO, CA_ZERO, CA_APREV);
            GXSetTevColorOp(st, 0, 0, 0, 1, TEV_PREV); GXSetTevAlphaOp(st, 0, 0, 0, 1, TEV_PREV);
            st++;
        }
        if (mode == 1) GXSetBlendMode(1, 4, 1, 0);
        else if (mode == 2) GXSetBlendMode(3, 1, 1, 0);
        else if (mode == 3) GXSetBlendMode(1, 0, 2, 0);
        else if (mode == 4) GXSetBlendMode(1, 3, 1, 0);
        else GXSetBlendMode(1, 4, 5, 0);
    }
    GXSetNumTevStages((u8)st);
    if (U8(r, R_DEPTH_TEST)) GXSetZMode(1, 3, U8(r, R_DEPTH_WRITE) && !dx_soft_style() ? 1 : 0);
    else GXSetZMode(0, 7, 0);
    {
        f32 thr = dx_soft_style() ? 0.0f : F32(r, R_ALPHA_THRESHOLD);
        u32 ref = thr > 0.0f ? (u32)(thr * 255.0f) : 0;
        GXSetAlphaCompare(4, (u8)(ref > 254 ? 254 : ref), 0, 7, 0);
    }
    GXSetZCompLoc(0);
    if (dx_dbg_mode == 1) {
        GXSetTevOrder(0, 0xFF, 0xFF, 0xFF); GXSetTevDirect(0); GXSetTevSwapMode(0, 0, 0); GXSetTevKAlphaSel(0, 0);
        GXSetTevColorIn(0, CC_ZERO, CC_ZERO, CC_ZERO, CC_ONE);
        GXSetTevAlphaIn(0, CA_ZERO, CA_ZERO, CA_ZERO, CA_KONST);
        GXSetTevColorOp(0, 0, 0, 0, 1, TEV_PREV); GXSetTevAlphaOp(0, 0, 0, 0, 1, TEV_PREV);
        GXSetNumTevStages(1);
        GXSetBlendMode(1, 4, 5, 0);
        GXSetZMode(0, 7, 0);
        GXSetAlphaCompare(7, 0, 0, 7, 0);
    } else if (dx_dbg_mode == 2) GXSetZMode(0, 7, 0);
}

static u8 dx_drawing;
static void dx_begin(void)
{
    f32 id[3][4];
    dx_ident(id);
    dx_drawing = 1;
    HSD_FogSet(0);
    GXInvalidateTexAll();
    GXClearVtxDesc();
    GXSetVtxDesc(9, 1); GXSetVtxDesc(11, 1); GXSetVtxDesc(12, 1);
    GXSetVtxDesc(13, 1); GXSetVtxDesc(14, 1); GXSetVtxDesc(15, 1);
    GXSetVtxAttrFmt(7, 9, 1, 4, 0);
    GXSetVtxAttrFmt(7, 11, 1, 5, 0);
    GXSetVtxAttrFmt(7, 12, 1, 5, 0);
    GXSetVtxAttrFmt(7, 13, 1, 4, 0);
    GXSetVtxAttrFmt(7, 14, 1, 4, 0);
    GXSetVtxAttrFmt(7, 15, 1, 4, 0);
    GXSetNumChans(2);
    GXSetChanCtrl(4, 0, 0, 1, 0, 0, 2);
    GXSetChanCtrl(5, 0, 0, 1, 0, 0, 2);
    GXSetNumIndStages(0);
    GXSetTevSwapModeTable(1, 0, 1, 2, 0);
    GXSetTevSwapModeTable(2, 0, 0, 0, 3);
    GXSetTevSwapModeTable(3, 0, 0, 0, 0);
    GXSetAlphaUpdate(0);
    GXSetCullMode(0);
    GXLoadPosMtxImm(id, 0);
    GXSetCurrentMtx(0);
}
static void dx_done(void)
{
    if (!dx_drawing) return;
    GXSetTevSwapModeTable(1, 0, 0, 0, 3);   /* GX's own tables back */
    GXSetTevSwapModeTable(2, 1, 1, 1, 3);
    GXSetTevSwapModeTable(3, 2, 2, 2, 3);
    HSD_StateInvalidate(-1);
    dx_drawing = 0;
}

/* a particle's vertices in view space; colours; the passes */
#define DX_VMAX 64
static f32 dx_hdr_max = 2.5f;
static u32 dx_need_passes;   /* the passes the particles of the emitter drawn now want (1 + the extra ones) */
static u32 dx_dbg_verts;
/* A move's or a return's particles are pulled toward the eye by this share of their distance (1: none).
 * Their vertices are in view space, so the picture does not move, only its depth: a particle lying on the ground (Max
 * Starfall's field) fought the stadium's own ground for the depth test, in blocks that changed every frame. */
static f32 dx_zpull = 1.0f;
static void dx_emit_vertex(const f32* v, const u8* c0, const u8* c1, f32 uv[3][2])
{
    dx_dbg_verts++;
    GXPosition3f32(v[0] * dx_zpull, v[1] * dx_zpull, v[2] * dx_zpull);
    GXColor4u8(c0[0], c0[1], c0[2], c0[3]);
    GXColor4u8(c1[0], c1[1], c1[2], c1[3]);
    GXTexCoord2f32(uv[0][0], uv[0][1]);
    GXTexCoord2f32(uv[1][0], uv[1][1]);
    GXTexCoord2f32(uv[2][0], uv[2][1]);
}
#include "dmxmodel.inc"   /* (the move models and screen commands: after dx_emit_vertex, before the pass) */
#include "backdrop.inc"   /* (the stage darkened, coloured or taken away) */

#include "dmxmesh.inc"
static u32 dx_dbg_notes;
static u32 dx_stride_now = 1;   /* (the emitter drawn now: its stride, dx_draw_inst) */
static u32 dx_dbg_seen, dx_dbg_front;
static void dx_draw_particle(DxRun* run, DxInst* e, u8* r, u8* blob, u8* tex[3], DxP* p, f32 view[3][4], u32 hdr_pass)
{
    DxLook L;
    f32 fm[3][4], wp[3], esc, right[3], up[3], back[3], sz[3], R[3][3], cs = F32(r, R_COLOR_SCALE), m = 1.0f, gain = 1.0f;
    f32 uvm[3][2][3], rep[3][2], quad[4][3];
    u32 bb = U8(r, R_BILLBOARD), k, s, mode, cp = U8(r, R_COLOR_PROC), ap = U8(r, R_ALPHA_PROC), passes = 1;
    u8 c0[4], c1[4];
    u8* me = dx_mesh(blob, S16(r, R_MESH));
    f32 param[3] = { 0.0f, 0.5f, 0.0f };
    u32 heart = 0;
    if (!me && tex[1] && r[0] == 'E' && dx_prefix(r, "Emitter1") && !r[8]) {
        const u8* set = dx_pset(blob, run->set[e->set].pset);
        heart = (dx_prefix(set, "ew0831_body") && !set[11]) || (dx_prefix(set, "ew0831_heart") && !set[12]);
    }
    dx_look(e, r, p, &L);
    /* The ring emits 32 intersecting crystals. Successive 80% subtractions
     * make the whole silhouette black. Composite the premultiplied undercoat
     * with the adjacent ice material's blue tint. Preserve both scrolling
     * detail layers and the original shard meshes, growth and breakup. */
    if (me && r[0] == 'i' && dx_prefix(r, "ice_mawari_sub") &&
        dx_prefix(dx_pset(blob, run->set[e->set].pset), "ew549_ice_primitive_sub")) {
        L.c0[0] *= 0.37f; L.c0[1] *= 0.59f; L.c0[2] *= 0.71f;
        L.a0 *= 0.42f;
        GXSetBlendMode(1, 1, 5, 0);
    }
    if (dx_style && U8(r, 0x52) && U8(r, 0x52) <= 8)
        dx_curve(r, 5, U8(r, 0x52), (f32)p->age / (f32)(p->life > 0 ? p->life : 1), param, 3);
    if (dx_style == DX_RIM) L.a0 *= dx_clamp01(param[1]);
    if (dx_style == DX_COVER) { L.size[0] *= 2.7f; L.size[1] *= 2.7f; }
    if (ap < 2 || ap > 4 || !dx_fade_fix) { L.a0 *= L.fade; L.fade = 1.0f; }
    if (L.fade <= 0.0f) return;
    if (L.a0 <= 0.0f && (ap == 0 || ap == 1)) return;
    /* the follow matrix */
    if (p->has_bm && U8(r, R_FOLLOW) == 1) { for (k = 0; k < 3; k++) for (s = 0; s < 4; s++) fm[k][s] = p->bm[k][s]; }
    else if (p->has_bm && U8(r, R_FOLLOW) == 2) {
        for (k = 0; k < 3; k++) { for (s = 0; s < 3; s++) fm[k][s] = p->bm[k][s]; fm[k][3] = e->m[k][3]; }
    } else { for (k = 0; k < 3; k++) for (s = 0; s < 4; s++) fm[k][s] = e->m[k][s]; }
    dx_xform(fm, p->pos, wp);
    {
        f32 c0n = dx_sqrt(fm[0][0] * fm[0][0] + fm[1][0] * fm[1][0] + fm[2][0] * fm[2][0]);
        f32 c1n = dx_sqrt(fm[0][1] * fm[0][1] + fm[1][1] * fm[1][1] + fm[2][1] * fm[2][1]);
        f32 c2n = dx_sqrt(fm[0][2] * fm[0][2] + fm[1][2] * fm[1][2] + fm[2][2] * fm[2][2]);
        esc = (c0n + c1n + c2n) / 3.0f;
    }
    if (dx_swarm_span > 0.0f) dx_swarm_size(r, L.size, esc);
    if (dx_bolt_span > 0.0f) dx_bolt_size(r, L.size, esc);
    /* colour: over 1, its hue kept (divided by its largest channel), the rest in extra additive passes */
    mode = U8(r, R_SHADER_TYPE) == 1 ? 3 : U8(r, R_BLEND);
    if (mode == 5) mode = U8(r, R_OUT_MODE) == 1 ? 1 : U8(r, R_OUT_MODE) == 2 ? 2 : 0;
    for (k = 0; k < 3; k++) {
        f32 a = L.c0[k] * cs, b = L.c1[k] * cs, v = cp == 0 ? a : cp == 1 ? a : cp == 2 ? (a > b ? a : b) : a + b;
        if (v > m) m = v;
    }
    if (mode == 3 || mode == 4) m = 1.0f;
    if (m > 1.0f) {
        f32 tot = m < dx_hdr_max ? m : dx_hdr_max;
        passes = (u32)(tot + 0.999f);
        if (passes < 1) passes = 1;
        if (passes > 4) passes = 4;
        if (dx_style == DX_DOME || dx_style == DX_WALL || dx_style == DX_FLASH ||
            dx_style == DX_SPARK || dx_style == DX_DEBRIS || dx_style == DX_CRATER) passes = 1;
        if (heart || (dxo_flags & DXO_BEAM)) passes = 1;
        if (passes > dx_need_passes) dx_need_passes = passes;
        if (hdr_pass == 0) gain = 1.0f / m;
        else if (hdr_pass < passes) gain = (tot - 1.0f) / (f32)(passes - 1) / m;
        else return;
    } else if (hdr_pass) return;
    for (k = 0; k < 3; k++) { c0[k] = dx_u8(L.c0[k] * cs * gain); c1[k] = dx_u8(L.c1[k] * cs * gain); }
    {
        f32 a0 = L.a0, a1 = L.a1, fin = L.fade;   /* (fin: what multiplies a threshold process's result) */
        u32 thr = ap >= 2 && ap <= 4 && dx_fade_fix;
        /* near / far fades and a quad's fresnel (facing the camera: 1) on the alpha the process ends with */
        if (U8(r, R_NEAR_ON) || U8(r, R_FAR_ON)) {
            f32 d[3], dist, f = 1.0f;
            for (k = 0; k < 3; k++) d[k] = run->campos[k] - wp[k];
            /* (in Sword units: the stage's unit, not the set's own size, which an effect on a giant
             * or on the growing ball takes on top: dividing by that faded them out at any distance) */
            dist = dx_len(d) / (run->dunit > 1e-6f ? run->dunit : (esc > 1e-6f ? esc : 1.0f));
            if (U8(r, R_NEAR_ON)) { f32 lo = F32(r, R_NEAR_ALPHA), hi = F32(r, R_NEAR_ALPHA + 4); f *= dx_clamp01((dist - lo) / (hi - lo > 1e-6f ? hi - lo : 1e-6f)); }
            if (U8(r, R_FAR_ON)) { f32 lo = F32(r, R_FAR_ALPHA), hi = F32(r, R_FAR_ALPHA + 4); f *= 1.0f - dx_clamp01((dist - lo) / (hi - lo > 1e-6f ? hi - lo : 1e-6f)); }
            if (thr) fin *= f; else if (ap == 0 || ap == 2) a0 *= f; else a1 *= f;
        }
        if (dx_near_fade && !me && bb != 3 && bb != 4) {
            f32 d[3], hs = 0.5f * (L.size[0] > L.size[1] ? L.size[0] : L.size[1]) * esc;
            for (k = 0; k < 3; k++) d[k] = run->campos[k] - wp[k];
            if (hs > 1e-4f) {
                f32 f = dx_clamp01((dx_len(d) / hs - 0.3f) / 0.4f);
                if (f < 1.0f) { if (thr) fin *= f; else { a0 *= f; a1 *= f; } }
            }
        }
        if (dx_style == DX_SPARK) {
            if (thr) fin *= 0.66f;
            else if (ap == 0) a0 *= 0.58f;
            else a1 *= 0.66f;
        }
        if (dx_stride_now > 1) { f32 g = dx_stride_now > 3 ? 3.0f : (f32)dx_stride_now; if (thr) fin *= g; else { a0 *= g; a1 *= g; } }   /* (the ones not drawn made up) */
        if (dxo_opacity != 1.0f) {
            if (thr) fin *= dxo_opacity;
            else if (ap >= 3) a1 *= dxo_opacity;
            else a0 *= dxo_opacity;
        }
        if (thr && ap == 2) a1 = fin;            /* (2 has no A1: the fade rides in its alpha, one more stage) */
        else if (thr) a1 *= fin;
        c0[3] = dx_u8(a0); c1[3] = dx_u8(a1);
        if (hdr_pass == 0 && (c0[3] || c1[3])) {   /* (a test's view) */
            f32 vz = view[2][0] * wp[0] + view[2][1] * wp[1] + view[2][2] * wp[2] + view[2][3];
            dx_dbg_seen++;
            if (vz < 0.0f) dx_dbg_front++;
        }
    }
    for (s = 0; s < 3; s++) if (tex[s]) dx_uvm(r, p, s, uvm[s], rep[s]);
    if ((dxo_flags & DXO_AURA) && esc > 1.0e-6f && L.size[1] > 1.0e-6f) {
        /* Map height above the emitter ground plane to the lower edge
         * of the existing feather mask. The unrotated quads have no
         * pivot. At the floor v=0, at the top v<=0.75, clear of the
         * far edge. Keep the caster in front of the rising glow. */
        f32 h = (wp[1] - fm[1][3]) / esc;
        f32 span = L.size[1] * run->camup[1];
        f32 top = h + 0.5f * span;
        f32 scale = top > 1.0e-6f ? 0.75f / top : 0.0f;
        uvm[0][0][0] = uvm[0][0][1] = uvm[0][1][0] = 0.0f;
        uvm[0][0][2] = 0.5f;
        uvm[0][1][1] = -span * scale;
        uvm[0][1][2] = top * scale;
    }
    if (dxo_flags & DXO_MIST) {
        /* Misty Terrain stores one quadrant of the disk, ring and stars.
         * Mirroring twice per axis reconstructs each complete image only
         * when its centre stays at (1,1). Keep the secondary cutout on
         * its full cell too. The billboard still rotates in world space. */
        if (U8(r, R_UV_REPEAT) == 3) {
            for (s = 0; s < 2; ++s) if (tex[s]) {
                uvm[s][0][0] = uvm[s][1][1] = 1.0f;
                uvm[s][0][1] = uvm[s][1][0] = uvm[s][0][2] = uvm[s][1][2] = 0.0f;
            }
        } else if (tex[0] && dx_prefix(r, "03_flash_add")) {
            /* Each ray uses one of four adjacent cells. Keep its original
             * random choice and the animated fade in the second slot. */
            uvm[0][0][0] = 0.25f;
            uvm[0][1][1] = 1.0f;
            uvm[0][0][2] = 0.25f * (f32)(p->cell[0] & 3u);
            uvm[0][0][1] = uvm[0][1][0] = uvm[0][1][2] = 0.0f;
        }
    }
    if (heart) {
        /* Springtide Storm. The distortion shader samples the opaque
         * central quarter. GX needs the whole heart in slot one. Keep
         * the authored size curve and a hint of stretch along travel. */
        f32 side = dx_sqrt(L.size[0] * L.size[1]);
        L.size[0] = 0.84f * side + 0.16f * L.size[0];
        L.size[1] = 0.84f * side + 0.16f * L.size[1];
    }
    /* Bitter Blade. The healing ring is a mirrored quarter-circle.
     * Sample its full 2x2 repeat instead of the narrow distortion strip. */
    if (heart || (!me && tex[1] && r[0] == 'r' && dx_prefix(r, "ring") && !r[4] &&
                  dx_prefix(dx_pset(blob, run->set[e->set].pset), "ew0891_absorb02"))) {
        uvm[1][0][0] = uvm[1][1][1] = 1.0f;
        uvm[1][0][1] = uvm[1][1][0] = uvm[1][0][2] = uvm[1][1][2] = 0.0f;
    }
    /* Techno Blast. The rotated glow's vertical crop ends on the
     * bright core. Sample the tapered ends, retaining the half-turn. */
    if (r[0] == 't' && tex[1] && dx_prefix(r, "toge") && !r[4]) {
        const u8* set = dx_pset(blob, run->set[e->set].pset);
        if (dx_prefix(set, "ew546_0_at_charge01_nor") && !set[23]) {
            uvm[1][1][0] = 0.0f;
            uvm[1][1][1] = -1.0f;
            uvm[1][1][2] = 1.0f;
        }
    }
    /* Origin Pulse. The four seed quads magnify the central 5% of
     * each texture, turning crossed glints into solid bars. Expand
     * about the selected cell centre, preserving mirror and atlas UVs. */
    if (!me && tex[0] && F32(r, R_UV + 24) == 20.0f && F32(r, R_UV + 28) == 20.0f &&
        dx_prefix(dx_pset(blob, run->set[e->set].pset), "ew618_seed") &&
        (dx_prefix(r, "clrcle") || dx_prefix(r, "water01") ||
         dx_prefix(r, "line01") || dx_prefix(r, "line02"))) {
        for (k = 0; k < 2; ++k) {
            f32* axis = uvm[0][k];
            f32 half_span = 0.5f * (axis[0] * rep[0][0] + axis[1] * rep[0][1]);
            axis[2] += (1.0f - 20.0f) * half_span;
            axis[0] *= 20.0f;
            axis[1] *= 20.0f;
        }
    }
    /* Psychic Fangs. Mirroring the 0.6875..1.3125 crop cuts through
     * both outer teeth. Fit the full mask to each jaw, retaining the
     * flips, vertical movement and scrolling noise in slot one. */
    if ((dxo_flags & DXO_HALO) && tex[0] && dx_prefix(r, "hit_tooth_") &&
        dx_prefix(dx_pset(blob, run->set[e->set].pset), "ew706_df_tooth")) {
        u32 flip = p->flip[0] & 1u;
        uvm[0][0][0] = flip ? -1.0f : 1.0f;
        uvm[0][0][1] = 0.0f;
        uvm[0][0][2] = flip ? 1.0f : 0.0f;
    }
    /* Confide's single-channel cutouts must sample the full ellipse and
     * tail. Scrolling the cutout itself clips both to the edge of the quad. */
    if (r[0] == 'f' && (dx_prefix(r, "fukadashi_main") || dx_prefix(r, "fukidashi_sub")) &&
        dx_prefix(dx_pset(blob, run->set[e->set].pset), "ew590_at_mark")) {
        uvm[0][0][0] = uvm[0][1][1] = 1.0f;
        uvm[0][0][1] = uvm[0][1][0] = uvm[0][0][2] = uvm[0][1][2] = 0.0f;
    }
    if (r[0] == 'm' && dx_prefix(r, "mark00") &&
        dx_prefix(dx_pset(blob, run->set[e->set].pset), "ew590_at_moji")) {
        /* The single exported atlas is 2 by 2, while the cue cycles through
         * 16 steps. Advance at the original cadence in whole cells. */
        u32 cell = (u32)(4.0f * uvm[0][0][2] + 0.5f);
        uvm[0][0][2] = 0.5f * (f32)(cell & 1u);
        uvm[0][1][2] = 0.5f * (f32)((cell >> 1) & 1u);
    }
    if (me && r[0] == 'l' && dx_prefix(dx_pset(blob, run->set[e->set].pset), "ew551_df_bg")) {
        /* The scrolling light wraps a closed cylinder. Use two complete
         * turns instead of half a turn so the joined vertices agree. */
        uvm[0][0][0] = 2.0f;
        uvm[0][0][2] = -0.5f;
    }
    if (me && r[0] == 'i' && dx_prefix(r, "ice_mawari_add") &&
        dx_prefix(dx_pset(blob, run->set[e->set].pset), "ew549_ice_primitive_sub")) {
        /* Use the animated highlight strip once across each narrow facet.
         * Ten repeats alias to dots on a shard only a few pixels across. */
        uvm[1][1][1] = 1.0f;
        uvm[1][1][2] += 4.5f;
    }
    /* geometry: quad corners (+-0.5 + pivot / 2) or the mesh, times size; turned by the particle's rotation */
    for (k = 0; k < 3; k++) sz[k] = L.size[k];
    dx_euler(p->rot[0], p->rot[1], p->rot[2], R);
    if (bb != 3 && bb != 4) {
        for (k = 0; k < 3; k++) { right[k] = run->camright[k]; up[k] = run->camup[k]; }
        if (bb == 2 || bb == 7) {
            f32 f2[3];
            for (k = 0; k < 3; k++) { up[k] = fm[k][1]; f2[k] = -run->camfwd[k]; }
            if (dx_len(up) > 0.0f) dx_unit(up); else { up[0] = 0.0f; up[1] = 1.0f; up[2] = 0.0f; }
            dx_cross(up, f2, right);
            if (dx_len(right) > 1e-6f) dx_unit(right); else for (k = 0; k < 3; k++) right[k] = run->camright[k];
        } else if (bb == 5 || bb == 6) {
            f32 vw[3], d;
            dx_xdir(fm, p->vel, vw);
            if (dx_len(vw) > 1e-6f) {
                if (bb == 5) {
                    f32 f2[3];
                    d = dx_dot(vw, run->camfwd);
                    for (k = 0; k < 3; k++) up[k] = vw[k] - run->camfwd[k] * d;
                    if (dx_len(up) > 1e-6f) dx_unit(up); else for (k = 0; k < 3; k++) up[k] = run->camup[k];
                    for (k = 0; k < 3; k++) f2[k] = -run->camfwd[k];
                    dx_cross(up, f2, right); dx_unit(right);
                } else {
                    f32 tc[3];
                    for (k = 0; k < 3; k++) { up[k] = vw[k]; tc[k] = wp[k] - run->campos[k]; }
                    dx_unit(up);
                    dx_cross(up, tc, right); dx_unit(right);
                }
            }
            {
                f32 sy = me ? sz[1] : sz[1];
                sz[1] *= 1.0f + F32(r, R_ADD_VEL_TO_SCALE) * dx_len(p->vel) / (sy > 1e-3f ? sy : 1e-3f);
            }
        }
        dx_cross(right, up, back);
    }
    /* the passes: 0 the hue, then the extra additive ones */
    {
        static f32 vbuf[DX_VMAX][3];
        if (!me) {
            static const f32 corner[4][2] = { { -0.5f, 0.5f }, { 0.5f, 0.5f }, { 0.5f, -0.5f }, { -0.5f, -0.5f } };
            static const f32 cuv[4][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }, { 0.0f, 1.0f } };
            const u32 ground_fade = dxo_flags & DXO_GROUND_FADE;
            f32 height[4], extent = 1.0e-5f;
            f32 px = F32(r, R_PIVOT) * 0.5f, py = F32(r, R_PIVOT + 4) * 0.5f, uv[3][2];
            for (k = 0; k < 4; k++) {
                f32 loc[3], o[3], wv[3];
                loc[0] = (corner[k][0] + px) * sz[0]; loc[1] = (corner[k][1] + py) * sz[1]; loc[2] = 0.0f;
                if (bb == 4) { f32 t = loc[1]; loc[1] = loc[2]; loc[2] = -t; }
                o[0] = R[0][0] * loc[0] + R[0][1] * loc[1] + R[0][2] * loc[2];
                o[1] = R[1][0] * loc[0] + R[1][1] * loc[1] + R[1][2] * loc[2];
                o[2] = R[2][0] * loc[0] + R[2][1] * loc[1] + R[2][2] * loc[2];
                if (bb == 3 || bb == 4) { dx_xdir(fm, o, wv); for (s = 0; s < 3; s++) wv[s] += wp[s]; }
                else for (s = 0; s < 3; s++) wv[s] = wp[s] + esc * (o[0] * right[s] + o[1] * up[s] + o[2] * back[s]);
                if (ground_fade) {
                    /* Both flash emitters sit at point 0 with no local lift. */
                    height[k] = wv[1] - fm[1][3];
                    if (dx_abs(height[k]) > extent) extent = dx_abs(height[k]);
                }
                dx_xform(view, wv, quad[k]);
            }
            GXBegin(0x80, 7, 4);
            for (k = 0; k < 4; k++) {
                for (s = 0; s < 3; s++) {
                    if (!tex[s]) { uv[s][0] = cuv[k][0]; uv[s][1] = cuv[k][1]; continue; }
                    {
                        f32 bu = cuv[k][0] * rep[s][0], bv = cuv[k][1] * rep[s][1];
                        uv[s][0] = uvm[s][0][0] * bu + uvm[s][0][1] * bv + uvm[s][0][2];
                        uv[s][1] = uvm[s][1][0] * bu + uvm[s][1][1] * bv + uvm[s][1][2];
                    }
                }
                if (ground_fade) {
                    /* Interpolate signed height across the rotated quad.
                     * The clamped 64-row edge mask rises over rows 0..12.
                     * Stay below the opposite ramp by stopping at row 48. */
                    uv[2][0] = 0.5f;
                    uv[2][1] = (0.75f / extent) * height[k];
                }
                dx_emit_vertex(quad[k], c0, c1, uv);
            }
            GXEnd();
            if (dx_dbg_notes && hdr_pass == 0) {   /* (a test's view: where its corners are drawn, in the camera's space x 100) */
                dx_dbg_notes--;
                colo_dmxfx_note(101, (u32)(s32)(quad[0][0] * 100.0f), (u32)(s32)(quad[0][1] * 100.0f), (u32)(s32)(quad[0][2] * 100.0f));
                colo_dmxfx_note(102, (u32)(s32)(quad[2][0] * 100.0f), (u32)(s32)(quad[2][1] * 100.0f), (u32)(s32)(c0[3] | c1[3] << 8));
            }
        } else {
            u32 nv = U32(me, 0), ni = U32(me, 4), has_col = U32(me, 0x14), base = 0;
            f32* vd = (f32*)(blob + U32(me, 8));
            u8* cd = blob + U32(me, 12);
            u16* id = (u16*)(blob + U32(me, 16));
            u32 uvch = U8(r, R_UV_CHANNEL) ? 8 : 6;
            u32 count = dx_indexed ? nv : ni;
            if (dx_indexed && (!nv || dx_vcount + nv > DX_VERTEX_COUNT || dx_icount + ni > DX_INDEX_COUNT ||
                (hdr_pass && (dx_hdr_vertices < nv || dx_hdr_indices < ni)))) return;
            while (base < count) {
                u32 cnt = count - base, i;
                if (cnt > 63000) cnt = 63000;
                if (!dx_indexed) GXBegin(0x90, 7, (u16)cnt);
                for (i = 0; i < cnt; i++) {
                    u32 vi = dx_indexed ? base + i : id[base + i];
                    f32 loc[3], o[3], wv[3], vv[3], uv[3][2];
                    u8 cc0[4], cc1[4];
                    if (vi >= nv) vi = 0;
                    loc[0] = vd[10 * vi] * sz[0]; loc[1] = vd[10 * vi + 1] * sz[1]; loc[2] = vd[10 * vi + 2] * sz[2];
                    if (bb == 4) { f32 t = loc[1]; loc[1] = loc[2]; loc[2] = -t; }
                    o[0] = R[0][0] * loc[0] + R[0][1] * loc[1] + R[0][2] * loc[2];
                    o[1] = R[1][0] * loc[0] + R[1][1] * loc[1] + R[1][2] * loc[2];
                    o[2] = R[2][0] * loc[0] + R[2][1] * loc[1] + R[2][2] * loc[2];
                    if (bb == 3 || bb == 4) { dx_xdir(fm, o, wv); for (s = 0; s < 3; s++) wv[s] += wp[s]; }
                    else for (s = 0; s < 3; s++) wv[s] = wp[s] + esc * (o[0] * right[s] + o[1] * up[s] + o[2] * back[s]);
                    dx_xform(view, wv, vv);
                    for (s = 0; s < 3; s++) {
                        f32 bu = vd[10 * vi + uvch], bv = vd[10 * vi + uvch + 1];
                        if (!tex[s]) { uv[s][0] = bu; uv[s][1] = bv; continue; }
                        bu *= rep[s][0]; bv *= rep[s][1];
                        uv[s][0] = uvm[s][0][0] * bu + uvm[s][0][1] * bv + uvm[s][0][2];
                        uv[s][1] = uvm[s][1][0] * bu + uvm[s][1][1] * bv + uvm[s][1][2];
                    }
                    for (s = 0; s < 4; s++) { cc0[s] = c0[s]; cc1[s] = c1[s]; }
                    if (has_col) {   /* the mesh's vertex colour: times colour 0 / alpha 0 (prim blend 0, all of Sword's) */
                        u8* vc = cd + 4 * vi;
                        u32 pc = U8(r, R_PRIM_CIN), pa = U8(r, R_PRIM_AIN);
                        if (pc != 1 && cp != 0) for (s = 0; s < 3; s++) { cc0[s] = (u8)((u32)cc0[s] * vc[pc == 3 ? 3 : pc == 2 ? 0 : s] / 255u); if (cp == 2) cc1[s] = (u8)((u32)cc1[s] * vc[pc == 3 ? 3 : pc == 2 ? 0 : s] / 255u); }
                        if (pa != 2) cc0[3] = (u8)((u32)cc0[3] * (pa == 1 ? vc[0] : pa == 3 ? 255 - vc[3] : vc[3]) / 255u);
                    }
                    if (U8(r, R_FRESNEL_ON) || dx_lit_style() || (dxo_flags & DXO_RIM)) {
                        f32 n[3], nw[3], vdir[3], d, lo = F32(r, R_FRESNEL), hi = F32(r, R_FRESNEL + 4), f;
                        n[0] = vd[10 * vi + 3]; n[1] = vd[10 * vi + 4]; n[2] = vd[10 * vi + 5];
                        if (dx_lit_style()) for (s = 0; s < 3; ++s)
                            if (dx_abs(sz[s]) > 1e-6f) n[s] /= sz[s];
                        if (bb == 4) { f32 t = n[1]; n[1] = n[2]; n[2] = -t; }
                        o[0] = R[0][0] * n[0] + R[0][1] * n[1] + R[0][2] * n[2];
                        o[1] = R[1][0] * n[0] + R[1][1] * n[1] + R[1][2] * n[2];
                        o[2] = R[2][0] * n[0] + R[2][1] * n[1] + R[2][2] * n[2];
                        if (bb == 3 || bb == 4) dx_xdir(fm, o, nw);
                        else for (s = 0; s < 3; s++) nw[s] = o[0] * right[s] + o[1] * up[s] + o[2] * back[s];
                        for (s = 0; s < 3; s++) vdir[s] = run->campos[s] - wv[s];
                        if (dx_lit_style()) {
                            dx_unit(nw);
                            dx_unit(vdir);
                            d = dx_clamp01(dx_abs(dx_dot(nw, vdir)));
                            dx_light_vertex(nw, d, param, cc0, cc1, uv);
                        } else {
                            f32 norm = dx_len(nw) * dx_len(vdir);
                            d = dx_abs(dx_dot(nw, vdir)) / (norm > 1e-9f ? norm : 1e-9f);
                        }
                        if (dxo_flags & DXO_RIM) {
                            /* A cylindrical beam has the strongest light
                             * on its axis. Reduce tangent faces smoothly
                             * using the existing view-normal cosine. */
                            cc0[3] = (u8)((f32)cc0[3] * dx_smooth((d + 0.02f) * 1.34f) + 0.5f);
                        }
                        if (U8(r, R_FRESNEL_ON)) {
                            f = dx_clamp01((d - lo) / (hi - lo != 0.0f ? hi - lo : 1e-6f));
                            f = f * f * (3.0f - 2.0f * f);
                            if (ap == 0 || ap == 2) cc0[3] = (u8)((f32)cc0[3] * f); else cc1[3] = (u8)((f32)cc1[3] * f);
                        }
                    }
                    if (dx_indexed && dx_near_fade) {
                        f32 scale = dx_style == DX_DEBRIS ? 0.32f : dx_style == DX_CRATER ? 0.24f : 1.0f;
                        f32 t = dx_smooth((-vv[2] - dx_near_z) * dx_near_scale * scale);
                        u8* ca = dx_erosion(dx_style) || (ap >= 2 && dx_fade_fix) ? cc1 : cc0;
                        ca[3] = (u8)((f32)ca[3] * t + 0.5f);
                    }
                    if (dx_indexed) dx_store_vertex(vi, vv, cc0, cc1, uv);
                    else dx_emit_vertex(vv, cc0, cc1, uv);
                    if (dx_dbg_notes && hdr_pass == 0 && i < 3) {
                        if (i == 2) dx_dbg_notes--;
                        colo_dmxfx_note(103, (u32)(s32)(vv[0] * 100.0f), (u32)(s32)(vv[1] * 100.0f), (u32)(s32)(vv[2] * 100.0f));
                    }
                }
                if (!dx_indexed) GXEnd();
                base += cnt;
            }
            if (dx_indexed) dx_send_indices(nv, ni, id, hdr_pass);
            (void)vbuf;
        }
    }
}
static u32 dx_hdr_passes;
/* the vertices a frame may send: XD records a layer's commands into a FIFO of a set size (host/xd/gxfifo.c
 * colo_xd_layer_fifo_size) run after the layer, and what goes past its end writes over its start (the whole pass
 * lost). Sword's mesh particles are 1,000-7,000 vertices each, hundreds at once: past the budget
 * (COLO_DYNAMAX_FX_VERTS, 12,000 a frame: 44 bytes each) only every n-th particle of a mesh emitter is drawn (its
 * own, for its life), the others' alpha up to make up; quads too when they alone are past half of it */
static u32 dx_budget = 12000, dx_stride_mesh = 1, dx_stride_quad = 1;
static void dx_demand_inst(DxWork* w, s16 ii, u8* blob, u32* dm, u32* dq)
{
    DxInst* e = &w->inst[ii];
    u8* r = dx_rec(blob, e->rec);
    u8* me = dx_mesh(blob, S16(r, R_MESH));
    s16 pi, o;
    u32 n = 0, k;
    u32 priority = dx_page && me ? dx_mesh_priority(r) : 0;
    for (pi = e->first_p; pi >= 0; pi = w->pool[pi].next) {
        if (dx_page && me) dx_queue_mesh(pi, me, priority, n);
        n++;
        for (k = 0; k < w->pool[pi].nkid; k++) if (w->pool[pi].kid[k] >= 0) dx_demand_inst(w, w->pool[pi].kid[k], blob, dm, dq);
    }
    if (me) *dm += n * U32(me, 4); else *dq += n * 4;
    for (o = e->orphans; o >= 0; o = w->inst[o].next) dx_demand_inst(w, o, blob, dm, dq);
}
static void dx_take_view(DxRun* run, f32 view[3][4]);
#include "dmxlayer.inc"
#include "dmxpicture.inc"
extern void HSD_CObjGetPerspective(void*, f32*, f32*);
#include "dmxshots.inc"
static void dx_draw_inst(DxWork* w, DxRun* run, s16 ii, u8* blob, f32 view[3][4])
{
    DxInst* e = &w->inst[ii];
    u8* r = dx_rec(blob, e->rec);
    u8* tex[3];
    s16 pi, o;
    u32 pass;
    if (dx_exact) { dxl_top(w, run, ii, blob, view); return; }
    if (e->first_p >= 0) {
        /* Untextured Sword locator quads carry hit marks, rays and sparks.
         * Keep their simulation and children. Their default white canvas
         * has no image and otherwise covers the impact (e.g. Boomburst). */
        if (U16(r, R_CHILD_COUNT) && S16(r, R_MESH) < 0 &&
            S16(r, R_TEX) < 0 && S16(r, R_TEX + 2) < 0 && S16(r, R_TEX + 4) < 0 &&
            U8(r, R_COLOR_PROC) == 1 && F32(r, R_COLOR) == 1.0f && F32(r, R_COLOR + 4) == 1.0f &&
            F32(r, R_COLOR + 8) == 1.0f) {
            const u8* ps = dx_pset(blob, run->set[e->set].pset);
            if (dx_prefix(ps, "ew") && ps[2] != '0') goto children;
        }
        dx_slots(r, blob, tex);
        dx_need_passes = 1;
        const u32 isMesh = dx_mesh(blob, S16(r, R_MESH)) != 0;
        if (dx_page && isMesh) {
            for (pi = e->first_p; pi >= 0; pi = w->pool[pi].next) if (dx_keep[pi]) break;
            if (pi < 0) goto children;
        }
        dx_set_indexed(dx_page && isMesh);
        dx_stride_now = isMesh ? dx_stride_mesh : dx_stride_quad;
        const f32 old_pull = dx_zpull;
        u8* set = dx_pset(blob, run->set[e->set].pset);
        dxo_select(set, r, tex);
        if (dxo_flags & DXO_SKY) dx_zpull *= 1.0f - 0.76f * dx_smooth((run->camfwd[1] - 0.25f) * 2.5f);
        if (dxo_flags & DXO_FOREGROUND) dx_zpull *= 0.26f;
        if (dxo_flags & DXO_CONTACT) dx_zpull *= 0.44f;
        /* Last Resort. The two launch stars reach below the floor even
         * at body height. Keep both silhouettes intact until the camera
         * swings at 100, then restore scene depth before the lunge passes
         * the lens. dx_run_step has already advanced the counter. */
        const s32 frame = run->frame - 1;
        if (r[0] == 's' && frame >= 86 && frame < 107 && dx_prefix(set, "ew387_bullet") && !set[12] &&
            ((dx_prefix(r, "star") && !r[4]) || (dx_prefix(r, "star_core") && !r[9]))) {
            dx_zpull *= 1.0f - 0.56f * dx_smooth((107.0f - frame) / 7.0f);
        }
        /* Bitter Blade. The three pulses start ten ticks apart. Keep
         * small rings behind the actor, then clear the floor as each
         * reaches the feet. Use particle age, not the scene timer. */
        const u32 healing_ring = r[0] == 'r' && dx_prefix(r, "ring") && !r[4] &&
            dx_prefix(set, "ew0891_absorb02") && !set[15];
        /* Hydro Snipe. Each of two bursts sends 25 water sheets near
         * the lens. Sample stable pool slots so a sheet never blinks as
         * its neighbours expire. Shorten only their near fade to retain
         * density. Keep the splash, simulation and random stream intact. */
        const u32 muzzle = r[0] == 'w' && dx_indexed && dx_near_fade &&
            dx_prefix(r, "water1") && !r[6] && dx_prefix(set, "eg765_0818_at_muzzle_flash") && !set[26];
        const f32 old_near = dx_near_scale;
        if (muzzle) dx_near_scale *= 1.35f;
        for (pass = 0; pass < dx_need_passes && pass < 4; pass++) {   /* (the extra passes: a colour over 1) */
            if (pass && isMesh && dx_stride_mesh > 1) break;   /* (over the budget: a mesh's hue pass only) */
            dx_material(r, blob, tex, pass ? 1 : 0);
            for (pi = e->first_p; pi >= 0; pi = w->pool[pi].next) {
                if (muzzle && (u32)pi % 5u >= 3u) continue;
                if (healing_ring)
                    dx_zpull = old_pull * (1.0f - 0.56f * dx_smooth((w->pool[pi].age - 20.0f) * 0.2f));
                if (dx_indexed ? dx_keep[pi] : (dx_stride_now <= 1 || ((u32)pi % dx_stride_now) == 0))
                    dx_draw_particle(run, e, r, blob, tex, &w->pool[pi], view, pass);
            }
            if (pass) dx_hdr_passes++;
        }
        if (muzzle) dx_near_scale = old_near;
        dx_zpull = old_pull;
        dxo_flags = 0;
    }
children:
    for (pi = e->first_p; pi >= 0; pi = w->pool[pi].next) {
        u32 k;
        for (k = 0; k < w->pool[pi].nkid; k++) if (w->pool[pi].kid[k] >= 0) dx_draw_inst(w, run, w->pool[pi].kid[k], blob, view);
    }
    for (o = e->orphans; o >= 0; o = w->inst[o].next) dx_draw_inst(w, run, o, blob, view);
}

/* the camera of the last pass: its place and axes (camera sets, billboards, fades) */
static void dx_take_view(DxRun* run, f32 view[3][4])
{
    u32 k, i, j;
    for (i = 0; i < 3; i++) for (j = 0; j < 4; j++) run->view[i][j] = view[i][j];
    for (k = 0; k < 3; k++) {
        run->camright[k] = view[0][k];
        run->camup[k] = view[1][k];
        run->camfwd[k] = -view[2][k];
        run->campos[k] = -(view[0][k] * view[0][3] + view[1][k] * view[1][3] + view[2][k] * view[2][3]);
    }
    run->have_view = 1;
}

static u32 dx_last_frame_drawn[DX_STAGES];
static s32 dx_last_run_frame[DX_STAGES];   /* (the run's frame at its last draw) */
extern u32 colo_retrace_count(void);
extern s32 colo_gmm_pass(u32 run, u32 mode, void* dispCam, u32 now, u32 last, const f32* campos);
s32 colo_dmxfx_playing(void)
{
    u32 ri;
    u8* st0 = colo_dmxfx_stage();
    if (!st0) return 0;
    for (ri = 0; ri < DX_RUNS; ri++) if (SW(dx_stage(ri), DX_W_ON) && (SW(dx_stage(ri), DX_W_PICS) || dm_key(ri))) return 1;
    for (ri = DX_RUNS; ri < DX_STAGES; ri++) if (SW(dx_stage(ri), DX_W_ON) && !SW(dx_stage(ri), DX_W_HIDE)) return 1;
    return 0;
}
/* the particle pass of a camera (port_src/xd/pbrfx.c colo_pbrfx_draw) */
extern void HSD_CObjGetPerspective(void*, f32*, f32*);
extern f32 HSD_CObjGetNear(void*);
extern f32 HSD_CObjGetFar(void*);
extern int colo_xd_max_new_pass(void);
extern int colo_xd_max_draw(const void* view,f32 fov,f32 aspect,f32 near_z,f32 far_z);
#include "max_contact.inc"
#include "xd_prop_draw.inc"
/* C115 speech panels and their glyphs belong to the camera until C99
 * carries them to the defender. Fit both to the current frustum as one
 * group. Use only the camera contribution during a transfer. The target
 * position, source size ramps, rotations and glyph animation still play. */
static void dx_screen_card(void* cobj, u8* st, u8* blob, DxWork* w,
                           DxRun* run, s16 t, f32 view[3][4], u32 parting)
{
    DxInst* e = &w->inst[t];
    DxSet* set = &run->set[e->set];
    u8* r = dx_rec(blob, e->rec);
    u8* base = (u8*)SW(st, DX_W_PLACE_BASE);
    u8* ent = base + U32((u8*)SW(st, DX_W_PLACE), 0x24) + 0x50 * set->entry;
    u8* tr = base + U32(ent, 0x3C);
    f32 fov = 0.0f, aspect = 0.0f, old[3][4];
    f32 z, h, a, side, x, y, unit, scale, weight = 1.0f;
    u32 i, j;
    HSD_CObjGetPerspective(cobj, &fov, &aspect);
    if (!(fov > 1.0f && fov < 175.0f && aspect > 0.0f) || !U8(ent, 0x38) || U8(tr, 4) != 8) {
        dx_draw_inst(w, run, t, blob, view);
        return;
    }
    if (U8(ent, 0x38) > 1) {
        u8* next = tr + dx_trk_stride;
        s32 start = S16(next, 0), end = S16(next, 2);
        if (end > start) weight = dx_clamp01((f32)(end - run->frame) / (f32)(end - start));
    }
    unit = SF(st, DX_W_UG);
    z = unit * F32(tr, 16);
    a = fov * (DX_TAU / 720.0f);
    h = z * dx_sin(a) / dx_cos(a);
    side = F32(tr, 8) < 0.0f ? -1.0f : 1.0f;
    x = side * h * aspect * 0.56f;
    y = h * (parting ? 0.35f : 0.24f);
    /* One bubble occupies 36% of a 4:3 picture. Both art sets have
     * centered mouths even when the camera and text tracks differ. */
    scale = h * (aspect < 1.4f ? aspect : 1.4f) * 0.72f;
    if (parting) {
        scale /= 56.0f;
        if (dx_prefix(r, "serifu")) {
            f32 corner = dx_prefix(r, "serifu2") ? 1.0f : -1.0f;
            x += corner * scale * 5.4f;
            y -= corner * scale * 2.0f;
            scale *= 1.38f;
        }
    } else {
        scale /= 500.0f;
        if (dx_prefix(r, "mark00")) scale *= 3.1f;
        else if (dx_prefix(r, "fukidashi_sub")) {
            /* Place the base of the tail inside the lower left/right rim. */
            x -= side * scale * 125.0f;
            y -= scale * 82.0f;
        }
    }
    for (i = 0; i < 3; ++i) {
        f32 cam = run->campos[i] + run->camright[i] * x + run->camup[i] * y + run->camfwd[i] * z;
        for (j = 0; j < 4; ++j) old[i][j] = e->m[i][j];
        e->m[i][0] = scale * run->camright[i];
        e->m[i][1] = scale * run->camup[i];
        e->m[i][2] = -scale * run->camfwd[i];
        e->m[i][3] = cam;
        if (weight < 1.0f) {
            f32 orig = run->campos[i] + run->camright[i] * (unit * F32(tr, 8)) +
                       run->camup[i] * (unit * F32(tr, 12)) + run->camfwd[i] * z;
            e->m[i][3] = old[i][3] + weight * (cam - orig);
            for (j = 0; j < 3; ++j) e->m[i][j] = e->m[i][j] * weight + old[i][j] * (1.0f - weight);
        }
    }
    dx_draw_inst(w, run, t, blob, view);
    for (i = 0; i < 3; ++i) for (j = 0; j < 4; ++j) e->m[i][j] = old[i][j];
}

/* These Sword helpers were authored for camera-space compositing. A ground
 * plane through the eye writes black over half the view. The two-point obi
 * emitters simulate only one point and their ordinary XY/XZ polygons depend
 * on the previous camera. Collect their live alpha and scale, then project
 * the paired edges once, after the scene and before the scripted fades. */
typedef struct {
    u8* gradient;
    DxLook tint;
    f32 matte;
} DxScreenLayer;

static u32 dx_screen_emitter(DxScreenLayer* layer, DxWork* w, DxInst* e, u8* r, u8* ps, u8* st)
{
    DxLook look;
    DxP* p;
    u32 ice = dx_prefix(ps, "ew549_field");
    u32 glow = (dx_prefix(r, "glow_under") &&
                (dx_prefix(ps, "ew517_gamen_glow") || dx_prefix(ps, "ew545_gamen_glow") ||
                 dx_prefix(ps, "ew551_gamen_glow") || dx_prefix(ps, "ew592_gamen_glow") ||
                 /* Misty Explosion has a ramp on both sides of the cut. */
                 dx_prefix(ps, "ew802_gamen_glow") || dx_prefix(ps, "ew802_gamen_bom"))) ||
               (dx_prefix(ps, "ew712_bg_gradation") && dx_prefix(r, "gradation")) ||
               /* Phantom Force shares this emitter between both turns.
                * Only the charge uses a camera-space violet gradient. */
               (dx_prefix(ps, "ew566_bg_gradation") && dx_prefix(r, "gradation1") &&
                SW(st, DX_W_PLACE) && dx_prefix((u8*)SW(st, DX_W_PLACE), "move-10566"));
    u32 obi = dx_prefix(ps, "ew550_cam_obi") || dx_prefix(ps, "ew551_cam_obi");
    if (ice) {
        if (dx_prefix(r, "ground") && S16(r, R_MESH) < 0 && S16(r, R_TEX) < 0) return 1;
        if (!dx_prefix(r, "haikei")) return 0;
    } else if (obi) {
        if (!dx_prefix(r, "fire_last")) return 0;
    } else if (!glow && !(dx_prefix(ps, "ew575_shadow_bg") || dx_prefix(ps, "ew590_shadow_bg"))) return 0;
    if (e->first_p < 0) return 1;
    p = &w->pool[e->first_p];
    dx_look(e, r, p, &look);
    if (dx_exact) {   /* (the file's colours are in linear light now; this gradient goes through the combiner) */
        u32 k;
        for (k = 0; k < 3; k++) { look.c0[k] = dxl_dis(look.c0[k]); look.c1[k] = dxl_dis(look.c1[k]); }
    }
    if (ice || glow) {
        /* The screen ramps carry different warm, cold and violet tint pairs.
         * Project across the entire width and fade from a transparent edge. */
        layer->gradient = r;
        layer->tint = look;
        layer->tint.fade *= dx_smooth((f32)(p->life - p->age) / 12.0f);
    } else {
        f32 a = dx_clamp01(look.a0 * look.fade);
        if (!obi && p->size[1] > 0.0f) a *= dx_clamp01(look.size[1] / p->size[1]);
        if (a > layer->matte) layer->matte = a;
    }
    return 1;
}

/* Distances into the viewport are measured from the outer edge in units of
 * half the image height. This keeps a constant opening across cuts, camera
 * zooms, aspect ratios and render scales. No matte writes to scene depth. */
static void dx_screen_draw(DxScreenLayer* layer, void* cobj, u8* blob)
{
    f32 fov = 40.0f, aspect = 4.0f / 3.0f, z, h, x, angle;
    f32 uv[3][2] = { { 0 } }, q[3];
    u8 c0[4] = { 0 }, c1[4] = { 0 };
    u32 i, j, side;
    if (!layer->gradient && layer->matte <= 0.004f) return;
    HSD_CObjGetPerspective(cobj, &fov, &aspect);
    if (!(fov > 1.0f && fov < 175.0f && aspect > 0.0f)) return;
    angle = fov * (DX_TAU / 720.0f);
    z = 1.0f + HSD_CObjGetNear(cobj) * 1.25f;
    h = z * dx_sin(angle) / dx_cos(angle);
    x = h * aspect * 1.015f;
    q[2] = -z;
    if (layer->gradient) {
        DxLook* a = &layer->tint;
        u8* tex[3];
        dx_slots(layer->gradient, blob, tex);
        dx_material(layer->gradient, blob, tex, 0);
        GXSetZMode(0, 7, 0);
        for (i = 0; i < 3; ++i) { c0[i] = dx_u8(a->c0[i]); c1[i] = dx_u8(a->c1[i]); }
        c1[3] = dx_u8(a->a1);
        GXBegin(0x80, 7, 16);
        for (i = 0; i < 4; ++i) for (j = 0; j < 4; ++j) {
            f32 t = (f32)(i + (j >> 1)) * 0.25f;
            q[0] = (j == 1 || j == 2) ? x : -x;
            q[1] = h * (0.08f - 1.10f * t);
            c0[3] = dx_u8(0.5f * a->a0 * a->fade * dx_smooth(t));
            uv[0][0] = 0.5f;
            uv[0][1] = t;
            dx_emit_vertex(q, c0, c1, uv);
        }
        GXEnd();
    }
    if (layer->matte > 0.004f) {
        for (i = 0; i < 4; ++i) c0[i] = c1[i] = 0;
        /* Preserve the opaque outer rim and feather its inner boundary.
         * Two strips take at most 6.5% of the frame on each side. */
        dm_flat_pass(0, 0);
        GXBegin(0x80, 7, 16);
        for (side = 0; side < 2; ++side) for (i = 0; i < 2; ++i) for (j = 0; j < 4; ++j) {
            u32 k = i + (j >> 1);
            f32 d = k == 0 ? -0.02f : (k == 1 ? 0.102f : 0.13f) * layer->matte;
            q[0] = (j == 1 || j == 2) ? x : -x;
            q[1] = (side ? -h : h) * (1.0f - d);
            c0[3] = k == 2 ? 0 : dx_u8(layer->matte);
            dx_emit_vertex(q, c0, c1, uv);
        }
        GXEnd();
    }
}

/* Magma Storm's black sky emitter is centred on the lens. Its half-dome
 * rim should blend into the arena, never bisect a battler. Render the
 * animated darkening behind the fire with a smooth screen-space falloff. */
static void dx_magma_sky(void* cobj, DxWork* w, DxInst* e, u8* r)
{
    DxLook a;
    f32 fov, aspect, h, z, alpha, uv[3][2] = { { 0 } }, q[3];
    u8 c[4] = { 0 };
    u32 i, j;
    if (e->first_p < 0) return;
    dx_look(e, r, &w->pool[e->first_p], &a);
    alpha = dx_clamp01(a.a0 * a.fade);
    if (alpha < 0.004f) return;
    HSD_CObjGetPerspective(cobj, &fov, &aspect);
    if (!(fov > 1.0f && fov < 175.0f && aspect > 0.0f)) return;
    fov *= DX_TAU / 720.0f;
    z = 1.0f + HSD_CObjGetNear(cobj) * 1.25f;
    h = z * dx_sin(fov) / dx_cos(fov);
    dx_set_indexed(0);
    dm_flat_pass(0, 0);
    q[2] = -z;
    GXBegin(0x80, 7, 32);
    for (i = 0; i < 8; ++i) for (j = 0; j < 4; ++j) {
        f32 t = (f32)(i + (j >> 1)) * 0.125f;
        q[0] = h * aspect * ((j == 1 || j == 2) ? 1.02f : -1.02f);
        q[1] = h * (1.02f - 1.55f * t);
        c[3] = dx_u8(0.86f * alpha * dx_smooth(1.0f - t));
        dx_emit_vertex(q, c, c, uv);
    }
    GXEnd();
}

/* The storm, the lightning and the light every giant has round it (host/gen8_dmxaura.inc): runs behind the moves', drawn before
 * them, in the same passes; each set as far as a script leaves it there (command 38). */
extern f32 colo_dynamax_aura_level(u32 a, u32 part);
extern u32 colo_dynamax_storm_first(u32 a, f32 eye);
extern void colo_dynamax_storm_view(u32 a, const f32* view, const f32* eye, f32 fov, f32 aspect);
static u32 dx_storm_early;      /* the giants whose storm this pass has drawn before the other players' pictures, a bit each */
static void dx_draw_auras(DxWork* w, void* dispCam, f32 view[3][4], u32 early)
{
    u32 ri, i, k, q, passes;
    for (ri = DX_RUNS; ri < DX_STAGES; ri++) {
        u8* st = dx_stage(ri);
        DxRun* run = &w->run[ri];
        u8 *blob = (u8*)SW(st, DX_W_BLOB), *ents;
        const u32 now = colo_retrace_count(), hdr = SW(st, DX_W_HDR);
        f32 cp[3];
        s32 g;
        if (!SW(st, DX_W_ON) || !dx_started[ri]) continue;
        for (k = 0; k < 3; k++) cp[k] = -(view[0][k] * view[0][3] + view[1][k] * view[1][3] + view[2][k] * view[2][3]);
        if (early) {
            if (!colo_dynamax_storm_first(ri - DX_RUNS, cp[1])) continue;
            dx_storm_early |= 1u << (ri - DX_RUNS);
        } else if (dx_storm_early >> (ri - DX_RUNS) & 1) continue;
        g = colo_gmm_pass(ri, 2, dispCam, now, dx_last_frame_drawn[ri], cp);
        if (g == 0 || (g < 0 && dx_last_frame_drawn[ri] == now && dx_last_run_frame[ri] == (s32)run->frame)) continue;
        dx_last_frame_drawn[ri] = now;
        dx_last_run_frame[ri] = (s32)run->frame;
        dx_take_view(run, view);
        dx_run_modes(st);
        if (SW(st, DX_W_HIDE) || !dx_exact) continue;
        {
            extern void HSD_CObjGetPerspective(void*, f32*, f32*);
            f32 fov = 40.0f, aspect = 1.333f;
            HSD_CObjGetPerspective(HSD_CObjGetCurrent(), &fov, &aspect);
            colo_dynamax_storm_view(ri - DX_RUNS, view[0], cp, fov, aspect);
        }
        dx_dbg_mode = 0;
        dx_near_fade = (hdr >> 30) & 1;
        dx_zpull = 1.0f;
        dx_fade_fix = 1;
        dx_hdr_max = (f32)(hdr & 0xFFF) / 100.0f;
        dx_new_page(ri, 0);
        dx_swarm_span = dx_bolt_span = 0.0f;
        run->dunit = SF(st, DX_W_VUNIT);
        if (!dx_drawing) dx_begin();
        dxl_begin(); dxl_ri = ri;
        ents = (u8*)SW(st, DX_W_PLACE_BASE) + U32((u8*)SW(st, DX_W_PLACE), 0x24);
        for (q = 0, passes = run->passes | 1u << 5; passes >> q; q++) {   /* (the low passes first, as a move's. It was the pass the last move had ended
                                                                            * with: a giant had no storm until its first move, or after one that ends late) */
            if (!(passes >> q & 1)) continue;
            dxl_pass = q;
            for (i = 0; i < DX_SETS; i++) {
                DxSet* s = &run->set[i];
                s16 t;
                if (!s->on) continue;
                dxl_level = colo_dynamax_aura_level(ri - DX_RUNS, U16(ents + 0x50 * s->entry, 0x3A) & 0xFFF);
                if (dxl_level < 0.004f) continue;
                for (t = s->tops; t >= 0; t = w->inst[t].next) dx_draw_inst(w, run, t, blob, view);
            }
        }
        dxl_level = 1.0f;
        dxl_leave();
        dx_set_indexed(0);
    }
}

/* A move's own sky round the field, before a giant (dxq_dome): the giant, its storm and its light are inside it, so it comes before those. (With the rest of its
 * move it lay over them: of the storm the red clouds alone were left, which are a model, and of the light on the floor its gleam on the toes.) */
static u32 dx_skies;            /* the runs whose sky this pass has drawn already, a bit each */
static u32 dx_has_sky(DxWork* w, u32 ri)
{
    u32 i;
    if (!SW(dx_stage(ri), DX_W_ON) || !dx_started[ri]) return 0;
    for (i = 0; i < DX_SETS; i++) if (w->run[ri].set[i].on && w->run[ri].set[i].shell[0] > 0.0f) return 1;
    return 0;
}
static void dx_draw_skies(DxWork* w, void* dispCam, f32 view[3][4])
{
    u32 ri, i, k, q, passes;
    dx_skies = 0;
    for (ri = 0; ri < DX_RUNS; ri++) {
        u8* st = dx_stage(ri);
        DxRun* run = &w->run[ri];
        u8* blob = (u8*)SW(st, DX_W_BLOB);
        const void* want = (void*)SW(st, DX_W_CAMERA);
        const u32 now = colo_retrace_count(), hdr = SW(st, DX_W_HDR);
        f32 cp[3];
        s32 g;
        if (!dx_has_sky(w, ri) || !SW(st, DX_W_PICS) || SW(st, DX_W_HIDE)) continue;
        for (k = 0; k < 3; k++) cp[k] = -(view[0][k] * view[0][3] + view[1][k] * view[1][3] + view[2][k] * view[2][3]);
        g = colo_gmm_pass(ri, SW(st, DX_W_MODE), dispCam, now, dx_last_frame_drawn[ri], cp);         /* (as colo_dmxfx_draw asks for all of it) */
        if (g == 0 || (g < 0 && (want ? want != dispCam : dx_last_frame_drawn[ri] == now && !(g == -2 && dx_last_run_frame[ri] != (s32)run->frame)))) continue;
        dx_run_modes(st);
        if (!dx_exact) continue;
        dx_skies |= 1u << ri;
        dx_take_view(run, view);
        dx_dbg_mode = 0;
        dx_near_fade = (hdr >> 30) & 1;
        dx_zpull = 1.0f - 0.002f * (f32)((hdr >> 23) & 7);
        dx_fade_fix = !(hdr >> 31);
        if (hdr & 0xFFF) dx_hdr_max = (f32)(hdr & 0xFFF) / 100.0f;
        dx_new_page(ri, 0);
        dx_swarm_span = dx_bolt_span = 0.0f;
        run->dunit = SF(st, DX_W_UG);
        if (!dx_drawing) dx_begin();
        dxl_begin(); dxl_ri = ri; dxl_tell(ri, blob);
        for (q = 0, passes = run->passes | 1u << 5; passes >> q; q++) {
            if (!(passes >> q & 1)) continue;
            dxl_pass = q;
            for (i = 0; i < DX_SETS; i++) {
                DxSet* s = &run->set[i];
                s16 t;
                if (s->on && s->shell[0] > 0.0f && !SW(st, DX_W_FREE)) for (t = s->tops; t >= 0; t = w->inst[t].next) dx_draw_inst(w, run, t, blob, view);
            }
        }
        dxl_leave();
        dx_set_indexed(0);
        dx_zpull = 1.0f;
    }
}

/* The giants' storms before the pictures of the other players of effects (port_src/xd/pbrfx.c; a Z-Move's: port_src/xd/zfx.inc, after its stage): nothing
 * seen through has a depth, so what is drawn last lies over the rest, and the storm lay over the water ball that a giant stood in. It is a level
 * sheet, so for an eye below it all that is below it is before it (colo_dynamax_storm_first, host/gen8_dmxaura.inc); the others come after them. */
void colo_dmxfx_storms(void* cobj, void* dispCam)
{
    DxWork* w;
    f32 view[3][4];
    u32 ri;
    if (!colo_dmxfx_stage() || !cobj || !colo_dmxfx_playing() || !(w = dx_w())) return;
    for (ri = 0; ri < DX_RUNS; ri++) if (dx_has_sky(w, ri)) return;        /* (first that sky: colo_dmxfx_draw) */
    HSD_CObjGetViewingMtx(cobj, view);
    dx_draw_auras(w, dispCam, view, 1);
    dx_done();
}

void colo_dmxfx_draw(void* cobj, void* dispCam)
{
    DxWork* w;
    f32 view[3][4];
    u32 ri, i;
    u8* st0 = colo_dmxfx_stage();
    if (!st0 || !cobj || !colo_dmxfx_playing() || !(w = dx_w())) return;
    colo_dmxfx_note(100, (u32)dispCam, (u32)cobj, colo_retrace_count());   /* (a test's view: the passes) */
    HSD_CObjGetViewingMtx(cobj, view);
    dx_draw_skies(w, dispCam, view);
    dx_draw_auras(w, dispCam, view, 0);
    dx_storm_early = 0;
    for (ri = 0; ri < DX_RUNS; ri++) {
        u8* st = dx_stage(ri);
        DxRun* run = &w->run[ri];
        u8* blob = (u8*)SW(st, DX_W_BLOB);
        void* want = (void*)SW(st, DX_W_CAMERA);
        u32 now = colo_retrace_count();
        DxScreenLayer layer = { 0 };
        if (!SW(st, DX_W_ON) || (!SW(st, DX_W_PICS) && !dm_key(ri)) || !dx_started[ri]) continue;
        {   /* (a move's or a return's run is drawn in the pass of the camera its shots hold, every
             *  such pass, not only in the first pass of a retrace: the game can render a second view in the same
             *  retrace, and the run then went missing from the frame shown: it flickered. The host
             *  decides (colo_gmm_pass: -1 = the rule before) and can log the passes) */
            f32 cp[3];
            u32 k;
            s32 g;
            for (k = 0; k < 3; k++) cp[k] = -(view[0][k] * view[0][3] + view[1][k] * view[1][3] + view[2][k] * view[2][3]);
            g = colo_gmm_pass(ri, SW(st, DX_W_MODE), dispCam, now, dx_last_frame_drawn[ri], cp);
            if (g == 0) continue;
            /* (g -2: the rule before, but a pass in a retrace already drawn draws again when the run's frame moved
             *  on since: on the real clock the game can update and render twice in one retrace, and the second
             *  frame shown then had no particles and no darkening: the returns flickered) */
            if (g < 0 && (want ? want != dispCam : (dx_last_frame_drawn[ri] == now &&
                !(g == -2 && dx_last_run_frame[ri] != (s32)run->frame) &&
                !(SW(st, DX_W_MODE) == 1 && colo_xd_max_new_pass())))) continue;
        }
        dx_last_frame_drawn[ri] = now;
        dx_last_run_frame[ri] = (s32)run->frame;
        dx_take_view(run, view);
        dxc_update(ri, run, st, cobj);
        if (SW(st, DX_W_HIDE)) continue;
        if (dm_key(ri)) {   /* the move's models, solid, before its particles */
            if (!dx_drawing) dx_begin();
            dm_draw(ri, run, view);
            dx_begin();
            dm_draw_back(ri, run, view);
        }
        if (!SW(st, DX_W_PICS)) { dx_run_modes(st); dxp_draw(ri, run, view); if (dm_key(ri)) dm_draw_front(ri, run, view); continue; }
        if (SW(st, DX_W_MODE) == 1) {
            f32 fov=0, aspect=0;
            HSD_CObjGetPerspective(cobj,&fov,&aspect);
            if(colo_xd_max_draw(view,fov,aspect,HSD_CObjGetNear(cobj),HSD_CObjGetFar(cobj)))continue;
        }
        dx_dbg_mode = (SW(st, DX_W_HDR) >> 28) & 3;   /* (a test's view: 1 every particle solid white, 2 no depth test) */
        dx_near_fade = (SW(st, DX_W_HDR) >> 30) & 1;
        dx_zpull = SW(st, DX_W_MODE) == 1 ? 1.0f : 1.0f - 0.002f * (f32)((SW(st, DX_W_HDR) >> 23) & 7);
        dx_fade_fix = !(SW(st, DX_W_HDR) >> 31);      /* (COLO_GMAXMOVES_FADE=0: the fade folded into a threshold, as before) */
        if (SW(st, DX_W_HDR) & 0xFFF) dx_hdr_max = (f32)(SW(st, DX_W_HDR) & 0xFFF) / 100.0f;
        dx_budget = ((SW(st, DX_W_HDR) >> 12) & 0x7FF) * 256u;   /* (bits 12-22; 27 is the track stride) */
        if (!dx_budget) dx_budget = 12000;
        dx_run_modes(st);
        dx_new_page(ri, dx_exact ? 0 : SW(st, DX_W_MODE));
        dx_swarm_span = dx_bolt_span = 0.0f;
        if (dx_page) {
            u8* key = dm_key(ri);
            f32 width = SF(st, DX_W_UG) * 180.0f;
            dx_near_z = HSD_CObjGetNear(cobj);
            dx_near_scale = 1.0f / (width > 18.0f ? 18.0f : width < 3.0f ? 3.0f : width);
            dx_masks_ready = 0;
            if (key) {
                f32 x = SF(st, DX_W_TFEET) - SF(st, DX_W_OG);
                f32 z = SF(st, DX_W_TFEET + 2) - SF(st, DX_W_OG + 2);
                f32 gap = dx_sqrt(x * x + z * z);
                f32 span = gap < 55.0f ? 55.0f : gap > 145.0f ? 145.0f : gap;
                if (dx_prefix(key, "max-bug") || dx_prefix(key, "gmax-befuddle")) dx_swarm_span = span;
                if (dx_prefix(key, "max-electric") || dx_prefix(key, "gmax-voltcrash")) dx_bolt_span = span;
            }
        }
        if (!dx_exact) {
            u32 dm = 0, dq = 0, room;
            for (i = 0; i < DX_SETS; i++) {
                DxSet* s2 = &run->set[i];
                s16 t2;
                if (!s2->on) continue;
                for (t2 = s2->tops; t2 >= 0; t2 = w->inst[t2].next) dx_demand_inst(w, t2, blob, &dm, &dq);
            }
            dx_stride_quad = dq > dx_budget / 2 ? (dq + dx_budget / 2 - 1) / (dx_budget / 2) : 1;
            room = dx_budget - (dq / dx_stride_quad < dx_budget ? dq / dx_stride_quad : dx_budget - 1);
            dx_stride_mesh = !dx_page && dm > room ? (dm + room - 1) / room : 1;
            if (dx_page) dx_select_meshes();
        }
        run->dunit = SW(st, DX_W_MODE) == 1 ? 0.0f : SF(st, DX_W_UG);   /* (the entrance: its snapshot's fades, in the set's own size) */
        if (dx_max_script(st)) {                /* (Sword's own fades: by the centimetre where the picture is) */
            if (SF(st, DX_W_VUNIT) > 0.0f) run->dunit = SF(st, DX_W_VUNIT);
            else if (SW(st, DX_W_MODE) == 1) run->dunit = run->frame < DX_GIANT_FROM ? SF(st, DX_W_UT) : SF(st, DX_W_UG);
        }
        if (!dx_drawing) dx_begin();
        if (dx_dbg_mode == 4) {   /* (a test's view: a white square in the middle of the view, 20 ahead) */
            static const f32 sq[4][3] = { { -3.0f, 3.0f, -20.0f }, { 3.0f, 3.0f, -20.0f }, { 3.0f, -3.0f, -20.0f }, { -3.0f, -3.0f, -20.0f } };
            static const u8 wc[4] = { 255, 255, 255, 255 };
            f32 uv0[3][2] = { { 0, 0 }, { 0, 0 }, { 0, 0 } };
            u32 q;
            GXSetNumTexGens(0);
            GXSetTevOrder(0, 0xFF, 0xFF, 0xFF); GXSetTevDirect(0); GXSetTevSwapMode(0, 0, 0); GXSetTevKAlphaSel(0, 0);
            GXSetTevColorIn(0, CC_ZERO, CC_ZERO, CC_ZERO, CC_ONE);
            GXSetTevAlphaIn(0, CA_ZERO, CA_ZERO, CA_ZERO, CA_KONST);
            GXSetTevColorOp(0, 0, 0, 0, 1, TEV_PREV); GXSetTevAlphaOp(0, 0, 0, 0, 1, TEV_PREV);
            GXSetNumTevStages(1);
            GXSetBlendMode(1, 4, 5, 0);
            GXSetZMode(0, 7, 0);
            GXSetAlphaCompare(7, 0, 0, 7, 0);
            GXBegin(0x80, 7, 4);
            for (q = 0; q < 4; q++) dx_emit_vertex(sq[q], wc, wc, uv0);
            GXEnd();
        }
        if (dx_exact) { dxl_begin(); dxl_ri = ri; dxl_tell(ri, blob); dxl_lamps(w, run, ri, blob, view); }
        dx_dbg_seen = dx_dbg_front = dx_dbg_verts = 0;
        if (dx_dbg_mode == 3 && (run->frame % 60) == 0) dx_dbg_notes = 6;
        u32 passes = dx_exact ? run->passes | 1u << 5 : 1, first = 1, q;
        for (q = 0; passes >> q; q++) {                 /* the low passes first, each over all the sets */
        if (!(passes >> q & 1)) continue;
        dxl_pass = q;
        for (i = 0; i < DX_SETS; i++) {
            DxSet* s = &run->set[i];
            s16 t;
            if (!s->on || (SW(st, DX_W_FREE) && !s->hung) || ((dx_skies >> ri & 1) && s->shell[0] > 0.0f)) continue;
            u8* ps = dx_pset(blob, s->pset);
            for (t = s->tops; t >= 0; t = w->inst[t].next) {
                DxInst* e = &w->inst[t];
                if (dx_exact) { dx_draw_inst(w, run, t, blob, view); continue; }   /* (the special cases below fitted these to the picture by hand) */
                if (dx_prefix(ps, "ew463_BG") && SW(st, DX_W_PLACE) && dx_prefix((u8*)SW(st, DX_W_PLACE), "move-463")) {
                    if (!first) continue;
                    if (dx_exact) dxl_leave();
                    dx_magma_sky(cobj, w, e, dx_rec(blob, e->rec));
                    continue;
                }
                if ((dx_prefix(ps, "ew5") || dx_prefix(ps, "ew712_bg_gradation") || dx_prefix(ps, "ew802_gamen_")) &&
                    dx_screen_emitter(&layer, w, e, dx_rec(blob, e->rec), ps, st)) continue;
                if (dx_prefix(ps, "ew575_balloon") || dx_prefix(ps, "ew575_moji") ||
                    dx_prefix(ps, "ew590_at_mark") || dx_prefix(ps, "ew590_at_moji"))
                    dx_screen_card(cobj, st, blob, w, run, t, view, dx_prefix(ps, "ew575_"));
                else dx_draw_inst(w, run, t, blob, view);
            }
        }
        first = 0;
        }
        if (dx_exact) { dxl_sheet(ri, run); dxl_leave(); }
        dx_set_indexed(0);
        mc_draw(ri,st,run,view);
        xdprop_draw(ri,st,run,view);
        dx_screen_draw(&layer, cobj, blob);
        SW(st, DX_W_DBG_DRAWN) = (dx_dbg_seen > 0xFFFF ? 0xFFFF : dx_dbg_seen) << 16 | (dx_dbg_verts / 16 > 0xFFFF ? 0xFFFF : dx_dbg_verts / 16);
        dxp_draw(ri, run, view);                        /* (streaks, trail, negative: over all of it) */
        if (dm_key(ri)) dm_draw_front(ri, run, view);   /* (the move's fades over its particles) */
        dx_zpull = 1.0f;
    }
    dx_done();
}

/* ---- Sword's shots: the battle's camera held to the host's eye, target and field of view ---- */
extern u8 colo_mega_camera_scripted;
extern u8 cameraSetType(u8 type);
extern void cameraSetPosition(f32* pos);
extern void cameraSetTargetPos(f32* pos);
extern void cameraSetTargetOfs(f32* ofs);
extern void cameraSetFov(f32 fov);
extern f32 cameraGetFov(void);
extern void cameraMoveStop(void);
extern void cameraUpdate(void);
extern void cameraGetPosition(f32* pos);
extern void cameraGetTargetPos(f32* pos);
extern void cameraGetTargetOfs(f32* ofs);
static u8 dx_cam_held, dx_attack_saved;
static f32 dx_cam_fov, dx_pre_eye[3], dx_pre_at[3], dx_pre_ofs[3];
extern u8 colo_camera_given_back;   /* (patches/series-xd/947: the battle's own shot goes on, for this is its view) */
void colo_dmxfx_camera(void)
{
    u32 ri;
    u8* st0 = colo_dmxfx_stage();
    if (!st0) return;
    for (ri = 0; ri < DX_RUNS; ri++) {
        u8* st = dx_stage(ri);
        u32 on = SW(st, DX_W_CAM_ON);
        if (on == 2) {
            SW(st, DX_W_CAM_ON) = 0;
            if (dx_cam_held) {
                dx_cam_held = 0;
                cameraSetFov(dx_cam_fov);
                if (dx_attack_saved) {
                    /* The result message can hold this camera for a second.
                     * Pair the battle lens with its own eye and target.
                     * The flag goes first: while it is up a giant is not framed (host/gen8_dmxcam.inc), and this one
                     * picture showed the roof, the game's own camera from a giant's feet up to its head. */
                    colo_mega_camera_scripted = 0;
                    cameraMoveStop();
                    cameraSetType(2);
                    cameraSetTargetOfs(dx_pre_ofs);
                    cameraSetTargetPos(dx_pre_at);
                    cameraSetPosition(dx_pre_eye);
                    cameraUpdate();
                    colo_camera_given_back = 1;
                    dx_attack_saved = 0;
                }
                colo_mega_camera_scripted = 0;
            }
            continue;
        }
        if (on != 1) continue;
        {
            f32 e[3], a[3], none[3] = { 0.0f, 0.0f, 0.0f };
            u32 k;
            if (!dx_cam_held) {
                dx_cam_held = 1;
                dx_cam_fov = cameraGetFov();
                dx_attack_saved = SW(st, DX_W_MODE) == 3;
                if (dx_attack_saved) {
                    cameraGetPosition(dx_pre_eye);
                    cameraGetTargetPos(dx_pre_at);
                    cameraGetTargetOfs(dx_pre_ofs);
                }
                colo_mega_camera_scripted = 1;
            }
            cameraMoveStop();   /* (each step: a move's own XD camera moves would take it back) */
            for (k = 0; k < 3; k++) { e[k] = SF(st, DX_W_CAM_EYE + k); a[k] = SF(st, DX_W_CAM_AT + k); }
            cameraSetType(2);
            cameraSetTargetOfs(none);
            cameraSetTargetPos(a);
            cameraSetPosition(e);
            cameraSetFov(SF(st, DX_W_CAM_FOV));
            cameraUpdate();
        }
    }
}

/* ---- for the host: how far a model's joints reach across (x, z) from its root joint, in the world's units ---- */
#define DJ_NEXT(j) (*(void**)((u8*)(j) + 0x08))
#define DJ_CHILD(j) (*(void**)((u8*)(j) + 0x10))
extern void GSmodelUpdate(void* model);
extern void HSD_JObjSetupMatrixSub(void* jobj);
static void dx_reach(void* j, f32 cx, f32 cz, f32* best, f32 limit2)
{
    while (j) {
        f32* m = (f32*)((u8*)j + 0x44);
        f32 dx, dz, d;
        if (!(U32(j, 0x14) & 0x800000) && (U32(j, 0x14) & 0x40)) HSD_JObjSetupMatrixSub(j);
        dx = m[3] - cx; dz = m[11] - cz;
        d = dx * dx + dz * dz;
        if (d > *best && (limit2 == 0 || d <= limit2)) *best = d;
        if (DJ_CHILD(j)) dx_reach(DJ_CHILD(j), cx, cz, best, limit2);
        j = DJ_NEXT(j);
    }
}
f32 colo_model_radius_within(void* model, f32 limit)
{
    void* jobj;
    f32* root;
    f32 best = 0.0f;
    if (!model) return 0.0f;
    GSmodelUpdate(model);
    jobj = *(void**)((u8*)model + ((U32(model, 0) & 0x80) ? 0x14 : 0x0C));
    if (!jobj) return 0.0f;
    root = (f32*)((u8*)jobj + 0x44);
    dx_reach(jobj, root[3], root[11], &best, limit * limit);
    return dx_sqrt(best);
}
f32 colo_model_joint_radius(void* model)
{
    return colo_model_radius_within(model, 0.0f);
}

/* a model's joints' lowest (what 0) or highest (1) height in the world now */
static void dx_span(void* j, f32* lo, f32* hi, u32* n)
{
    while (j) {
        f32* m = (f32*)((u8*)j + 0x44);
        if (!(U32(j, 0x14) & 0x800000) && (U32(j, 0x14) & 0x40)) HSD_JObjSetupMatrixSub(j);
        if (*n == 0 || m[7] < *lo) *lo = m[7];
        if (*n == 0 || m[7] > *hi) *hi = m[7];
        (*n)++;
        if (DJ_CHILD(j)) dx_span(DJ_CHILD(j), lo, hi, n);
        j = DJ_NEXT(j);
    }
}
f32 colo_model_joint_span(void* model, u32 what)
{
    void* jobj;
    f32 lo = 0.0f, hi = 0.0f;
    u32 n = 0;
    if (!model) return 0.0f;
    GSmodelUpdate(model);
    jobj = *(void**)((u8*)model + ((U32(model, 0) & 0x80) ? 0x14 : 0x0C));
    if (!jobj) return 0.0f;
    dx_span(jobj, &lo, &hi, &n);
    {
        /* Match colo_model_joint_height's mesh estimate at the current animation scale. */
        extern f32 colo_battle_proxy_height(void* model);
        f32 proxy = colo_battle_proxy_height(model);
        if (proxy > 0.0f) {
            f32* root = (f32*)((u8*)jobj + 0x44);
            f32 s = dx_sqrt(root[0] * root[0] + root[4] * root[4] + root[8] * root[8]);
            if (s > 0.0001f) return root[7] + (what ? proxy * s : 0.0f);
        }
    }
    return what ? hi : lo;
}
