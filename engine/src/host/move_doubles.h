/* What the players of a move know in a battle of two against two (host/move_doubles.inc). In a battle of one against one all
 * of it is 0, and nothing of the moves is done in another way there. */
enum { MVD_MORE = 3,                /* the further targets a move can have: the second foe and the user's partner; all three others */
       MVD_SETS = 64 };             /* (the player's DX_SETS) */
#include "xd_move_doubles.inc"
typedef struct {                    /* a further target, and while it is its turn the first one (mvd_turn) */
    gptr actor,hidden;
    MvActor a;
    u32 hit_index;
    f32 touch;
    u8 done,friends,giant,self;
    u8 hits;                        /* (never changes places) it will be hit, as far as the rules say before their time */
} MvdTarget;
static struct {
    u8 on,kind,script;              /* a battle of two against two; what the move is aimed at (mvd_moves), 7 when the game has its user for the target; its script is in the tables */
    u8 whom;                        /* what it is aimed at by the games' own table: 6 the own team, 8 all, 10 the field, 11 the foes' side, 12 the own side .. */
    u8 wide;                        /* on several, or on the field: laid straight over the field, not from the one to the other */
    u8 aside;                       /* the script of a move on several leaves the user as it stands, and it is turned to the middle of those it strikes (mvd_aim) */
    u8 cam;                         /* the picture is ours, not the battle's (as of the last tick) */
    s16 early;                      /* whom the script takes away up to this tick is gone from the first on (mvd_opens) */
    s16 cut,there;                  /* our picture cut to one of them at that tick, and the script's glide is there at this (mvd_alone) */
    s16 back;                       /* the tick on which the script goes back to the battle's view and has back who was away; -1 */
    u8 closed;                      /* it is over, and everybody is shown again: the camera goes on the next tick */
    u8 n,at;                        /* the further targets; whose turn it is to be mvp.a[1], 0 the first one's */
    u32 hide0,hide1,turn0,turn1;    /* its rows in the tables */
    MvdTarget more[MVD_MORE];
    u8 of[MVD_SETS];                /* whose each entry of the run's placements is */
} mvd;
/* who takes no part and is out of which of our views (mvd_veiled), and whether the dry run that found them had the camera's side changed */
enum { MVD_VEILS = 24 };
static struct { int n,flip; struct { gptr seq; int from,to; } v[MVD_VEILS]; } mvd_veil;
/* the row of the two (the user 0, the target 1) in what is kept for each of them: past places, joints, colours */
static int mvd_row(int w) { return w ? 1+mvd.at : 0; }
/* partners between themselves, side by side (a move on several that takes in the partner has the whole field all the same) */
#define MVP_BESIDE (mvp.friends && !mvd.wide)
static void mvd_turn(int k);
static void mvd_begin(void);
static void mvd_bodies(void);
static void mvd_lane(f32 dir[3],f32 *d);
static void mvd_ground(int w,int end,const f32 p[3],f32 at[3]);
static void mvd_look(int w,int prev,int f);
static int mvd_faces(void);
static void mvd_meet(int w,int from,int acts,int until,int shown);  /* it looks at the other one before it acts */
static void mvd_rotate(const f32 s[3],f32 degrees,f32 o[3]);     /* about the vertical */
static void mvd_actors(int prev,int f);
static void mvd_hide(int f);
static int mvd_spared(void);
static int mvd_added(gptr out,u32 hit_index);
static int mvd_of_root(gptr root,gptr model);
static void mvd_speed_back(void);
static int mvd_holds(int at);                                    /* our shots have no cut to the battle's view at that tick (move_camera_play.inc) */
static void mvd_alone(int f,int to);                            /* the camera has cut to one of them where the script glides there until that tick */
static int mvd_opens(void);                                     /* our picture shows one alone from tick 0, the script's only from this tick (move_camera_play.inc) */
static int mvtime_brings(void);                                 /* the user or the target, away until now, is shown again on this tick (move_timing.inc) */
static int mvtime_lens(int f,f32 eye[3]);                        /* where our own picture of that tick is taken from; 0: it is the battle's (move_timing.inc) */
static int mvd_cut(int f);                                       /* one of our shots begins at that tick (move_timing.inc: its dry run) */
static int mvb_again(void);                                      /* this is not the first strike of a move that strikes several times (move_blows.inc) */
static int mvb_clock(int f);                                    /* the tick of a run's pictures: it stands still in a move that strikes several times (move_blows.inc) */
static int mvd_due(gptr seq);                                   /* a further target, away, but back soon after our last cut */
static int mvd_needs_draw(gptr model);                          /* it may be in the next picture, though the last camera did not see it */
static int mvd_there(gptr seq);                                 /* in sight at the tick the move is at, also in its dry run (move_timing.inc) */
static int mvd_seen(gptr seq,int f);                             /* it is in sight at that tick, as far as the script goes */
static int mvd_ours(gptr seq);                                   /* this very move has it out of sight */
static int mvd_veiled(gptr seq,int f);                           /* it takes no part and stood before those that view of ours is about: it is out of it (move_timing.inc finds them) */
