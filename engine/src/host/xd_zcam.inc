/* What the cameras of the Z-Moves, the Z dance and the Mega Evolution effect share (included by xd_zfx.inc).
 *
 * The arena's walls. Ultra Sun films its Z-Moves on an open field, from as far as 700 cm; XD's rooms and the added
 * arenas have walls at a third of that. Moving the eye in to the wall and widening the lens to make up for it does not
 * give the same picture: at an eighth of the distance no lens is wide enough, sheets made to fill the picture shrink
 * to a small rectangle in its middle, and an eye that was outside the trainer ends up inside its head. So the eye, the
 * aim and the lens stay the script's, and the arena gives way: its models are drawn from the depth at which the
 * picture is inside the walls (patches/series-xd/919-xd-script-camera-walls.patch), as a film set with a wall taken
 * out. Battlers, trainers and effects are never clipped. */
static struct {
    f32 eye[3], floor, body[12][4];   /* the last scripted shot: its eye, and who stands in it (place, reach) */
    int on, bodies;
    u32 key[13], cuts;
    f32 near;
    f32 rest[7];                      /* and as it was taken: eye, aim, lens (a script's last one stays till the battle's next) */
    f32 was[5];                       /* the last picture of one from behind a wall: eye, lens, the depth the arena was drawn from */
    int still;                        /* (a script's last one is resting) */
} arena;
static void arena_shot(const f32* eye, f32 floor)
{
    memcpy(arena.eye,eye,sizeof arena.eye);
    arena.floor=floor;
    arena.on=1;
    arena.bodies=arena.still=0;
}
static void arena_body(const f32* at, f32 reach)
{
    if (arena.bodies>=12) return;
    memcpy(arena.body[arena.bodies],at,3*sizeof(f32));
    arena.body[arena.bodies++][3]=reach;
}
/* the same for the Mega Evolution effect's camera (port_src/megafx_core.inc; vectors in the game's memory) */
void colo_script_shot(gptr eye, gptr at, f32 floor, f32 reach)
{
    f32 e[3], a[3];
    for (int k=0;k<3;k++) { e[k]=rdf32(eye+4*k); a[k]=rdf32(at+4*k); }
    arena_shot(e,floor);
    arena_body(a,reach);
}
/* From the real vertices (host/xd/modelhull.inc). */
extern int colo_model_box(gptr model, f32* lo, f32* hi);
extern int colo_battle_flight(void);   /* host/gen8_dmxcam.inc: the battle's camera flies over the arena as it opens */
extern int colo_model_holds(gptr model, const f32* at);
extern f32 colo_model_fit(gptr model, const f32* d, f32 fov, f32 high, f32 wide, f32* at, f32 limbs, u32 how);
/* how much of the arena the effect lets through at a frame (its backdrop drawn over it, its stage switched off):
 * 1 all of it, 0 dimmed as a Z-Move has it (.7) or gone. The events as port_src/xd/zfx.inc zfx_backdrop takes them. */
static f32 arena_shows(gptr block, u32 frame)
{
    if (!block) return 1;
    const gptr t=block+rd32(block+rd32(block+28)+12), events=block+rd32(t+8);
    f32 alpha=0;
    int out=0;
    for (u32 i=0;i<rd16(t+2);i++) {
        const gptr e=events+48*i;
        const u32 first=rd16(e), last=rd16(e+2), kind=rd8(e+4);
        if (first>frame) continue;
        if (kind==2) out=!rd8(e+5);
        if (kind==1) alpha+=(rdf32(e+0x18)-alpha)*(frame>=last || last<=first ? 1.0f : (f32)(frame-first)/(last-first));
    }
    return out ? 0 : 1-fminf(1,fmaxf(0,alpha)/.6f);
}
#include "xd_walls.inc"
/* this arena's row there, or -1: one of XD's own, or a wide one */
static int arena_known(void)
{
    const u32 row=fightFloor_GetFightFloorDataId(0);
    for (u32 i=0;i<sizeof arena_walls/sizeof arena_walls[0];i++) if (arena_walls[i].row==row) return (int)i;
    return -1;
}
/* how far inside the arena's walls a place is, seen from above (the walls stand on the floor: lamps, garlands and
 * trees that hang over it are not walls). The real ones in that direction where they are known and further than the circle */
