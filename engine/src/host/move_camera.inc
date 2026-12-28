/* Mode 4. A and B are relative to the two actual models in the chosen
 * lane. World tracks are in the field frame, z toward the attacker. The
 * rig is fitted to 4:3 after interpolation, before the camera-space shake.
 * A c47 or c50 can start with an instantaneous cut AND an ease on the same
 * tick. Preserve that first pose, including after a c14 visibility change. */
#ifdef MVFX_POSE_OFFSET
static void mvfx_pose_offset(int who, f32 delta[3]);
static int mvpose_goes(int who, int f);
#endif
extern int colo_camera_17(void);                         /* (host/xd/battleview.inc) */
typedef struct {
    f32 eye[3], at[3], lens;
    int subject;
    int by;                                              /* (of a view of both) 1 and which of the two it stands close to: small ones (mvc_small); 0: neither */
} MvcPose;
enum { MVC_HELD=24, MVC_LIMBS=17 };
typedef struct {
    f32 base[3], foot[3], z[3], h, radius, unit;
    f32 hang;                                            /* who floats does so in its very stance: its body begins that high over its place (foot has it, base has not) */
    f32 limb[MVC_LIMBS][3];                              /* where the points of the scripts are on it, from its feet */
} MvcActor;
typedef struct {
    int key, event, last;
    u32 start;
    f32 radius[2], hang[2], tall[2];                     /* (mvc_hang) */
    MvcPose origin, prev;
    /* Who else stands on the field, taken once at the move's start; how far each body has risen from its stance; whether
     * the two are together (0..1). */
    struct { f32 foot[3], h, r; int side; gptr seq; } other[4];
    int others;
    f32 stand[2], rise[2], leap[2], slow[2], with;
    f32 face[2][3], low;                     /* where the top of the face stands as the move begins; how far the picture looks up for the HP bars' sake (mvc_bars) */
    f32 across;                              /* the two stand side by side across the lane (0..1) */
    f32 hat[2];                              /* what the move hangs over a head at this tick counts as part of that body */
    f32 still[4], ground[2];                 /* the source's own camera a tick ago, and its aim's height as each of the two last stood on the ground */
    f32 off[2][2]; int fled[2];              /* one is driven off the field: how far the view of both goes after it */
    f32 crown[2], top[2], over[2], kept[2];  /* how high head and trunk reach at the start and now (0: not known), how much of that the picture allows for, and whether it shows that one (0..1) */
    /* Of the commands begun so far (host/move_camera_play.inc): where each one's subject stood, which are cuts, and which
     * of these come from a view that shows nobody any more. */
    int held;
    u32 cuts, blind, stays, waits;
    f32 hold[MVC_HELD][3], limb_held[MVC_HELD][3], seen[2][3], mate[2][3];
    f32 limb[2][MVC_LIMBS][3], head[3];
    f32 brow[2][3], skin[2][4];              /* the head as it is held at this tick, from the feet: its place, and its highest point there; how far crest and ears are from its joint (mvc_crest) */
    int opens;                                           /* a move on oneself: its first view is the one of this tick (mvc_starts); -1: its own, 0: not asked */
    int head_of, head_by, flip;                                   /* flip: (two against two) all of it mirrored about the lane */
    int first, nears, front;                             /* from the tick `nears` on the picture is of the one whom the blow strikes first (mvc_first), 1: by a glide, 3: by a cut (front: from before him, on which side); 2: of all of them to the end; 0: not known yet */
    f32 faces[3];                                        /* and where he faced then (Sparkling Aria turns the user's partner to its singer) */
    /* what the move sets up beside them: how far the picture has gone back for each (0..1); the view without that; whether it is a new one */
    f32 shown[4];
    MvcPose bare;
    int shot, fresh;
    /* A shot of world keys (dmh_camera) names nobody. Whom its picture is of (mvc_compose), at the tick of_at and at the one before it (-1: nobody, -2: another
     * shot); whether the keys go on from the tick before; the view of the last two ticks, and what is still left of it after the picture has gone over to another. */
    int keyed, goes_on, of[2], of_at, slip_at;
    f32 was[2][7], slip[7];
    /* Past a giant target (mvc_settle), at this tick and at the one before it: the tick, the view as the script has it, on which side of the line to the giant
     * the lens is, its angle to that line at what it looks at (the script's, ours, by how much it changes), and how much of the way round the giant there is in the picture instead of the way over it (0..1). */
    struct { int at, side; f32 eye[3], aim[3], off[2], away, script, ours, speed, his, hub[2], mine; } past[2];
    int key_of, key_who, key_turned;                     /* the key whose view has been composed last, whom the picture was of, and whether it has gone over from one to the other within it */
    f32 stood[2][3], ways[2][6], shift[3];               /* (mvc_slides) where the lens has stood at this tick and at the one before it, the view that was meant, and what is left of a leap */
    int stood_at, shift_at, walled;
} MvcState;
static MvcState mvc_state[DX_RUNS];
static int mvc_outside, mvc_on = -1;                     /* the view of this tick stands beside what is round its user (mvc_clear): not lifted over him; which of the move's commands it shows (-1: it has none) */
static struct { u32 of, which; } mvc_inner;              /* the commands of this move whose views the walls leave inside of what is round the user */

/* Where the wall leaves no room for the lens on its side of a body, it was moved through the body to the other side of it: a view from behind the user became one from before his
 * face, with the target behind the lens. It did so in the middle of a shot, at the tick at which the view had come round so far, and went back later (Eerie Impulse of a small one
 * whose place is close to the wall: from behind him, bare floor, from before him within four ticks). It stands beside him now, at the nearest place along the wall that is clear of
 * him, so the view stops there and goes on from there. There are two such places, one on either side of him: it is the nearer one, or the one that the shot keeps to
 * (mvc_keeps_sides). The view of both goes by the same walls and looks for its place on the attacker's side (move_camera_play.inc, mvc_his_side). COLO_MOVES_FX_WALLS=0: all of it as
 * before */
static int mvc_as_ever;                                  /* (mvc_ever_at: 1 this shot is as without it, 2 all of the move: no place for any of it) */
static int mvc_has_walls(void)
{
    static u32 of;
    static int on;
    if (of!=mv.started) { of = mv.started; on = !dmh_off("COLO_MOVES_FX_WALLS"); }
    return on && mvc_as_ever<2;
}
static int mvc_walls(void) { return mvc_has_walls() && !mvc_as_ever; }
static signed char mvc_tight[2], mvc_kept[2];           /* user, target: on which side it has been put in the last view that was settled (0: there was room), and on which it has to be (0: the nearer) */
static u8 mvc_aside_by[2][2];                            /* how far round him either place is from where the view is meant from, degrees (200: there is none) */
static f32 mvc_moved[2];                                 /* and how far round him the lens has been moved, radians */
static int mvc_at_wall;                                  /* the walls have had to do with where it stands */
static int mvc_beside_him(const f32* foot, f32 ux, f32 uz, f32 reach, f32 room, int kept, f32 to[2], const f32* meant, u8 round[2], f32* moved)
{
    f32 least = 9;
    int side = 0;
    for (int s=-1;s<=1 && mvc_walls();s+=2) {
        if (round) round[s>0] = 200;
        for (int k=1;k<=18;k++) {
            f32 in = .17453293f*k, out = .17453293f*(k-1);
#define MVC_ROUND(by) (foot[0]+reach*(cosf(by)*ux-s*sinf(by)*uz)), (foot[2]+reach*(s*sinf(by)*ux+cosf(by)*uz))
            if (!mvc_within(MVC_ROUND(in),room)) continue;
            for (int i=0;i<7;i++) { const f32 by = .5f*(in+out); if (mvc_within(MVC_ROUND(by),room)) in = by; else out = by; }
            const f32 at[2] = { MVC_ROUND(in) };
            if (round) {
                const f32 x = at[0]-foot[0], z = at[1]-foot[2], mx = meant[0]-foot[0], mz = meant[2]-foot[2];
                round[s>0] = (u8)(57.29578f*fabsf(atan2f(x*mz-z*mx,x*mx+z*mz)));
            }
            if (in<least && (!kept || s==kept)) { least = in; side = s; memcpy(to,at,sizeof at); }
#undef MVC_ROUND
            break;
        }
    }
    if (moved) *moved = side ? least : 0;
    return side;
}
static f32 mvc_length(const f32* a, const f32* b)
{
    const f32 x = a[0]-b[0], y = a[1]-b[1], z = a[2]-b[2];
    return sqrtf(x*x+y*y+z*z);
}

/* how far a body is from another's place, or from its own: whatever they float over it does not count */
static f32 mvc_away(const MvcActor* a, const f32* to, f32 hang)
{
    const f32 foot[3] = { a->foot[0], a->foot[1]-a->hang+hang, a->foot[2] };
    return mvc_length(foot,to);
}

static void mvc_blend(const MvcPose* a, const MvcPose* b, f32 t, MvcPose* out)
{
    for (int i = 0; i < 3; i++) {
        out->eye[i] = a->eye[i] + (b->eye[i]-a->eye[i])*t;
        out->at[i] = a->at[i] + (b->at[i]-a->at[i])*t;
    }
    out->lens = a->lens + (b->lens-a->lens)*t;
    out->subject = a->subject == b->subject || t >= 0.85f ? b->subject : t <= 0.15f ? a->subject : -1;
}

/* The scripts' numbers for the places on a body, as an index of `limb`: 0 the feet, 15 (and 32) the body's middle, 16 the floor under it. */
static int mvc_point(int point)
{
    return point==30 ? 5 : point==32 ? 15 : point==0 || point==34 ? 0 : point<0 || point>=MVC_LIMBS ? 5 : point;
}
static f32 mvc_crest(const MvActor* q, const f32 at[3], f32 h, f32 reach[4], int still);
static int mgv_ahead(void);              /* (move_camera_giant.inc) the camera is run through before the move begins, with a giant about */
/* Those places now, from the feet: the joints of the model that is there (host/move_points.inc), or the usual share of its
 * height. A view that hangs on a hand or a mouth goes with its slow average: a mouth bobs.
 * As the camera is run through beforehand the model still stands where it was, only the feet are where the move will take them: its joints are not taken back by that then. A giant's head
 * seemed to stay behind as a blow drove him back, and the view on it swung to the other side of him than it did in the play (Close Combat). Without a giant this is as it was. */
static void mvc_limbs(MvcState* state, int i, int w, MvcActor* a, int still)
{
    static const f32 share[MVC_LIMBS] = { 0,.5f,.75f,.5f,1,.5f,.8f,.85f,.78f,.5f,.4f,.5f,.5f,.1f,.1f,.5f,0 };
    const f32 grown = gmm_bound(mvp.a[w].scale[1],1,1.8f);
#ifdef MVFX_POINTS
    const int ahead = mgv_ahead();
#endif
    f32 crest = .10f*a->h;
    for (int k=0;k<MVC_LIMBS;k++) {
        f32 now[3] = { 0, share[k]*a->h*grown, 0 };
#ifdef MVFX_POINTS
        const MvActor* q = mvp.a+w;
        if (k && mvpose_matches(q)) {
            f32 p[3], other[3];
            int found = 0;
            mvpt_find(w,q);
            if (k==16) found = mvpt_key(w,q,MPK_CENTER,p);
            else if (k==7 && mvpt_key(w,q,MPK_EYE_L,p) && mvpt_key(w,q,MPK_EYE_R,other)) {
                for (int j=0;j<3;j++) p[j] = .5f*(p[j]+other[j]);
                found = 1;
            } else for (int n=0;n<4 && !found && mvpt_points[k].key[n]!=MPK_NONE;n++) found = mvpt_key(w,q,mvpt_points[k].key[n],p);
            if (found && k==6) crest = mvc_crest(q,p,a->h,state->skin[i],still);
            if (found) for (int j=0;j<3;j++) now[j] = j==1 && k==16 ? 0 : p[j]-q->feet[j]-(ahead ? 0 : q->delta[j])-(q->drawn ? q->drawn_by[j]-q->drawn_at[j] : 0)-(j==1 ? a->hang : 0);
        }
#endif
        if (k==4 || k==6 || k==8) {
            const f32 top = now[1]+(k==4 ? 0 : k==6 ? crest : .10f*a->h);
            if (k==4 || top>state->brow[i][1]) state->brow[i][1] = top;
            if (k==6) { state->brow[i][0] = now[0]; state->brow[i][2] = now[2]; }
        }
        for (int j=0;j<3;j++) {
            f32* kept = state->limb[i][k]+j;
            if (!still) *kept = now[j];
            else if (still==1) *kept += .1f*(now[j]-*kept);
            a->limb[k][j] = *kept;
        }
    }
}

/* Local x = right, y = up, z = away from the subject. */
static void mvc_axes(const MvcPose* p, f32* x, f32* y, f32* z)
{
    f32 n = mvc_length(p->eye, p->at);
    if (n > 1.e-4f) for (int k = 0; k < 3; k++) z[k] = (p->eye[k]-p->at[k])/n;
    else { z[0]=z[1]=0; z[2]=1; }
    n = sqrtf(z[0]*z[0]+z[2]*z[2]);
    x[0] = n > 1.e-4f ? z[2]/n : 1; x[1] = 0; x[2] = n > 1.e-4f ? -z[0]/n : 0;
    y[0] = z[1]*x[2]; y[1] = z[2]*x[0]-z[0]*x[2]; y[2] = -z[1]*x[0];
}

#include "move_camera_play.inc"

/* A leap in a shot of Scarlet's that is over at once (Tidy Up). Its camera stands, or moves as it was told, and lets the body go up
 * and out of the picture: the view keeps to the place the body leapt from, and rises only as far as the aim of the source's own
 * camera does. (Not for those who stay in the air, Electro Drift, Wave Crash, Floaty Fall: ours goes up with them, or nothing is
 * left in it for a second.) Who hangs in the air already when a shot begins is shown there, if the source shows it. */
static f32 mvc_dot3(const f32* to, const f32* from, const f32* way)
{
    return (to[0]-from[0])*way[0]+(to[2]-from[2])*way[2];
}
static int mvc_let_go(MvcState* state, MvcActor* a, const f32* row, int fresh, f32 uf)
{
    const int own = row && row[7]!=2;                      /* (2: the battle's view, before the move's own begins) */
    const f32 now[4] = { own ? row[0] : 0, own ? row[1] : 0, own ? row[2] : 0, own ? row[4] : 0 };
    const int cut = fresh || fabsf(now[0]-state->still[0])+fabsf(now[1]-state->still[1])+fabsf(now[2]-state->still[2]) > 80;
    int left = 0;
    for (int w=0;w<2;w++) {
        const f32 lift = a[w].foot[1]-a[w].base[1]-a[w].hang;
        if (lift < .04f*a[w].h) state->ground[w] = now[3];
        else if (cut) {
            state->ground[w] = -1.e6f;
            if (own) {                                     /* (in its frame: up from the floor, the user at z 1400, the target at 0) */
                const f32 along = mvc_dot3(a[w].foot,a[w].base,a[w].z)/uf;
                const MvcPose q = { {row[0],row[1],row[2]}, {row[3],row[4],row[5]}, 35, 0 };
                const f32 d[3] = { -row[0], lift/uf+75-row[1], (w ? along : 1400-along)-row[2] };
                f32 x[3], y[3], z[3];
                mvc_axes(&q,x,y,z);
                const f32 deep = -(d[0]*z[0]+d[1]*z[1]+d[2]*z[2]), up = d[0]*y[0]+d[1]*y[1]+d[2]*y[2];
                if (deep > 1 && up > deep*tanf((row[6]>1 ? row[6] : 35)*.00872664626f)) state->ground[w] = now[3];
            }
        }
        const f32 with = fmaxf(0,now[3]-state->ground[w])*uf;
        if (lift > with) { a[w].foot[1] -= lift-with; left = 1; }
    }
    memcpy(state->still,now,sizeof now);
    return left;
}

static const f32* mvc_track(DxhRun* x, int f, u32* kind)
{
    const u8* ke = dxh.keys + DXH_KEY*x->key;
    const u32 n = dxh_be32(ke+60), off = dxh_be32(ke+56);
    static u8 sched[8*1024];
    static u32 offset, count;
    if (!n || n > 1024) return NULL;
    if (offset != off || count != n) {
        count = 0;
        if (fseek(dxh.f, (long)off, SEEK_SET) || fread(sched, 8, n, dxh.f) != n) return NULL;
        offset = off; count = n;
    }
    const u32 want = dxh_rw((int)(x-dxr), DX_W_TSIZE) == 62 ? 3u : 2u;
    const u8* s = NULL;
    int priority = 0;
    for (u32 i = 0; i < n; i++) {
        const u8* e = sched+8*i;
        if ((s16)dxh_be16(e) > f) continue;
        const u32 k = dxh_cam_kind(e);
        const int q = k == want ? 3 : k == 0 ? 2 : k == 2 ? 1 : 0;
        if (q && q >= priority) { priority = q; s = e; }
    }
    if (!s) return NULL;
    const u32 cam = dxh_cam_index(s);
    if (cam >= dxh.ncam || !dxh.camdata[cam]) return NULL;
    *kind = dxh_cam_kind(s);
    const u32 stride = *kind ? 3 : 1, len = dxh_be32(dxh.cams+DXH_CAM*cam+24) / stride;
    if (!len) return NULL;
    s32 k = f - (s16)dxh_be16(s) + (s16)dxh_be16(s+4);
    if (k < 0) k = 0;
    if ((u32)k >= len) k = (s32)len - 1;
    return dxh.camdata[cam] + 8*stride*(u32)k;
}

/* Self-target status moves may have no opposite anchor. Aim from the
 * actor's front in this case. On unkeyed ranges the camera tracks the
 * wind-up, cuts before contact, and then gently settles on the recipient. */
static MvcPose mvc_default(const MvcActor* actors, int self, int f, f32 uf)
{
    const int impact = mv.hit > 0 && mv.hit < mv.frames ? mv.hit : mv.frames/2;
    /* Magic Powder and Corrosive Gas reach their recipients at
     * +70 and +128. Their impact markers are closing script waits.
     * Cut on the cast sound or just before the cloud appears. */
    const int cut = mv.source==1 && mv.nat==750 ? 65 :
                    mv.source==1 && mv.nat==810 ? 121 :
                    impact < 24 ? 0 : impact-(impact < 65 ? 12 : 21);
    /* (Triple Dive comes up at a giant's feet, between its arms, which filled the picture of him: the view stays on the giant) */
    const int beside = mv.nat==865 && f>=24 && mv.r>=0 && dxh_rw(mv.r,DX_W_TSIZE)==62;
    const int who = !self && (mv.hidden[0] || beside || (!mv.hidden[1] && f >= cut));
    const MvcActor* a = actors+who;
    const f32 run = gmm_progress(f, who ? cut : 0, who || self ? mv.frames : cut);
    const f32 turn = (who ? -1 : 1)*(0.68f-0.24f*run);
    const f32 span = fmaxf(a->h, fmaxf(0.94f*a->radius, 103*uf));
    const f32 distance = span*(who ? 2.95f+0.4f*run : 3.3f-0.54f*run);
    MvcPose p = {{0}};
    p.subject = who; p.lens = mv.ukind == 3 ? 35 : 38;
    for (int i = 0; i < 3; i++) {
        const f32 side = i == 0 ? a->z[2] : i == 2 ? -a->z[0] : 0;
        p.at[i] = a->foot[i] + (i==1 ? 0.55f*a->h : 0);
        p.eye[i] = p.at[i] + distance*(cosf(turn)*a->z[i]+sinf(turn)*side+(i==1 ? 0.15f+0.08f*run : 0));
    }
    /* On the next Water Shuriken throw the hands still lead the root.
     * Truck in the image plane and ease down as the low arm sweeps out.
     * Moving eye and aim together preserves range, angle and lens. */
    if (!who && !self && mv.source==1 && mv.nat==N_WATER_SHURIKEN && mv.hit_index &&
        (figthOutPokemonGetPokemonDataId(mv.user)&0xffff)==SP_GRENINJA_BOND) {
        const f32 truck = distance*(.178f-.022f*run);
        for (int i=0;i<3;i++) {
            const f32 side = i==0 ? a->z[2] : i==2 ? -a->z[0] : 0;
            const f32 shift = i==1 ? -.046f*run*distance : truck*(sinf(turn)*a->z[i]-cosf(turn)*side);
            p.at[i] += shift;
            p.eye[i] += shift;
        }
    }
    return p;
}
static MvcPose mvc_endpoint(const MvcActor* actors, int code, const f32* v, f32 uf, const MvcPose* base)
{
    if (code >= 192 || code < 0) return *base;
    MvcPose p = {{0}};
    p.lens = base->lens;
    if (code == 129) {
        f32 x[3], y[3], z[3];
        mvc_axes(base,x,y,z);
        for (int i = 0; i < 3; i++) {
            p.eye[i] = base->eye[i] + uf*(x[i]*v[0]+y[i]*v[1]+z[i]*v[2]);
            p.at[i] = base->at[i] + uf*(x[i]*v[3]+y[i]*v[4]+z[i]*v[5]);
        }
        p.subject = base->subject;
        return p;
    }
    const int world = code >= 128, who = code >= 64, point = code%64;
    const MvcActor* a = actors+who;
    const f32* limb = a->limb[mvc_point(point)];
    /* Long offsets refer to the field, even for a very tall defender. */
    const f32 u = world || fabsf(v[2]) >= 1450.0f ? uf : a->unit;
    for (int i = 0; i < 3; i++) {
        const f32 side = i == 0 ? a->z[2] : i == 2 ? -a->z[0] : 0;
        const f32 h = world ? 0 : limb[i];
        const f32 o = world ? a->base[i] : a->foot[i];
        p.eye[i] = o+h+u*(side*v[0]+(i==1 ? v[1] : 0)+a->z[i]*v[2]);
        p.at[i] = o+h+u*(side*v[3]+(i==1 ? v[4] : 0)+a->z[i]*v[5]);
    }
    p.subject = world ? -1 : who;
    return p;
}
/* Sword's places in the field: from its middle, x to the user's right, y up, z toward the user's side. (Code 128 of Scarlet's
 * rows is this port's own frame instead, a lane of 1,400 with the target at 0.) */
static MvcPose mvc_field(const MvcActor* actors, const f32* v, f32 uf, int self, int giant, const MvcPose* base)
{
    MvcPose p = {{0}};
    const f32* z = actors[0].z;
    const int own = mvd.on && (mvd.wide || self);           /* (two against two: a move on several has the field's own middle, between the lanes) */
    const f32 lane = self ? 1400*uf : own ? mvp.gap : mvc_length(actors[0].base,actors[1].base), u = colo_move_field_unit(lane,giant,fmaxf(v[1],v[4]));
    const f32 right[3] = { -z[2], 0, z[0] };
    for (int j=0;j<3;j++) {
        const f32 o = (own && j!=1 ? mvp.mid[j] : self ? actors[0].base[j]+.5f*lane*z[j] : .5f*(actors[0].base[j]+actors[1].base[j]))-(j==1 ? 0 : mvc_nearer(giant && !self)*lane*z[j]);
        p.eye[j] = o+u*(v[0]*right[j]-v[2]*z[j]+(j==1 ? v[1] : 0));
        p.at[j] = o+u*(v[3]*right[j]-v[5]*z[j]+(j==1 ? v[4] : 0));
    }
    p.lens = base->lens; p.subject = -1;
    return p;
}
/* Shots in world keys count from the target, 1,400 cm of lane before it. A move on several is laid straight over the field from the first of them, and a user in the
 * other lane was never in the picture then: its partner stood in its place (Nihil Light, all of the wind-up). What looks at the user's end of the lane goes over
 * to the user; what looks at the target, or at the middle of the lane, where the shot comes in to it, stays. The lens is on the far side of the target's lane from
 * the user in every one of them: on the near side the shot goes through it (a third of the picture was one plain color). COLO_MOVES_FX_FACES=0: as before */
