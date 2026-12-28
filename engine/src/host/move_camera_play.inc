/* Sword's camera, command by command. Its scripts name four views: the battle's own (c52, and c53 at the end), a place in
 * the field (c47, counted from its middle, the two Pokemon 440 cm apart), a place measured from one Pokemon (c50, c51), and
 * a push of the present view (c47, relative); and it turns: round what it looks at (c54), or where it stands toward one of
 * the two (c56, here a view of that one from there). Every move starts from the battle's view, and a move that names no other camera is seen from it to its end: both Pokemon in one
 * picture. The baked tracks this file reads otherwise had lost that view (c52 and c53 were left out), so a close-up of one
 * Pokemon stood in for it while the move happened outside the picture. Here the commands themselves play
 * (move_camera_keys.inc, from the scripts), one after another with their own ease.
 * Sword's lane is 440 cm long, XD's two or three times that at the same scale, so no place of the source is taken as it is:
 * a view that shows both there is fitted round the two bodies as they stand here, seen from the source's side; a view of
 * one keeps its direction and is framed by the body's size. */
enum { MVK_BOTH, MVK_BODY, MVK_SHIFT, MVK_PLACE, MVK_TURN };
/* measured from where the body stood as the command began, not from where it goes; looks past the body on purpose; in
 * units of the field; from its own place in the lane; a view of both that goes round to their side as they meet; what it
 * waits for up there is one of the two; something flies past the lens; the glide goes along with something in its flight
 * and is never a cut */
/* (of a view of one: aims at the named point of the head itself, as the source does, not at the body round it) */
enum { MVK_STILL=1, MVK_AWAY=2, MVK_LANE=4, MVK_HOME=8, MVK_SIDE=16, MVK_HEAD=16, MVK_UP=32, MVK_PASS=64, MVK_FOLLOW=128 };
typedef struct { s16 from,to; u8 kind,who,point,ease,flags,axes; s16 lens,size,eye[3],at[3]; } MvcKey;
typedef struct { u16 move; u8 two; s16 first,count,push,near; } MvcPlay;
typedef struct { u16 move; s16 from,to,turn; u8 ease; } MvcTurn;
#include "move_camera_keys.inc"
#include "xd_move_doubles_cam.inc"        /* mvd_plays, mvd_shots: what the scripts have for four on the field and the table above does not */

typedef struct { f32 foot[3], h, r, most; } MvcBody;     /* most: the largest part of the picture's height it may fill */
/* stand: as foot, but at its base while out of sight, unless it is in the air above it */
typedef struct { f32 base[3], foot[3], stand[3], z[3], h, radius, unit; const f32 (*limb)[3]; f32 hang; } MvcOne;     /* (all three where its body begins, `hang` over the floor) */
typedef struct {
    MvcOne a[2];
    MvcBody far[3];                                      /* who stands on the other side; 0 is the target */
    f32 amid[3];                                         /* the middle between all that are meant, whether they are seen or not */
    MvcBody by;                                          /* and who beside it is not meant; h 0: nobody */
    int n, self, two;
    f32 uf, up, gap, out, rise[2], leap[2], slow[2];         /* out: +1 the user's right side is the free one, -1 its left */
    f32 room, top, floor;
    MvcBody pal; int pals;                               /* the user's partner */
    f32 seen[2][3], mate[2][3], grown[2], with, across;  /* where each was last in sight, and last beside the other; how far it is swollen; 1: they are together, or side by side */
} MvcScene;

/* Not 0: this tick is part of a climb or a fall that takes the body a body and a half high within a quarter of a second (mvc_foresee). No
 * picture goes after that, unless the next command takes it up before the climb has got there: by that tick. */
static s16 mvc_darts[2][MVP_PAST];
static int mvc_tick, mvc_until;                          /* the tick that mvc_play plays; when the command after this one begins */
static int mvc_darting(int who)
{
    const int by = mvc_darts[who][mvc_tick<0 ? 0 : mvc_tick<MVP_PAST ? mvc_tick : MVP_PAST-1];
    return by && by<mvc_until;
}

static f32 mvc_dot(const f32* a, const f32* b) { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; }

/* The nearest place on one line of sight from which every body is in the picture with its margins. back: from the aim to
 * the eye, a unit vector. */
static void mvc_fit(const MvcBody* b, int n, const f32* back, f32 lens, MvcPose* p)
{
    const f32 flat = fmaxf(1.e-3f,sqrtf(back[0]*back[0]+back[2]*back[2]));
    const f32 x[3] = { back[2]/flat, 0, -back[0]/flat };
    const f32 y[3] = { back[1]*x[2], back[2]*x[0]-back[0]*x[2], -back[1]*x[0] };
    const f32 t = tanf(lens*.00872664626f), wide = t*1.3333f*.90f, up = t*.86f, down = t*.90f;
    f32 A=-1.e9f, B=-1.e9f, C=-1.e9f, D=-1.e9f, S=-1.e9f, z0=1.e9f, z1=-1.e9f;
    const f32* o = b[0].foot;
    for (int i=0;i<n;i++) {
        /* room round it: a little for the user, more where the blow lands */
        const f32 own = i ? fminf(b[i].r,.75f*b[i].h) : fminf(b[i].r,.92f*b[i].h);
        const f32 r = own+(i ? .30f : .08f)*b[i].h, tall = (i ? 1.18f : 1.04f)*b[i].h;
        for (int k=0;k<7;k++) {
            /* its feet, its crown, its sides, and the feet it puts forward toward the camera */
            f32 q[3];
            const f32 across = k==2 || k==4 ? 1.f : k==3 || k==5 ? -1.f : 0.f, ahead = k==6 ? .6f*own/flat : 0.f;
            for (int j=0;j<3;j++) q[j] = b[i].foot[j]-o[j]+across*(k<4 ? 1.f : .6f)*r*x[j]+(j==1 ? 0 : ahead*back[j]);
            q[1] += k==1 ? tall : k==2 || k==3 ? .5f*b[i].h : 0.f;
            const f32 px = mvc_dot(q,x), py = mvc_dot(q,y), pz = mvc_dot(q,back);
            A = fmaxf(A,px+wide*pz); B = fmaxf(B,wide*pz-px);
            C = fmaxf(C,py+up*pz); D = fmaxf(D,down*pz-py);
        }
        f32 q[3] = { b[i].foot[0]-o[0], b[i].foot[1]-o[1]+.5f*b[i].h, b[i].foot[2]-o[2] };
        const f32 pz = mvc_dot(q,back);
        z0 = fminf(z0,pz); z1 = fmaxf(z1,pz);
        if (b[i].most > .01f) S = fmaxf(S,pz+b[i].h/(2*t*b[i].most));
    }
    const f32 ez = fmaxf(fmaxf((A+B)/(2*wide),(C+D)/(up+down)),fmaxf(S,z1+3.f));
    const f32 ex = .5f*(A-B), ey = .5f*((C-up*ez)+(down*ez-D)), az = .5f*(z0+z1);
    for (int j=0;j<3;j++) {
        p->at[j] = o[j]+ex*x[j]+ey*y[j]+az*back[j];
        p->eye[j] = p->at[j]+(ez-az)*back[j];
    }
    p->lens = lens; p->subject = -2; p->by = 0;
}

static f32 mvc_soft(f32 t) { t = gmm_bound(t,0,1); return t*t*(3-2*t); }
/* The side of a view on both. Straight from behind, one Pokemon hides the other; from the side of a long lane both are
 * small. In between, 25 degrees off the lane, both come out largest. The source's own angle is drawn toward that. */
static f32 mvc_beside(f32 yaw)
{
    const f32 off = fabsf(yaw), near = off<=90 ? off : 180-off;
    const f32 kept = gmm_bound(10+.5f*near,20,42);
    return (yaw<0 ? -1.f : 1.f)*(off<=90 ? kept : 180-kept);
}

/* With two on the other side: at least 32 degrees off the line through them, or one hides the other as the picture closes in. */
static f32 mvc_abreast(const MvcScene* s, f32 yaw)
{
    const MvcOne* u = s->a;
    const f32 d[3] = { s->far[1].foot[0]-s->far[0].foot[0], 0, s->far[1].foot[2]-s->far[0].foot[2] };
    const f32 left[3] = { u->z[2], 0, -u->z[0] };
    f32 off = yaw-57.29578f*atan2f(-mvc_dot(d,left),-mvc_dot(d,u->z));
    while (off>90) off -= 180;
    while (off<-90) off += 180;
    return mvc_dot(d,d)>1 && fabsf(off)<32 ? yaw-off+(off<0 ? -32 : 32) : yaw;
}
static void mvc_back(const MvcOne* u, f32 yaw, f32 pitch, f32* back)
{
    const f32 a = yaw*.01745329f, b = pitch*.01745329f;
    const f32 left[3] = { u->z[2], 0, -u->z[0] };
    for (int j=0;j<3;j++) back[j] = cosf(b)*(-cosf(a)*u->z[j]-sinf(a)*left[j])+(j==1 ? sinf(b) : 0);
}
/* everyone at their places, seen from one angle: the pose, and the part of the height the smaller of user and target gets. most: how much
 * of it the nearer of the two may have, and the others */
static f32 mvc_shares[2];                                /* (what each of the two got) */
static f32 mvc_group(const MvcScene* s, f32 yaw, f32 pitch, f32 lens, const f32 most[2], MvcPose* p)
{
    MvcBody b[4];
    f32 back[3];
    const MvcOne* u = s->a;
    for (int j=0;j<3;j++) b[0].foot[j] = u->base[j];
    b[0].h = u->h; b[0].r = u->radius; b[0].most = most[fabsf(yaw)>90];
    for (int i=0;i<s->n;i++) { b[i+1] = s->far[i]; b[i+1].most = most[i || fabsf(yaw)<=90]; }
    mvc_back(u,yaw,pitch,back);
    mvc_fit(b,s->n+1,back,lens,p);
    f32 part = 1;
    for (int i=0;i<2;i++) {
        const f32 q[3] = { p->eye[0]-b[i].foot[0], p->eye[1]-b[i].foot[1]-.5f*b[i].h, p->eye[2]-b[i].foot[2] };
        mvc_shares[i] = b[i].h/(2*tanf(lens*.00872664626f)*fmaxf(1,mvc_dot(q,back)));
        part = fminf(part,mvc_shares[i]);
    }
    return part;
}
/* the same with the lens as wide as the hall asks for: from everyone's places the eye stays inside its walls. (Three arenas have straight ones and a wider circle, which the walls'
 * own step goes by, mvc_settled. By the narrow circle there was no room behind anybody in them; and across the lane of the narrowest the view stood outside of a straight one all
 * move long, and what was left of it inside showed the floor between the two.) */
static f32 mvc_hall(const MvcScene* s, f32 yaw, f32 pitch, f32* lens, const f32 most[2], MvcPose* p)
{
    f32 room = s->room, top;
    if (mvc_walls()) { mvc_fit_room(1,&room,&top); room = fmaxf(room,20); }
    for (;;*lens+=4) {
        const f32 part = mvc_group(s,yaw,pitch,*lens,most,p);
        if (*lens>=60 || (p->eye[0]*p->eye[0]+p->eye[2]*p->eye[2] < .96f*room*room && p->eye[1] < s->floor+s->top-1 &&
                          (!mvc_walls() || mvc_within(p->eye[0],p->eye[2],room)))) return part;
    }
}
/* Whether that view stands inside the hall with the lens it has. (What is found in the play beforehand holds for the move: a body breathes, and the picture would leap with it.) */
static int mvc_as_found(int which, const MvcScene* s, f32 yaw, f32 pitch, f32 lens, int now)
{
    static struct { u32 of; int which, n, self, is; f32 yaw, pitch, lens; } known[24];
    static int next;
    for (int i=0;i<24;i++) if (known[i].of==mv.started && known[i].which==which && known[i].n==s->n && known[i].self==s->self &&
                              fabsf(known[i].yaw-yaw)<2 && fabsf(known[i].pitch-pitch)<2 && fabsf(known[i].lens-lens)<2) return known[i].is;
    known[next].of = mv.started; known[next].which = which; known[next].n = s->n; known[next].self = s->self; known[next].is = now;
    known[next].yaw = yaw; known[next].pitch = pitch; known[next].lens = lens; next = (next+1)%24;
    return now;
}
/* and from where such a view is seen instead of from its own angle, or that it stays there; put: it has been looked for */
static int mvc_as_went(int put, const MvcScene* s, f32 yaw, f32 pitch, f32 least, f32* to, f32* lens, f32* lost)
{
    static struct { u32 of; int ever, n, self; f32 yaw, pitch, least, to, lens, lost; } known[16];
    static int next;
    if (!mvc_has_walls()) return 0;
    for (int i=0;i<16 && !put;i++) if (known[i].of==mv.started && known[i].ever==mvc_as_ever && known[i].n==s->n && known[i].self==s->self &&
                                      fabsf(known[i].yaw-yaw)<2 && fabsf(known[i].pitch-pitch)<2 && fabsf(known[i].least-least)<2) {
        if (known[i].to!=known[i].yaw) { *to = known[i].to; *lens = known[i].lens; *lost = known[i].lost; }
        return 1;
    }
    if (!put) return 0;
    known[next].of = mv.started; known[next].ever = mvc_as_ever; known[next].n = s->n; known[next].self = s->self; known[next].yaw = yaw; known[next].pitch = pitch; known[next].least = least;
    known[next].to = *to; known[next].lens = *lens; known[next].lost = *lost; next = (next+1)%16;
    return 1;
}
static int mvc_has_room(const MvcScene* s, const MvcPose* p)
{
    f32 room, top;
    mvc_fit_room(1,&room,&top); room = fmaxf(room,20);
    return p->eye[0]*p->eye[0]+p->eye[2]*p->eye[2]<.96f*room*room && p->eye[1]<s->floor+s->top-1 && mvc_within(p->eye[0],p->eye[2],room);
}
/* The part of a body that such a view leaves unseen, of the user or of its target, whichever loses more: behind the nearer
 * one, or outside the picture. Both at their places, and the lens inside the walls, where it ends up when even its widest
 * angle asks for a place beyond them. Two against two every foe that is meant counts so: the second one stood behind the user
 * through all of Rain Dance and Trick Room. */
static struct { f32 eye[3], lens, high, apart, moved; int beside; } mvc_comes;       /* (where the lens stands then, how wide it is, how high the user is in that picture and how far beside him the target; whether the walls have put it to his side) */
static f32 mvc_unseen(const MvcScene* s, const MvcPose* from)
{
    f32 x[3], y[3], z[3], deep[4], l[4], r[4], low[4], high[4], worst = 0;
    const int n = mvd.on ? 1+s->n : 2;
    MvcPose p = *from;
    f32 room = s->room, top;
    if (mvc_walls()) { mvc_fit_room(1,&room,&top); room = fmaxf(room,20); }
    mvc_comes.beside = 0;
    const f32 before = mvc_length(p.eye,p.at), wall = (mvc_walls() ? 1 : .98f)*room;
    const f32 d[3] = { p.eye[0]-p.at[0], p.eye[1]-p.at[1], p.eye[2]-p.at[2] };
    const f32 A = d[0]*d[0]+d[2]*d[2], B = p.at[0]*d[0]+p.at[2]*d[2], C = p.at[0]*p.at[0]+p.at[2]*p.at[2]-wall*wall;
    if (A+2*B+C>0 && C<0) for (int j=0;j<3;j++) p.eye[j] = p.at[j]+d[j]*(sqrtf(B*B-A*C)-B)/A;        /* drawn in along its line of sight */
    if (mvc_walls()) {
        mvc_bring_in(p.eye);
        for (int w=0;w<2;w++) {                          /* (nor does it stand in one of the two: beside him, along the wall) */
            const f32 *foot = w ? s->far[0].foot : s->a[0].base, h = w ? s->far[0].h : s->a[0].h, reach = fmaxf(w ? s->far[0].r : s->a[0].radius,.45f*h)+20*s->uf;
            const f32 ax = p.eye[0]-foot[0], az = p.eye[2]-foot[2], len = fmaxf(.001f,hypotf(ax,az));
            f32 to[2] = { foot[0]+ax*reach/len, foot[2]+az*reach/len };
            if (len>=reach || p.eye[1]-foot[1]>1.1f*h || (!mvc_within(to[0],to[1],room) && !mvc_beside_him(foot,ax/len,az/len,reach,room,0,to,NULL,NULL,NULL))) continue;
            p.eye[0] = to[0]; p.eye[2] = to[1];
            if (!w) mvc_comes.beside = 1;
        }
    }
    mvc_axes(&p,x,y,z);
    const f32 t = fminf(.84f,tanf(p.lens*.00872664626f)*fmaxf(1,before/fmaxf(1,mvc_length(p.eye,p.at))));
    memcpy(mvc_comes.eye,p.eye,sizeof p.eye); mvc_comes.lens = 114.59156f*atanf(t); mvc_comes.moved = mvc_length(p.eye,from->eye);
    for (int w=0;w<n;w++) {
        const f32* foot = w ? s->far[w-1].foot : s->a[0].base;
        const f32 h = w ? s->far[w-1].h : s->a[0].h, half = .8f*fminf(w ? s->far[w-1].r : s->a[0].radius,.75f*h);
        const f32 v[3] = { foot[0]-p.eye[0], foot[1]-p.eye[1], foot[2]-p.eye[2] };
        deep[w] = fmaxf(1,-mvc_dot(v,z));
        const f32 across = mvc_dot(v,x), up = mvc_dot(v,y), k = 1/(t*deep[w]);
        l[w] = k*(across-half); r[w] = k*(across+half); low[w] = k*up; high[w] = k*(up+h);
    }
    mvc_comes.high = .5f*(high[0]-low[0]); mvc_comes.apart = .375f*fabsf(l[1]+r[1]-l[0]-r[0]);
    for (int w=0;w<n;w++) {
        const f32 a = fmaxf(l[w],-1.3333f), b = fminf(r[w],1.3333f), c = fmaxf(low[w],-1), e = fminf(high[w],1);
        f32 shown = fmaxf(0,b-a)*fmaxf(0,e-c), behind = 0;
        for (int o=0;o<n;o++)
            if (deep[w]>deep[o]) behind = fmaxf(behind,fmaxf(0,fminf(b,r[o])-fmaxf(a,l[o]))*fmaxf(0,fminf(e,high[o])-fmaxf(c,low[o])));
        shown -= behind;
        worst = fmaxf(worst,1-shown/((r[w]-l[w])*(high[w]-low[w])));
    }
    return worst;
}
/* what is wrong with a view as it comes out: how much is lost of whom it shows, how wide the lens has to be, how close the user is before it, how little beside him the target is, and a
 * lens at his side, with parts of him right before it */
static f32 mvc_wrong(f32 lost)
{
    return lost+.25f*fmaxf(0,(mvc_comes.lens-62)/18)+.4f*fmaxf(0,mvc_comes.high-.85f)+.4f*fmaxf(0,.8f-mvc_comes.apart)+(mvc_comes.beside ? .4f : 0);
}
/* The walls draw the lens in along its line of sight, and whoever stands near goes to the edge of the picture then and is cut by it, though there is room beyond the other one (the user in
 * the corner of 100, over the diagonal: half of him for all of the wind-up). So the picture turns, about the place where the walls leave the lens, until both are in it, or as much of them as can be. */
static f32 mvc_turns_in(const MvcScene* s, f32 yaw, f32 pitch, f32 lens, const f32 most[2], f32* lost)
{
    MvcPose p, q;
    f32 to = 0;
    mvc_hall(s,yaw,pitch,&lens,most,&p);
    mvc_unseen(s,&p);
    q = p; q.lens = mvc_comes.lens;
    memcpy(q.eye,mvc_comes.eye,sizeof q.eye);
    const f32 x = p.at[0]-q.eye[0], z = p.at[2]-q.eye[2];
    const int beside = mvc_comes.beside;
    for (int i=2;i<=34;i++) {                            /* (up to 16 degrees, the least of them that does it; at last once more the one that has been found, for mvc_comes) */
        const f32 by = i<34 ? (i%2 ? -1 : 1)*(i/2)*.01745329f : to;
        q.at[0] = q.eye[0]+cosf(by)*x-sinf(by)*z; q.at[2] = q.eye[2]+sinf(by)*x+cosf(by)*z;
        const f32 left = mvc_unseen(s,&q);
        if (left<*lost-.01f) { *lost = left; to = by; }
    }
    mvc_comes.beside = beside;
    return to;
}
/* The view of both where the walls leave too little of it at the source's angle. It went to the other end of the lane then, first of all: from behind the target, whose back stood large in
 * front, with the attacker small beyond it for all of the wind-up, though the source looks from the attacker's side (U-turn, Dragon Claw, Gyro Ball, in halls where the user stands close
 * to the wall). Now it goes round the user, no further than to his side, and past the partner's side of him where his own is at the wall. Where nothing of that is good the angle stays the
 * source's, and the planner (mvc_keep_him), which goes by the view that is meant, turns the shot about him as a whole. What is chosen, in the play beforehand, holds for the move. */
static f32 mvc_his_side(const MvcScene* s, f32 pitch, f32 least, const f32 most[2], f32* yaw, f32* lens, f32* turn, f32 lost, f32 wrong)
{
    static const f32 ways[] = { 22, 27, 32, 35, 38, 43, 50, 60, 75, 90 };
    static struct { u32 of; f32 in[24], yaw, lens, turn, lost; } known[12];
    static int next;
    f32 held = 0;                                        /* the side of him on which another view of this move stands: the picture goes over from the one to the other */
    f32 in[24] = { *yaw, pitch, least, most[0], most[1], s->a[0].base[0], s->a[0].base[2], s->a[0].h, s->a[0].radius, s->a[0].z[0], s->a[0].z[2], (f32)s->n, (f32)s->self };
    for (int i=0;i<s->n && i<2;i++) { in[13+4*i] = s->far[i].foot[0]; in[14+4*i] = s->far[i].foot[2]; in[15+4*i] = s->far[i].h; in[16+4*i] = s->far[i].r; }
    for (int i=0;i<12;i++) if (known[i].of==mv.started) {
        int same = 1;
        if (known[i].in[11]==(f32)s->n) held = known[i].yaw<0 ? -1.f : 1.f;
        for (int j=0;j<24 && same;j++) same = fabsf(known[i].in[j]-in[j])<=.05f+.1f*fabsf(known[i].in[j]);         /* (the play beforehand measures a body in another pose than the move finds it in) */
        if (same) { *yaw = known[i].yaw; *lens = known[i].lens; *turn = known[i].turn; return known[i].lost; }
    }
    const f32 own = *yaw<0 ? -1.f : 1.f, first = fabsf(*yaw), was = *yaw, some = *lens;
    f32 best = 1e9f, left = lost;
    for (u32 n=0;n<4*(sizeof ways/sizeof *ways);n++) {
        const u32 i = n%(2*(sizeof ways/sizeof *ways));
        const int again = i!=n;                          /* (where none is good: those that are if the picture turns) */
        const f32 way = ways[i/2], side = i%2 ? -own : own;
        if (n==2*(sizeof ways/sizeof *ways) && !(best>wrong-.05f || best>.6f || left>.45f)) break;
        if (again && held*side<0) continue;
        if (i%2 && mvd.on && s->self) continue;          /* (a move on oneself or on the field: no reason to look past the partner) */
        MvcPose p;
        f32 wide = least;
        const f32 part = mvc_hall(s,side*way,pitch,&wide,most,&p);
        f32 gone = mvc_unseen(s,&p), to = 0;
        if (part<.035f) continue;
        if (again && gone>.05f) to = mvc_turns_in(s,side*way,pitch,wide,most,&gone);
        /* (one who is lost altogether from the source's own angle has the lens at his side there, and the plan finds the better one of his two sides, mvc_keeps_sides: a place that still
         * cuts him, or that has him as a small figure, is not worth it then; unless the lens stands right before him, so that he fills the picture several times over) */
        if (again && !(gone<=.05f ? mvc_comes.high>=.14f || wrong>2 : lost<.9f)) continue;
        /* (nor is he to be a small figure at the edge, or to fill most of the picture) */
        f32 cost = mvc_wrong(gone)+(again ? -.15f*gone : 0)+.6f*fmaxf(0,1-6*mvc_comes.high)+.2f*fmaxf(0,mvc_comes.high-.5f)+.0012f*fabsf(way-first)+(i%2 ? .06f : 0);
        for (int o=0;o<2 && s->two;o++) {                /* (his partner and the other foe; a giant is taken out of the way, mvd_veil) */
            const MvcBody* q = o ? &s->by : &s->pal;
            if (!(q->h>0) || q->h>60) continue;
            const f32 x = q->foot[0]-mvc_comes.eye[0], z = q->foot[2]-mvc_comes.eye[2];
            if (mvc_comes.eye[1]>q->foot[1]+1.1f*q->h) continue;
            if (hypotf(x,z)<fmaxf(q->r,.45f*q->h)+20*s->uf) cost += 1;
            for (int g=0;g<=s->n;g++) {
                const f32 *foot = g ? s->far[g-1].foot : s->a[0].base, dx = foot[0]-mvc_comes.eye[0], dz = foot[2]-mvc_comes.eye[2], on = (x*dx+z*dz)/fmaxf(1,dx*dx+dz*dz);
                if (on>0 && on<.95f && hypotf(x-on*dx,z-on*dz)<.6f*fminf(q->r,.6f*q->h)) cost += .5f;
            }
        }
        if (cost<best) { best = cost; *yaw = side*way; *lens = wide; *turn = to; left = gone; }
    }
    /* (nor where the wall is so close behind a small one that his own edge of the picture cuts him in two: turned about him as a whole the shot has both of them) */
    if (best>wrong-.05f || best>.6f || left>.45f) { *yaw = was; *lens = some; *turn = 0; left = lost; }
    else if (!*turn && left>.05f) *turn = mvc_turns_in(s,*yaw,pitch,*lens,most,&left);
    if (mvfx_log()) colo_log("moves camera: move-%u: the view of both at %.0f degrees comes out badly at the walls (%.2f, lost %.2f): at %.0f degrees %.2f, %.2f, turned by %.0f\n",mv.nat,(double)was,(double)wrong,(double)lost,(double)*yaw,(double)best,(double)left,(double)*turn*57.3);
    known[next].of = mv.started; memcpy(known[next].in,in,sizeof in); known[next].yaw = *yaw; known[next].lens = *lens; known[next].turn = *turn; known[next].lost = left; next = (next+1)%12;
    return left;
}
/* How far round the picture goes as it closes in on the target: 26 degrees more than the view of both, so that the user, come
 * to strike, does not stand before it. The second foe of a double battle stands just there: then less far, or back over the
 * lane, until neither the lens is at that one nor the line of sight through it. Chosen with everyone at their places. */