static f32 arena_inside(const u16* room, const f32* p)
{
    f32 r=gmm_room_radius(room,p,10.0f);
    const int known=arena_known();
    if (known>=0) {
        const int s=(int)(atan2f(p[2],p[0])*11.459156f+72.0f);
        int at=255;
        for (int i=-1;i<2;i++) if (arena_walls[known].at[(s+i+72)%72]<at) at=arena_walls[known].at[(s+i+72)%72];
        r=fmaxf(r,at<255 ? (f32)at : 1e4f);
    }
    return r-2.0f-sqrtf(p[0]*p[0]+p[2]*p[2]);
}
/* the height over the floor from which even the middle of the arena is taken: a ceiling, or what hangs from it */
static f32 arena_roof(const u16* room)
{
    for (int b=2;b<GMM_NB;b++) {
        int taken=0;
        for (int s=0;s<GMM_NS;s++) taken+=room[s*GMM_NB+b]<20;
        if (taken>GMM_NS/2) return gmm_room_bands[b];
    }
    return 1e9f;
}
/* the ceiling of a closed room (host/gen8_dmxwalls.inc), over the floor */
static f32 arena_ceiling(void)
{
    f32 roof;
    g8d_room_roof(&roof);
    return roof>0 ? roof : 1e9f;
}
/* whether the ground in a picture is inside the walls: its lowest rays, in the middle and a little to either side (the
 * floor goes on some way behind the walls, and what is missing there in a corner is hardly seen) */
static int arena_ground(const u16* room, const f32* eye, const f32* d, f32 floor, f32 tv)
{
    const f32 flat=sqrtf(d[0]*d[0]+d[2]*d[2]);
    if (flat<.001f) return 0;
    const f32 x[3]={d[2]/flat,0,-d[0]/flat}, y[3]={d[1]*x[2],d[2]*x[0]-d[0]*x[2],-d[1]*x[0]};
    for (int i=-1;i<2;i++) {
        f32 r[3];
        for (int k=0;k<3;k++) r[k]=-d[k]+i*.4f*tv*x[k]-tv*y[k];
        if (r[1]>-1e-4f) continue;
        const f32 n=(floor-eye[1])/r[1], p[3]={eye[0]+n*r[0],floor,eye[2]+n*r[2]};
        if (arena_inside(room,p)<0) return 0;
    }
    return 1;
}
/* whether the wall before an eye can be left out of the picture: only as far as the near side of `who`, or of the nearer of a
 * Z-Move's two (colo_arena_near). Only where the walls are known: the circle may be a bench or a tree */
static int arena_clears(const u16* room, const f32* eye, const f32* d, const f32* who)
{
    f32 most=1e9f, p[3];
    if (arena_known()<0) return 1;
    for (int i=0;i<(who ? 1 : 2);i++) {
        const f32 *b=who ? who : zfx.p[2*i+1], reach=who ? who[4] : zfx.radius[i];
        f32 n=0;
        for (int k=0;k<3;k++) n+=(eye[k]-b[k])*d[k];
        if ((who || zfx.shown[i]) && n>reach) most=fminf(most,arena_inside(room,b)<0 ? n+reach : n-reach);
    }
    for (int k=0;k<3;k++) p[k]=eye[k]-most*d[k];
    return most>=1e9f || arena_inside(room,p)>=0;
}
/* Whether the nearer of an attack's two stands outside the walls himself, as large ones do in doubles, with ground all round:
 * a view of both stays where it is then. An eye inside the walls has left him behind and shows the empty floor. */