static void mvc_user_lane(MvcPose* p, const MvcActor* a)
{
    const f32* z = a[1].z;
    f32 off[3] = {0}, lane = 0, s = 0, far = 0, eye = 0, at = 0;
    for (int i=0;i<3;i+=2) { off[i] = a[0].base[i]-a[1].base[i]; lane += off[i]*z[i]; s += (p->at[i]-a[1].base[i])*z[i]; }
    if (lane<1) return;
    for (int i=0;i<3;i+=2) { off[i] -= lane*z[i]; far += off[i]*off[i]; }       /* (from the target's lane over to the user's) */
    if (far<1) return;
    for (int i=0;i<3;i+=2) { eye += (p->eye[i]-a[1].base[i])*off[i]/far; at += (p->at[i]-a[1].base[i])*off[i]/far; }
    s = gmm_bound(5*s/lane-2.9f,0,1);       /* (0 at 58 hundredths of the way back to the user, 1 at 78) */
    s = s*s*(3-2*s);
    for (int i=0;i<3;i+=2) { p->eye[i] += (s-(eye>0 ? 2*eye : 0))*off[i]; p->at[i] += (s-(eye>0 ? 2*at : 0))*off[i]; }
}
/* Focus on the actual lane. Keep a world-space panorama or an aerial
 * effect clear of the close-up rule when there is no nearby battler. */
static void mvc_scarlet(MvcPose* p, const MvcActor* a, const f32* row, int f, f32 uf)
{
    /* A recorded camera can track the user's movement before the model
     * starts moving in XD. Follow the actual pose on a dash while keeping
     * the supplied azimuth and height. Use the effect anchor on a hide. */
    const int who = row[5] < 700;
    const f32 error = fabsf(row[5]-(who ? 0 : 1400));
    const f32 gap = 1400*uf;
    f32 travel = mvc_away(a,a[0].base,0);
#ifdef MVFX_POSE_OFFSET
    /* (the camera goes ahead of one who only sets off in a moment. Over our longer lane that showed bare floor, and then came back for him: Temper
     * Flare for one picture, Double Shock for two, Raging Fury for seven) */
    if (travel <= .045f*gap && error > (who ? 190 : 310) && mvpose_goes(0,f)) travel = gap;
#endif
    const int wave = mv.nat == 834 && f >= 147 && f <= (int)mv.hit-2;
    const int dash = wave || (!mv.hidden[0] && f <= (int)mv.hit && travel > 0.045f*gap &&
                     (!who || error > 190) && row[5] > 80 && row[5] < 1470);
    if (!dash && error > 310) return;
    const int actor = dash ? 0 : who;
    const MvcActor* b = a+actor;
    for (int i = 0; i < 3; i++) {
        const f32 amount = b->foot[i]-b->base[i]-(dash ? (1400-row[5])*uf*b->z[i] : 0);
        p->eye[i] += amount;
        p->at[i] += amount;
    }
    p->subject = actor;
    if (wave) {
        /* Wave Crash. The model's accelerating lunge starts just
         * after the source camera starts its ease out. Hold a lateral
         * view of the arc and lead the striker into the splash. */
        const f32 u = gmm_progress(f,147,167);
        const f32 z = .68f-1.19f*u;
        const f32 distance = fmaxf(640*uf, 3.6f*a[0].h);
        for (int i=0;i<3;i++) {
            const f32 side = i==0 ? -b->z[2] : i==2 ? b->z[0] : 0;
            p->at[i] += .15f*u*(a[1].foot[i]-b->foot[i]);
            p->eye[i] = p->at[i]+distance*(side*.88f+z*b->z[i]+(i==1 ? .24f : 0));
        }
    }
}

/* A number of area attacks have only a tight caster camera in their
 * selected script branch. The important action at contact is the ring
 * reaching the other lane. Open out in time to see both ends of it. */
static void mvc_spread(int f, const MvcActor* a, MvcPose* p)
{
    if (!(mv.flags&1) || mv.hidden[0] || mv.hidden[1]) return;
    switch (mv.nat) {
    case 435: case 436: case 482: case 510: case 522: case 523:
    case 527: case 549: case 555: case 570: case 572: case 574:
    case 586: case 599: case 691: case 693: case 786: break;
    default: return;
    }
    const int start = mv.hit > 63 ? (int)mv.hit-53 : 8;
    const f32 t = gmm_progress(f,start,mv.hit-6);
    if (t <= 0) return;
    const f32 gap = mvc_length(a[0].base,a[1].base);
    if (gap < 1) return;
    const f32* z = a[0].z;
    const f32 height = fmaxf(a[0].h,a[1].h);
    const f32 drift = gmm_progress(f,mv.hit,mv.frames);
    const f32 range = fmaxf(1.25f*gap, 1.35f*height);
    const f32 lateral = 1;
    const f32 yaw = .84f+.16f*drift;
    MvcPose wide, out;
    wide.subject = -1;
    wide.lens = 43+5*drift;
    for (int i=0;i<3;i++) {
        const f32 right = i==0 ? z[2] : i==2 ? -z[0] : 0;
        wide.at[i] = .55f*a[0].foot[i]+.45f*a[1].foot[i]+(i==1 ? .48f*height : 0);
        wide.eye[i] = wide.at[i]+range*(lateral*sinf(yaw)*right-cosf(yaw)*z[i]+(i==1 ? .34f+.06f*drift : 0));
    }
    mvc_blend(p,&wide,t,&out);
    for (int i=0;i<3;i++) out.at[i]=p->at[i]+t*t*(wide.at[i]-p->at[i]);
    *p = out;
}

/* On short handoffs the authored eye and aim travel between
 * different frames. Their interpolated vector can collapse, turn
 * into the floor, or cross a body. Keep the original endpoint poses
 * and the original time span. Cut between the two on the movement
 * beat, with a small outward ease on either side of the cut. Match
 * the exact cue to avoid touching later camera moves or charge turns. */
static int mvc_handoff(int move, int start, int end)
{
    switch (move) {
    case 372: return start==26 && end==47 ? 31 : 0;
    case 388: return start==44 && end==78 ? 61 : 0;
    case 401: return start==32 && end==47 ? 40 : 0;
    case 408: return start==80 && end==116 ? 94 : 0;
    case 415: return start==0 && end==35 ? 10 : 0;
    case 421: return start==4 && end==29 ? 8 : 0;
    case 422: case 423: case 424: return start==21 && end==48 ? 31 : 0;
    case 434: return start==30 && end==79 ? 63 : 0;
    case 440: return start==20 && end==43 ? 26 : 0;
    case 441: return start==84 && end==127 ? 110 : 0;
    case 450: return start==20 && end==43 ? 35 : 0;
    case 454: return start==60 && end==99 ? 80 : 0;
    case 462: return start==11 && end==34 ? 21 : 0;
    case 490: return start==24 && end==37 ? 31 : 0;
    case 494: return start==58 && end==95 ? 79 : 0;
    case 495: return start==65 && end==94 ? 80 : 0;
    case 497: return start==80 && end==105 ? 95 : 0;
    case 511: return start==8 && end==33 ? 12 : 0;
    case 524: return start==60 && end==100 ? 70 : 0;
    case 533: return start==20 && end==39 ? 24 : 0;
    case 534: return start==30 && end==58 ? 40 : 0;
    case 542: return start==2 && end==13 ? 7 : 0;
    case 544: return start==42 && end==125 ? 62 : 0;
    case 552: return start==173 && end==192 ? 183 : 0;
    case 554: return start==38 && end==101 ? 70 : 0;
    case 565: return start==48 && end==83 ? 75 : 0;
    case 568: return start==50 && end==99 ? 77 : 0;
    case 573: return start==30 && end==61 ? 42 : 0;
    case 575: return start==60 && end==77 ? 67 : 0;
    case 577: return start==44 && end==65 ? 49 : 0;
    case 610: return start==2 && end==25 ? 20 : 0;
    case 612: return start==32 && end==47 ? 40 : 0;
    case 660: return start==30 && end==51 ? 46 : 0;
    case 667: return start==20 && end==39 ? 35 : 0;
    case 680: return start==17 && end==37 ? 32 : 0;
    case 688: return start==30 && end==39 ? 34 : 0;
    case 692: return start==20 && end==39 ? 30 : 0;
    case 706: return start==12 && end==33 ? 21 : 0;
    case 707: return start==118 && end==135 ? 126 : 0;
    case 710: return start==68 && end==103 ? 84 : 0;
    case 755: return start==32 && end==57 ? 44 : 0;
    /* Decorate. Cut after the last puff, before the receiver's
     * +123 garnish. The interpolated eye crosses bare floor. */
    case 777: return start==90 && end==119 ? 111 : 0;
    case 783: return start==49 && end==79 ? 56 : 0;
    case 818: return start==36 && end==57 ? 52 : 0;
    default: return 0;
    }
}

/* Early Sword shots with an authored prop or moving subject. Work
 * in the occupied lane. Still use the normal room fit and c57 shake. */
static int mvc_early_sword(MvcPose* p, int f, const MvcActor* a, f32 uf, int self)
{
    if (mv.source!=1 || (self && mv.nat!=383)) return 0;
    const MvcActor* q = a+1;
    f32 u = q->unit, h = q->h;
    f32 range, height, angle, rise, lead=0, lens=39;
    switch (mv.nat) {
    case 494: case 568: {
        /* The exported rear view obscures both face cues after c50.
         * Cut toward the target just before the first contact and keep
         * the rest of its expression on the forward three-quarter side. */
        if (f<(mv.nat==494 ? 79 : 77)) return 0;
        const f32 show=gmm_progress(f,mv.nat==494 ? 79 : 77,mv.frames);
        angle=.58f-.31f*show;
        height=.57f*h;
        rise=.11f+.04f*show;
        range=fmaxf(505*u,3.22f*h)*(1.0f-.075f*show);
        break;
    }
    case 359: {
        /* The forearm travels from 800 cm ahead of the defender to
         * ground level. Look across the arc until the fist lifts. */
        if (f<10) return 0;
        const f32 drop = gmm_progress(f,39,48);
        const f32 close = gmm_progress(f,75,104);
        const f32 swing = gmm_progress(f,10,41);
        lead = u*(345-248*swing-97*close);
        height = (1-drop)*u*(154+121*swing)+drop*h*(.47f+.09f*close);
        angle = 1.39f-.20f*swing-.58f*close;
        rise = .13f+.24f*drop-.19f*close;
        range = fmaxf(u*(919-273*drop-276*close),h*3.2f);
        lens = 46-6*drop-3*close;
        /* Open the lane again as the actor becomes visible at +150. */
        const f32 reset = gmm_progress(f,148,193);
        lead += .5f*1400*uf*reset;
        angle += .66f*reset;
        range += reset*fmaxf(0.f,1720*uf-range);
        height += .45f*reset*fmaxf(0.f,a[0].h-h);
        lens += 8*reset;
        break;
    }
    case 383: {
        /* The compensated feet sweep over the head at mid-roll.
         * Follow the turn's centre from the resting base instead. */
        q=a;
        const f32 up=gmm_progress(f,6,23)*(1-gmm_progress(f,37,56));
        height=.57f*q->h+up*47*uf;
        range=fmaxf(3.5f*q->h,422*q->unit);
        angle=.84f+.23f*gmm_progress(f,7,57);
        rise=.19f;
        break;
    }
    case 384: case 385: case 470: case 471: case 683: {
        /* Speed Swap shares the Power/Guard Swap orb cues.
         * Open the lane before the first departure, then follow the
         * return to the receiving battler. */
        if (f<22) return 0;
        const int split=mv.nat==470 || mv.nat==471;
        const f32 gap=1400*uf;
        const f32 receive = gmm_progress(f,split?119:150,mv.frames-6);
        q=split ? a : a+1;
        const f32 tall=fmaxf(a[0].h,a[1].h);
        angle=(split ? -1.f : 1.f)*(1.40f-.65f*receive);
        rise=.22f-.06f*receive;
        lead=.5f*gap*(1.f-receive);
        height=.52f*(tall+(q->h-tall)*receive);
        range=fmaxf(1.21f*gap,3.2f*tall)*(1.f-receive)+3.5f*q->h*receive;
        lens=45-5*receive;
        break;
    }
    case 513: {
        /* Reflect Type. The first cylinder rises around the defender,
         * who stretches to 1.5x. Return to the caster on aura B and c57. */
        if (f<22 || f>=101) return 0;
        const f32 lift=gmm_progress(f,50,101);
        angle=.62f-.19f*lift;
        rise=.19f-.06f*lift;
        height=fmaxf((62+42*lift)*u,(.55f+.26f*lift)*h);
        range=fmaxf((400+70*lift)*u,(3.35f+.45f*lift)*h);
        break;
    }
    case 484: {
        /* Heavy Slam's sphere descends from +1000,+1000. Looking
         * along that diagonal puts the eye inside the falling mesh. */
        if (f<54) return 0;
        const f32 flight=gmm_bound((117-f)/63.f,0.f,1.f);
        const f32 settle=gmm_progress(f,130,184);
        const f32 lift=900*uf*flight;
        lead=.46f*lift+45*uf*(1-settle);
        height=.59f*h+.46f*lift;
        angle=.77f+.66f*flight-.19f*settle;
        rise=.32f-.17f*flight;
        range=fmaxf((4.1f-.66f*settle)*h,367*u)+1.38f*lift;
        lens=41+7*flight;
        break;
    }
    case 493: {
        /* Simple Beam crosses half the lane before its receiving
         * shot. Avoid flying through the empty stadium wall. */
        if (f<85) return 0;
        const f32 travel=1-gmm_progress(f,85,124);
        lead=242*uf*travel;
        height=.57f*h;
        angle=.83f+.38f*travel;
        rise=.19f;
        range=fmaxf(3.6f*h,385*u)+385*uf*travel;
        break;
    }
    case 396: {
        /* Aura Sphere. Keep the blue rim clear of the lens from
         * accumulation through the first leg of its flight. */
        if (f<15 || f>=110) return 0;
        q=a;
        const f32 charge=gmm_progress(f,15,71);
        const f32 shot=gmm_progress(f,95,112);
        height=.53f*q->h;
        angle=.79f+.21f*charge+.24f*shot;
        rise=.12f+.11f*shot;
        range=fmaxf(3.5f*q->h,(367+157*charge+148*shot)*u);
        lead=16*u+235*uf*shot;
        break;
    }
    case 408: case 492: {
        /* The native recoil projects well beyond the actor origin
         * with the original rear three-quarter camera. Stay in front. */
        const int gem=mv.nat==408;
        if (f<(gem ? 94 : 62)) return 0;
        const f32 hit=gmm_progress(f,(int)mv.hit-5,(int)mv.hit+17);
        const f32 end=gmm_progress(f,(int)mv.hit+20,mv.frames);
        height=(.53f+.23f*hit-.12f*end)*h;
        angle=(gem ? .88f : .72f)-.32f*hit+.22f*end;
        lead=(.09f-.26f*hit)*h;
        rise=.18f+.08f*hit;
        range=fmaxf((3.2f+.64f*hit-.35f*end)*h,377*u);
        break;
    }
    case 411: {
        /* Cover the cmn_locator rising to 130 cm above point 4.
         * Follow the sphere forward until the authored target cut. */
        if (f<17 || f>=170) return 0;
        q=a;
        const f32 up=gmm_progress(f,25,83);
        const f32 launch=gmm_progress(f,119,173);
        const f32 radius=(70+77*up+23*launch)*u;
        const f32 top=.5f*q->h+(50+80*up-62*launch)*u+radius;
        height=.5f*top;
        lead=(17+182*launch)*u;
        rise=.12f;
        angle=.64f+.20f*up+.56f*launch;
        range=fmaxf(3.45f*q->h,1.68f*top+158*u*launch);
        lens=42;
        break;
    }
    case 452: {
        /* The defender is replaced by a wooden hammer at 100. Do not
         * cut away to the caster during the eight-tick visibility gap. */
        if (f<44) return 0;
        const f32 swing = gmm_progress(f,44,94);
        const f32 hit = gmm_progress(f,95,114);
        const f32 out = gmm_progress(f,139,162);
        angle = 1.29f-.29f*swing-.29f*out;
        rise = .22f+.10f*hit-.13f*out;
        lead = (138-71*swing-67*out)*u;
        height = fmaxf(.54f*h,(119+51*swing-64*hit-65*out)*u);
        const f32 peak=gmm_progress(f,48,80)*(1-gmm_progress(f,92,118));
        range = fmaxf((640-68*hit-168*out+230*peak)*u,3.2f*h);
        lead += 91*u*peak;
        height += 38*u*peak;
        break;
    }
    case 457: {
        if (f<116) return 0;
        const f32 blast=gmm_progress(f,127,152)*(1-gmm_progress(f,178,213));
        angle=.87f-.34f*gmm_progress(f,116,217);
        rise=.19f+.12f*blast;
        height=.58f*h;
        range=fmaxf((396+229*blast)*u,3.4f*h);
        break;
    }
    case 479: {
        /* The receiving c47 is a world cut. Carry the lens with c2's
         * 450 cm drop, then see the landing and squash from the side. */
        if (f<48) {
            q=a;
            const f32 fire = gmm_progress(f,16,48);
            angle=1.01f+.23f*fire;
            rise=.24f;
            range=fmaxf(3.5f*q->h,(475+146*fire)*q->unit);
            height=.57f*q->h;
            lead=fire*303*uf;
        } else {
            const f32 drop = gmm_progress(f,65,107);
            const f32 out = gmm_progress(f,145,186);
            angle=.81f-.29f*drop+.16f*out;
            rise=.25f+.21f*drop-.27f*out;
            range=fmaxf((441+104*drop-138*out)*u,3.15f*h);
            height=(.45f-.12f*drop+.21f*out)*h;
        }
        break;
    }
    case 460: {
        /* Keep the closing ring on the caster until the target cut.
         * Never interpolate through the unoccupied centre of the floor. */
        if (f<90) return 0;
        if (f<106) {
            q=a;
            range=fmaxf(3.65f*q->h,510*uf);
            height=.48f*q->h;
            angle=.78f; rise=.12f;
        } else {
            const f32 strike = gmm_progress(f,106,134);
            const f32 spread = gmm_progress(f,174,224);
            const f32 settle = gmm_progress(f,232,295);
            angle=.58f-.29f*strike+.21f*spread+.12f*settle;
            rise=.22f-.11f*strike+.09f*spread;
            range=fmaxf((3.9f-.90f*strike+.85f*spread-.48f*settle)*h,345*u);
            height=.54f*h;
        }
        break;
    }
    default: return 0;
    }
    const f32 x = sinf(angle), z = cosf(angle);
    range = fmaxf(range,2.7f*q->radius);
    for (int i=0;i<3;i++) {
        const f32 side = i==0 ? q->z[2] : i==2 ? -q->z[0] : 0;
        p->at[i] = (mv.nat==383 ? q->base[i]+(i==1 ? q->hang : 0) : q->foot[i])+lead*q->z[i]+(i==1 ? height : 0);
        p->eye[i] = p->at[i]+range*(x*side+z*q->z[i]+(i==1 ? rise : 0));
    }
    p->subject = q==a ? 0 : 1;
    p->lens = lens;
    return 1;
}

/* A few scripts substitute a stage-sized coordinate system, or keep a
 * caster-relative camera through every defender hit. Recover the visible
 * lane and source timing without changing any movement or hit cue. */