static f32 mvc_round(const MvcScene* s, f32 yaw, f32 pitch, f32 lens, f32 shown, f32 most)
{
    static const f32 ways[] = { 1, .5f, 0, -.5f, -1, -1.5f, -2 };
    f32 best = most, room = -1.e9f;
    if (!(s->by.h>0)) return most;
    for (u32 i=0;i<sizeof ways/sizeof *ways;i++) {
        MvcBody b = s->far[0];
        MvcPose p;
        f32 back[3];
        b.most = shown;
        mvc_back(s->a,yaw+most*ways[i],pitch,back);
        mvc_fit(&b,1,back,lens,&p);
        /* the nearest the line of sight comes to it, from the lens to the target */
        const f32 to[3] = { b.foot[0]-p.eye[0], 0, b.foot[2]-p.eye[2] }, on[3] = { s->by.foot[0]-p.eye[0], 0, s->by.foot[2]-p.eye[2] };
        const f32 t = gmm_bound(mvc_dot(on,to)/fmaxf(1,mvc_dot(to,to)),0,1);
        const f32 dx = on[0]-t*to[0], dz = on[2]-t*to[2];
        const f32 wide = fmaxf(s->by.r,.45f*s->by.h), clear = sqrtf(dx*dx+dz*dz)-1.15f*wide-.25f*b.h*t-4;
        if (clear>0) return most*ways[i];
        if (clear>room) { room = clear; best = most*ways[i]; }
    }
    return best;
}
static int mvtime_ends(void);                                    /* (host/move_timing.inc) */
static struct { u32 of; int stays; } mvc_rest;                   /* (two against two) this move's user has not left its place so far */
/* Two small ones in a long lane. From 20 to 40 degrees off the line through them the lens goes back until both are in the picture, and then
 * both are specks at its edges with a bare floor between them: Pikachu's Wild Charge on Mimikyu, across the field two against two, a
 * thirtieth and a fortieth of the picture's height. Nearly along that line, and low, the lens can stay by the nearer one: that one gets a
 * good quarter of the height, and the other stands beyond it as large as the lane lets it be, with its head in the picture (a tall one takes
 * a wider lens). Returns how far (1: all the way); 0, nothing changed, where the nearer one has a sixth of the height as it is. */
static f32 mvc_small(const MvcScene* s, f32* yaw, f32* pitch, f32* lens, f32 most[2])
{
    MvcPose p;
    if (s->n!=1 || !colo_camera_17()) return 0;              /* (several: mvc_pair) */
    mvc_group(s,*yaw,*pitch,*lens,most,&p);
    const int over = fabsf(*yaw)>90;
    const f32 lane = over ? 180-fabsf(*yaw) : fabsf(*yaw), w = 1-gmm_bound((mvc_shares[over]-.10f)/.06f,0,1);
    if (w<=0) return 0;
    const f32 to = lane+fminf(0,10-lane)*w, h = over ? s->far[0].h : s->a->h, tall = (over ? s->a->h : s->far[0].h)-2.7f;
    *yaw = (*yaw<0 ? -1.f : 1.f)*(over ? 180-to : to);
    *pitch += fminf(0,4-*pitch)*w;
    *lens += fminf(0,24-*lens)*w;
    most[0] += fminf(0,.28f-most[0])*w;
    for (;*lens<48;*lens+=2) {
        const f32 half = *lens*.00872664626f, on = h/(2*tanf(half)*.28f);
        if (atan2f(2.7f,on)+atan2f(tall,on+s->gap)<=1.45f*half) break;             /* (its feet at the lower edge, the other's head below the HP bars) */
    }
    return w;
}
/* Both in one picture. `push` is the tick of the blow: from shortly before it the picture closes in on whoever is struck,
 * since in this lane a view of both leaves the target a fifth of the height; the user stays in it as long as it is near. */
static f32 mvc_was[2];                                   /* of the last such view: how far it is one of small ones, and the user's share, all at their places */
static f32 mvc_closing;                                  /* how far it has closed in on the struck one (mvc_heads) */
static f32 mvc_stands(const MvcScene* s, const MvcPose* p, f32 out[3]);
static MvcPose mvc_both(const MvcScene* s, const MvcKey* k, int f, const MvcPlay* play)
{
    MvcPose p;
    MvcBody b[5];
    const int push = mvb_push(play->push);
    const f32 shown = .01f*play->near;
    const MvcOne* u = s->a;
    f32 most[2], small = 0;                                  /* (the nearer of the two; the others) */
    most[0] = most[1] = k && k->size>0 ? .01f*k->size : .72f;
    const int own = k && (k->eye[0] || k->eye[1] || k->eye[2]);          /* the source's own direction, not the battle's */
    f32 yaw = own ? mvc_beside(57.29578f*atan2f(-k->eye[0],-k->eye[2])) : 22.f*s->out, pitch = own ? 57.29578f*asinf(gmm_bound(.001f*k->eye[1],-1,1)) : 7.f;
    pitch = gmm_bound(pitch,5,s->n>2 ? 24.f : 20.f);
    if (s->two && !own) pitch = 10.f;
    /* Two against two: behind the user's side every view is from the user's outer side, as the battle's own is. From the other the
     * partner is in the middle of it, before one of the foes, and a glide from the battle's view swung over behind the user. */
    const int walled = k && k->flags&MVK_HOME;             /* the move's own walls stand behind the target and on one side (Trick Room): only from the script's side */
    if (mvd.on && s->two && own && fabsf(yaw)<90 && !walled) yaw = s->out*fabsf(yaw);
    if (s->n>1) yaw = mvc_abreast(s,yaw);
    f32 lens = own && k->lens>0 ? gmm_bound(k->lens,24,42) : 24.f;
    if (fabsf(yaw)<90 && !walled) {
        /* from behind the user a small target may be a dot beside it: then from behind the target, the user beyond it */
        f32 over = (yaw<0 ? -1.f : 1.f)*147, low = pitch, with = lens, full[2] = { most[0], most[1] };
        const f32 there = mvc_small(s,&over,&low,&with,full);
        if (there>.5f) over = fabsf(over);        /* (the target on the right, clear of the words, and the user on the left: its target's HP bar is on the other side) */
        small = mvc_small(s,&yaw,&pitch,&lens,most);
        const f32 here = mvc_group(s,yaw,pitch,lens,most,&p), dot = mvc_walls() && !mvc_as_found(0,s,yaw,pitch,lens,mvc_has_room(s,&p)) ? .05f : .085f;
        /* (of a move on oneself or on the field, two against two, that one is no target: it only stands across the lane; and a move on
         * several is seen from the user's end also while the script hides the others: Land's Wrath cut to behind the foes and swung back) */
        if (here<dot && !(mvd.on && (s->self || (mvd.wide && mvd.n))) && mvc_group(s,over,low,with,full,&p)>1.5f*here) {
            yaw = over; pitch = low; lens = with; memcpy(most,full,sizeof most); small = there;
        }
    } else if (!walled) small = mvc_small(s,&yaw,&pitch,&lens,most);
    /* the lens and the angle hold for the whole move: chosen with everyone at their places */
    const f32 least = lens, meant = yaw;
    f32 turned = 0;
    mvc_hall(s,yaw,pitch,&lens,most,&p);
    mvc_was[0] = small; mvc_was[1] = mvc_shares[0];
    f32 lost = mvc_unseen(s,&p);
    if (mvc_walls() && !walled && fabsf(yaw)<=90) {
        const f32 wrong = mvc_wrong(lost);
        /* (only where the walls have a hand in it: in a hall that has the room the view is the source's, whatever comes of it) */
        if (mvc_as_found(1,s,yaw,pitch,least,wrong>.35f && (mvc_comes.lens>least+8 || mvc_comes.moved>1 || mvc_comes.beside))) lost = mvc_his_side(s,pitch,least,most,&yaw,&lens,&turned,lost,wrong);
    } else if (!mvc_as_went(0,s,meant,pitch,least,&yaw,&lens,&lost)) {
        /* one nearly as long as the lane stands before the other, or the hall is too short for a view along the lane: from
         * its other end then, or further round */
        static const f32 ways[] = { 147, 55, 125, 70, 90 };
        const f32 side = yaw<0 ? -1.f : 1.f;
        const int look = lost>.60f;
        for (u32 i=0;i<sizeof ways/sizeof *ways && look && lost>.25f;i++) {
            /* (nor with two foes or on the field, two against two: from behind the foes the user is far off, and a glide to there swung over the
             * whole field with the user out of the picture, Sparkling Aria; further round on its own side the foes stand apart) */
            if ((walled || (mvd.on && (s->self || s->n>1))) && ways[i]>90) continue;
            f32 wide = least;
            const f32 part = mvc_hall(s,side*ways[i],pitch,&wide,most,&p), left = mvc_unseen(s,&p);
            if (left<lost-.05f && part>.06f) { lost = left; yaw = side*ways[i]; lens = wide; }
        }
        mvc_as_went(1,s,meant,pitch,least,&yaw,&lens,&lost);
    }
    const int far_side = fabsf(yaw)>90 && !s->self;          /* (the target is the nearer one) */
    for (int i=0;i<s->n;i++) { b[i+1] = s->far[i]; b[i+1].most = most[i || !far_side]; }
    b[0].most = most[far_side];
    /* and now as they are at this tick; whoever is out of sight is expected back at its place */
    const f32* foot = s->self ? s->far[0].foot : s->a[1].stand;
    const f32 th = s->far[0].h, near = 1.1f*(fminf(u->radius,.75f*u->h)+fminf(s->far[0].r,.75f*th))+.35f*th;
    f32 d[3] = { u->stand[0]-foot[0], 0, u->stand[2]-foot[2] };
    const f32 now = fmaxf(.01f,sqrtf(d[0]*d[0]+d[2]*d[2]));
    /* (from further round he stands nearer the edge of it: it closes in a moment later then, or he would be out of it sooner than in the source's view) */
    const f32 in = push>=0 ? gmm_progress(f,push-(mvc_walls() && !mvd.on && fabsf(yaw)<=90 && fabsf(yaw-meant)>1 ? 13 : 16),push+6) : 0;
    f32 alone = push>=0 ? gmm_progress(f,push+10,push+36) : 0;
    mvc_closing = in;
    /* (a move on several is laid straight over the field, s->gap is that length; a target in the other lane is further off, and with the
     * shorter one the picture had the user up to a fifth of the way nearer than it stands: a small one was under its lower edge, Petal Blizzard) */
    const f32 way[3] = { s->far[0].foot[0]-u->base[0], 0, s->far[0].foot[2]-u->base[2] };
    const f32 gap = mvd.wide ? fmaxf(s->gap,sqrtf(mvc_dot(way,way))) : s->gap;
    if (mvd.on && !s->self && push>=0) {
        /* Two against two: the user stays where it is, and the move is over before the picture has let go of it. The room kept for a large one was empty then, and its
         * small target at the edge (Struggle by a Gyarados): all of the picture is the target's by that time. */
        if (mvc_rest.of!=mv.started || f<=push-14) mvc_rest.stays = 1;
        mvc_rest.of = mv.started;
        if (now<.9f*gap) mvc_rest.stays = 0;
        if (mvc_rest.stays && mvtime_ends()<push+36) alone = fmaxf(alone,gmm_progress(f,push-10,mvtime_ends()-4));
    }
    const f32 reach = fmaxf(0,(gap+(near-gap)*in)*(1-alone));
    const f32 part = push>=0 ? fminf(1,reach/now) : 1;
    /* (a leap of a small one, seen from close by, opens the picture by three of its own heights at most, and the one beyond is only looked up to:
     * the lens would go back a hundred units in two ticks, and both be specks) */
    const f32 beyond = fminf(gmm_bound(reach/fmaxf(1,.3f*gap),0,1),1-s->with);
    small *= 1-mvc_soft(s->across);                      /* (two who run round each other are seen as before) */
    f32 leap[2] = { s->leap[0], s->leap[1] };
    if (small>0) for (int w=0;w<2;w++) leap[w] += (fminf(s->slow[w],3*s->a[w].h)*(w==far_side ? 1 : 1-beyond)-leap[w])*small;
    b[0].h = (u->h*s->grown[0]+s->rise[0])*fmaxf(.05f,part); b[0].r = u->radius*part;
    for (int j=0;j<3;j++) b[0].foot[j] = foot[j]+d[j]*part;
    /* a leap counts (state->leap); one that sinks into the floor leaves the picture as it is */
    b[0].foot[1] = u->base[1]; b[0].h += leap[0]*part;
    if (!s->self) b[0].foot[1] += (s->a[1].base[1]-u->base[1])*(1-part);      /* (one that floats: down to the target's level as the picture leaves it) */
    if (!s->self) {
        for (int j=0;j<3;j+=2) b[1].foot[j] = foot[j];
        b[1].foot[1] = s->a[1].base[1];
        b[1].h = th*s->grown[1]+s->rise[1]+leap[1];
    }
    b[1].most += (shown-b[1].most)*in;
    for (int i=2;i<=s->n;i++) b[i].most = most[1]+(fminf(most[1],.60f)-most[1])*in;
    /* side by side they need the camera further round, or one stands before the other */
    const f32 close = 1-gmm_bound((fminf(now,push>=0 ? fmaxf(reach,near) : now)-near)/fmaxf(1,gap-near),0,1);
    const f32 off = fabsf(yaw)<=90 ? 1.f : -1.f, lane = off>0 ? fabsf(yaw) : 180-fabsf(yaw);
    /* (behind a small target the user is seen over it: a turn there would put the lens back to where both were specks) */
    const f32 more = (yaw<0 ? -off : off)*(k && k->flags&MVK_SIDE ? 84-lane : 26)*(off<0 ? 1-small : 1);
    f32 turn = s->n>1 ? yaw : yaw+mvc_round(s,yaw,pitch,lens,shown,more)*close*close*(3-2*close);
    if (s->n==1 && !s->self) {
        /* The turn away from the source's own direction is for two who stand one behind the other. Where the script has put
         * them side by side across the lane (Hold Hands) the picture looks the way the source does. */
        turn += (gmm_bound(own ? 57.29578f*atan2f(-k->eye[0],-k->eye[2]) : 0,-90,90)-turn)*mvc_soft(s->across);
    }
    f32 back[3];
    mvc_back(u,turn,pitch,back);
    /* (two against two: what the script hangs over the middle of the field, Heal Bell's bell, is in its picture of everybody) */
    f32 hung[4];
    const int more_b = mvd_hung(hung);
    if (more_b) {
        MvcBody* q = b+s->n+1;
        q->foot[0] = hung[0]; q->foot[1] = s->floor; q->foot[2] = hung[2]; q->h = hung[1]+hung[3]; q->r = hung[3]; q->most = 0;
    }
    mvc_fit(b,s->n+1+more_b,back,lens,&p);
    if (small>0) {
        /* The nearer one stands a little aside, the other one's way is free. The lens is no lower than the floor allows, and looks at a point by the
         * nearer one, not halfway down the lane: how high it has to stand is counted from there (mvc_settle). From the user it goes over to the
         * target as the picture closes in on that one. */
        const MvcBody* n = b+far_side;
        const f32 flat = fmaxf(1.e-3f,sqrtf(back[0]*back[0]+back[2]*back[2])), x[3] = { back[2]/flat, 0, -back[0]/flat }, half = lens*.00872664626f;
        const f32* other = far_side ? u->stand : b[1].foot;
        f32 by[3], to[3];
        for (int j=0;j<3;j++) { by[j] = n->foot[j]+(b[1].foot[j]-n->foot[j])*in; to[j] = other[j]-by[j]; }
        const f32 tall = n->h+(b[1].h-n->h)*in, far = mvc_length(p.eye,p.at), across = mvc_dot(to,x), along = -(to[0]*back[0]+to[2]*back[2])/flat;
        const f32 v[3] = { p.eye[0]-by[0], p.eye[1]-by[1]-.5f*tall, p.eye[2]-by[2] };
        const f32 deep = far+(gmm_bound(mvc_dot(v,back),3,far)-far)*small, lift = small*fmaxf(0,s->floor+2.7f-p.eye[1]);
        const f32 aside = small*(1-in)*.34f*deep*tanf(half)*gmm_bound(across/(.10f*fmaxf(1,gap)),-1,1)*gmm_bound(along/fmaxf(1,gap),0,1);
        for (int j=0;j<3;j++) p.eye[j] += aside*x[j]+(j==1 ? lift : 0);
        /* (lifted, it looks down as far as takes to have the nearer one's feet in the picture; the one beyond keeps its head in it: so far back
         * it goes) */
        const f32 drop = fmaxf(.1f,p.eye[1]-by[1]), tilt = atan2f(back[1],flat);
        const f32 top = (far_side ? u->base[1]+u->h*s->grown[0] : b[1].foot[1]+b[1].h)+s->slow[!far_side];
        f32 on = fmaxf(.5f,((p.eye[0]-by[0])*back[0]+(p.eye[2]-by[2])*back[2])/flat);
        const f32 up = atan2f(top-p.eye[1],on+fmaxf(0,along));
        const f32 more_ = small*beyond*fmaxf(0,drop/tanf(gmm_bound(1.47f*half-up,.05f,1.2f))-on);
        for (int j=0;j<3;j+=2) p.eye[j] += more_*back[j]/flat;
        on += more_;
        const f32 feet = atan2f(drop,on), high = atanf(.58f*tanf(half))-up;
        f32 down = fmaxf(tilt,feet-atanf((.76f-.22f*in)*tanf(half)));
        down += beyond*fminf(0,fmaxf(high,feet-atanf(.90f*tanf(half)))-down);
        down = tilt+(down-tilt)*small;
        for (int j=0;j<3;j+=2) p.at[j] = p.eye[j]-(deep+more_)*cosf(down)*back[j]/flat;
        p.at[1] = p.eye[1]-(deep+more_)*sinf(down);
        p.by = small>.5f ? 1+far_side : 0;
    }
    turned *= (1-in)*(1-alone);
    if (turned) {                                        /* (mvc_turns_in) */
        f32 at[3];
        const f32 c = cosf(turned), d = sinf(turned);
        mvc_stands(s,&p,at);
        for (int i=0;i<2;i++) {
            f32* q = i ? p.at : p.eye;
            const f32 x = q[0]-at[0], z = q[2]-at[2];
            q[0] = at[0]+c*x-d*z; q[2] = at[2]+d*x+c*z;
        }
    }
    return p;
}
static void mvc_swing(const MvcScene* s, const MvcPose* a, const MvcPose* b, f32 t, MvcPose* out);
/* Two against two, a move on oneself or on several has the whole other side in this view, and a small user is a speck before it. It is seen as
 * before the one across the lane alone, then; and of a move on several the picture closes in on all of them as it does for everyone. */
static MvcPose mvc_pair(const MvcScene* s, const MvcKey* k, int f, const MvcPlay* play)
{
    const MvcPose all = mvc_both(s,k,f,play);
    const int push = mvb_push(play->push);
    if (s->n<2 || !(s->self || push>=0) || mvc_was[1]>.075f || (k && k->flags&MVK_HOME) || !colo_camera_17()) return all;
    MvcScene one = *s;
    MvcPlay still = *play;
    MvcPose p;
    one.n = 1; still.push = -1;
    const f32 in = mvc_closing;
    const MvcPose alone = mvc_both(&one,k,f,&still);
    mvc_closing = in;
    if (mvc_was[1]<.12f) return all;
    mvc_swing(s,&alone,&all,s->self ? 0 : gmm_progress(f,push-16,push+6),&p);
    return p;
}

/* The least the camera has to shift, without turning, to have these bodies in the picture. */
static void mvc_reach(const MvcBody* b, int n, const MvcPose* p, f32 by[3])
{
    f32 x[3], y[3], z[3];
    mvc_axes(p,x,y,z);
    const f32 t = tanf(p->lens*.00872664626f), wide = t*1.3333f*.96f, tall = t*.96f;
    f32 A=-1.e9f, B=-1.e9f, C=-1.e9f, D=-1.e9f;
    for (int i=0;i<n;i++) for (int k=0;k<4;k++) {
        f32 q[3];
        for (int j=0;j<3;j++) q[j] = b[i].foot[j]-p->eye[j]+(k<2 ? 0 : k==2 ? b[i].r : -b[i].r)*x[j];
        q[1] += k==0 ? 0 : k==1 ? b[i].h : .5f*b[i].h;
        const f32 px = mvc_dot(q,x), py = mvc_dot(q,y), pz = mvc_dot(q,z);
        A = fmaxf(A,px+wide*pz); B = fmaxf(B,wide*pz-px);
        C = fmaxf(C,py+tall*pz); D = fmaxf(D,tall*pz-py);
    }
    const f32 ez = fmaxf(0,fmaxf((A+B)/(2*wide),(C+D)/(2*tall)));
    const f32 ex = gmm_bound(0,A-wide*ez,wide*ez-B), ey = gmm_bound(0,C-tall*ez,tall*ez-D);
    for (int j=0;j<3;j++) by[j] = ex*x[j]+ey*y[j]+ez*z[j];
}
/* where a point is in the picture: 0 the middle, 1 the upper edge (4/3 the right one). 0: behind the camera, 1: outside, 2: in it */
static int mvc_spot(const MvcPose* p, const f32* q, f32 out[2])
{
    f32 x[3], y[3], z[3];
    mvc_axes(p,x,y,z);
    const f32 v[3] = { q[0]-p->eye[0], q[1]-p->eye[1], q[2]-p->eye[2] }, deep = -mvc_dot(v,z);
    if (deep<.5f) return 0;
    const f32 t = tanf(p->lens*.00872664626f)*deep;
    out[0] = mvc_dot(v,x)/t; out[1] = mvc_dot(v,y)/t;
    return fabsf(out[0])<1.8f && fabsf(out[1])<1.2f ? 2 : 1;
}
/* y centimetres of the source above a point: what a move puts there hangs near a body by the body's size and further up by the
 * measure by which the script lifts the two (host/move_motion.inc). `lifted`: it is one of the two that goes there. */
static f32 mvc_high(const MvcScene* s, int who, int lifted, f32 y)
{
    return lifted || !(mvp.a[0].cm>0) ? s->up*y : mvpose_near(y,mvpose_size(mvp.a+who));
}
/* COLO_MOVES_FX_REST: 0 the view of a c50 goes along with the body until the next camera command; 1 it rests where the body was
 * as the command began; 2 so do those whose flag held them already (they have some slack: a body that leaves takes them along) */
static int mvc_rests(void)
{
    const char* on = getenv("COLO_MOVES_FX_REST");
    return on && *on ? atoi(on) : 1;
}
/* How far the body of one of the two stands out toward the lens, from its middle: taken once a move, or the lens would breathe with it. */
static f32 mvc_ahead(int who, const f32* mid, const f32* to, f32 h)
{
    static struct { u32 of; f32 far; } one[2];
    extern f32 colo_model_front(gptr model, const f32* at, const f32* d, f32 r);
    const f32 way = fmaxf(1.e-3f,sqrtf(mvc_dot(to,to))), d[3] = { to[0]/way, 0, to[2]/way };
    if (one[who].of!=mv.started && mvp.a[who].model) { one[who].of = mv.started; one[who].far = colo_model_front(mvp.a[who].model,mid,d,.35f*h); }
    return one[who].of==mv.started ? one[who].far : 0;
}
/* Two against two, a move on several: a user that its script leaves as it stands is turned to the middle of those it strikes all the same (host/move_doubles.inc,
 * mvd_aim). Where the move shows it alone and looks back at it, that view goes round with it, for the source has its lens before the face: from the lane it was
 * seen from the side, and the red gleam of Leer lay beside its eyes. A move that shows it from behind keeps the lane (Sludge Wave: round there somebody else stood
 * in the lens's place). */
