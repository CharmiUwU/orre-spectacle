/* A giant in the pictures of an ordinary move.
 *
 * Sword's giants stand 1,880 cm away, anybody else 440, and its lens has all that way to itself. Ours stand in the row of the others, 60 to 110
 * units high on a field of 110 by 110, in arenas that are no wider than two of them: a place of the script that lies before an ordinary target lies in a giant's belly,
 * and the view past the user has the user's own giant partner before it. The walls' rule (mvc_settle) then takes the lens to wherever there is room, tick by tick.
 *
 * So every shot of ours with a giant about is looked at before it is played. The move's camera is run through once beforehand anyhow (host/move_timing.inc); for every
 * fourth tick of that is noted the view that was meant, the one that the walls have left of it, and where the two stand. As the move begins it is counted, from cut to
 * cut, by places that stand evenly for everybody's skin (host/xd/modelhull.inc; a giant's as he will stand at that tick, and the red clouds that go round him then), what
 * the picture has: whether the one that it is about is in it, a giant with his head or most of his body, and with as much of him as the script means to show; whether another hides him; how much is taken by a giant's parts
 * right before the lens (the staff of notes that turns round Lapras), or by all of him; whether anybody is in it at all; and how far the walls' rule makes the lens wander. Then
 *   a shot that has all that, and is calm, stays as it is;
 *   where only a part of one is spoiled the lens leaves that out: from the last right view it goes to the next one evenly, or it cuts to it (mgv_bridge);
 *   another one is the script's own seen from elsewhere: turned as a whole, from nearer by with a wider lens or from farther off with a narrower one; or, for one whom it had
 *   the lens inside of, from as near as shows his upper part, or all of him, in the script's direction and with its movement (mgv_rough, mgv_fine). One turn for all of the
 *   shot, so that nothing in it moves but what the script moves;
 *   or, where the room ends right behind the one past whose shoulder the script looks, past it from beside him, and from there with the script to the other one (mgv_past, mgv_passes);
 *   where none is right for all of it, the cheapest line from one to another (mgv_line);
 *   and a giant who takes no part and whom no view gets past is out of that shot (mgv_veils).
 * Where all of a giant is in it but his face, a little over the upper edge, the lens becomes that much wider and looks up (mgv_lifts).
 *
 * COLO_MOVES_FX_GIANTS=0: as before. COLO_MOVES_FX_GIANTS_SWAY=0: with every giant as he stands when the move begins, and without his clouds. */
enum { MGV_SKIN = 192, MGV_FEW = 48, MGV_ACROSS = 28, MGV_DOWN = 21, MGV_BODIES = 5, MGV_NODES = 240, MGV_TICKS = 900, MGV_SHOTS = 40, MGV_LOOKS = 6, MGV_BEST = 5, MGV_POINTS = 64, MGV_APART = 20, MGV_STRAY = 20, MGV_THIN = 9, MGV_LIFT = 12, MGV_EVEN = 24, MGV_POSES = 12, MGV_SWAYS = 4 };
/* MGV_APART: ticks that a view stands at least before the next cut; MGV_STRAY: degrees that the lens goes in a shot for the walls' sake, more than that is looked at;
 * MGV_LIFT: degrees that the upper edge goes up for a giant's face at most, MGV_EVEN: ticks before and after over which that is evened out;
 * MGV_POSES: of one round of the motion that a giant waits in, MGV_SWAYS: for so many giants */
typedef struct { f32 p[2*MGV_SKIN][3], head[3], peak[3], ring[6]; } MgvPose;       /* ring: of his clouds (host/gen8_dmxcloud.inc, dmcl_ring) */
typedef struct {
    gptr seq; int giant, more, n, all, trunks[2];        /* more: a further target of the move */
    f32 p[2*MGV_SKIN][3], wide[2];       /* places that stand evenly for its skin: n of them for a quick look, and as many between those; and how far round it each stands for */
    u8 trunk[2*MGV_SKIN], thin[2*MGV_SKIN];      /* (of its head and trunk; on something thin, as the staff of notes round Lapras is: one sees through between its lines) */
    f32 feet[3], mid[3], head[3], peak[3], top, reach, ahead[2];      /* head: the topmost of those places, peak: the highest place of all of a giant (few of them lie on Lapras' small head, and none on her horn) */
    u16 from[2*MGV_SKIN];                /* (which of the skin's places each is) */
    const MgvPose* sway; f32 at, by;     /* a giant's places in each pose of the round, how far on in it (in poses) he is as the move begins, and by how much a tick. NULL: as he stands now */
    f32 ring[6]; int cloud;              /* his clouds, and the frame of their motion as the move begins (-1: he has none) */
} MgvBody;
typedef struct { f32 eye[3], at[3], lens; } MgvView;
typedef struct { int f, subject, ever; u32 on, who; f32 off[2][3], turn[2], ask[MGV_BODIES], own[MGV_BODIES], tall[MGV_BODIES], all[MGV_BODIES], right; MgvView m, p; f32 lift; } MgvNode;
/* turn: by how much the move turns the two about their own feet by then. who: (bits) who has to be in it if they are fitted into it. m: as it was meant, p: as it is, and how right that is; own: how much of each the script's view itself has behind another, or of a giant his back; tall: how high he is in it; all: how much of him is; lift: mgv_lifts */
typedef struct { f32 fill, near, in, trunk, least, mid, tall, hid, veiled, over, peak, line[MGV_ACROSS]; int head; } MgvSee;     /* veiled: by a giant; over: how far up his topmost place is, 1 the upper edge (0: in the lower half, or beside the picture), peak: the same with the tip of a horn or a crest; line: how near a giant's outer parts come in each column */
typedef struct { int from, to, n0, n1, ours, view; } MgvShot;        /* its ticks, its nodes; ours: the views of these are in `view` from there on */
static struct {
    u32 of, off; int run, ticks, made, self, nodes, bodies, shots, views, blow, close, asks;  /* off: (bits) as if these were not there; close: by all the places; asks: only to know */
    f32 uf, floor, room, top;
    MgvBody body[MGV_BODIES];            /* the user, the target (none for a move on oneself), whoever else is there */
    MgvNode node[MGV_NODES];
    MgvShot shot[MGV_SHOTS];
    MgvView view[MGV_NODES];
    f32 step[MGV_TICKS+1];
    u8 cut[MGV_TICKS], here[MGV_NODES];  /* cut: at these ticks a view begins that does not come from the one before; here: the same for the views that are being weighed, inside a shot */
    MvcPose last;
} mgv;
static int mgv_on(void) { return !dmh_off("COLO_MOVES_FX_GIANTS"); }
static int mgv_ahead(void) { return mgv.of && mgv.of==mv.started && !mgv.made; }
static int mgv_lively(void) { return !dmh_off("COLO_MOVES_FX_GIANTS_SWAY"); }
static MgvPose mgv_sway[MGV_SWAYS][MGV_POSES];

/* (two thirds of what a place stands for: at the outline half of it would lie beyond that, but there must be no gaps to look through. Those under the floor do not count) */
static void mgv_skin(MgvBody* q, const f32* s, int m, f32 wide, f32 under)
{
    const int most = q->giant ? MGV_SKIN : MGV_FEW, step = (m+most-1)/most;
    q->n = q->all = 0; q->top = q->reach = 0;
    for (int c=0;c<3;c++) q->mid[c] = 0;
    for (int half=0;half<2 && half<step;half++) {
        for (int j=half*(step/2);j<m && q->all<(half+1)*most;j+=step) {
            if (s[3*j+1]<under) continue;
            f32* p = q->p[q->all];
            q->from[q->all++] = (u16)j;
            for (int c=0;c<3;c++) { p[c] = s[3*j+c]; q->mid[c] += p[c]; }
            if (p[1]-q->feet[1]>q->top) { q->top = p[1]-q->feet[1]; memcpy(q->head,p,sizeof q->head); }
            q->reach = fmaxf(q->reach,hypotf(p[0]-q->feet[0],p[2]-q->feet[2]));
        }
        if (!half) q->n = q->all;
        q->wide[half] = q->wide[1] = .66f*wide*sqrtf(half ? .5f*step : (f32)step);
    }
    for (int c=0;c<3;c++) q->mid[c] /= fmaxf(1,(f32)q->all);
    memcpy(q->peak,q->head,sizeof q->peak);
    /* (on a surface a dozen others lie within twice the distance from one to the next, on a line two or three) */
    const f32 by = 5.4f*q->wide[1];
    memset(q->thin,0,sizeof q->thin);
    for (int i=0;i<q->all && q->giant;i++) {
        int near = -1;
        for (int j=0;j<q->all && near<MGV_THIN;j++) {
            const f32 a = q->p[j][0]-q->p[i][0], b = q->p[j][1]-q->p[i][1], c = q->p[j][2]-q->p[i][2];
            near += a*a+b*b+c*c<by*by;
        }
        q->thin[i] = near<MGV_THIN;
    }
}
/* A giant does not stand still. Lapras sways by nine units, Centiskorch's body winds through the air: a lens that was clear of him as the move began has him right before it a second later. He waits in a
 * motion that goes round, whose clock is known: so he is put into some poses of it for a moment (as host/xd/bodystill.inc does for the battle's own views), and each view is looked at with the pose
 * that he will be in at its tick. slot: his row in mgv_sway; m: the places of his skin */