static void mvc_reframe(MvcPose* p, int f, const MvcActor* a, f32 uf)
{
    int who = 1;
    f32 x, z, y, height, range;
    switch (mv.nat) {
    case 811: case 40913: {
        /* The lane here runs between teammates. Face the pair from
         * the field, with the whistle to one side of the caller's face.
         * Pull back for the partner's response, then follow the boost. */
        const int cheer=mv.nat==40913;
        if ((cheer ? mv.source!=4 : mv.source!=1) || side_of_out(mv.user)!=side_of_out(mv.tgt)) return;
        const f32 widen=cheer ? gmm_progress(f,67,100) : gmm_progress(f,145,191);
        const f32 focus=cheer ? gmm_progress(f,113,146) : 0.f;
        const f32 mix=.5f*(widen+focus);
        const f32 gap=mvc_length(a[0].foot,a[1].foot);
        const f32 h0=fmaxf(a[0].h,fmaxf(.86f*a[0].radius,115*uf));
        const f32 h1=fmaxf(a[1].h,fmaxf(.86f*a[1].radius,115*uf));
        const f32 h=h0+mix*(h1-h0);
        const f32 pair=fmaxf(3.65f*fmaxf(h0,h1),2.1f*(.5f*gap+fmaxf(h0,h1)));
        const f32 wide=widen-focus;
        const f32 dist=3.5f*h+wide*(pair-3.5f*h)+.75f*h*focus;
        const f32 side=a[0].z[2]*a[0].foot[0]-a[0].z[0]*a[0].foot[2]>0 ? -1.f : 1.f;
        for (int k=0;k<3;k++) {
            const f32 across=k==0 ? a[0].z[2] : k==2 ? -a[0].z[0] : 0;
            p->at[k]=a[0].foot[k]+mix*(a[1].foot[k]-a[0].foot[k]);
            if (k==1) p->at[k]+=.64f*h;
            p->eye[k]=p->at[k]+dist*(side*across+(.24f-.44f*mix)*a[0].z[k]+(k==1 ? .18f+.14f*wide : 0));
        }
        p->lens=39.f+3.f*widen;
        p->subject=-2; p->by = 0;
        return;
    }
    case 896: case 897: case 898: case 899: case 900: {
        /* The Torque drive approaches a burst at the far end of the lane.
         * Look across the path and let the defender carry the recovery. */
        if (mv.source!=4 || f<25 || f>=170) return;
        const f32 drive = gmm_progress(f,25,57);
        const f32 follow = gmm_progress(f,55,88);
        const f32 settle = gmm_progress(f,105,158);
        const f32 h = fmaxf(a[0].h,a[1].h);
        const f32 gap = mvc_length(a[0].foot,a[1].foot);
        const f32 pair = fmaxf(5.2f*h,1.82f*(.55f*gap+365*uf));
        const f32 close = fmaxf(680*uf,3.35f*a[1].h);
        const f32 dist = pair+settle*(close-pair);
        const f32 mix = .50f+.08f*follow+.42f*settle;
        const f32 angle = -.16f+.34f*drive+.18f*settle;
        for (int k=0;k<3;k++) {
            const f32 side = k==0 ? a[1].z[2] : k==2 ? -a[1].z[0] : 0;
            p->at[k] = a[0].foot[k]+mix*(a[1].foot[k]-a[0].foot[k]);
            if (k==1) p->at[k] += (.74f+.04f*drive-.22f*settle)*h;
            p->eye[k] = p->at[k]+dist*(cosf(angle)*side+sinf(angle)*a[1].z[k]+
                         (k==1 ? .19f+.08f*drive-.06f*settle : 0));
        }
        p->lens = 44.f+2.f*drive-6.f*settle;
        p->subject = -2; p->by = 0;
        return;
    }
    case 831: case 846: case 847: case 848: {
        /* The storm fills the defender lane after the wind-up. */
        if (f < 52) return;
        const f32 t = gmm_progress(f,52,256);
        x = -.74f+.32f*t; z = .71f+.19f*t; y = .42f-.18f*t;
        range = fmaxf((860-135*t)*uf,4.3f*a[1].h);
        height = .76f*a[1].h;
        p->lens = 43+4*t;
        break;
    }
    case 416: case 781: case 782: {
        /* Side view through contact. Compose the midpoint in the actors'
         * moving frame, not the old field centre behind the attacker's tail. */
        const int blade=mv.nat==781;
        if (blade && f>=309) {
            const f32 t=gmm_progress(f,309,349);
            who=1; x=.88f-.18f*t; z=.48f+.24f*t; y=.21f+.05f*t;
            range=fmaxf(560*uf,3.35f*a[1].h);
            height=.54f*a[1].h; p->lens=42.f;
            break;
        }
        if (blade && f>=181) {
            /* The blast goes off where the script has put the target, out of sight, and the user stands before it: from in
             * front of the user, a little to its side, so that both are in the picture. */
            const f32 t=gmm_progress(f,181,304), turn=.50f-.16f*t;
            f32 d[3]={a[0].foot[0]-a[1].foot[0],0,a[0].foot[2]-a[1].foot[2]};
            const f32 way=sqrtf(d[0]*d[0]+d[2]*d[2]);
            for(int i=0;i<3;i+=2) d[i]=way>.5f*a[0].h ? d[i]/way : a[0].z[i];
            const f32 back[3]={.990f*(cosf(turn)*d[0]+sinf(turn)*d[2]),.141f,.990f*(cosf(turn)*d[2]-sinf(turn)*d[0])};
            MvcBody b[2];
            memcpy(b[0].foot,a[0].foot,sizeof b[0].foot); memcpy(b[1].foot,a[1].foot,sizeof b[1].foot);
            b[0].foot[1]=a[0].base[1]+a[0].hang; b[0].h=a[0].h; b[0].r=a[0].radius; b[0].most=.52f;
            b[1].h=fmaxf(2.2f*a[1].h,640*uf); b[1].r=.5f*b[1].h; b[1].most=0;      /* (four metres to its rim, however small the target) */
            b[1].foot[1]=fmaxf(a[0].base[1],a[1].foot[1]-.25f*b[1].h);
            mvc_fit(b,2,back,40.f,p);
            return;
        }
        f32 t;
        if (mv.nat==416) {
            /* Giga Impact. Keep both actors in profile from the
             * defender's reveal until the authored flash takes over. */
            if (mv.source!=1 || f<159 || f>=206) return;
            t=gmm_progress(f,159,206);
        } else {
            if (blade ? f<85 : (f<94 || f>=134)) return;
            t=blade?gmm_progress(f,85,180):gmm_progress(f,94,134);
        }
        const f32 span=mvc_length(a[0].foot,a[1].foot);
        const f32 h=fmaxf(a[0].h,a[1].h);
        range=fmaxf(3.05f*h,span+1.97f*h);
        for (int i=0;i<3;i++) {
            const f32 side=i==0?a[0].z[2]:i==2?-a[0].z[0]:0;
            p->at[i]=.47f*a[0].foot[i]+.53f*a[1].foot[i]+(i==1?.55f*h:0);
            p->eye[i]=p->at[i]+range*(side+(.27f-.42f*t)*a[0].z[i]+(i==1?.13f+.14f*t:0));
        }
        p->subject=-2; p->by = 0; p->lens=44.f;
        /* (who is as wide as it is high, Metagross, is whole at the edge too) */
        MvcBody b[2];
        f32 by[3];
        int n=0;
        for (int w=0;w<2;w++) if (!mv.hidden[w]) {
            memcpy(b[n].foot,a[w].foot,sizeof b[n].foot); b[n].h=a[w].h; b[n].r=fminf(a[w].radius,1.25f*a[w].h); b[n++].most=0;
        }
        if (n) {
            mvc_reach(b,n,p,by);
            for (int i=0;i<3;i++) { p->eye[i]+=by[i]; p->at[i]+=by[i]; }
        }
        return;
    }
    case 824: /* Freeze the defender before cutting back to the charge. */
        if (f >= 15 && f < 123) {
            const f32 t = gmm_progress(f,15,116);
            x = -.76f+.34f*t; z = .62f+.28f*t; y = .27f-.09f*t;
            range = fmaxf((750-195*t)*uf,(4.1f-.55f*t)*a[1].h);
            height = .65f*a[1].h;
            p->lens = 44.f-3.f*t;
        } else if (f >= 257) {
            const f32 t = gmm_progress(f,257,302);
            x = .36f; z = .95f; y = .115f+.10f*t;
            range = fmaxf((1050-510*t)*uf,3.8f*a[1].h);
            height = .69f*a[1].h;
        } else return;
        break;
    case 614: /* Thousand Arrows. Follow the volley, then the recipient. */
        if (f < 145) {
            who = 0;
            const f32 t = gmm_progress(f,6,62), tilt = gmm_progress(f,76,125);
            x = .5f-.35f*t+.65f*tilt; z = .87f-.31f*tilt; y = .24f+.1f*tilt;
            range = fmaxf((420+560*t)*uf,(3.2f+2*t)*a[0].h);
            height = .57f*a[0].h+t*104*uf;
        } else {
            const f32 t = gmm_progress(f,145,238);
            x = -.64f+.26f*t; z = .80f; y = .48f-.19f*t;
            range = fmaxf((800-155*t)*uf,3.45f*a[1].h);
            height = .73f*a[1].h;
        }
        break;
    case 545: /* Searing Shot */
    case 591: /* Diamond Storm */
        if (f < (mv.nat==545 ? 123 : 180)) return;
        x = -.49f; z = .86f; y = .28f;
        range = fmaxf(625*uf,3.8f*a[1].h);
        height = .7f*a[1].h;
        break;
    case 616: { /* Land's Wrath. Rise above the front edge of the crater. */
        if (f < 77) return;
        const f32 t = gmm_progress(f,77,140);
        x = .41f+.31f*t; z = .83f-.26f*t; y = .28f+.16f*t;
        range = fmaxf((530+240*t)*uf,4.4f*a[1].h);
        height = fmaxf(.65f*a[1].h,92*uf);
        break;
    }
    case 834: { /* Wave Crash. Avoid looking through the broad attacker's tail. */
        if (f < 168 || f > 230) return;
        const f32 t = gmm_progress(f,168,212);
        x = .97f; z = -.46f+.57f*t; y = .45f-.16f*t;
        range = fmaxf(4.0f*a[1].h,fmaxf((1050-330*t)*uf,(1.9f-t)*a[0].radius));
        height = .63f*a[1].h;
        break;
    }
    default: return;
    }
    const MvcActor* q = a+who;
    for (int i=0;i<3;i++) {
        const f32 side = i==0 ? q->z[2] : i==2 ? -q->z[0] : 0;
        p->at[i] = q->foot[i]+(i==1 ? height : 0);
        p->eye[i] = p->at[i]+range*(x*side+z*q->z[i]+(i==1 ? y : 0));
    }
    p->subject = who;
}

/* The hit on a status move can be just an end marker. Follow the
 * receiving set's c95 cue without moving the battle's hit or wait. */
static void mvc_sword_field(int f, const MvcActor* a, MvcPose* p, f32 uf, int self, int* locked)
{
    int who = 1;
    f32 yaw, tilt, range, h, lead = 0;
    if (mv.source != 1) return;
    switch (mv.nat) {
    case 461:
        /* Lunar Dance. The c50 rises to ew461_moon, 1200 units above
         * point 0. Keep its eye and lens, bypassing the body framing
         * while the moon is visible. Cut back as it fades for the dance. */
        if (!self || f<16 || f>=110) return;
        p->at[1] = a[0].base[1]+mvpose_near(1200.f,mv.ug);
        *locked = 1;
        return;
    case 756: {
        /* Court Change. Track both sides through the paired c98
         * lift and c108 turn, then push in for the landing lights.
         * The user stays on the same side throughout the exchange. */
        const f32 rise=gmm_progress(f,61,100)*(1.f-gmm_progress(f,155,188));
        const f32 turn=gmm_progress(f,20,171);
        const f32 settle=gmm_progress(f,164,221);
        who=0;
        lead=(700.f-328.f*settle)*uf;
        h=(125.f+295.f*rise-55.f*settle)*uf;
        yaw=1.31f+.42f*turn+.32f*settle;
        tilt=.58f+.09f*rise-.29f*settle;
        range=(1850.f+105.f*rise-650.f*settle)*uf;
        p->lens=52.f+3.f*rise-5.f*settle;
        break;
    }
    case 529: { /* The old c50 start follows the hidden, retreating
                 * attacker. Keep the eased swing centred on the drill
                 * and leave room for the defender's backward recoil. */
        if (self || f < 75) return;
        const f32 strike = gmm_progress(f,75,95);
        const f32 recover = gmm_progress(f,136,176);
        yaw = .66f+.49f*strike-.15f*recover;
        tilt = .17f-.08f*strike+.06f*recover;
        h = .55f*a[1].h;
        range = fmaxf((565-105*recover)*uf,(4.05f-.38f*recover)*a[1].h);
        p->lens = 42;
        break;
    }
    case 559: { /* Fusion Bolt hides both actors during the storm.
                 * The cloud (2000) and ring (1000) sit over the target. */
        if (self || f < 106 || f >= 260) return;
        const f32 fall = gmm_progress(f,167,223);
        const f32 turn = gmm_progress(f,106,254);
        yaw = -.73f+.38f*turn;
        h = (1840-835*fall)*uf;
        range = (1340-495*fall)*uf;
        tilt = (95*uf-h)/range;
        p->lens = 49+8*fall;
        break;
    }
    case 564: /* The ball crosses at 26..57, web impact 52, floor net 56..137. */
        if (self || f < 42) return;
        {
            const f32 unfurl = gmm_progress(f,42,108);
            yaw = -.81f+.23f*unfurl;
            tilt = .35f+.47f*unfurl;
            range = fmaxf((540+132*unfurl)*uf, (3.9f+.62f*unfurl)*a[1].h);
            h = (.47f-.14f*unfurl)*a[1].h;
            p->lens = 42.f;
        }
        break;
    case 582: case 597: case 598: case 599: case 685: case 668: {
        /* Electrify, Aromatic Mist, Eerie Impulse, Venom Drench,
         * Purify and Strength Sap. Lead each flash by 8..18 ticks. */
        if (self) return;
        const int cut = mv.nat==582 ? 72 : mv.nat==597 ? 42 :
                        mv.nat==598 ? 102 : mv.nat==599 ? 48 :
                        mv.nat==685 ? 68 : 82;
        if (mv.nat==668) who = f < cut;  /* drain first, heal second */
        else if (f < cut) return;
        const f32 t = gmm_progress(f,who && mv.nat==668 ? 0 : cut,
                                   who && mv.nat==668 ? cut : (int)mv.frames-1);
        const MvcActor* b = a+who;
        yaw = (who ? -1.f : 1.f)*(.73f-.23f*t);
        tilt = .18f+.09f*t;
        h = .53f*b->h;
        range = fmaxf((530-85*t)*uf,(3.8f-.62f*t)*b->h);
        p->lens = 41;
        break;
    }
    case 580: case 581: case 604: case 678: {
        /* Field moves are self-targeted in battle. If a playback caller
         * also passes an opponent, keep the caster's floor ring in view. */
        if (self) return;
        who = 0;
        const f32 t = gmm_progress(f,13,75);
        yaw = .57f-.12f*t;
        tilt = .32f+.16f*t;
        h = .46f*a[0].h;
        range = fmaxf(500*uf,(3.15f+.98f*t)*a[0].h);
        p->lens = 38;
        break;
    }
    case 669: { /* Solar Blade. Keep the blade to one side of the view
                 * from the first sun impact to the cut to the defender. */
        if (f < 86 || self) return;
        who = f >= 242;
        const MvcActor* b = a+who;
        if (!who) {
            const f32 arc = gmm_progress(f,134,202);
            const f32 lift = gmm_progress(f,174,214);
            /* Move round the beam origin so the caster is in front
             * of the luminous core instead of directly behind it. */
            f32 room, top;
            gmm_fit_room(gmm_room(), &room, &top);
            const f32 margin = room-hypotf(b->foot[0],b->foot[2]);
            const int clear = margin > fmaxf(2.8f*b->h,260*uf);
            if (clear) {
                yaw = f<134 ? .83f+.59f*gmm_progress(f,86,132) : 1.69f+.48f*arc;
                tilt = .22f-.16f*lift;
                h = (.65f+.14f*lift)*b->h;
                range = fmaxf(4.05f*b->h,(444+42*lift)*mv.ug);
                lead = .10f*b->h;
            } else {
                yaw = f<134 ? .56f : 1.43f-.68f*arc;
                tilt = .13f-.15f*lift;
                h = (.65f+.18f*lift)*b->h;
                range = fmaxf(4.05f*b->h,(500+54*lift)*mv.ug);
            }
            p->lens = 51+5*lift;
        } else {
            const f32 settle = gmm_progress(f,265,334);
            yaw = 1.12f-.51f*settle;
            tilt = .41f-.21f*settle;
            h = .51f*b->h;
            range = fmaxf((640-210*settle)*uf,(4.45f-1.24f*settle)*b->h);
            p->lens = 45-4*settle;
        }
        break;
    }
    case 689: { /* Instruct. Leave room for the raised pointer and
                 * cut on the purple pulse to the commanded battler. */
        if (self) return;
        who = f >= 128;
        const f32 lift = gmm_progress(f,9,38)*(1-gmm_progress(f,75,106));
        yaw = who ? -.63f : .7f-.24f*gmm_progress(f,22,119);
        tilt = .19f-.1f*lift;
        h = (.57f+.24f*lift)*a[who].h;
        range = fmaxf(500*uf,(3.65f+.58f*lift)*a[who].h);
        p->lens = 42;
        break;
    }
    case 819: {
        /* Thunder Cage hides both actors. Aim at the second orb over
         * the target, then follow the bolt down to the reveal at 144. */
        if (self || f < 104 || f >= 144) return;
        const f32 arc = gmm_progress(f,107,128);
        const f32 drop = gmm_progress(f,131,144);
        lead = 500*uf*(1-arc);
        h = (1000-200*arc-500*drop)*uf;
        yaw = -.48f+.20f*arc;
        range = (970-135*arc)*uf;
        tilt = (125*uf-h)/range;
        p->lens = 48+6*drop;
        break;
    }
    case 795: { /* c14 hides both actors. The flash and beams are at
                  * y=2850..2950 in field units, above the user's base. */
        if (f < 166 || f >= 354) return;
        who = 0;
        const f32 fire = gmm_progress(f,197,256);
        const f32 fall = gmm_progress(f,252,354);
        const f32 arc = gmm_progress(f,166,350);
        /* Hold on the opening as the ray descends. The wider, lower
         * view exposes the polygon rim of the storm above the stands. */
        const f32 sky = (3280-410*fire-80*fall)*uf;
        lead = (80+82*fire+320*fall)*uf;
        yaw = -.28f-.37f*arc;
        range = (1740+320*arc)*uf;
        h = sky;
        tilt = (105*uf-sky)/range;
        p->lens = 52.f-6*fire-6*fall;
        break;
    }
    default: return;
    }
    const MvcActor* q = a+who;
    range = fmaxf(range,1.55f*q->radius);
    const f32 side = sinf(yaw)*range, front = cosf(yaw)*range;
    for (int i=0; i<3; ++i) {
        const f32 x = i==0 ? q->z[2] : i==2 ? -q->z[0] : 0;
        p->at[i] = q->foot[i]+lead*q->z[i]+(i==1 ? h : 0);
        p->eye[i] = p->at[i]+front*q->z[i]+side*x+(i==1 ? tilt*range : 0);
    }
    p->subject = who;
    *locked = 1;
}

static void mvc_settle(MvcPose* p, const MvcActor* a, const MvcPose* backup, f32 uf, int self,
                       f32 tangent, f32 shake_x, f32 shake_y);
/* How much nearer (a share of the way) the lens has to go not to have this body in front of it, or round it. */
static f32 mvc_past(const MvcPose* p, const MvcActor* q, const f32* foot, f32 h, f32 radius, f32 uf, f32 tangent)
{
    const f32 vx = p->at[0]-p->eye[0], vz = p->at[2]-p->eye[2], far = sqrtf(vx*vx+vz*vz);
    const f32 wx = foot[0]-p->eye[0], wz = foot[2]-p->eye[2];
    if (far<.01f) return 0;
    const f32 there = (wx*vx+wz*vz)/(far*far), beside = fabsf(wx*vz-wz*vx)/far, r = fminf(radius,.6f*h);
    if (there<=-r/far || there>.85f) return 0;
    const f32 over = p->eye[1]+there*(p->at[1]-p->eye[1])-foot[1]-.95f*h;
    const f32 part = (1-mvc_soft((beside-.5f*r)/(.7f*r+.01f)))*(1-mvc_soft(over/(.3f*h)));
    /* not nearer than the subject itself allows, nor wider than a lens of 70 degrees */
    const f32 most = fminf(1-fmaxf(1.4f*q->h,1.35f*q->radius)/far,1-tangent/.7f);
    return gmm_bound(there+(r+.25f*h+10*uf)/far,0,fmaxf(0,most))*part;
}
/* Whoever stands by and is far bigger than the two (a giant beside a small one that moves): how near the lens may come to its middle. 0: it is not one. */
static f32 mvc_towers(const MvcActor* a, int self, f32 h, f32 radius, f32 uf)
{
    return h>2.5f*fmaxf(a[0].h,self ? 0 : a[1].h) ? fmaxf(radius,.45f*h)+uf*20 : 0;
}
/* Such a one is as wide as the way to the subject is long: going this much nearer (a share of the way) does not take the lens past it. */
static int mvc_stuck(const MvcPose* p, const MvcActor* a, int self, const f32* foot, f32 h, f32 radius, f32 uf, f32 past)
{
    const f32 reach = mvc_towers(a,self,h,radius,uf);
    const f32 bx = foot[0]-p->at[0], bz = foot[2]-p->at[2], ex = (1-past)*(p->eye[0]-p->at[0]), ez = (1-past)*(p->eye[2]-p->at[2]);
    if (!reach || bx*bx+bz*bz<=1.04f*reach*reach) return 0;
    const f32 t = gmm_bound((bx*ex+bz*ez)/fmaxf(.01f,ex*ex+ez*ez),0,1), x = bx-t*ex, z = bz-t*ez;
    return x*x+z*z<reach*reach;
}
/* Then the view turns round what it looks at, as far as it takes to have that body neither round the lens nor before it, on the
 * side where the lens is, or on the other one where the room ends. 0: there is no such place. */
static int mvc_skirt(MvcPose* p, const f32* foot, f32 reach, f32 room)
{
    const f32 ex = p->eye[0]-p->at[0], ez = p->eye[2]-p->at[2], bx = foot[0]-p->at[0], bz = foot[2]-p->at[2];
    const f32 far = hypotf(ex,ez), away = hypotf(bx,bz);
    if (far<1 || away<=1.02f*reach) return 0;
    const f32 clear = far*far>away*away-reach*reach ? asinf(reach/away) : acosf(gmm_bound((away*away+far*far-reach*reach)/(2*away*far),-1,1));
    const f32 now = atan2f(bx*ez-bz*ex,bx*ex+bz*ez);
    if (fabsf(now)>=clear) return 1;
    for (int k=0;k<2;k++) {
        const f32 to = (now<0)==(k==0) ? -clear : clear, c = cosf(to)*far/away, s = sinf(to)*far/away;
        const f32 x = p->at[0]+c*bx-s*bz, z = p->at[2]+s*bx+c*bz;
        if (!mvc_within(x,z,room)) continue;
        p->eye[0] = x; p->eye[2] = z;
        return 1;
    }
    return 0;
}
/* A narrow lens looks from far off, and in front of its subject that is beyond the other one, whose back would fill the
 * picture: then from just before that one, with a lens so much wider. The same for whoever else stands on the field: a move
 * on the user itself has the foe there, a double battle two more. */
static f32 mvc_before(MvcPose* p, const MvcState* state, const MvcActor* a, int self, f32 uf, f32 tangent)
{
    const int who = p->subject;
    if (who!=0 && who!=1) return tangent;
    const MvcActor *q = a+who, *o = a+!who;
    f32 on = 0;
    if (!self && !mv.hidden[!who]) {
        /* (not while they strike at each other) */
        const f32 apart = mvc_away(q,o->foot,o->hang)/fmaxf(1,mvc_length(q->base,o->base));
        on = mvc_past(p,q,o->foot,o->h,o->radius,uf,tangent)*mvc_soft((apart-.6f)/.25f);
    }
    for (int i=0;i<state->others;i++) {
        if (mvd.on && !mvd_there(state->other[i].seq)) continue;                     /* (two against two: the script has it out of sight) */
        const f32* foot = state->other[i].foot;
        const f32 x = foot[0]-a[1].base[0], z = foot[2]-a[1].base[2];
        if (!self && x*x+z*z<=1) continue;
        const f32 past = mvc_past(p,q,foot,state->other[i].h,state->other[i].r,uf,tangent);
        if (past>on && !mvc_stuck(p,a,self,foot,state->other[i].h,state->other[i].r,uf,past)) on = past;
    }
    if (on<=0) return tangent;
    for (int j=0;j<3;j++) p->eye[j] += on*(p->at[j]-p->eye[j]);
    return tangent/(1-on);
}
/* What stands about the user in a move that he turns on himself (its clouds, marks, rings, words), in centimetres from his feet: how far to each side, its
 * lower and its upper edge. The effect has one size, whoever uses the move; mvc_compose goes in on the body. For a small one the lens stood in the
 * middle of the effect and cut all of it off. Measured in the game, every sixth tick: what the move's own picture shows whole. */