static int mvc_aside;
static const f32* mvc_line(const MvcOne* a, int who) { return !who && mvc_aside ? mvp.a[0].front : a[who].z; }
/* Two against two, a view of the user from behind. The source's lens stands further from the user than the two stand from one another, and has the target beside it in the
 * picture; for battles of four Sword has a view of its own for that (Strength, Dynamic Punch, Astonish, Covet, Eerie Impulse, Liquidation: 290 cm aside, 435 back). Ours,
 * framed by the body, is at half of our lane: the target was cut by the picture's edge or outside of it, and the one who stood in the middle behind the user was the other
 * foe, for the whole wind-up. So the lens goes round the user to where the target has the place in the picture that the source gives it, clear of the user's own body, and on
 * the side from which the other foe is beyond the target. back: from the aim to the eye; d: how far. COLO_MOVES_FX_FACES=0: the source's angle */
static void mvc_past_user(const MvcScene* s, const MvcKey* k, f32 lens, f32 d, f32 back[3])
{
    const f32 x = k->at[0]-k->eye[0], z = k->at[2]-k->eye[2], a = -k->eye[0], b = 440-k->eye[2], deep = a*x+b*z;
    if (!mvd.on || !mvd_faces() || s->self || s->n!=1 || mvp.giant || k->flags&(MVK_AWAY|MVK_LANE|MVK_PASS) || z<=0 || deep<=0) return;
    f32 at = fabsf(a*z-b*x)/deep/(1.7778f*tanf((k->lens>0 ? k->lens : 35)*.00872664626f));       /* (0 the middle of the source's picture, 1 its edge) */
    if (at>=.7f) return;                                    /* (further out it is a view of the user alone: Reversal, Fusion Bolt) */
    const MvcOne *u = s->a, *o = s->a+1;
    const f32 flat = sqrtf(back[0]*back[0]+back[2]*back[2]), on[2] = { o->base[0]-u->base[0], o->base[2]-u->base[2] }, gap = hypotf(on[0],on[1]);
    if (flat<.3f || gap<1) return;
    const f32 half = 1.3333f*tanf(lens*.00872664626f), far_ = d*flat, wide = fminf(o->radius,.75f*o->h)/(half*(far_+gap));
    at = gmm_bound(fmaxf(at,fminf(u->radius,.6f*u->h)/(half*far_)+wide),.1f,fmaxf(.1f,.94f-wide));
    const f32 aside = atanf(at*half), round = aside+asinf(gmm_bound(far_/gap*sinf(aside),0,.9f));
    f32 side = on[1]*back[0]-on[0]*back[2];                 /* (on which side of the picture's middle the target is) */
    if (s->by.h>0) side = on[0]*(s->by.foot[2]-u->base[2])-on[1]*(s->by.foot[0]-u->base[0]);
    const f32 c = -flat/gap*cosf(round), e = flat/gap*sinf(round)*(side<0 ? -1.f : 1.f);
    back[0] = c*on[0]-e*on[1]; back[2] = c*on[1]+e*on[0];
}
/* What stands in its user's place while the picture is of him, or goes all round him: the ball of Gyro Ball, the streaks of U-turn, the sand of Sandstorm. The body is
 * out of sight then, or in the middle of it, and the lens, which keeps out of bodies (mvc_settled), knew nothing of what is round it: where the walls leave no room
 * behind a large user it was drawn in until it stood inside, with white streaks all round the picture (Steelix in a hall of 98). Such a view is taken from the nearest
 * side that has the room for it: further round him, or higher and looking down, as little as may be; the target that was in the picture stays in it, and the lens is no
 * wider than the walls would have made it. It is settled as that view begins, for all of it, and where the walls leave the lens outside nothing is different.
 * (A move without commands of its own is turned shot by shot: mvc_keep_him.) COLO_MOVES_FX_ROUND=0: as before */
typedef struct { u16 move; s16 from,to,r; u8 high; } MvcWrap;       /* high: its middle over his feet, hundredths of his height; r: how far it reaches from there, in centimetres of what he is measured by */
#include "move_camera_wraps.inc"
/* how near the lens may come to its middle, which is `high` of his height over his feet, in the ticks from `from` to `to`; 0: there is nothing round him */
static f32 mvc_ring(int from, int to, f32 uf, f32* high)
{
    const MvcWrap* row = NULL;
    if (mvp.giant || !(mvp.a[0].cm>0) || dmh_off("COLO_MOVES_FX_ROUND")) return 0;
    for (u32 n=0;n<sizeof mvc_wraps/sizeof *mvc_wraps;n++)
        if (mvc_wraps[n].move==mv.nat && mvc_wraps[n].from<to && mvc_wraps[n].to>from && (!row || mvc_wraps[n].r>row->r)) row = mvc_wraps+n;
    *high = row ? .01f*row->high : .5f;
    return row ? 1.1f*row->r*mvpose_size(mvp.a)+10*uf : 0;
}
static struct { u32 of,known; s16 by[MVC_HELD],up[MVC_HELD]; u8 with[MVC_HELD]; } mvc_way;     /* of each command of this move: how far round and how far up, degrees; whether the target is held in the picture */
static int mvc_nth = -1, mvc_lasts, mvc_went;            /* which command mvc_single frames, and until when its view lasts; 1: that view stands elsewhere than the script's */
/* where the walls leave a lens (as mvc_settled) */
static void mvc_walled(const f32* at, const f32* eye, f32 room, f32 low, f32 high, f32 out[3])
{
    const f32 dx = eye[0]-at[0], dz = eye[2]-at[2], v = dx*dx+dz*dz, d = at[0]*dx+at[2]*dz, c = room*room-at[0]*at[0]-at[2]*at[2];
    const f32 part = c>0 && v>1.e-4f ? fminf(1,(sqrtf(d*d+c*v)-d)/v) : 1;
    for (int j=0;j<3;j++) out[j] = at[j]+part*(eye[j]-at[j]);
    const f32 far = hypotf(out[0],out[2]);
    if (far>room) { out[0] *= room/far; out[2] *= room/far; }
    mvc_bring_in(out);
    out[1] = gmm_bound(out[1],low,high);
}
/* how far one gets inside the hall from w that way, at most `far` */
static f32 mvc_goes(const f32* w, const f32* way, f32 far, f32 room, f32 high)
{
    f32 in = 0, out = far;
    for (int n=24;n>0;n--) {
        const f32 t = far*n/24;
        if (mvc_within(w[0]+t*way[0],w[2]+t*way[2],room) && w[1]+t*way[1]<=high) { in = t; break; }
        out = t;
    }
    for (int n=0;n<6 && in<far;n++) {
        const f32 t = .5f*(in+out);
        if (mvc_within(w[0]+t*way[0],w[2]+t*way[2],room) && w[1]+t*way[1]<=high) in = t; else out = t;
    }
    return in;
}
static void mvc_looks(MvcPose* p, f32 yaw, f32 pitch, f32 far)
{
    p->at[0] = p->eye[0]+far*cosf(pitch)*sinf(yaw); p->at[1] = p->eye[1]+far*sinf(pitch); p->at[2] = p->eye[2]+far*cosf(pitch)*cosf(yaw);
}
/* whether the target is in that view */
static int mvc_shows_him(const MvcScene* s, const MvcPose* m, f32 b[2])
{
    const MvcOne* o = s->a+1;
    const f32 q[3] = { o->base[0], o->base[1]+.5f*o->h, o->base[2] };
    return !s->self && mvc_spot(m,q,b)==2 && fabsf(b[0])<1.36f && fabsf(b[1])<1;
}
static MvcPose mvc_plain; static int mvc_plain_nth;      /* the script's own view, where another one was taken for that command */
/* that view (m) from `by` degrees further round him (w) and `up` higher, as far off as the hall allows, `with` the target held in it or not; what it costs (0: as the script has it) */
static f32 mvc_from(const MvcScene* s, const MvcPose* m, const f32* w, const f32* mid, f32 r, int by, int up, int with, MvcPose* out)
{
    const f32 v[3] = { m->eye[0]-w[0], m->eye[1]-w[1], m->eye[2]-w[2] }, far = fmaxf(1,sqrtf(mvc_dot(v,v)));
    const f32 was = asinf(gmm_bound(v[1]/far,-1,1)), yaw = atan2f(v[0],v[2])+.01745329f*by, pitch = fmaxf(was,fminf(was+.01745329f*up,1.2f));
    const f32 way[3] = { cosf(pitch)*sinf(yaw), sinf(pitch), cosf(pitch)*cosf(yaw) };
    f32 room, top;
    mvc_fit_room(1,&room,&top);
    room = .995f*fmaxf(room,20);
    const f32 low = s->floor+2.6f, high = s->floor+fmaxf(top,15), t = fmaxf(1,mvc_goes(w,way,far,room,high));
    const f32 tangent = fminf(tanf(m->lens*.00872664626f)*far/t,.7536f);
    *out = *m;
    for (int j=0;j<3;j++) out->eye[j] = w[j]+t*way[j];
    out->eye[1] = fmaxf(out->eye[1],low);
    out->lens = 114.59156f*atanf(tangent);
    /* what it hangs on stays at its place in the picture, and the target, if the script's view has it, inside of it */
    const MvcOne *u = s->a, *o = s->a+1;
    const f32 q[3] = { o->base[0], o->base[1]+.5f*o->h, o->base[2] };
    f32 a[2] = {0}, b[2] = {0}, c[2] = {0}, e[2] = {0}, g[2] = {0}, turn = yaw+3.14159265f, tilt = -pitch;
    const int seen = mvc_shows_him(s,m,b);
    mvc_spot(m,w,a);
    a[0] = gmm_bound(a[0],-1.1f,1.1f); a[1] = gmm_bound(a[1],-.8f,.8f);
    for (int n=0;n<3;n++) {
        mvc_looks(out,turn,tilt,t);
        if (!mvc_spot(out,w,c)) break;
        turn += (atanf(a[0]*tangent)-atanf(c[0]*tangent))/fmaxf(.3f,cosf(tilt)); tilt -= atanf(a[1]*tangent)-atanf(c[1]*tangent);
    }
    for (int n=0;n<4 && with;n++) {
        mvc_looks(out,turn,tilt,t);
        if (!mvc_spot(out,q,e)) { turn += .5f*remainderf(atan2f(q[0]-out->eye[0],q[2]-out->eye[2])-turn,6.2831853f); continue; }
        turn += (atanf(gmm_bound(e[0],-1.15f,1.15f)*tangent)-atanf(e[0]*tangent))/fmaxf(.3f,cosf(tilt)); tilt -= atanf(gmm_bound(e[1],-.8f,.6f)*tangent)-atanf(e[1]*tangent);
    }
    mvc_looks(out,turn,tilt,t);
    const f32 edge = mvc_spot(out,w,c) ? fmaxf(fabsf(c[0])/1.3333f,fabsf(c[1])) : 3, aside = edge>2 ? 1 : mvc_soft((fabsf(c[0]-a[0])/1.3333f-.2f)/.5f), off = mvc_length(out->eye,mid), big = r/sqrtf(fmaxf(1,off*off-r*r))/tangent;
    f32 cost = .0033f*abs(by)+1.7e-4f*up*up+.6f*aside+1.2f*mvc_soft((edge-.9f)/.7f)+.3f*fmaxf(0,fminf(big,3)-.9f);
    const f32 own = (r-10*s->uf)/1.1f;                    /* (without the air) */
    if (off<own) cost += 2+3*(1-off/own); else if (off<r) cost += .15f*(r-off)/(r-own);
    if (mvc_spot(out,mid,g)) cost += .9f*mvc_soft((fmaxf(fabsf(g[0])-.3333f,fabsf(g[1]))+.65f*big-.88f)/.5f);       /* (what is round him is not cut by the picture's edge) */
    if (seen && (!mvc_spot(out,q,e) || fabsf(e[0])>1.27f || fabsf(e[1])>.92f)) cost += .7f;
    else if (seen && fabsf(b[0]-a[0])>.15f && (e[0]-c[0])*(b[0]-a[0])<0) cost += .15f;          /* (it was on the other side of him) */
    /* and clear of the bodies: his own, before it is out of sight, and everybody else's */
    if (t*cosf(pitch)<1.04f*(fmaxf(u->radius,.45f*u->h)+20*s->uf) && out->eye[1]<u->base[1]+1.15f*u->h) cost += 1;
    const MvcState* state = mvc_state+mv.r;
    for (int i=s->self ? 0 : -1;i<state->others;i++) {
        const f32 *foot = i<0 ? o->base : state->other[i].foot, h = i<0 ? o->h : state->other[i].h, wide = i<0 ? o->radius : state->other[i].r;
        if (i>=0 && (!mvd.on || !mvd_there(state->other[i].seq))) continue;
        const f32 x = foot[0]-out->eye[0], z = foot[2]-out->eye[2];
        if (out->eye[1]>foot[1]+1.1f*h) continue;
        if (hypotf(x,z)<fmaxf(wide,.45f*h)+20*s->uf) cost += 1;
        for (int g=0;g<2;g++) {                          /* (nor between the lens and what it shows) */
            if (g && (!seen || i<0)) break;
            const f32 dx = (g ? q[0] : w[0])-out->eye[0], dz = (g ? q[2] : w[2])-out->eye[2], on = (x*dx+z*dz)/fmaxf(1,dx*dx+dz*dz);
            if (on>0 && on<.9f && hypotf(x-on*dx,z-on*dz)<.6f*fminf(wide,.6f*h)) cost += .4f;
        }
    }
    return cost;
}
/* The view of the user that mvc_single is about to take: from `back`, d away from its aim. c: his place in it */
static void mvc_clear(const MvcScene* s, const MvcKey* k, const f32 c[3], MvcPose* p, f32* d, f32 back[3])
{
    const int i = mvc_nth;
    mvc_went = 0;
    if (i<0 || i>=MVC_HELD || mvc_inner.of!=mv.started) return;
    if (!(mvc_inner.which>>i&1) && !(i && mvc_inner.which>>(i-1)&1 && mvc_inner.which>>(i+1)&1 && k[1].from-k->from<4)) return;     /* (one of a tick or two between two of them goes with them) */
    if (mvc_way.of!=mv.started) { memset(&mvc_way,0,sizeof mvc_way); mvc_way.of = mv.started; }
    if (mvc_way.known>>i&1 && !mvc_way.by[i] && !mvc_way.up[i]) return;
    f32 high;
    const f32 r = mvc_ring(k->to>k->from ? (k->from+k->to)/2 : k->from,mvc_lasts,s->uf,&high), w[3] = { c[0], c[1]+.5f*s->a->h, c[2] }, mid[3] = { c[0], c[1]+high*s->a->h, c[2] };
    if (r<=0) return;
    MvcPose m = *p, best;
    for (int j=0;j<3;j++) m.eye[j] = p->at[j]+*d*back[j];
    if (!(mvc_way.known>>i&1)) {
        f32 room, top, now[3], b[2], least = 1e9f;
        mvc_way.known |= 1u<<i;
        mvc_fit_room(1,&room,&top);
        mvc_walled(p->at,m.eye,fmaxf(room,20),s->floor+2.6f,s->floor+fmaxf(top,15),now);
        const f32 far = mvc_length(now,mid);
        if (far>=r || far>=.98f*mvc_length(m.eye,mid)) return;         /* (outside, or where the script has it) */
        for (int up=0;up<=64;up+=8) for (int by=0;by<=150;by+=6) for (int side=by ? -1 : 1;side<=1;side+=2) {
            if (!up && !by) continue;
            for (int with=mvc_shows_him(s,&m,b);with>=0;with--) {
                const f32 cost = mvc_from(s,&m,w,mid,r,side*by,up,with,&best);
                if (cost<least) { least = cost; mvc_way.by[i] = (s16)(side*by); mvc_way.up[i] = (s16)up; mvc_way.with[i] = (u8)with; }
            }
        }
        if (least>2) mvc_way.by[i] = mvc_way.up[i] = 0;              /* (no side is better) */
        if (mvfx_log()) colo_log("moves camera: move-%u: the walls leave the lens %.1f from the middle of what is round the user in the view of tick %d, %.1f wide with some air: %d degrees round, %d up (%.2f)\n",
                                 mv.nat,(double)far,k->from,(double)r,mvc_way.by[i],mvc_way.up[i],(double)least);
    }
    if (!mvc_way.by[i] && !mvc_way.up[i]) return;
    mvc_plain = m; mvc_plain_nth = i;
    mvc_from(s,&m,w,mid,r,mvc_way.by[i],mvc_way.up[i],mvc_way.with[i],&best);
    *d = fmaxf(1,mvc_length(best.eye,best.at));
    for (int j=0;j<3;j++) { p->at[j] = best.at[j]; back[j] = (best.eye[j]-best.at[j])/ *d; }
    p->lens = best.lens;
    mvc_went = 1;
}
/* On its way there or from there the lens goes over what is round him, where the walls would have it go through. */
static void mvc_above(const MvcScene* s, int f, MvcPose* p)
{
    f32 room, top, q[3], over = .5f, its, r = 0;
    for (int n=-4;n<=4;n++) { const f32 one = mvc_ring(f+2*n-1,f+2*n+1,s->uf,&its)/9; r += one; if (one>0) over = its; }      /* (it comes and goes: so does the way over it) */
    const f32 w[3] = { s->a->foot[0], s->a->foot[1]+over*s->a->h, s->a->foot[2] };
    if (r<=0) return;
    mvc_fit_room(1,&room,&top);
    const f32 high = s->floor+fmaxf(top,15);
    mvc_walled(p->at,p->eye,fmaxf(room,20),s->floor+2.6f,high,q);
    const f32 flat = hypotf(q[0]-w[0],q[2]-w[2]), way = hypotf(p->eye[0]-p->at[0],p->eye[2]-p->at[2]), in = mvc_soft((r-mvc_length(q,w))/(.25f*r));
    if (in<=0 || way<1) return;
    const f32 y = q[1]+in*(fminf(w[1]+sqrtf(fmaxf(0,r*r-flat*flat)),high)-q[1]), part = gmm_bound(hypotf(q[0]-p->at[0],q[2]-p->at[2])/way,.1f,1);
    if (y>q[1]) p->eye[1] = p->at[1]+(y-p->at[1])/part;      /* (the walls take the same part of it) */
}
/* A view measured from one Pokemon: its direction is the source's, its distance and aim follow the body's size unless it
 * looks past the body on purpose (at the sky, at something in the air). */