static void mgv_sways(MgvBody* q, gptr model, int slot, int m)
{
    extern const f32* colo_model_skin(gptr model, int* n, f32* wide);
    extern int colo_model_crown(gptr model, f32* at);
    extern f32 colo_model_joint_radius(void* model), GSmodelGetAnimFrame(gptr model), GSmodelGetAnimRate(gptr model);
    extern void GSmodelSetAnimFrame(gptr model, f32 frame);
    static struct { gptr model; u32 of; int is; } had[MGV_SWAYS];
    const f32 frames = rdf32(model+0x88), rate = GSmodelGetAnimRate(model);
    q->sway = NULL;
    if (rd8(q->seq+0x52) || (rd32(model)&0x84u)!=4u || rd32(model+0x74)!=1 || rd32(model+0x78)!=rd32(rd32(q->seq+0x9C)+0x90) || !(frames>=8 && frames<4000) || !(rate>0 && rate<8)) return;
    const f32 at = GSmodelGetAnimFrame(model);
    if (had[slot].model!=model || had[slot].of!=mv.started) {                      /* (the move's camera may be run through twice) */
        struct timespec from, to;
        clock_gettime(CLOCK_THREAD_CPUTIME_ID,&from);
        had[slot].model = model; had[slot].of = mv.started; had[slot].is = 1;
        for (int i=0;i<MGV_POSES && had[slot].is;i++) {
            MgvPose* w = mgv_sway[slot]+i;
            int n = 0;
            f32 wide;
            GSmodelSetAnimFrame(model,frames*((f32)i+.5f)/MGV_POSES);
            (void)colo_model_joint_radius(G(model));                             /* (every joint's matrix as of now) */
            const f32* s = colo_model_skin(model,&n,&wide);
            if (!s || n!=m) { had[slot].is = 0; break; }
            if (q->cloud>=0 && !dmcl_ring(model,w->ring)) memcpy(w->ring,q->ring,sizeof w->ring);
            w->head[1] = -1.e9f;
            for (int j=0;j<q->all;j++) {
                memcpy(w->p[j],s+3*q->from[j],sizeof w->p[j]);
                if (w->p[j][1]>w->head[1]) memcpy(w->head,w->p[j],sizeof w->head);
            }
            if (!colo_model_crown(model,w->peak)) memcpy(w->peak,w->head,sizeof w->peak);
        }
        GSmodelSetAnimFrame(model,at);
        (void)colo_model_joint_radius(G(model));
        clock_gettime(CLOCK_THREAD_CPUTIME_ID,&to);
        if (mvfx_log()) colo_log("moves camera: move-%u: a giant's round of %.0f frames at %.2f a tick, he is at %.1f: %s, %.2f ms\n",mv.nat,(double)frames,(double)rate,(double)at,had[slot].is ? "known" : "not known",
                                 1.e3*(double)(to.tv_sec-from.tv_sec)+1.e-6*(double)(to.tv_nsec-from.tv_nsec));
    }
    if (!had[slot].is) return;
    q->sway = mgv_sway[slot]; q->at = at/frames*MGV_POSES; q->by = rate/frames*MGV_POSES;
}
static const MgvPose* mgv_pose(const MgvBody* b, int f)
{
    const f32 at = b->at+b->by*(f32)f;
    return b->sway+(int)gmm_bound(at-MGV_POSES*floorf(at/MGV_POSES),0,MGV_POSES-1);
}
static void mgv_measure(int self)
{
    extern const f32* colo_model_skin(gptr model, int* n, f32* wide);
    extern int colo_model_crown(gptr model, f32* at);
    DcBody b[DC_BODIES];
    const int n = dc_bodies(b);
    int more = 2, slot = 0;
    for (int k=0;k<MGV_BODIES;k++) mgv.body[k].n = mgv.body[k].all = 0;
    for (int i=0;i<n;i++) {
        const int k = b[i].seq==mvp.a[0].seq ? 0 : !self && b[i].seq==mvp.a[1].seq ? 1 : mvd.on && more<MGV_BODIES ? more++ : -1;
        if (k<0) continue;
        MgvBody* q = mgv.body+k;
        int m = 0;
        f32 wide = 0;
        const f32* s = colo_model_skin(b[i].model,&m,&wide);
        if (!s || m<12) { s = b[i].p[0]; m = DC_POINTS; wide = .16f*fmaxf(b[i].hi[1]-b[i].lo[1],b[i].hi[0]-b[i].lo[0]); }
        q->seq = b[i].seq; q->giant = b[i].giant; q->more = 0;
        for (int j=0;j<mvd.n && mvd.on;j++) q->more |= mvd.more[j].a.seq==b[i].seq;
        for (int j=0;j<3;j++) q->feet[j] = b[i].feet[j];
        q->ahead[0] = sinf(b[i].face); q->ahead[1] = cosf(b[i].face);
        mgv_skin(q,s,m,wide,b[i].feet[1]-.02f*b[i].hi[1]);
        if (q->giant && s!=b[i].p[0]) (void)colo_model_crown(b[i].model,q->peak);
        q->sway = NULL; q->cloud = -1;
        if (!q->giant || !mgv_lively()) continue;
        if (dmcl.low && dmcl.frames && dxa_shown(b[i].model,0)>.5f && dmcl_ring(b[i].model,q->ring)) q->cloud = dmcl_frame(b[i].model);
        if (s!=b[i].p[0] && slot<MGV_SWAYS) mgv_sways(q,b[i].model,slot++,m);
    }
    mgv.bodies = more;
}
static void mgv_trunks(void)
{
    for (int k=0;k<mgv.bodies;k++) {
        MgvBody* b = mgv.body+k;
        b->trunks[0] = b->trunks[1] = 0;
        for (int i=0;i<b->all;i++) b->trunks[i>=b->n] += b->trunk[i] = b->p[i][1]-b->feet[1]>.25f*b->top && hypotf(b->p[i][0]-b->mid[0],b->p[i][2]-b->mid[2])<.6f*b->reach;
        b->trunks[1] += b->trunks[0];
    }
}
/* one place on the grid: a disc with its radii, by the nearest that covers each field */
static void mgv_disc(f32 (*g)[MGV_ACROSS], f32 cx, f32 cy, f32 hx, f32 hy, f32 z)
{
    if (!(cx+hx>=0 && cx-hx<=MGV_ACROSS-1 && cy+hy>=0 && cy-hy<=MGV_DOWN-1)) return;
    const int y0 = (int)ceilf(fmaxf(0,cy-hy)), y1 = (int)fminf(MGV_DOWN-1,cy+hy);
    for (int gy=y0;gy<=y1;gy++) {
        const f32 ey = (gy-cy)/hy, half = hx*sqrtf(fmaxf(0,1.1f-ey*ey));
        const int x0 = (int)ceilf(fmaxf(0,cx-half)), x1 = (int)fminf(MGV_ACROSS-1,cx+half);
        for (int gx=x0;gx<=x1;gx++) g[gy][gx] = fminf(g[gy][gx],z);
    }
}
static const f32* mgv_off(const MgvNode* q, int k) { static const f32 still[3]; return k<2 ? q->off[k] : still; }
static void mgv_turned(f32 by, f32* v)
{
    const f32 c = cosf(by), s = sinf(by), x = v[0];
    v[0] = c*x+s*v[2]; v[2] = c*v[2]-s*x;
}
/* The same for looking at his skin: a giant is turned to the one who attacks him, on the field of four by 20 to 45 degrees, and Lapras' head is 24 units from where it was then. His places are kept
 * as he stands, so it is the lens that goes round him: where it is to him, `eye` less this */
static const f32* mgv_seen(const MgvNode* q, int k, const f32* eye)
{
    static f32 to[3];
    const f32* off = mgv_off(q,k);
    const MgvBody* b = mgv.body+k;
    if (k>1 || !b->giant || fabsf(q->turn[k])<.01f) return off;
    f32 d[3] = { eye[0]-off[0]-b->feet[0], 0, eye[2]-off[2]-b->feet[2] };
    mgv_turned(-q->turn[k],d);
    to[0] = eye[0]-b->feet[0]-d[0]; to[1] = off[1]; to[2] = eye[2]-b->feet[2]-d[2];
    return to;
}
/* what a picture has of all of them: at a quick look, as long as ways are tried, or by all the places (mgv.close), before one of them is taken: of a thousand views the one that
 * seems the best is easily one that the quick look is wrong about. How far each of them reaches in it is held on a grid, by the nearest of its places there */
static void mgv_look(const MgvNode* q, const MgvView* v, MgvSee* s)
{
    static f32 grid[MGV_BODIES][2][MGV_DOWN][MGV_ACROSS], at[MGV_BODIES][3][2*MGV_SKIN+2];     /* (what is solid of it, what is thin) */
    f32 axes[3][3];
    const f32 ty = tanf(v->lens*.00872664626f), tx = ty*dc_aspect();
    const u32 on = q->on&~mgv.off;
    dc_axes(v->eye,v->at,axes[0],axes[1],axes[2]);
    for (int k=0;k<mgv.bodies;k++) if (on>>k&1) {
        const MgvBody* b = mgv.body+k;
        const f32 *off = mgv_seen(q,k,v->eye), e[3] = { v->eye[0]-off[0], v->eye[1]-off[1], v->eye[2]-off[2] };
        f32 r[3], u[3], w[3];
        memcpy(r,axes[0],sizeof r); memcpy(u,axes[1],sizeof u); memcpy(w,axes[2],sizeof w);
        if (off!=mgv_off(q,k)) { mgv_turned(-q->turn[k],r); mgv_turned(-q->turn[k],u); mgv_turned(-q->turn[k],w); }
        f32 *x = at[k][0], *y = at[k][1], *z = at[k][2], least = 1.e12f, low = 9, high = -9, md = 0;
        const int n = mgv.close ? b->all : b->n, trunks = b->trunks[mgv.close];
        const MgvPose* now = b->sway ? mgv_pose(b,q->f) : NULL;
        const f32 (*skin)[3] = now ? now->p : b->p, *head = now ? now->head : b->head, *peak = now ? now->peak : b->peak;
        for (int i=0;i<=n+1;i++) {
            const f32 *p = i<n ? skin[i] : i==n ? head : peak, a = p[0]-e[0], c = p[1]-e[1], d = p[2]-e[2];
            z[i] = a*w[0]+c*w[1]+d*w[2]; x[i] = a*r[0]+c*r[1]+d*r[2]; y[i] = a*u[0]+c*u[1]+d*u[2];
            if (i<=n) least = fminf(least,a*a+c*c+d*d);
        }
        for (int i=0;i<=n+1;i++) { const f32 t = 1/fmaxf(.3f,z[i]); x[i] *= t/tx; y[i] *= t/ty; }
        for (int j=0;j<3;j++) md += (b->mid[j]-e[j])*w[j];
        s[k].mid = md; s[k].least = sqrtf(least); s[k].head = z[n]>.3f && fabsf(x[n])<.97f && fabsf(y[n])<.97f;
        s[k].over = z[n]>.3f && fabsf(x[n])<.97f ? fmaxf(0,y[n]) : 0;
        s[k].peak = z[n+1]>.3f && fabsf(x[n+1])<.97f ? fmaxf(s[k].over,y[n+1]) : s[k].over;
        for (int i=0;i<2*MGV_DOWN*MGV_ACROSS;i++) grid[k][0][0][i] = 1.e9f;
        for (int i=0;i<MGV_ACROSS;i++) s[k].line[i] = 1.e9f;
        int in = 0, trunk = 0, cover = 0, near = 0;
        for (int i=0;i<n;i++) {
            if (z[i]<.3f) continue;
            const int is = fabsf(x[i])<1 && fabsf(y[i])<1;
            const f32 h = b->wide[mgv.close]/z[i], hx = fmaxf(.5f,h*(.5f*MGV_ACROSS)/tx), hy = fmaxf(.5f,h*(.5f*MGV_DOWN)/ty), cx = (x[i]+1)*(.5f*MGV_ACROSS)-.5f, cy = (y[i]+1)*(.5f*MGV_DOWN)-.5f;
            if (is) { in++; trunk += b->trunk[i]; }
            low = fminf(low,y[i]); high = fmaxf(high,y[i]);
            if (b->giant && !b->trunk[i] && z[i]<32 && (fabsf(y[i])-1)*ty*z[i]<7)
                for (int gx=(int)ceilf(gmm_bound(cx-hx,0,MGV_ACROSS)),x1=(int)gmm_bound(cx+hx,-1,MGV_ACROSS-1);gx<=x1;gx++) s[k].line[gx] = fminf(s[k].line[gx],z[i]);
            mgv_disc(grid[k][b->thin[i]],cx,cy,hx,hy,z[i]);
        }
        /* The red clouds go round over his head, thirty-three solid puffs. Over most that is 90 units up; Centiskorch has them at 26, and they went right past the lens */
        for (int i=0,puffs=b->cloud>=0 ? (int)rd32(dmcl.low+0x0C) : 0;i<puffs;i++) {
            const f32* ring = now ? now->ring : b->ring;
            const gptr puff = dmcl.low+rd32(dmcl.low+0x28)+52*((u32)((b->cloud+q->f)%(int)dmcl.frames)*(u32)puffs+(u32)i);
            const f32 big = .11f*ring[3]*rdf32(puff+48), px = ring[3]*rdf32(puff+36), pz = ring[3]*rdf32(puff+44);
            const f32 a = ring[0]+px*ring[5]+pz*ring[4]-e[0], c = ring[1]+ring[3]*rdf32(puff+40)-e[1], d = ring[2]+pz*ring[5]-px*ring[4]-e[2], deep = a*w[0]+c*w[1]+d*w[2];
            if (big<.3f) continue;
            if (a*a+c*c+d*d<(big+2)*(big+2)) s[k].least = 0;                     /* (the lens in one of them) */
            if (deep<.3f) continue;
            const f32 cx = ((a*r[0]+c*r[1]+d*r[2])/(deep*tx)+1)*(.5f*MGV_ACROSS)-.5f, cy = ((a*u[0]+c*u[1]+d*u[2])/(deep*ty)+1)*(.5f*MGV_DOWN)-.5f;
            const f32 hx = fmaxf(.5f,big/deep*(.5f*MGV_ACROSS)/tx), hy = fmaxf(.5f,big/deep*(.5f*MGV_DOWN)/ty);
            if (deep<32 && cy+hy>=0 && cy-hy<=MGV_DOWN-1)
                for (int gx=(int)ceilf(gmm_bound(cx-hx,0,MGV_ACROSS)),x1=(int)gmm_bound(cx+hx,-1,MGV_ACROSS-1);gx<=x1;gx++) s[k].line[gx] = fminf(s[k].line[gx],deep);
            mgv_disc(grid[k][0],cx,cy,hx,hy,deep);
        }
        const f32 third = fmaxf(md,1)/3;
        for (int i=0;i<MGV_DOWN*MGV_ACROSS;i++) { const f32 z0 = fminf(grid[k][0][0][i],grid[k][1][0][i]); cover += z0<1.e8f; near += z0<third; }
        s[k].fill = cover/(f32)(MGV_ACROSS*MGV_DOWN); s[k].near = near/(f32)(MGV_ACROSS*MGV_DOWN);
        s[k].in = n ? in/(f32)n : 0; s[k].trunk = trunks ? trunk/(f32)trunks : s[k].in; s[k].tall = fmaxf(0,.5f*(fminf(high,1)-fmaxf(low,-1)));
    }
    /* and how much of each is behind another */
    for (int k=0;k<mgv.bodies;k++) if (on>>k&1) {
        const f32 *x = at[k][0], *y = at[k][1], *z = at[k][2];
        int own = 0, hid = 0, veiled = 0;
        for (int i=0,n=mgv.close ? mgv.body[k].all : mgv.body[k].n;i<n;i++) if (z[i]>.3f && fabsf(x[i])<1 && fabsf(y[i])<1) {
            const int gx = (int)fminf(MGV_ACROSS-1,(x[i]+1)*(.5f*MGV_ACROSS)), gy = (int)fminf(MGV_DOWN-1,(y[i]+1)*(.5f*MGV_DOWN));
            int by = 0;
            for (int j=0;j<mgv.bodies;j++) if (j!=k && (on>>j&1)) {
                const f32 *g = &grid[j][0][gy][gx], far = z[i]-1;                   /* (a giant sways: he covers what is right beside his outline, too) */
                if (g[0]<far || (mgv.body[j].giant && ((gx && g[-1]<far) || (gx+1<MGV_ACROSS && g[1]<far)))) by |= 1+mgv.body[j].giant;
            }
            own++; hid += by!=0; veiled += by>1;
        }
        s[k].hid = own ? hid/(f32)own : 0; s[k].veiled = own ? veiled/(f32)own : 0;
    }
}
/* How much of the picture's breadth a giant's outer parts take right before the lens, nearer than whom it is about. What floats round him turns, rises and sinks as the move goes on:
 * so the parts a little over the picture or under it count, too */