static int arena_beyond(const u16* room, const f32* eye, const f32* d)
{
    const int known=arena_known();
    const f32* one=NULL;
    f32 near=1e9f;
    if (!zfx.on || known<0 || !arena_walls[known].open) return 0;
    for (int i=0;i<2;i++) {
        const f32* b=zfx.p[2*i+1];
        f32 n=0;
        for (int k=0;k<3;k++) n+=(eye[k]-b[k])*d[k];
        if (zfx.shown[i] && n>zfx.radius[i] && n<near) { near=n; one=b; }
    }
    return one && arena_inside(room,one)<0;
}
/* A shot in full view of the arena. Its eye may stand behind a wall, which is not drawn then, as long as the ground in the
 * picture is before it: there is none behind some. Else it is moved in as far as that takes, the lens made as much wider,
 * to 70 degrees. Past that the picture shows less of the field, about the one it shows, who keeps his place in it (`who`:
 * his middle, his height, his reach); but he is not made larger than the picture, nor than a quarter more than he was,
 * and a shot of both, or of nobody, keeps most of what it shows. An eye over a ceiling comes down first, turned about what it looks at:
 * moved in until it is under it, it stood before the nose of a tall one. `shows`: from arena_shows, so it glides there as
 * a backdrop fades. `way`: how far the last picture's was moved in, and how much of the change this one takes. Returns
 * how much wider the picture is than the script's: sheets that hang on the camera are made for that one. */
static f32 arena_step_in(f32* eye, f32* at, f32 floor, f32* fov, f32 shows, const f32* who, f32* way)
{
    const u16* room=gmm_room();
    if (!room || shows<=0) return 1;
    const f32 top=floor+arena_ceiling()-2, tv=tanf(.008726646f**fov), most=fmaxf(tv,.7f);
    const f32 low=fminf(eye[1],floor+2);
    f32 v[3], d[3], n=0, t=1, size=0, deep=0, far=0, full=0;
    for (int k=0;k<3;k++) { v[k]=eye[k]-at[k]; n+=v[k]*v[k]; }
    n=fmaxf(.001f,sqrtf(n));
    const f32 flat=sqrtf(v[0]*v[0]+v[2]*v[2]);
    if (eye[1]>top && flat>.001f) {
        const f32 from=atan2f(v[1],flat), to=asinf(fmaxf(-1,fminf(1,(top-at[1])/n))), a=from-shows*fminf(.35f,from-fminf(from,to));
        for (int k=0;k<3;k+=2) v[k]*=n*cosf(a)/flat;
        v[1]=n*sinf(a);
    }
    for (int k=0;k<3;k++) d[k]=v[k]/n;
    if (who) {   /* (half of what he takes up and down, or of his width by the picture's; his near side counts) */
        size=fmaxf(.5f*who[3],.78f*who[4]); deep=.6f*who[4];
        for (int k=0;k<3;k++) far+=(at[k]+v[k]-who[k])*(at[k]+v[k]-who[k]);
        far=sqrtf(far);
        full=far>deep+1 ? fmaxf(.95f,1.25f*size/(tv*(far-deep))) : 1e9f;
    }
    for (;t>.2f;t-=.005f) {
        const f32 p[3]={at[0]+t*v[0],at[1]+t*v[1],at[2]+t*v[2]}, wide=fminf(tv/t,most);
        if (!who && arena_beyond(room,p,d)) break;
        if (p[1]<fmaxf(top,at[1])+.01f && (arena_inside(room,p)>=0 || (arena_ground(room,p,d,floor,wide) && arena_clears(room,p,d,who)))) break;
        if (size>0 ? size>full*wide*(t*far-deep) : t*wide<.7f*tv) break;
    }
    if (t<=.2f) t=1;   /* (it looks at something outside: moving in does not help) */
    if (way) t=way[0]+=(t-way[0])*way[1];
    t=1-(1-t)*shows;
    const f32 wide=fminf(tv/t,most), r=wide*t/tv;
    for (int k=0;k<3;k++) {
        if (who) at[k]=who[k]+r*(at[k]-who[k]);
        eye[k]=at[k]+t*v[k];
    }
    if (at[1]>=top) eye[1]-=shows*fmaxf(0,eye[1]-top);   /* (one taller than the room is seen from inside it) */
    eye[1]=fmaxf(eye[1],low);
    *fov=114.591559f*atanf(wide);
    return wide/tv;
}
/* For the battle's own cameras (host/xd/battleshot.inc): how far from `at` along `d` an eye can stand, up to `want`, inside
 * the arena or with all the ground it sees inside it (the wall between is not drawn then: colo_battle_room). */
