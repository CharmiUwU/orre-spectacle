/* Dynamax's particle effects: what the host (host/gen8_dmxfx.inc) and the player (port_src/xd/dmxfx.c, compiled like
 * game code) share, in the port's low memory, big-endian as the game's own: one stage of DX_STAGE_WORDS 32-bit words
 * per run (u32 or f32 by the word), written by the host each step before the player's step, and a few words the player
 * writes back. Positions are XD's world (GameCube units); "Sword units" are the script's centimetres. */
#ifndef GEN8_DMXFX_SHARE_H
#define GEN8_DMXFX_SHARE_H
/* Move model stage word 6 holds an optional vertex array. A GX pass gets a fresh
 * page for its particle meshes because geometry packets play back after the pass. */
enum {
    DM_PARTICLE_RING = 6,
    DX_VERTEX_BYTES = 44, DX_VERTEX_COUNT = 24576, DX_INDEX_COUNT = 73728,
    DX_VERTEX_PAGES = 4, DX_MASK_SIZE = 64 * 64, DX_PAGE_SIZE = DX_VERTEX_BYTES * DX_VERTEX_COUNT + 2 * DX_MASK_SIZE
};
enum {
    DX_RUNS = 2,
    DX_W_ON = 0,        /* 1 plays; 0 none (the host clears it once the player says done) */
    DX_W_BLOB,          /* the key's MPTC version 2 file (its pictures where the host put them), a game address */
    DX_W_PLACE,         /* the key's entry in the placements (DMPL v2), a game address */
    DX_W_PLACE_BASE,    /* the placements' start (DMPL offsets are from it) */
    DX_W_START,         /* the script frame the player starts at (the run's own frame counter goes on from it) */
    DX_W_TSIZE,         /* the target's size: 62 a giant, 63 not */
    DX_W_MODE,          /* 1 the entrance (Sword's preview stage: trainer + ball + giant), 2 a return, 3 a move */
    DX_W_PICS,          /* 1 its pictures at full size, 2 at half size, 0 none (then nothing is drawn) */
    DX_W_OT,            /* 3: the trainer's frame origin (its feet) */
    DX_W_UT = DX_W_OT + 3,   /* XD units per Sword unit about the trainer */
    DX_W_OG,            /* 3: the giant's feet */
    DX_W_UG = DX_W_OG + 3,   /* XD units per Sword unit about the giant */
    DX_W_EX,            /* 3: the stage's axes: x (the trainer's left), y up, z (toward the field's middle) */
    DX_W_EY = DX_W_EX + 3,
    DX_W_EZ = DX_W_EY + 3,
    DX_W_HNOW = DX_W_EZ + 3,  /* the Pokemon's joint height as drawn now */
    DX_W_HFULL,         /* its joint height as a giant */
    DX_W_FEET,          /* 3: the Pokemon's feet now */
    DX_W_TFEET = DX_W_FEET + 3,   /* 3: the target's feet (moves) */
    DX_W_THEIGHT = DX_W_TFEET + 3,
    DX_W_TEZ,           /* 3: the target's forward */
    DX_W_CAMERA = DX_W_TEZ + 3,   /* the camera (a GScamera) whose pass draws it; 0 the first pass of a frame */
    DX_W_STOP,          /* 1: stop every set now (emission ends; what lives plays out) */
    DX_W_HIDE,          /* 1: draw nothing (the host hides it) */
    DX_W_SEED,
    /* the player's */
    DX_W_FRAME,         /* its script frame now */
    DX_W_DONE,          /* 1 once every set has ended and no particle lives */
    DX_W_LIVE,          /* particles alive */
    DX_W_PEAK,          /* the most particles alive at once in the run */
    DX_W_EMITTERS,      /* emitter instances alive */
    DX_W_DROPPED,       /* particles not made: the pool was full */
    DX_W_SETS,          /* sets started */
    /* the camera (Sword's shots, worked out by the host from its schedule; the player holds XD's camera to it) */
    DX_W_CAM_ON,        /* 1 hold the battle's camera to eye/target/fov; 2 let it go */
    DX_W_CAM_EYE,       /* 3 */
    DX_W_CAM_AT = DX_W_CAM_EYE + 3,  /* 3 */
    DX_W_CAM_FOV = DX_W_CAM_AT + 3,
    DX_W_HDR,           /* the most a colour over 1 is drawn up to (in hundredths), the rest of the hue kept */
    DX_W_DBG_SET,       /* (a test's view) the set with the most particles now: its entry, its particles, its place and size */
    DX_W_DBG_N,
    DX_W_DBG_P,         /* 3 */
    DX_W_DBG_S = DX_W_DBG_P + 3,
    DX_W_DBG_DRAWN,     /* (a test's view) the last draw: particles seen (alpha over 0) << 16 | of those, in front of the eye */
    DX_STAGE_WORDS = 64
};
#endif