static f32 mgv_parts(const MgvNode* q, const MgvSee* s)
{
    f32 far = 1.e9f, most = 0;
    for (int k=0;k<mgv.bodies;k++) if ((q->on&~mgv.off)>>k&1 && q->ask[k]>.25f && s[k].mid>0) far = fminf(far,s[k].mid);
    for (int k=0;k<mgv.bodies;k++) if ((q->on&~mgv.off)>>k&1 && mgv.body[k].giant) {
        const f32 near = q->ask[k]>0 ? 20 : 32;
        f32 share = 0;
        for (int i=0;i<MGV_ACROSS;i++) if (s[k].line[i]<.85f*far) share += gmm_bound((near-s[k].line[i])/10,0,1);
        most = fmaxf(most,share/MGV_ACROSS);
    }
    return most;
}
/* how far behind a giant's back a lens stands */
static f32 mgv_back(const MgvBody* b, const f32* off, const f32* eye)
{
    const f32 x = eye[0]-b->mid[0]-off[0], z = eye[2]-b->mid[2]-off[2];
    return gmm_bound((-.15f-(b->ahead[0]*x+b->ahead[1]*z)/fmaxf(.01f,hypotf(x,z)))/.6f,0,1);
}
/* The walls leave a view of both that has the user well in it, seen from behind, and not the one who is struck, or him behind the user. If he is no giant and no giant is before him, that is so
 * without a giant on the field, too: it is not wrong to leave it so. Asked for in full he had the view turned round, also after the blow, when the user counts little: his back large before the lens and
 * the user behind him, and with the user the light that heals him (Leech Life, Draining Kiss). So he counts for less there than the user, who counts as before the blow: a view with both of them is
 * taken, as the script means it, but none that gives up the user for him (mgv_gives_up). */
static void mgv_as_ever(MgvNode* q)
{
    MgvSee s[MGV_BODIES];
    int gone = 0;
    q->ever = 0;
    if (q->subject>=0 || mgv.self || !(q->on&1) || mgv.body[0].giant) return;
    mgv_look(q,&q->p,s);
    if (s[0].mid<=0 || s[0].in<=.45f || s[0].tall<=.07f || s[0].hid>=.6f) return;
    for (int k=1;k<mgv.bodies;k++) if (q->ask[k]>0) {
        if (mgv.body[k].giant || s[k].veiled>=.3f || (s[k].mid>0 && s[k].in>=.22f && s[k].hid<=fmaxf(.45f,q->own[k])+.12f)) return;
        gone = 1;
    }
    if (!gone) return;
    q->ever = 1;
    for (int k=1;k<mgv.bodies;k++) q->ask[k] = fminf(q->ask[k],.4f);
    q->ask[0] = fmaxf(q->ask[0],.85f);
}
/* Whom a view is about, and what it counts that he is seen in it: whom the script's own view has in the picture, of an ordinary size if he were that. In a view of both the
 * user counts until shortly before the blow: from then on the picture closes in on the one who is struck. On the way from one to another whoever is in it counts half. */
static void mgv_asks(MgvNode* q)
{
    const int late = q->f>=mgv.blow-10;
    f32 *ask = q->ask, there[MGV_BODIES] = {0}, most = 0;
    MgvSee s[MGV_BODIES];
    for (int k=0;k<MGV_BODIES;k++) ask[k] = q->own[k] = 0;
    mgv_look(q,&q->m,s);
    for (int k=0;k<mgv.bodies;k++) if (q->on>>k&1) {
        const MgvBody* b = mgv.body+k;
        const f32* off = mgv_off(q,k);
        if (k ? mgv.self || (k>1 && !b->more) : 0) continue;
        f32 in = gmm_bound(s[k].in/.3f,0,1);
        if (b->giant && in<1) {                                                 /* (the lens in his belly looks at him, too) */
            f32 r[3], u[3], w[3];
            const f32 ty = tanf(q->m.lens*.00872664626f), d[3] = { b->feet[0]+off[0]-q->m.eye[0], b->feet[1]+off[1]+7-q->m.eye[1], b->feet[2]+off[2]-q->m.eye[2] };
            dc_axes(q->m.eye,q->m.at,r,u,w);
            const f32 deep = mvc_dot(d,w);
            if (s[k].head || hypotf(q->m.at[0]-b->feet[0]-off[0],q->m.at[2]-b->feet[2]-off[2])<1.1f*b->reach ||
                (deep>1 && fabsf(mvc_dot(d,r))<.95f*deep*ty*dc_aspect() && fabsf(mvc_dot(d,u))<.95f*deep*ty)) in = 1;
        }
        there[k] = in; q->tall[k] = s[k].tall; q->all[k] = s[k].in;
        q->own[k] = b->giant ? mgv_back(b,mgv_seen(q,k,q->m.eye),q->m.eye) : s[k].hid-s[k].veiled;  /* (seen past the user's shoulder; but one sees who a giant is) */
        if (q->subject>=0 && !mgv.self && k!=q->subject) continue;
        ask[k] = in*(k || q->subject==0 || mgv.self ? 1 : (late ? .15f : q->subject==-2 ? .85f : .5f)*gmm_bound(s[0].tall/.08f,.5f,1));      /* (a small one far off counts less) */
        most = fmaxf(most,ask[k]);
    }
    for (int k=0;k<mgv.bodies && most<.3f;k++) ask[k] = fmaxf(ask[k],.5f*there[k]);
    mgv_as_ever(q);
    q->who = 0;                                                                  /* (as long as the script has one in its picture he stays in ours) */
    for (int k=0;k<mgv.bodies;k++) if (ask[k]>.25f || (ask[k]>.05f && q>mgv.node && !mgv.cut[q->f] && q[-1].who>>k&1)) q->who |= 1u<<k;
}
/* the lens in somebody's skin */
static int mgv_inside(const MgvBody* b, const f32* off, const f32* eye, f32 least)
{
    return least<1.85f*b->wide[mgv.close]+1 || (hypotf(eye[0]-b->mid[0]-off[0],eye[2]-b->mid[2]-off[2])<.5f*b->reach && eye[1]<b->feet[1]+off[1]+.95f*b->top);
}
/* by how many degrees his topmost place is over the upper edge */
static f32 mgv_over(const MgvView* v, f32 y) { return 57.29578f*atanf(y*tanf(v->lens*.00872664626f))-.5f*v->lens; }
/* what is wrong with a view: 0 nothing, 1 the one it is about is lost, or a giant's flank is before the lens; that counts three times if a giant is to blame (fault: how much of it) */
static f32 mgv_cost(const MgvNode* q, const MgvView* v, f32* fault)
{
    MgvSee s[MGV_BODIES];
    f32 worst = 0, sum = 0, soft = 0, best = 0, asked = 0, struck = 9, veil = 9, his = 0, all = 0, less = 0;
#define MGV_PUT(x) do { const f32 x_ = (x); sum += x_; worst = fmaxf(worst,x_); } while (0)
    mgv_look(q,v,s);
    for (int k=0;k<mgv.bodies;k++) if ((q->on&~mgv.off)>>k&1) {
        const MgvBody* b = mgv.body+k;
        const f32* off = mgv_seen(q,k,v->eye);
        const f32 hid = gmm_bound((s[k].hid-fmaxf(.45f,q->own[k]))/.25f,0,1), veiled = gmm_bound((s[k].veiled-.45f)/.25f,0,1), ask = q->ask[k];
        f32 out;
        asked = fmaxf(asked,ask);
        best = fmaxf(best,b->giant ? fmaxf(gmm_bound(s[k].in/.3f,0,1),(f32)s[k].head) : gmm_bound(s[k].in/.35f,0,1)*(1-gmm_bound((s[k].hid-fmaxf(.6f,q->own[k]))/.3f,0,1)));
        if (mgv_inside(b,off,v->eye,s[k].least)) MGV_PUT(1);
        if (b->giant && ask<=0) soft += .20f*gmm_bound((s[k].fill-.12f)/.24f,0,1);      /* (one who has no part in it, as large as those who have) */
        if (b->giant) {
            const int shows = s[k].head || s[k].in>.85f;
            MGV_PUT(gmm_bound((s[k].near-.08f)/.16f,0,1));
            MGV_PUT(gmm_bound((s[k].fill-(ask>0 ? .58f : .27f))/.25f,0,1)*(ask>0 && shows ? .35f : 1));
            out = s[k].mid<=0 ? 1 : gmm_bound(1-fmaxf(fminf(s[k].head ? 1 : .3f,s[k].in/.38f),gmm_bound((s[k].in-.3f)/.5f,0,1)),0,1);
            if (k==1 && q->f>=mgv.blow-4 && q->f<=mgv.blow+24) out = fmaxf(out,gmm_bound(1-s[k].trunk/.35f,0,1));
            less = fmaxf(less,ask*(q->all[k]>.5f ? gmm_bound((.92f*q->all[k]-s[k].in)/.25f,0,1) : 0));
            soft += ask*(.12f*fminf(1,2*s[k].hid)+.12f*gmm_bound((.10f-s[k].fill)/.10f,0,1)+.30f*fmaxf(0,mgv_back(b,off,v->eye)-q->own[k]));
            if (!s[k].head) soft += .14f*ask*(s[k].over>0 ? gmm_bound(mgv_over(v,s[k].over)/MGV_LIFT,.2f,1) : 1);       /* (without his face; a little over the edge: mgv_lifts) */
        } else {
            out = s[k].mid<=0 ? 1 : gmm_bound(1-s[k].in/.45f,0,1);
            /* (cut off by the edge, small, behind another; less than half as large as the script has him, and that also after his blow; a dot whom the script lets one see) */
            soft += ask*(.32f*gmm_bound((.9f-s[k].in)/.6f,0,1)+.10f*gmm_bound((.14f-s[k].tall)/.14f,0,1)+.08f*fminf(1,2*s[k].hid)+.30f*gmm_bound((fminf(.16f,q->tall[k])-s[k].tall)/.12f,0,1))+
                    (q->who>>k&1 ? fmaxf(.6f,ask) : ask)*.15f*gmm_bound(1-s[k].tall/fmaxf(.05f,.5f*q->tall[k]),0,1)+
                    (q->tall[k]>.12f ? .5f*ask*gmm_bound(s[k].in/.45f,0,1)*gmm_bound((.055f-s[k].tall)/.03f,0,1) : 0);
        }
        if (!k) { MGV_PUT(ask*fmaxf(out,hid)); his = ask*fmaxf(out,veiled); }
        else if (ask>0) {                                                        /* (a move on several: the one of them who is seen best stands for all of them) */
            struck = fminf(struck,ask*fmaxf(out,hid)); veil = fminf(veil,ask*fmaxf(out,b->giant ? hid : veiled)); all += .15f*fmaxf(out,hid);
        }
    }
    f32 most = his;
    if (veil<9) most = fmaxf(most,veil);
    if (asked>.2f) most = fmaxf(most,1-best);
    for (int k=0;k<mgv.bodies;k++) if (((q->on&~mgv.off)>>k&1) && mgv.body[k].giant) {
        const MgvBody* b = mgv.body+k;
        if (mgv_inside(b,mgv_seen(q,k,v->eye),v->eye,s[k].least)) most = 1;
        most = fmaxf(most,fmaxf(gmm_bound((s[k].near-.08f)/.16f,0,1),gmm_bound((s[k].fill-(q->ask[k]>0 ? .58f : .27f))/.25f,0,1)*(q->ask[k]>0 && (s[k].head || s[k].in>.85f) ? .35f : 1)));
    }
    const f32 parts = mgv_parts(q,s);
    most = fmaxf(most,.6f*gmm_bound((parts-.45f)/.25f,0,1));
    /* (the walls have taken away from him what the script means to show: that is where the blows land, on the side of him that the user stands on) */
    MGV_PUT(.3f*less);
    most = fmaxf(most,.3f*less);
    if (fault) *fault = most;
    if (struck<9) { MGV_PUT(struck); soft += all-.15f*struck; }
    if (asked>.2f) MGV_PUT(1-best);                                              /* (nobody at all) */
    const f32 up = atan2f(v->at[1]-v->eye[1],hypotf(v->at[0]-v->eye[0],v->at[2]-v->eye[2]));
    soft += .08f*gmm_bound((v->lens-60)/20,0,1)+.10f*gmm_bound((up-.45f)/.5f,0,1)+.5f*gmm_bound((parts-.25f)/.35f,0,1);
#undef MGV_PUT
    return worst+.25f*(sum-worst)+soft+2*most;                           /* (a short while of it is worth more than a shot that is turned) */
}

