/* Both cutscene players have the same world-space source skeleton. Fit that
 * choreography to the live trainer. No scene graph edits or animation clocks. */
enum { TR_LIMIT=160, TR_ROLES=15 };
typedef struct {
    int parent, driver, visibility;
    float stamp[3], rest[12];
} TrJoint;
typedef struct {
    const char *name;
    int count, bodies;
    float lens, scale[2];
    unsigned char body[2][TR_ROLES];
    TrJoint joint[TR_LIMIT];
} TrProfile;
#include "story_profiles.h"

typedef struct {
    const TrProfile *profile;
    gptr node[TR_LIMIT];
} TrActor;
static TrActor tr_max, tr_z;

/* Increase the camera's field of view only in trainer shots. A second
 * character, a large headdress or a broad silhouette needs more space. */
static float tr_lens(float fov,const TrProfile *p) {
    return 114.591559f*atanf(p->lens*tanf(.008726646f*fov));
}

static int tr_tree(TrActor *actor, gptr j, int *parents, int parent, int n) {
    while (j) {
        if (n < 0 || n >= TR_LIMIT) return -1;
        const int here = n++;
        actor->node[here] = j;
        parents[here] = parent;
        n = tr_tree(actor,rd32(j+0x10),parents,here,n);
        if (n < 0) return -1;
        j = rd32(j+8);
    }
    return n;
}

static int tr_bind(TrActor *actor, gptr root) {
    int parents[TR_LIMIT];
    const int n = tr_tree(actor,root,parents,-1,0);
    float best = INFINITY;
    actor->profile = NULL;
    for (size_t r=0; r<sizeof tr_profiles/sizeof tr_profiles[0]; r++) {
        const TrProfile *p = &tr_profiles[r];
        /* The battle loader can append a prop under the scene root. */
        if (n < p->count || (n > p->count && parents[p->count] != 0)) continue;
        int i = 0;
        while (i < p->count && parents[i] == p->joint[i].parent) i++;
        if (i != p->count) continue;
        /* Some costumes share a tree but have very different proportions.
         * Compare inverse-bind translations once, before the first frame. */
        float score = 0.f;
        for (i=0; i<p->count; i++) {
            const gptr inverse = rd32(actor->node[i]+0x78);
            if (!inverse) continue;
            for (int k=0; k<3; k++)
                score += fabsf(rdf32(inverse+16*k+12)-p->joint[i].stamp[k]);
        }
        if (score < best) {
            actor->profile = p;
            best = score;
        }
    }
    if (actor->profile)
        colo_log("[Trainer] %s, %d joints, %d live, bind error %.4f\n",
                 actor->profile->name,actor->profile->count,n,best);
    return actor->profile != NULL;
}

/* Rotation deltas live in model space. Reusing local Euler angles would
 * twist a mirrored elbow and turn some trainers' palms inside out. */