static MvcPose mvc_single(const MvcScene* s, const MvcKey* k, const f32* hold, const f32* limb_held, const MvcPose* was, f32 lens, int rest)
{
    MvcPose p = {{0}};
    const int who = !s->self && k->who;
    const MvcOne* q = s->a+who;
    const f32* z = mvc_line(s->a,who);
    mvc_went = 0;
    const f32* o = k->flags&MVK_HOME ? (who ? s->amid : q->base) : rest || k->flags&MVK_STILL ? hold : q->foot;
    const f32 left[3] = { z[2], 0, -z[0] };
    const f32 h = q->h*s->grown[who]+.8f*s->rise[who];
    const f32* limb = (rest || k->flags&MVK_STILL) && !(k->flags&MVK_HOME) ? limb_held : q->limb[mvc_point(k->point)];
    const f32 u = k->flags&MVK_LANE ? s->uf : k->flags&MVK_AWAY && mvp.a[0].cm>0 ? mvpose_size(mvp.a+who) : q->unit;
    if (k->flags&MVK_HEAD && mvp.a[0].cm>0) {
        /* What hangs on the lens or over the head has to meet the face: the eyes of Glare and Laser Focus, the flash of Leer,
         * the hand of Crush Grip. From the source's distance then, further off only for one who is taller than its usual
         * metre and a half. */
        const f32 own = mvpose_size(mvp.a+who), high = tanf(lens*.00872664626f)*sqrtf((f32)(k->eye[0]*k->eye[0]+k->eye[1]*k->eye[1]+k->eye[2]*k->eye[2]));
        f32 by = own*gmm_bound(h/(150*own),1,3);
        if (high>=120) by = fmaxf(by,1.06f*limb[1]/high);        /* (its picture reaches from the head down to the feet: so does ours) */
        for (int j=0;j<3;j++) {
            const f32 on = o[j]+limb[j];
            p.eye[j] = on+by*(k->eye[0]*left[j]+k->eye[2]*z[j]+(j==1 ? k->eye[1] : 0));
            p.at[j] = on+by*(k->at[0]*left[j]+k->at[2]*z[j]+(j==1 ? k->at[1] : 0));
        }
        p.lens = lens; p.subject = who;
        return p;
    }
    f32 v[6];
    for (int i=0;i<3;i++) { v[i] = u*k->eye[i]; v[3+i] = u*k->at[i]; }
    /* A place far along the lane is where the move's own sets for that place are; a lens beside it stands as much further off
     * as our lane is longer for these bodies than the script's. */
    if (k->flags&MVK_LANE && !s->self && mvp.a[0].cm>0) {
        const f32 own = mvpose_size(mvp.a+who), far = mvp.giant ? 1880.f : mvp.home, wide = own*gmm_bound(s->gap/fmaxf(1,far*own),1,1.6f);
        const int near = abs(k->eye[2])<=250;
        v[3] = mvpose_near(k->at[0],own); v[5] = mvpose_lane(k->at[2],own,far,s->gap);
        v[0] = near ? own*k->eye[0] : v[3]+wide*(k->eye[0]-k->at[0]);
        v[2] = near ? own*k->eye[2] : v[5]+wide*(k->eye[2]-k->at[2]);
    }
    if (k->flags&MVK_AWAY) { v[1] = mvc_high(s,who,k->flags&MVK_UP,k->eye[1]); v[4] = mvc_high(s,who,k->flags&MVK_UP,k->at[1]); }
    {
        const int foot = mvc_point(k->point)%16==0;       /* (what looks past the body hangs on the floor under it, not on the body) */
        f32 on[3] = { mvc_dot(limb,left), limb[1]-(foot && k->flags&MVK_AWAY ? q->hang : 0), mvc_dot(limb,z) };
        if (k->flags&MVK_LANE && !foot && who) {
            /* what comes flying to the target goes from this point of the user to that of the target: a view far up the lane is as
             * high as it is there */
            const MvcOne* r = s->a;
            on[1] += (r->base[1]+r->limb[mvc_point(k->point)][1]-o[1]-limb[1])*gmm_bound(v[5]/fmaxf(1,s->gap),0,1);
        }
        for (int i=0;i<3;i++) { v[i] += on[i]; v[3+i] += on[i]; }
    }
    if (k->axes!=63) for (int i=0;i<6;i++) if (!(k->axes>>i&1)) {
        const f32* w = i<3 ? was->eye : was->at;
        const f32 g[3] = { w[0]-o[0], w[1]-o[1], w[2]-o[2] };
        v[i] = i%3==0 ? mvc_dot(g,left) : i%3==1 ? g[1] : mvc_dot(g,z);
    }
    for (int j=0;j<3;j++) {
        p.eye[j] = o[j]+v[0]*left[j]+v[2]*z[j]+(j==1 ? v[1] : 0);
        p.at[j] = o[j]+v[3]*left[j]+v[5]*z[j]+(j==1 ? v[4] : 0);
    }
    p.lens = lens; p.subject = who;
    if (k->flags&MVK_AWAY) {
        p.subject = -1;
        /* What the source's wide picture still shows of the body at its side, ours, narrower, shows too. */
        const f32 mid[3] = { q->foot[0], q->foot[1]+.5f*h, q->foot[2] };
        f32 at[2];
        if (!mv.hidden[who] && mvc_spot(&p,mid,at)==2) {
            f32 left = 0;                                    /* (not who leaps onto the wave, mvc_leap: the lens bobbed as it went out at the top and came back) */
            if (!who) mvpose_leap(mvc_tick,&left);
            const f32 part = (1-mvc_soft((fmaxf(fabsf(at[0])/1.7778f,fabsf(at[1]))-.85f)/.3f))*(1-mvc_soft(left));
            MvcBody b[2];
            f32 by[3], front[3];
            memcpy(b[0].foot,q->foot,sizeof b[0].foot);
            b[0].h = h; b[0].r = fminf(q->radius,.6f*h);
            mvc_reach(b,1,&p,by);
            /* (the front of a long one too: three metres before the middle of a Wailord Ancient Power showed nothing but blue) */
            const f32 to[3] = { p.eye[0]-mid[0], 0, p.eye[2]-mid[2] }, ahead = mvc_ahead(who,mid,to,h), longer = mvc_soft((ahead/h-.6f)/.3f);
            if (longer>0) {
                const f32 way = .75f*ahead/fmaxf(1,sqrtf(mvc_dot(to,to)));
                b[1] = b[0]; b[1].h *= .66f; b[1].r *= .66f;
                b[1].foot[0] += way*to[0]; b[1].foot[1] += .17f*h; b[1].foot[2] += way*to[2];
                mvc_reach(b,2,&p,front);
                for (int j=0;j<3;j++) by[j] += longer*(front[j]-by[j]);
            }
            for (int j=0;j<3;j++) { p.eye[j] += part*by[j]; p.at[j] += part*by[j]; }
        }
        return p;
    }
    /* The body itself may leave the place the view hangs on: it has some room, then the picture goes with it. */
    f32 c[3] = { o[0], o[1], o[2] };
    /* A command takes the body's place once, as it begins; after that nothing but its own ease moves the camera, and whoever darts
     * aside, is knocked back or takes off does so in a picture that stands still. It is kept in ours as long as the source's own, wider one
     * holds it, and let go where that one does. */
    f32 held = 0;
    if (rest && mvp.a[0].cm>0 && !mv.hidden[who] && !mvc_darting(who)) {
        const f32 own = mvpose_size(mvp.a+who), mid[3] = { q->foot[0], q->foot[1]+.5f*h, q->foot[2] };
        MvcPose there;
        f32 at[2];
        for (int j=0;j<3;j++) {
            there.eye[j] = o[j]+limb[j]+own*(k->eye[0]*left[j]+k->eye[2]*z[j]+(j==1 ? k->eye[1] : 0));
            there.at[j] = o[j]+limb[j]+own*(k->at[0]*left[j]+k->at[2]*z[j]+(j==1 ? k->at[1] : 0));
        }
        there.lens = k->lens>0 ? k->lens : 35;
        if (mvc_spot(&there,mid,at)) held = 1-mvc_soft((fmaxf(fabsf(at[0])/1.7778f,fabsf(at[1]))-.85f)/.3f);
    }
    if (!rest) {
        const f32* now = s->seen[who];
        const f32 dx = now[0]-c[0], dz = now[2]-c[2], way = sqrtf(dx*dx+dz*dz), slack = .45f*h;
        if (way>slack) { c[0] += dx*(1-slack/way); c[2] += dz*(1-slack/way); }
        const f32 dy = now[1]-c[1];
        c[1] += dy-gmm_bound(dy,-.10f*h,.22f*h);
        for (int j=0;j<3;j++) { p.eye[j] += c[j]-o[j]; p.at[j] += c[j]-o[j]; }
    }
    /* the same frame round a body as mvc_compose's */
    const f32 span = fmaxf(h,fminf(1.45f*h,95*s->uf)), tangent = tanf(gmm_bound(lens,18,74)*.00872664626f);
    f32 back[3];
    f32 depth = mvc_length(p.eye,p.at);
    if (depth<1.e-2f) { for (int j=0;j<3;j++) p.eye[j] += .5f*left[j]+z[j]; depth = mvc_length(p.eye,p.at); }
    for (int j=0;j<3;j++) back[j] = (p.eye[j]-p.at[j])/depth;
    const f32 mid = c[1]+.55f*h, dx = p.at[0]-c[0], dz = p.at[2]-c[2], flat = sqrtf(dx*dx+dz*dz);
    const f32 shift = fminf(.22f*span/fmaxf(.001f,flat),.79f);
    p.at[0] = c[0]+dx*shift; p.at[2] = c[2]+dz*shift;
    const f32 over = .7f*(p.at[1]-mid);
    p.at[1] = mid+gmm_bound(over,-.10f*h,.12f*h);
    const f32 need = fmaxf(.5f*h+fabsf(p.at[1]-mid),.76f*q->radius+shift*flat);
    const f32 near = fmaxf(.92f*span,1.19f*need), far = fmaxf(near*1.1f,fmaxf(1.75f*span,fminf(215*s->uf,2.15f*h)));
    const f32 half = gmm_bound(depth*tangent,near,far);
    f32 d = fmaxf(1.35f*q->radius,half/tangent);
    if (k->flags&MVK_PASS && mvp.a[0].cm>0) {
        /* What flies past the lens must get there: the lens stands among the move's own sets, by their measure, and a body
         * that is too large for its picture there gets a wider one. One that stands beyond the lane's other end has what comes
         * from there before it (the second ball of Techno Blast, the arc of Breaking Swipe): so has ours, with the body as small in
         * it as in the source's and never a narrower lens than that one's, for what crosses close to it. */
        const f32 own = mvpose_size(mvp.a+who), x = mvpose_near(k->eye[0],own), z = mvpose_lane(k->eye[2],own,mvp.giant ? 1880.f : mvp.home,s->gap);
        const f32 there = fmaxf(1.35f*q->radius,sqrtf(x*x+z*z));
        const int beyond = abs(k->eye[2])>440;
        const f32 wide = beyond ? fmaxf(half,fminf(3.2f*h,abs(k->eye[2])*tanf((k->lens>0 ? k->lens : 35)*.00872664626f)/150.f*h)) : half;
        d = there; p.lens = fminf(66,2*atanf(wide/d)/.01745329f);
        if (beyond) p.lens = fmaxf(p.lens,k->lens>0 ? k->lens : 35);
    }
    /* a wide view that looks up has the room above the body, which stands in its lower part (at a turn's end its feet are over the text that lies
     * there: the source's 20 cm above the body are three times the height of a Joltik) */
    p.at[1] = fmaxf(p.at[1],mid+fminf(over,mvfx_about ? fminf(.80f*(half-h),.46f*half-.55f*h) : .80f*(half-h)));
    if (!who) { mvc_past_user(s,k,p.lens,d,back); mvc_clear(s,k,c,&p,&d,back); if (mvc_went) held = 0; }
    for (int j=0;j<3;j++) p.eye[j] = p.at[j]+d*back[j];
    if (held>0) {
        /* (what is lifted leaves something under it, a shell, a ring on the floor: up to its own height the picture opens for both) */
        MvcBody b[2];
        f32 by[3];
        const f32 lift = q->foot[1]-c[1];
        memcpy(b[0].foot,q->foot,sizeof b[0].foot); b[0].h = h; b[0].r = fminf(q->radius,.45f*h);
        b[1] = b[0]; b[1].foot[1] -= gmm_bound(lift,0,h); b[1].h = .02f*h; b[1].r = .2f*h;
        mvc_reach(b,lift>0 ? 2 : 1,&p,by);
        for (int j=0;j<3;j++) { p.eye[j] += held*by[j]; p.at[j] += held*by[j]; }
    }
    if (s->with>0) {
        /* The other one has come here, to strike: it is in the picture too, as far as its size allows. */
        const MvcOne* o = s->a+!who;
        const f32 oh = o->h*s->grown[!who];
        MvcBody b[2];
        f32 by[3];
        memcpy(b[0].foot,c,sizeof c); b[0].h = h; b[0].r = .3f*h;
        memcpy(b[1].foot,s->mate[!who],sizeof b[1].foot); b[1].h = oh; b[1].r = fminf(o->radius,.45f*oh);
        b[1].foot[1] = fmaxf(b[1].foot[1],o->base[1]-.2f*oh);              /* (not after one that goes under the floor) */
        mvc_reach(b,2,&p,by);
        const f32 way = sqrtf(mvc_dot(by,by)), part = s->with*(way>.9f*d ? .9f*d/way : 1);
        for (int j=0;j<3;j++) { p.eye[j] += part*by[j]; p.at[j] += part*by[j]; }
    }
    return p;
}

/* World units to a centimetre of the source's places in the field, for the camera and for the effect sets alike, on all three
 * axes. `lane` is the distance of the two: 440 cm in Sword's battles, 1,880 when the opponent is a giant. `high`: the
 * highest point of the shot, cm. What hangs in the sky (Moonblast's moon at 1,200, Retaliate's star at 1,500) would be over
 * the roof here: such a shot comes down under it as a whole, the camera and what it looks at by the same measure, so that
 * the picture stays the source's. */
f32 colo_move_field_unit(f32 lane, int giant, f32 high)
{
    f32 u = lane/(giant ? 1880.f : 440.f), room, top;
    if (high>1000) {
        gmm_fit_room(gmm_room(),&room,&top);
        u = fminf(u,.9f*fmaxf(top,15)/high);
    }
    return u;
}
/* How far the field's middle lies from halfway between the two, toward the user, as a share of their distance: before a giant
 * Sword's own table of homes has 220 cm from it to the user and 1,660 to the giant (host/move_motion.inc has the same). */
static f32 mvc_nearer(int giant) { return giant ? .5f-220.f/1880.f : 0; }
/* Two against two: a view of a whole side, or of the field (c51), from the script's side, with everybody who stands there and is
 * seen in the picture. of: the user's side (0), the target's (1), the field (2). */
static int mvc_side(const MvcScene* s, const MvcKey* k, int of, f32 lens, MvcPose* p)
{
    MvcBody b[5];
    int n = 0;
    const f32* z = s->a[0].z;
    const f32 on = of ? -1.f : 1.f, left[3] = { on*z[2], 0, -on*z[0] };
    if (of!=1 && (!of || !mv.hidden[0])) {
        for (int j=0;j<3;j++) b[0].foot[j] = s->a[0].base[j];
        b[0].h = s->a[0].h*s->grown[0]; b[0].r = s->a[0].radius; n = 1;
    }
    if (of!=1 && s->pals) b[n++] = s->pal;
    for (int i=0;of && i<s->n;i++) if (i || of==1 || s->self || !mv.hidden[1]) b[n++] = s->far[i];
    if (n<2) return 0;
    f32 back[3], d = 0;
    for (int j=0;j<3;j++) {
        back[j] = (k->eye[0]-k->at[0])*left[j]+on*(k->eye[2]-k->at[2])*z[j]+(j==1 ? k->eye[1]-k->at[1] : 0);
        d += back[j]*back[j];
    }
    d = sqrtf(d);
    if (d<1) return 0;
    for (int j=0;j<3;j++) back[j] /= d;
    /* as large as the script has one of 1.5 m there, at most */
    const f32 most = gmm_bound(1.3f*75/(d*tanf(lens*.00872664626f)),.30f,.62f);
    for (int i=0;i<n;i++) {        /* (a very small one with the room that a move takes about it, or it is cut by the picture's edge) */
        b[i].most = most; b[i].h = fmaxf(b[i].h,90*s->uf); b[i].r = fmaxf(b[i].r,60*s->uf);
    }
    mvc_fit(b,n,back,lens,p);
    p->subject = -1;
    return 1;
}
/* which of them this command shows so; -1: none */
static int mvc_side_of(const MvcScene* s, u32 move, const MvcKey* k)
{
    if (!mvd.on || !s->two || k->kind!=MVK_BODY || !(k->flags&MVK_HOME)) return -1;
    for (u32 i=0;i<sizeof mvd_sides/sizeof *mvd_sides;i++)
        if (mvd_sides[i].move==move && mvd_sides[i].from==k->from) return mvd_sides[i].group;
    return mvd.wide ? k->who!=0 : -1;
}
/* Both whole at the edges of a view of the field: what a wing or a tail has outside, the picture gives on the other side, where
 * there is room (Court Change with a wide user), and only what is missing then makes it wider. `part`: how much of that. */
static void mvc_edges(const MvcScene* s, MvcPose* p, f32 part)
{
    const f32 t = tanf(p->lens*.00872664626f);
    f32 low = 9, high = -9;
    for (int w=0;w<(s->self ? 1 : 2);w++) {
        const MvcOne* q = s->a+w;
        f32 at[2];
        for (int i=0;i<3 && !mv.hidden[w];i++) {
            /* its feet, its middle and its head; its near side is the larger one */
            const f32 up = i==2, on[3] = { q->foot[0]+up*q->limb[6][0], q->foot[1]+.475f*i*q->h, q->foot[2]+up*q->limb[6][2] };
            f32 r = (i==1 ? 1.2f : .6f)*fminf(q->radius,q->h);
            if (!mvc_spot(p,on,at) || fabsf(at[1])>1 || fabsf(at[0])>1.7f) continue;
            r /= t*fmaxf(1,mvc_length(p->eye,on)-r);
            low = fminf(low,at[0]-r); high = fmaxf(high,at[0]+r);
        }
    }
    if (high<low || (high<=1.27f && low>=-1.27f)) return;
    const f32 pan = part*gmm_bound(high-low>2.54f ? .5f*(high+low) : high>1.27f ? high-1.27f : low+1.27f,-.35f,.35f);
    if (high-low>2.54f) p->lens = atanf(t*(1+part*(fminf(1.2f,(high-low)/2.54f)-1)))/.00872664626f;
    const f32 look[2] = { p->at[0]-p->eye[0], p->at[2]-p->eye[2] }, flat = fmaxf(1.e-3f,sqrtf(look[0]*look[0]+look[1]*look[1]));
    const f32 aside = pan*t*mvc_length(p->eye,p->at)/flat;
    p->at[0] -= aside*look[1]; p->at[2] += aside*look[0];
}
/* A view of the field's middle, or of what hangs in the air above it (the cups of Switcheroo, the ball of Mind Blown). In a move on the user's own partner, a giant or not, the effects stand
 * halfway between the two and go by the user's measure (host/move_motion.inc); the lens has the same middle and measure then, not those of a giant opponent (COLO_MOVES_FX_GIANTS=0: as before). */
static MvcPose mvc_middle(const MvcScene* s, const MvcKey* k, f32 lens)
{
    MvcPose p = {{0}};
    const f32* z = s->a[0].z;
    const int beside = mvp.giant && MVP_BESIDE && !dmh_off("COLO_MOVES_FX_GIANTS"), giant = mvp.giant && !beside;
    const f32 left[3] = { z[2], 0, -z[0] }, u = beside ? mvp.body : colo_move_field_unit(s->gap,giant,fmaxf(k->eye[1],k->at[1]));
    for (int j=0;j<3;j++) {
        const f32 o = j==1 ? s->floor : (mvd.on && (mvd.wide || s->self) ? mvp.mid[j] : .5f*(s->a[0].base[j]+(s->self ? s->far[0].foot[j] : s->a[1].base[j])))-mvc_nearer(giant)*s->gap*z[j];
        p.eye[j] = o+u*(k->eye[0]*left[j]+k->eye[2]*z[j]+(j==1 ? k->eye[1] : 0));
        p.at[j] = o+u*(k->at[0]*left[j]+k->at[2]*z[j]+(j==1 ? k->at[1] : 0));
    }
    /* The source's wider picture has the two at its left and right edge: ours, narrower, goes as wide as it takes for them. */
    f32 t = tanf(lens*.00872664626f);
    const f32 most = 2.5f*t;
    for (int w=0;w<(s->self ? 1 : 2);w++) {
        const MvcOne* q = s->a+w;
        const f32 mid[3] = { q->foot[0], q->foot[1]+fminf(.5f*q->h,.06f*s->gap), q->foot[2] };
        f32 at[2], out = 0;
        p.lens = lens;
        if (mv.hidden[w] || !mvc_spot(&p,mid,at) || fabsf(at[1])>1) continue;
        for (int i=0;i<3;i++) {
            /* its feet, its middle and its head, which is nearer to a lens that looks down */
            const f32 up = i==2, on[3] = { q->foot[0]+up*q->limb[6][0], q->foot[1]+.475f*i*q->h, q->foot[2]+up*q->limb[6][2] };
            const f32 r = (i==1 ? .8f : .5f)*fminf(q->radius,.6f*q->h);
            if (mvc_spot(&p,on,at)) out = fmaxf(out,fabsf(at[0])+r/fmaxf(1,mvc_length(p.eye,on)*tanf(lens*.00872664626f)));
        }
        const f32 wide = tanf(lens*.00872664626f)*out/1.22f;
        t = fmaxf(t,fminf(wide,most));
    }
    p.lens = atanf(t)/.00872664626f; p.subject = -1;
    if (!mvd.on) mvc_edges(s,&p,1);
    return p;
}

static MvcPose mvc_shifted(const MvcScene* s, const MvcKey* k, const MvcPose* was, f32 lens)
{
    MvcPose p = *was;
    const f32* z = s->a[0].z;
    const f32 left[3] = { z[2], 0, -z[0] }, u = s->a[p.subject==1].unit;
    /* what lifts eye and aim alike goes up with somebody, by the same measure */
    const f32 lift = k->eye[1]>0 && k->at[1]>0 ? fminf(k->eye[1],k->at[1]) : k->eye[1]<0 && k->at[1]<0 ? fmaxf(k->eye[1],k->at[1]) : 0;
    for (int j=0;j<3;j++) {
        p.eye[j] += u*(k->eye[0]*left[j]+k->eye[2]*z[j]+(j==1 ? k->eye[1]-lift : 0))+(j==1 ? s->up*lift : 0);
        p.at[j] += u*(k->at[0]*left[j]+k->at[2]*z[j]+(j==1 ? k->at[1]-lift : 0))+(j==1 ? s->up*lift : 0);
    }
    p.lens = lens;
    return p;
}

/* From one view to the next: the aim travels straight, the eye swings round it. Where the source glides from one Pokemon
 * to the other in its short lane, ours would cross empty floor: whoever the two views show stays in the picture. */
static void mvc_swing(const MvcScene* s, const MvcPose* a, const MvcPose* b, f32 t, MvcPose* out)
{
    if (t<=0) { *out = *a; return; }
    if (t>=1) { *out = *b; return; }
    const f32 da = fmaxf(.5f,mvc_length(a->eye,a->at)), db = fmaxf(.5f,mvc_length(b->eye,b->at));
    f32 ya = atan2f(a->eye[0]-a->at[0],a->eye[2]-a->at[2]), yb = atan2f(b->eye[0]-b->at[0],b->eye[2]-b->at[2]);
    const f32 pa = asinf(gmm_bound((a->eye[1]-a->at[1])/da,-1,1)), pb = asinf(gmm_bound((b->eye[1]-b->at[1])/db,-1,1));
    f32 turn = yb-ya;
    while (turn>3.14159265f) turn -= 6.2831853f;
    while (turn<-3.14159265f) turn += 6.2831853f;
    /* Between a view of one and the view of both a long way round is gone close to that one: from the side of the lane the
     * two are too far apart for one picture. */
    const f32 round = .55f*gmm_bound((57.29578f*fabsf(turn)-40)/80,0,1);
    const f32 yaw = ya+turn*t, pitch = pa+(pb-pa)*t;
    if (a->subject>=0 && b->subject==-2) t = mvc_soft((t-round)/(1-round))*round+t*(1-round);
    else if (a->subject==-2 && b->subject>=0) t = mvc_soft(t/(1-round))*round+t*(1-round);
    const f32 d = expf(logf(da)+(logf(db)-logf(da))*t);
    for (int j=0;j<3;j++) out->at[j] = a->at[j]+(b->at[j]-a->at[j])*t;
    out->lens = a->lens+(b->lens-a->lens)*t;
    out->eye[0] = out->at[0]+d*cosf(pitch)*sinf(yaw);
    out->eye[1] = out->at[1]+d*sinf(pitch);
    out->eye[2] = out->at[2]+d*cosf(pitch)*cosf(yaw);
    out->subject = a->subject==b->subject ? a->subject : t<.5f ? a->subject : b->subject;
    out->by = t<.5f ? a->by : b->by;
    if (a->subject==b->subject || a->subject==-1 || b->subject==-1 || !s->n) return;
    /* The two bodies as the ends of what must be seen: a view of one is both ends on that one. */
    MvcBody body[2], end[2];
    for (int i=0;i<2;i++) {
        if (i && s->self) { body[1] = s->far[0]; }
        else {
            for (int j=0;j<3;j++) body[i].foot[j] = s->a[i].stand[j];
            body[i].foot[1] = s->a[i].base[1];             /* (as the view of both takes them: a leap counts, a flight does not) */
            body[i].h = 1.1f*s->a[i].h+s->rise[i]+s->leap[i];      /* (ears and crests stand out above the joints) */
            body[i].r = s->a[i].radius;
        }
        body[i].r = fminf(body[i].r,.75f*body[i].h);
    }
    const int from = a->subject==-2 && a->by ? a->by-1 : a->subject, to = b->subject==-2 && b->by ? b->by-1 : b->subject;   /* (close to a small one: a view of that one) */
    f32 w[2];                                            /* where each end is: 0 the user, 1 the other */
    if (from==to) w[0] = w[1] = from;
    else if (from==-2) { w[0] = to*mvc_soft(t); w[1] = to+(1-to)*(1-mvc_soft(t)); }
    else if (to==-2) { w[0] = from*(1-mvc_soft(t)); w[1] = from+(1-from)*mvc_soft(t); }
    else { const f32 lead = mvc_soft(2*t), rear = mvc_soft(2*t-1); w[from] = from+(to-from)*rear; w[to] = from+(to-from)*lead; }
    /* a view of one may cut the tips of its wings, a view of both does not */
    const f32 whole = from==-2 ? 1-t : to==-2 ? t : 4*t*(1-t);
    for (int i=0;i<2;i++) {
        for (int j=0;j<3;j++) end[i].foot[j] = body[0].foot[j]+(body[1].foot[j]-body[0].foot[j])*w[i];
        end[i].h = body[0].h+(body[1].h-body[0].h)*w[i];
        end[i].r = body[0].r+(body[1].r-body[0].r)*w[i];
        end[i].r = .3f*end[i].h+whole*fmaxf(0,end[i].r-.3f*end[i].h);
    }
    f32 by[3], first[3], last[3];
    mvc_reach(end,2,out,by);
    for (int i=0;i<2;i++) { end[i] = body[from==-2 ? i : from]; if (from!=-2) end[i].r = .3f*end[i].h; }
    mvc_reach(end,2,a,first);
    for (int i=0;i<2;i++) { end[i] = body[to==-2 ? i : to]; if (to!=-2) end[i].r = .3f*end[i].h; }
    mvc_reach(end,2,b,last);
    for (int j=0;j<3;j++) {
        const f32 d_ = by[j]-first[j]*(1-t)-last[j]*t;
        out->eye[j] += d_; out->at[j] += d_;
    }
    out->subject = -2; out->by = 0;
}
/* the part of the picture's height a body of height h has there; 0 behind the camera */
static f32 mvc_tall(const MvcPose* p, const f32* mid, f32 h)
{
    f32 x[3], y[3], z[3];
    mvc_axes(p,x,y,z);
    const f32 v[3] = { mid[0]-p->eye[0], mid[1]-p->eye[1], mid[2]-p->eye[2] }, deep = -mvc_dot(v,z);
    return deep<.5f ? 0 : h/(2*tanf(p->lens*.00872664626f)*deep);
}
/* how far the picture turns and slides between two views, in degrees */
static f32 mvc_apart(const MvcPose* a, const MvcPose* b)
{
    const f32 da = fmaxf(.5f,mvc_length(a->eye,a->at)), db = fmaxf(.5f,mvc_length(b->eye,b->at));
    f32 c = 0;
    for (int j=0;j<3;j++) c += (a->eye[j]-a->at[j])*(b->eye[j]-b->at[j])/(da*db);
    return 57.29578f*(acosf(gmm_bound(c,-1,1))+.5f*mvc_length(a->at,b->at)/fmaxf(da,db));
}
/* A ride beside something that flies or rolls along the lane: the part t of the way from one of the script's places to the
 * next, as far on in ours as what is put at such a place is (the script's lane is not ours by one measure throughout);
 * later on it runs ahead to the view it ends with, whose Pokemon is to be there when it is struck. */
static f32 mvc_ride(const MvcScene* s, const MvcKey* a, const MvcKey* b, f32 t)
{
    if (s->self || !(mvp.a[0].cm>0) || a->kind!=MVK_BODY || b->kind!=MVK_BODY || a->who!=b->who) return t;
    const f32 own = mvpose_size(mvp.a+b->who), far = mvp.giant ? 1880.f : mvp.home;
    const f32 from = mvpose_lane(a->at[2],own,far,s->gap), to = mvpose_lane(b->at[2],own,far,s->gap);
    if (fabsf(to-from)<.2f*s->gap) return t;
    const f32 on = gmm_bound((mvpose_lane(a->at[2]+(b->at[2]-a->at[2])*t,own,far,s->gap)-from)/(to-from),0,1);
    return on+(t-on)*mvc_soft((t-.3f)/.4f);
}
/* On such a ride, or any glide from something in the lane to a view of whom it strikes, that one comes into our picture when it
 * comes into the source's own, which is wider. way: how far the glide is; lens: the source's. */