static f32 mgv_apart(const MgvView* a, const MgvView* b);
static MgvView mgv_between(const MgvView* a, const MgvView* b, f32 t);
static void mgv_lifts(void);
/* a place for the lens */
static int mgv_free(const f32* e)
{
    const f32 y = e[1]-mgv.floor;
    return y>=2.5f && (dc_room(e,mgv.floor) || (y<=mgv.top && mvc_within(e[0],e[2],mgv.room)));
}
/* along its own line into the room, with a lens so much wider; 0: there is no such place near enough */
static int mgv_walls(MgvView* v)
{
    f32 in = 0, out = 1, e[3];
    v->eye[1] = fmaxf(v->eye[1],mgv.floor+2.6f);
    if (mgv_free(v->eye)) return 1;
    for (int i=15;i>=6 && in<=0;i--) {
        const f32 t = i/16.f;
        for (int k=0;k<3;k++) e[k] = v->at[k]+t*(v->eye[k]-v->at[k]);
        e[1] = fmaxf(e[1],mgv.floor+2.6f);
        if (mgv_free(e)) in = t; else out = t;
    }
    if (in<=0) return 0;
    for (int i=0;i<5;i++) {
        const f32 t = .5f*(in+out);
        for (int k=0;k<3;k++) e[k] = v->at[k]+t*(v->eye[k]-v->at[k]);
        e[1] = fmaxf(e[1],mgv.floor+2.6f);
        if (mgv_free(e)) in = t; else out = t;
    }
    for (int k=0;k<3;k++) v->eye[k] = v->at[k]+in*(v->eye[k]-v->at[k]);
    v->eye[1] = fmaxf(v->eye[1],mgv.floor+2.6f);
    v->lens = fminf(78,114.59156f*atanf(tanf(v->lens*.00872664626f)/in));
    return 1;
}
/* ways to take a shot: as it is (-1); turned about one of the two (0, 1), about the middle between them (2) or about what it looks at (3); or, seen from the script's side, the
 * giant's upper part (4) or all of him (5), and these with whoever else it is about (6, 7; without a giant, everybody it is about); or past the shoulder of the nearer one (8) */
enum { MGV_PLAIN = -1, MGV_MIDDLE = 2, MGV_AIM = 3, MGV_UPPER = 4, MGV_WITH = 2, MGV_PAST = 8 };
typedef struct { int how; f32 by, part, price, cost; } MgvWay;
typedef struct { MgvWay way[MGV_BEST]; int n; f32 widest; } MgvWays;
static struct { const MgvNode* of; f32 p[2][MGV_POINTS][3], near, low; int n[2], all[2]; } mgv_pts;    /* what has to be in it: upper part, whole; he alone, everybody */
static void mgv_put(const MgvNode* q, const f32* p, f32* to)       /* a place of the one who is struck, where it is by then */
{
    const f32* feet = mgv.body[1].feet;
    f32 d[3] = { p[0]-feet[0], p[1]-feet[1], p[2]-feet[2] };
    mgv_turned(q->turn[1],d);
    for (int k=0;k<3;k++) to[k] = feet[k]+d[k]+q->off[1][k];
}
static void mgv_gather(const MgvNode* q)
{
    const MgvBody* g = mgv.body+1;
    const int his = !mgv.self && g->giant && q->who>>1&1;
    f32 tall = 0;
    if (mgv_pts.of==q) return;
    mgv_pts.of = q;
    for (int w=0;w<2;w++) {
        int n = 0, m = 0, at = 0;
        f32 (*p)[3] = mgv_pts.p[w];
        if (his) {
            for (int i=0;i<g->n;i++) m += w || g->p[i][1]-g->feet[1]>.45f*g->top;
            const int step = (m+MGV_POINTS/2-1)/(MGV_POINTS/2);
            for (int i=0;i<g->n && n<MGV_POINTS/2;i++) if ((w || g->p[i][1]-g->feet[1]>.45f*g->top) && at++%step==0) mgv_put(q,g->p[i],p[n++]);
            mgv_put(q,g->head,p[n++]);
        }
        mgv_pts.n[w] = n;
        for (int k=0;k<mgv.bodies;k++) if ((k!=1 || !his) && q->who>>k&1 && n+4<=MGV_POINTS) {
            const MgvBody* b = mgv.body+k;
            const f32* o = mgv_off(q,k);
            tall = fmaxf(tall,b->top);
            for (int j=0;j<4;j++,n++) {
                for (int x=0;x<3;x++) p[n][x] = b->feet[x]+o[x];
                if (j==1) p[n][1] += 1.04f*b->top; else if (j>1) { p[n][1] += .5f*b->top; p[n][0] += (j==2 ? .5f : -.5f)*b->reach; p[n][2] += (j==2 ? .5f : -.5f)*b->reach; }
            }
        }
        mgv_pts.all[w] = n;
    }
    mgv_pts.near = his ? fmaxf(32,.62f*g->top) : fmaxf(14,1.5f*tall);
    mgv_pts.low = his ? 5 : 3;
}
static f32 mgv_size(const MgvNode* q) { return mvc_length(q->m.eye,q->m.at)*tanf(q->m.lens*.00872664626f); }
/* the script's own way in and out: from its widest picture on up to a sixth nearer */
static f32 mgv_in(const MgvNode* q, f32 widest) { return widest>1.e-3f ? gmm_bound(mgv_size(q)/widest,.84f,1) : 1; }
/* Past the shoulder of the one of the two who stands nearer in the script's view, turned by so much from right behind him, from as far as the script has him: he is large before the
 * lens, the other one beyond him. Where the room ends right behind him there mostly is a place beside him yet. As mgv_take */
static int mgv_past(const MgvNode* q, f32 by, f32 in, MgvView* v)
{
    f32 on[2][2], far[2], left = 9, right = -9, low = 9, high = -9;
    for (int k=0;k<2;k++) {
        on[k][0] = mgv.body[k].feet[0]+q->off[k][0]; on[k][1] = mgv.body[k].feet[2]+q->off[k][2];
        far[k] = hypotf(q->m.eye[0]-on[k][0],q->m.eye[2]-on[k][1]);
    }
    const int n = far[1]<far[0];
    const f32 top = mgv.body[n].top, way = atan2f(on[!n][1]-on[n][1],on[!n][0]-on[n][0])+3.14159265f+by, r = gmm_bound(far[n],1.7f*top+4,3*top+8);
    if (mgv.body[n].giant) return -1;
    v->eye[0] = on[n][0]+r*cosf(way); v->eye[1] = mgv.floor+fmaxf(2.6f,gmm_bound(q->m.eye[1]-mgv.floor,.45f*top,1.3f*top)); v->eye[2] = on[n][1]+r*sinf(way);
    if (!mgv_free(v->eye)) return -1;
    const f32 mid = atan2f(on[!n][1]-v->eye[2],on[!n][0]-v->eye[0]);
    for (int k=0;k<2;k++) {                                                      /* how far they reach to all sides, as angles from there; of a giant his upper part */
        const MgvBody* b = mgv.body+k;
        const f32 d = fmaxf(4,hypotf(on[k][0]-v->eye[0],on[k][1]-v->eye[2])), t = dc_wrap(atan2f(on[k][1]-v->eye[2],on[k][0]-v->eye[0])-mid), wide = atanf((b->giant ? .55f : .8f)*b->reach/d);
        const f32 foot = b->feet[1]+q->off[k][1]-v->eye[1];
        left = fminf(left,t-wide); right = fmaxf(right,t+wide);
        low = fminf(low,atan2f(foot+(b->giant ? .3f*b->top : 0),d)); high = fmaxf(high,atan2f(foot+b->top,d));
    }
    const f32 yaw = mid+.5f*(left+right), pitch = gmm_bound(.5f*(low+high),-.4f,.35f), d = fmaxf(8,mvc_length(q->m.eye,q->m.at));
    const f32 least = fmaxf(tanf(fminf(1.2f,.53f*(right-left)))/dc_aspect(),tanf(fminf(1.2f,.55f*(high-low))));
    v->lens = 114.59156f*atanf(fmaxf(least,in*tanf(gmm_bound(q->m.lens,30,60)*.00872664626f)));
    v->at[0] = v->eye[0]+d*cosf(pitch)*cosf(yaw); v->at[1] = v->eye[1]+d*sinf(pitch); v->at[2] = v->eye[2]+d*cosf(pitch)*sinf(yaw);
    if (v->lens<=74) return 1;
    v->lens = 74;
    return 0;
}
static int mgv_both(int i) { return (mgv.node[i].who&3)==3; }
/* The same where the script's picture has but one of them. A move of several blows looks past the user all the time, and for the last blow the lens flies to the one who is struck: it goes with
 * that from there to the script's own view, by as much as the script has gone of its way (soon: that one is clear of everybody). If the script goes nowhere it stays, as when he is gone */
static int mgv_passes(const MgvNode* q, f32 by, f32 widest, MgvView* v)
{
    const int i = (int)(q-mgv.node);
    int first = i, last = i, a = i, b = i;
    MgvView from, to;
    if (mgv.self) return -1;
    if (mgv_both(i)) return mgv_past(q,by,mgv_in(q,widest),v);
    while (first>0 && !mgv.cut[mgv.node[first].f]) first--;
    while (last+1<mgv.nodes && !mgv.cut[mgv.node[last+1].f]) last++;
    while (a>=first && !mgv_both(a)) a--;                                        /* the last one before it that has both, the next one after it */
    while (b<=last && !mgv_both(b)) b++;
    if (a<first && b>last) return -1;
    const MgvNode *x = mgv.node+(a>=first ? a : b), *z = mgv.node+(b<=last ? b : last);
    if (mgv_past(x,by,mgv_in(x,widest),&from)<0) return -1;
    if (a>=first && b<=last) {
        if (mgv_past(z,by,mgv_in(z,widest),&to)<0) return -1;
        *v = mgv_between(&from,&to,(q->f-x->f)/(f32)(z->f-x->f));
    } else {
        const f32 all = mgv_apart(&x->m,&mgv.node[a>=first ? last : first].m), t = gmm_bound(mgv_apart(&x->m,&q->m)/fmaxf(1,all),0,1);
        *v = mgv_between(&from,&q->p,mvc_soft((all-12)/25)*t*(2-t));
    }
    return mgv_walls(v) ? 1 : -1;
}
/* the view of a way at a tick; 0: there is no room for it, or not for all of them in it; -1: nor any place for the lens */
static int mgv_take(const MgvNode* q, const MgvWay* w, f32 widest, MgvView* v)
{
    if (w->how==MGV_PLAIN) { *v = q->p; return 1; }
    if (w->how<MGV_UPPER) {
        MvcPose m = {{0}};
        f32 o[3];
        memcpy(m.eye,q->m.eye,sizeof m.eye); memcpy(m.at,q->m.at,sizeof m.at);
        for (int k=0;k<3;k++) {
            f32 on[2];
            for (int b=0;b<2;b++) on[b] = mgv.body[b].feet[k]+q->off[b][k]*(k!=1)+(k==1 ? .5f*mgv.body[b].top : 0);
            o[k] = w->how==MGV_AIM ? q->m.at[k] : w->how==MGV_MIDDLE ? .5f*(on[0]+on[1]) : on[w->how];
        }
        const MvcPose c = mvc_about_him(&m,o,w->by,w->part);
        memcpy(v->eye,c.eye,sizeof v->eye); memcpy(v->at,c.at,sizeof v->at);
        v->lens = gmm_bound(114.59156f*atanf(tanf(q->m.lens*.00872664626f)/w->part),18,74);
        return !mgv_walls(v) ? -1 : v->lens<=74;
    }
    if (w->how==MGV_PAST) return mgv_passes(q,w->by,widest,v);
    const f32 in = mgv_in(q,widest);
    mgv_gather(q);
    const int whole = (w->how-MGV_UPPER)&1, n = w->how>=MGV_UPPER+MGV_WITH ? mgv_pts.all[whole] : mgv_pts.n[whole];
    if (!n) return -1;
    const f32 d[3] = { q->m.eye[0]-q->m.at[0], q->m.eye[1]-q->m.at[1], q->m.eye[2]-q->m.at[2] }, flat = hypotf(d[0],d[2]);
    const DcShot s = { (const f32 (*)[3])mgv_pts.p[whole], n, .88f, .72f, .88f, gmm_bound(q->m.lens,34,48), 66, dc_aspect(), mgv.floor, mgv_pts.low, mgv_pts.near, 12 };
    DcView g;
    const f32 stood = dc_stood;
    dc_stood = -1;
    const f32 cut = dc_solve(&s,(flat>1.e-3f ? atan2f(d[2],d[0]) : 0)+w->by,gmm_bound(atan2f(d[1],flat),-10*dc_rad,24*dc_rad),&g);
    dc_stood = stood;
    memcpy(v->eye,g.eye,sizeof v->eye); memcpy(v->at,g.at,sizeof v->at); v->lens = g.fov;
    v->lens = 114.59156f*atanf(tanf(v->lens*.00872664626f)*in);
    return cut<.6f;
}
/* a trainer, a post or a shelf right before the lens */
static f32 mgv_things(const MgvView* v)
{
    const DcView d = dc_view(v->eye,v->at,v->lens);
    return gmm_bound(3*(dc_trainer(&d,dc_aspect())-.05f),0,1);
}
static f32 mgv_long(const MgvShot* c, int i) { return (f32)((i+1<c->n1 ? mgv.node[i+1].f : c->to)-mgv.node[i].f); }
/* how far a view goes that the script's does not: degrees, and how much larger or smaller its picture becomes */
static f32 mgv_apart(const MgvView* a, const MgvView* b)
{
    MvcPose p = {{0}}, q = {{0}};
    memcpy(p.eye,a->eye,sizeof p.eye); memcpy(p.at,a->at,sizeof p.at); memcpy(q.eye,b->eye,sizeof q.eye); memcpy(q.at,b->at,sizeof q.at);
    const f32 size = mvc_length(p.eye,p.at)*tanf(a->lens*.00872664626f), then = mvc_length(q.eye,q.at)*tanf(b->lens*.00872664626f);
    return mvc_apart(&p,&q)+30*fabsf(logf(fmaxf(.1f,then)/fmaxf(.1f,size)));
}
static f32 mgv_moves(const MgvView* a, const MgvView* b, const MgvNode* q) { return fmaxf(0,mgv_apart(a,b)-1.3f*mgv_apart(&q[-1].m,&q->m)); }
/* what it costs that a view which is right as it is becomes another one */
static f32 mgv_other(const MgvNode* q, const MgvView* v) { return q->right>0 ? .16f*q->right*mvc_soft(mgv_apart(&q->p,v)/60) : 0; }
/* what is wrong with these views over all of a shot, and how restless they are: a tick of it, on an average. `least`: more than that is not asked for. *bad: for how many
 * ticks a giant is what is wrong */