f32 colo_arena_reach(const f32* at, const f32* d, f32 floor, f32 want)
{
    const u16* room=gmm_room();
    if (!room) return want;
    const f32 top=floor+arena_ceiling()-2;
    for (f32 n=want;n>1;n-=fmaxf(1,.02f*want)) {
        const f32 p[3]={at[0]+n*d[0],at[1]+n*d[1],at[2]+n*d[2]};
        if (p[1]<top && (arena_inside(room,p)>=0 || arena_ground(room,p,d,floor,.7f))) return n;
    }
    return 0;
}
/* The battle's own cameras go as far as 113 units from the middle, and further back from one that is very large. The added
 * arenas have their walls at 52 to 107: behind that of a closed room such a shot showed its black back, and before it
 * nothing but the floor. There it is taken as a script's in full view of the arena: about the one it looks at, else about
 * the field's middle. The walls are measured in steps, so what they take of a moving shot is eased; and he is measured
 * once, not as he moves his wings. */
int colo_battle_room(gptr eye, gptr at, gptr fov)
{
    static struct { f32 raw[7], way[2], who[5], to[5]; int one; u32 now; } last;
    /* (the flight over the arena as a battle opens was filmed in it: from outside, over its walls or through its gate. It stays as it
     * is in the game's own arenas, rows up to 65; the added ones have the flight of another) */
    const int flight=colo_battle_flight() && fightFloor_GetFightFloorDataId(0)<66;
    const u16* room=zfx.on || flight || dmh_off("COLO_SCRIPT_CAM_WALLS") ? NULL : gmm_room();
    const u32 now=colo_retrace_count();
    if (flight && !zfx.on) arena.on=0;
    f32 raw[7], e[3], a[3], lens, floor=1e9f, body[12][5], none[5]={0}, off=1, jump=0, moved=0;   /* (middle, height, reach) */
    const f32* who=NULL;
    int n=0, one=-1;
    if (!room) { last.now=0; return 0; }
    for (int k=0;k<3;k++) { raw[k]=e[k]=rdf32(eye+4*k); raw[3+k]=a[k]=rdf32(at+4*k); }
    raw[6]=lens=rdf32(fov);
    /* (one tick whose numbers are none stayed in last.who, which each view is eased from, for as long as the game ran: from then on every view from behind a wall was black) */
    for (int k=0;k<7;k++) if (!(fabsf(raw[k])<1e6f)) { last.now=0; return 0; }
    for (int k=0;k<12;k++) {
        const gptr seq=rd32(0x80478170u+16*(k/3)+4*(k%3)), model=seq && rd8(seq+6) ? dxh_model_of_seq(seq) : 0;
        f32 lo[3], hi[3], *b=body[n];
        if (!model) continue;
        n++;
        floor=fminf(floor,rdf32(model+0x1C));
        for (int j=0;j<3;j++) b[j]=rdf32(model+0x18+4*j)+(j==1?5:0);
        b[3]=10; b[4]=5;
        if (colo_model_box(model,lo,hi)) {
            for (int j=0;j<3;j++) b[j]=.5f*(lo[j]+hi[j]);
            b[3]=hi[1]-lo[1]; b[4]=.5f*fmaxf(hi[0]-lo[0],hi[2]-lo[2]);
        }
        const f32 miss=sqrtf((a[0]-b[0])*(a[0]-b[0])+(a[2]-b[2])*(a[2]-b[2]))/fmaxf(b[4],.5f*b[3]);
        if (miss<off) { off=miss; who=b; one=k; }
    }
    for (int k=0;k<7;k++) { jump=fmaxf(jump,fabsf(raw[k]-last.raw[k])); moved=fmaxf(moved,fabsf(raw[k]-arena.rest[k])); }
    if (!last.now || now-last.now>6 || jump>6) last.way[0]=last.way[1]=1;   /* (a cut) */
    else last.way[1]=1-expf(-(f32)(now-last.now)/12);
    memcpy(last.raw,raw,sizeof raw);
    last.now=now;
    const int in=arena_inside(room,e)>=0 && e[1]<floor+arena_ceiling()-2;
    if (!n || (in && last.way[0]>.999f)) { last.way[0]=1; return 0; }
    if (!who) {   /* (some of them aim at a place right before the eye) */
        f32 d[3], far=0, deep=0;
        for (int k=0;k<3;k++) { d[k]=a[k]-e[k]; far+=d[k]*d[k]; }
        far=fmaxf(.001f,sqrtf(far));
        for (int k=0;k<3;k++) deep+=d[k]/far*((k==1 ? floor+10 : 0)-e[k]);
        for (int k=0;k<3;k++) none[k]=a[k]=deep>far ? e[k]+deep*d[k]/far : a[k];
        who=none;
    }
    if (one<0 || one!=last.one || last.way[1]>=1) memcpy(last.to,who,sizeof last.to);
    last.one=one;
    for (int k=0;k<5;k++) {
        if (!(fabsf(last.who[k])<1e6f)) last.who[k]=last.to[k];
        last.who[k]+=(last.to[k]-last.who[k])*last.way[1];
    }
    if (moved<.05f) last.way[0]=1;   /* (a script's last view: moved in already as far as it should be) */
    else arena_step_in(e,a,floor,&lens,1,last.who,last.way);
    arena_shot(e,floor);
    arena.still=moved<.05f;
    for (int i=0;i<n;i++) arena_body(body[i],body[i][4]);
    for (int k=0;k<3;k++) { wrf32(eye+4*k,e[k]); wrf32(at+4*k,a[k]); }
    wrf32(fov,lens);
    return 1;
}
/* For the arena's models (_modelRenderModelSub): the depth from which they are drawn in this view, 0 for all of them.
 * Only for a shot whose eye is behind a wall or over the ceiling. The clip never takes the floor that the
 * picture shows inside the walls, nor what a battler in the picture stands on. */