static void mvc_enters(const MvcScene* s, const MvcKey* a, const MvcKey* b, f32 way, f32 lens, MvcPose* p)
{
    if (s->self || !(mvp.a[0].cm>0) || a->kind!=MVK_BODY || b->kind!=MVK_BODY || a->who!=b->who || !(a->flags&MVK_AWAY) || b->flags&MVK_AWAY || mv.hidden[b->who]) return;
    static const f32 there[3] = { 0,0,0 };
    MvcPose q;
    f32 at[2], by[3];
    for (int j=0;j<3;j++) { q.eye[j] = a->eye[j]+(b->eye[j]-a->eye[j])*way; q.at[j] = a->at[j]+(b->at[j]-a->at[j])*way; }
    q.lens = lens>0 ? lens : 35;
    if (!mvc_spot(&q,there,at)) return;
    const f32 part = 1-mvc_soft((fmaxf(fabsf(at[0])/1.7778f,fabsf(at[1]))-.80f)/.35f);
    if (part<=0) return;
    /* (sideways: that is where ours is the narrower one) */
    MvcBody one;
    const MvcOne* o = s->a+b->who;
    f32 x[3], y[3], z[3];
    for (int j=0;j<3;j++) one.foot[j] = o->foot[j]+(j==1 ? .5f*o->h : 0);
    one.h = .02f*o->h; one.r = fminf(o->radius,.45f*o->h); one.most = 0;
    mvc_reach(&one,1,p,by);
    mvc_axes(p,x,y,z);
    const f32 aside = part*mvc_dot(by,x);
    for (int j=0;j<3;j++) { p->eye[j] += aside*x[j]; p->at[j] += aside*x[j]; }
}
/* Whether the step between two poses of a glide from a to b is one the eye cannot follow: faster than `most` degrees, or with a
 * body rushing across the picture, or past one within its reach. */
static int mvc_jumps(const MvcScene* s, const MvcPose* a, const MvcPose* b, const MvcPose* was, const MvcPose* at, f32 t, f32 most)
{
    if (mvc_apart(was,at)>most) return 1;
    for (int w=0;w<(s->self ? 1 : 2);w++) {
        /* (whoever is out of sight is expected back at its place in a view of both) */
        const MvcOne* q = s->a+w;
        const f32* foot = mv.hidden[w] ? q->stand : q->foot;
        const f32 mid[3] = { foot[0], foot[1]+.5f*q->h, foot[2] };
        f32 one[2], two[2];
        if (mv.hidden[w] && b->subject!=-2) continue;
        const int before = mvc_spot(was,mid,one), after = mvc_spot(at,mid,two);
        if (before==2 || after==2) {
            if (!before || !after) return 1;
            const f32 dx = one[0]-two[0], dy = one[1]-two[1];
            if (dx*dx+dy*dy>.32f*.32f) return 1;
        }
        {
            /* or larger on the way than at either end: the camera brushes past it */
            const f32 size[3] = { mvc_tall(a,mid,q->h), mvc_tall(at,mid,q->h), mvc_tall(b,mid,q->h) };
            if (after==2 && size[1]>fmaxf(1.1f,1.35f*fmaxf(size[0],size[2]))) return 1;
        }
        if (t<.12f || t>.88f || at->eye[1]>foot[1]+1.15f*q->h) continue;
        const f32 reach = .8f*(fmaxf(fminf(q->radius,.9f*q->h),.42f*q->h)+22*s->uf);
        const f32 dx = at->eye[0]-foot[0], dz = at->eye[2]-foot[2];
        const f32 ax = a->eye[0]-foot[0], az = a->eye[2]-foot[2], bx = b->eye[0]-foot[0], bz = b->eye[2]-foot[2];
        if (dx*dx+dz*dz<reach*reach && ax*ax+az*az>reach*reach && bx*bx+bz*bz>reach*reach) return 1;
    }
    return 0;
}
/* that view as the walls leave it: the way between two such views stays inside the hall */
static void mvc_in_walls(const MvcScene* s, MvcPose* p)
{
    f32 room, top, q[3];
    mvc_fit_room(1,&room,&top);
    const f32 before = mvc_length(p->eye,p->at);
    mvc_walled(p->at,p->eye,.999f*fmaxf(room,20),s->floor+2.6f,s->floor+fmaxf(top,15),q);
    p->lens = fminf(80,114.59156f*atanf(tanf(p->lens*.00872664626f)*fmaxf(1,before/fmaxf(1,mvc_length(q,p->at)))));
    memcpy(p->eye,q,sizeof q);
}
/* where the walls and the bodies of the two leave a lens, and how wide (as mvc_settled) */
static f32 mvc_stands(const MvcScene* s, const MvcPose* p, f32 out[3])
{
    f32 room, top;
    mvc_fit_room(1,&room,&top);
    room = fmaxf(room,20);
    mvc_walled(p->at,p->eye,room,s->floor+2.6f,s->floor+fmaxf(top,15),out);
    for (int i=0;i<(s->self ? 1 : 2);i++) {
        const MvcOne* q = s->a+i;
        const f32 x = out[0]-q->foot[0], z = out[2]-q->foot[2], len = fmaxf(.001f,hypotf(x,z)), reach = fmaxf(q->radius,.45f*q->h)+20*s->uf;
        if (mv.hidden[i] || len>=reach || out[1]-q->foot[1]>1.1f*q->h) continue;
        const f32 far = hypotf(q->foot[0],q->foot[2]), k = 1-fminf(reach,far+room)/fmaxf(.01f,far);
        const int in = mvc_within(q->foot[0]+x*reach/len,q->foot[2]+z*reach/len,room);
        f32 to[2];
        if (!in && mvc_beside_him(q->foot,x/len,z/len,reach,room,0,to,NULL,NULL,NULL)) { out[0] = to[0]; out[2] = to[1]; continue; }
        out[0] = in ? q->foot[0]+x*reach/len : k*q->foot[0]; out[2] = in ? q->foot[2]+z*reach/len : k*q->foot[2];
    }
    return fminf(80,114.59156f*atanf(tanf(p->lens*.00872664626f)*fmaxf(1,mvc_length(p->eye,p->at)/fmaxf(1,mvc_length(out,p->at)))));
}
/* The way to or from a view beside what is round the user (mvc_clear), where the walls leave the other end of it before him: they would take
 * the lens from the one side of him to the other between two ticks. Or where it swings out through a wall: one would see that wall, or nothing. */
static int mvc_breaks(const MvcScene* s, MvcPose a, MvcPose b, const MvcKey* k)
{
    const int n = k->to-k->from;
    const f32 most = .8f*(fmaxf(s->a->radius,.45f*s->a->h)+20*s->uf);
    MvcPose at, was;
    f32 now[3], then[3];
    int wide = 0;
    mvc_in_walls(s,&a); mvc_in_walls(s,&b);
    was = a;
    for (int i=0;i<=n;i++) {
        mvc_swing(s,&a,&b,dmh_ease(k->ease,(f32)i/n),&at);
        const f32 own = i ? mvc_length(at.eye,was.eye) : 0;
        was = at;
        mvc_above(s,k->from+i,&at);
        wide += mvc_stands(s,&at,now)>fmaxf(a.lens,b.lens)+12 || mvc_length(now,at.at)<.8f*mvc_length(at.eye,at.at);
        if ((i && mvc_length(now,then)>most+2.5f*own) || wide>3) return 1;
        memcpy(then,now,sizeof then);
    }
    return 0;
}
/* Whether the glide between two views is one the eye can follow here: the source's lane is short, its bodies are of its own
 * choosing. If not it is a cut. */
static int mvc_leaps(const MvcScene* s, const MvcPose* a, const MvcPose* b, const MvcKey* k, const MvcKey* ride)
{
    const int n = k->to-k->from;
    const f32 most = ride ? 15.f : k->from<=4 ? 6.f : 9.f;             /* (a ride beside something that flies along the lane) */
    MvcPose was = *a, at;
    for (int i=1;i<=n;i++) {
        const f32 way = dmh_ease(k->ease,(f32)i/n), t = ride ? mvc_ride(s,ride,k,way) : way;
        mvc_swing(s,a,b,t,&at);
        if (mvc_jumps(s,a,b,&was,&at,t,most)) return 1;
        was = at;
    }
    return 0;
}

/* A move that Sword shows from the battle's view from its first tick to its last. (COLO_MOVES_FX_BATTLEVIEW=0: these play
 * the baked track again, a close-up of the user, then the target.) */
static int mvc_battle(u32 move)
{
    for (u32 i=0;i<sizeof mvc_battles/sizeof *mvc_battles;i++) if (mvc_battles[i]==move) return 1;
    return 0;
}
/* What happens at the end of a turn is about one of them (host/moves_classic.inc: the user is the trapper, or the one that Leech Seed feeds; the
 * target is the one it hurts), and it is his bar that falls and his name in the text. Three of Sword's scripts name no view there: in their lane of
 * 440 cm the battle's own has him large enough. Ours looked at him past the other one, who does nothing then, stood large in the middle with his back to us
 * and had the hurt one's bar on his head; the hurt one was small at the edge, or behind the bar. So the picture is his, from the front, with two on the
 * field as with four (the shots are in xd_move_doubles_cam.inc). COLO_TURN_VIEWS=0: as before */
static int mvc_turn_view(u32 move)
{
    return (move==50020 || move==50035 || move==50073 || move==50174 || move==50328 || move==50765 || move==50770 || move==50773) && !dmh_off("COLO_TURN_VIEWS");
}
static const MvcPlay* mvc_play_of(u32 move, int two)
{
    const MvcPlay* one = NULL;
    if (mvc_battle(move) && dmh_off("COLO_MOVES_FX_BATTLEVIEW")) return NULL;
    const int own = mvc_turn_view(move) || move==20712,                  /* (Spectral Thief's theft, mvfx_scene) */
              old = move!=50020 && move!=50035 && move!=50174 && move!=50328;
    for (u32 i=0;(own || (two && old)) && i<sizeof mvd_plays/sizeof *mvd_plays;i++) if (mvd_plays[i].move==move) return mvd_plays+i;
    for (u32 i=0;i<sizeof mvc_plays/sizeof *mvc_plays;i++) {
        if (mvc_plays[i].move!=move) continue;
        if (mvc_plays[i].two==two) return mvc_plays+i;
        if (!mvc_plays[i].two) one = mvc_plays+i;
    }
    return one;
}
/* the picture's roll at a tick, degrees (c58) */
static f32 mvc_turned(u32 move, int f)
{
    f32 r = 0;
    for (u32 i=0;i<sizeof mvc_turns/sizeof *mvc_turns;i++) {
        const MvcTurn* q = mvc_turns+i;
        if (q->move!=move || q->from>f) continue;
        r += (q->turn-r)*(q->to>q->from ? dmh_ease(q->ease,(f32)(f-q->from)/(q->to-q->from)) : 1.f);
    }
    return r;
}

/* Two against two: how much of these views has somebody in front of its subject, or the lens in somebody. */
static f32 mvc_past(const MvcPose* p, const MvcActor* q, const f32* foot, f32 h, f32 radius, f32 uf, f32 tangent);
static f32 mvc_beset(const MvcState* state, const MvcScene* s, const MvcPlay* play, const MvcKey* k, int count)
{
    MvcPose now = mvc_pair(s,NULL,0,play);
    f32 lens = 0, sum = 0;
    mvc_nth = -1;
    for (int i=0;i<count;i++) {
        const int who = !s->self && k[i].who, of = mvc_side_of(s,play->move,k+i);
        const MvcOne* q = s->a+who;
        MvcPose next;
        f32 most = 0;
        if (k[i].lens>0) lens = k[i].lens;
        else if (k[i].kind==MVK_BOTH && !k[i].eye[2]) lens = 0;
        if (of<0 || !mvc_side(s,k+i,of,lens>0 ? lens : 30.f,&next))
            next = k[i].kind==MVK_BOTH ? mvc_pair(s,k+i,k[i].from,play) :
                   k[i].kind==MVK_SHIFT ? mvc_shifted(s,k+i,&now,lens>0 ? lens : now.lens) :
                   k[i].kind==MVK_PLACE ? mvc_middle(s,k+i,lens>0 ? lens : 30.f) :
                   mvc_single(s,k+i,q->foot,q->limb[mvc_point(k[i].point)],&now,lens>0 ? lens : 36.f,0);
        for (int t=k[i].to>k[i].from ? 0 : 4;t<=4;t++) {
            MvcPose p = next;
            if (t<4) mvc_swing(s,&now,&next,.25f*t,&p);
            for (int j=0;j<state->others;j++) {
                const f32 *foot = state->other[j].foot, h = state->other[j].h, r = fmaxf(state->other[j].r,.42f*h)+22*s->uf;
                const f32 x = foot[0]-s->a[1].base[0], z = foot[2]-s->a[1].base[2], dx = p.eye[0]-foot[0], dz = p.eye[2]-foot[2];
                if ((!s->self && x*x+z*z<1) || !mvd_seen(state->other[j].seq,k[i].from+1)) continue;
                if (p.eye[1]<foot[1]+1.1f*h) most = fmaxf(most,gmm_bound((1.46f-sqrtf(dx*dx+dz*dz)/r)/.46f,0,1));
                if (p.subject!=0 && p.subject!=1) continue;
                MvcActor a = {{0}};
                a.h = s->a[p.subject].h; a.radius = s->a[p.subject].radius;
                most = fmaxf(most,mvc_past(&p,&a,foot,h,state->other[j].r,s->uf,tanf(p.lens*.00872664626f)));
            }
        }
        sum += most;
        now = next;
    }
    return sum;
}
static MvcScene mvc_now;                                 /* the last one that was played, and of which move (colo_move_lens) */
static u32 mvc_now_of;
/* A view up into the sky over one of them (Eternabeam's storm) whose lens stands outside the walls: mvc_settle would draw it in along its line of
 * sight, which is upwards here. In a narrow hall it hung high under the storm with its aim on the wall, less than an arm's length before it, and
 * jumped from tick to tick between that picture and its substitute. What is up there hangs from the lens (colo_move_lens_sky), so the view comes
 * in as it is, eye and aim by the same way, while the aim goes up; and to the open side of a body, not into it. */
static void mvc_under(const MvcScene* s, const MvcKey* k, MvcPose* p)
{
    if (k->kind!=MVK_BODY || k->at[1]<1000 || k->eye[2]<=k->at[2] || s->self) return;
    const f32 most = .97f*s->room, out = hypotf(p->eye[0],p->eye[2]), up = gmm_bound((p->at[1]-p->eye[1]-20)/50,0,1);
    if (out<=most || !(up>0)) return;
    f32 x = p->eye[0]*most/out, z = p->eye[2]*most/out;
    for (int w=1;w>=0;w--) {
        const MvcOne *q = s->a+w, *o = s->a+1-w;
        const f32 dx = x-q->foot[0], dz = z-q->foot[2], reach = fmaxf(q->radius,.45f*q->h)+22*s->uf;
        if (dx*dx+dz*dz>=reach*reach) continue;
        const f32 ox = o->foot[0]-q->foot[0], oz = o->foot[2]-q->foot[2], far_ = fmaxf(1,hypotf(ox,oz));
        x = q->foot[0]+ox*reach/far_; z = q->foot[2]+oz*reach/far_;
        break;
    }
    const f32 mx = up*(x-p->eye[0]), mz = up*(z-p->eye[2]);
    p->eye[0] += mx; p->at[0] += mx; p->eye[2] += mz; p->at[2] += mz;
}
/* Surf, Muddy Water: at the top of the leap, three metres up, the script's own lens loses its rider (of a body of a metre and a half less than half
 * is in its picture from tick 58 to 80, from 67 to 72 nothing). Ours looks up after it as far as its head needs, eleven degrees at the most, and comes
 * down with it: the wave keeps the lower part of the picture, and before and after the leap nothing is different.
 * And its first aim is a place two metres before the lens: in a small hall, where the walls draw the lens in towards its aim, that made a picture of
 * eighty degrees. It aims the same way, but as far as the rider is, and is drawn in level: down along its line of sight it went under the water. */
static void mvc_leap(const MvcScene* s, const MvcKey* k, int f, MvcPose* p)
{
    if (s->self || k->kind!=MVK_BODY || k->who || !mvpose_rides(0)) return;
    const MvcOne* q = s->a;
    f32 dx = p->at[0]-p->eye[0], dz = p->at[2]-p->eye[2], flat = sqrtf(dx*dx+dz*dz), left;
    if (flat<.01f) return;
    const f32 home = ((q->base[0]-p->eye[0])*dx+(q->base[2]-p->eye[2])*dz)/(flat*flat), high = mvpose_leap(f,&left), part = mv.hidden[0] ? 0 : high;
    if (home>1) {
        for (int j=0;j<3;j++) p->at[j] = p->eye[j]+home*(p->at[j]-p->eye[j]);
        dx *= home; dz *= home; flat *= home;
    }
    const f32 walls = .97f*s->room, out = p->eye[0]*p->eye[0]+p->eye[2]*p->eye[2]-walls*walls, by = (p->eye[0]*dx+p->eye[2]*dz)/flat;
    if (out>0 && by<0 && by*by>out) {
        const f32 in = -by-sqrtf(by*by-out), t = 1-in/flat;                 /* (so far on it is inside) */
        if (t>.3f) {
            p->eye[0] += dx*in/flat; p->eye[2] += dz*in/flat; p->at[1] = p->eye[1]+t*(p->at[1]-p->eye[1]);
            p->lens = 114.59156f*atanf(tanf(p->lens*.00872664626f)/t);
            dx *= t; dz *= t; flat *= t;
        }
    }
    if (!(part>0) || flat<1) return;
    const f32 far_ = ((q->foot[0]-p->eye[0])*dx+(q->foot[2]-p->eye[2])*dz)/flat, soft = .05f, most = .19f;
    if (far_<1) return;
    const f32 look = atan2f(p->at[1]-p->eye[1],flat), head = q->foot[1]+q->h*gmm_bound(mvp.a[0].scale[1],.3f,1.8f);
    f32 up = atan2f(head-p->eye[1],far_)-look-.84f*p->lens*.00872664626f;
    up = up<=-soft ? 0 : up>=soft ? up : (up+soft)*(up+soft)/(4*soft);
    const f32 full = up/most;
    up /= sqrtf(sqrtf(1+full*full*full*full));
    p->at[1] = p->eye[1]+flat*tanf(look+part*part*(3-2*part)*up);
}
/* until when the view of a command is there: the next one's glide is half way */
static int mvc_holds(const MvcKey* k, int i, int count) { return i+1>=count ? MVP_PAST : k[i+1].to>k[i+1].from ? (k[i+1].from+k[i+1].to)/2 : k[i+1].from; }
/* The pose of a move that plays by its own commands; 0: it has none here. Of each command only two things are kept: where
 * its subject stood as it began, and whether it is a glide or a cut. The rest is taken with the bodies where they are now. */
static int mvc_played(MvcState* state, const MvcScene* s, const MvcPlay* play, int f, MvcPose* p)
{
    mvc_outside = 0; mvc_on = -1;
    if (!play || !s->n) return 0;
    mvc_now = *s; mvc_now_of = mv.started; mvc_tick = f;
    if (s->self && mvc_battle(play->move)) return 0;       /* on itself nothing happens between the two: its close-up stays */
    const MvcKey* k = (play->two==2 ? mvd_shots : mvc_keys)+play->first;
    const int count = play->count<MVC_HELD ? play->count : MVC_HELD;
    mvc_aside = 0;
    for (int i=0;i<count && mvd.aside;i++) if (k[i].kind==MVK_BODY && !k[i].who) { mvc_aside = k[i].eye[2]>k[i].at[2]; break; }
    /* Two against two: the script's camera passes a body on one side, whoever stands there, and partners stand further apart here
     * than its own three metres. Who would be in its way there and not on the other side has it go past on that one. */
    if (mvd.on && (!state->held || state->flip)) {
        static MvcKey turned[MVC_HELD];
        for (int i=0;i<count;i++) {
            turned[i] = k[i];
            if (k[i].kind==MVK_BOTH && k[i].flags&MVK_HOME) continue;      /* (a room has its walls on one side) */
            turned[i].eye[0] = -k[i].eye[0]; turned[i].at[0] = -k[i].at[0];
        }
        if (!state->held) {
            mvd.cut = mvd.there = 0;                           /* (told again as the move goes on, after its dry run too) */
            const f32 as = mvc_beset(state,s,play,k,count), other = as>.08f ? mvc_beset(state,s,play,turned,count) : as;
            state->flip = mvd_veil.n ? mvd_veil.flip : other<.6f*as;       /* (as the dry run had it: whom that found in the way is out of the way now) */
            mvd_veil.flip = state->flip;
            if (as>.08f && mvfx_log()) colo_log("moves doubles: move-%u somebody in the camera's way: %.2f, on the other side %.2f\n",mv.nat,(double)as,(double)other);
        }
        if (state->flip) k = turned;
    }
    MvcPose now = mvc_pair(s,NULL,f,play);
    f32 lens = 0;
    int placed = 0;                                         /* the last view was one of the field */
    if (count>1 && f<k[1].from && k[1].from<=4 && k[0].kind==MVK_BOTH && !k[0].eye[2] && k[1].kind==MVK_BODY && mvc_side_of(s,play->move,k+1)<0) {
        /* the battle's view for a tick or two before a cut would only flash by: the move begins with what comes then */
        const MvcOne* q = s->a+(!s->self && k[1].who);
        mvc_nth = 1; mvc_lasts = mvc_holds(k,1,count);
        const MvcPose next = mvc_single(s,k+1,q->foot,q->limb[mvc_point(k[1].point)],&now,k[1].lens>0 ? k[1].lens : 36.f,0);
        mvc_outside = mvc_went;
        const int cut = k[1].to<=k[1].from || mvc_leaps(s,&now,&next,k+1,NULL);
        if (cut && !(next.subject==1 && k[1].to-k[1].from>=16)) { *p = next; mvc_on = 1; mvd_alone(f,k[1].to); return 1; }
        mvc_outside = 0;
    }
    const MvcKey* on = NULL;
    for (int i=0;i<count && k[i].from<=f;i++) {
        const int until = i+1<count && k[i+1].from<=f ? k[i+1].from : f, long_ = k[i].to-k[i].from;
        on = k+i;
        const int begins = state->held<=i;
        if (begins) {
            const MvcOne* q = s->a+(!s->self && k[i].who);
            memcpy(state->hold[i],q->foot,sizeof state->hold[i]);
            if (!s->self && !k[i].who && mvpose_rides(0)) state->hold[i][1] = q->base[1];    /* (on its hop onto the wave: the lens stays below before it) */
            memcpy(state->limb_held[i],q->limb[mvc_point(k[i].point)],sizeof state->limb_held[i]);
            state->held = i+1;
        }
        /* It hangs on the place where the body was as it began, whatever the body does then: Seismic Toss aims three metres over
         * the target and the target arrives there; in Withdraw the shell comes down before a lens that stays up. */
        const int rest = k[i].kind==MVK_BODY && !(k[i].flags&MVK_HOME) && play->move!=50328 && mvc_rests()>=(k[i].flags&MVK_STILL ? 2 : 1);     /* (50328: xd_move_doubles_cam.inc) */
        if (rest && !(k[i].flags&MVK_STILL) && f<=(k[i].to>k[i].from ? k[i].to : k[i].from))
            memcpy(state->limb_held[i],s->a[!s->self && k[i].who].limb[mvc_point(k[i].point)],sizeof state->limb_held[i]);   /* (the point's own motion) */
        if (k[i].kind==MVK_TURN) {
            /* (one that begins elsewhere than the script's goes the shorter way to where that one ends) */
            const f32 part = long_>0 ? dmh_ease(k[i].ease,fminf(1,(f32)(until-k[i].from)/long_)) : 1;
            const int other = mvc_outside && mvc_plain_nth==i-1;
            const MvcPose was = now;
            if (other) { now = mvc_plain; now.subject = was.subject; now.by = was.by; }
            const f32 turn = .01745329f*k[i].eye[0]*(other ? 1 : part);
            const f32 x = now.eye[0]-now.at[0], z = now.eye[2]-now.at[2];
            now.eye[0] = now.at[0]+x*cosf(turn)+z*sinf(turn);
            now.eye[2] = now.at[2]-x*sinf(turn)+z*cosf(turn);
            if (other) { const MvcPose end = now; mvc_swing(s,&was,&end,part,&now); mvc_outside = part<1; }
            continue;
        }
        if (k[i].lens>0) lens = k[i].lens;
        else if (k[i].kind==MVK_BOTH && !k[i].eye[2]) lens = 0;              /* the battle's view brings its own back */
        MvcPose side;
        mvc_until = i+1<count ? k[i+1].from : MVP_PAST;
        mvc_nth = i; mvc_lasts = mvc_holds(k,i,count); mvc_went = 0;
        const int of = mvc_side_of(s,play->move,k+i), whole = of>=0 && mvc_side(s,k+i,of,lens>0 ? lens : 30.f,&side);
        const MvcPose next = whole ? side : k[i].kind==MVK_BOTH ? mvc_pair(s,k+i,f,play) :
                             k[i].kind==MVK_SHIFT ? mvc_shifted(s,k+i,&now,lens>0 ? lens : now.lens) :
                             k[i].kind==MVK_PLACE ? mvc_middle(s,k+i,lens>0 ? lens : 30.f) :
                             mvc_single(s,k+i,state->hold[i],state->limb_held[i],&now,lens>0 ? lens : 36.f,rest);
        /* The glide back to both while the last of the move still works on the target alone (Thunder's bolts strike round it for another
         * second): one that would be a speck there, beside a large user, keeps its own view to the end. */
        if (k[i].kind==MVK_BOTH && k[i].flags&MVK_STILL) {
            const f32* foot = s->a[1].foot;
            if (begins && now.subject==1 && s->a[1].h<.15f*mvc_length(next.eye,foot)*tanf(next.lens*.00872664626f)) state->stays |= 1u<<i;
            if (state->stays>>i&1) continue;
        }
        const int went = mvc_went;
        if (long_<=0) { now = next; placed = k[i].kind==MVK_PLACE; mvc_outside = went; mvc_on = i; continue; }
        const MvcKey* ride = i && (k[i].flags|k[i-1].flags)&MVK_LANE ? k+i-1 : NULL;
        if (begins) {
            const int who = now.subject;
            const int breaks = (mvc_outside || went) && mvc_breaks(s,now,next,k+i);
            if (breaks && k[i].flags&MVK_FOLLOW && mvc_outside && !went && mvc_plain_nth==i-1) state->waits |= 1u<<i;
            else if (breaks || (!(k[i].flags&MVK_FOLLOW) && mvc_leaps(s,&now,&next,k+i,ride))) state->cuts |= 1u<<i;
            if (who==-1 || (who>=0 && mv.hidden[who])) state->blind |= 1u<<i;     /* nobody left in the old view */
        }
        const f32 x = fminf(1,(f32)(until-k[i].from)/long_), way = dmh_ease(k[i].ease,x);
        const f32 t = ride ? mvc_ride(s,ride,k+i,way) : way;
        if (state->waits>>i&1) {
            /* the glide after what flies off to the target, which our view beside it cannot make: that view stays until it has left, and then the script's
             * own goes after it, from where it would be by then */
            f32 high;
            if (mvc_plain_nth==i-1 && x<.6f && mvc_ring(until-1,until+1,s->uf,&high)>0) continue;
            MvcPose a = mvc_plain;
            a.subject = now.subject; a.by = now.by;
            mvc_swing(s,&a,&next,t,&now);
            if (i) mvc_enters(s,k+i-1,k+i,way,lens,&now);
            mvc_outside = placed = 0; mvc_on = i;
            continue;
        }
        if (state->cuts>>i&1) {
            /* the cut comes half way, or with the next command if that is earlier, or at once if the old view has nobody left
             * to show; in the first ticks of a move it would only flash by, unless the target alone is shown from then on: the
             * user is in the picture for the time of the glide. On either side of the cut the drift of the glide. */
            const int leave = k[i].from<=4 && long_>=16 && now.subject==-2 && next.subject==1;
            if (leave && mv.hidden[0]) state->blind |= 1u<<i;                                  /* it has left before that */
            const int blind = state->blind>>i&1;
            /* (from both to the user alone it does not wait long: what the user does there has begun) */
            const int soon = now.subject==-2 && next.subject==0 && until-k[i].from>=8;
            const int over = until<f || blind || soon || (leave ? x>=1 : x>=.5f || t>=.5f || k[i].from<=4);
            const f32 w = 1-fabsf(2*x-1);
            if (over && until==f && k[i].kind!=MVK_BOTH && k[i].kind!=MVK_SHIFT) mvd_alone(f,k[i].to);
            now = over ? next : now;
            if (over) { mvc_outside = went; mvc_on = i; }
            placed = over && k[i].kind==MVK_PLACE;
            if (k[i].from>4 && !blind) for (int j=0;j<3;j++) now.eye[j] += .06f*w*(now.eye[j]-now.at[j]);
            continue;
        }
        MvcPose at;
        if ((mvc_outside || went) && t>0 && t<1) {
            MvcPose a = now, b = next;
            mvc_in_walls(s,&a); mvc_in_walls(s,&b);
            mvc_swing(s,&a,&b,t,&at);
        } else mvc_swing(s,&now,&next,t,&at);
        mvc_outside = t>=1 ? went : t<=0 ? mvc_outside : mvc_outside|went;
        if (t>=.5f) mvc_on = i;
        if (i) mvc_enters(s,k+i-1,k+i,way,lens,&at);
        /* between a view of the field and one of both they stay in it as well */
        if (!mvd.on && (k[i].kind==MVK_PLACE ? now.subject==-2 : placed && k[i].kind==MVK_BOTH))
            mvc_edges(s,&at,fminf(1,4*(k[i].kind==MVK_PLACE ? t : 1-t)));
        now = at;
        placed = k[i].kind==MVK_PLACE;
    }
    if (on) mvc_under(s,on,&now);
    if (on) mvc_leap(s,on,f,&now);
    if (mvc_outside) mvc_above(s,f,&now);
    *p = now;
    return 1;
}
/* Two against two, a move on several. The script's view of the blow has all of them in one picture, and our field is two and a half times as long and
 * as wide as the script's: the smallest was a dot at its edge beside a lot of empty ground (Earthquake: 2 hundredths of the picture's height for a
 * Mimikyu, 6 for the user's own partner, a Pikachu; 8 for one of 1.2 m). Where the smallest has less than about a sixth of it, the picture goes to
 * the one who is struck first once the blow is seen on all of them and the move's strongest pictures are over (mvc_calm): it is his bar that falls now, and the texts are about him. Each of the
 * others has his own picture when his bar falls (colo_result_shot). He is framed as the target of a move on one is: a foe closer on the same line of
 * sight; the partner, whom the script's view has from behind, after a cut to his front. Not while the script has him out of sight, nor where he is
 * large in the view of all (a giant; the partner, whose back it has, may be somewhat larger). COLO_MOVES_FX_FIRST=0: all of them to the end. */