static f32 mgv_whole(const MgvShot* c, const MgvView* v, f32 sum, f32 least, f32* bad)
{
    const f32 all = (f32)(c->to-c->from);
    const int close = mgv.close;
    f32 one = 0;
    if (bad) *bad = 0;
    mgv.close = 1;
    for (int i=c->n0;i<c->n1 && sum<least;i++) {
        const MgvNode* q = mgv.node+i;
        const MgvView* o = v+i-c->n0;
        const int same = !memcmp(o,&q->p,sizeof *o);
        if (!same && !mgv_free(o->eye)) { sum += .8f*mgv_long(c,i)/all; one = 1; }
        if (!same) sum += mgv_other(q,o)*mgv_long(c,i)/all;
        sum += (mgv_cost(q,o,bad ? &one : NULL)+.6f*mgv_things(o))*mgv_long(c,i)/all;
        if (bad) *bad += one*mgv_long(c,i);
        if (i>c->n0 && !mgv.here[i]) sum += .40f*fminf(12,mgv_moves(o-1,o,q)/fmaxf(1,(f32)(q->f-q[-1].f)))*mgv_long(c,i)/all;
    }
    mgv.close = close;
    return sum;
}
/* how far the lens goes in a shot as it is that the script's does not, in degrees: along the walls, mostly */
static f32 mgv_strays(int from, int to)
{
    f32 sum = 0;
    for (int i=from+1;i<=to;i++) sum += mgv_moves(&mgv.node[i-1].p,&mgv.node[i].p,mgv.node+i);
    return sum;
}
/* a shot as it is */
static f32 mgv_plain(const MgvShot* c, f32* bad)
{
    static MgvView v[MGV_NODES];
    for (int i=c->n0;i<c->n1;i++) v[i-c->n0] = mgv.node[i].p;
    return mgv_whole(c,v,0,1.e9f,bad);
}
/* on the way from one view to another: round what they look at, not straight through it */
static MgvView mgv_between(const MgvView* a, const MgvView* b, f32 t)
{
    f32 turn[2], up[2], far[2];
    MgvView v;
    for (int i=0;i<2;i++) {
        const MgvView* o = i ? b : a;
        const f32 d[3] = { o->eye[0]-o->at[0], o->eye[1]-o->at[1], o->eye[2]-o->at[2] }, flat = hypotf(d[0],d[2]);
        turn[i] = flat>1.e-3f ? atan2f(d[2],d[0]) : i ? turn[0] : 0; up[i] = atan2f(d[1],flat); far[i] = logf(fmaxf(.5f,hypotf(flat,d[1])));
    }
    const f32 by = turn[0]+t*dc_wrap(turn[1]-turn[0]), e = up[0]+t*(up[1]-up[0]), l = expf(far[0]+t*(far[1]-far[0])), wide = tanf(a->lens*.00872664626f), then = tanf(b->lens*.00872664626f);
    for (int k=0;k<3;k++) v.at[k] = a->at[k]+t*(b->at[k]-a->at[k]);
    v.eye[0] = v.at[0]+l*cosf(e)*cosf(by); v.eye[1] = v.at[1]+l*sinf(e); v.eye[2] = v.at[2]+l*cosf(e)*sinf(by);
    v.lens = 114.59156f*atanf(wide*powf(then/wide,t));
    return v;
}
static void mgv_smooth(MgvView* v, int n0, int n, int times)
{
    for (;times-->0 && n>2;) {
        MgvView was = v[0];
        for (int i=1;i+1<n;i++) {
            const MgvView now = v[i];
            if (!mgv.here[n0+i] && !mgv.here[n0+i+1]) for (int k=0;k<7;k++) ((f32*)(v+i))[k] = .25f*((const f32*)&was)[k]+.5f*((const f32*)&now)[k]+.25f*((const f32*)(v+i+1))[k];
            was = now;
        }
    }
}
/* the views between two of them, evenly; before the first of them (from<0) as that one is */
static void mgv_fill(MgvView* v, int from, int to)
{
    for (int j=from+1;j<to;j++) for (int k=0;k<7;k++) {
        const f32 a = ((const f32*)(v+(from<0 ? to : from)))[k];
        ((f32*)(v+j))[k] = from<0 ? a : a+(((const f32*)(v+to))[k]-a)*(j-from)/(f32)(to-from);
    }
}
static int mgv_fits(int how, int n0, int n1)      /* (whom a way to fit them is about is there at all) */
{
    if (how<MGV_UPPER) return !(mgv.self && (how==1 || how==MGV_MIDDLE));
    if (how==MGV_PAST) { for (int i=n0;i<n1;i++) if (!mgv.self && (mgv.node[i].who&3)==3) return 1; return 0; }
    const int w = (how-MGV_UPPER)&1;
    int alone = 0, all = 0;
    for (int i=n0;i<n1;i++) { const MgvNode* q = mgv.node+i; const int his = !mgv.self && mgv.body[1].giant && q->who>>1&1; alone |= his; for (int k=0;k<mgv.bodies;k++) all |= q->who>>k&1 && !(k==1 && his); }
    return how<MGV_UPPER+MGV_WITH ? alone : all && (alone || !w);
}
/* the ways to take it that promise most, by a few of its ticks: its middle or the blow first, its ends, in between. Returns what is wrong with the best of them, `was` if none is better */
static f32 mgv_rough(const MgvShot* c, f32 was, MgvWays* o)
{
    enum { TURNS = 16, PARTS = 5 };
    static const f32 part[PARTS] = { 1, .8f, 1.3f, .64f, 1.7f }, price[PARTS] = { 0, .04f, .05f, .09f, .09f };
    int look[MGV_LOOKS], looks = 0, key = c->n0;
    o->n = 0; o->widest = 0; mgv_pts.of = NULL;
    for (int i=c->n0;i<c->n1;i++) {
        o->widest = fmaxf(o->widest,mgv_size(mgv.node+i));
        if (mgv.node[i].f<=mgv.blow+3) key = i;
    }
    if (key==c->n0 || key==c->n1-1) key = (c->n0+c->n1)/2;
    look[looks++] = key;
    for (int j=0;j<MGV_LOOKS-1;j++) {
        const int i = j<2 ? (j ? c->n1-1 : c->n0) : c->n0+(c->n1-1-c->n0)*(2*(j-2)+1)/(2*(MGV_LOOKS-3));
        int had = 0;
        for (int k=0;k<looks;k++) had |= look[k]==i;
        if (!had) look[looks++] = i;
    }
    for (int how=0;how<=MGV_PAST;how++) {
        const int fit = how>=MGV_UPPER;
        if (!mgv_fits(how,c->n0,c->n1)) continue;
        for (int i=0;i<(fit ? 1 : PARTS);i++) for (int j=0;j<(how==MGV_PAST ? 9 : TURNS);j++) {
            const int turn = j&1 ? -(j+1)/2 : j/2, times = fit && looks>3 ? 3 : looks;
            MgvWay x = { how, turn*(6.2831853f/TURNS), part[i], price[i]+.14f*fabsf((f32)turn)/(TURNS/2)+(!fit ? 0 : (how-MGV_UPPER)&1 ? .05f : .03f), 0 };
            const f32 most = o->n<MGV_BEST ? was : fminf(was,o->way[o->n-1].cost);
            f32 sum = x.price;
            for (int k=0;k<times && sum<most;k++) {
                MgvView v;
                sum += (mgv_take(mgv.node+look[k],&x,o->widest,&v)>0 ? mgv_cost(mgv.node+look[k],&v,NULL)+mgv_other(mgv.node+look[k],&v)+(k ? 0 : mgv_things(&v)) : 1.5f)/times;
            }
            if (sum>=most) continue;
            x.cost = sum;
            int at = o->n<MGV_BEST ? o->n++ : o->n-1;
            for (;at>0 && o->way[at-1].cost>x.cost;at--) o->way[at] = o->way[at-1];
            o->way[at] = x;
        }
    }
    return o->n ? o->way[0].cost : was;
}
static int mgv_keep(MgvShot* c, const MgvView* v)
{
    const int n = c->n1-c->n0;
    if (!c->ours) {
        if (mgv.views+n>MGV_NODES) return 0;
        c->ours = 1; c->view = mgv.views; mgv.views += n;
    }
    memcpy(mgv.view+c->view,v,(size_t)n*sizeof *v);
    for (int i=c->n0+1;i<c->n1;i++) mgv.cut[mgv.node[i].f] = mgv.here[i];
    return 1;
}
/* (a cut from one view to hardly another one is a hop) */
static f32 mgv_hop(const MgvShot* c, const MgvView* v)
{
    if (c==mgv.shot) return 0;
    const MgvShot* w = c-1;
    const f32 by = mgv_apart(w->ours ? mgv.view+w->view+w->n1-w->n0-1 : &mgv.node[w->n1-1].p,v);
    return .14f*(1-mvc_soft((by-8)/14))*mvc_soft(by/3);
}
static const char* mgv_name(int how)
{
    static const char* const is[] = { "as it is", "about the user", "about the target", "about the middle", "about its aim", "the giant's upper part", "all of the giant", "the giant's upper part and the others", "all of them", "past the shoulder of the nearer one" };
    return is[how+1];
}
/* Where only a part of a shot is spoiled, the lens leaves that out: from the last view that is right it goes to the next one, evenly, or by a cut where the way there would lead
 * through him too. *bad: for how many ticks it is wrong yet */