static const s16 mvc_about[][4] = {
#include "move_camera_about.inc"
};
/* how far such a picture has to go back to the move's own (from, wide: its aim and half height) from the one that fits the body (at, half): 0 to 1 */
static f32 mvc_room(const f32* from, f32 wide, const f32* at, f32 half, const MvcActor* q)
{
    extern int colo_camera_17(void);
    const s16* row = NULL;
    if (wide<=half || !colo_camera_17()) return 0;
    for (u32 i=0;i<sizeof mvc_about/sizeof mvc_about[0] && !row;i++) if (mvc_about[i][0]==(s16)(mv.nat%10000)) row = mvc_about[i];
    if (!row) return 0;
    for (int i=0;i<16;i++) {
        const f32 t = i/16.f, h = half+t*(wide-half), y = at[1]+t*(from[1]-at[1])-q->foot[1];
        if (row[1]*mv.ug<=1.3333f*h && row[2]*mv.ug>=y-h && row[3]*mv.ug<=y+h) return t;
    }
    return 1;
}
static void mvc_compose(MvcState* state, int again, int f, MvcPose* p, const MvcActor* a, const MvcPose* backup,
                        f32 uf, int self, int locked, int proxy, f32 shake_x, f32 shake_y)
{
    int who = p->subject;
    if (who==-2) { who=-1; locked=1; } /* Paired frame. Keep the midpoint. */
    if (self && who == 1) who = 0;
    if (!locked && who < 0) {
        f32 score = 1.50f;
        for (int i = 0; i < (self ? 1 : 2); i++) {
            if (mv.hidden[i]) continue;
            const f32 mid[3] = { a[i].foot[0], a[i].foot[1]+.5f*a[i].h, a[i].foot[2] };
            const f32 delta = mvc_length(p->at,mid)/fmaxf(a[i].h, 120*uf);
            if (delta < score) { score = delta; who = i; }
        }
        if (state->keyed) {
            if (state->of_at != f) { state->of[1] = state->goes_on && state->of_at==f-1 ? state->of[0] : -2; state->of_at = f; }
            /* Whose picture it was keeps it: the user on his way over, though the keys are not where he is, and the target from one blow to the next, though
             * the user is nearer for a moment (Population Bomb went to and fro at every blow). */
            if (!self && who<0 && !state->of[1] && !mv.hidden[0] && mvc_away(a,a[0].base,0) > 20*uf) who = 0;
#ifdef MVFX_POSE_OFFSET
            if (!self && !who && state->of[1]==1 && !mv.hidden[1] && mvpose_goes(0,f)) who = 1;
#endif
            state->of[0] = who;
        }
    }
    /* A key on its way from the user to a giant goes over to him once: not back for the moment in which the user flies through the middle of the picture (Last Resort). */
    if (!self && !locked && state->event>=0 && mv.r>=0 && dxh_rw(mv.r,DX_W_TSIZE)==62) {
        if (state->fresh || state->key_of!=state->event || p->subject>=0) { state->key_of = state->event; state->key_who = who; state->key_turned = 0; }
        if (state->key_turned && !who) who = 1;
        if (!state->key_who && who==1) state->key_turned = 1;
        if (who>=0) state->key_who = who;
    }
    /* Aura Wheel replaces the hidden user with the charge and ring.
     * Keep the launch in frame until the c50 cut to the defender. */
    if (!self && mv.source==1 && mv.nat==783 && who==0 && mv.hidden[0] && f>=18 && f<56)
        proxy = 1;
    if (!locked && !proxy && who >= 0 && mv.hidden[who] && !self && !mv.hidden[!who]) {
        *p = *backup;
        who = backup->subject;
    }
    if (mvc_length(p->eye,p->at) < 1.e-2f) {
        *p = *backup;
        who = backup->subject;
    }
    p->subject = who;
    p->lens = gmm_bound(p->lens, 18.0f, 74.0f);
    const f32 half_deg = .00872664626f;
    f32 tangent = tanf(p->lens*half_deg);
    if (!locked && who >= 0) {
        const MvcActor* q = &a[who];
        const f32 h = q->h, span = fmaxf(h, fminf(1.45f*h,95*uf));
        const f32 original[3] = {p->at[0],p->at[1],p->at[2]}, stood[3] = {p->eye[0],p->eye[1],p->eye[2]};
        const int charge = !who && (mv.nat==905 || mv.nat==10905);
        const f32 center = charge ? .92f : proxy ? .65f : .55f;
        const f32 mid = q->foot[1]+center*h;
        const f32 dx = p->at[0]-q->foot[0], dz = p->at[2]-q->foot[2];
        const f32 horiz = sqrtf(dx*dx+dz*dz);
        const f32 shift = fminf(.22f*span/fmaxf(.001f, horiz), .79f);
        p->at[0] = q->foot[0]+dx*shift; p->at[2] = q->foot[2]+dz*shift;
        f32 high = .20f*h;
        if (mv.source==4 && !charge) {
            /* Scarlet's cameras leave the room over a body that something is to come down through, in a picture that is wide
             * enough for both: as high as the feet allow. */
            const f32 wide = gmm_bound(mvc_length(p->eye,p->at)*tangent,.89f*span,fmaxf(1.75f*span,fminf(215*uf,2.15f*h)));
            high = gmm_bound(.90f*wide-.55f*h,high,h);
        }
        p->at[1] = mid+gmm_bound(.7f*(p->at[1]-mid), (charge ? -.03f : proxy ? -.07f : -.10f)*h, high);
        const f32 allowance = fmaxf(.5f*h+fabsf(p->at[1]-mid), .76f*q->radius+shift*horiz);
        f32 near = fmaxf((charge ? 1.42f : proxy ? 1.08f : .89f)*span, 1.19f*allowance);
        f32 fx_margin = proxy && mv.hidden[who] ? 560*uf : 0;
        if (who && mv.source==4 && (mv.nat==870 || mv.nat==855 || mv.nat==918)) {
            /* The ball of flowers, the bursting crystals, the burning hand: over the head they need more. */
            const f32 over = (mv.nat==870 ? .45f*(1-gmm_progress(f,212,232)) : .18f)*h;
            p->at[1] += over; near += 1.1f*over;
        }
        if (who && mv.nat==856 && f>=85 && f<201) {
            /* Order Up. The food tray is in field units. A very short
             * defender should not take us inside the incoming dish. */
            const f32 t = gmm_progress(f,85,92)*(1-gmm_progress(f,183,201));
            const f32 width = 360*uf*t;
            p->at[0] += 32*uf*t*q->z[0];
            p->at[2] += 32*uf*t*q->z[2];
            near = fmaxf(near,width*tangent);
        }
        if (!who && mv.source==7 && mv.nat==732 && f<84) {
            /* Pika Papow. Before the wide cut the charging ball sits
             * 139 cm forward and 121 cm up. Cover both it and the user. */
            const f32 build=gmm_progress(f,10,31);
            const f32 lift=.38f*h+81.f*uf;
            for (int k=0;k<3;++k) {
                const f32 mid=q->foot[k]+62.f*uf*q->z[k]+(k==1 ? lift : 0.f);
                p->at[k]+=build*(mid-p->at[k]);
            }
            near+=build*fmaxf(0.f,132.f*uf+36.f*mv.ug-near);
        }
        if (!who && mv.source==4 && mv.nat==354) {
            /* Psycho Boost. The ball charges a metre over the head and before it (its point 8, 0 100 120), in the user's own size,
             * 65 cm to its rim; the script has the head at seven tenths from the top of its picture for it. The ball whole, and the
             * body: who holds the head far before the feet, or low, has the ball far out to one side. */
            const f32 t = gmm_progress(f,10,30), size = mvpose_fx(mvp.a), rim = 65*size;
            f32 x[3], y[3], z[3], body[3], ball[3], wide = near;
            mvc_axes(p,x,y,z);
            for (int k=0;k<3;k++) {
                body[k] = q->foot[k]-p->at[k];
                ball[k] = body[k]+q->limb[8][k]+120*size*q->z[k]+(k==1 ? 100*size : 0);
            }
            const f32 bx = mvc_dot(body,x), by = mvc_dot(body,y), up = h*y[1], mx = mvc_dot(ball,x), my = mvc_dot(ball,y), mz = mvc_dot(ball,z);
            f32 cx = 0, cy = 0;
            for (int i=0;i<3;i++) {
                const f32 closer = 1/(1-gmm_bound(mz*tangent/wide,-.5f,.5f));   /* (what is before the body looks larger) */
                const f32 left = fminf(bx-.35f*h,(mx-rim)*closer), right = fmaxf(bx+.35f*h,(mx+rim)*closer);
                const f32 low = fminf(by-12*uf,(my-rim)*closer), top = fmaxf(by+up,(my+rim)*closer);
                cx = .5f*(left+right); cy = .5f*(low+top);
                wide = fmaxf(near,1.03f*fmaxf(.5f*(top-low),.375f*(right-left)));   /* (a picture of four to three) */
            }
            for (int k=0;k<3;k++) {
                const f32 by_it = t*(cx*x[k]+cy*y[k]);
                p->at[k] += by_it; p->eye[k] += by_it;
            }
            near += t*(wide-near);
        }
        if (!who && mv.source==1 && mv.nat==748) {
            /* No Retreat. The user can rise from a prone start and
             * reach over two resting heights during the salute. */
            const f32 stand=gmm_progress(f,65,97);
            const f32 peak=gmm_progress(f,88,113)*(1.f-gmm_progress(f,129,157));
            const f32 lift=h*(.19f*stand+.22f*peak);
            p->at[1]+=lift;
            p->eye[1]+=lift;
            near+=span*(.10f*stand+.24f*peak);
        }
        if (!who && mv.source==1 && mv.nat==777) {
            /* Include the upright pose above Decorate's three floor lights. */
            p->at[1]+=.14f*h;
            p->eye[1]+=.14f*h;
            near+=.15f*span;
        }
        if (!who && mv.source==1 && mv.nat==810) {
            /* The cloud grows from 0.2 to five times its starting
             * mesh size at +24..43. Ease out before it reaches the lens. */
            const f32 plume=gmm_progress(f,22,51)*(1.f-gmm_progress(f,88,119));
            near+=.41f*span*plume;
        }
        if (!who && mv.source==4 && mv.nat==829) {
            /* Follow Power Shift's two climbing orbs up to their
             * exchange at +97. Give the upper rim clearance and
             * ease back down as the pair settles on the caster. */
            const f32 rise=gmm_progress(f,52,97)*(1.f-gmm_progress(f,102,153));
            p->at[1]+=.29f*h*rise;
            p->eye[1]+=.29f*h*rise;
            near+=.31f*span*rise;
        }
        if (mv.nat==861 && !who) {
            /* Spin-up disc substitutes for the hidden body. Ease out
             * before the density ramp to keep the ice rim legible. */
            const f32 u = gmm_progress(f,24,85);
            near *= 1+.72f*u;
            fx_margin = fmaxf(fx_margin,1220*uf*u);
        }
        if (!who && mv.source==1 && mv.nat==752) {
            /* Teatime. Ease toward the pot on the left with enough
             * room for the cup and an actor rising from a low pose. */
            const f32 pour=gmm_progress(f,2,29);
            const f32 stand=gmm_progress(f,24,58);
            const f32 peak=gmm_progress(f,48,71)*(1.f-gmm_progress(f,88,112));
            for (int k=0;k<3;k++) {
                const f32 side=k==0 ? q->z[2] : k==2 ? -q->z[0] : 0.f;
                const f32 shift=k==1 ? (.19f*stand+.19f*peak)*h : -38.f*uf*pour*side;
                p->at[k]+=shift;
                p->eye[k]+=shift;
            }
            near+=span*(.19f*pour+.23f*peak);
            near=fmaxf(near,156.f*mv.ug*pour);
        }
        if (!who && mv.nat%10000==904 && f<48) {
            const f32 lift = gmm_progress(f,6,24);
            p->at[1] += .43f*h*lift;
            near += .36f*h*lift;
        }
        if (!who && mv.nat==901) near = fmaxf(near,1.12f*q->radius);
        if (who && (mv.nat==893 || mv.nat%10000==904)) {
            /* Frame the descending hammer or club above the target.
             * Clear the raised prop before cutting to its contact. */
            const int lead = mv.nat==893 ? 97 : 40;
            const f32 lift = gmm_progress(f,lead-8,lead+5)*(1-gmm_progress(f,(int)mv.hit-20,(int)mv.hit+6));
            const f32 high = ((mv.nat==893 ? 470 : 340)*uf+h);
            p->at[1] += lift*(q->foot[1]+.50f*high-p->at[1]);
            near += lift*fmaxf(0,.65f*high-near);
        }
        if (mv.nat==614 && !who) {
            const f32 t = gmm_progress(f,6,62);
            p->at[1] = q->foot[1]+.57f*h+104*uf*t;
            near = fmaxf(near,(132+180*t)*uf);
        }
        if (proxy) for (int i=0;i<3;i++) p->eye[i] += p->at[i]-original[i];
        const f32 far = fmaxf(near*1.1f, fmaxf(1.75f*span, fminf(215*uf,2.15f*h)));
        f32 x[3], y[3], z[3];
        mvc_axes(p,x,y,z);
        const f32 depth = mvc_length(p->eye,p->at);
        const f32 radius = fmaxf(fmaxf(1.35f*q->radius,fx_margin),gmm_bound(depth*tangent, near, far)/tangent);
        for (int i = 0; i < 3; i++) p->eye[i] = p->at[i]+z[i]*radius;
        const f32 room = who ? 0 : mvc_room(original,mvc_length(stood,original)*tangent,p->at,radius*tangent,q);
        for (int i = 0; i < 3 && room>0; i++) { p->eye[i] += room*(stood[i]-p->eye[i]); p->at[i] += room*(original[i]-p->at[i]); }
    }
#ifdef MVFX_SPREAD_ACTOR
    /* Do not infer a second target from the lane. The battle script
     * establishes when the extra defender actually enters the shot. */
    if (who == 1 && (mv.flags & 1) && !self && !locked) {
        f32 low[3], high[3];
        for (int i = 0; i < 3; i++) {
            low[i] = high[i] = a[1].foot[i];
            if (i==1) high[i] += a[1].h;
        }
        int count = 0;
        for (int j = 0; j < 4; j++) {
            f32 data[3], h;
            if (!mvfx_spread_actor(j,data,&h)) continue;
            for (int i = 0; i < 3; i++) {
                low[i] = fminf(low[i],data[i]);
                high[i] = fmaxf(high[i],data[i]+(i==1 ? h : 0));
            }
            count++;
        }
        if (count) {
            f32 x[3], y[3], z[3];
            mvc_axes(p,x,y,z);
            const f32 half = .5f*mvc_length(low,high);
            const f32 distance = fmaxf(mvc_length(p->eye,p->at), 1.24f*half/tangent);
            for (int i = 0; i < 3; i++) {
                p->at[i] = .5f*(low[i]+high[i]);
                p->eye[i] = p->at[i]+distance*z[i];
            }
        }
    }
#endif
    if (!self && !locked) mvc_spread(f,a,p);
    /* A large defender leans out of its neutral silhouette at impact.
     * Ease back on the affected cuts before camera collision and room fit. */
    if (!self && ((mv.nat>=834 && mv.nat<=905) || mv.nat==30906)) {
        f32 pull = 0, lift = 0;
        if (mv.nat==905) {
            if (f<204) {
                /* The electric globe spins above the attacker's crown. */
                const f32 t = gmm_progress(f,35,63);
                pull = .24f*t;
                lift = t*fmaxf(.32f*a[0].h,65*uf);
            } else if (f<331) {
                const f32 t = gmm_progress(f,204,217);
                pull = .34f*t;
                lift = .15f*a[1].h*t;
            }
        } else if (mv.nat==30906) {
            /* The stellar strike and the recoil share a target shot.
             * Include the raised silhouette above the incoming stars. */
            const f32 t = gmm_progress(f,150,176)*(1-gmm_progress(f,322,345));
            pull = .39f*t;
            lift = .18f*a[1].h*t;
        } else if (mv.nat==860) {
            const f32 t = gmm_progress(f,52,68)*(1-gmm_progress(f,174,189));
            pull = .25f*t;
            lift = .10f*a[1].h*t;
        } else if (mv.nat==834 && f>=168 && f<=230) {
            pull = .18f;
        } else if (mv.nat==879) {
            /* The spinning wheel is below the caster's floating pose. */
            const f32 t = gmm_progress(f,52,69)*(1-gmm_progress(f,131,145));
            const f32 strike = gmm_progress(f,158,195)*(1-gmm_progress(f,317,345));
            pull = .47f*t + .22f*strike;
            lift = -.71f*a[0].h*t + .12f*a[1].h*strike;
        }
        if (pull>0) {
            for (int i=0;i<3;i++) p->eye[i] += pull*(p->eye[i]-p->at[i]);
            p->at[1] += lift;
            p->eye[1] += lift;
        }
    }
    if (!self && mv.source==4 && mv.nat==912 && f>=64 && f<165) {
        /* The pistons emerge beyond the actor bounds. Ease back at their
         * widest extent, retaining the release and the source field angle. */
        const f32 widen = (.16f-.07f*gmm_progress(f,103,126))*(1-gmm_progress(f,146,165));
        for (int k=0;k<3;k++) p->eye[k] += widen*(p->eye[k]-p->at[k]);
    }
    mvc_with(state,p,a,self,who,f,state->fresh,again);
    if (!locked && who>=0) tangent = mvc_before(p,state,a,self,uf,tangent);
    mvc_heads(state,p,p,a,self,!locked && who>=0,again,0);
    mvc_settle(p,a,backup,uf,self,tangent,shake_x,shake_y);
}

/* The last word on every shot: over a near body instead of through it, the shake, and inside the room, above its floor. */
/* The bodies that the lens keeps out of: the two, and in a battle of two against two whoever else is there and in sight. */
static int mvc_bodies(const MvcActor* a, int self, MvcActor* all)
{
    int n = self ? 1 : 2;
    for (int i=0;i<n;i++) all[i] = a[i];
    for (int i=0;mvd.on && mv.r>=0 && i<mvc_state[mv.r].others;i++) {
        const f32* foot = mvc_state[mv.r].other[i].foot;
        const f32 x = foot[0]-a[1].base[0], z = foot[2]-a[1].base[2];
        if (!mvd_there(mvc_state[mv.r].other[i].seq) || (!self && x*x+z*z<1)) continue;
        all[n] = a[0];
        for (int j=0;j<3;j++) all[n].foot[j] = all[n].base[j] = foot[j];
        all[n].h = mvc_state[mv.r].other[i].h; all[n++].radius = mvc_state[mv.r].other[i].r;
    }
    return n;
}
static f32 mvc_turned_by(f32 a) { return remainderf(a,6.2831853f); }
/* how far off the line to the giant the lens has to be, for it to be out of his reach and to look past his trunk */
static f32 mvc_clear_of(f32 away, f32 far, f32 reach, f32 trunk)
{
    const f32 ring = acosf(gmm_bound((away*away+far*far-reach*reach)/(2*away*far),-1,1));
    return fmaxf(ring,far*far>away*away-trunk*trunk ? asinf(fminf(1,trunk/away)) : 0);
}
/* The lens is beyond the wall, and so is the point it looks at: one who stands inside, but close to the wall, has his head or his chest there, on and off by a hand's breadth. The lens was
 * put to the wall straight from where it was, wherever that is, and leapt to and from there each time that this point went through the wall. Now it stands where the line of sight comes into
 * the hall, or, where that passes outside of it, at the place of the wall that is nearest to it, and looks the way that is meant: the same as from the wall when the point is inside.
 * Where the view is of one who is out there himself, or of none of the two, it stands where it did. */
static void mvc_comes_in(MvcPose* p, const MvcActor* a, int self, f32 room)
{
    MvcPose in = *p;
    const f32 from[3] = { p->eye[0], p->eye[1], p->eye[2] }, to[2] = { p->at[0], p->at[2] };
    const f32 d[3] = { p->at[0]-from[0], p->at[1]-from[1], p->at[2]-from[2] }, v2 = d[0]*d[0]+d[2]*d[2], wall = room/fmaxf(room,hypotf(from[0],from[2]));
    f32 his = 0;
    for (int i=0;i<(self ? 1 : 2) && v2>.0001f;i++)
        his = fmaxf(his,mvc_soft((room-hypotf(a[i].foot[0],a[i].foot[2]))/4)*(1-mvc_soft((hypotf(to[0]-a[i].foot[0],to[1]-a[i].foot[2])/fmaxf(a[i].radius,.5f*a[i].h)-.8f)/.4f)));
    p->eye[0] *= wall; p->eye[2] *= wall;
    if (!(his>0)) return;
    f32 s = gmm_bound(-(from[0]*d[0]+from[2]*d[2])/v2,0,1);                                 /* where it is nearest to the middle of the hall */
    const f32 x = from[0]+s*d[0], z = from[2]+s*d[2], q = hypotf(x,z), k = fminf(0,room/fmaxf(1,q)-1);
    if (q<room) s = fmaxf(0,s-sqrtf((room*room-q*q)/v2));
    for (int i=0;i<3;i++) in.eye[i] += s*d[i];
    in.eye[0] += k*x; in.eye[2] += k*z; in.at[0] += k*x; in.at[2] += k*z;
    for (int i=0;i<3;i++) p->eye[i] += his*(in.eye[i]-p->eye[i]);
    const f32 on = hypotf(in.at[0]-in.eye[0],in.at[2]-in.eye[2]), off = hypotf(to[0]-p->eye[0],to[1]-p->eye[2]), way = atan2f(d[2],d[0]);
    const f32 by = way+(1-his)*remainderf(atan2f(to[1]-p->eye[2],to[0]-p->eye[0])-way,6.2831853f), len = on+(1-his)*(off-on);
    p->at[0] = p->eye[0]+len*cosf(by); p->at[2] = p->eye[2]+len*sinf(by);
}
/* The lens has been moved to the side of the one, along the wall (mvc_beside_him), and is much nearer to him than it is meant to be: the other one, whom the script's own view
 * has in the picture beyond him, would be past its edge. It turns towards that one as far as he needs, and no further than its own one can bear. */
static void mvc_shows_both(MvcPose* p, const MvcActor* a, int one, const MvcPose* meant)
{
    f32 at[2], x[3], y[3], z[3];
    const f32 wide = 1.3333f*tanf(meant->lens*.00872664626f), edge = atanf(.86f*1.3333f*tanf(p->lens*.00872664626f));
    const f32 *o = a[!one].foot;
    const f32 v[3] = { o[0]-meant->eye[0], o[1]+.5f*a[!one].h-meant->eye[1], o[2]-meant->eye[2] };
    mvc_axes(meant,x,y,z);
    const f32 deep = -mvc_dot(v,z), there = deep>1 ? mvc_soft((1.15f-fabsf(mvc_dot(v,x))/(deep*wide))/.3f) : 0;
    const f32 lx = p->at[0]-p->eye[0], lz = p->at[2]-p->eye[2];
    if (!(there>0) || lx*lx+lz*lz<.01f) return;
    for (int i=0;i<2;i++) { const f32 dx = a[i].foot[0]-p->eye[0], dz = a[i].foot[2]-p->eye[2]; at[i] = atan2f(lx*dz-lz*dx,lx*dx+lz*dz); }
    const f32 side = at[!one]<0 ? -1.f : 1.f, need = side*at[!one]-edge, bear = fmaxf(0,edge+side*at[one]);
    const f32 can = 1-mvc_soft((need-bear)/.15f);                                             /* (not half out of the picture himself for one who does not come into it) */
    const f32 turn = side*there*can*mvc_soft(mvc_moved[one]/.45f)*gmm_bound(need,0,bear), c = cosf(turn), s = sinf(turn);
    p->at[0] = p->eye[0]+c*lx-s*lz; p->at[2] = p->eye[2]+s*lx+c*lz;
}
/* A giant is attacked, and the picture is of the one who attacks it. A wide one's arms reach half way across to him, and over them he was a dot seen from
 * straight above, in every third move from his first step on. So the lens goes round him (`o`), and
 * the aim with it, as far as it takes to have the giant neither round it nor before him: his place in the picture stays the script's. Within a shot (`on`) it keeps its side of the giant while the script's view wavers in line with it (the Torque moves shake there), follows
 * it to the other side when that one has gone over, and sets off and arrives gently, with eight degrees a tick at the most. What it has been turned by stays
 * while the script has the giant out of sight (`there` 0). With four on the field the line to him runs aslant, past the feet at the ends of such arms: there
 * it keeps a little farther off, and looks eight ticks ahead of one who runs. */