enum { MVC_SIXTH = 15, MVC_LARGE = 28, MVC_BACK = 35, MVC_SEEN = 12, MVC_CLOSE = 22, MVC_CUT = 8, MVC_WORTH = 12, MVC_LEAST = 8 };   /* (hundredths of the height; ticks: after the blow, the way there, the cut, left when it is there, and after a cut) */
/* the tick at which the strongest pictures of the move are over in the view of all (999: they last to its end, or go back to its user; below zero: a cut
 * after that tick, in the white in which the script itself leaves its view: Core Enforcer, from the middle of whose blast a glide would go past the user); with a third
 * number, the one for a target of 80 cm and more (100 in the script's measure, `cm`): the dust of Rock Slide fills the near picture of a smaller one as long as the stones fall */
static const struct { u16 nat; s16 at, big; } mvc_calm[] = {
    {51,124}, {57,226}, {59,112}, {75,96}, {89,110}, {120,226}, {129,104}, {153,296}, {157,172,96}, {181,82}, {196,226}, {239,70}, {257,140}, {284,190},
    {304,78}, {314,118}, {323,262}, {330,240}, {435,116}, {436,134}, {482,190}, {510,140}, {522,112}, {523,126}, {527,122}, {545,236}, {549,252}, {555,114},
    {570,999}, {572,112}, {574,170}, {586,150}, {591,276}, {599,999}, {605,126}, {614,236}, {615,312}, {618,366}, {619,196}, {664,208}, {687,-376}, {691,82},
    {693,118}, {704,118}, {720,292}, {784,56}, {786,118}, {802,268}, {807,999}, {810,999}, {820,999}, {822,999}, {824,345}, {825,999},
};
/* no body round the lens; and, where the way ends, nobody between it and the one it shows (a giant beside him, the user's own back) */
static int mvc_free(const MvcState* state, const MvcScene* s, const MvcPose* p, int end)
{
    const f32 dx = p->at[0]-p->eye[0], dz = p->at[2]-p->eye[2], d = fmaxf(.5f,hypotf(dx,dz)), wide = 1.3333f*tanf(p->lens*.00872664626f);
    for (int i=-1;i<state->others;i++) {
        if (i<0 ? mv.hidden[0] : state->other[i].seq==mvp.a[1].seq || !mvd_seen(state->other[i].seq,(int)mv.frames-1)) continue;
        const f32 *foot = i<0 ? s->a[0].base : state->other[i].foot, h = i<0 ? s->a[0].h : state->other[i].h, r = fmaxf(i<0 ? s->a[0].radius : state->other[i].r,.3f*h);
        const f32 x = foot[0]-p->eye[0], z = foot[2]-p->eye[2], ahead = (x*dx+z*dz)/d, off = fabsf(x*dz-z*dx)/d;
        if (x*x+z*z<(r+4)*(r+4) && p->eye[1]<foot[1]+1.1f*h) return 0;
        if (end && ahead>0 && ahead<d && off-r<.6f*wide*ahead) return 0;
    }
    return 1;
}
/* the picture of the one who is struck first: on the line of sight of the view of all, or from before him, 35 degrees to a side (front: 1 the partner, 2 a foe; by its sign to
 * the user's left or right) */
static void mvc_near_first(const MvcState* state, const MvcScene* s, const MvcPlay* play, int front, const MvcPose* all, MvcPose* near)
{
    const MvcOne* q = s->a+1;
    const f32* z = abs(front)==1 ? state->faces : s->a[0].z;
    MvcBody b = s->far[0];
    b.foot[0] = q->stand[0]; b.foot[2] = q->stand[2];
    b.h = q->h*s->grown[1]+s->rise[1]+s->leap[1]; b.most = .01f*play->near;
    const f32 left[3] = { z[2], 0, -z[0] }, d = fmaxf(.5f,mvc_length(all->eye,all->at));
    f32 back[3];
    const f32 to = abs(front)==2 ? -.82f : .82f, by = front<0 ? -.57f : .57f;
    for (int j=0;j<3;j++) back[j] = front ? .99f*(to*z[j]+by*left[j])+(j==1 ? .14f : 0) : (all->eye[j]-all->at[j])/d;
    mvc_fit(&b,1,back,gmm_bound(all->lens,24,40),near);
    near->subject = 1;
}
/* t of the way there, on the same line of sight: he goes evenly to where the near picture has him, and grows evenly, so that he is in sight all the way
 * (with the aim and the distance each by itself he left the picture at its edge, and it showed bare ground) */
static void mvc_nearing(const MvcPose* near, f32 t, MvcPose* p)
{
    f32 x[3], y[3], z[3];
    mvc_axes(p,x,y,z);
    const f32 v[3] = { near->at[0]-p->eye[0], near->at[1]-p->eye[1], near->at[2]-p->eye[2] }, deep = fmaxf(.5f,-mvc_dot(v,z));
    const f32 was = tanf(p->lens*.00872664626f)*deep, d = expf(logf(deep)+(logf(fmaxf(.5f,mvc_length(near->eye,near->at)))-logf(deep))*t);
    p->lens += (near->lens-p->lens)*t;
    const f32 k = (1-t)*tanf(p->lens*.00872664626f)*d/was, a = k*mvc_dot(v,x), b = k*mvc_dot(v,y);
    for (int j=0;j<3;j++) { p->eye[j] = near->at[j]+d*z[j]-a*x[j]-b*y[j]; p->at[j] = p->eye[j]-d*z[j]; }
    if (t>=.5f) p->subject = 1;
}
static int mvc_nears(const MvcState* state, int f) { return state->first==1 ? f>=state->nears : state->first==3 && f>=state->nears+MVC_CUT; }
static int mvc_first(MvcState* state, const MvcScene* s, const MvcPlay* play, int f, MvcPose* p)
{
    if (!mvd.on || !mvd.wide || s->self || state->first==2) return 0;
    const int push = mvb_push(play->push);
    int from = (push>=0 ? push : (int)mv.hit)+MVC_SEEN, white = 0;
    for (u32 i=0;i<sizeof mvc_calm/sizeof *mvc_calm;i++) if (mvc_calm[i].nat==mv.nat) from = mvc_calm[i].big && mvp.a[1].cm>=100 ? mvc_calm[i].big : mvc_calm[i].at;
    if (from<0) { from = -from; white = 1; }
    if (f<from) return 0;
    MvcPose near;
    if (!state->first) {
        /* once: since when he is in sight to the end, and how large all of them are when the picture would be there */
        const MvcOne* u = s->a;
        const f32 left[3] = { u->z[2], 0, -u->z[0] }, off[3] = { s->a[1].stand[0]-u->base[0], 0, s->a[1].stand[2]-u->base[2] };
        const int mate = mvc_dot(off,u->z)<.3f*s->gap;
        MvcState then = *state;
        MvcPose was, all;
        f32 least = 1, his = 0;
        state->nears = mv.frames-1;
        while (state->nears>from && mvd_seen(mvp.a[1].seq,state->nears-1)) state->nears--;
        /* (no time left for the way there: a cut) */
        #define MVC_WAY(k) (mate || white || (int)mv.frames-(k)<MVC_CLOSE+MVC_WORTH ? MVC_CUT : MVC_CLOSE)
        int way = MVC_WAY(state->nears), there = state->nears+way;
        int seen = !dmh_off("COLO_MOVES_FX_FIRST") && (int)mv.frames-there>=MVC_LEAST && mvc_played(&then,s,play,state->nears,&was);
        for (int k=state->nears+1;k<=there && seen;k++) {
            seen = mvc_played(&then,s,play,k,&all) && (int)mv.frames-there>=MVC_LEAST;
            if (!white && mvc_apart(&was,&all)>20) { state->nears = k; way = MVC_WAY(k); there = k+way; }           /* (the script cuts there: from the new view on) */
            was = all;
        }
        #undef MVC_WAY
        for (int i=0;i<s->n && seen;i++) {
            const f32 mid[3] = { s->far[i].foot[0], s->far[i].foot[1]+.5f*s->far[i].h, s->far[i].foot[2] };
            f32 at[2];
            const f32 tall = mvc_spot(&all,mid,at)==2 ? mvc_tall(&all,mid,s->far[i].h) : 0;
            least = fminf(least,fabsf(at[0])<1.3333f && fabsf(at[1])<1 ? tall : 0);
            if (!i && fabsf(at[0])<1.3333f+tall && fabsf(at[1])<1+tall) his = tall;      /* (of a giant a part will do) */
        }
        state->first = 2; state->front = 0;
        memcpy(state->faces,mate ? mvp.a[1].face : u->z,sizeof state->faces);
        if (least<.01f*MVC_SIXTH && his<.01f*(mate ? MVC_BACK : MVC_LARGE)) {
            if (!mate) {
                /* (a giant on the way: a cut) */
                mvc_near_first(state,s,play,0,&all,&near);
                if (mvc_free(state,s,&near,1)) state->first = 1;
                if (way==MVC_CUT && state->first==1) state->first = 3;
                for (int k=0;k<MVC_CLOSE && state->first==1;k++) {
                    MvcPose step = all;
                    mvc_nearing(&near,gmm_progress(k,0,MVC_CLOSE),&step);
                    if (!mvc_free(state,s,&step,0)) state->first = 3;
                }
            }
            /* the partner, or where a giant stands in that line of sight: from before him, on the side where nobody stands beside him; else on the other */
            const f32 side = mate ? mvc_dot(off,left) : off[0]*left[0]+off[2]*left[2]-((s->amid[0]-u->base[0])*left[0]+(s->amid[2]-u->base[2])*left[2]);
            for (int i=0;i<2 && state->first==2;i++) {
                const int front = (mate ? 1 : 2)*((side<0)==(i==0) ? -1 : 1);
                mvc_near_first(state,s,play,front,&all,&near);
                if (mvc_free(state,s,&near,1)) { state->first = 3; state->front = front; }
            }
        }
        /* (the script brings him back in its white, and there is no time for the view of all: at once. The user stood in the last of the white for a moment first: Land's Wrath) */
        if (state->first==3 && !mate && !white && (int)mv.frames-state->nears<MVC_CLOSE+MVC_WORTH && !mvd_seen(mvp.a[1].seq,state->nears-MVC_CUT)) state->nears -= MVC_CUT;
        if (mvfx_log() && !seen) colo_log("moves doubles: move-%u has no time for a view of the first one struck (from %d of %u on)\n",mv.nat,state->nears,mv.frames);
        else if (mvfx_log()) colo_log("moves doubles: move-%u the smallest struck has %.1f hundredths of the picture, the first %.1f: %s from %d on\n",mv.nat,100*(double)least,100*(double)his,
                                 state->first==1 ? "it closes in on the first" : state->first==3 ? "a cut to the first" : "it stays with all of them",state->nears);
    }
    if (state->first==2 || f<state->nears) return 0;
    if (state->first==3 && f<state->nears+MVC_CUT) return 1;
    mvc_near_first(state,s,play,state->front,p,&near);
    if (state->first==3) *p = near; else mvc_nearing(&near,gmm_progress(f,state->nears,state->nears+MVC_CLOSE),p);
    return 1;
}
/* A move on oneself that begins with the view of both, for half a second at most, and goes to the user from there (Swords Dance, Iron Defense, Harden). In its own
 * battles the camera has stood in that view all the while; here the text before the move has shown the user alone, and the picture went there and back. It
 * begins with the view of the user: this is the tick that has it */
static int mvc_starts(MvcState* state, const MvcScene* s, const MvcPlay* play)
{
    if (!state->opens) {
        MvcState then = *state;
        MvcPose p = {{0}};
        state->opens = -1;
        for (int k=0;k<=30 && state->opens<0 && mvc_played(&then,s,play,k,&p);k++) {
            if (p.subject==0) state->opens = k ? k : -1;
            if (p.subject!=-2) break;
        }
    }
    return state->opens;
}
static int mvc_play(MvcState* state, const MvcScene* s, const MvcPlay* play, int f, MvcPose* p)
{
    if (!mvc_played(state,s,play,f,p)) return 0;
    int outside = mvc_outside, on = mvc_on;
    if (s->self && f<30 && f<mvc_starts(state,s,play)) {
        MvcState then = *state;
        MvcPose q = *p;
        for (int k=f+1;k<=state->opens;k++) if (!mvc_played(&then,s,play,k,&q)) return 1;
        *p = q; outside = mvc_outside; on = mvc_on;
    }
    mvc_first(state,s,play,f,p);
    mvc_outside = outside; mvc_on = on;
    return 1;
}
int colo_move_lens_ready(void) { return mv.r>=0 && mvc_now_of==mv.started; }    /* (the camera has had its first tick of this move) */

/* Where the lens is at a tick in a view of one of the two alone, for what the move puts before that one (host/move_motion.inc,
 * mvset_alone): the script's in centimetres from the point it is measured from (to its side, up, ahead), and, if asked for, ours
 * from its feet, with the bodies as they stand now. 0: a view of both, of the other one or of the field, one that goes by the
 * lane itself, or one that follows what the move puts there (mvc_shows); 2: the move has no commands of its own here (a baked
 * track), nothing is known. */
static int mvc_shown(int f);
int colo_move_lens(u32 who, s32 f, f32* script, f32* ours)
{
    if (mv.r<0 || who>1 || mvc_shown(f)) return 0;
    const MvcPlay* play = mvc_play_of(mv.nat,mvd.on);
    if (!play) return 2;
    if (mvc_now_of!=mv.started || mvc_now.self) return 0;
    const MvcKey* k = (play->two==2 ? mvd_shots : mvc_keys)+play->first;
    int of = -1;
    for (int i=0;i<play->count && k[i].from<=f;i++) {
        if (k[i].kind==MVK_SHIFT || k[i].kind==MVK_TURN) continue;
        const f32 t = k[i].to>k[i].from ? dmh_ease(k[i].ease,(f32)(f-k[i].from)/(k[i].to-k[i].from)) : 1;
        const int on = k[i].kind==MVK_BODY && k[i].eye[2]>k[i].at[2] && !(k[i].flags&MVK_LANE) ? k[i].who : -1;      /* (it looks back at that one) */
        if (on!=of && t<.5f) continue;                                                       /* (still the view before) */
        for (int j=0;j<3 && on>=0;j++) script[j] = on==of ? script[j]+(k[i].eye[j]-script[j])*t : k[i].eye[j];
        of = on;
    }
    if (of!=(int)who) return 0;
    if (ours) {
        MvcState state = mvc_state[mv.r];
        MvcScene s = mvc_now;
        MvcPose p;
        for (int w=0;w<2;w++) s.a[w].limb = (const f32 (*)[3])state.limb[w];
        if (!mvc_play(&state,&s,play,f,&p)) return 0;
        const MvcOne* q = s.a+who;
        const f32 d[3] = { p.eye[0]-q->foot[0], p.eye[1]-q->foot[1], p.eye[2]-q->foot[2] };
        const f32* z = mvc_line(s.a,(int)who);
        ours[0] = d[0]*z[2]-d[2]*z[0]; ours[1] = d[1]+q->hang; ours[2] = mvc_dot(d,z);
    }
    return 1;
}

/* 1: our lens has left the view of that one alone by this tick, or is leaving it: its glide to the next view has begun, or, where the eye could not follow that, its
 * cut has come (half way: mvc_played). For what is out of sight in the one view and stands in the next (host/max_points.inc, mxp_giant_gone). */
int colo_move_lens_left(u32 who, s32 f)
{
    const MvcPlay* play = mv.r>=0 && mvc_now_of==mv.started ? mvc_play_of(mv.nat,mvd.on) : NULL;
    if (!play) return 0;
    const MvcKey* k = (play->two==2 ? mvd_shots : mvc_keys)+play->first;
    int on = -1;
    for (int i=0;i<play->count && k[i].from<=f;i++) if (k[i].kind!=MVK_SHIFT && k[i].kind!=MVK_TURN) on = i;
    if (on<1 || k[on].to<=k[on].from || (k[on].kind==MVK_BODY && k[on].who==who) || mvc_state[mv.r].held<=on) return 0;
    const f32 x = fminf(1,(f32)(f-k[on].from)/(k[on].to-k[on].from));
    return !(mvc_state[mv.r].cuts>>on&1) || x>=.5f || dmh_ease(k[on].ease,x)>=.5f;
}

/* The view that looks up into the sky over that one: where the script's lens stands (side, up, ahead of that one; cm) and where ours comes to
 * rest, inside the hall as mvc_settle keeps it there; and how much steeper the script's looks up (radians; 0: no view looks up there). For what
 * hangs in that sky (host/move_motion.inc). */
f32 colo_move_lens_sky(u32 who, f32* script, f32* ours)
{
    const MvcPlay* play = mvc_play_of(mv.nat,mvd.on);
    if (mv.r<0 || !play || mvc_now_of!=mv.started || mvc_now.self) return 0;
    const MvcKey* k = (play->two==2 ? mvd_shots : mvc_keys)+play->first;
    for (int i=0;i<play->count;i++) {
        if (k[i].kind!=MVK_BODY || k[i].who!=who || k[i].at[1]<1000 || k[i].eye[2]<=k[i].at[2]) continue;
        MvcState state = mvc_state[mv.r];
        MvcScene s = mvc_now;
        MvcPose p;
        for (int w=0;w<2;w++) s.a[w].limb = (const f32 (*)[3])state.limb[w];
        if (!mvc_play(&state,&s,play,k[i].to,&p)) return 0;
        const f32 d[3] = { p.eye[0]-p.at[0], p.eye[1]-p.at[1], p.eye[2]-p.at[2] };
        const f32 A = d[0]*d[0]+d[2]*d[2], B = p.at[0]*d[0]+p.at[2]*d[2], C = p.at[0]*p.at[0]+p.at[2]*p.at[2]-s.room*s.room;
        const f32 near_ = A+2*B+C>0 && C<0 ? (sqrtf(B*B-A*C)-B)/A : 1;
        for (int j=0;j<3;j++) { script[j] = k[i].eye[j]; ours[j] = p.at[j]+near_*d[j]; }
        /* (and never lies on the floor or under it: the script's stands five metres below it) */
        const f32 low = fminf(s.a[0].foot[1]-s.a[0].hang,s.a[1].foot[1]-s.a[1].hang)+fmaxf(2.6f,fminf(80*s.uf,.10f*sqrtf(mvc_dot(d,d))));
        if (ours[1]<low) ours[1] = low;
        return atan2f(k[i].at[1]-k[i].eye[1],k[i].eye[2]-k[i].at[2])-atan2f(p.at[1]-ours[1],hypotf(ours[0]-p.at[0],ours[2]-p.at[2]));
    }
    return 0;
}

/* What a centimetre of the script is in a view of one of the two alone, by the lens: for what stands in the field while only that one is
 * seen (host/move_motion.inc, colo_move_set_view). 0: another view. script: the lens as above */
