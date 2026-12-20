/* Mode 4. A and B are relative to the two actual models in the chosen
 * lane. World tracks are in the field frame, z toward the attacker. The
 * rig is fitted to 4:3 after interpolation, before the camera-space shake.
 * A c47 or c50 can start with an instantaneous cut AND an ease on the same
 * tick. Preserve that first pose, including after a c14 visibility change. */
#ifdef MVFX_POSE_OFFSET
static void mvfx_pose_offset(int who, f32 delta[3]);
#endif
typedef struct {
    f32 eye[3], at[3], lens;
    int subject;
} MvcPose;
typedef struct {
    f32 base[3], foot[3], z[3], h, radius, unit;
} MvcActor;
typedef struct {
    int key, event, last;
    u32 start;
    f32 radius[2];
    MvcPose origin, prev;
} MvcState;
static MvcState mvc_state[DX_RUNS];

static f32 mvc_length(const f32* a, const f32* b)
{
    const f32 x = a[0]-b[0], y = a[1]-b[1], z = a[2]-b[2];
    return sqrtf(x*x+y*y+z*z);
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
    const int who = !self && (mv.hidden[0] || (!mv.hidden[1] && f >= cut));
    const MvcActor* a = actors+who;
    const f32 run = gmm_progress(f, who ? cut : 0, who || self ? mv.frames : cut);
    const f32 turn = (who ? -1 : 1)*(0.68f-0.24f*run);
    const f32 span = fmaxf(a->h, fmaxf(0.94f*a->radius, 103*uf));
    const f32 distance = span*(who ? 2.95f+0.4f*run : 3.3f-0.54f*run);
    MvcPose p;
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
    MvcPose p;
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
    const f32 ph = point == 0 || point == 15 || point == 32 ? 0 : point == 6 ? .7f : point == 8 ? .9f : .5f;
    /* Long offsets refer to the field, even for a very tall defender. */
    const f32 u = world || fabsf(v[2]) >= 1450.0f ? uf : a->unit;
    for (int i = 0; i < 3; i++) {
        const f32 side = i == 0 ? a->z[2] : i == 2 ? -a->z[0] : 0;
        const f32 h = i == 1 && !world ? ph*a->h : 0;
        const f32 o = world ? a->base[i] : a->foot[i];
        p.eye[i] = o+h+u*(side*v[0]+(i==1 ? v[1] : 0)+a->z[i]*v[2]);
        p.at[i] = o+h+u*(side*v[3]+(i==1 ? v[4] : 0)+a->z[i]*v[5]);
    }
    p.subject = world ? -1 : who;
    return p;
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
    const f32 travel = mvc_length(a[0].base,a[0].foot);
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
        p->at[i] = (mv.nat==383 ? q->base[i] : q->foot[i])+lead*q->z[i]+(i==1 ? height : 0);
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
        p->subject=-2;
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
        p->subject = -2;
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
            const f32 t=gmm_progress(f,181,304);
            who=0; x=.86f-.21f*t; z=.49f+.25f*t; y=.21f+.05f*t;
            range=fmaxf(540*uf,(4.0f-.32f*t)*a[0].h);
            height=.59f*a[0].h; p->lens=42.f;
            break;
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
        p->subject=-2; p->lens=44.f;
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
        p->at[1] = a[0].base[1]+1200.f*mv.ug;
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

static void mvc_compose(int f, MvcPose* p, const MvcActor* a, const MvcPose* backup,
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
    const f32 floor = fminf(a[0].base[1], a[1].base[1]);
    f32 room, top;
    gmm_fit_room(gmm_room(), &room, &top);
    room = fmaxf(room, 20.0f);
    top = fmaxf(15.0f, top);
    const f32 half_deg = .00872664626f;
    f32 tangent = tanf(p->lens*half_deg);
    if (!locked && who >= 0) {
        const MvcActor* q = &a[who];
        const f32 h = q->h, span = fmaxf(h, fminf(1.45f*h,95*uf));
        const f32 original[3] = {p->at[0],p->at[1],p->at[2]};
        const int charge = !who && (mv.nat==905 || mv.nat==10905);
        const f32 center = charge ? .92f : proxy ? .65f : .55f;
        const f32 mid = q->foot[1]+center*h;
        const f32 dx = p->at[0]-q->foot[0], dz = p->at[2]-q->foot[2];
        const f32 horiz = sqrtf(dx*dx+dz*dz);
        const f32 shift = fminf(.22f*span/fmaxf(.001f, horiz), .79f);
        p->at[0] = q->foot[0]+dx*shift; p->at[2] = q->foot[2]+dz*shift;
        p->at[1] = mid+gmm_bound(.7f*(p->at[1]-mid), (charge ? -.03f : proxy ? -.07f : -.10f)*h, .20f*h);
        const f32 allowance = fmaxf(.5f*h+fabsf(p->at[1]-mid), .76f*q->radius+shift*horiz);
        f32 near = fmaxf((charge ? 1.42f : proxy ? 1.08f : .89f)*span, 1.19f*allowance);
        f32 fx_margin = proxy && mv.hidden[who] ? 560*uf : 0;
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
    /* If an interpolated shot flies through a near battler lift the
     * dolly over it, instead of reversing its direction or losing a turn. */
    for (int i = 0; i < (self ? 1 : 2); i++) {
        if (mv.hidden[i]) continue;
        const MvcActor* q = a+i;
        const f32 dx = p->eye[0]-q->foot[0], dz = p->eye[2]-q->foot[2];
        const f32 r = fmaxf(q->radius, .42f*q->h)+uf*22;
        const f32 t = gmm_bound((1.46f-sqrtf(dx*dx+dz*dz)/r)/.46f, 0, 1);
        const f32 high = q->foot[1]+1.21f*q->h+12*uf;
        p->eye[1] += t*t*(3-2*t)*fmaxf(0, high-p->eye[1]);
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
    if (rr > room) { p->eye[0] *= room/rr; p->eye[2] *= room/rr; }
    const f32 minimum = fmaxf(2.6f, fminf(80*uf, .10f*before));
    p->eye[1] = gmm_bound(p->eye[1],floor+minimum,floor+top);
    /* A room ceiling can prevent an overhead pass above a giant. Slide
     * the lens around its near side instead of cutting through its body. */
    for (int i = 0; i < (self ? 1 : 2); i++) {
        if (mv.hidden[i]) continue;
        const MvcActor* q = a+i;
        const f32 ax = p->eye[0]-q->foot[0], az = p->eye[2]-q->foot[2];
        const f32 dy = p->eye[1]-q->foot[1];
        const f32 reach = fmaxf(q->radius,.45f*q->h)+uf*20;
        const f32 len = sqrtf(ax*ax+az*az);
        if (dy > q->h*1.1f || len >= reach) continue;
        const f32 ux = len > .001f ? ax/len : q->z[0];
        const f32 uz = len > .001f ? az/len : q->z[2];
        const f32 x = q->foot[0]+ux*reach, z = q->foot[2]+uz*reach;
        if (x*x+z*z <= room*room) { p->eye[0] = x; p->eye[2] = z; }
        else {
            const f32 d = sqrtf(q->foot[0]*q->foot[0]+q->foot[2]*q->foot[2]);
            if (d > .01f) {
                const f32 k = 1-fminf(reach,d+room)/d;
                p->eye[0] = k*q->foot[0]; p->eye[2] = k*q->foot[2];
            }
        }
    }
    const f32 after = mvc_length(p->eye,p->at);
    if (after < 1.0f) {
        /* A world-space tilt may aim directly at the room boundary.
         * In that singular case the substitute shot must respect the
         * same bounds, even if the actor itself is outside the cylinder. */
        *p = *backup;
        const f32 length = sqrtf(p->eye[0]*p->eye[0]+p->eye[2]*p->eye[2]);
        if (length > room) { p->eye[0]*=room/length; p->eye[2]*=room/length; }
        p->eye[1] = gmm_bound(p->eye[1],floor+2.6f,floor+top);
        if (mvc_length(p->eye,p->at) < 1.0f) {
            p->eye[0] *= .8f;
            p->eye[2] *= .8f;
            p->eye[1] = floor + (p->at[1] > floor+8 ? 3 : 13);
        }
        return;
    }
    p->lens = gmm_bound(atanf(tangent*fmaxf(1,before/after))/half_deg, 18, 80);
    /* A purely vertical look vector is singular for XD's fixed up axis. */
    if (fabsf(p->eye[0]-p->at[0])+fabsf(p->eye[2]-p->at[2]) < .01f) p->at[2] += .1f;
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
        const f32 h = fmaxf(1, target ? ht : hu);
        MvcActor* a = actors+i;
        a->h = h;
        if (fresh) {
            const gptr out = target ? x->tgt : x->out;
            const gptr model = out ? g8d_model_of(out) : 0;
            f32 reach = model ? colo_model_joint_radius(G(model)) : 0;
            if (model && reach > 2.1f*h) {
                const u32 id = figthOutPokemonGetPokemonDataId(out)&0xffff;
                reach = gmm_body_radius(h,reach,colo_model_radius_within(G(model),2.1f*h),id);
                /* A repeat can sample Ash-Greninja's previous throw at 4.6 heights.
                 * Keep the opening span near 1.2 heights on that pose alone. */
                if (!i && mv.source==1 && mv.nat==N_WATER_SHURIKEN && mv.hit_index &&
                    id==SP_GRENINJA_BOND && reach>3.f*h)
                    reach = 1.28f*h;
            }
            state->radius[i] = reach > 0 ? reach : h*.46f;
        }
        a->radius = state->radius[i];
        const f32 cm = fmaxf(1,dxh_env("COLO_MOVES_FX_CAM_CM",120.0f));
        a->unit = target && big ? uf : gmm_bound(h/cm,uf,3.0f*uf);
        f32 delta[3] = {0};
#ifdef MVFX_POSE_OFFSET
        mvfx_pose_offset(target,delta);
#endif
        for (int k = 0; k < 3; k++) {
            a->base[k] = pos[k]; a->foot[k] = pos[k]+delta[k];
            a->z[k] = target ? -x->ez[k] : x->ez[k];
        }
        if (fabsf(a->z[0])+fabsf(a->z[2]) < .001f) a->z[2] = target ? 1 : -1;
    }
    const MvcPose fallback = mvc_default(actors,self || mv.nat==883,f,uf);
    MvcPose p = fallback;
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
        case 891: begin=206; cut=207; end=215; break;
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
    const f32* row = mvc_track(x,track_frame,&kind);
    int locked = 0, event = -1;
    f32 sx = 0, sy = 0;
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
            MvcPose a = mvc_endpoint(actors,ca,row,uf,&fallback);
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
                    a = mvc_endpoint(actors,128,row,uf,&fallback);
            }
            const MvcPose b = mvc_endpoint(actors,cb,row+8,uf,&a);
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
        /* World-camera-only keys authored in shots.json. */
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
    if (!self) mvc_reframe(&p,f,actors,uf);
    state->prev = p; state->last = f;
    mvc_sword_field(f,actors,&p,uf,self,&locked);
    mvc_compose(f,&p,actors,&fallback,uf,self,locked,row && !kind && row[7]==0,sx,sy);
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
