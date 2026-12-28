/* Ultra Sun's view of both (included by host/xd_zfx.inc; the views themselves are host/move_camera_play.inc's).
 * Its battles have one, as Sword's do: eye 460 214 -94, aim 0 67 209, lens 47 degrees, counted in centimetres from the
 * user, with the other one at 400. Nearly every move starts in it, and many go back to it at their end. XD's lane is
 * nearly three times as long beside the same bodies, and what fits the lane there shows two dots in an empty hall here. So
 * that one pose is fitted round the two as they stand, seen from the script's side; the script's glide out of it, or into
 * it, starts or ends there and keeps its own time. Every other pose of a track is left as it is. */
static f32 mvu_off(int k)
{
    static const f32 base[6] = { 460,214,-94, 0,67,209 };
    const u8* key = zfx.cameras+32*k;
    f32 d = 0;
    for (int i=0;i<6;i++) { const f32 e = dxh_bef(key+4+4*i)-base[i]; d += e*e; }
    return fmaxf(0,sqrtf(d)-8);                                          /* (some scripts are a few centimetres beside it) */
}
static int mvu_cut(int k) { return k<=0 || dxh_be16(zfx.cameras+32*k+2)&1; }
/* The tick f on a glide between the battle's view and another one. from: the tick of the battle's view next to it; to: the tick
 * at which the other view is reached; the part of the way at a tick is mvu_off there over `far`. 0: it is on no such glide. */
typedef struct { int from, to; f32 far; } MvuGlide;
static int mvu_glide(int f, MvuGlide* g)
{
    const int n = (int)zfx.ncam;
    for (int way=1;way>=-1;way-=2) {                                         /* 1: away from the battle's view, -1: back to it */
        int k = f;
        f32 d = mvu_off(k);
        while (d>0) {
            const int next = k-way;
            if (next<0 || next>=n || mvu_cut(way>0 ? k : next) || mvu_off(next)>d-.01f) break;
            d = mvu_off(k = next);
        }
        if (d>0) continue;
        g->from = k; d = mvu_off(k = f);
        for (;;) {
            const int next = k+way;
            if (next<0 || next>=n || mvu_cut(way>0 ? next : k) || mvu_off(next)<d+.01f) break;
            d = mvu_off(k = next);
        }
        g->to = k; g->far = d;
        return 1;
    }
    return 0;
}
/* where one stands: at home while the script hides him, and never under the floor (zshot_gone) */
static f32 mvu_foot(int w, int j)
{
    const f32 at = zfx.shown[w] ? zfx.p[2*w][j] : zfx.home[2*w][j];
    return j==1 ? fmaxf(at,zfx.home[2*w][1]) : at;
}
/* How far head and trunk of either have risen above the height that frames it: one that rears up or leaps in its own motion.
 * Only with COLO_MOVES_FX_HEADS=1 (as mvc_crown). */