f32 colo_arena_near(gptr view, f32 fov)
{
    const u16* room=arena.on ? gmm_room() : NULL;
    if (!room || !view || !(fov>0) || dmh_off("COLO_SCRIPT_CAM_WALLS")) return 0;
    u32 key[13];
    f32 m[12];
    for (int i=0;i<12;i++) { key[i]=rd32(view+4*i); m[i]=rdf32(view+4*i); }
    memcpy(&key[12],&fov,4);
    if (!memcmp(key,arena.key,sizeof key)) return arena.near;
    memcpy(arena.key,key,sizeof key);
    arena.near=0;
    f32 eye[3], diff=0;
    for (int k=0;k<3;k++) {
        eye[k]=-(m[k]*m[3]+m[4+k]*m[7]+m[8+k]*m[11]);
        diff+=(eye[k]-arena.eye[k])*(eye[k]-arena.eye[k]);
    }
    if (!(diff<.25f)) return 0;   /* (not that shot) */
    if (arena.still) {   /* (nothing of the arena comes back into a resting picture when the others are shown again) */
        f32 off=fabsf(fov-arena.was[3]);
        for (int k=0;k<3;k++) off=fmaxf(off,fabsf(eye[k]-arena.was[k]));
        if (off<.05f) return arena.near=arena.was[4];
    }
    const f32 floor=arena.floor, roof=floor+arena_roof(room);
    if (arena_inside(room,eye)>=0 && eye[1]<roof) return 0;
    const f32 tv=tanf(.008726646f*fov), th=tv*1.78f;
    f32 ray[9][3], limit=0;
    for (int i=0;i<9;i++) for (int k=0;k<3;k++)
        ray[i][k]=-m[8+k]+(i%3-1)*th*m[k]+(i/3-1)*tv*m[4+k];
    /* as far as whoever is in the picture, or the field's middle */
    for (int i=0;i<=arena.bodies;i++) {
        f32 at[3]={0,floor+10,0}, reach=20;
        if (i<arena.bodies) { memcpy(at,arena.body[i],sizeof at); reach=arena.body[i][3]; }
        else if (limit>0) break;
        f32 q[3]={0};
        for (int k=0;k<3;k++) for (int j=0;j<3;j++) q[j]+=m[4*j+k]*(at[k]-eye[k]);
        const f32 depth=-q[2];
        if (depth<=reach || fabsf(q[0])>depth*th+reach || fabsf(q[1])>depth*tv+reach) continue;
        /* (one who stands in the wall himself keeps nothing of it) */
        const f32 end=i<arena.bodies && arena_inside(room,at)<0 ? depth+reach : depth-reach;
        if (limit<=0 || end<limit) limit=end;
    }
    const int known=arena_known(), open=known>=0 && arena_walls[known].open;
    for (int i=0;i<3;i++) {   /* the lowest rays: where they meet the floor inside the walls, or any ground */
        if (ray[i][1]>-1e-4f) continue;
        const f32 n=(floor-eye[1])/ray[i][1], p[3]={eye[0]+n*ray[i][0],floor,eye[2]+n*ray[i][2]};
        if (n>0 && n<limit && (open || arena_inside(room,p)>=0)) limit=n;
    }
    int most=0;
    for (f32 n=2;n<limit;n+=fmaxf(1,.025f*n)) {
        int in=0;
        for (int i=0;i<9;i++) {
            f32 p[3];
            for (int k=0;k<3;k++) p[k]=eye[k]+n*ray[i][k];
            if (p[1]<floor && ray[i][1]<0) {   /* (under the floor: where it went through) */
                const f32 f=(floor-eye[1])/ray[i][1];
                p[0]=eye[0]+f*ray[i][0]; p[2]=eye[2]+f*ray[i][2];
            }
            in+=p[1]<roof && arena_inside(room,p)>=0;
        }
        if (in>most) { most=in; arena.near=n; }
        if (in==9) break;
    }
    if ((zfx.log || getenv("COLO_SCRIPT_CAM_LOG")) && arena.cuts++%30==0)
        colo_log("script camera: eye %.0f %.0f %.0f behind the arena's walls: drawn from depth %.0f (of %.0f, %d of 9 rays inside), fov %.0f\n",
                 (double)eye[0],(double)eye[1],(double)eye[2],(double)arena.near,(double)limit,most,(double)fov);
    memcpy(arena.was,eye,sizeof eye);
    arena.was[3]=fov; arena.was[4]=arena.near;
    return arena.near;
}
/* The game leaves a model out of a picture that its box is not in (_modelPreUpdate). The box of a room from another game can
 * be wrong (that of Treasure Eatery goes from -3.4e38 to 4.6e34): the whole of it was missing, black behind the floor, in
 * every shot that looks away from the field's middle. In a battle the arena's models are always drawn. */