static f32 mgv_bridge(MgvShot* c, f32 was, f32* bad)
{
    static MgvView v[MGV_NODES], best[MGV_NODES], one[MGV_NODES];
    static f32 wrong[MGV_NODES], before[MGV_NODES+1], after[MGV_NODES+1];
    const int n = c->n1-c->n0;
    int any = 0, cuts = 0, last = c->from;
    mgv.close = 1;
    for (int i=0;i<n;i++) { v[i] = mgv.node[c->n0+i].p; mgv_cost(mgv.node+c->n0+i,v+i,wrong+i); }
    for (int a=0,b;a<n;a=b) {
        b = a+1;
        if (wrong[a]<.25f) continue;
        for (int gap=0;b<n && gap<3;b++) gap = wrong[b]<.25f ? gap+1 : 0;
        while (wrong[b-1]<.25f) b--;
        f32 least = 1.e9f;
        for (int m=0;m<16;m++) {
            const int out = m&3, in = m>>2, i0 = a-1-(out ? 1<<(out-1) : 0)+(out>0), i1 = b+(in ? 1<<(in-1) : 0)-(in>0);
            const MgvShot part = { mgv.node[c->n0+(a>9 ? a-9 : 0)].f, b+9<n ? mgv.node[c->n0+b+9].f : c->to, c->n0+(a>9 ? a-9 : 0), b+9<n ? c->n0+b+9 : c->n1, 0, 0 };
            int is = 1;
            if ((i0<0 && i1>=n) || i0<-1 || i1>n || (i0>=0 && i0<part.n0-c->n0) || (i1<n && i1>=part.n1-c->n0)) continue;
            memcpy(one,v+part.n0-c->n0,(size_t)(part.n1-part.n0)*sizeof *one);
            for (int i=i0+1;i<i1 && is;i++) {
                const f32 f0 = (f32)mgv.node[c->n0+(i0<0 ? 0 : i0)].f, f1 = (f32)mgv.node[c->n0+(i1<n ? i1 : n-1)].f, t = i0<0 ? 1 : i1>=n ? 0 : mvc_soft((mgv.node[c->n0+i].f-f0)/fmaxf(1,f1-f0));
                MgvView u = t>=1 ? v[i1] : t<=0 ? v[i0] : mgv_between(v+i0,v+i1,t);
                if (t>0 && t<1) is = mgv_walls(&u);
                one[i-(part.n0-c->n0)] = u;
            }
            if (!is) continue;
            const f32 sum = mgv_whole(&part,one,0,least,NULL);
            if (sum<least) { least = sum; memcpy(best,one,(size_t)(part.n1-part.n0)*sizeof *best); any = 1; }
        }
        const int p0 = a>9 ? a-9 : 0, p1 = b+9<n ? b+9 : n;
        const MgvShot part = { mgv.node[c->n0+p0].f, b+9<n ? mgv.node[c->n0+b+9].f : c->to, c->n0+p0, c->n0+p1, 0, 0 };
        const f32 len = (f32)(part.to-part.from);
        int at = -1;
        for (int m=0;m<4 && b-a>2;m++) {                                         /* the one held up to somewhere, the other from there on */
            const int i0 = a-1-(m&1), i1 = b+(m>>1);
            if (i0<p0 || i1>=p1 || mgv_apart(v+i0,v+i1)<25) continue;
            before[i0+1] = 0; after[i1] = 0;
            for (int i=i0+1;i<i1;i++) before[i+1] = before[i]+mgv_cost(mgv.node+c->n0+i,v+i0,NULL)*mgv_long(c,c->n0+i);
            for (int i=i1-1;i>i0;i--) after[i] = after[i+1]+mgv_cost(mgv.node+c->n0+i,v+i1,NULL)*mgv_long(c,c->n0+i);
            int j = -1;
            for (int i=i0+1;i<=i1;i++) if (mgv.node[c->n0+i].f>=last+MGV_APART && mgv.node[c->n0+i].f<=c->to-MGV_APART && (j<0 || before[i]+after[i]<before[j]+after[j])) j = i;
            if (j<0) continue;
            memcpy(one,v+p0,(size_t)(p1-p0)*sizeof *one);
            for (int i=i0+1;i<i1;i++) one[i-p0] = i<j ? v[i0] : v[i1];
            mgv.here[c->n0+j] = 1;
            const f32 sum = mgv_whole(&part,one,8/len,least,NULL);
            mgv.here[c->n0+j] = 0;
            if (sum<least) { least = sum; memcpy(best,one,(size_t)(p1-p0)*sizeof *best); any = 1; at = j; }
        }
        if (least<1.e8f) memcpy(v+p0,best,(size_t)(p1-p0)*sizeof *v);
        if (at>=0) { mgv.here[c->n0+at] = 1; last = mgv.node[c->n0+at].f; cuts++; }
    }
    mgv.close = 0;
    f32 now = any ? mgv_whole(c,v,8*cuts/(f32)(c->to-c->from),was,bad) : was;
    if (now>=was-3/(f32)(c->to-c->from) || !mgv_keep(c,v)) now = was;
    memset(mgv.here+c->n0,0,(size_t)n);
    if (now>=was) return was;
    if (mvfx_log()) colo_log("moves camera: move-%u: ticks %d to %d with a giant about: %.2f, now %.2f, what he spoils left out%s\n",mv.nat,c->from,c->to-1,(double)was,(double)now,cuts ? ", with a cut" : "");
    return now;
}
/* of these ways the one that is best over all of its ticks, and calm. Returns what is wrong with it, `was` if it is not much better than that */
static f32 mgv_fine(MgvShot* c, f32 was, const MgvWays* o)
{
    static MgvView v[MGV_NODES];
    const f32 all = (f32)(c->to-c->from);
    f32 least = was-fmaxf(6/all,.1f*was);
    int got = -1;
    const int n = c->n1-c->n0;
    for (int b=0;b<o->n;b++) {
        const MgvWay* w = o->way+b;
        const int fit = w->how>=MGV_UPPER && w->how<MGV_PAST, every = fit ? 3 : 1;
        f32 sum = w->price;
        int had = -1;                                                            /* (every third of those that are fitted; between these, and where there is no place, evenly) */
        for (int i=0;i<n && sum<least;i++) {
            if (i%every && i+1<n) continue;
            const int is = mgv_take(mgv.node+c->n0+i,w,o->widest,v+i);
            if (is<=0) sum += .8f*every*mgv_long(c,c->n0+i)/all;
            if (is>=0) { mgv_fill(v,had,i); had = i; }
        }
        if (sum>=least || had<0) continue;
        for (int j=had+1;j<n;j++) v[j] = v[had];
        mgv_smooth(v,c->n0,n,fit ? 3 : 1);
        sum = mgv_whole(c,v,sum+mgv_hop(c,v),least,NULL);
        if (sum>=least || !mgv_keep(c,v)) continue;
        least = sum; got = b;
    }
    if (got<0) return was;
    if (mvfx_log() && !mgv.asks) colo_log("moves camera: move-%u: ticks %d to %d with a giant about: %.2f, now %.2f: %s, turned by %.0f degrees, from %.2f of the distance\n",mv.nat,c->from,c->to-1,(double)was,(double)least,
                             mgv_name(o->way[got].how),(double)(o->way[got].by*57.29578f),(double)o->way[got].part);
    return least;
}
/* No one way is right for all of a long shot whose picture wanders over the field: the cheapest line from one to another, as calm as may be. What is right as it is stays so.
 * From one to another it goes by a cut half way between two keys, if they are far apart and no other cut is near, or evenly. Then the picture on the way is looked at, too: for each
 * the one it comes from is asked for that only as long as it could be the cheapest. */
static f32 mgv_line(MgvShot* c, f32 was, f32 widest)
{
    enum { KEYS = 12, WAYS = 160, TURNS = 12, TRIES = 2 };
    static const f32 part[] = { 1, .7f, 1.45f }, price[] = { 0, .06f, .06f };
    static MgvWay way[WAYS];
    static MgvView at[WAYS][KEYS], v[MGV_NODES];
    static f32 cost[WAYS][KEYS], sum[WAYS][KEYS];
    static u8 from[WAYS][KEYS], by_cut[WAYS][KEYS];
    const int len = c->to-c->from, n = c->n1-c->n0, keys = (int)gmm_bound(1+ceilf(len/26.f),2,KEYS);
    int key[KEYS], is[KEYS], ways = 0, b = 0, cut = 0;
    if (n<2*keys || len<40) return was;
    for (int k=0;k<keys;k++) key[k] = c->n0+(n-1)*k/(keys-1);
    way[ways++] = (MgvWay){ MGV_PLAIN, 0, 1, 0, 0 };
    for (int how=0;how<MGV_UPPER+2*MGV_WITH;how++) {
        const int fit = how>=MGV_UPPER;
        if (how==MGV_MIDDLE || !mgv_fits(how,c->n0,c->n1)) continue;
        for (int i=0;i<(fit ? 1 : 3);i++) for (int j=0;j<TURNS && ways<WAYS;j++) {
            const int turn = j&1 ? -(j+1)/2 : j/2;
            way[ways++] = (MgvWay){ how, turn*(6.2831853f/TURNS), part[i], price[i]+.10f*fabsf((f32)turn)/(TURNS/2)+(fit ? .04f : 0), 0 };
        }
    }
    for (int k=0;k<keys;k++) {
        const MgvNode* q = mgv.node+key[k];
        const f32 dt = k ? (f32)(q->f-mgv.node[key[k-1]].f) : 1, own = k ? 1.3f*mgv_apart(&mgv.node[key[k-1]].m,&q->m) : 0;
        const f32 span = .5f*(k+1<keys ? mgv.node[key[k+1]].f-q->f : 0)+.5f*(k ? dt : 0);
        const f32 stray = k ? mgv_strays(key[k-1],key[k]) : 0;
        f32 least = 9;
        for (int w=0;w<ways;w++) { cost[w][k] = mgv_take(q,way+w,widest,at[w]+k)>0 ? mgv_cost(q,at[w]+k,NULL)+(w ? mgv_other(q,at[w]+k) : 0)+way[w].price : 9; least = fminf(least,cost[w][k]); }
        const int half = k ? mgv.node[(key[k-1]+key[k]+1)/2].f : 0, cuts = k && half>=c->from+MGV_APART && half<=c->to-MGV_APART;
        for (int w=0;w<ways;w++) {
            f32 best = k ? sum[w][k-1]+(w ? 0 : .20f*stray) : 0, one[TRIES];
            int o = w, who[TRIES], tries = 0;
            by_cut[w][k] = 0;
            if (k && w && cost[w][k]>least+.7f) { sum[w][k] = 1.e9f; from[w][k] = 0; continue; }
            for (int x=0;x<ways && k;x++) {
                if (x==w || sum[x][k-1]+6>=(tries<TRIES ? best : fminf(best,one[TRIES-1]))) continue;
                const f32 far = mgv_apart(at[x]+k-1,at[w]+k), by = fmaxf(0,far-own), s = sum[x][k-1]+6+.20f*by+fmaxf(0,by-1.7f*dt);
                if (cuts && far>30 && !by_cut[x][k-1] && sum[x][k-1]+8<best) { best = sum[x][k-1]+8; o = x; by_cut[w][k] = 1; }
                if (s>=(tries<TRIES ? best : fminf(best,one[TRIES-1]))) continue;
                int to = tries<TRIES ? tries++ : TRIES-1;
                for (;to>0 && one[to-1]>s;to--) { one[to] = one[to-1]; who[to] = who[to-1]; }
                one[to] = s; who[to] = x;
            }
            for (int t=0;t<tries && one[t]<best;t++) {
                const f32 ends = .5f*(cost[who[t]][k-1]+cost[w][k]);
                f32 more = 0;
                for (int j=0;j<2;j++) {
                    const MgvNode* mid = mgv.node+(key[k-1]*(2-j)+key[k]*(1+j))/3;
                    MgvView u = mgv_between(at[who[t]]+k-1,at[w]+k,mvc_soft((1+j)/3.f));
                    more += .33f*dt*fmaxf(0,(mgv_walls(&u) ? mgv_cost(mid,&u,NULL) : 1.2f)-ends);
                }
                if (one[t]+more<best) { best = one[t]+more; o = who[t]; by_cut[w][k] = 0; }
            }
            sum[w][k] = best+cost[w][k]*span; from[w][k] = (u8)o;
        }
    }
    for (int w=1;w<ways;w++) if (sum[w][keys-1]<sum[b][keys-1]) b = w;
    const f32 most = was-fmaxf(6.f/len,.1f*was);
    if (sum[b][keys-1]>most*len) return was;
    for (int k=keys-1;k>=0;k--) { is[k] = b; if (k && by_cut[b][k]) { mgv.here[(key[k-1]+key[k]+1)/2] = 1; cut++; } b = from[b][k]; }
    f32 all = 0;
    int had = -1;
    for (int i=0,k=0;i<n;i++) {
        const MgvNode* q = mgv.node+c->n0+i;
        while (k+2<keys && key[k+1]<=c->n0+i) k++;
        const MgvWay *x = way+is[k], *z = way+is[k+1];
        const int half = (key[k]+key[k+1]+1)/2;
        const f32 t = x==z ? 0 : mgv.here[half] ? c->n0+i>=half : mvc_soft((q->f-mgv.node[key[k]].f)/(f32)(mgv.node[key[k+1]].f-mgv.node[key[k]].f));
        MgvView then;
        int ok = mgv_take(q,x,widest,v+i);
        if (t>0) {
            const int is = mgv_take(q,z,widest,&then);
            if (ok<0 || t>=1) { v[i] = then; ok = is; } else if (is>=0) { v[i] = mgv_between(v+i,&then,t); ok = t<1 && !mgv_walls(v+i) ? -1 : ok && is; }
        }
        if (mgv.here[c->n0+i]) { for (int j=had+1;j<i && had>=0;j++) v[j] = v[had]; had = ok>=0 ? i : had; if (ok<0) mgv.here[c->n0+i] = 0; } else if (ok>=0) { mgv_fill(v,had,i); had = i; }
        all += ((ok>0 ? 0 : .5f)+x->price+t*(z->price-x->price))*mgv_long(c,c->n0+i)/len;
    }
    if (had<0) all = 1.e9f;
    else {
        for (int j=had+1;j<n;j++) v[j] = v[had];
        mgv_smooth(v,c->n0,n,2);
        all = mgv_whole(c,v,all+8*cut/(f32)len+mgv_hop(c,v),most,NULL);
    }
    if (all>=most || !mgv_keep(c,v)) all = was;
    memset(mgv.here+c->n0,0,(size_t)n);
    if (all>=was) return was;
    if (mvfx_log()) {
        colo_log("moves camera: move-%u: ticks %d to %d with a giant about: %.2f, now %.2f, on the way, %d cuts:\n",mv.nat,c->from,c->to-1,(double)was,(double)all,cut);
        for (int k=0;k<keys;k++) if (!k || is[k]!=is[k-1]) colo_log("moves camera: move-%u:     from %d on %s, turned by %.0f degrees, from %.2f of the distance\n",mv.nat,mgv.node[key[k]].f,mgv_name(way[is[k]].how),(double)(way[is[k]].by*57.29578f),(double)way[is[k]].part);
    }
    return all;
}
/* the shots, from cut to cut; 0: no giant is about */
static int mgv_split(void)
{
    int giants = 0;
    mgv.shots = mgv.views = 0;
    for (int k=0;k<mgv.bodies;k++) giants |= mgv.body[k].n && mgv.body[k].giant;
    if (!giants || mgv.nodes<2) return 0;
    mgv_trunks();
    mgv.blow = mgv.self ? MGV_TICKS+40 : mvtime_felt(!mv.hit ? (int)mv.frames/2 : mv.tfr<mv.frames && mv.tfr<mv.hit ? (int)mv.tfr : (int)mv.hit);
    for (int f=0;f<mgv.ticks;f++) if (f && mgv.step[f]<4+2.2f*fmaxf(mgv.step[f-1],mgv.step[f+1])) mgv.cut[f] = 0;     /* (a view that is swung round fast is none that is cut) */
    mgv.close = 1;
    for (int i=0;i<mgv.nodes;i++) { MgvNode* q = mgv.node+i; mgv_asks(q); mgv_cost(q,&q->p,&q->right); q->right = 1-gmm_bound(4*q->right,0,1); }
    mgv.close = 0;
    for (int i=0;i<mgv.nodes && mgv.shots<MGV_SHOTS;) {
        MgvShot* c = mgv.shot+mgv.shots++;
        int j = i+1;
        while (j<mgv.nodes && !mgv.cut[mgv.node[j].f]) j++;
        *c = (MgvShot){ mgv.node[i].f, j<mgv.nodes ? mgv.node[j].f : mgv.ticks, i, j, 0, 0 };
        i = j;
    }
    return 1;
}
static void mgv_turns(void);
/* the user stands in a picture so that one sees him */
static int mgv_there(const MgvNode* q, const MgvView* v)
{
    MgvSee s[MGV_BODIES];
    mgv_look(q,v,s);
    return s[0].mid>0 && s[0].in>.45f && s[0].tall>.07f && s[0].hid<.6f;
}
/* Where the walls take away from a giant target what a view of both is meant to show of him, the older rule goes to the user's side: from there all of him is in the picture, and the user, too, if
 * there is room for both (host/gen8_dmxcam.inc, dc_target_walls). For the script a user before a giant may be a dot, or under the picture; so what is found here goes without him sometimes, for all of
 * a long move even. If it does, and that older view has him and nothing is wrong with it, that is the one. It stands still from cut to cut. */