static void mvc_past_giant(MvcState* s, MvcPose* p, const f32* o, const MvcActor* g, f32 reach, int on, int there)
{
    const f32 ex = p->eye[0]-o[0], ez = p->eye[2]-o[2], bx = g->foot[0]-o[0], bz = g->foot[2]-o[2];
    const f32 far = hypotf(ex,ez), away = hypotf(bx,bz);
    f32 room, top;
    mvc_fit_room(1,&room,&top);
    room = fmaxf(room,20);
    if (far<=1 || away<=1) return;
    on = on && s->past[1].side;
    const f32 trunk = .75f*reach, wide = (mvd.on && g->radius>g->h ? 1.15f : 1.f)*reach;
    const f32 then = on ? fminf(away,fmaxf(away-(mvd.on ? 8.f : 0.f)*(s->past[1].away-away),.3f*reach)) : away;
    const f32 clear = !there || p->eye[1]>=g->foot[1]+1.1f*g->h ? 0 : fmaxf(mvc_clear_of(away,far,wide,trunk),mvc_clear_of(then,far,wide,trunk));
    const f32 script = atan2f(bx*ez-bz*ex,bx*ex+bz*ez);
    int side = on ? s->past[1].side : script<0 ? -1 : 1;
    if (side*script<-.3f) side = -side;
    f32 ours = script;
    for (int k=0;k<2 && side*script<clear;k++,side=-side) {
        const f32 to = side*clear, c = cosf(to)*far/away, d = sinf(to)*far/away;
        const f32 x = o[0]+c*bx-d*bz, z = o[2]+d*bx+c*bz;
        if (!mvc_within(x,z,room) && !(on && !k)) continue;
        ours = to;
        break;
    }
    if (on && !there) ours = mvc_turned_by(script+s->past[1].ours-s->past[1].script);
    else if (on) {
        const f32 to = mvc_turned_by(ours-s->past[1].ours), own = fabsf(mvc_turned_by(script-s->past[1].script));
        const f32 most = fmaxf(own+.02f,fminf(fminf(.14f,fabsf(s->past[1].speed)+.02f),sqrtf(.04f*fabsf(to))));
        s->past[0].speed = gmm_bound(to,-most,most);
        ours = mvc_turned_by(s->past[1].ours+s->past[0].speed);
    }
    s->past[0].side = side; s->past[0].script = script; s->past[0].ours = ours; s->past[0].away = away;
    if (ours!=script) {
        const f32 c = cosf(ours-script), d = sinf(ours-script), x = p->at[0]-o[0], z = p->at[2]-o[2];
        p->eye[0] = o[0]+c*ex-d*ez; p->eye[2] = o[2]+d*ex+c*ez;
        p->at[0] = o[0]+c*x-d*z; p->at[2] = o[2]+d*x+c*z;
    }
}
static MvcPose mvc_meant;                /* the view before the walls */
static MvcPose mvc_script;               /* and before a giant target's own rules (mvc_settle) */
/* past: the lens has been taken round the giant that is the target, and does not go over it */
static int mvc_level;            /* the lens stands clear of those who take no part (mvc_keep_him): not lifted over them */
static void mvc_settled(MvcPose* p, const MvcActor* a, const MvcPose* backup, f32 uf, int self,
                        f32 tangent, f32 shake_x, f32 shake_y, int past)
{
    MvcActor all[6];
    mvc_meant = *p; mvc_meant.lens = 114.59156f*atanf(tangent);
    mvc_tight[0] = mvc_tight[1] = 0; mvc_moved[0] = mvc_moved[1] = 0;
    const int bodies = mvc_bodies(a,self,all);
    const f32 floor = fminf(a[0].base[1], a[1].base[1]);
    const f32 half_deg = .00872664626f;
    f32 room, top;
    mvc_fit_room(1, &room, &top);
    room = fmaxf(room, 20.0f);
    top = fmaxf(15.0f, top);
    /* If an interpolated shot flies through a near battler lift the
     * dolly over it, instead of reversing its direction or losing a turn. */
    for (int i = 0; i < bodies; i++) {
        if (i < (self ? 1 : 2) && (mv.hidden[i] || (past && i==1))) continue;
        if (!i && mvc_outside) continue;
        const MvcActor* q = all+i;
        const f32 dx = p->eye[0]-q->foot[0], dz = p->eye[2]-q->foot[2];
        const f32 r = fmaxf(q->radius, .42f*q->h)+uf*22;
        const f32 t = gmm_bound((1.46f-sqrtf(dx*dx+dz*dz)/r)/.46f, 0, 1);
        const f32 high = q->foot[1]+1.21f*q->h+12*uf;
        if (floor+top < q->foot[1]+1.1f*q->h) continue;                          /* no way over it under this roof: round it, below */
        if (i >= (self ? 1 : 2) && (mvc_level || q->h > 2.5f*fmaxf(a[0].h,a[1].h))) continue;   /* (over a giant that takes no part the two are dots seen from straight above) */
        const f32 under = gmm_bound((q->foot[1]-p->eye[1])/(.35f*q->h),0,1);     /* it hangs in the air above the lens */
        p->eye[1] += (1-under)*t*t*(3-2*t)*fmaxf(0, high-p->eye[1]);
    }
    /* Camera-space c57 displacements are limited to a fraction of the
     * visible plane. Preserve the source's periods and phase. */
    if (shake_x || shake_y) {
        const f32 lim = .095f*mvc_length(p->eye,p->at)*tangent;
        f32 x[3], y[3], z[3];
        mvc_axes(p,x,y,z);
        for (int i = 0; i < 3; i++) {
            const f32 d = x[i]*gmm_bound(shake_x*uf,-lim,lim)+y[i]*gmm_bound(shake_y*uf,-lim,lim);
            p->eye[i] += d; p->at[i] += d;
        }
    }
    const f32 before = mvc_length(p->eye,p->at);
    /* First shorten the track along its own axis. Only project directly
     * onto the room boundary when the focus lies outside the room. */
    f32 factor = 1;
    const f32 dx = p->eye[0]-p->at[0], dz = p->eye[2]-p->at[2];
    const f32 v2 = dx*dx+dz*dz, d = p->at[0]*dx+p->at[2]*dz;
    const f32 c = room*room-p->at[0]*p->at[0]-p->at[2]*p->at[2];
    if (c > 0 && v2 > .0001f) factor = fminf(1, (sqrtf(d*d+c*v2)-d)/v2);
    for (int i=0;i<3;i++) p->eye[i] = p->at[i]+factor*(p->eye[i]-p->at[i]);
    const f32 rr = sqrtf(p->eye[0]*p->eye[0]+p->eye[2]*p->eye[2]);
    const int outside = rr > room && c <= 0 && mvc_walls();
    if (outside) mvc_comes_in(p,a,self,room);
    else if (rr > room) { p->eye[0] *= room/rr; p->eye[2] *= room/rr; }
    const f32 stood[2] = { p->eye[0], p->eye[2] };
    mvc_bring_in(p->eye);
    mvc_at_wall = factor < 1 || rr > room || p->eye[0] != stood[0] || p->eye[2] != stood[1];
    const f32 minimum = fmaxf(2.6f, fminf(80*uf, .10f*before));
    p->eye[1] = gmm_bound(p->eye[1],floor+minimum,floor+top);
    /* A room ceiling can prevent an overhead pass above a giant. Slide
     * the lens around its near side instead of cutting through its body. */
    for (int i = 0; i < bodies; i++) {
        if (i < (self ? 1 : 2) && (mv.hidden[i] || (past && i==1))) continue;
        const MvcActor* q = all+i;
        const f32 ax = p->eye[0]-q->foot[0], az = p->eye[2]-q->foot[2];
        const f32 dy = p->eye[1]-q->foot[1];
        const f32 reach = fmaxf(q->radius,.45f*q->h)+uf*20;
        const f32 len = sqrtf(ax*ax+az*az);
        if (dy > q->h*1.1f) continue;
        if (i >= (self ? 1 : 2) && p->subject >= 0 && mvc_towers(a,self,q->h,q->radius,uf) && mvc_skirt(p,q->foot,reach,room)) continue;
        if (len >= reach) continue;
        const int one = i < (self ? 1 : 2);
        const f32 ux = len > .001f ? ax/len : q->z[0];
        const f32 uz = len > .001f ? az/len : q->z[2];
        const f32 x = q->foot[0]+ux*reach, z = q->foot[2]+uz*reach;
        f32 to[2];
        int side;
        if (mvc_within(x,z,room)) { p->eye[0] = x; p->eye[2] = z; }
        else if ((side = mvc_beside_him(q->foot,ux,uz,reach,room,one ? mvc_kept[i] : 0,to,mvc_meant.eye,one ? mvc_aside_by[i] : NULL,one ? mvc_moved+i : NULL)) != 0) {
            p->eye[0] = to[0]; p->eye[2] = to[1];
            if (one) mvc_tight[i] = side;
        } else {
            const f32 d = sqrtf(q->foot[0]*q->foot[0]+q->foot[2]*q->foot[2]);
            if (d > .01f) {
                const f32 k = 1-fminf(reach,d+room)/d;
                p->eye[0] = k*q->foot[0]; p->eye[2] = k*q->foot[2];
            }
        }
    }
    if (mvc_walls() && mvc_length(p->eye,p->at) < 1.0f && before > 1.0f)      /* (what it looks at is at the wall, and so is the lens: it looks on the way it did) */
        for (int i=0;i<3;i++) p->at[i] = p->eye[i]+1.01f*(mvc_meant.at[i]-mvc_meant.eye[i])/before;
    const f32 after = mvc_length(p->eye,p->at);
    if (after < 1.0f) {
        /* A world-space tilt may aim directly at the room boundary.
         * In that singular case the substitute shot must respect the
         * same bounds, even if the actor itself is outside the cylinder. */
        *p = *backup;
        const f32 length = sqrtf(p->eye[0]*p->eye[0]+p->eye[2]*p->eye[2]);
        if (length > room) { p->eye[0]*=room/length; p->eye[2]*=room/length; }
        mvc_bring_in(p->eye);
        p->eye[1] = gmm_bound(p->eye[1],floor+2.6f,floor+top);
        if (mvc_length(p->eye,p->at) < 1.0f) {
            p->eye[0] *= .8f;
            p->eye[2] *= .8f;
            p->eye[1] = floor + (p->at[1] > floor+8 ? 3 : 13);
        }
        return;
    }
    p->lens = gmm_bound(atanf(tangent*fmaxf(1,before/after))/half_deg, 18, 80);
    for (int i=0;i<2 && !self;i++) if (mvc_tight[i] && !mv.hidden[!i]) mvc_shows_both(p,a,i,&mvc_meant);
    /* A purely vertical look vector is singular for XD's fixed up axis. */
    if (fabsf(p->eye[0]-p->at[0])+fabsf(p->eye[2]-p->at[2]) < .01f) p->at[2] += .1f;
}
/* The picture is of the giant, or of both at his feet, and the script has the lens inside his reach: back along its own line until it is outside.
 * Lifted on the spot, as it was, it saw him from straight above, his back all over the picture (Flare Blitz, Magma Storm, Hurricane, Meteor Mash).
 * Not where the picture is of somebody beside him, nor where that way leads through him: over him, there, as before.
 * `kept`: how much of that there was at the tick before, within the same shot. */
static void mvc_out_of_giant(MvcState* s, MvcPose* p, const MvcActor* g, f32 body, f32 uf, f32 kept, int there)
{
    const f32 reach = 1.4f*body, over = g->foot[1]+1.21f*g->h+12*uf;
    const f32 dx = p->eye[0]-p->at[0], dy = p->eye[1]-p->at[1], dz = p->eye[2]-p->at[2], flat = hypotf(dx,dz);
    s->past[0].mine = kept;
    if (flat<.01f || !(there || kept>0)) return;
    const f32 ax = p->at[0]-s->past[0].hub[0], az = p->at[2]-s->past[0].hub[1], away = hypotf(ax,az)/body, along = (ax*dx+az*dz)/flat;
    const f32 mine = fmaxf(1-mvc_soft((away-.9f)/.25f),kept)*(1-mvc_soft((-along/body-.5f)/.3f));
    s->past[0].mine = mine;
    const f32 in = reach*reach-ax*ax-az*az;
    if (mine<=0 || in<=0 || p->eye[1]>=over) return;
    f32 to = sqrtf(along*along+in)-along;
    if (dy>0) to = fminf(to,(over-p->at[1])*flat/dy);
    if (to<=flat) return;
    /* (a blow swings the aim towards the lens, nearly up to it: back along the line, or the picture nods to the floor) */
    const f32 back = mine*fmaxf(0,along-.5f*body)*mvc_soft((to-flat)/(.3f*body));
    p->at[0] -= back*dx/flat; p->at[2] -= back*dz/flat;
    to = flat+mine*(to-flat)+back;
    p->eye[0] = p->at[0]+dx*to/flat; p->eye[1] = fminf(p->at[1]+dy*to/flat,fmaxf(over,p->eye[1])); p->eye[2] = p->at[2]+dz*to/flat;
    if (g->radius>g->h) {
        /* The feet of one that is wider than high (Ferrothorn's arms) stand at his sides just where the lens comes out: over them, while he stands on the ground. */
        const f32 side = 1-(dx*g->z[0]+dz*g->z[2])/flat, high = g->base[1]+.8f*g->h;
        const f32 by = mvc_soft((side-.2f)/.3f)*mvc_soft((to-flat)/(.3f*body))*(1-mvc_soft((g->foot[1]-g->base[1]-g->hang)/(.25f*g->h)));
        p->eye[1] += by*fmaxf(0,high-p->eye[1]);
    }
}
/* Past a giant target: over it as long as the picture is of the giant or of both, round it as far as the picture is of the user, or on its way between the two
 * with the floor on his side in it. Within a shot it goes from the one way to the other in a third of a second, or as fast as the picture does. */
static void mvc_settle(MvcPose* p, const MvcActor* a, const MvcPose* backup, f32 uf, int self,
                       f32 tangent, f32 shake_x, f32 shake_y)
{
    mvc_script = *p; mvc_script.lens = 114.59156f*atanf(tangent);
    if (self || mv.r<0 || dxh_rw(mv.r,DX_W_TSIZE)!=62) {
        mvc_settled(p,a,backup,uf,self,tangent,shake_x,shake_y,0);
        return;
    }
    MvcState* s = mvc_state+mv.r;
    if (s->past[0].at!=s->last) { s->past[1] = s->past[0]; memset(&s->past[0],0,sizeof s->past[0]); s->past[0].at = s->last; }
    const MvcActor* g = a+1;
    const f32 reach = fmaxf(g->radius,.45f*g->h)+20*uf, far = mvc_length(p->eye,p->at);
    f32 his = !p->subject, gone = 0;
    if (p->subject<0 && hypotf(p->eye[0]-g->foot[0],p->eye[2]-g->foot[2])<1.46f*reach)
        his = mvc_soft((hypotf(p->at[0]-g->foot[0],p->at[2]-g->foot[2])/reach-.9f)/.25f);
    for (int k=0;k<3;k++) {
        const f32 d = p->eye[k]-p->at[k]-s->past[1].eye[k]+s->past[1].aim[k];
        gone += d*d;
        s->past[0].eye[k] = p->eye[k]; s->past[0].aim[k] = p->at[k];
    }
    /* (these three have him back in sight shortly before the picture changes, with a foot of his where the lens stands: it sets off before that) */
    static const u16 back[][3] = { {43,92,108}, {545,106,122}, {614,113,130} };
    int there = !mv.hidden[1];
    for (u32 k=0;k<sizeof back/sizeof *back;k++) there |= mv.source==1 && mv.nat==back[k][0] && s->last>=back[k][1] && s->last<=back[k][2];
    const f32 on_by = mvc_length(p->at,s->past[1].aim), most = .05f+on_by/(1.4f*reach), body = fmaxf(g->radius,.42f*g->h)+22*uf;
    const int on = !s->fresh && s->past[1].at==s->last-1 && gone<.18f*far*far && on_by<.35f*fmaxf(far,1.4f*body*s->past[1].mine);
    /* The picture has been of the giant: the circle that the lens keeps to follows him slowly, so that it stays where it is when a blow shakes him, and it does not
     * go to the user or in to the script's own place because the blow swings the aim away from him for a few ticks (Ancient Power). */
    for (int k=0;k<2;k++) s->past[0].hub[k] = on ? s->past[1].hub[k]+.2f*(g->foot[2*k]-s->past[1].hub[k]) : g->foot[2*k];
    const f32 kept = on ? fminf(s->past[1].mine,1-mvc_soft((hypotf(p->at[0]-s->past[0].hub[0],p->at[2]-s->past[0].hub[1])/body-1.15f)/.25f)) : 0;
    if (p->subject) his = fminf(his,1-kept);
    if (on && there) his = s->past[1].his+gmm_bound(his-s->past[1].his,-most,most);
    s->past[0].his = his;
    MvcPose by = *p;
    if (his<1) {
        mvc_out_of_giant(s,p,g,body,uf,kept,there);
        mvc_settled(p,a,backup,uf,self,tangent,shake_x,shake_y,0);
    }
    if (his<=0) return;
    /* the point it goes round: he himself, or, while he is out of sight or the picture on its way, the one that lies beside the aim as he last did */
    f32 o[3] = { p->at[0], p->at[1], p->at[2] }, off[2] = { s->past[1].off[0], s->past[1].off[1] };
    if (!p->subject && !mv.hidden[0]) { off[0] = a->foot[0]-p->at[0]; off[1] = a->foot[2]-p->at[2]; }
    else if (!on) off[0] = off[1] = 0;
    const f32 part = fminf(1,.5f*far/fmaxf(.01f,hypotf(off[0],off[1])));
    for (int k=0;k<2;k++) o[2*k] += s->past[0].off[k] = part*off[k];
    mvc_past_giant(s,&by,o,g,reach,on,there);
    mvc_settled(&by,a,backup,uf,self,tangent,shake_x,shake_y,1);
    if (his>=1) { *p = by; return; }
    const f32 t = mvc_soft(his);
    for (int k=0;k<3;k++) { p->eye[k] += t*(by.eye[k]-p->eye[k]); p->at[k] += t*(by.at[k]-p->at[k]); }
    p->lens += t*(by.lens-p->lens);
}

/* The HP bars. The user's stands in the upper corner of its side of the screen while the words say what it does, the target's from the blow on,
 * whichever end of the field the picture is taken from; two against two that of a side's second place is one row further down. A tall one's head
 * came to stand behind them: Snorlax for a second after every blow, Dragonite at the far end behind the bar of the one who used the move, whoever
 * Wild Charge had struck behind its own. There the lens looks up or down a little, whichever way it takes less, until the heads are clear of the
 * bars and the bodies, too, as far as may be with both of them in the picture. It stays where it is. Who has run to the other counts for nothing.
 * Which way and how far is settled at the move's start for all of it: its camera is played once beforehand (host/move_timing.inc), and for every
 * other tick of that is noted what each tilt would cost. The cheapest line through all of them turns slowly, turns once instead of there and
 * back, has turned before the bar comes, and is free at a cut. COLO_CAMERA_17=0: as before */
enum { MVB_WAYS = 25, MVB_NODES = 450, MVB_TICKS = 2*MVB_NODES };    /* (.03 of half the picture's height apart, up to .36 either way) */
typedef struct { f32 at[3][3], wide[2], home; } MvcSeen; /* from the lens, right, up and away: top of the head, chin, feet; half as wide as head and body; 1: in its place */
static struct {
    u32 of; int run, ticks, made;
    MvcPose last;
    f32 cost[MVB_NODES][MVB_WAYS], quick[MVB_NODES], way[MVB_TICKS];     /* quick: how fast the picture itself goes there, 0..1 */
    u8 from[MVB_NODES][MVB_WAYS], cut[MVB_TICKS];
} mvc_plan;
static f32 mvc_barred(const MvcSeen* b, int n, const f32 bar[2][4], f32 by, f32 t, f32 edge[2][2])
{
    const f32 c = cosf(by), s = sinf(by);
    f32 cost = 0;
    for (int w=0;w<n;w++) {
        f32 x[3], y[3], deep = 1;
        if (b[w].home<0) continue;
        for (int k=2;k>=0;k--) {
            deep = t*fmaxf(.5f,b[w].at[k][2]*c+b[w].at[k][1]*s);
            x[k] = b[w].at[k][0]/(1.3333f*deep); y[k] = (b[w].at[k][1]*c-b[w].at[k][2]*s)/deep;
        }
        for (int o=0;o<2;o++) for (int part=0;part<2 && bar[o][3]>0;part++) {
            /* (the head; then the rest of it, which counts for less) */
            const f32 r = b[w].wide[part]/(1.3333f*deep), at = bar[o][0]*(part ? .5f*(x[1]+x[2]) : .5f*(x[0]+x[1]));
            const f32 across = fminf(at+r,.93f)-fmaxf(at-r,.21f), up = fminf(y[part],bar[o][2])-fmaxf(y[part+1],bar[o][1]);
            if (across<=0 || up<=0) continue;
            const f32 hid = across/(2*r)*up/fmaxf(.02f,y[part]-y[part+1]);
            cost += bar[o][3]*b[w].home*(part ? .5f*fmaxf(0,hid-.25f) : fmaxf(0,hid-.10f));
        }
        const f32 low = fmaxf(0,-.95f-y[2]), high = fmaxf(0,y[0]-.94f);
        if (edge[w][0]<0) { edge[w][0] = low; edge[w][1] = high; }                /* (what is out of the picture as it is) */
        cost += 1.5f*fmaxf(0,low-edge[w][0])+4*fmaxf(0,high-edge[w][1]);
    }
    return cost;
}
static f32 mvc_tilt(int i) { return .03f*(f32)(i-MVB_WAYS/2); }
/* its side's second place, whose bar is one row further down (it keeps it, too, when it is the last of its side and stands in the middle) */
static int mvc_second(int o, const MvcActor* q)
{
    extern gptr fightOutPokemon_GetSequencePtr(gptr out);
    const gptr out = o ? mv.tgt : mv.user, seq = out ? fightOutPokemon_GetSequencePtr(out) : 0;
    for (int k=0;k<4;k++) if (seq && rd32(0x80478170u+16*k+8)==seq) return 1;
    return mvd.on && q->base[0]*q->base[2]<0;
}
/* a tick of the play beforehand */
static void mvc_bars_note(const MvcState* state, const MvcPose* p, const MvcActor* a, int self, int f)
{
    static const f32 rows[2][2] = { {.55f,.79f}, {.29f,.51f} };                   /* (lower and upper edge, of half the picture's height) */
    const f32 t = tanf(p->lens*.00872664626f), gap = fmaxf(1,mvc_length(a[0].base,a[1].base));
    const int n = self ? 1 : 2, node = f/2;
    MvcSeen b[2];
    f32 bar[2][4] = {{0}}, edge[2][2] = { {-1,-1}, {-1,-1} }, x[3], y[3], z[3];
    if (f<0 || f>=MVB_TICKS) return;
    mvc_plan.cut[f] = state->shot || f!=mvc_plan.ticks;
    mvc_plan.ticks = f+1;
    if (f&1) return;
    mvc_plan.quick[node] = f ? gmm_bound(tanf(fminf(1,.0174533f*mvc_apart(&mvc_plan.last,p)))/(.08f*t),0,1) : 1;
    mvc_plan.last = *p;
    for (int o=0;o<(self || mvp.status ? 1 : 2);o++) {
        bar[o][0] = a[o].base[0]<0 ? -1 : 1;
        memcpy(bar[o]+1,rows[mvc_second(o,&a[o])],sizeof rows[0]);
        bar[o][3] = o ? gmm_progress(f,(int)mv.hit-4,(int)mv.hit+4) : 1-gmm_progress(f,26,38);
    }
    mvc_axes(p,x,y,z);
    for (int w=0;w<n;w++) {
        const f32 h = state->face[w][1], from = hypotf(a[w].foot[0]-a[w].base[0],a[w].foot[2]-a[w].base[2]);
        b[w].home = mv.hidden[w] ? -1 : 1-mvc_soft((from/gap-.05f)/.20f);
        b[w].wide[0] = .16f*h; b[w].wide[1] = .22f*h;
        for (int k=0;k<3;k++) {
            const f32 on = k==2 ? 0 : 1, v[3] = { a[w].foot[0]+on*state->face[w][0]-p->eye[0], (k==2 ? a[w].base[1]+a[w].hang : a[w].foot[1]+(k ? .70f*h : h))-p->eye[1],
                                                 a[w].foot[2]+on*state->face[w][2]-p->eye[2] };
            b[w].at[k][0] = mvc_dot(v,x); b[w].at[k][1] = mvc_dot(v,y); b[w].at[k][2] = -mvc_dot(v,z);
            if (b[w].at[k][2]<1) b[w].home = -1;
        }
        if (fabsf(b[w].at[1][0])>1.1f*1.3333f*t*fmaxf(1,b[w].at[1][2])) b[w].home = -1;   /* (beside the picture) */
    }
    mvc_barred(b,n,bar,0,t,edge);
    for (int i=0;i<MVB_WAYS;i++) mvc_plan.cost[node][i] = mvc_barred(b,n,bar,mvc_tilt(i)*t,t,edge)+.15f*fabsf(mvc_tilt(i));
}
/* the cheapest line through all of it */
static void mvc_bars_plan(void)
{
    const int last = (mvc_plan.ticks-1)/2;
    f32 sum[2][MVB_WAYS], raw[MVB_TICKS], most = 0;
    memcpy(sum[0],mvc_plan.cost[0],sizeof sum[0]);
    for (int n=1;n<=last;n++) {
        const f32 *was = sum[(n-1)&1], pull = .03f*(10-8*mvc_plan.quick[n]);          /* (a turn costs less while the picture is on its way) */
        f32* now = sum[n&1];
        int best = 0;
        for (int i=1;i<MVB_WAYS;i++) if (was[i]<was[best]) best = i;
        for (int i=0;i<MVB_WAYS;i++) {
            int j = i;
            if (mvc_plan.cut[2*n] || mvc_plan.cut[2*n-1]) j = best;
            else {
                if (i && was[i-1]+pull<was[j]) j = i-1;
                if (i+1<MVB_WAYS && was[i+1]+pull<was[j]+(j!=i ? pull : 0)) j = i+1;
            }
            now[i] = was[j]+(mvc_plan.cut[2*n] || mvc_plan.cut[2*n-1] || j==i ? 0 : pull)+mvc_plan.cost[n][i];
            mvc_plan.from[n][i] = (u8)j;
        }
    }
    int at = 0;
    for (int i=1;i<MVB_WAYS;i++) if (sum[last&1][i]<sum[last&1][at]) at = i;
    for (int n=last;n>=0;n--) {
        raw[2*n] = mvc_tilt(at);
        if (2*n+1<MVB_TICKS) raw[2*n+1] = n<last && !mvc_plan.cut[2*n+2] ? mvc_plan.cut[2*n+1] ? raw[2*n+2] : .5f*(raw[2*n]+raw[2*n+2]) : raw[2*n];
        if (n) at = mvc_plan.from[n][at];
    }
    /* (no corners in it, but where the picture is cut) */
    for (int f=0;f<mvc_plan.ticks;f++) {
        f32 all = raw[f], n = 1;
        int back = 1, on = 1;
        for (int k=1;k<=5;k++) {
            back = back && f-k>=0 && !mvc_plan.cut[f-k+1]; on = on && f+k<mvc_plan.ticks && !mvc_plan.cut[f+k];
            if (!back || !on) break;                                                 /* (as many before as after) */
            all += raw[f-k]+raw[f+k]; n += 2;
        }
        mvc_plan.way[f] = all/n;
        most = fmaxf(most,fabsf(mvc_plan.way[f]));
    }
    if (most>.02f && mvfx_log()) colo_log("moves camera: move-%u: the picture is tilted by up to %.2f of half its height for the HP bars\n",mv.nat,(double)most);
    mvc_plan.made = 1;
}
static void mvc_bars(MvcState* state, MvcPose* p, const MvcActor* a, int self, int f, int fresh, int again)
{
    if (!colo_camera_17()) return;
    if (fresh) {
        if (mvc_plan.of!=mv.started || mvc_plan.run!=(int)(state-mvc_state) || (!mvc_plan.made && mvc_plan.ticks<2)) {
            mvc_plan.of = mv.started; mvc_plan.run = (int)(state-mvc_state); mvc_plan.ticks = mvc_plan.made = 0;
        } else if (!mvc_plan.made) mvc_bars_plan();
    }
    if (mvc_plan.of!=mv.started || mvc_plan.run!=(int)(state-mvc_state)) return;
    if (!mvc_plan.made) { if (!again) mvc_bars_note(state,p,a,self,f); return; }
    const f32 t = tanf(p->lens*.00872664626f), want = t*mvc_plan.way[f<mvc_plan.ticks ? f : mvc_plan.ticks-1];
    if (!again) state->low = state->shot || fresh ? want : state->low+gmm_bound(want-state->low,-.03f*t,.03f*t);
    if (fabsf(state->low)<1.e-5f) return;
    const f32 v[3] = { p->at[0]-p->eye[0], p->at[1]-p->eye[1], p->at[2]-p->eye[2] }, flat = fmaxf(.01f,hypotf(v[0],v[2])), far = mvc_length(p->eye,p->at);
    const f32 to = gmm_bound(atan2f(v[1],flat)+state->low,-1.45f,1.45f);
    p->at[0] = p->eye[0]+far*cosf(to)*v[0]/flat; p->at[1] = p->eye[1]+far*sinf(to); p->at[2] = p->eye[2]+far*cosf(to)*v[2]/flat;
}