static const f32* mvc_track(DxhRun* x, int f, u32* kind);
f32 colo_move_lens_unit(u32 who, s32 f, f32* script)
{
    f32 ours[3];
    u32 kind = 0;
    const int known = colo_move_lens(who,f,script,ours);
    if (known==1) return script[2]>100 && ours[2]>1 ? sqrtf(mvc_dot(ours,ours)/mvc_dot(script,script)) : 0;
    if (known!=2) return 0;
    const f32* row = mvc_track(dxr+mv.r,f,&kind);                                  /* (a baked track: what mvc_endpoint makes of its row) */
    if (!row || !kind || row[23]!=404.f) return 0;
    const int late = row[7]>.5f, code = (int)row[late ? 15 : 14];
    const f32* v = row+(late ? 8 : 0);
    if (code<0 || code>=128 || code/64!=(int)who || v[2]<=v[5] || v[2]<100 || v[2]>=1450) return 0;
    for (int i=0;i<3;i++) script[i] = v[i];
    return gmm_bound(mvp.a[who].height/120.f,mvp.unit,3.f*mvp.unit);
}

/* ---- Scarlet's moves ----
 * Its files name shots of the user and of the target; where they name none its battle camera is on, both in the picture.
 * This port had a close-up of one in those spans, and the shot of the target began when the source's own fast motion was
 * over, up to a second before ours lands: the user struck, and the wave or the thorns flew, outside the picture. In these
 * moves the battle's view (or the shot of the user) stays until shortly before the blow. */
enum { MVO_BATTLE, MVO_KEEP, MVO_FIELD, MVO_SIDE };      /* the battle's view; the track's view of tick `arg`; both, seen from the track's side; all targets, from `arg` cm */
/* arg of the views of both: the tick at which they close in on the target, -1 never; share: the largest part of the height one may fill */
typedef struct { u16 move; s16 from,to; u8 kind,share; s16 arg; } MvcOpen;
static const MvcOpen mvc_opens[] = {
    {830,0,72,MVO_BATTLE,72,-1}, {830,161,999,MVO_KEEP,0,160},
    {839,0,72,MVO_BATTLE,72,-1}, {839,156,999,MVO_KEEP,0,155},
    {845,0,58,MVO_BATTLE,72,-1}, {845,167,999,MVO_KEEP,0,166},
    {858,0,999,MVO_BATTLE,72,85},
    {860,199,999,MVO_BATTLE,72,-1},                                         /* the leap home */
    {866,0,999,MVO_BATTLE,72,82},
    {869,206,999,MVO_KEEP,0,205},
    {875,0,72,MVO_BATTLE,72,-1}, {875,264,999,MVO_KEEP,0,263},
    {878,64,107,MVO_BATTLE,72,-1}, {878,288,999,MVO_KEEP,0,287},           /* the user is the burning wheel then */
    {884,0,999,MVO_BATTLE,72,92},
    {885,0,999,MVO_BATTLE,72,112},
    {891,103,122,MVO_KEEP,0,102}, {891,306,999,MVO_KEEP,0,305},
    {894,219,999,MVO_KEEP,0,218},
    /* the charge of the cars: the source's wide shot is made for one three metres long, and so is the wake it draws; ours goes
     * with the two bodies, with room for the wake */
    {896,25,999,MVO_FIELD,34,100}, {897,25,999,MVO_FIELD,34,100}, {898,25,999,MVO_FIELD,34,100},
    {899,25,999,MVO_FIELD,34,100}, {900,25,999,MVO_FIELD,34,100},
    {917,0,80,MVO_BATTLE,72,-1}, {917,298,999,MVO_KEEP,0,297},
    {918,0,57,MVO_BATTLE,72,-1}, {918,119,999,MVO_KEEP,0,118},
};
/* Two against two, a move on several. Scarlet's files look at the middle of all targets then (its place "CenterPosition", of kind 4):
 * the four storms from 9 m, Matcha Gotcha, which has a branch of its own for more than one, from 7 m, all 30 degrees aside of the
 * front; and Make It Rain's coins come down in the battle's own view (its reset at tick 130). The track is a single battle's, where
 * that middle is the one: the second foe was struck outside the picture. (share: how far the lens looks down, degrees) */
static const MvcOpen mvd_opened[] = {
    {831,44,999,MVO_SIDE,5,900}, {846,44,999,MVO_SIDE,5,900}, {847,44,999,MVO_SIDE,5,900}, {848,44,999,MVO_SIDE,5,900},
    {874,130,999,MVO_BATTLE,72,-1}, {902,226,999,MVO_SIDE,0,700},
};
static const MvcOpen* mvc_open_at(u32 move, int f)
{
    for (u32 i=0;i<sizeof mvd_opened/sizeof *mvd_opened && mvd.on && mvd.wide && mvd.n;i++)
        if (mvd_opened[i].move==move && f>=mvd_opened[i].from && f<mvd_opened[i].to) return mvd_opened+i;
    for (u32 i=0;i<sizeof mvc_opens/sizeof *mvc_opens;i++)
        if (mvc_opens[i].move==move && f>=mvc_opens[i].from && f<mvc_opens[i].to) return mvc_opens+i;
    return NULL;
}
/* Two against two: at that tick our own picture shows one of them, or a part of the field, and stays so to the end of the move
 * where the script goes back to the battle's view (mvd_shown). */
static int mvd_holds(int at)
{
    if (mv.source==4) {
        const MvcOpen* o = mvc_open_at(mv.nat,at);
        return !o || o->kind==MVO_KEEP || o->kind==MVO_SIDE;
    }
    const MvcPlay* play = mvc_play_of(mv.nat,1);
    int kind = play ? MVK_BOTH : MVK_BODY;                   /* (with commands every move starts from the battle's view; a baked track has none) */
    for (int i=0;play && i<play->count;i++) {
        const MvcKey* k = (play->two==2 ? mvd_shots : mvc_keys)+play->first+i;
        if (k->from<=at+1 && k->kind!=MVK_SHIFT && k->kind!=MVK_TURN) kind = k->kind;
    }
    return kind!=MVK_BOTH;
}
/* Where our picture shows one of them alone from its first tick and the script has the battle's view before that: up to which of
 * its ticks. A baked track has no other view than its own. (Where a move plays by its own commands, mvc_play tells: mvd_alone.) */
static int mvd_opens(void)
{
    if (dxh_env("COLO_MOVES_FX_CAM",1.0f)<=0.5f) return 0;
    const MvcOpen* o = mv.source==4 ? mvc_open_at(mv.nat,0) : NULL;
    if (o) return o->kind==MVO_KEEP ? 999 : 0;
    return mvc_play_of(mv.nat,1) ? 0 : 999;
}
/* the pose of such a span; 0: the track's own */
static int mvc_opened(const MvcScene* s, const MvcOpen* o, const MvcPose* track, int f, MvcPose* p)
{
    if (!o || o->kind==MVO_KEEP || s->self || !s->n) return 0;
    const MvcPlay play = { o->move, 0, 0, 0, o->arg, 46 };
    if (o->kind==MVO_BATTLE) { *p = mvc_pair(s,NULL,f,&play); return 1; }
    const f32* z = s->a[0].z;
    if (o->kind==MVO_SIDE) {
        /* (in the axes of the targets' side, whose left is the user's right.) Its own camera stays on one side of the lane for both
         * sides' moves; our lane is shorter, and the user would stand at the lens: from where the user is not. */
        f32 mid[3] = { 0,0,0 }, off = 0;
        for (int i=0;i<s->n;i++) for (int j=0;j<3;j++) mid[j] += s->far[i].foot[j]/s->n;
        for (int j=0;j<3;j+=2) off += (s->a[0].base[j]-mid[j])*(j ? z[0] : -z[2]);
        const f32 down = sinf(.0174533f*o->share);
        const MvcKey k = { o->from, o->from, MVK_BODY, 1, 0, 0, MVK_HOME, 63, 0, 100,
                           { (s16)(o->arg*(off>0 ? -.5f : .5f)), (s16)(o->arg*down), (s16)(o->arg*.866f) }, {0,0,0} };
        return mvc_side(s,&k,1,36,p);
    }
    const f32 left[3] = { z[2], 0, -z[0] }, from[3] = { track->eye[0]-track->at[0], track->eye[1]-track->at[1], track->eye[2]-track->at[2] };
    const f32 far = fmaxf(.01f,sqrtf(mvc_dot(from,from)))*.001f;
    const MvcKey k = { o->from, o->from, MVK_BOTH, 0, 0, 0, MVK_SIDE, 63, 0, o->share,
                       { (s16)(mvc_dot(from,left)/far), (s16)(from[1]/far), (s16)(mvc_dot(from,z)/far) }, {0,0,0} };
    *p = mvc_pair(s,&k,f,&play);
    return 1;
}

/* ---- what the move sets up beside the two ---- */
/* A ball in its flight, a stone, a sprout in the floor: the source's wide picture has it, ours is narrower and stands nearer to
 * the body it frames. From there it goes back and aside, without turning, as far as it takes to have that too
 * (move_camera_shows.inc, from the scripts: the sets and models that the views above would lose). Where it is says the rule
 * that puts the set itself there (host/move_motion.inc), so picture and effect go by one measure.
 * t: the tick at which its point counts. a, b: its flight from the first place to the
 * second; arc: how far it rises on the way, cm; r: its size, cm. */
typedef struct { u8 who, point; s16 t, at[3]; } MvcSpot;
/* who: a model hung on the middle of the user, laid out by the target's size (port_src/xd/dmxmodel.inc), or what stands between the lens and
 * the body: its place goes by the lens as it is without this (host/move_motion.inc, mvset_alone); point: it goes along with it */
enum { MVC_BARE=0x20, MVC_MODEL=0x40, MVC_ALONG=0x80 };
typedef struct { u16 move; s16 from,to,a,b; u8 ease; s16 arc,r; MvcSpot p[2]; } MvcShow;
#include "move_camera_shows.inc"
static int mvc_shown(int f)
{
    for (u32 i=0;i<sizeof mvc_shows/sizeof *mvc_shows;i++)
        if (mvc_shows[i].move==mv.nat && f>=mvc_shows[i].from && f<=mvc_shows[i].to && !(mvc_shows[i].p[0].who&MVC_BARE)) return 1;
    return 0;
}
static int mvc_show_at(const MvcShow* s, int f, f32 q[3], f32* r)
{
    f32 unit = 0;
    const f32 t = s->b>s->a ? dmh_ease(s->ease,gmm_bound((f32)(f-s->a)/(s->b-s->a),0,1)) : 0;
    for (int i=0;i<(s->b>s->a ? 2 : 1);i++) {
        const MvcSpot* o = s->p+i;
        const int who = o->who&3, tick = mvc_tick, until = mvc_until;
        f32 own = o->who&MVC_MODEL ? mv.ug : mvpose_size(mvp.a+(!mvp.self && who==1));
        if (o->who&MVC_MODEL) {
            const MvActor* u = mvp.a;
            for (int j=0;j<3;j++) mvset_got[j] = u->feet[j]+own*(o->at[2]*u->front[j]+(j==0 ? o->at[0]*u->front[2] : j==2 ? -o->at[0]*u->front[0] : o->at[1]))+(j==1 ? .5f*u->height : 0);
        } else {
            const int found = colo_move_set_find((u32)mv.r,who,(o->point&0x7f)|(o->point&MVC_ALONG ? 0x300 : 0x100),o->t,o->t,f,o->at[0],o->at[1],o->at[2],own);
            mvc_tick = tick; mvc_until = until;                    /* (it may have asked for our lens at other ticks) */
            if (!found) return 0;
            if (o->who&MVC_BARE && mvset_got[10]>0) own = mvset_got[10];
            if (mv.nat==865 && mvd.on && mvd_faces()) {
                /* Triple Dive: the user comes up a third of the lane before its target. With four on the field that is farther off, and it came up beside the picture */
                f32 more = .35f*mvp.gap;
                for (int j=0;j<3;j+=2) more -= (mvset_got[j]-mvp.a[1].feet[j])*mvp.fz[j];
                for (int j=0;j<3;j+=2) mvset_got[j] += more*mvp.fz[j];
            }
        }
        for (int j=0;j<3;j++) q[j] = i ? q[j]+(mvset_got[j]-q[j])*t : mvset_got[j];
        unit = i ? unit+(own-unit)*t : own;
    }
    q[1] += s->arc*unit*sinf(3.14159265f*gmm_bound(s->b>s->a ? (f32)(f-s->a)/(s->b-s->a) : 0,0,1));
    *r = s->r*unit;
    return 1;
}
static void mvc_with(MvcState* state, MvcPose* p, const MvcActor* a, int self, int who, int f, int fresh, int again)
{
    enum { MOST = 4 };
    f32 q[MOST][3], r[MOST];
    int n = 0, row = 0;
    f32 air = 1;
    if (!again) {
        const f32 near = fmaxf(.5f,mvc_length(p->eye,p->at)), was = fmaxf(.5f,mvc_length(state->bare.eye,state->bare.at));
        state->shot = fresh || mvc_apart(&state->bare,p)>16 || near>1.4f*was || was>1.4f*near;       /* a new view */
        state->bare = *p;
    }
    if (!self) dc_target_whole(mv.tgt,who==-2 && !mv.hidden[1],state->shot,again,a[0].foot,a[0].h,p->eye,p->at,p->lens);   /* (host/gen8_dmxcam.inc: a giant target by its length too) */
    f32 x[3], y[3], z[3], mid[3];
    for (int j=0;j<3;j++) mid[j] = who>=0 ? a[who].foot[j]+(j==1 ? .55f*a[who].h : 0) : p->at[j];
    for (u32 i=0;i<sizeof mvc_shows/sizeof *mvc_shows && row<MOST;i++) {
        if (mvc_shows[i].move!=mv.nat) continue;
        /* a place on a body is kept as it is on its tick: later that body may be out of sight, and nobody moves its joints */
        if (f<mvc_shows[i].from && (f==mvc_shows[i].p[0].t || f==mvc_shows[i].p[1].t)) mvc_show_at(mvc_shows+i,f,q[0],r);
        f32* w = state->shown+row++;
        if (!again) {
            const f32 want = f>=mvc_shows[i].from && f<=mvc_shows[i].to && !mvc_nears(state,f);      /* (not in the picture of the one who is struck first: Mind Blown's burst in the middle of the field) */
            *w = state->shot ? want : *w+gmm_bound(want-*w,-1/14.f,1/10.f);
        }
        if (*w<=0 || !mvc_show_at(mvc_shows+i,f,q[n],r+n)) continue;
        const f32 part = mvc_soft(*w);
        for (int j=0;j<3;j++) q[n][j] = mid[j]+part*(q[n][j]-mid[j]);
        r[n++] *= part;
        if (mvc_shows[i].b<=mvc_shows[i].a) air = fmaxf(air,1+.01f*mvc_shows[i].arc*part);
    }
    if (!n) return;
    mvc_axes(p,x,y,z);
    const f32 t = tanf(p->lens*.00872664626f), wide = t*1.3333f*.90f, tall = t*.88f;
    f32 A=-1.e9f, B=-1.e9f, C=-1.e9f, D=-1.e9f, ez = 0;
    /* what the picture has of the bodies it keeps (two against two: a move on several has more than the target in a view of a whole side) */
    const int two = self ? 1 : 2, all = two+(mvd.on && mvd.wide && who<0 ? state->others : 0);
    for (int i=0;i<all;i++) {
        if (i<two ? mv.hidden[i]!=0 : !mvd_seen(state->other[i-two].seq,f)) continue;
        MvcActor more = {{0}};
        if (i>=two) { memcpy(more.foot,state->other[i-two].foot,sizeof more.foot); more.h = state->other[i-two].h; more.radius = state->other[i-two].r; }
        const MvcActor* b = i<two ? a+i : &more;
        const f32 half = fminf(b->radius,.6f*b->h), at[3] = { b->foot[0], b->foot[1]+.5f*b->h, b->foot[2] };
        f32 seen[2];
        if (who>=0 ? i!=who : mvc_spot(p,at,seen)!=2) continue;
        for (int k=0;k<4;k++) {
            f32 v[3];
            for (int j=0;j<3;j++) v[j] = b->foot[j]-p->eye[j]+(k<2 ? 0 : k==2 ? half : -half)*x[j];
            v[1] += k==0 ? 0 : k==1 ? air*b->h : .5f*b->h;
            const f32 pz = mvc_dot(v,z);
            if (pz>-.5f) continue;
            const f32 px = gmm_bound(mvc_dot(v,x),wide*pz,-wide*pz), py = gmm_bound(mvc_dot(v,y),tall*pz,-tall*pz);
            A = fmaxf(A,px+wide*pz); B = fmaxf(B,wide*pz-px);
            C = fmaxf(C,py+tall*pz); D = fmaxf(D,tall*pz-py);
        }
    }
    for (int i=0;i<n;i++) {
        const f32 v[3] = { q[i][0]-p->eye[0], q[i][1]-p->eye[1], q[i][2]-p->eye[2] };
        const f32 px = mvc_dot(v,x), py = mvc_dot(v,y), pz = mvc_dot(v,z);
        A = fmaxf(A,px+r[i]+wide*pz); B = fmaxf(B,wide*pz-px+r[i]);
        C = fmaxf(C,py+r[i]+tall*pz); D = fmaxf(D,tall*pz-py+r[i]);
        ez = fmaxf(ez,pz+2.5f*r[i]+3);                                  /* (never into it) */
    }
    ez = fmaxf(ez,fmaxf((A+B)/(2*wide),(C+D)/(2*tall)));
    const f32 ex = gmm_bound(0,A-wide*ez,wide*ez-B), ey = gmm_bound(0,C-tall*ez,tall*ez-D);
    for (int j=0;j<3;j++) {
        const f32 by = ex*x[j]+ey*y[j];
        p->at[j] += by; p->eye[j] += by+ez*z[j];
    }
}

/* A body that stands up, stretches or roars is higher than the frame its standing height gave it. Where that cuts its head
 * the picture goes back and up as far as it takes, not faster than the body itself. played: by the script's own commands; there it
 * takes the head as it is held at this tick, comes back slowly, so that it does not nod along, and begins anew only with a new view.
 * seen: that view as it will be shown, clear of floor, wall and bodies. */
static void mvc_heads(MvcState* state, MvcPose* p, const MvcPose* seen, const MvcActor* a, int self, int framed, int again, int played)
{
    const int who = p->subject;
    f32 want[3] = {0}, size = 10, most = 0;
    MvcBody b[2];
    int n = 0, left = 0;
    for (int w=0;w<(self ? 1 : 2);w++) {
        /* (in a view of both either of them) */
        if (mv.hidden[w] || (w!=who && !(played && who==-2)) || (w==who && !framed)) continue;
        const MvcActor* q = a+w;
        f32 top = fmaxf(q->h,state->top[w]>0 ? state->top[w]+.02f*q->h : fmaxf(q->limb[4][1],fmaxf(q->limb[6][1],q->limb[8][1])+.10f*q->h));
        const f32* brow = played ? state->brow[w] : q->limb[6];
        top = fmaxf(played ? q->h : fminf(top,1.9f*q->h),fminf(state->brow[w][1],2.3f*q->h));       /* (with what is drawn over the joints) */
        const f32 head[3] = { q->foot[0]+brow[0], q->foot[1]+top, q->foot[2]+brow[2] }, mid[3] = { q->foot[0], q->foot[1]+.5f*q->h, q->foot[2] };
        f32 at[2], of[2], part = 0, here = 1;
        const int there = mvc_spot(seen,mid,of);
        /* (who leaves the picture altogether leaves it; who only leaps in a picture that is not of it alone stays) */
        if (played) {
            const f32 aside = fabsf(of[0])/1.3333f, up = fabsf(of[1])-(w==who || mvc_darting(w) ? 0 : .33f);
            here = !there ? 0 : 1-mvc_soft((fmaxf(aside,up)-(mvc_darting(w) ? .40f : .72f))/.25f);
            if (!w && p->by==2 && mvc_closing>0) here = 0;    /* (from behind a small one: as the picture closes in on it the other end goes out over its upper edge) */
            if (here<=0 && w==state->head_by) left = 1;
        }
        if (mvc_spot(seen,head,at)) part = here*mvc_soft((at[1]-(w==who ? .90f : .94f))/.08f);
        if (part>most) { most = part; size = q->h; if (!again) state->head_by = w; }
        if (part>0 || w==who || (there==2 && fabsf(of[0])<1.2f && fabsf(of[1])<.9f)) {
            memcpy(b[n].foot,q->foot,sizeof b[n].foot); b[n].h = top+.09f*q->h; b[n].r = .3f*q->h; b[n++].most = 0;       /* (and a little air over it) */
        }
    }
    if (most>0) {
        mvc_reach(b,n,seen,want);
        for (int j=0;j<3;j++) want[j] *= most;
    }
    if (!again) {
        /* a new shot has its own need at once */
        const int cut = played ? state->shot : state->head_of!=who;
        f32 d[3];
        for (int j=0;j<3;j++) d[j] = want[j]-state->head[j];
        const int back = played && mvc_dot(want,want)<mvc_dot(state->head,state->head);
        /* (at once where the feet of somebody who stands in it would be lost) */
        MvcPose held = *seen;
        int low = 0;
        for (int j=0;j<3;j++) { held.eye[j] += state->head[j]; held.at[j] += state->head[j]; }
        for (int w=0;w<(self ? 1 : 2) && back;w++) {
            f32 was[2], now[2];
            if (!mv.hidden[w] && mvc_spot(seen,a[w].foot,was)==2 && was[1]>-.96f && mvc_spot(&held,a[w].foot,now) && now[1]<-.96f) low = 1;
        }
        /* (the one it was for has left the picture of both: the picture does not stay up there with the other one at its lower edge, Body Slam
         * by a Dudunsparce) */
        const f32 way = sqrtf(mvc_dot(d,d)), his = a[state->head_by].h;
        const f32 most = cut ? way : back && left && who==-2 && way>.12f*his ? fminf(.12f*his,.15f*way) : (back && !low ? .02f : played ? .12f : .06f)*size;
        const f32 k = way>most ? most/way : 1;
        for (int j=0;j<3;j++) state->head[j] += k*d[j];
        state->head_of = who;
    }
    for (int j=0;j<3;j++) { p->eye[j] += state->head[j]; p->at[j] += state->head[j]; }
}

/* Where the picture follows the script's own commands: whoever leaps or rears up in its own motion keeps its head in the
 * picture, if it stands there with its head in it. The picture goes up with it no further than that takes, and back where
 * the feet of the two would leave it instead. */
typedef struct { f32 foot[3], crown, over; int there; } MvcCrest;
static void mvc_crests(MvcPose* p, const MvcCrest* c, int n)
{
    f32 x[3], y[3], z[3], high[2], deep[2], most[2], back = 0, up = 0;
    int heads = 0;
    mvc_axes(p,x,y,z);
    const f32 t = tanf(p->lens*.00872664626f);
    for (int i=0;i<n && i<2;i++) {
        const f32 top[3] = { c[i].foot[0], c[i].foot[1]+c[i].crown, c[i].foot[2] };
        f32 at[2];
        if (!(c[i].over>0) || !mvc_spot(p,top,at)) continue;
        const f32 part = (1-mvc_soft((fabsf(at[1])-.96f)/.30f))*(1-mvc_soft((fabsf(at[0])-.95f)/.50f));
        if (part<=0) continue;
        const f32 v[3] = { top[0]-p->eye[0], top[1]+part*c[i].over-p->eye[1], top[2]-p->eye[2] };
        most[heads] = t*fmaxf(.94f,at[1]); high[heads] = mvc_dot(v,y); deep[heads++] = -mvc_dot(v,z);
    }
    for (int i=0;i<n && heads;i++) {
        f32 at[2];
        if (!c[i].there || mvc_spot(p,c[i].foot,at)!=2 || fabsf(at[0])>1.33f || fabsf(at[1])>1) continue;
        const f32 v[3] = { c[i].foot[0]-p->eye[0], c[i].foot[1]-p->eye[1], c[i].foot[2]-p->eye[2] }, low = t*fmaxf(.97f,-at[1]);
        for (int k=0;k<heads;k++)
            back = fmaxf(back,(high[k]-most[k]*deep[k]-mvc_dot(v,y)+low*mvc_dot(v,z))/(most[k]+low));
    }
    for (int k=0;k<heads;k++) up = fmaxf(up,high[k]-most[k]*(deep[k]+back));
    if (up<=0) return;
    for (int j=0;j<3;j++) { p->at[j] += up*y[j]; p->eye[j] += up*y[j]+back*z[j]; }
}

/* ---- who stands where ---- */
/* A giant by its body, as the Max Moves' camera measures it (host/gen8_dmxcam.inc): the ends of its wings, tails and vines have
 * joints far outside of it. 0: no giant, or not measured. */
static int mvc_giant(gptr model, f32* h, f32* r)
{
    f32 base;
    return model && colo_dynamax_giant_weight(model)>.5f && dc_actor(model,1,h,r,&base) && *h>1 && *r>0;
}
/* Who floats or flies has its place on the floor far under it: how high its body begins, and (tall) how high the body itself is,
 * by what is drawn while it only stands there (host/gen8_dmxcam.inc). Its joints do not tell: a model may have one at that
 * place or none. 0: it stands on the floor. */