static struct { int last; gptr actor[2]; f32 crown[2], over[2], hang[2], h[2]; } mvu_up;      /* (hang, h: mvc_hang) */
static void mvu_rise(int f)
{
    extern f32 colo_model_fit(gptr model, const f32* d, f32 fov, f32 high, f32 wide, f32* at, f32 limbs, u32 how);
    const int fresh = f<mvu_up.last || !f || mvu_up.actor[0]!=zfx.actor[0] || mvu_up.actor[1]!=zfx.actor[1];
    if (!fresh && f==mvu_up.last) return;
    const f32 steps = fresh ? 0 : fminf(4,(f32)(f-mvu_up.last));
    const char* on = getenv("COLO_MOVES_FX_HEADS");
    for (int w=0;w<2;w++) {
        f32 h = zfx.heights[w], tall;
        if (fresh) {
            mvu_up.hang[w] = zfx.actor[w] ? mvc_hang(w,zfx.actor[w],h,&tall) : 0;
            mvu_up.h[w] = mvu_up.hang[w]>0 ? mvc_floats(h,tall) : h;
        }
        h = mvu_up.h[w];
        f32 at[3] = { mvu_foot(w,0), mvu_foot(w,1)+mvu_up.hang[w], mvu_foot(w,2) };
        const f32 top = on && *on=='1' && zfx.actor[w] && zfx.shown[w] ? .01f*colo_model_fit(zfx.actor[w],zfx.forward,1.14588f,1,1000,at,0,0) : 0;
        if (fresh) { mvu_up.crown[w] = top>h && top<2*h ? top : h; mvu_up.over[w] = 0; }
        const f32 want = top>0 ? gmm_bound(top-mvu_up.crown[w]-.05f*h,0,.9f*h) : 0;
        mvu_up.over[w] += gmm_bound(want-mvu_up.over[w],-.012f*h*steps,.10f*h*steps);
        mvu_up.actor[w] = zfx.actor[w];
    }
    mvu_up.last = f;
}
/* the two, and who else stands there: the partner's side is not the camera's, a move for both foes shows both */
static int mvu_scene(MvcScene* s, f32* side)
{
    memset(s,0,sizeof *s);
    for (int w=0;w<2;w++) {
        MvcOne* q = s->a+w;
        for (int j=0;j<3;j++) {
            q->base[j] = zfx.home[2*w][j];
            q->foot[j] = q->stand[j] = mvu_foot(w,j);
            q->z[j] = j==1 ? 0 : w ? -zfx.forward[j] : zfx.forward[j];
        }
        q->hang = mvu_up.hang[w]; q->base[1] += q->hang; q->foot[1] += q->hang; q->stand[1] += q->hang;
        q->h = mvu_up.h[w]; q->radius = zfx.radius[w]; q->unit = zfx.unit;
        s->grown[w] = 1; s->rise[w] = 0;
        memcpy(s->seen[w],q->foot,sizeof s->seen[w]); memcpy(s->mate[w],q->foot,sizeof s->mate[w]);
    }
    const MvcOne *u = s->a, *t = s->a+1;
    s->gap = 400*zfx.unit; s->uf = s->up = s->gap/1400; s->out = 1;
    s->floor = fminf(u->base[1]-u->hang,t->base[1]-t->hang);
    mvc_fit_room(0,&s->room,&s->top);
    s->room = fmaxf(s->room,20); s->top = fmaxf(s->top,15);
    memcpy(s->far[0].foot,t->base,sizeof s->far[0].foot);
    s->far[0].h = t->h; s->far[0].r = t->radius; s->n = 1;
    const f32 left[3] = { u->z[2], 0, -u->z[0] };
    for (int i=0;i<4 && !zfx.field;i++) {                                        /* (on the move's own field there are only the two) */
        f32 foot[3], h, r;
        /* (not these two themselves: one that is a step from home was taken for the user's partner, and the view of both changed sides of the
         * lane from one picture to the next; Sky Drop, as he lands) */
        const gptr seq = rd32(0x80478170u+16*(i/2)+4+4*(i&1));
        if (seq==zfx.seq[0] || seq==zfx.seq[1] || !mvc_place(i,foot,&h,&r)) continue;
        const f32 a[3] = { foot[0]-u->base[0], 0, foot[2]-u->base[2] }, b[3] = { foot[0]-t->base[0], 0, foot[2]-t->base[2] };
        if (mvc_dot(a,a)<1 || mvc_dot(b,b)<1) continue;
        s->two = 1;
        if (mvc_dot(a,a)<mvc_dot(b,b)) {                                       /* the user's partner */
            *side = mvc_dot(a,left)>0 ? -1 : 1;
            memcpy(s->pal.foot,foot,sizeof foot); s->pal.h = h; s->pal.r = r;
        }
        else if (mv.flags&1 && s->n<3) {
            memcpy(s->far[s->n].foot,foot,sizeof foot);
            s->far[s->n].h = h; s->far[s->n++].r = r;
        }
        else { memcpy(s->by.foot,foot,sizeof foot); s->by.h = h; s->by.r = r; }
    }
    if (s->two) s->out = -*side;     /* two against two: the outer side of the user, which mvc_pair keeps the view of both on */
    return s->gap>1;
}
/* Sky Drop's first turn (usview_lift): from tick 70 on, as the ball closes round the two, the lens draws back to the script's own place, and
 * from 86 on it turns after the ball, which leaves the script's picture at the top. It stays where it stood at 104. */
static void zshot_rise(f32* by, int mine, int less, u32 f);
/* how much higher zfx_camera would lift the script's view of that tick than it does that of this one */
static void mvu_lift(int tick, f32 more[3])
{
    f32 now[3];
    zshot_rise(now,-1,0,zfx.frame);
    zshot_rise(more,-1,0,(u32)tick);
    for (int j=0;j<3;j++) more[j] -= now[j];
}
static f32 mvu_ball(f32* eye, f32* at, int f)
{
    const f32 back = mvc_soft((f-68)/18.f), t = mvc_soft((f-86)/16.f);
    f32 more[3], q[3], now[3];
    if (t>0) {
        if (f>104) zfx_world(eye,zfx.cameras+32*104+4);
        mvu_lift(f>104 ? 104 : f,more);
        zshot_rise(now,-1,0,zfx.frame);                      /* (zfx_camera adds this to eye and aim) */
        usview_ball(q);
        for (int j=0;j<3;j++) eye[j] += more[j];
        q[1] -= .06f*mvc_length(q,eye);                      /* (it stands a little over the middle) */
        for (int j=0;j<3;j++) at[j] += t*(q[j]-now[j]-at[j]);
    }
    return back;
}
/* A move on oneself begins in the view of both, too: the user stands at its edge there, nobody across from it, and the glide to the
 * script's next view goes close past it. So it begins in that one, seen from as far round as the eye can follow. */