/* Whom the script's own view has in the picture, ours has to have as well. Where a wall or another's body leaves no room on the lens's side it went to the far side of
 * that body, past him, and showed bare floor for all of the shot (Bulk Up beside a giant partner in a narrow yard), or it stood between his legs (Morning Sun of a
 * large one, close to the edge). Such a shot is the script's own seen from another side: turned as a whole about him by the smallest angle that gives the lens a free
 * place with nobody between; where there is none that far off, from nearer by with a wider lens or from farther off with a narrower one. It is settled at the move's start and for
 * whole shots, from the play beforehand (as the bars above): nothing leaps within a shot, and one that does not lose him stays as it is. A giant who is struck has
 * his own ways (mvc_settle). COLO_CAMERA_17=0: as before */
enum { MVR_NODES = 240, MVR_TICKS = 900, MVR_WAYS = 24, MVR_PARTS = 5, MVR_NEAR = 7, MVR_BODIES = 6, MVR_TRIES = 12 };
static const f32 mvr_part[MVR_NEAR] = { 1, .8f, 1.5f, .65f, 2.2f, .52f, .42f }, mvr_price[MVR_NEAR] = { 0, .12f, .16f, .20f, .24f, .26f, .30f };     /* (the last two: only for a lens inside of what is round him) */
typedef struct { f32 at[3], h, r; } MvcStand;
typedef struct {
    MvcPose m;                                           /* the script's own view */
    MvcStand body[MVR_BODIES];                           /* the user, the target, whoever else is there */
    MvcActor a[2]; MvcPose backup;                       /* (what the walls' rule asks for) */
    int f, subject, bodies, on;                          /* on: the command it belongs to */
    u8 shown[2], away[2], gone[2], thrown;               /* it shows him; he is out of sight; ours has lost him; the walls have left it inside of what is round the user, and his body has thrown it to his other side */
    u8 made, under;                                      /* who can be made out in ours: 1 the user, 2 the target (both if they are out of sight: nobody could be); and who is under the floor by more than half of him */
    f32 ball, over;                                      /* what stands in for the user while he is out of sight: how far it reaches, and its middle over his feet; 0: nothing */
    int close;                                           /* (mvc_close, and no good picture of both) */
    f32 whole[2], fills[2], of[2], lost, fair;           /* how far he reaches in it; how high he stands there; what losing him counts; that of ours; and without what a lens at his side counts (mvc_tells) */
    f32 ring, high, eye[3], lens, miss[2], tall[2];      /* a lens nearer than this to the user, that much of his height up, is inside of what is round him (mvc_wraps); 0: it is free. Where the walls have left ours and how wide; what it has lost of each; how high each stands in it */
} MvcNode;
static struct {
    u32 of; int run, ticks, made, nodes, self, blow, rings;     /* blow: the tick at which it is felt; rings: what is round the user counts */
    f32 uf, room, top, floor, base[2];
    MvcNode node[MVR_NODES];
    f32 place[MVR_TICKS][2][2], by[MVR_TICKS], part[MVR_TICKS], step[MVR_TICKS+1];     /* step: how far the script's view goes with that tick, degrees */
    u8 cut[MVR_TICKS], who[MVR_TICKS], ours[MVR_TICKS];
    signed char side[MVR_TICKS][2];                      /* on which side of the user and of the target the lens stands where there is no room behind (mvc_beside_him) */
    u8 round[MVR_TICKS][2][2];                           /* and how far round him the two places are */
    MvcPose last;
} mvc_keeps;
/* where his middle is in a picture (1: at its edge, 9: behind the lens), and how far his head, his feet and his sides reach */
static f32 mvc_finds(const MvcPose* p, const MvcStand* q, f32* whole, f32* high)
{
    const f32 t = tanf(p->lens*.00872664626f);
    f32 x[3], y[3], z[3], out = 9;
    mvc_axes(p,x,y,z);
    *whole = 0;
    for (int k=0;k<3;k++) {
        const f32 v[3] = { q->at[0]-p->eye[0], q->at[1]+.5f*k*q->h-p->eye[1], q->at[2]-p->eye[2] }, deep = -t*mvc_dot(v,z);
        if (deep<.5f*t) { *whole = 9; continue; }
        const f32 across = fabsf(mvc_dot(v,x))/(1.3333f*deep), up = fabsf(mvc_dot(v,y))/deep;
        *whole = fmaxf(*whole,k==1 ? across+.5f*q->r/(1.3333f*deep) : up);
        if (k==1) { out = fmaxf(across,up); *high = q->h/deep; }
    }
    return out;
}
static int mvc_inside(const MvcNode* q, const f32* eye)
{
    const f32 o[3] = { q->body->at[0], q->body->at[1]+q->high*q->body->h, q->body->at[2] };
    return mvc_keeps.rings && q->ring>0 && mvc_length(eye,o)<q->ring;
}
static f32 mvc_loses(const MvcPose* p, const MvcStand* q, f32 whole)
{
    f32 now, high;
    return mvc_finds(p,q,&now,&high)>1.02f ? 1 : gmm_bound((now/fmaxf(1,whole)-1.15f)/.5f,0,1);
}
static MvcPose mvc_about_him(const MvcPose* m, const f32* o, f32 by, f32 part)
{
    MvcPose p = *m;
    const f32 c = part*cosf(by), s = part*sinf(by);
    for (int k=0;k<2;k++) {
        f32* v = k ? p.at : p.eye;
        const f32 x = v[0]-o[0], z = v[2]-o[2];
        v[0] = o[0]+c*x-s*z; v[1] = o[1]+part*(v[1]-o[1]); v[2] = o[2]+s*x+c*z;
    }
    return p;
}
/* A lens that the walls' step has moved to somebody's side (mvc_beside_him) often has him close and large at one edge, or before the other. But for a view of both in which he is as
 * whole as in the script's, with the other well in it, that counts as one that has lost so much of him: the shot is looked for from elsewhere, and stays as it is where nothing is better. */
#define MVC_BESIDE .6f
/* The same for a lens that the walls have drawn in until it stands right before the user, nearer than one and a quarter of his height and as wide as it gets: his back or his belly is all
 * of the picture then, and a target that the script shows beside him is behind him (Strength, a step from the wall). */
static int mvc_hides(const MvcNode* q, const f32* eye)
{
    const MvcStand *u = q->body, *t = q->body+1;
    const f32 a[3] = { u->at[0]-eye[0], u->at[1]+.5f*u->h-eye[1], u->at[2]-eye[2] }, b[3] = { t->at[0]-eye[0], t->at[1]+.5f*t->h-eye[1], t->at[2]-eye[2] };
    const f32 d = fmaxf(1,sqrtf(mvc_dot(a,a))), e = fmaxf(1,sqrtf(mvc_dot(b,b))), on = mvc_dot(a,b)/(d*e), r = .35f*u->h/d;
    return e>d && on>1/sqrtf(1+r*r);
}
static int mvc_close(const MvcNode* q, const MvcPose* p)
{
    const f32 o[3] = { q->body->at[0], q->body->at[1]+.5f*q->body->h, q->body->at[2] };
    return mvc_walls() && q->shown[0] && p->lens>=74 && q->m.lens<66 && mvc_length(p->eye,o)<1.25f*q->body->h;
}
static f32 mvc_tells(const MvcNode* q, const f32 miss[2], int i, int close)
{
    return (mvc_tight[i] || (close && !i)) && !(q->shown[!i] && miss[i]<.05f && miss[!i]<.5f) ? fmaxf(miss[i],MVC_BESIDE) : miss[i];
}
/* who of the two can be made out in it, 1 the user (or the ball that he is), 2 the target: a third of him and more, and no lower than a twentieth of the picture; by the rules of the walls a
 * little inside of its edge */
static int mvc_makes_out(const MvcPose* p, const MvcNode* q)
{
    const f32 t = tanf(p->lens*.00872664626f), edge = mvc_walls() ? .95f : 1;
    f32 x[3], y[3], z[3];
    int made = q->away[0] && q->away[1] && !(q->ball>0) ? 3 : 0;
    mvc_axes(p,x,y,z);
    for (int i=0;i<2 && made<3;i++) if (!q->away[i] || (!i && q->ball>0)) {
        const MvcStand* s = q->body+i;
        const f32 h = q->away[i] ? 1.8f*q->ball : s->h, c[3] = { s->at[0]-p->eye[0], s->at[1]+(q->away[i] ? q->over : .5f*h)-p->eye[1], s->at[2]-p->eye[2] };
        int n = 0;
        if (h<.1f*t*sqrtf(mvc_dot(c,c)) || (!q->away[i] && q->under>>i&1)) continue;
        for (int k=0;k<15;k++) {
            const f32 v[3] = { c[0], c[1]+(.25f*(k/3)-.5f)*h, c[2] }, deep = -t*mvc_dot(v,z);
            n += deep>.3f*t && fabsf(mvc_dot(v,x)+.3f*(k%3-1)*h)<1.3333f*edge*deep && fabsf(mvc_dot(v,y))<edge*deep;
        }
        if (n>=5) made |= 1<<i;
    }
    return made;
}
/* what it counts to lose the one or the other in a view of both: for each as much as he fills of it, but for the user, who does something, no less than for the target */
static void mvc_keeps_counts(MvcNode* q)
{
    for (int i=0;i<2;i++) { q->fills[i] = q->shown[i] ? fminf(q->tall[i],2) : 0; q->gone[i] = q->miss[i]>.5f; }
    const f32 most = fmaxf(.01f,fminf(fmaxf(q->tall[0],q->tall[1]),1)), user = q->shown[0] && q->shown[1] ? most/(most+fminf(q->tall[1],1)) : 1;
    q->of[0] = q->shown[0] ? user : 0; q->of[1] = !q->shown[1] ? 0 : q->shown[0] ? 1-user : 1;
    q->lost = q->of[0]*q->miss[0]+q->of[1]*q->miss[1];
}
/* a tick of the play beforehand: p is what the walls have left of `m`, the script's own view */
static void mvc_keeps_note(const MvcState* state, const MvcPose* p, const MvcPose* m, const MvcActor* a, const MvcPose* backup, f32 uf, int self, int f)
{
    if (f<0 || f>=MVR_TICKS) return;
    const int cut = !f || f!=mvc_keeps.ticks || (state->shot && !(state->keyed && state->goes_on)), n = mvc_keeps.nodes;
    mvc_keeps.step[f] = f && f==mvc_keeps.ticks ? mvc_apart(&mvc_keeps.last,m)+57.3f*fabsf(logf(fmaxf(.5f,mvc_length(m->eye,m->at))/fmaxf(.5f,mvc_length(mvc_keeps.last.eye,mvc_keeps.last.at)))) : 0;
    mvc_keeps.last = *m; mvc_keeps.step[f+1] = 0;
    mvc_keeps.cut[f] = cut; mvc_keeps.ticks = f+1;
    for (int w=0;w<2;w++) for (int k=0;k<2;k++) mvc_keeps.place[f][w][k] = a[w].foot[2*k];
    memcpy(mvc_keeps.side[f],mvc_tight,sizeof mvc_keeps.side[f]); memcpy(mvc_keeps.round[f],mvc_aside_by,sizeof mvc_keeps.round[f]);
    if (n>=MVR_NODES || !(cut || f>=mvc_keeps.node[n-1].f+4)) return;
    MvcNode* q = mvc_keeps.node+n;
    MvcActor all[6];
    const int bodies = mvc_bodies(a,self,all), own = self ? 1 : 2;
    mvc_keeps.nodes = n+1; mvc_keeps.self = self; mvc_keeps.uf = uf;
    mvc_fit_room(1,&mvc_keeps.room,&mvc_keeps.top);
    mvc_keeps.room = fmaxf(mvc_keeps.room,20); mvc_keeps.top = fmaxf(mvc_keeps.top,15);
    mvc_keeps.floor = fminf(a[0].base[1],a[1].base[1]);
    q->m = *m; q->f = f; q->lens = p->lens; memcpy(q->eye,p->eye,sizeof q->eye); q->ring = 0; q->thrown = 0; q->on = mvc_on; q->bodies = 2+bodies-own; q->a[0] = a[0]; q->a[1] = a[1]; q->backup = *backup;
    q->subject = self ? 0 : p->subject==0 || p->subject==1 ? p->subject : -1;
    for (int b=0;b<q->bodies;b++) {
        const MvcActor* o = b<2 ? a+b : all+own+b-2;
        q->body[b] = (MvcStand){ { o->foot[0], o->foot[1], o->foot[2] }, o->h, o->radius };
    }
    q->tall[0] = q->tall[1] = 0;
    for (int i=0;i<2;i++) {
        mvc_keeps.base[i] = a[i].base[1];
        q->away[i] = (self && i) || mv.hidden[i];
        q->shown[i] = !q->away[i] && (q->subject<0 || q->subject==i) && mvc_finds(m,q->body+i,q->whole+i,q->tall+i)<=.98f;
        /* (just outside: the tilt for the bars, which comes after this, still brings him in) */
        f32 reach, fill;
        const f32 out = mvc_finds(p,q->body+i,&reach,&fill);
        q->miss[i] = !q->shown[i] ? 0 : out>1.02f ? gmm_bound((out-1.02f)/.3f,0,1) : mvc_loses(p,q->body+i,q->whole[i]);
        /* (only where the script's own view stands outside of it and shows him; the battle's own view has him at its edge) */
        if (!i && q->subject<=0 && (q->ring = mvc_ring(f-1,f+1,uf,&q->high))>0) {
            const f32 o[3] = { q->body->at[0], q->body->at[1]+q->high*q->body->h, q->body->at[2] };
            if (mvc_length(m->eye,o)<q->ring || mvc_finds(m,q->body,q->whole,q->tall)>(q->subject<0 ? 1.5f : .98f)) q->ring = 0;
            else {
                f32 w[3];
                mvc_walled(m->at,m->eye,mvc_keeps.room,mvc_keeps.floor+2.6f,mvc_keeps.floor+mvc_keeps.top,w);
                q->thrown = !q->away[0] && mvc_length(w,o)<q->ring && (mvc_tight[0] || hypotf(p->eye[0]-w[0],p->eye[2]-w[2])>.6f*(fmaxf(a->radius,.45f*a->h)+20*uf));
            }
        }
    }
    f32 over = .5f;
    q->ball = q->away[0] ? mvc_ring(f-1,f+1,uf,&over) : 0; q->over = over*q->body->h;
    q->under = (mvp.a[0].delta[1]<-.5f*a[0].h)|(!self && mvp.a[1].delta[1]<-.5f*a[1].h)<<1;
    q->made = (u8)mvc_makes_out(p,q);
    const int close = mvc_close(q,p);
    if (close && q->shown[1] && mvc_hides(q,p->eye) && !mvc_hides(q,m->eye)) q->miss[1] = 1;
    const f32 miss[2] = { q->miss[0], q->miss[1] };
    q->close = close && mvc_tells(q,miss,0,close)>=MVC_BESIDE;
    mvc_keeps_counts(q); q->fair = q->lost;
    for (int i=0;i<2;i++) if (q->shown[i]) q->miss[i] = mvc_tells(q,miss,i,close);
    mvc_keeps_counts(q);
}
/* the blow is about to land or has landed, and the one whom it strikes is in the picture: no turn gives him up for the user */
static int mvc_struck(const MvcNode* q) { return q->f>=mvc_keeps.blow-6 && q->shown[1] && !q->gone[1]; }
/* what that view is worth, turned about the one (w) and from another distance: 0 all of them are well in the picture, 1 they are lost; more: the lens would stand in a wall or in a body */
static f32 mvc_keeps_cost(const MvcNode* q, int w, f32 by, f32 part)
{
    if (!q->shown[0] && !q->shown[1]) return by!=0 ? .7f : 0;       /* (a view of the field: turned it shows another place) */
    const f32 o[3] = { q->body[w].at[0], mvc_keeps.base[w]+.5f*q->body[w].h, q->body[w].at[2] };
    MvcPose c = mvc_about_him(&q->m,o,by,part);
    c.lens = gmm_bound(114.59156f*atanf(tanf(q->m.lens*.00872664626f)/part),18,80);
    c.eye[1] = gmm_bound(c.eye[1],mvc_keeps.floor+2.6f,mvc_keeps.floor+mvc_keeps.top);
    if (!mvc_within(c.eye[0],c.eye[2],mvc_keeps.room)) return 1.5f;
    f32 cost = mvc_inside(q,c.eye);
    for (int b=0;b<q->bodies;b++) {
        const MvcStand* s = q->body+b;
        if (b<2 && q->away[b]) continue;
        const f32 x = c.eye[0]-s->at[0], z = c.eye[2]-s->at[2], far = hypotf(x,z), reach = fmaxf(s->r,.45f*s->h)+20*mvc_keeps.uf;
        const int low = c.eye[1]<=s->at[1]+1.1f*s->h;
        if (low && far<reach) {
            if (b!=w || far<.01f || !mvc_within(s->at[0]+x*reach/far,s->at[2]+z*reach/far,mvc_keeps.room)) return 1.5f;
            cost += .5f*gmm_bound(reach/far-1.2f,0,1);
        } else if (low && b!=w) cost += .1f*gmm_bound((1.15f*reach-far)/(.15f*reach),0,1);
        /* somebody before the one whom it shows */
        for (int i=0;i<2;i++) if (i!=b && q->of[i]>.5f) {
            const MvcStand* m = q->body+i;
            const f32 dx = m->at[0]-c.eye[0], dz = m->at[2]-c.eye[2], t = gmm_bound(-(x*dx+z*dz)/fmaxf(.01f,dx*dx+dz*dz),0,.93f);
            if (hypotf(x+t*dx,z+t*dz)<.7f*fmaxf(s->r,.35f*s->h) && c.eye[1]+t*(m->at[1]+.5f*m->h-c.eye[1])<s->at[1]+s->h) cost += 1;
        }
    }
    for (int i=0;i<2;i++) if (q->of[i]>0) cost += (i && mvc_struck(q) ? 1 : q->of[i])*mvc_loses(&c,q->body+i,q->whole[i]);
    return fminf(cost,1.5f);
}
/* the same by the walls' own rule, which has the last word: who is lost then, and where the lens stands */
static f32 mvc_keeps_true(const MvcNode* q, int w, f32 by, f32 part, MvcPose* c, int* gone)
{
    const f32 o[3] = { q->body[w].at[0], mvc_keeps.base[w]+.5f*q->body[w].h, q->body[w].at[2] };
    *c = mvc_about_him(&q->m,o,by,part);
    const MvcPose meant = mvc_meant;
    mvc_level = 1;
    mvc_settled(c,q->a,&q->backup,mvc_keeps.uf,mvc_keeps.self,tanf(q->m.lens*.00872664626f)/part,0,0,0);
    mvc_level = 0; mvc_meant = meant;
    f32 lost = 0;
    *gone = 0;                                           /* 1: the user, 2: the target */
    f32 miss[2] = {0};
    for (int i=0;i<2;i++) if (q->shown[i]) miss[i] = !i && mvc_inside(q,c->eye) ? 1 : mvc_loses(c,q->body+i,q->whole[i]);
    const int close = mvc_close(q,c);
    if (close && q->shown[1] && mvc_hides(q,c->eye) && !mvc_hides(q,q->m.eye)) miss[1] = 1;
    for (int i=0;i<2;i++) if (q->shown[i]) {
        const f32 one = mvc_tells(q,miss,i,close);
        lost += q->of[i]*one; if (one>.5f) *gone |= 1<<i;
    }
    return lost;
}
/* whether the lens goes from one side of the user to the other from the node before to this one (from b to c), where the script's own view does not */
static int mvc_flips(const MvcNode* q, const f32* b, const f32* c)
{
    const f32* o = q->body->at;
#define MVR_ROUND(p) atan2f((p)[2]-o[2],(p)[0]-o[0])
    const f32 own = remainderf(MVR_ROUND(q->m.eye)-MVR_ROUND(q[-1].m.eye),6.2831853f), now = remainderf(MVR_ROUND(c)-MVR_ROUND(b),6.2831853f);
#undef MVR_ROUND
    return fabsf(now)>.8f+2*fabsf(own) && mvc_length(b,c)>200*mvc_keeps.uf;
}
/* Whether the lens has been inside of what is round the user (mvc_wraps) for more than a moment of that shot, as it is played by now. Then the user has been lost
 * where it was, and the shot is looked for again; or, where the script has commands for it, each of them for itself (mvc_clear). */