static void mgv_older(MgvShot* c, f32 now)
{
    static MgvView v[MGV_NODES];
    const int n = c->n1-c->n0;
    int got = 0;
    f32 ours = 0, his = 0, all = 0, bad;
    if (mgv.self || !(mgv.body[1].n && mgv.body[1].giant)) return;
    for (int i=0;i<n;i++) {
        const MgvNode* q = mgv.node+c->n0+i;
        if (q->subject>=0 || !(q->on&1)) continue;
        all += mgv_long(c,c->n0+i);
        if (mgv_there(q,c->ours ? mgv.view+c->view+i : &q->p)) ours += mgv_long(c,c->n0+i);
    }
    if (all-ours<fmaxf(16,.5f*all)) return;
    for (int i=0;i<n && !got;i+=3) {
        const MgvNode* q = mgv.node+c->n0+i;
        const DcView meant = dc_view(q->m.eye,q->m.at,q->m.lens);
        if (q->subject>=0 || (q->on&3)!=3) continue;
        v[0] = q->p;
        dc_target_walls(0,0,1,NULL,0,&meant,v[0].eye,v[0].at,&v[0].lens);        /* (it forgets the view before) */
        dc_target_walls(mv.tgt,1,1,mgv.body[0].feet,mgv.body[0].top,&meant,v[0].eye,v[0].at,&v[0].lens);
        got = memcmp(v,&q->p,sizeof *v)!=0;
    }
    if (!got) return;
    for (int i=1;i<n;i++) v[i] = v[0];
    for (int i=0;i<n;i++) if (mgv.node[c->n0+i].subject<0 && mgv.node[c->n0+i].on&1 && mgv_there(mgv.node+c->n0+i,v)) his += mgv_long(c,c->n0+i);
    if (his<ours+fmaxf(16,.5f*all)) return;
    const f32 sum = mgv_whole(c,v,0,now+.4f,&bad);
    if (sum>=now+.4f || bad>=4 || !mgv_keep(c,v)) return;
    if (mvfx_log()) colo_log("moves camera: move-%u: ticks %d to %d with a giant about: %.2f, now %.2f: from the user's side, with both of them\n",mv.nat,c->from,c->to-1,(double)now,(double)sum);
}
/* No view with both of them was to be had, and what has been found for a foe who is no giant is without the user, or has him far smaller than the script (mgv_as_ever): the foe is not asked for there
 * at all, then, and the shot is looked at once more. As a rule it stays as it is. */
static int mgv_gives_up(MgvShot* c)
{
    const int close = mgv.close;
    f32 gone = 0;
    if (!c->ours) return 0;
    for (int i=c->n0;i<c->n1;i++) if (mgv.node[i].ever) {
        const MgvNode* q = mgv.node+i;
        MgvSee s[MGV_BODIES];
        mgv_look(q,mgv.view+c->view+i-c->n0,s);
        if (s[0].mid<=0 || s[0].in<=.45f || s[0].hid>=.6f || s[0].tall<=fmaxf(.07f,.4f*q->tall[0])) gone += mgv_long(c,i);
    }
    if (gone<6) return 0;
    mgv.views = c->view; c->ours = 0;
    mgv.close = 1;
    for (int i=c->n0;i<c->n1;i++) {
        MgvNode* q = mgv.node+i;
        if (i>c->n0) mgv.here[i] = mgv.cut[q->f] = 0;
        if (!q->ever) continue;
        for (int k=1;k<mgv.bodies;k++) q->ask[k] = 0;
        q->who &= 1;
        mgv_cost(q,&q->p,&q->right); q->right = 1-gmm_bound(4*q->right,0,1);
    }
    mgv.close = close;
    return 1;
}
static void mgv_plan(void)
{
    struct timespec began, done;
    mgv.made = 1;
    if (mvfx_log()) clock_gettime(CLOCK_THREAD_CPUTIME_ID,&began);
    mgv_turns();
    if (!mgv_split()) { mgv.nodes = 0; return; }
    for (int s=0;s<mgv.shots;s++) {
        MgvShot* c = mgv.shot+s;
        MgvWays ways;
        f32 bad, was, now;
        int right, again = 0;
        if (c->to-c->from<6) continue;
        do {
            was = mgv_plain(c,&bad);
            const int strays = mgv_strays(c->n0,c->n1-1)>MGV_STRAY;
            f32 left = bad;
            right = bad<4 && !strays;
            now = right ? was : mgv_bridge(c,was,&left);
            if (now>=was) left = bad;
            if (!right && (left>=4 || strays)) {
                mgv_rough(c,now,&ways);
                now = mgv_fine(c,now,&ways);
                if (now>.22f) now = mgv_line(c,now,ways.widest);
            }
        } while (!again++ && mgv_gives_up(c));
        mgv_older(c,now);
        if (!c->ours) {
            if (!right && mvfx_log()) colo_log("moves camera: move-%u: ticks %d to %d with a giant about: %.2f, nothing better\n",mv.nat,c->from,c->to-1,(double)was);
            continue;
        }
        for (int k=(c->from+1)/2;2*k<c->to && k<MVB_NODES;k++) for (int i=0;i<MVB_WAYS;i++) mvc_plan.cost[k][i] = .15f*fabsf(mvc_tilt(i));     /* (the bars' tilt was reckoned for the view as it was) */
    }
    mgv_lifts();
    if (mvfx_log()) {
        clock_gettime(CLOCK_THREAD_CPUTIME_ID,&done);
        colo_log("moves camera: move-%u: its %d shots with a giant about looked at in %.2f ms\n",mv.nat,mgv.shots,1.e3*(double)(done.tv_sec-began.tv_sec)+1.e-6*(double)(done.tv_nsec-began.tv_nsec));
    }
}
/* how good the best of these ways is, looked at in all of the shot (`sum`: as a few of its ticks have it) */
static f32 mgv_all_of(MgvShot* c, f32 was, f32 sum, const MgvWays* ways)
{
    mgv.asks = 1;
    sum = fmaxf(sum,mgv_fine(c,was,ways));
    mgv.asks = c->ours = mgv.views = 0;
    return sum;
}
/* A giant who takes no part, and no way past him: he is out of the shot, as the others are who stand in the way (host/move_doubles.h, mvd_veil). */
static int mgv_veils(int (*out)(gptr seq, int from, int to))
{
    u32 idle = 0;
    int any = 0;
    for (int k=2;k<mgv.bodies;k++) if (mgv.body[k].n && mgv.body[k].giant && !mgv.body[k].more) idle |= 1u<<k;
    if (!idle || !mgv_split()) return 0;
    mgv_turns();                                                                 /* (one who has turned to the other by then hides more, or less) */
    for (int s=0;s<mgv.shots;s++) {
        MgvShot* c = mgv.shot+s;
        MgvWays ways, with = { .n = 0 };
        f32 least = 1.e9f, plain = 0;
        u32 best = 0, there = 0;
        int few = 0;                                                             /* what `least` says is from a few ticks only */
        for (int i=c->n0;i<c->n1;i++) there |= mgv.node[i].on;
        if (c->to-c->from<8 || !(there&idle)) continue;
        for (u32 off=0;off<1u<<MGV_BODIES;off+=4) {
            if ((off&~(idle&there)) || (off && least<.22f)) continue;
            f32 bad;
            int all = 1;
            mgv.off = off;
            f32 sum = mgv_plain(c,&bad);
            if (bad<4) sum = off ? sum : 0;
            else {
                const f32 was = sum;
                sum = mgv_rough(c,was,&ways);
                all = sum<.22f;                                                  /* (a few of its ticks say so: does all of the shot?) */
                if (all) sum = mgv_all_of(c,was,sum,&ways);
                else if (!off) { with = ways; plain = was; few = 1; }
            }
            if (off) sum += .04f+.06f*__builtin_popcount(off);
            if (few && off && !best && all && sum>=least-.04f) { mgv.off = few = 0; least = mgv_all_of(c,plain,least,&with); }     /* (like with like) */
            if (sum<least-.04f) { least = sum; best = off; }
        }
        mgv.off = 0;
        for (int k=2;k<mgv.bodies;k++) if (best>>k&1) any |= out(mgv.body[k].seq,c->from,c->to);
    }
    return any;
}
/* The view as it is played instead of `v`; 0: that stays. Between its nodes it goes a smooth way. */
static int mgv_shown(int f, MgvView* v)
{
    int s = 0;
    while (s<mgv.shots && mgv.shot[s].to<=f) s++;
    if (s>=mgv.shots || f<mgv.shot[s].from || !mgv.shot[s].ours) return 0;
    const MgvShot* c = mgv.shot+s;
    int i = c->n0;
    while (i+1<c->n1 && mgv.node[i+1].f<=f && (i+2<c->n1 || mgv.cut[mgv.node[i+1].f])) i++;
    const MgvView* a = mgv.view+c->view+i-c->n0;
#define MGV_ENDS(k) ((k)>=c->n1 || mgv.cut[mgv.node[k].f])
    if (MGV_ENDS(i+1)) { *v = *a; return 1; }
    const f32 t0 = (f32)mgv.node[i].f, t1 = (f32)mgv.node[i+1].f, h = fmaxf(1,t1-t0), t = gmm_bound(((f32)f-t0)/h,0,1), t2 = t*t, t3 = t2*t;
    for (int k=0;k<7;k++) {
        const f32 p0 = ((const f32*)a)[k], p1 = ((const f32*)(a+1))[k];
        const f32 m0 = i>c->n0 && !mgv.cut[mgv.node[i].f] ? (p1-((const f32*)(a-1))[k])*h/fmaxf(1,t1-(f32)mgv.node[i-1].f) : p1-p0, m1 = !MGV_ENDS(i+2) ? (((const f32*)(a+2))[k]-p0)*h/fmaxf(1,(f32)mgv.node[i+2].f-t0) : p1-p0;
        ((f32*)v)[k] = (2*t3-3*t2+1)*p0+(t3-2*t2+t)*m0+(3*t2-2*t3)*p1+(t3-t2)*m1;
    }
#undef MGV_ENDS
    return 1;
}
/* A shot that is right as it is goes on hanging on the giant's body, and he has left the pose that he waits in: two units at his head become thirty where the lens stands, and the walls
 * then make another view of it than the one that was looked at (Close Combat in a hall: the blows were out of the picture). As far as it has become another one, that one is shown. */