static f32 mvc_hang(int who, gptr model, f32 h, f32* tall)
{
    DcBody b;
    (void)who; *tall = h;
    if (!model || !dc_on() || !dc_body(model,DC_NOW,0.0f,&b)) return 0;
    const f32 body = b.hi[1]-b.lo[1];
    if (!(body>1) || !(b.lo[1]>.06f*body) || b.lo[1]>3*body) return 0;
    *tall = body;
    return b.lo[1];
}
/* How far a head as it is drawn now reaches over its joint (at, in the world): of the body's outermost points (host/xd/modelpose.inc),
 * moved and turned with the body as that joint is (mvpt_key), those that are near it. reach: how far its crest or ears are from the
 * joint, as the body stands at first or once they have kept their distance for a while (a hand or a wing is farther off, farther
 * aside, or comes and goes); the distance they keep, and for how many ticks; how high they are over the joint as the body stands. */
static f32 mvc_crest(const MvActor* q, const f32 at[3], f32 h, f32 reach[4], int still)
{
    f32 most = 0, over = 0;
    const int first = !(reach[0]>0);
    f32 p[DC_POINTS][3], kept = 0;
    for (int i=0;i<DC_POINTS;i++) { p[i][0] = p[i][2] = 0; p[i][1] = first ? 0 : -1.e4f; }
    const gptr model = q->model;
    const int any = model && dc_on() && (first ? colo_battle_body_poses(model,p[0]) : colo_battle_body_lifts(model,p[0]));
    const f32 face = any ? rdf32(model+0x28) : 0, c = cosf(face), s = sinf(face), near = 1.15f*reach[0];
    for (int i=0;i<DC_POINTS && any;i++) {
        if (first ? p[i][1]<=0 : p[i][1]<-1.e3f) continue;
        const f32 r[3] = { rdf32(model+0x18)+c*p[i][0]+s*p[i][2]-q->feet[0], rdf32(model+0x1c)+p[i][1]-q->feet[1], rdf32(model+0x20)-s*p[i][0]+c*p[i][2]-q->feet[2] };
        f32 d[3];
        for (int j=0;j<3;j++) d[j] = q->feet[j]+q->delta[j]-at[j]+(q->drawn ? q->drawn_by[j]-q->drawn_at[j]+q->drawn_as[j][0]*r[0]+q->drawn_as[j][1]*r[1]+q->drawn_as[j][2]*r[2] : r[j]);
        const f32 far = sqrtf(mvc_dot(d,d)), flat = hypotf(d[0],d[2]);
        if (d[1]>=0 && far<=.75f*h && flat<=.62f*h) kept = fmaxf(kept,far);
        if (first) {
            /* (a snout points ahead as it stands, and up only when the head is thrown back) */
            if (far>.75f*h || flat>.55f*h || (d[1]<0 && !(d[1]>-.35f*h && s*d[0]+c*d[2]>.7f*flat))) continue;
            reach[0] = fmaxf(reach[0],far);
        } else if (far>near) { over = fmaxf(over,d[1]); continue; }
        most = fmaxf(most,d[1]);
    }
    if (first) { reach[0] = fmaxf(.10f*h,reach[0]); reach[3] = most; }
    if (over>most) most = fmaxf(most,reach[3]+.06f*h);       /* (under a raised arm or wing its own top is none of the outermost points) */
    if (any && still!=2) {
        if (first || fabsf(kept-reach[1])>.03f*h) { reach[1] = kept; reach[2] = 0; }
        else if (++reach[2]>=8) reach[0] = fmaxf(reach[0],kept);
    }
    return gmm_bound(most,.10f*h,.75f*h);
}
/* its height as the cameras here count it, by the joints: from .85 of what is drawn up to all of it */
static f32 mvc_floats(f32 h, f32 tall) { return gmm_bound(h,.85f*tall,tall); }
/* one of the four places of the battle's own grid (a trainer and two Pokemon to a row) */
static int mvc_place(int i, f32 foot[3], f32* h, f32* r)
{
    const gptr seq = rd32(0x80478170u+16*(i/2)+4+4*(i&1)), model = dxh_model_of_seq(seq);
    if (!model || (!rd8(seq+6) && !mvd_ours(seq)) || !dxh_pos(seq,foot)) return 0;          /* (out of sight by this very move: it is there) */
    f32 tall;
    if (mvc_giant(model,h,r)) { foot[1] += mvc_hang(0,model,*h,&tall); return *h<=512; }
    *h = colo_model_joint_span(G(model),1)-colo_model_joint_span(G(model),0);
    if (!(*h>.1f) || *h>512) return 0;
    *r = colo_model_joint_radius(G(model));
    if (!(*r>0) || *r>2.1f**h) *r = .6f**h;
    const f32 hang = mvc_hang(0,model,*h,&tall);
    if (hang>0) { foot[1] += hang; *h = mvc_floats(*h,tall); }
    return 1;
}
/* The i-th of the four as it is drawn now, for what bends the picture (port_src/xd/dmxlayer.inc, dxl_bodies): 0 to 2 its feet, 3 how far it
 * reaches round them, 4 its height (0: nobody there); 5: whether the bodies are to stay whole (COLO_MOVES_FX_BENT_BODIES=0: no); 6: whether a ground that
 * heaves stays under their feet (dmxmodel.inc, dm_treads; COLO_MOVES_FX_TREADS=0: no).
 * Looked up once a tick, and only when it is asked for. */
f32 colo_move_body(u32 i, u32 what)
{
    static f32 is[4][5];
    static u32 at = ~0u;
    static int on = -1;
    const u32 now = g8d_now();
    if (on < 0) { const char* s = getenv("COLO_MOVES_FX_BENT_BODIES"); on = !s || !*s || atoi(s) != 0; }
    if (what == 5) return on && mvp.alive && mv.r >= 0 ? 1.f : 0.f;
    if (what == 6) return !dmh_off("COLO_MOVES_FX_TREADS") && mvp.alive && mv.r >= 0 ? 1.f : 0.f;
    if (i > 3 || what > 4 || !mvp.alive || mv.r < 0) return 0.f;
    if (now != at) {
        at = now;
        for (int k = 0; k < 4; k++) {
            const gptr seq = rd32(0x80478170u+16*(k/2)+4+4*(k&1));
            f32 h = 0, r = 0;
            if (!mvc_place(k,is[k],&h,&r)) { is[k][4] = 0; continue; }
            for (int j = 0; j < 2+mvd.n; j++) {        /* (where the move itself has put it) */
                const MvActor* a = j < 2 ? mvp.a+j : &mvd.more[j-2].a;
                if (a->seq != seq || (j == 1 && mvp.self)) continue;
                for (int x = 0; x < 3; x++) is[k][x] += a->delta[x];
                break;
            }
            is[k][3] = r; is[k][4] = h;
        }
    }
    return is[i][what];
}
/* how high the upper body stands above the feet in this pose: nine joints of ten are lower */
static f32 mvc_stand(int who)
{
    const MvActor* q = mvp.a+who;
    gptr nodes[MAX_POSE_JOINTS];
    f32 y[MAX_POSE_JOINTS];
    if (!q->root || !mvpose_matches(q)) return 0;
    const int n = max_pose_tree(q->root,nodes,0,0);
    if (n<3) return 0;
    for (int i=0;i<n;i++) {
        const f32 v = rdf32(nodes[i]+0x60)-q->feet[1];
        int j = i;
        while (j>0 && y[j-1]>v) { y[j] = y[j-1]; j--; }
        y[j] = v;
    }
    return y[(int)(.9f*(n-1))];
}
/* how high its head and trunk reach above its feet in this pose, crest and horns too, wings and arms not (host/xd/modelhull.inc:
 * the distance from which a narrow lens would just hold them says it); 0: not known, then its joints say it.
 * Only with COLO_MOVES_FX_HEADS=1: a head thrown up by the motion itself is still cut in the game (Leafage, Scale Shot, Fling). */
static f32 mvc_crown(int who)
{
    const char* on = getenv("COLO_MOVES_FX_HEADS");
    extern f32 colo_model_fit(gptr model, const f32* d, f32 fov, f32 high, f32 wide, f32* at, f32 limbs, u32 how);
    const MvActor* q = mvp.a+who;
    if (!(on && *on=='1') || !q->model || !mvpose_matches(q)) return 0;
    f32 at[3] = { q->feet[0], q->feet[1]+(q->drawn ? q->drawn_by[1] : 0), q->feet[2] };
    const f32 top = .01f*colo_model_fit(q->model,q->front,1.14588f,1,1000,at,0,0);
    return top>.3f*q->height && top<4*q->height ? top : 0;
}
/* What a move hangs over somebody's head belongs to that body as long as it shows: the marks of First Impression, 10 cm over
 * the top of both heads; Spore's mushroom, about as high as the user itself. full: grown by then. room: how far it reaches over
 * the head, in hundredths of the body's height. */
static const struct { u16 move; u8 who; s16 from,full,to,room; } mvc_hats[] = {
    {660,0,0,0,43,45}, {660,1,0,0,43,45}, {147,0,20,42,166,100},
    {226,0,20,38,66,-128},              /* the baton flies up from the hand over the head; below 0: centimetres of the script */
    {272,1,30,46,92,-90},               /* the ball drawn out of the target, half a metre over its head */
};
static f32 mvc_hat(int who, int f, f32 h)
{
    f32 room = 0;
    for (u32 i=0;i<sizeof mvc_hats/sizeof *mvc_hats;i++) {
        if (mvc_hats[i].move!=mv.nat || mvc_hats[i].who!=who || f>mvc_hats[i].to+16) continue;
        const f32 high = mvc_hats[i].room>=0 ? .01f*mvc_hats[i].room*h : mvp.a[0].cm>0 ? -mvc_hats[i].room*mvpose_size(mvp.a+who) : -.008f*mvc_hats[i].room*h;
        room = fmaxf(room,high*(mvc_hats[i].full>mvc_hats[i].from ? gmm_progress(f,mvc_hats[i].from,mvc_hats[i].full) : 1)*(1-gmm_progress(f,mvc_hats[i].to-6,mvc_hats[i].to+16)));
    }
    return room;
}
/* How high the script will have lifted the two, tick by tick: its commands run through once, as the move begins. A flight out
 * of the picture, higher than a body and a half, is not among them. */
static f32 mvc_lifts[2][MVP_PAST];
static void mvc_foresee(const MvcActor* a, int self)
{
    static u8 now[sizeof mvp];
    memcpy(now,&mvp,sizeof mvp);
    u32 i = mvp.first;
    for (int f=0;f<MVP_PAST;f++) {
        for (;i<mvp.stop && mvcues[i].start<=f;i++)
            if (mvcues[i].cmd<18 && mvcues[i].start>mvp.last) mvpose_event(mvcues+i);
        for (int w=0;w<2;w++) {
            f32 at[3];
            mvpose_track(mvp.a[w].track,f,at);
            mvc_lifts[w][f] = at[1];
        }
    }
    memcpy(&mvp,now,sizeof mvp);
    memset(mvc_darts,0,sizeof mvc_darts);
    for (int w=0;w<2;w++) {
        const f32 body = fmaxf(a[w && !self].h,.12f*mvp.gap), *y = mvc_lifts[w];
        for (int f=1;f<MVP_PAST;f++) {
            if (!(y[f]>1.5f*body)) continue;
            int up = f, down = f;                               /* since when it goes up, till when it comes down */
            while (up>0 && y[up-1]<y[up] && y[up]>.02f*body) up--;
            if (f-up<=15) for (int i=up;i<=f;i++) mvc_darts[w][i] = (s16)f;
            while (f+1<MVP_PAST && y[f+1]>1.5f*body) f++;
            for (down=f;down+1<MVP_PAST && y[down+1]<y[down] && y[down]>.02f*body;) down++;
            if (down-f<=15) for (int i=f;i<=down;i++) mvc_darts[w][i] = (s16)i;
        }
    }
    for (int w=0;w<2;w++) {
        f32 top = 0, next = 0;                                  /* top: how high the climb goes that this tick is part of */
        for (int f=MVP_PAST-1;f>=0;f--) {
            const f32 y = mvc_lifts[w][f];
            if (!(y<next)) top = y;
            if (top>1.5f*fmaxf(a[w && !self].h,.12f*mvp.gap)) mvc_lifts[w][f] = 0;
            next = y;
        }
    }
}
static void mvc_watch(MvcState* state, const MvcActor* a, int self, int fresh, int f)
{
    if (fresh) mvc_foresee(a,self);
    for (int w=0;w<2;w++) state->hat[w] = mvc_hat(w && !self,f,a[w].h);
    for (int w=0;w<2;w++) if (fresh || !mv.hidden[w && !self]) memcpy(state->seen[w],a[w].foot,sizeof state->seen[w]);
    if (fresh) {
        state->held = 0; state->cuts = state->blind = state->stays = state->waits = 0; state->flip = state->first = state->opens = 0; state->across = 0;
        memset(state->off,0,sizeof state->off); state->fled[0] = state->fled[1] = 0;
        state->others = 0;
        for (int i=0;i<4;i++) {
            f32 foot[3], h, r;
            if (!mvc_place(i,foot,&h,&r)) continue;
            state->other[state->others].seq = rd32(0x80478170u+16*(i/2)+4+4*(i&1));
            const f32 d[3] = { foot[0]-a[0].base[0], 0, foot[2]-a[0].base[2] };
            if (mvc_dot(d,d)<1) continue;                                        /* the user itself */
            /* the far side of the field: beyond its middle, seen from the user */
            const f32 from = sqrtf(a[0].base[0]*a[0].base[0]+a[0].base[2]*a[0].base[2]);
            const int far = from>1 && foot[0]*a[0].base[0]+foot[2]*a[0].base[2]<.3f*from*from && foot[0]*a[0].base[0]<=0;
            for (int j=0;j<3;j++) state->other[state->others].foot[j] = foot[j];
            state->other[state->others].h = h; state->other[state->others].r = r;
            state->other[state->others++].side = far;
        }
        for (int w=0;w<2;w++) {
            state->stand[w] = mvc_stand(w && !self); state->rise[w] = state->leap[w] = state->slow[w] = state->over[w] = 0;
            state->top[w] = fmaxf(0,mvc_crown(w && !self)-a[w].hang); state->crown[w] = fmaxf(a[w].h,state->top[w]);
        }
        state->with = 0;
        for (int w=0;w<2;w++) memcpy(state->mate[w],a[w].foot,sizeof state->mate[w]);
        return;
    }
    if (f==state->last) return;
    if (!self) {
        /* whether the two are together: it comes and goes with a little delay, a striker that vanishes between two blows
         * does not make the picture jump */
        const f32 gap = mvc_length(a[0].base,a[1].base), now = mvc_away(a,a[1].foot,a[1].hang);
        const f32 want = mv.hidden[0] || mv.hidden[1] ? 0 : 1-mvc_soft((now/fmaxf(1,gap)-.38f)/.25f);
        state->with += gmm_bound(want-state->with,-.05f,.09f);
        if (want>.25f) for (int w=0;w<2;w++) memcpy(state->mate[w],a[w].foot,sizeof state->mate[w]);
        /* One that is driven off the field, or makes for a run from far behind: the view of both goes a little way with it, not
         * out of the hall; where it vanishes there the view comes back by degrees. */
        int thrown = 0;
        for (int w=0;w<2;w++) {
            f32 by[2] = { a[w].foot[0]-a[w].base[0], a[w].foot[2]-a[w].base[2] };
            f32 out = (by[0]*(a[w].base[0]-a[!w].base[0])+by[1]*(a[w].base[2]-a[!w].base[2]))/fmaxf(1,gap);
            const f32 free = .12f*gap;
            /* (two partners stand side by side: thrown out is also who flies off behind their side. The view ran after it to the far end of the hall and jumped back: Roar) */
            const f32 behind = mvp.friends ? by[0]*mvp.fz[0]+by[1]*mvp.fz[2] : 0;
            if (mvp.friends) out = fmaxf(out,behind);
            if (mv.hidden[w]) { for (int j=0;j<2;j++) state->off[w][j] *= .93f; continue; }
            /* (and it stays as it is then: it went a little way after him and turned to look past the user, ten degrees within eight ticks, and back within five) */
            if (w && behind>1 && behind>=out) { state->fled[w] = thrown = 1; continue; }
            state->fled[w] = out>free;
            const f32 k = out>free ? (free+.10f*gap*(1-expf((free-out)/(.10f*gap))))/out : 1;
            for (int j=0;j<2;j++) state->off[w][j] = state->fled[w] ? k*by[j] : 0;
        }
        const f32 dx = a[1].foot[0]-a[0].foot[0], dz = a[1].foot[2]-a[0].foot[2], bx = (a[1].base[0]-a[0].base[0])/fmaxf(1,gap), bz = (a[1].base[2]-a[0].base[2])/fmaxf(1,gap);
        const f32 apart = sqrtf(dx*dx+dz*dz), side = fabsf(dx*bz-dz*bx)/fmaxf(1,apart);
        state->across += gmm_bound((mv.hidden[0] || mv.hidden[1] || thrown ? 0 : mvc_soft((side-.55f)/.35f)*mvc_soft((apart/fmaxf(1,gap)-.12f)/.15f))-state->across,-.10f,.10f);
    }
    for (int w=0;w<(self ? 1 : 2);w++) {
        const f32 now = gmm_bound(mvc_stand(w)-state->stand[w],0,1.1f*a[w].h);
        state->rise[w] += gmm_bound(now-state->rise[w],-.02f*a[w].h,.05f*a[w].h);
        /* The same by what is drawn: a leap that is in the motion itself goes up fast, and the picture must not bob with it. */
        state->top[w] = mv.hidden[w] ? 0 : fmaxf(0,mvc_crown(w)-a[w].hang);
        const f32 high = state->top[w]>0 ? gmm_bound(state->top[w]-state->crown[w]-.05f*a[w].h,0,.9f*a[w].h) : 0;
        state->over[w] += gmm_bound(high-state->over[w],-.012f*a[w].h,.10f*a[w].h);
        /* A leap opens the view of both, up to the body's height and a half (the rest is a flight out of the picture), and
         * not at once: whoever drops in from the sky for the last ticks of its way comes into a still picture. A quick leap of
         * the script's own is known ahead: the picture is open by the time the head gets there (Storm Throw). */
        const f32 body = fmaxf(a[w].h,.12f*mvp.gap);                             /* (a small one is lifted as high as the others) */
        f32 up = mv.hidden[w] ? 0 : gmm_bound(a[w].foot[1]-a[w].base[1]-a[w].hang,0,1.5f*body);
        for (int n=1;n<20 && !mv.hidden[w] && f+n<MVP_PAST;n++)
            up = fmaxf(up,mvc_lifts[w][f+n]-.08f*body*n);
        state->leap[w] += gmm_bound(up-state->leap[w],-.08f*body,.08f*body);
        /* (from close by a small one, mvc_small, a step of that is half the way to it: by its own height there, and slowly down again) */
        const f32 tall = a[w].h+state->slow[w];
        state->slow[w] += gmm_bound(up-state->slow[w],-.06f*tall,.22f*tall);
    }
}
static int mvc_scene(MvcScene* s, const MvcState* state, const MvcActor* a, int self, f32 uf)
{
    const f32 across[3] = { a[1].base[0]-a[0].base[0], 0, a[1].base[2]-a[0].base[2] };
    for (int w=0;w<2;w++) {
        MvcOne* q = s->a+w;
        const f32 off[3] = { a[w].foot[0]-a[w].base[0], 0, a[w].foot[2]-a[w].base[2] };
        const int away = mv.hidden[w && !self]!=0 && (self || mvc_dot(off,off)>.0625f*mvc_dot(across,across));
        q->hang = a[w].hang;
        for (int j=0;j<3;j++) { q->base[j] = a[w].base[j]+(j==1 ? q->hang : 0); q->foot[j] = a[w].foot[j]; q->stand[j] = away ? q->base[j] : a[w].foot[j]; q->z[j] = a[w].z[j]; }
        if (!self && (away || state->fled[w])) for (int j=0;j<3;j+=2) q->stand[j] = a[w].base[j]+state->off[w][j/2];
        q->h = a[w].h; q->radius = a[w].radius; q->unit = a[w].unit; q->limb = a[w].limb;
    }
    s->self = self; s->uf = uf; s->n = 0;
    s->up = mvp.a[0].cm>0 ? mvp.a[0].height/mvp.a[0].cm : uf;      /* ours for a centimetre that the script lifts one of them */
    s->two = 0; s->out = 1; s->by.h = s->pal.h = 0; s->pals = 0;
    s->across = self ? 0 : state->across;
    for (int w=0;w<2;w++) { s->rise[w] = state->hat[w]+(self && w ? 0 : state->rise[w]); s->leap[w] = self && w ? 0 : state->leap[w]; s->slow[w] = self && w ? 0 : state->slow[w]; }
    memcpy(s->seen,state->seen,sizeof s->seen); memcpy(s->mate,state->mate,sizeof s->mate);
    s->with = self ? 0 : state->with;
    for (int w=0;w<2;w++) s->grown[w] = gmm_bound(mvp.a[self ? 0 : w].scale[1],1,2.1f);      /* (Bind squeezes it to twice its height) */
    s->floor = fminf(a[0].base[1],a[1].base[1]);
    mvc_fit_room(0,&s->room,&s->top);
    s->room = fmaxf(s->room,20); s->top = fmaxf(s->top,15);
    const int wide = self || (mv.flags&1) || mvd.wide;
    if (!self) {
        MvcBody* b = s->far+s->n++;
        for (int j=0;j<3;j++) b->foot[j] = s->a[1].base[j];
        b->h = a[1].h; b->r = a[1].radius; b->most = 0;
    }
    const f32 left[3] = { a[0].z[2], 0, -a[0].z[0] };
    MvcBody lost[2]; int nlost = 0, meant = 1;
    memcpy(s->amid,s->a[1].base,sizeof s->amid);
    for (int i=0;i<state->others;i++) {
        const f32* foot = state->other[i].foot;
        if (!state->other[i].side) {
            /* the partner: the camera keeps to the other side of the user */
            const f32 d[3] = { foot[0]-a[0].base[0], 0, foot[2]-a[0].base[2] };
            s->two = 1;
            for (int j=0;j<3;j++) s->pal.foot[j] = foot[j];
            s->pal.h = state->other[i].h; s->pal.r = state->other[i].r; s->pals = mvd.on && mvd_there(state->other[i].seq);
            s->out = mvc_dot(d,left)>0 ? 1 : -1;
            continue;
        }
        const f32 d[3] = { foot[0]-a[1].base[0], 0, foot[2]-a[1].base[2] };
        if (!self && mvc_dot(d,d)<1) continue;
        s->two |= !self || s->n;
        if (!wide) { memcpy(s->by.foot,foot,sizeof s->by.foot); s->by.h = state->other[i].h; s->by.r = state->other[i].r; }
        if (!self && mvd.on && mvd.wide) { meant++; for (int j=0;j<3;j+=2) s->amid[j] += (foot[j]-s->amid[j])/meant; }
        /* (two against two: whom the script hides is not in the picture, but tells a move on oneself where the other side is) */
        const int gone = mvd.on && !mvd_there(state->other[i].seq) && !mvd_due(state->other[i].seq);
        if (!wide || s->n>=3 || (gone && (!self || nlost>=2))) continue;
        MvcBody* b = gone ? lost+nlost++ : s->far+s->n++;
        for (int j=0;j<3;j++) b->foot[j] = foot[j];
        b->h = state->other[i].h; b->r = state->other[i].r; b->most = 0;
    }
    if (!s->n && nlost) { memcpy(s->far,lost,nlost*sizeof *lost); s->n = nlost; }
    if (self && s->n>1) {
        /* the one across the lane first */
        f32 best[2];
        for (int i=0;i<2;i++) {
            const f32 d[3] = { s->far[i].foot[0]-a[0].base[0], 0, s->far[i].foot[2]-a[0].base[2] };
            best[i] = fabsf(mvc_dot(d,left));
        }
        if (best[1]<best[0]) { const MvcBody b = s->far[0]; s->far[0] = s->far[1]; s->far[1] = b; }
    }
    if (!s->n) return 0;
    const f32 d[3] = { s->far[0].foot[0]-a[0].base[0], 0, s->far[0].foot[2]-a[0].base[2] };
    s->gap = mvd.wide ? mvp.gap : sqrtf(mvc_dot(d,d));
    if (!self && side_of_out(mv.user)==side_of_out(mv.tgt)) {
        /* between two partners: from the field's middle, not from the wall behind them */
        const f32 in[3] = { -a[0].base[0], 0, -a[0].base[2] };
        s->out = mvc_dot(in,left)<0 ? 1 : -1;
    }
    return s->gap>1;
}