static int mvc_keeps_rings(int n, int last, int to)
{
    f32 in = 0;
    int of[32] = {0}, own = 0;
    mvc_keeps.rings = 1;
    for (int k=n;k<last;k++) {
        const MvcNode* q = mvc_keeps.node+k;
        const int f = q->f, by = mvc_keeps.ours[f];
        MvcPose c;
        int gone;
        if (by) mvc_keeps_true(q,mvc_keeps.who[f],mvc_keeps.by[f],mvc_keeps.part[f],&c,&gone);
        if (!mvc_inside(q,by ? c.eye : q->eye) && (by || !q->thrown)) continue;
        const int long_ = (k+1<last ? mvc_keeps.node[k+1].f : to)-f;
        in += long_;
        if (q->on>=0 && q->on<32 && !by && (of[q->on] += long_)>=4) { mvc_inner.which |= 1u<<q->on; own = 1; }
    }
    if (own || in<6 || in<.15f*(to-mvc_keeps.node[n].f)) return 0;
    for (int k=n;k<last;k++) {
        MvcNode* q = mvc_keeps.node+k;
        if (mvc_inside(q,q->eye) || q->thrown) { q->shown[0] = 1; q->miss[0] = 1; mvc_keeps_counts(q); }
    }
    return 1;
}
/* The side on which the lens stands beside a body where there is no room behind it. The view may come round behind him from the one side to the other meanwhile, and the lens cannot:
 * it keeps to one of them for all of that time. It is the one from which it goes on without a leap, unless that is so much further round him for so long that the leap is the lesser evil. */
static void mvc_keeps_sides(void)
{
    enum { LEAP = 1200 };                                /* (degrees times ticks) */
    for (int w=0;w<2;w++) for (int f=0, from=0, to;f<mvc_keeps.ticks;f=to) {
        int cost[2] = {0};
        if (mvc_keeps.cut[f]) from = f;
        for (to=f;to<mvc_keeps.ticks && mvc_keeps.side[to][w] && (to==f || !mvc_keeps.cut[to]);to++) for (int s=0;s<2;s++) cost[s] += mvc_keeps.round[to][w][s];     /* (from where it is meant from) */
        if (to==f) { to++; continue; }
        if (f>from) cost[mvc_keeps.side[f][w]<0] += LEAP;
        if (to<mvc_keeps.ticks && !mvc_keeps.cut[to]) cost[mvc_keeps.side[to-1][w]<0] += LEAP;
        for (int k=f;k<to;k++) mvc_keeps.side[k][w] = cost[1]<cost[0] ? 1 : -1;
    }
}
/* The shots of this move that are as without the rules of the walls (mvc_keeps_again) */
static struct { u32 of; int run, all, any, looked; u8 shot[MVR_TICKS], bare[MVR_TICKS]; } mvc_ever;     /* all: every one of them, there is no place for these rules; bare: the ticks in which nobody can be made out by them */
static void mvc_ever_at(int run, int f)
{
    mvc_as_ever = mvc_ever.all ? 2 : mvc_ever.any && mvc_ever.of==mv.started && mvc_ever.run==run && f>=0 && f<MVR_TICKS && mvc_ever.shot[f];
}
static void mvc_keeps_plan(void)
{
    const int ever = mvc_as_ever;
    mvc_keeps.made = 1; mvc_inner.of = mv.started; mvc_inner.which = 0;
    /* (the first of several; where the blow waits for its picture, that tick) */
    mvc_keeps.blow = mvc_keeps.self ? MVR_TICKS+6 : mvtime_felt(!mv.hit ? (int)mv.frames/2 : mv.tfr<mv.frames && mv.tfr<mv.hit ? (int)mv.tfr : (int)mv.hit);
    for (int f=0;f<mvc_keeps.ticks;f++) {
        mvc_keeps.by[f] = 0; mvc_keeps.part[f] = 1; mvc_keeps.who[f] = mvc_keeps.ours[f] = 0;
        /* (a view that is swung round fast is none that is cut) */
        if (f && mvc_keeps.step[f]<4+2.2f*fmaxf(mvc_keeps.step[f-1],mvc_keeps.step[f+1])) mvc_keeps.cut[f] = 0;
    }
    mvc_keeps_sides();
    for (int rings=0;rings<2;rings++) for (int n=0, last;n<mvc_keeps.nodes;n=last) {
        const int from = mvc_keeps.node[n].f;
        int to = from+1;
        while (to<mvc_keeps.ticks && !mvc_keeps.cut[to]) to++;
        for (last=n+1;last<mvc_keeps.nodes && mvc_keeps.node[last].f<to;last++) ;
        mvc_keeps.rings = 0;
        mvc_ever_at(mvc_keeps.run,from);
        if (to-from<12 || (rings && !mvc_keeps_rings(n,last,to))) continue;
        f32 of[2] = {0}, lost[2] = {0}, was = 0, all = 0, best = 1e9f, left = 0, fair = 0, near = 0, flies = 0;
        int part = 0, way = 0, who = 0, flips = 0;
        for (int k=n+1;rings && k<last;k++) flips += mvc_flips(mvc_keeps.node+k,mvc_keeps.node[k-1].eye,mvc_keeps.node[k].eye);
#define MVR_LONG(k) ((f32)((k)+1<last ? mvc_keeps.node[(k)+1].f-mvc_keeps.node[k].f : to-mvc_keeps.node[k].f))
        for (int k=n;k<last;k++) {
            const MvcNode* q = mvc_keeps.node+k;
            was += MVR_LONG(k)*q->lost; fair += MVR_LONG(k)*q->fair; near += q->close ? MVR_LONG(k) : 0;
            if ((q->shown[0] || q->shown[1]) && q->gone[0]>=q->shown[0] && q->gone[1]>=q->shown[1]) all += MVR_LONG(k);
            for (int w=0;w<2;w++) { of[w] += MVR_LONG(k)*(q->fills[w]+(q->subject==w ? 10 : 0)); if (q->gone[w]) lost[w] += MVR_LONG(k); }
            if (!from && mvc_walls() && !mvc_keeps.self && mvc_keeps.node[n].shown[0] && q->away[0]) flies += MVR_LONG(k);
        }
        /* the turn that promises most, of each sixth of the circle and about each of the two; of these the one that the walls leave best.
         * (Of two who are as large neither is given up for the other; where nobody was left, any one is better than none.) */
        struct { f32 rank; int part, way; } try[MVR_TRIES];
        for (int t=0;t<MVR_TRIES;t++) try[t].rank = 1e9f;
        for (int w=0;w<2;w++) {
            if (of[w]<=0 || (of[w]<.2f*of[!w] && all<=.6f*(to-from)) || lost[w]<6 || lost[w]<.15f*(to-from)) continue;
            if (w && flies>=12) continue;                                 /* (a shot that begins with the user and goes after what flies from him: turned about the target it would lose that, U-turn) */
            for (int i=0;i<(rings ? MVR_NEAR : MVR_PARTS);i++) for (int j=0;j<MVR_WAYS;j++) {
                const f32 price = (to-from)*(mvr_price[i]+.10f*(j>MVR_WAYS/2 ? MVR_WAYS-j : j)/(MVR_WAYS/2)), by = .26179939f*(j>MVR_WAYS/2 ? j-MVR_WAYS : j);
                const int t = w*(MVR_TRIES/2)+((j+2)%MVR_WAYS)/4;
                const f32 most = fminf(1.1f*was,try[t].rank-price);
                f32 sum = 0;
                for (int k=n;k<last && sum<=most;k++) sum += MVR_LONG(k)*mvc_keeps_cost(mvc_keeps.node+k,w,by,mvr_part[i]);
                if (sum<=most) { try[t].rank = sum+price; try[t].part = i; try[t].way = j; }
            }
        }
        const f32 enough = (all>.6f*(to-from) ? rings ? .7f : .97f : .5f)*was;
        for (int t=0;t<MVR_TRIES;t++) if (try[t].rank<1e9f) {
            const int w = t>=MVR_TRIES/2, i = try[t].part, j = try[t].way;
            const f32 price = (to-from)*(mvr_price[i]+.10f*(j>MVR_WAYS/2 ? MVR_WAYS-j : j)/(MVR_WAYS/2)), by = .26179939f*(j>MVR_WAYS/2 ? j-MVR_WAYS : j);
            f32 sum = 0, worse = 0, none = 0, hops = 0, user = 0, struck = 0, other = 0;
            int over = 0;
            MvcPose c, b = {0};
            for (int k=n;k<last && sum<=enough;k++) {
                const MvcNode* q = mvc_keeps.node+k;
                int gone;
                const f32 one = mvc_keeps_true(q,w,by,mvr_part[i],&c,&gone);
                sum += MVR_LONG(k)*one;
                if (gone && gone==(q->shown[0] | q->shown[1]<<1)) none += MVR_LONG(k);
                if (gone&1) user += MVR_LONG(k);
                if (gone&2 && mvc_struck(q)) struck += MVR_LONG(k);
                if (gone&2) other += MVR_LONG(k);
                if (q->lost<.5f && one>q->lost+.4f) worse += MVR_LONG(k);       /* (he was there) */
                else if (rings && !q->gone[0] && c.lens>q->lens+8) sum += .5f*MVR_LONG(k);      /* (there was more room before) */
                if (k>n && mvc_length(c.eye,b.eye)>.15f*fmaxf(1,mvc_length(c.eye,c.at))+2*mvr_part[i]*mvc_length(q->m.eye,q[-1].m.eye)) hops += 1;
                if (rings && k>n) over += mvc_flips(q,b.eye,c.eye);
                b = c;
            }
            if (sum>enough || worse>.1f*(to-from) || none>.6f*all || over>flips) continue;
            /* (neither the one who is struck for the user, nor the user for the target) */
            if (struck>(to>mvc_keeps.blow ? 0 : 4) || user>lost[0]+4) continue;
            /* (nor the target for a user of whom nothing is lost but for the lens at his side, Strength, Liquidation, Covet; where it stands right before him most of the time, only if no
             * other place keeps the two) */
            const int alone = fair<.25f*(to-from) && other>lost[1]+4;
            if (alone && (near<=.5f*(to-from) || !mvd.on)) continue;
            const f32 bill = sum+price+10*hops+(alone ? to-from : 0);
            if (bill<best) { best = bill; left = sum; part = i; way = j; who = w; }
        }
#undef MVR_LONG
        if (best>=1e9f) continue;
        if (mvfx_log()) colo_log("moves camera: move-%u: ticks %d to %d lose him: turned by %d degrees about the %s, from %.2f of the distance, %.1f of %.1f left\n",mv.nat,from,to-1,15*(way>MVR_WAYS/2 ? way-MVR_WAYS : way),
                                 who ? "target" : "user",(double)mvr_part[part],(double)left,(double)was);
        for (int f=from;f<to;f++) { mvc_keeps.by[f] = .26179939f*way; mvc_keeps.part[f] = mvr_part[part]; mvc_keeps.who[f] = (u8)who; mvc_keeps.ours[f] = 1; }
        /* (the bars' tilt was reckoned for the view as it was) */
        for (int k=(from+1)/2;2*k<to && k<MVB_NODES;k++) for (int i=0;i<MVB_WAYS;i++) mvc_plan.cost[k][i] = .15f*fabsf(mvc_tilt(i));
    }
    mvc_as_ever = ever;
}
/* Where the user is large for the place he stands at there may be no good one for the lens on his side either: it has the wall at its back and him behind it, and the other one is a dot at the far
 * end, so nobody can be made out for all of the wind-up (Toxic, Sing over the diagonal of a yard). A shot in which that goes on for long, as the plan above has it, is as it would be without
 * the rules of the walls, if one of the two can be made out for longer then. The move is played beforehand once more for it: the turns, the bars and whoever is taken out of the way are
 * reckoned for what will be seen. After a play beforehand: whether another one is needed */
static int mvc_keeps_again(const MvcState* state)
{
    enum { BARE = 28, SEEN = 40 };                       /* (half a second, the nodes are four ticks apart; and how long he is to be seen before he may go: into the ground, up in the air) */
    static __typeof__(mvc_keeps) notes;
    static __typeof__(mvc_plan) bars;
    const int run = (int)(state-mvc_state);
    const gptr hidden[2] = { mv.hidden[0], mv.hidden[1] };
    f32 bare = 0;
    int again = 0;
    if (mvc_keeps.of!=mv.started || mvc_keeps.run!=run || mvc_keeps.made || mvc_keeps.ticks<2 || mvc_keeps.self || mvc_ever.all || dmh_off("COLO_MOVES_FX_WALLS")) return 0;
#define MVR_LONG(k,to) ((f32)((k)+1<mvc_keeps.nodes && mvc_keeps.node[(k)+1].f<(to) ? mvc_keeps.node[(k)+1].f-mvc_keeps.node[k].f : (to)-mvc_keeps.node[k].f))
    for (int k=0;k<mvc_keeps.nodes;k++) if (!mvc_keeps.node[k].made || mvc_keeps.side[mvc_keeps.node[k].f][0] || mvc_keeps.side[mvc_keeps.node[k].f][1]) bare += MVR_LONG(k,mvc_keeps.ticks);
    if (!mvc_ever.any && bare<.7f*BARE) return 0;
    if (!mvc_ever.any) { mvc_ever.of = mv.started; mvc_ever.run = run; memset(mvc_ever.shot,0,sizeof mvc_ever.shot); memset(mvc_ever.bare,0,sizeof mvc_ever.bare); }
    memcpy(&notes,&mvc_keeps,sizeof notes); memcpy(&bars,&mvc_plan,sizeof bars);
    mvc_keeps_plan();
    for (int n=0, last;n<mvc_keeps.nodes;n=last) {
        const int from = mvc_keeps.node[n].f;
        int to = from+1;
        while (to<mvc_keeps.ticks && !mvc_keeps.cut[to]) to++;
        f32 seen = 0, had = 0;
        bare = 0;
        for (int f=from;f<to;f++) had += mvc_ever.bare[f];
        for (last=n;last<mvc_keeps.nodes && mvc_keeps.node[last].f<to;last++) {
            const MvcNode* q = mvc_keeps.node+last;
            const int f = q->f, turned = mvc_keeps.ours[f];
            int made = q->made;
            if (!(q->away[0] && q->away[1] && !(q->ball>0)) && (turned || memcmp(mvc_keeps.side[f],notes.side[f],sizeof notes.side[f]))) {      /* (or it is on his other side by the plan) */
                MvcPose c;
                int gone;
                mvc_ever_at(run,from);
                if (!turned) memcpy(mvc_kept,mvc_keeps.side[f],sizeof mvc_kept);
                for (int i=0;i<2;i++) if (q->away[i]) mv.hidden[i] = mvp.a[i].seq;      /* (he does not stand in the lens's way) */
                mvc_keeps_true(q,mvc_keeps.who[f],mvc_keeps.by[f],mvc_keeps.part[f],&c,&gone);
                mvc_kept[0] = mvc_kept[1] = 0; mv.hidden[0] = hidden[0]; mv.hidden[1] = hidden[1];
                made = mvc_makes_out(&c,q);
            }
            const f32 on = MVR_LONG(last,to);
            if (made&1) seen += on;
            if (made || ((q->away[0] || q->under&1) && seen>=SEEN)) continue;
            bare += on;
            for (int i=0;i<on && !mvc_ever.looked;i++) mvc_ever.bare[f+i] = 1;
        }
        const int was = mvc_ever.any && mvc_ever.shot[from];
        /* (the shots are not always the same ones without the rules: each goes by its own ticks) */
        if (mvc_ever.looked ? was && (bare>.5f*had || (had<.7f*BARE && had<.5f*(to-from))) : bare>=BARE || (bare>=.7f*BARE && bare>=.5f*(to-from))) {
            for (int f=from;f<to;f++) mvc_ever.shot[f] = !was;
            again = 1; mvc_ever.any = 1;
        }
        if ((mvc_ever.looked ? was : mvc_ever.shot[from]) && mvfx_log())
            colo_log("moves camera: move-%u: ticks %d to %d: nobody can be made out for %.0f ticks %s the rules of the walls%s (%.0f by them)\n",mv.nat,from,to-1,(double)bare,mvc_ever.looked ? "without" : "by",
                     mvc_ever.shot[from] ? ": it is played as without them" : ": they stay",(double)(mvc_ever.looked ? had : bare));
    }
#undef MVR_LONG
    mvc_ever.looked = 1;
    memcpy(&mvc_keeps,&notes,sizeof notes); memcpy(&mvc_plan,&bars,sizeof bars);
    mvc_inner.which = 0;
    if (again) mvc_keeps.ticks = mvc_keeps.nodes = mvc_plan.ticks = 0;
    return again;
}
/* on which side of the two the plan has the lens at this tick, where there is no room behind them */
static int mvc_cuts;                                     /* (and whether a new view begins in it) */
static void mvc_sides(const MvcState* state, int f, int cut)
{
    mvc_cuts = cut;
    const int on = mvc_keeps.of==mv.started && mvc_keeps.run==(int)(state-mvc_state) && mvc_keeps.made && f>=0 && f<mvc_keeps.ticks;
    for (int w=0;w<2;w++) mvc_kept[w] = on ? mvc_keeps.side[f][w] : 0;
}
/* Within a shot, where the walls let the lens go from one place to another between two ticks while the view that is meant goes on (what it looks at has come back in through the wall,
 * or the lens has to leave the side of somebody), it goes there in a quarter of a second. COLO_MOVES_FX_WALLS=0: it leaps */
static void mvc_slides(MvcState* state, MvcPose* p, const MvcActor* a, int self, f32 uf, int f, int again)
{
    enum { MVC_SLIDE = 14 };
    mvc_kept[0] = mvc_kept[1] = 0;                       /* (the views from here on are the plan's own) */
    if (!mvc_walls()) return;
    if (!again) {
        memcpy(state->stood[1],state->stood[0],sizeof state->stood[1]); memcpy(state->ways[1],state->ways[0],sizeof state->ways[1]);
        memcpy(state->ways[0],mvc_meant.eye,3*sizeof(f32)); memcpy(state->ways[0]+3,mvc_meant.at,3*sizeof(f32));
        const int on = !state->fresh && !mvc_cuts && state->stood_at==f-1;
        state->walled = state->walled<<1 | mvc_at_wall;
        const f32 own = mvc_length(state->ways[0],state->ways[1])+mvc_length(state->ways[0]+3,state->ways[1]+3), leap = mvc_length(p->eye,state->stood[1]);
        if (!on) state->shift_at = -99;
        else if (leap>gmm_bound(.2f*mvc_length(p->eye,p->at),3,8)+3*own && state->walled&3) {      /* (more than the shake of a blow) */
            /* (not past a large one: there it stays a leap) */
            int way = 1;
            for (int i=0;i<(self ? 1 : 2);i++) if (!mv.hidden[i] && a[i].h>24) {
                const f32 dx = p->eye[0]-state->stood[1][0], dz = p->eye[2]-state->stood[1][2], x = a[i].foot[0]-state->stood[1][0], z = a[i].foot[2]-state->stood[1][2];
                const f32 t = gmm_bound((x*dx+z*dz)/fmaxf(.01f,dx*dx+dz*dz),0,1);
                if (hypotf(x-t*dx,z-t*dz)<.75f*(fmaxf(a[i].radius,.45f*a[i].h)+20*uf)) way = 0;
            }
            if (way) { for (int k=0;k<3;k++) state->shift[k] = state->stood[1][k]-p->eye[k]; state->shift_at = f-1; }
            else state->shift_at = -99;
        }
        state->stood_at = f;
    }
    const f32 left = state->shift_at>=0 ? 1-gmm_progress(f,state->shift_at,state->shift_at+MVC_SLIDE) : 0;
    if (left>0) {
        for (int k=0;k<3;k++) p->eye[k] += left*state->shift[k];
        for (int i=0;i<(self ? 1 : 2);i++) if (!mv.hidden[i]) {                      /* over whoever stands on the way */
            const f32 r = fmaxf(a[i].radius,.42f*a[i].h)+uf*22, w = mvc_soft((1.46f-hypotf(p->eye[0]-a[i].foot[0],p->eye[2]-a[i].foot[2])/r)/.46f);
            p->eye[1] += w*4*left*(1-left)*fmaxf(0,a[i].foot[1]+1.21f*a[i].h+12*uf-p->eye[1]);
        }
    }
    if (!again || left>0) memcpy(state->stood[0],p->eye,sizeof state->stood[0]);
}
/* (before the first picture of the move is composed: mvc_clear has to know) */
static void mvc_keeps_ready(const MvcState* state)
{
    if (mvc_keeps.of!=mv.started || mvc_keeps.run!=(int)(state-mvc_state) || mvc_keeps.made || mvc_keeps.ticks<2 || dmh_off("COLO_MOVES_FX_ROUND")) return;
    mvc_outside = 0;
    mvc_keeps_plan();
}
static void mvc_keep_him(MvcState* state, MvcPose* p, const MvcActor* a, const MvcPose* backup, f32 uf, int self, f32 sx, f32 sy, int f, int fresh, int again)
{
    mvc_slides(state,p,a,self,uf,f,again);
    if (!colo_camera_17() || (!self && (mv.r<0 || dxh_rw(mv.r,DX_W_TSIZE)==62))) return;
    const int run = (int)(state-mvc_state);
    if (fresh) {
        if (mvc_keeps.of!=mv.started || mvc_keeps.run!=run || (!mvc_keeps.made && mvc_keeps.ticks<2)) {
            mvc_keeps.of = mv.started; mvc_keeps.run = run; mvc_keeps.ticks = mvc_keeps.nodes = mvc_keeps.made = 0;
        } else if (!mvc_keeps.made) mvc_keeps_plan();
    }
    if (mvc_keeps.of!=mv.started || mvc_keeps.run!=run) return;
    const MvcPose m = mvc_meant;
    const f32 tangent = tanf(m.lens*.00872664626f);
    if (!mvc_keeps.made) {
        if (!again) mvc_keeps_note(state,p,&m,a,backup,uf,self,f);
        return;
    }
    if (f<0 || f>=mvc_keeps.ticks || !mvc_keeps.ours[f]) return;
    const int w = mvc_keeps.who[f];
    f32 o[3] = { mvc_keeps.place[f][w][0], a[w].base[1]+.5f*a[w].h, mvc_keeps.place[f][w][1] }, n = 1;
    for (int k=1, back=1, on=1;k<=12;k++) {              /* (a blow that shakes him does not shake the lens) */
        back = back && f-k>=0 && !mvc_keeps.cut[f-k+1]; on = on && f+k<mvc_keeps.ticks && !mvc_keeps.cut[f+k];
        if (!back || !on) break;
        for (int j=0;j<2;j++) o[2*j] += mvc_keeps.place[f-k][w][j]+mvc_keeps.place[f+k][w][j];
        n += 2;
    }
    o[0] /= n; o[2] /= n;
    MvcPose c = mvc_about_him(&m,o,mvc_keeps.by[f],mvc_keeps.part[f]);
    mvc_level = 1;
    mvc_settled(&c,a,backup,uf,self,tangent/mvc_keeps.part[f],sx,sy,0);
    mvc_level = 0;
    *p = c;
}