static void mgv_looked(int f, MgvView* v)
{
    int i = 0;
    u32 giants = 0;
    if (!mgv.nodes) return;
    while (i+1<mgv.nodes && mgv.node[i+1].f<=f) i++;
    const MgvNode *a = mgv.node+i, *b = a+1;
    for (int k=0;k<mgv.bodies;k++) if (mgv.body[k].giant) giants |= 1u<<k;
    if (!(a->on&a->who&~mgv.off&giants)) return;
    const MgvView then = i+1<mgv.nodes && !mgv.cut[b->f] ? mgv_between(&a->p,&b->p,(f32)(f-a->f)/fmaxf(1,(f32)(b->f-a->f))) : a->p;
    const f32 t = mvc_soft((mgv_apart(&then,v)-4)/8);
    if (t>0) *v = mgv_between(v,&then,t);
}
/* All of a giant is in a picture but his face, which is a little over its upper edge: that does not say who he is. The lens becomes as much wider as it takes, and looks up by half of
 * that, so that the lower edge stays where it is and nobody leaves the picture. The ticks before and after go along, evenly: the view tilts slowly at most, and one that stands still
 * stays so. This is for every shot, also for those that are right as they are. */
static void mgv_lifts(void)
{
    static f32 need[MGV_NODES], most[MGV_NODES];
    const int close = mgv.close;
    int from = 0, off = 0;
    mgv.close = 1;
    for (int i=0;i<mgv.nodes;i++) {
        const MgvNode* q = mgv.node+i;
        MgvView v = q->p;
        MgvSee s[MGV_BODIES];
        need[i] = 0;
        if (mgv.cut[q->f]) { from = i; off = 0; }
        (void)mgv_shown(q->f,&v);
        mgv_look(q,&v,s);
        for (int k=0;k<mgv.bodies;k++) if ((q->on&q->who&~mgv.off)>>k&1 && mgv.body[k].giant && s[k].in>.35f && s[k].peak>0) {
            f32 up = mgv_over(&v,s[k].peak)+4;
            if (up>MGV_LIFT+4 || v.lens+up>76) up = s[k].over>0 ? mgv_over(&v,s[k].over)+4 : 99;        /* (without the tip of his horn, then) */
            if (up>MGV_LIFT+4 || v.lens+up>76) continue;
            need[i] = fmaxf(need[i],up);
            off |= !s[k].head || s[k].peak>.99f;
        }
        if (!off && (i+1==mgv.nodes || mgv.cut[q[1].f])) while (from<=i) need[from++] = 0;       /* (his face is in it from cut to cut: that stays as it is) */
    }
    mgv.close = close;
    for (int even=0;even<2;even++) for (int i=0;i<mgv.nodes;i++) {              /* the most that any of them needs, then the mean of that */
        int a = i, b = i;
        f32 all = 0;
        while (a>0 && !mgv.cut[mgv.node[a].f] && mgv.node[a-1].f>=mgv.node[i].f-MGV_EVEN) a--;
        while (b+1<mgv.nodes && !mgv.cut[mgv.node[b+1].f] && mgv.node[b+1].f<=mgv.node[i].f+MGV_EVEN) b++;
        for (int j=a;j<=b;j++) all = even ? all+most[j] : fmaxf(all,need[j]);
        if (even) mgv.node[i].lift = all/(f32)(b-a+1); else most[i] = all;
    }
}
static void mgv_lifted(int f, MgvView* v)
{
    int i = 0;
    if (!mgv.nodes) return;
    while (i+1<mgv.nodes && mgv.node[i+1].f<=f) i++;
    const MgvNode *a = mgv.node+i, *b = a+1;
    f32 up = a->lift;
    if (i+1<mgv.nodes && !mgv.cut[b->f]) up += (b->lift-up)*(f32)(f-a->f)/fmaxf(1,(f32)(b->f-a->f));
    const f32 d[3] = { v->at[0]-v->eye[0], v->at[1]-v->eye[1], v->at[2]-v->eye[2] }, flat = hypotf(d[0],d[2]), far = hypotf(flat,d[1]);
    if (!(up>.01f) || flat<.05f*far) return;
    const f32 pitch = fminf(1.5f,atan2f(d[1],flat)+.5f*up*.01745329252f);
    v->at[0] = v->eye[0]+far*cosf(pitch)*d[0]/flat; v->at[1] = v->eye[1]+far*sinf(pitch); v->at[2] = v->eye[2]+far*cosf(pitch)*d[2]/flat;
    v->lens = fminf(fmaxf(v->lens,76),v->lens+up);
}
static void mgv_note(const MvcState* state, const MvcPose* p, const MvcActor* a, int self, f32 uf, int f)
{
    const MvcPose* m = &mvc_script;
    if (f<0 || f>=MGV_TICKS) return;
    const int go = f && f==mgv.ticks, cut = !go || (state->shot && !(state->keyed && state->goes_on)), n = mgv.nodes;
    mgv.step[f] = go ? mvc_apart(&mgv.last,m)+57.3f*fabsf(logf(fmaxf(.5f,mvc_length(m->eye,m->at))/fmaxf(.5f,mvc_length(mgv.last.eye,mgv.last.at)))) : 0;
    mgv.last = *m; mgv.step[f+1] = 0; mgv.cut[f] = (u8)cut; mgv.ticks = f+1;
    if (n>=MGV_NODES || !(cut || p->subject!=mgv.node[n-1].subject || f>=mgv.node[n-1].f+4)) return;
    MgvNode* q = mgv.node+n;
    mgv.nodes = n+1; mgv.self = self; mgv.uf = uf;
    q->f = f; q->subject = self ? 0 : p->subject; q->on = 0;
    for (int w=0;w<2;w++) {
        f32 turn[3];
        for (int k=0;k<3;k++) q->off[w][k] = a[w].foot[k]-a[w].base[k]-(k==1 ? a[w].hang : 0);
        mvpose_track(&mvp.a[w].turn,f,turn); q->turn[w] = turn[0]*.01745329252f;
    }
    /* (on the field of four the script has commands of its own for who is out of sight: there Memento's user stays, and the lens has to see past him) */
    const int four = mvd.on && mvd.script && mvp.hide && !mvfx_hurt_row;
    for (int k=0;k<mgv.bodies;k++) if (mgv.body[k].n && (k<2 ? (four ? mvd_seen(mgv.body[k].seq,f) : !mv.hidden[k]) : mvd_there(mgv.body[k].seq))) q->on |= 1u<<k;
    for (int k=0;k<3;k++) { q->m.eye[k] = m->eye[k]; q->m.at[k] = m->at[k]; q->p.eye[k] = p->eye[k]; q->p.at[k] = p->at[k]; }
    q->m.lens = m->lens; q->p.lens = p->lens;
}
/* The turns that the run-through does not know: on the field of four each looks at the one it has to do with (host/move_doubles.inc, mvd_look). They are gone through here, and the actors are
 * given back as they were */
static void mgv_turns(void)
{
    for (int w=0;w<2 && mvd.on && !(w && mgv.self);w++) {
        const MvActor was = mvp.a[w];
        int before = -1;
        for (int i=0;i<mgv.nodes;i++) {
            MgvNode* q = mgv.node+i;
            mvp.a[w].yaw = q->turn[w]*57.29577951f;
            mvd_look(w,before,q->f);
            q->turn[w] = mvp.a[w].yaw*.01745329252f;
            before = q->f;
        }
        mvp.a[w] = was;
    }
}
/* whether the shots of this move are looked at beforehand: then nothing else corrects a view of a giant tick by tick, so that what was looked at is what is played */
static int mgv_takes(const MvcState* state) { return mgv_on() && (state->fresh || (mgv.of==mv.started && mgv.run==(int)(state-mvc_state))); }
static void mvc_with_giants(MvcState* state, MvcPose* p, const MvcActor* a, f32 uf, int self, f32 sx, f32 sy, int f, int fresh, int again)
{
    const int run = (int)(state-mvc_state);
    if (fresh) {
        if (mgv.of!=mv.started || mgv.run!=run || (!mgv.made && mgv.ticks<2)) {
            mgv.of = 0;
            if (!g8d_on() || !mgv_on()) return;
            mgv_measure(self);
            int giants = 0;
            for (int k=0;k<mgv.bodies;k++) giants |= mgv.body[k].n && mgv.body[k].giant;
            if (!giants) return;
            mgv.of = mv.started; mgv.run = run; mgv.ticks = mgv.nodes = mgv.made = mgv.shots = 0; mgv.off = 0;
            mvc_fit_room(1,&mgv.room,&mgv.top);
            mgv.room = fmaxf(mgv.room,20); mgv.top = fmaxf(mgv.top,15);
            mgv.floor = fminf(a[0].base[1],a[1].base[1]);
        } else if (!mgv.made) mgv_plan();
    }
    if (mgv.of!=mv.started || mgv.run!=run) return;
    if (!mgv.made) { if (!again) mgv_note(state,p,a,self,uf,f); return; }
    MgvView v;
    memcpy(v.eye,p->eye,sizeof v.eye); memcpy(v.at,p->at,sizeof v.at); v.lens = p->lens;
    const int ours = mgv_shown(f,&v);
    if (!ours) mgv_looked(f,&v);
    mgv_lifted(f,&v);
    memcpy(p->eye,v.eye,sizeof p->eye); memcpy(p->at,v.at,sizeof p->at); p->lens = v.lens;
    if (ours && (sx || sy)) {                            /* (as mvc_settled has it) */
        const f32 lim = .095f*mvc_length(p->eye,p->at)*tanf(p->lens*.00872664626f);
        f32 x[3], y[3], z[3];
        mvc_axes(p,x,y,z);
        for (int k=0;k<3;k++) {
            const f32 d = x[k]*gmm_bound(sx*uf,-lim,lim)+y[k]*gmm_bound(sy*uf,-lim,lim);
            p->eye[k] += d; p->at[k] += d;
        }
    }
}
/* one of the others who is a giant (0: he is none, or this rule is off) */
static int mgv_giant(gptr seq)
{
    for (int k=2;k<mgv.bodies && mgv.of && mgv.of==mv.started;k++) if (mgv.body[k].n && mgv.body[k].giant && mgv.body[k].seq==seq) return 1;
    return 0;
}
/* Giants are out of shots now that the camera has been run through with them: once more, without. */
static int mgv_once_more(int (*out)(gptr seq, int from, int to))
{
    if (!mgv.of || mgv.of!=mv.started || !mgv_veils(out)) return 0;
    mgv.of = mvc_keeps.of = mvc_plan.of = 0;
    return 1;
}