static void mvu_alone(f32* eye, f32* at, f32* fov, int f, int n)
{
    MvuGlide g = { 0,0,0 };
    int k = f;
    while (k<n-1 && mvu_off(k)<=0 && !mvu_cut(k+1)) k++;
    if (mvu_off(k)<=0) for (k=f;k>0 && mvu_off(k)<=0 && !mvu_cut(k);) k--;       /* (the one it came back from) */
    if (mvu_off(k)<=0 || !mvu_glide(k,&g)) return;
    MvcPose to, from, now;
    f32 a[3], e[3];
    const u8 *key = zfx.cameras+32*g.to, *both = zfx.cameras+32*g.from;
    zfx_world(to.eye,key+4); zfx_world(to.at,key+16);
    zfx_world(e,both+4); zfx_world(a,both+16);
    to.lens = dxh_bef(key+28); to.subject = 0;
    if (!(to.lens>=5 && to.lens<=105)) return;
    f32 turn = atan2f(e[0]-a[0],e[2]-a[2])-atan2f(to.eye[0]-to.at[0],to.eye[2]-to.at[2]);
    while (turn>3.14159265f) turn -= 6.2831853f;
    while (turn<-3.14159265f) turn += 6.2831853f;
    turn = gmm_bound(.5f*turn,-.7f,.7f);
    const f32 x = to.eye[0]-to.at[0], z = to.eye[2]-to.at[2];
    from = to;
    from.eye[0] = to.at[0]+x*cosf(turn)+z*sinf(turn);
    from.eye[2] = to.at[2]-x*sinf(turn)+z*cosf(turn);
    MvcScene s;
    memset(&s,0,sizeof s);
    mvc_swing(&s,&from,&to,gmm_bound(mvu_off(f)/g.far,0,1),&now);
    memcpy(eye,now.eye,sizeof now.eye); memcpy(at,now.at,sizeof now.at); *fov = now.lens;
}
/* The tick at which a move strikes that is in the battle's view then, or comes back to it with the blow; else -1. */
static int mvu_strikes(int n)
{
    const int hit = (int)zfx.hit;
    for (int k=hit;k>0 && k<n && k<=hit+8;k++) {
        if (mvu_off(k)>0) continue;
        while (k+1<n && !mvu_cut(k+1) && mvu_off(k+1)<=0) k++;
        return k-hit>=16 ? hit : -1;
    }
    return -1;
}
static int mvu_past;                                         /* past a cut of its own: the script's other view stands already */
/* What hurts at a turn's end (Clamp, Nightmare) is about its target alone, but the script glides to him out of the view of both, or back into it, and in our lane
 * the other one stood large before the picture then, with his back to it. So the picture begins where the script looks at the target (at 400), and stays
 * there at its end. 1: this tick is not the script's own */
static int mvu_hurt(f32* eye, f32* at, f32* fov, int f, int n)
{
    for (int d=0;d<n;d++) for (int way=1;way>=-1;way-=2) {
        const int k = f+way*d;
        if (k<0 || k>=n || dxh_bef(zfx.cameras+32*k+24)<360) continue;
        if (!d) return 0;
        zfx_world(eye,zfx.cameras+32*k+4); zfx_world(at,zfx.cameras+32*k+16);
        *fov = dxh_bef(zfx.cameras+32*k+28);
        return 1;
    }
    return 0;
}
/* A script that comes back to the view of both in its very last ticks (Judgment, Revelation Dance): where that way has to be a cut, half way on it, the view of
 * both stood for three to nine ticks, a picture of its own between the move and what follows. So the other view stays to the end there.
 * The tick from which that is so (g: that way), or n */
static int mvu_late(int n, MvuGlide* g)
{
    int k = n-1, half;
    while (k>0 && mvu_off(k)<=0 && !mvu_cut(k)) k--;
    if (!zfx.ordinary || mvu_off(k)<=0 || !mvu_glide(k,g) || g->from<g->to) return n;
    for (half=g->to;half<g->from && mvu_off(half)>=.5f*g->far;) half++;
    return n-half<20 ? g->to : n;
}
/* How much of the view of both holds: 1 all of it, less on a glide out of it or into it, 0 none, the script's own view stands.
 * cut: set where this makes one of its own out of a glide */