int colo_arena_drawn(gptr model)
{
    return fightIsFight();
}
/* A shadow is laid on every mesh of the arena's shadow-taking model that the light reaches, at whatever depth. In the rooms
 * of the Elite Four and the Champion (rows 70 to 74) that model has two: the see-through floor, at height 0, and under it an
 * opaque bowl down to -72. Every shadow lay on both, and the one on the bowl, 17 to 70 units lower, showed through the floor
 * far from its body. There it is laid on the floor alone: 1 for a mesh that takes none (`flags`: the HSD_DObj's; DObjLoad
 * gives an opaque mesh 2, a see-through one 4). COLO_ARENA_SHADOW=0: on both, as before. */
int colo_arena_under_floor(u32 flags)
{
    static int on=-1;
    if (on<0) { const char* e=getenv("COLO_ARENA_SHADOW"); on=!(e && e[0]=='0'); }
    if (!on || !(flags&2) || !fightIsFight()) return 0;
    const u32 row=fightFloor_GetFightFloorDataId(0);
    return row>=70 && row<=74;
}
/* The painted lines of fourteen stadiums are sheets of their own, .08 to .32 over the floor, and they write their depth: what of a
 * Pokemon is lower than that ended at a line as at a board's edge (the hem and the feet of a small Mimikyu in arena 81; slime, tails,
 * toes). Now such a sheet is drawn where it was, but with the depth of the floor under it (HSD_DObjDisp), less a little so that it
 * still covers the floor: at the distance d the depth of a plane sheet*(.002+c*d) over it. c is what the depth needs there not to
 * flicker: eight steps of 2^-24, and for a lens near the floor what a 256th of a pixel makes. Tried on the arenas' own triangles, with
 * the renderer's own arithmetic, from thousands of places. Seen from so far or so high that it would come out higher than it is, every
 * sheet of the arena stays as it was. COLO_ARENA_LINES=0: always. */