typedef struct { float x,y,z; } TrVec;
typedef struct { TrVec col[3]; } TrRotation;
typedef struct { TrRotation rot; TrVec pivot; } TrDrive;
static TrVec tr_col(const float *m,int col) {
    return (TrVec){m[col],m[4+col],m[8+col]};
}
static TrVec tr_plus(TrVec a,TrVec b) { return (TrVec){a.x+b.x,a.y+b.y,a.z+b.z}; }
static TrVec tr_minus(TrVec a,TrVec b) { return (TrVec){a.x-b.x,a.y-b.y,a.z-b.z}; }
static TrVec tr_mul(TrVec a,float f) { return (TrVec){a.x*f,a.y*f,a.z*f}; }
static float tr_dot(TrVec a,TrVec b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
static TrVec tr_cross(TrVec a,TrVec b) {
    return (TrVec){a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
static float tr_norm(TrVec a) { return sqrtf(tr_dot(a,a)); }
static TrVec tr_rotate(TrRotation m,TrVec p) {
    return tr_plus(tr_mul(m.col[0],p.x),tr_plus(tr_mul(m.col[1],p.y),tr_mul(m.col[2],p.z)));
}
static TrVec tr_offset(const TrProfile *p,int base,int end) {
    return tr_minus(tr_col(p->joint[end].rest,3),tr_col(p->joint[base].rest,3));
}

/* Minimal swing from the rest segment to the fitted segment, preserving
 * forearm twist. Limit axial stretch, especially for very short arms. */
static void tr_swing(TrRotation *r,TrVec rest,TrVec aim) {
    const float a = tr_norm(rest), b = tr_norm(aim);
    if (a < 1.e-5f || b < 1.e-5f) return;
    TrVec u = tr_mul(tr_rotate(*r,rest),1.f/a), v = tr_mul(aim,1.f/b);
    TrVec axis = tr_cross(u,v);
    float d = 1.f + tr_dot(u,v);
    if (d < .0001f) {
        TrVec perp = tr_cross(u,fabsf(u.x) < .8f ? (TrVec){1,0,0} : (TrVec){0,1,0});
        axis = tr_mul(perp,1.f/tr_norm(perp));
    }
    float stretch = fminf(.24f,fmaxf(-.24f,b/a-1.f));
    for (int c=0; c<3; c++) {
        TrVec x = r->col[c], y = tr_cross(axis,x);
        TrVec rotated = d < .0001f ? tr_minus(tr_mul(axis,2.f*tr_dot(axis,x)),x)
                     : tr_plus(x,tr_plus(y,tr_mul(tr_cross(axis,y),1.f/d)));
        r->col[c] = tr_plus(rotated,tr_mul(v,stretch*tr_dot(u,x)));
    }
}

static void tr_fit(const TrProfile *p,int body,const float *keys,TrDrive *d) {
    const unsigned char *id = p->body[body];
    const float k = p->scale[body];
    TrVec source[TR_ROLES];
    for (int r=0; r<TR_ROLES; r++) {
        const float *m = keys+12*tr_source[r];
        TrRotation pose = {{tr_col(m,0),tr_col(m,1),tr_col(m,2)}};
        source[r] = tr_col(m,3);
        for (int c=0; c<3; c++)
            d[r].rot.col[c] = tr_rotate(pose,tr_col(tr_inverse[r],c));
    }
    /* Keep the upper body inside the original close-ups. The pelvis follows
     * the source sway while preserving the target's own torso length. */
    d[0].pivot = source[0];
    float shoulders = (p->joint[id[3]].rest[7]+p->joint[id[6]].rest[7])*.5f;
    d[0].pivot.y += 12.64f - 8.85f - k*(shoulders-p->joint[id[0]].rest[7]);
    for (int r=1; r<=2; r++) {
        TrVec delta = tr_mul(tr_offset(p,id[r-1],id[r]),k);
        d[r].pivot = tr_plus(d[r-1].pivot,tr_rotate(d[r-1].rot,delta));
    }
    for (int r=3; r<TR_ROLES; r+=3) {
        if (!id[r]) continue; /* rigid skirt or mechanical base */
        int base = r < 9 ? 1 : 0;
        TrVec start = tr_plus(d[base].pivot,tr_rotate(d[base].rot,
                      tr_mul(tr_offset(p,id[base],id[r]),k)));
        TrVec upper = tr_mul(tr_offset(p,id[r],id[r+1]),k);
        TrVec lower = tr_mul(tr_offset(p,id[r+1],id[r+2]),k);
        TrVec end = source[r+2];
        if (!base) {
            /* Ankle height is the shoe's, including the lifted foot. */
            end.y += k*p->joint[id[r+2]].rest[7]-1.64f;
            end.x += .4f*(start.x-source[r].x);
            end.z += .4f*(start.z-source[r].z);
        }
        /* Transfer the source bend relative to the line between the
         * end points. This stays continuous even on fully extended arms.
         * Keep the hand on the camera, partner and ball animation marks. */
        float mix = tr_norm(upper)/(tr_norm(upper)+tr_norm(lower));
        TrVec mid = tr_plus(source[r+1],tr_plus(
            tr_mul(tr_minus(start,source[r]),1.f-mix),tr_mul(tr_minus(end,source[r+2]),mix)));
        d[r].pivot = start;
        d[r+1].pivot = mid;
        d[r+2].pivot = end;
        tr_swing(&d[r].rot,upper,tr_minus(mid,start));
        tr_swing(&d[r+1].rot,lower,tr_minus(end,mid));
    }
    if (body) {
        for (int r=0; r<TR_ROLES; r++) {
            d[r].pivot.x += 11.f;
            d[r].pivot.z -= 4.5f;
        }
    }
}

static const float *tr_head(const TrProfile *p,const float *keys,float *out) {
    TrDrive d[TR_ROLES];
    tr_fit(p,0,keys,d);
    out[3]=d[2].pivot.x;
    out[7]=d[2].pivot.y;
    out[11]=d[2].pivot.z;
    return out;
}

static void tr_pose(const TrProfile *p,const float *keys,float out[][12]) {
    TrDrive drive[2*TR_ROLES] = {0};
    for (int b=0; b<p->bodies; b++) tr_fit(p,b,keys,drive+b*TR_ROLES);
    for (int i=0; i<p->count; i++) {
        const TrJoint *j = &p->joint[i];
        if (j->driver < 0) {
            for (int c=0; c<12; c++) out[i][c]=j->rest[c]*.87f;
            out[i][3] -= 8.f;
            out[i][11] -= 18.f;
            continue;
        }
        const int b = j->driver/TR_ROLES;
        const int anchor = p->body[b][j->driver%TR_ROLES];
        const TrDrive *d = &drive[j->driver];
        for (int c=0; c<4; c++) {
            TrVec v = c==3 ? tr_offset(p,anchor,i) : tr_col(j->rest,c);
            TrVec w = tr_mul(tr_rotate(d->rot,v),p->scale[b]);
            if (c==3) w = tr_plus(w,d->pivot);
            out[i][c]=w.x; out[i][4+c]=w.y; out[i][8+c]=w.z;
        }
    }
}

static void tr_draw(const TrActor *actor,const float *keys,const float axes[3][3],
                    const float *origin,float scale,void *obj,void *view,u32 flags,u32 mode) {
    float pose[TR_LIMIT][12];
    u8 saved[TR_LIMIT][48];
    u32 state[TR_LIMIT];
    tr_pose(actor->profile,keys,pose);
    for (int i=0; i<actor->profile->count; i++) {
        gptr j = actor->node[i];
        state[i] = rd32(j+0x14);
        memcpy(saved[i],G(j+0x44),48);
        u32 visible=state[i]&~0x40u;
        int change=actor->profile->joint[i].visibility;
        if (change>0) visible|=0x10u;
        if (change<0) visible&=~0x10u;
        wr32(j+0x14,visible);
        for (int k=0; k<3; k++) {
            const float *a=axes[k];
            for (int c=0; c<4; c++) {
                float x = a[0]*pose[i][c]+a[1]*pose[i][4+c]+a[2]*pose[i][8+c];
                wrf32(j+0x44+16*k+4*c,scale*x+(c==3?origin[k]:0.f));
            }
        }
    }
    const int relit=xdmax_relight(1);
    __real_HSD_JObjDispAll(obj,view,flags,mode);
    if (relit) xdmax_relight(0);
    for (int i=0; i<actor->profile->count; i++) {
        gptr j = actor->node[i];
        memcpy(G(j+0x44),saved[i],48);
        wr32(j+0x14,state[i]);
    }
}