static f32 mvu_view(f32* eye, f32* at, f32* fov, int* cut)
{
    mvu_past = 0;
    const int n = (int)zfx.ncam, f = (int)zfx.frame<n ? (int)zfx.frame : n-1;
    MvuGlide g = { 0,0,0 };
    if (n<2 || dmh_off("COLO_MOVES_FX_USUM_BOTH")) return 0;
    const int own = zfx.ordinary && zfx.tall[0]>0;       /* (a row with the script's own shots) */
    if (own && zfx.id==30507 && n==160) { const f32 back = mvu_ball(eye,at,f); if (back>0) return back; }
    /* (its second turn: the target comes down in a picture that looks half a metre over the floor until two ticks after the blow) */
    if (own && zfx.id==20507 && f>=114 && f<122) at[1] -= 58*zfx.unit*fminf(1,(122-f)/6.f);
    if (mvfx_about && !dmh_off("COLO_TURN_VIEWS")) { mvu_past = mvu_hurt(eye,at,fov,f,n); return 0; }
    if (zfx.seq[0]==zfx.seq[1]) { if (own) mvu_alone(eye,at,fov,f,n); return 0; }
    mvu_rise(f);
    const f32 off = mvu_off(f);
    const int late = f>=mvu_late(n,&g);
    if (!late && off>0 && !mvu_glide(f,&g)) return 0;
    MvcScene s;
    f32 side = 1, hold = 1;
    if (!mvu_scene(&s,&side)) return 0;
    /* Spotlight: the glove over the user points up, its trail goes to 1.55 of his height (host/xd_move_usum.inc) */
    if (mv.nat==671) s.rise[0] = .56f*(s.a[0].hang+s.a[0].h)*gmm_progress(f,2,16)*(1-gmm_progress(f,78,92));
    /* a blow that falls in this view: the target comes near for it, a fifth of the picture high as it stands in our lane */
    const MvcPlay none = { 0,0,0,0,(s16)(zfx.ordinary ? mvu_strikes(n) : -1),40 };
    const MvcKey battle = { 0,0,MVK_BOTH,0,0,0,0,63,42,0,{ (s16)(807*side),258,-532 },{ 0,0,0 } };
    MvcPose both = mvc_pair(&s,&battle,f,&none), pose = both;
    f32 by[3] = { 0,0,0 };
    if (off>0 || late) {
        /* the other view, and whom it shows */
        const u8* key = zfx.cameras+32*g.to;
        MvcPose other;
        zfx_world(other.eye,key+4);
        zfx_world(other.at,key+16);
        other.lens = dxh_bef(key+28);
        if (!(other.lens>=5 && other.lens<=105)) return 0;
        other.subject = -1;
        for (int w=0;w<2;w++) {
            const f32 x = other.at[0]-s.a[w].base[0], z = other.at[2]-s.a[w].base[2];
            if (x*x+z*z<zfx.unit*zfx.unit*110*110) other.subject = w;
        }
        MvcPose was = both, now = both;
        int jump = 0;
        for (int k=g.from;k!=g.to && !jump;was=now) {
            k += g.to>g.from ? 1 : -1;
            const f32 t = mvu_off(k)/g.far;
            mvc_swing(&s,&both,&other,t,&now);
            jump = mvc_jumps(&s,&both,&other,&was,&now,t,14.f);
        }
        const f32 t = off/g.far;
        if (!jump) { mvc_swing(&s,&both,&other,t,&pose); hold = fmaxf(0,1-t); }
        else {
            /* a cut half way; on its far side the script's other view, with a little of the glide's own motion: its way there
             * leads over bare floor in our longer lane, or close past somebody */
            if (!late && f>0 && (mvu_off(f-1)>=.5f*g.far)!=(t>=.5f)) *cut = 1;
            if (late || t>=.5f) {
                f32 more[3];
                mvu_lift(g.to,more);
                for (int j=0;j<3;j++) {
                    at[j] = other.at[j]+more[j];
                    eye[j] = other.eye[j]+more[j]+(late ? 0 : .25f*(1-t))*(other.eye[j]-other.at[j]);
                }
                *fov = other.lens;
                mvu_past = 1;
                return 0;
            }
            /* and on this side it stands still: zfx_camera adds what the script's glide makes of the heights, and the picture sank to the floor */
            if (!zfx.field) zshot_rise(by,-1,0,zfx.frame);                       /* (not on the move's own field: only the script's shot rises there) */
        }
    }
    MvcCrest crest[2];
    for (int w=0;w<2;w++) {
        memcpy(crest[w].foot,s.a[w].foot,sizeof crest[w].foot);
        crest[w].crown = mvu_up.crown[w]; crest[w].over = mvu_up.over[w]+fminf(mvu_up.over[w],.05f*s.a[w].h); crest[w].there = zfx.shown[w];
    }
    mvc_crests(&pose,crest,2);
    for (int j=0;j<3;j++) { eye[j] = pose.eye[j]-by[j]; at[j] = pose.at[j]-by[j]; }
    *fov = pose.lens;
    return hold;
}