static const struct { u8 row; struct { f32 low, high, floor; } sheet[4]; } arena_sheets[] = {   /* in the order in which they cover each other: the lowest and highest point, the floor there */
    {67, {{.08f,.08f}, {.16f,.16f}, {.24f,.32f}}},                              /* Turffield */
    {79, {{.08f,.08f}, {.16f,.16f}}},                                           /* Hulbury */
    {80, {{.08f,.08f}, {.24f,.32f}, {.32f,.32f}}},                              /* Motostoke */
    {81, {{.08f,.08f}, {.16f,.16f}, {.24f,.28f}, {.32f,.32f}}},                 /* Stow-on-Side */
    {82, {{.08f,.08f}, {.16f,.16f}}},                                           /* Ballonlea */
    {83, {{.042f,.043f}, {.081f,.0825f}, {.20f,.20f,.0015f}, {.32f,.32f,.0015f}}},      /* Circhester */
    {84, {{.0567f,.0635f}, {.0955f,.129f}, {.1353f,.149f,.0005f}, {.16f,.1835f,.0165f}}},   /* Hammerlocke */
    {85, {{.15f,.15f}, {.146f,.20f}}},                                          /* Stow-on-Side, Ghost (.20 where it lies on the other) */
    {86, {{.08f,.08f}, {.16f,.16f}, {.24f,.24f}}},                              /* Circhester, Ice */
    {87, {{.16f,.16f}, {.24f,.24f}}},                                           /* Wyndon */
    {88, {{.20f,.20f}, {.30f,.30f}}},                                           /* Link Battle Stadium */
    {89, {{.16f,.16f}, {.24f,.24f}}},                                           /* Wyndon, Link */
    {92, {{.08f,.19f}}},                                                        /* Naranja Court */
    {94, {{.10f,.10f}, {.20f,.20f}}},                                           /* Glass Hall */
};
/* the number of this arena there, from 1 on, or 0 */
int colo_arena_sheets(void)
{
    static int on=-1;
    if (on<0) { const char* e=getenv("COLO_ARENA_LINES"); on=!(e && e[0]=='0'); }
    extern u32 colo_drawing_behind(void);   /* (host/xd/faint_light.c) a ball's light, what the floor hides of it, is drawn with the arena and is no line of it */
    if (!on || colo_drawing_behind() || !fightIsFight()) return 0;
    const u32 row=fightFloor_GetFightFloorDataId(0);
    for (u32 i=0;i<sizeof arena_sheets/sizeof arena_sheets[0];i++) if (arena_sheets[i].row==row) return (int)i+1;
    return 0;
}
/* which sheet of it a mesh is that lies between these heights: 1 lies on the floor itself, 0: none */
int colo_arena_sheet(int arena, f32 low, f32 high)
{
    for (int i=0;i<4;i++) {
        const f32 at=arena_sheets[arena-1].sheet[i].low;
        if (at>0 && fabsf(low-at)<.0022f && high<arena_sheets[arena-1].sheet[i].high+.0022f) return i+1;
    }
    return 0;
}
/* how many steps of the depth one sheet is nearer than what lies under it, for an eye so high over the floor */
static f32 arena_sheet_step(f32 y, f32 near) { return 8+16777215.0f/150000*near/fmaxf(y,1); }
f32 colo_arena_sheet_steps(int sheet, f32 y, f32 near) { return sheet*arena_sheet_step(y,near); }
/* the depth range that puts the sheet at sheet*.002 over the floor for an eye at x y z; 0: it stays as it is */
f32 colo_arena_sheet_range(int arena, int sheet, f32 x, f32 y, f32 z, f32 near)
{
    if (near<=0) return 0;
    const f32 most=.002f+arena_sheet_step(y,near)/16777216*y/near*(sqrtf(x*x+z*z)+640);   /* (640: no line lies further out) */
    for (int i=0;i<4;i++) if ((i+1)*most>arena_sheets[arena-1].sheet[i].low-arena_sheets[arena-1].sheet[i].floor && arena_sheets[arena-1].sheet[i].low>0) return 0;
    const f32 low=arena_sheets[arena-1].sheet[sheet-1].low, down=low-arena_sheets[arena-1].sheet[sheet-1].floor-sheet*.002f;
    return y-low<.1f ? 0 : (y-low)/(y-low+down);
}