#include "move_camera_giant.inc"
/* a giant target that the walls have cut is seen from where the arena really ends (host/gen8_dmxcam.inc). That goes by how he stands at each tick, and by the battle's clock, which
 * stands still while the camera is run through beforehand: so another view was looked at there than was played then (Sludge Wave looked up at the roofs for half a second, Iron Head
 * stood before a trunk). A move whose shots are looked at beforehand has the walls reckoned with there, and goes without it (mgv_takes). */
static void mvc_giant_walls(const MvcState* state, MvcPose* p, const MvcActor* a, int self)
{
    const DcView meant = dc_view(mvc_meant.eye,mvc_meant.at,mvc_meant.lens);
    if (!self && !mgv_takes(state)) dc_target_walls(mv.tgt,p->subject!=0 && !mv.hidden[1],state->shot,mv.hidden[0] ? NULL : a[0].base,a[0].h,&meant,p->eye,p->at,&p->lens);
}
/* While the keys go on and only the one whom they show is another, the view glides over to him instead of leaping there. */
static void mvc_glide(MvcState* state, int again, int f, MvcPose* p)
{
    f32 v[7] = { p->eye[0],p->eye[1],p->eye[2],p->at[0],p->at[1],p->at[2],p->lens };
    if (!again) {
        if (!state->goes_on) state->slip_at = -99;
        else if (state->of[1] > -2 && state->of[1] != state->of[0]) {
            for (int k=0;k<7;k++) state->slip[k] = 2*state->was[0][k]-state->was[1][k]-v[k];
            state->slip_at = f;
        }
    }
    const f32 left = state->slip_at >= 0 ? 1.f-gmm_progress(f,state->slip_at,state->slip_at+14) : 0;
    for (int k=0;k<7;k++) v[k] += left*state->slip[k];
    if (!again) {
        memcpy(state->was[1],state->goes_on ? state->was[0] : v,sizeof v);
        memcpy(state->was[0],v,sizeof v);
    }
    for (int k=0;k<3;k++) { p->eye[k] = v[k]; p->at[k] = v[3+k]; }
    p->lens = v[6];
}
static int mvfx_camera(DxhRun* x, s32 f, const f32* ot, f32 hu, const f32* og, f32 ht, f32 uf, f32* eye, f32* at, f32* fov)
{
    const int r = (int)(x-dxr);
    MvcState* state = mvc_state+r;
    const int fresh = state->key != x->key || state->start != x->t0 || state->last > f || !f;
    if (fresh) {
        state->key = x->key; state->start = x->t0; state->event = -2;
    }
    const int self = x->out == x->tgt || !x->tgt || mvc_length(ot,og) < 1;
    const int big = dxh_rw(r,DX_W_TSIZE) == 62;
    if (!(uf > .001f)) uf = .08f;
    MvcActor actors[2];
    for (int i = 0; i < 2; i++) {
        const int target = i && !self;
        const f32* pos = target ? og : ot;
        f32 h = fmaxf(1, target ? ht : hu);
        MvcActor* a = actors+i;
        const f32 cm = fmaxf(1,dxh_env("COLO_MOVES_FX_CAM_CM",120.0f));
        a->unit = target && big ? uf : gmm_bound(h/cm,uf,3.0f*uf);
        if (fresh) {
            const gptr out = target ? x->tgt : x->out;
            const gptr model = out ? g8d_model_of(out) : 0;
            state->hang[i] = mvc_hang(target,model,h,state->tall+i);
            memset(state->skin[i],0,sizeof state->skin[i]);
            f32 reach = model ? colo_model_joint_radius(G(model)) : 0;
            f32 giant_h, giant_r;
            if (mvc_giant(model,&giant_h,&giant_r)) reach = giant_r;
            else if (model && reach > 2.1f*h) {
                const u32 id = figthOutPokemonGetPokemonDataId(out)&0xffff;
                reach = gmm_body_radius(h,reach,colo_model_radius_within(G(model),2.1f*h),id);
                /* A repeat can sample Ash-Greninja's previous throw at 4.6 heights.
                 * Keep the opening span near 1.2 heights on that pose alone. */
                if (!i && mv.source==1 && mv.nat==N_WATER_SHURIKEN && mv.hit_index &&
                    id==SP_GRENINJA_BOND && reach>3.f*h)
                    reach = 1.28f*h;
            }
            state->radius[i] = mvb_radius(i,out,reach > 0 ? reach : h*.46f);
        }
        a->radius = state->radius[i];
        a->hang = state->hang[i];
        if (a->hang > 0) h = mvc_floats(h,state->tall[i]);
        a->h = h;
        f32 delta[3] = {0};
#ifdef MVFX_POSE_OFFSET
        mvfx_pose_offset(target,delta);
#endif
        for (int k = 0; k < 3; k++) {
            a->base[k] = pos[k]; a->foot[k] = pos[k]+delta[k];
            a->z[k] = target ? -x->ez[k] : x->ez[k];
        }
        /* Phantom Force, Spectral Thief: who sinks into the floor leaves the picture, the lens does not go after it */
        a->foot[1] = fmaxf(a->foot[1],a->base[1])+a->hang;
        if (fabsf(a->z[0])+fabsf(a->z[2]) < .001f) a->z[2] = target ? 1 : -1;
        mvc_limbs(state,i,target,a,fresh ? 0 : f!=state->last ? 1 : 2);
        if (fresh) { memcpy(state->face[i],state->brow[i],sizeof state->face[i]); state->face[i][1] = gmm_bound(fminf(state->brow[i][1],a->limb[7][1]+.22f*h),.8f*h,1.5f*h); }
    }
    /* The rules of the walls are for halls that have walls near by: in an open one the source's view has the room it was made for. Nor are they for one against one with a user as high
     * as the hall: in a lane, a step from its end, no place beside him shows more than the one before him does, and that one shows the target as well. */
    { f32 wide, high; mvc_fit_room(1,&wide,&high); mvc_ever.all = wide>=180 || (!mvd.on && actors[0].h>.8f*high); }
    mvc_ever_at(r,f);
    MvcPose fallback = mvc_default(actors,self || mv.nat==883,f,uf);
    MvcPose p = fallback;
    mvc_watch(state,actors,self,fresh,f);
    MvcScene scene;
    u32 baked = 0;
    const MvcOpen* open = mv.source==4 && !self ? mvc_open_at(mv.nat,f) : NULL;
    const f32* sample = open && open->kind==MVO_FIELD ? mvc_track(x,open->from+20,&baked) : NULL;
    const MvcPose side = sample && !baked ? mvc_endpoint(actors,128,sample,uf,&fallback) : fallback;
    if (fresh) { state->head_of = -9; state->head_by = 0; memset(state->head,0,sizeof state->head); state->low = 0; }
    state->fresh = fresh;
    if (fresh) mvc_keeps_ready(state);
    if (fresh) { state->keyed = 0; state->of_at = state->slip_at = state->past[0].at = state->past[1].at = state->stood_at = state->shift_at = -99; }
    if (fresh && mvfx_log()) {
        f32 wide, high;
        mvc_fit_room(1,&wide,&high);
        if (actors[0].hang>0 || actors[1].hang>0) colo_log("moves camera: move-%u: the user hangs %.1f above the floor, the target %.1f\n",mv.nat,(double)actors[0].hang,(double)actors[1].hang);
        colo_log("moves camera: move-%u: user %.1f high %.1f wide at %.1f %.1f %.1f, target %.1f %.1f at %.1f %.1f %.1f, unit %.4f, room %.0f by %.0f, %s\n",mv.nat,
                 (double)actors[0].h,(double)actors[0].radius,(double)actors[0].base[0],(double)actors[0].base[1],(double)actors[0].base[2],(double)actors[1].h,(double)actors[1].radius,
                 (double)actors[1].base[0],(double)actors[1].base[1],(double)actors[1].base[2],(double)uf,(double)wide,(double)high,
                 mvc_play_of(mv.nat,mvd.on) ? "its own commands" : open ? "a view of both" : "the track");
    }
    if (mvc_scene(&scene,state,actors,self,uf) &&
        (mvc_play(state,&scene,mvc_play_of(mv.nat,scene.two || mvd.on),f,&p) || mvc_opened(&scene,open,&side,f,&p))) {
        const f32* row = mvc_track(x,f,&baked);
        const f32 sx = row && baked ? row[16]+(row[23]==404.f ? 1.5f*gmm_bound(row[21],-10,10) : 0) : 0;
        f32 sy = row && baked ? row[17] : 0;
        if (!self && mvpose_rides(0)) sy = fmaxf(sy,-8*scene.a[0].unit/uf);      /* (the lens stands low over the water there: no shake dips it in) */
        const int again = !fresh && state->last==f;
        state->prev = p; state->last = f;
        p.lens = gmm_bound(p.lens,18,74);
        mvc_with(state,&p,actors,self,p.subject,f,fresh,again);
        mvc_sides(state,f,state->shot);
        MvcPose seen = p;
        const f32 open_to = mvc_before(&seen,state,actors,self,uf,tanf(seen.lens*.00872664626f));
        mvc_settle(&seen,actors,&fallback,uf,self,open_to,0,0);
        mvc_heads(state,&p,&seen,actors,self,p.subject>=0,again,1);
        MvcCrest crest[2];
        for (int w=0;w<(self ? 1 : 2);w++) {
            const f32 mine = p.subject<0 || p.subject==w;
            if (state->shot && mv.hidden[w]) state->over[w] = 0;
            if (!again) state->kept[w] = state->shot ? mine : state->kept[w]+gmm_bound(mine-state->kept[w],-.07f,.07f);
            memcpy(crest[w].foot,state->seen[w],sizeof crest[w].foot);
            crest[w].crown = state->crown[w]; crest[w].there = !mv.hidden[w];
            crest[w].over = state->kept[w]*(state->over[w]+fminf(state->over[w],.05f*actors[w].h));
        }
        mvc_crests(&p,crest,self ? 1 : 2);
        const f32 lens = mvc_before(&p,state,actors,self,uf,tanf(p.lens*.00872664626f));
        mvc_settle(&p,actors,&fallback,uf,self,lens,sx,sy);
        mvc_keep_him(state,&p,actors,&fallback,uf,self,sx,sy,f,fresh,again);
        mvc_giant_walls(state,&p,actors,self);
        mvc_with_giants(state,&p,actors,uf,self,sx,sy,f,fresh,again);
        mvc_bars(state,&p,actors,self,f,fresh,again);
        for (int i=0;i<3;i++) {
            if (!isfinite(p.eye[i]) || !isfinite(p.at[i])) return 0;
            eye[i] = p.eye[i]; at[i] = p.at[i];
        }
        *fov = p.lens;
        if (getenv("COLO_MOVES_FX_SHOTLOG"))
            colo_log("moves shot %u f%d play subject%d eye %.3f %.3f %.3f at %.3f %.3f %.3f fov %.2f\n",mv.nat,f,p.subject,
                     eye[0],eye[1],eye[2],at[0],at[1],at[2],*fov);
        return 1;
    }
    u32 kind = 0;
    /* Gigaton Hammer's first pullback samples pass through the
     * defender. Start on the first clear frame of the overhead shot. */
    int track_frame = mv.nat==893 && f>=97 && f<106 ? 106 : f;
    /* Flare Blitz cuts one tick before the defender reappears.
     * Stay with the outgoing fireball for that one hidden tick. */
    if (!self && mv.source==1 && mv.nat==394 && f==108 && mv.hidden[0] && mv.hidden[1])
        track_frame = 107;
    f32 dolly = 0;
    /* Scarlet pans through an unoccupied stretch of the longer lane.
     * Hold the last clear pose, then ease in from the receiving camera.
     * Flower Trick keeps the gentler move into the luminous ring. */
    if (!self && mv.source==4) {
        int begin=0, cut=0, end=0;
        switch (mv.nat) {
        case 832: begin= 78; cut= 95; end=109; break;
        case 840: begin= 60; cut= 65; end= 69; break;
        case 844: begin= 89; cut= 99; end=109; break;
        case 855: begin= 69; cut= 75; end= 89; break;
        case 856: begin= 59; cut= 76; end= 90; break;
        /* Glaive Rush. Cut to the receiving composition when its
         * cue begins. The source interpolates through the empty lane
         * until eight ticks after the projectile reaches its target. */
        case 862: begin=109; cut=110; end=156; break;
        case 870: begin=148; cut=151; end=155; break;
        case 891: begin=199; cut=203; end=215; break;
        case 903: begin= 59; cut= 76; end= 86; break;
        /* Hard Press. Skip the vacant lane and the pass behind the near plate. */
        case 912: begin= 59; cut= 64; end= 96; break;
        case 910: begin= 99; cut=105; end=111; break;
        }
        if (f>begin && f<end) {
            const f32 span = mv.nat==870 ? .04f : .07f;
            track_frame = f<cut ? begin : end;
            dolly = span*(f<cut ? gmm_progress(f,begin,cut) : 1.f-gmm_progress(f,cut,end));
        }
    }
    const int shown = open && open->kind==MVO_KEEP ? open->arg : f;
    if (shown!=f) track_frame = shown;
    const f32* row = mvc_track(x,track_frame,&kind);
    int locked = 0, event = -1;
    f32 sx = 0, sy = 0;
    if (row && !kind && mv.nat==882 && mvc_rests() && mvc_let_go(state,actors,row,fresh,uf)) p = fallback = mvc_default(actors,self || mv.nat==883,f,uf);
    if (row && kind == 0) {
        if (row[7] == 3) return 0;
        if (row[7] != 2) {
            /* Scarlet self shots keep the acting slot at z=1400 even
             * after the two field anchors have been folded into one. */
            if (self) {
                f32 v[6] = {-row[0],row[1],1400-row[2],-row[3],row[4],1400-row[5]};
                p = mvc_endpoint(actors,128,v,uf,&fallback);
                if (row[7] == 0) p.subject = 0;
                if (mv.source==4 && mv.nat==882 && row[7]==1) {
                    /* Include the outer passes at +/-200 cm and the high
                     * broom heads. Settle onto the dust as they finish. */
                    const f32 sweep = 1.f-gmm_progress(f,148,187);
                    for (int i=0;i<3;i++)
                        p.eye[i] += (.12f+.17f*sweep)*(p.eye[i]-p.at[i]);
                    p.at[1] += 74.f*uf*sweep;
                    p.eye[1] += 74.f*uf*sweep;
                }
            } else {
                p = mvc_endpoint(actors,128,row,uf,&fallback);
                if (row[7]==0) {
                    mvc_scarlet(&p,actors,row,f,uf);
                    if (dolly>0) for (int j=0;j<3;j++) p.eye[j]+=dolly*(p.eye[j]-p.at[j]);
                }
            }
            p.lens = row[6] > 1 ? row[6] : fallback.lens;
            locked = row[7] == 1 && mv.nat!=831 && (mv.nat<846 || mv.nat>848);
        }
    } else if (row) {
        const int modern = row[23] == 404.0f;
        const int ca = (int)row[14], cb = (int)row[15];
        event = modern ? (int)row[22] : -1;
        if (cb != 192) {
            MvcPose a = ca==128 ? mvc_field(actors,row,uf,self,big,&fallback) : mvc_endpoint(actors,ca,row,uf,&fallback);
            if (modern) {
                if (event != state->event) {
                    state->origin = !fresh ? state->prev : fallback;
                    state->event = event;
                }
                if (ca == 129 || ca == 192) a = state->origin;
                /* Thousand Waves cuts to the descending core at +196.
                 * Both c47 poses are in the defender's field frame. An
                 * ease from the previous caster shot crosses bare floor. */
                if (!self && mv.source==1 && mv.nat==615 && ca==129 && cb==128 &&
                    row[20]==47 && row[18]==196 && row[19]==216)
                    a = mvc_field(actors,row,uf,self,big,&fallback);
            }
            const MvcPose b = cb==128 ? mvc_field(actors,row+8,uf,self,big,&a) : mvc_endpoint(actors,cb,row+8,uf,&a);
            /* Switcheroo cuts from the user to a world-space shot of
             * both cups. Its c47 crosses the floor like the c50 pans. */
            const int cut = modern && !self && mv.source==1 &&
                ((row[20]==50 && cb>=64 && cb<128) ||
                 (mv.nat==415 && row[20]==47 && ca==192 && cb==128))
                ? mvc_handoff(mv.nat,(int)row[18],(int)row[19]) : 0;
            if (cut) {
                const f32 weight = f<cut ? gmm_progress(f,(int)row[18],cut)
                    : 1.f-gmm_progress(f,cut,(int)row[19]);
                p=f<cut ? a : b;
                for (int k=0;k<3;k++) p.eye[k]+=.07f*weight*(p.eye[k]-p.at[k]);
            } else mvc_blend(&a,&b,row[7],&p);
            if (modern && !self && mv.source==1 && mv.nat==556 && row[20]==50) {
                /* Icicle Crash hides the caster at +80. Follow the rising
                 * set in field units through the overhead burst instead
                 * of falling back to the idle defender. */
                const int rise = cb==4 && row[18]==50 && row[19]==117;
                const int fall = ca==4 && cb==69 && row[18]==188 && row[19]==211;
                if (fall) p = f<199 ? a : b;
                if (rise || (fall && f<199)) {
                    const f32 t = gmm_bound((f-48)/61.f,0.f,1.f);
                    for (int k=0;k<3;k++)
                        p.at[k] = actors[0].foot[k] + 600.f*uf*t*actors[0].z[k]
                            + (k==1 ? .5f*actors[0].h+1000.f*uf*t : 0.f);
                    locked = 1;
                }
            }
            p.lens = row[6] > 1 ? row[6] : fallback.lens;
        }
        sx = row[16]; sy = row[17];
        if (modern) sx += 1.5f*gmm_bound(row[21],-10,10);
    } else if (dmh.on) {
        /* Keys with only a world camera of their own. */
        const f32 old = gmm_uf;
        gmm_uf = uf;
        /* The eleven custom c47 clips authored in XD field space have
         * 1,400 cm between actors regardless of defender height. Pass a
         * reference height so the Max helper's height cap is neutral. */
        f32 scale = ht;
        switch (mv.nat) {
        case 851: case 860: case 865: case 888: case 906: case 907:
        case 911: case 920: case 20888: case 20911: case 30906:
            scale = (big ? 1500 : 120)*uf;
            break;
        }
        /* Triple Dive. The last splash is followed by a submerged
         * return across the lane. Linger on the defender's recovery
         * until the first bubbles at home on tick 284. */
        const int dive = !self && mv.nat==865 && f>=249 && f<284;
        if (dmh_camera(r, dive ? 249 : f, actors[1].base, actors[1].z, scale, p.eye, p.at, &p.lens)) {
            p.subject = dive ? 1 : -1;
            if (!self && mvd.on && mvd.wide && mvd_faces()) mvc_user_lane(&p,actors);
            if (dive) {
                const f32 settle = gmm_progress(f,249,284);
                for (int j=0;j<3;j++) {
                    const f32 aim = actors[1].foot[j]+(j==1 ? .55f*actors[1].h : 0);
                    p.at[j] += settle*(aim-p.at[j]);
                    p.eye[j] += .10f*settle*(p.at[j]-p.eye[j]);
                }
            }
        }
        gmm_uf = old;
    }
    if (mvc_early_sword(&p,f,actors,uf,self)) locked = 1;
    if (mv.nat==720 && f>=104 && f<233 && row && kind && row[20]==47) {
        /* Mind Blown. The ball detaches on the world-space cut and
         * reaches the authored c47 point at tick 180. Follow c124
         * during flight, preserving the lens push into the burst. */
        const f32 left = gmm_bound((180-f)/76.0f,0,1);
        const f32* z = actors[1].z;
        for (int i=0;i<3;i++) {
            const f32 right = i==0 ? z[2] : i==2 ? -z[0] : 0;
            p.at[i] += left*uf*(-300*right + 600*z[i] - (i==1 ? 120 : 0));
        }
        locked = 1;
    }
    if (!self) mvc_reframe(&p,shown,actors,uf);
    const int again = !fresh && state->last==f;
    if (!again) {
        const int keyed = !row && dmh.on;
        state->goes_on = keyed && state->keyed && state->last==f-1 && mvc_length(p.at,state->prev.at)+mvc_length(p.eye,state->prev.eye) < 300*uf;
        state->keyed = keyed;
    }
    state->prev = p; state->last = f;
    mvc_sides(state,f,0);
    mvc_sword_field(f,actors,&p,uf,self,&locked);
    mvc_compose(state,again,shown,&p,actors,&fallback,uf,self,locked,row && !kind && row[7]==0,sx,sy);
    mvc_keep_him(state,&p,actors,&fallback,uf,self,sx,sy,f,fresh,again);
    mvc_giant_walls(state,&p,actors,self);
    if (state->keyed) mvc_glide(state,again,shown,&p);
    mvc_with_giants(state,&p,actors,uf,self,sx,sy,f,fresh,again);
    mvc_bars(state,&p,actors,self,f,fresh,again);
    for (int i = 0; i < 3; i++) {
        if (!isfinite(p.eye[i]) || !isfinite(p.at[i])) return 0;
        eye[i] = p.eye[i]; at[i] = p.at[i];
    }
    *fov = p.lens;
    if (getenv("COLO_MOVES_FX_SHOTLOG"))
        colo_log("moves shot %u f%d event%d subject%d eye %.3f %.3f %.3f at %.3f %.3f %.3f fov %.2f\n",mv.nat,f,event,p.subject,
                 eye[0],eye[1],eye[2],at[0],at[1],at[2],*fov);
    return 1;
}
/* Is a trainer (its sequence) out of sight for the picture of a move's script alone, or of its last view that stays on until the next text (gen8_dmxcam.inc)?
 * It is back with the battle's next view then (host/battlespeed.c: result_trainer) */
int colo_move_aside(gptr seq)
{
    for (int k = 0; k < 12; k += 3) if (seq && dxh_hidden[k] == seq) return 1;
    return 0;
}
/* How far the move that holds the battle's camera has turned the picture about its middle, degrees, clockwise (Sword's c58:
 * Topsy-Turvy stands the field on its head). The camera's owner tilts its up direction by it (host/xd/player.c). */
f32 colo_move_camera_roll(void)
{
#if COLO_XD
    extern f32 colo_zfx_roll(void);   /* (Ultra Sun's Z-Moves and moves: host/xd_zfx.inc) */
    const f32 z = colo_zfx_roll();
    if (z != 0) return z;
#endif
    if (mv.r<0 || mv.r>=DX_RUNS || mv.source!=1 || dxr[mv.r].mode!=4 || !dxr[mv.r].cam) return 0;
    return (mvc_state[mv.r].flip ? -1.f : 1.f)*mvc_turned(mv.nat,mvc_state[mv.r].last);
}
