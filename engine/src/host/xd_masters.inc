/* A converted trainer (COLO_TRAINER_LIST, host/xd/harness.inc) in the Z-Move dances and the Dynamax throw. Their files have poses for Michael's and
 * Wes's skeletons only; Wes's are moved onto the trainer's own joints here, by the table beside its battle file (dance.bin, made by
 * builders/masters-models): each joint of the body turns as Wes's of the same part turns from rest, arms and legs laid along his
 * first, fingers share his finger block's turn, and hair, coats and skirts hang and keep clear of the limbs. 3x3s are columns. */
enum { MD_MAX=400, MD_LIMBS=10, MD_RIG=96, MD_LEGS=4, MD_POINTS=12, MD_CLOTH=160, MD_SHAPES=8, MD_ALONG=8, MD_AROUND=16, MD_FORE=5, MD_BESIDE=4 };
typedef struct { s32 parent,role,kind,hand,curl; f32 share,offset[3],turn[9]; s32 next; f32 hang; s32 upper; f32 fall[9],floor,room[MD_LIMBS]; } MdJoint;
typedef struct { f32 at[3],low; struct { f32 side[3],room; } leg[MD_LEGS]; } MdPoint;      /* a point of the cloth a joint moves; the side of each thigh and shin it is on at rest */
typedef struct { s32 a,b; f32 dir[3],radius,more; } MdLeg;
typedef struct { s32 a,b; f32 d[3],e1[3],e2[3],len,r[MD_ALONG][MD_AROUND]; } MdShape;      /* how thick the model is along and around a bone; b<0: its coat or skirt, around the line straight down from the hips, or a bag it wears at the side, around that from the chest */
static struct {
    int side,n,m,hips,hips_role,chest_role,knee[2],limb[MD_LIMBS][2],tick;
    f32 scale;
    MdJoint j[MD_MAX]; MdLeg leg[MD_LEGS]; s32 cloths,cloth[MD_MAX]; struct { s32 joint,n; f32 out[3]; MdPoint p[MD_POINTS]; s32 beside[MD_BESIDE]; f32 along[MD_BESIDE]; } cl[MD_CLOTH];      /* (the strips sewn beside it, how much of their turn it takes) */
    s32 shapes; MdShape shape[MD_SHAPES]; struct { s32 joint; f32 y,tip[3]; } toe[2]; f32 fore[2][MD_FORE],palm[2][3];      /* (how far, and which way, cloth lies over each palm) */
    f32 rest[MD_RIG][12];
    gptr jobj[MD_MAX+4];
    int extra,bad,off;         /* joints the game adds under the root (they stay with it); where a model stopped fitting; how many of its joints are somewhere else than the table has them */
    f32 rot[MD_MAX+4][9],at[MD_MAX+4][3],soft[MD_MAX][9],push[MD_MAX][9];
    f32 lift[MD_CLOTH][9],pull[MD_CLOTH][3]; u8 pulled[MD_CLOTH];
} md;

static void md_mul(f32 *o,const f32 *a,const f32 *b){f32 t[9];for(int c=0;c<3;c++)for(int r=0;r<3;r++)t[c*3+r]=a[r]*b[c*3]+a[3+r]*b[c*3+1]+a[6+r]*b[c*3+2];memcpy(o,t,36);}
static void md_inv(f32 *o,const f32 *a){f32 t[9]={a[0],a[3],a[6],a[1],a[4],a[7],a[2],a[5],a[8]};memcpy(o,t,36);}
static void md_vec(f32 *o,const f32 *m,const f32 *v){f32 t[3];for(int r=0;r<3;r++)t[r]=m[r]*v[0]+m[3+r]*v[1]+m[6+r]*v[2];memcpy(o,t,12);}
static f32 md_dot(const f32 *a,const f32 *b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
static f32 md_unit(f32 *v){f32 l=sqrtf(md_dot(v,v));if(l>1e-6f)for(int i=0;i<3;i++)v[i]/=l;return l;}
static void md_about(f32 *o,const f32 *a,f32 t)
{
    const f32 c=cosf(t),s=sinf(t),k=1-c,x=a[0],y=a[1],z=a[2];
    const f32 r[9]={c+x*x*k,y*x*k+z*s,z*x*k-y*s,x*y*k-z*s,c+y*y*k,z*y*k+x*s,x*z*k+y*s,y*z*k-x*s,c+z*z*k};
    memcpy(o,r,36);
}
static f32 md_axis(f32 *a,const f32 *r)
{
    f32 c=(r[0]+r[4]+r[8]-1)*.5f; c=c>1?1:c<-1?-1:c;
    a[0]=r[5]-r[7];a[1]=r[6]-r[2];a[2]=r[1]-r[3];
    if(md_unit(a)<1e-5f){a[0]=1;a[1]=a[2]=0;return 0;}
    return acosf(c);
}
static void md_part(f32 *o,const f32 *r,f32 share){f32 a[3];const f32 t=md_axis(a,r);md_about(o,a,t*share);}
static void md_between(f32 *o,const f32 *from,const f32 *to)
{
    f32 a[3]={from[1]*to[2]-from[2]*to[1],from[2]*to[0]-from[0]*to[2],from[0]*to[1]-from[1]*to[0]};
    const f32 s=md_unit(a); if(s<1e-6f){a[0]=1;a[1]=a[2]=0;} md_about(o,a,s<1e-6f?0:atan2f(s,md_dot(from,to)));
}

#include "xd_mhands.inc"

static int md_bind(gptr jobj,int parent,int n)
{
    while(jobj){
        if(n>=md.n && parent==0 && md.extra<4 && !rd32(jobj+0x10)){md.jobj[md.n+md.extra++]=jobj;n++;jobj=rd32(jobj+8);continue;}
        if(n<0 || n>=md.n || md.j[n].parent!=parent){md.bad=n;return -1;}
        int moved=n<2 || n==md.hips || n==mh.carrier || md.j[n].next>=0; for(int i=0;i<mh.away;i++)moved|=mh.put[i]==n;      /* (the battle motions move the hips, a thrown ball and what is carried in a hand: those are not where the table has them; nor is a strip of cloth that is lifted off its seam) */
        for(int k=0;k<3 && !moved;k++)if(fabsf(rdf32(jobj+0x38+4*k)-md.j[n].offset[k])>.02f){moved=1;md.off++;if(md.bad<0)md.bad=1000+n;}
        md.jobj[n]=jobj;
        n=md_bind(rd32(jobj+0x10),n,n+1);
        if(n<0)return -1;
        jobj=rd32(jobj+8);
    }
    return n;
}

static void md_under(int top);
#include "xd_drape.inc"

/* The table of this side's trainer laid on the model: how many of its joints are somewhere else, or -1 (no table, a damaged one, or other joints) */
static int md_table(gptr root,int side,char *path,int size)
{
    extern const char *colo_xd_trainer_file(int side);
    const char *file=colo_xd_trainer_file(side),*slash=file?strrchr(file,'/'):NULL; md.bad=-2;path[0]=0;
    if(!slash || snprintf(path,(size_t)size,"%.*s/dance.bin",(int)(slash-file),file)>=size)return -1;
    FILE *f=fopen(path,"rb"); if(!f){path[0]=0;return -1;}
    char magic[4]; s32 h[9]; f32 scale; int ok=fread(magic,1,4,f)==4 && !memcmp(magic,"MDNC",4) && fread(h,4,3,f)==3 && fread(&scale,4,1,f)==1 && fread(h+3,4,5,f)==5;
    ok=ok && h[0]==8 && h[1]>2 && h[1]<=MD_MAX && h[2]>0 && h[2]<=MD_RIG && scale>.2f && scale<5.f;
    if(ok){
        md.n=h[1];md.m=h[2];md.scale=scale;md.hips=h[3];md.hips_role=h[4];md.chest_role=h[5];md.knee[0]=h[6];md.knee[1]=h[7];
        ok=fread(md.limb,8,MD_LIMBS,f)==MD_LIMBS && fread(md.j,sizeof(MdJoint),(size_t)md.n,f)==(size_t)md.n && fread(md.rest,48,(size_t)md.m,f)==(size_t)md.m;
        ok=ok && fread(md.leg,sizeof(MdLeg),MD_LEGS,f)==MD_LEGS && fread(&md.cloths,4,1,f)==1 && md.cloths>=0 && md.cloths<=MD_CLOTH;
        for(int i=0;i<MD_MAX;i++)md.cloth[i]=-1;
        for(int i=0;ok && i<md.cloths;i++){ok=fread(&md.cl[i].joint,4,2,f)==2 && md.cl[i].joint>=0 && md.cl[i].joint<md.n && md.cl[i].n>0 && md.cl[i].n<=MD_POINTS && fread(md.cl[i].out,4,3,f)==3 && fread(md.cl[i].p,sizeof(MdPoint),(size_t)md.cl[i].n,f)==(size_t)md.cl[i].n && fread(md.cl[i].beside,4,MD_BESIDE,f)==MD_BESIDE && fread(md.cl[i].along,4,MD_BESIDE,f)==MD_BESIDE;for(int b=0;ok && b<MD_BESIDE;b++)ok=md.cl[i].beside[b]<md.cloths;if(ok)md.cloth[md.cl[i].joint]=i;}
        ok=ok && fread(&md.shapes,4,1,f)==1 && md.shapes>=0 && md.shapes<=MD_SHAPES && fread(md.shape,sizeof(MdShape),(size_t)md.shapes,f)==(size_t)md.shapes && fread(md.toe,sizeof(md.toe[0]),2,f)==2 && fread(md.fore,4,2*MD_FORE,f)==2*MD_FORE && fread(md.palm,4,6,f)==6;
        for(int i=0;ok && i<md.shapes;i++)ok=md.shape[i].a>=0 && md.shape[i].a<md.n && md.shape[i].b<md.n && md.shape[i].len>.1f && md.j[md.shape[i].a].role>=0 && (md.shape[i].b<0 || md.j[md.shape[i].b].role>=0);
        ok=ok && md.toe[0].joint>=0 && md.toe[0].joint<md.n && md.toe[1].joint>=0 && md.toe[1].joint<md.n;
        ok=ok && fgetc(f)==EOF;      /* nothing left over: written in this order */
        for(int i=0;ok && i<MD_LEGS;i++)ok=md.leg[i].a>=0 && md.leg[i].a<md.n && md.leg[i].b>=0 && md.leg[i].b<md.n;
        for(int i=0;ok && i<md.n;i++){const MdJoint *q=&md.j[i];ok=q->parent<i && q->role<md.m && q->curl<md.m && q->hand<md.n && q->next<md.n && (i==0 || q->parent>=0);}
        for(int i=0;ok && i<MD_LIMBS;i++)ok=md.limb[i][0]>=0 && md.limb[i][0]<md.n && md.limb[i][1]<md.n;
        ok=ok && md.hips>0 && md.hips<md.n && md.hips_role>=0 && md.hips_role<md.m && md.chest_role>=0 && md.chest_role<md.m && md.knee[0]>=0 && md.knee[1]>=0;
    }
    fclose(f);
    md.extra=md.off=0; if(!ok)return -1;
    md.bad=-1;mh_start(file,(int)(slash-file),md.n); return md_bind(root,-1,0)==md.n+md.extra?md.off:-1;
}
/* COLO_MASTERS_LOOSE=0: a table must fit in every joint, and a trainer without one that fits has no Z-Move build-up (as before) */
static int md_loose(void){static int on=-1;if(on<0){const char *e=getenv("COLO_MASTERS_LOOSE");on=!(e && *e=='0');}return on;}
/* The table of whichever side's trainer has this model: 1 when there is one and it fits. A few joints that are somewhere else keep nobody from dancing (what the last motion moved, a
 * ball or a bag, when its fingers.bin is missing or of another version and does not say so); from a quarter of them on it is another model. */
static int md_start(gptr root)
{
    extern const char *colo_xd_trainer_file(int side);
    char path[1200]; int off[2]={-1,-1},side;
    for(side=0;side<2;side++)if(!(off[side]=md_table(root,side,path,(int)sizeof path)))break;
    if(side==2){
        side=off[1]>=0 && (off[0]<0 || off[1]<off[0]);
        if(off[side]<0 || !md_loose() || (md_table(root,side,path,(int)sizeof path),4*off[side]>md.n)){
            for(side=0;side<2;side++){off[side]=md_table(root,side,path,(int)sizeof path); if(path[0])colo_log("[Converted trainer] %s %s (joint %d, 1000 more: its place)\n",path,md.bad==-2?"is damaged":"is another model's",md.bad);}
            mh.on=0;return 0;
        }
        colo_log("[Converted trainer] %d joints of this model are not where its table has them (the first: %d): it is used all the same\n",off[side],md.bad-1000);
    }
    md.side=side;md.tick=-1;dr_start(colo_xd_trainer_file(side));colo_log("[Converted trainer] side %d, %d joints, moves as Wes (%s)%s\n",side,md.n,path,mh.on?"":", all fingers of a hand as one"); return 1;
}

static void md_delta(f32 *o,const f32 *pose,int s)
{
    f32 r[9],b[9]; const f32 *m=pose+12*s;
    for(int c=0;c<3;c++){f32 v[3]={m[c],m[4+c],m[8+c]};md_unit(v);memcpy(r+3*c,v,12);}
    md_inv(b,md.rest[s]); md_mul(o,r,b);
}
static void md_spot(f32 *o,int j){if(j>=0){memcpy(o,md.at[j],12);return;}for(int k=0;k<3;k++)o[k]=.5f*(md.at[md.knee[0]][k]+md.at[md.knee[1]][k]);}

/* everything under `top` placed again; what has no turn of its own follows its parent */
static void md_under(int top)
{
    static u8 on[MD_MAX];
    for(int j=0;j<md.n;j++){
        const int p=md.j[j].parent; on[j]=j==top || (p>=0 && on[p]);
        if(!on[j] || j==top)continue;
        if(md.j[j].kind==0)memcpy(md.rot[j],md.rot[p],36);
        md_vec(md.at[j],md.rot[p],md.j[j].offset);for(int k=0;k<3;k++)md.at[j][k]+=md.at[p][k];
    }
}
/* Two bones bent so that the end is at `goal`, their lengths and the end's own turn kept: 0 for a straight limb, which has no side to bend to. `tool`: the end keeps to the lower
 * bone, and a place on it, this far from it, comes to `goal` (turned along) */
static int md_bend_with(int upper,int lower,int end,const f32 *goal,f32 *tool)
{
    f32 t[9],up[3],low[3],line[3],to[3],axis[3],was[9]; md_inv(was,md.rot[lower]);
    for(int k=0;k<3;k++){up[k]=md.at[lower][k]-md.at[upper][k];low[k]=md.at[end][k]-md.at[lower][k]+(tool?tool[k]:0);to[k]=goal[k]-md.at[upper][k];}
    const f32 a=sqrtf(md_dot(up,up)),b=sqrtf(md_dot(low,low)); f32 d=sqrtf(md_dot(to,to));
    if(a<.1f || b<.1f || d<1e-3f)return 0;
    if(d>(a+b)*.995f)d=(a+b)*.995f; if(d<fabsf(a-b)*1.05f+.05f)d=fabsf(a-b)*1.05f+.05f;
    axis[0]=up[1]*low[2]-up[2]*low[1];axis[1]=up[2]*low[0]-up[0]*low[2];axis[2]=up[0]*low[1]-up[1]*low[0];
    if(md_unit(axis)<1e-3f*a*b)return 0;
    f32 c=(d*d-a*a-b*b)/(2*a*b),now=md_dot(up,low)/(a*b); c=c>1?1:c<-1?-1:c;now=now>1?1:now<-1?-1:now;
    md_about(t,axis,acosf(c)-acosf(now)); md_mul(md.rot[lower],t,md.rot[lower]); md_vec(low,t,low);
    for(int k=0;k<3;k++)line[k]=up[k]+low[k];
    md_unit(line);md_unit(to);md_between(t,line,to);
    md_mul(md.rot[upper],t,md.rot[upper]);md_mul(md.rot[lower],t,md.rot[lower]);
    if(tool){md_mul(t,md.rot[lower],was);md_vec(tool,t,tool); for(int k=end;k<md.n;k++){int top=k;while(top>end)top=md.j[top].parent; if(top==end)md_mul(md.rot[k],t,md.rot[k]);}}
    md_under(upper); return 1;
}
static int md_bend(int upper,int lower,int end,const f32 *goal){return md_bend_with(upper,lower,end,goal,NULL);}
/* An arm (`l`: its first limb in md.limb, its elbow's follows) bent so that its hand is where Wes's is: the ball and the camera follow his */
static void md_reach(const f32 *pose,int l)
{
    const int arm=md.limb[l][0],fore=md.limb[l][1],hand=md.limb[l+1][1];
    if(arm<0 || fore<0 || hand<0 || md.j[hand].role<0)return;
    const f32 *m=pose+12*md.j[hand].role; f32 thick[3]={0,0,0}; if(!mh.on)md_vec(thick,md.rot[hand],md.palm[l==3]);      /* (a sleeve closed around the hand: the ball lies on the cloth; with hands of its own the ball comes to the hand) */
    f32 goal[3]={m[3]-thick[0],m[7]-thick[1],m[11]-thick[2]}; if(mh.on)for(int k=0;k<3;k++)goal[k]=md.at[hand][k]+(goal[k]-md.at[hand][k])*mh.near; md_bend(arm,fore,hand,goal);
}
/* A finger on the floor gives way at its root, about its own hinge, as in a hand that leans on the ground: how far, and (the result) how deep it is in even then */
static f32 md_give(const MhSide *h,int right,int root,f32 *axis,f32 *angle)
{
    int bone[2]={-1,-1}; for(int j=root+1;j<md.n;j++)for(int k=0;k<2;k++)if(mh.of[j]==mh.of[root]+1+k)bone[k]=j;
    *angle=0; if(bone[0]<0 || bone[1]<0)return -9;
    f32 v[3][3],x[3],y[3],best=9,last=0,most=0,way=right?-1:1; const f32 *o=md.at[root]; md_vec(axis,md.rot[h->hand],h->axes+6);md_vec(x,md.rot[h->hand],h->axes);md_vec(y,md.rot[h->hand],h->axes+3);
    for(int k=0;k<3;k++){v[0][k]=md.at[bone[0]][k]-o[k];v[1][k]=md.at[bone[1]][k]-o[k];v[2][k]=v[1][k]+(v[1][k]-v[0][k])*.8f;}
    int steps=9; if(mh.of[root]%15){steps=(int)(12-atan2f(md_dot(v[0],y)*way,md_dot(v[0],x))/.0872665f);steps=steps<0?0:steps>16?16:steps;}      /* (60 degrees past the straight hand) */
    else{const f32 l=sqrtf(v[2][0]*v[2][0]+v[2][2]*v[2][2]);if(l>.1f){axis[0]=-v[2][2]/l;axis[1]=0;axis[2]=v[2][0]/l;way=1;}}      /* (the thumb straight up) */
    for(int i=-1;i<=steps;i++){
        const f32 a=(i<0?4:i)*.0872665f*way,c=cosf(a),s=sinf(a); f32 deep=-9;
        for(int k=i<0?2:0;k<3;k++){const f32 along=md_dot(v[k],axis)*axis[1],d=h->thin-o[1]-along-c*(v[k][1]-along)-s*(axis[2]*v[k][0]-axis[0]*v[k][2]);if(d>deep)deep=d;}
        if(i<0){if(deep>h->thin-o[1]-v[2][1])way=-way;continue;}      /* (to the back of the hand, or towards the palm where only that leads up) */
        if(deep<=0){*angle=i?a-.0872665f*way*deep/(deep-last):0;return deep;}
        if(deep<best){best=deep;most=a;} last=deep;
    }
    *angle=most; return best;
}
/* the fingers of both hands laid on the floor where they would go into it */
static void md_lay(void)
{
    for(int s=0;s<2;s++)if(!(mh.side[s].flags&4))for(int j=0;j<md.n;j++)if(mh.of[j]>=0 && mh.of[j]/15==s && mh.of[j]%3==0){
        f32 axis[3],angle,t[9]; md_give(&mh.side[s],s,j,axis,&angle); if(fabsf(angle)<.005f)continue;
        md_about(t,axis,angle); for(int k=0;k<md.n;k++)if(mh.of[k]>=mh.of[j] && mh.of[k]<mh.of[j]+3)md_mul(md.rot[k],t,md.rot[k]); md_under(j);
    }
}
/* a hand out of the floor: the wrist, the fingers and their tips; the elbow gives way */
static void md_raise(int l,int turns)
{
    const int arm=md.limb[l][0],fore=md.limb[l][1],hand=md.limb[l+1][1]; if(arm<0 || fore<0 || hand<0)return;
    for(int turn=0;turn<turns;turn++){
        f32 deep=.3f-md.at[hand][1];
        for(int j=0;j<md.n;j++){
            const int p=md.j[j].parent,own=md.j[j].kind==3 && md.j[j].hand==hand; if(!own && !(p>=0 && md.j[p].kind==3 && md.j[p].hand==hand))continue;
            if(mh.on && !(mh.side[l/2].flags&4)){      /* (with the thickness of this model's own hand, out to the ends of the fingers) */
                if(!own || mh.of[j]<0 || mh.of[j]%3)continue; f32 axis[3],angle; const MhSide *h=&mh.side[l/2];
                f32 d=h->flat-md.at[j][1]; if(d>deep)deep=d; d=md_give(h,l==3,j,axis,&angle); if(d>deep)deep=d;
            }else{const f32 d=(own?.12f:.03f)-md.at[j][1]; if(d>deep)deep=d;}
        }
        if(deep<.02f)break;
        const f32 goal[3]={md.at[hand][0],md.at[hand][1]+deep,md.at[hand][2]}; if(!md_bend(arm,fore,hand,goal))break;
    }
}
/* the body lifted until knees and hands are above the floor, the feet left where they are. `level`: Wes's throw has his heels under the floor and the toes up:
 * an ankle lower than it stands goes up to its height there, the sole level again */
static void md_plant(int level)
{
    f32 feet[2][3],lift[2]={0,0};
    if(level)for(int s=0;s<2;s++){
        const int foot=md.limb[7+2*s][1],toe=md.toe[s].joint; if(foot<0 || toe<0 || md.j[toe].parent!=foot)continue;
        const f32 *o=md.j[toe].offset,low=md.toe[s].y-o[1]-md.at[foot][1],len=sqrtf(md_dot(o,o)); if(low<.05f || len<.2f)continue;
        f32 v[3],t[9]; md_vec(v,md.rot[foot],o); f32 axis[3]={-v[2],0,v[0]}; const f32 part=low<.25f?low*4:1,now=v[1]/len; const f32 turn=(asinf(o[1]/len)-asinf(now>1?1:now<-1?-1:now))*part;
        if(turn<0 && md_unit(axis)>.05f*len){md_about(t,axis,turn);md_mul(md.rot[foot],t,md.rot[foot]);md_under(foot);}
        lift[s]=low;
    }
    for(int s=0;s<2;s++){memcpy(feet[s],md.at[md.limb[7+2*s][1]],12);feet[s][1]+=lift[s];const f32 up=md.toe[s].y*.8f-md.at[md.toe[s].joint][1]-lift[s];if(up>0)feet[s][1]+=up;}
    for(int turn=0;turn<4;turn++){
        f32 deep=0,loose=0;
        for(int s=0;s<2;s++){
            const f32 knee=.75f-md.at[md.limb[6+2*s][1]][1],foot=fabsf(feet[s][1]-md.at[md.limb[7+2*s][1]][1]);
            if(knee>deep)deep=knee; if(foot>loose)loose=foot;
        }
        if(deep<.02f && loose<.02f)break;
        md.at[md.hips][1]+=deep;md_under(md.hips);
        for(int s=0;s<2;s++)md_bend(md.limb[6+2*s][0],md.limb[6+2*s][1],md.limb[7+2*s][1],feet[s]);
    }
    for(int s=0;s<2;s++){      /* the front of each shoe bends on the floor */
        const int j=md.toe[s].joint; f32 v[3],t[9]; md_vec(v,md.rot[j],md.toe[s].tip); const f32 len=sqrtf(md_dot(v,v)),low=.02f-(md.at[j][1]+v[1]); if(low<.02f || len<.2f)continue;
        f32 to=(v[1]+low)/len,axis[3]={-v[2],0,v[0]}; to=to>1?1:to<-1?-1:to; f32 lift=asinf(to)-asinf(v[1]/len); const f32 side=md_unit(axis);
        if(side>.05f*len){md_about(t,axis,lift>1.2f?1.2f:lift);md_mul(md.rot[j],t,md.rot[j]);md_under(j);}
    }
    for(int l=1;l<=3;l+=2)md_raise(l,3);
}
/* how deep a point is inside a bone's flesh and cloth (negative: outside, -9: not beside it) */
static f32 md_depth(const MdShape *s,const f32 *p,f32 yaw)
{
    static const f32 y[3]={0,1,0}; f32 t[9],v[3]; if(s->b<0)md_about(t,y,yaw);else memcpy(t,md.rot[s->a],36);
    md_inv(t,t);for(int k=0;k<3;k++)v[k]=p[k]-md.at[s->a][k]; md_vec(v,t,v);
    const f32 along=md_dot(v,s->d)/s->len; f32 end=1; if(1+along/.15f<end)end=1+along/.15f; if(1+(1-along)/.15f<end)end=1+(1-along)/.15f; if(end<=0)return -9;      /* (fades out past the bone's ends) */
    const f32 a=md_dot(v,s->e1),b=md_dot(v,s->e2),g=atan2f(b,a)/6.2831853f*MD_AROUND+MD_AROUND; const int k=(int)floorf(g); f32 l=along*MD_ALONG-.5f; l=l>MD_ALONG-1.001f?MD_ALONG-1.001f:l<0?0:l; const int i=(int)l;
    f32 row[2];for(int e=0;e<2;e++)row[e]=s->r[i+e][k%MD_AROUND]*(k+1-g)+s->r[i+e][(k+1)%MD_AROUND]*(g-k);
    const f32 thick=(row[0]*(i+1-l)+row[1]*(l-i))*end; return thick>.01f?thick-sqrtf(a*a+b*b):-9;
}
/* From Wes's own bone (that of a shape) straight to a place on his arm (below 0: up from the elbow; 0: the elbow; 1: the hand): 0 when he is too near to tell */
static int md_his(f32 *o,const MdShape *s,const f32 *pose,int arm,int fore,int hand,f32 t)
{
    const f32 *p=pose+12*md.j[s->a].role,*e=pose+12*md.j[fore].role,*h=pose+12*md.j[t<0?arm:hand].role; f32 line[3]={0,-1,0},v[3],u;
    for(int k=0;k<3;k++)v[k]=e[4*k+3]+(h[4*k+3]-e[4*k+3])*fabsf(t)-p[4*k+3];
    if(s->b>=0){const f32 *q=pose+12*md.j[s->b].role;for(int k=0;k<3;k++)line[k]=q[4*k+3]-p[4*k+3];u=md_dot(v,line)/md_dot(line,line);u=u<0?0:u>1?1:u;}else u=md_dot(v,line);
    for(int k=0;k<3;k++)o[k]=v[k]-line[k]*u; return md_unit(o)>.1f;
}
/* The shortest way out of a part of the body for a place on the arm, near the side Wes's is on (across a broad chest that side alone is the long way) */
static f32 md_out(const MdShape *s,const f32 *p,f32 yaw,f32 thick,f32 *way)
{
    static const f32 turn[5]={0,-.5f,.5f,-1,1}; f32 d[3]={0,-1,0},sum[3]={0,0,0},all=0,len=0; if(s->b>=0)md_vec(d,md.rot[s->a],s->d);
    for(int g=0;g<5;g++){
        f32 t[9],w[3],at[3],far=3,was=md_depth(s,p,yaw)+thick; md_about(t,d,turn[g]);md_vec(w,t,way);
        for(int i=1;i<=20;i++){for(int k=0;k<3;k++)at[k]=p[k]+w[k]*i*.15f; const f32 now=md_depth(s,at,yaw)+thick; if(now<0){far=(i-1+was/(was-now))*.15f;break;} was=now;}
        const f32 share=expf(-3*far*(1+.3f*fabsf(turn[g]))); all+=share;len+=share*far;for(int k=0;k<3;k++)sum[k]+=w[k]*share;
    }
    md_unit(sum);memcpy(way,sum,12); return len/all;
}
/* A hand, an elbow or a forearm that lands inside a leg, the trunk or a coat, because this body is thicker than Wes's: moved out on the side his is on
 * (and out of the head: a child's arms do not reach round its own, and before a broad face a hand would sink in. The way is between straight out and the side
 * his is on, a little to the hand's own side, and never further than the arm is long) */
static void md_clear(const f32 *pose,f32 yaw)
{
    static const f32 place[MD_FORE]={-.4f,-.2f,0,1/3.f,2/3.f}; const int skull=mh.on && mh.skull.joint>=0 && md.j[mh.skull.joint].role>=0;
    for(int l=1;l<=3;l+=2){
        const int arm=md.limb[l][0],fore=md.limb[l][1],hand=md.limb[l+1][1]; if(arm<0 || fore<0 || hand<0 || md.j[hand].role<0 || md.j[fore].role<0 || md.j[arm].role<0)continue;
        const MhSide *own=mh.on && !(mh.side[l/2].flags&4)?&mh.side[l/2]:NULL;
        for(int round=0;round<(skull?24:12);round++){
            f32 worst=.03f,way[3]={0,0,0},on=1,o[3],thick=0,out[3],part=0; int any=0,head=0; const MdShape *inside=NULL;
            for(int i=0;i<md.shapes;i++){
                const MdShape *s=&md.shape[i];
                if(md_his(o,s,pose,arm,fore,hand,1)){
                    const f32 flat=own && own->flat>.14f?own->flat:.14f,thin=own && own->thin>.14f?own->thin:.14f;      /* (a hand as thick as this model's is, out to the ends of its fingers) */
                    f32 deep=md_depth(s,md.at[hand],yaw)+flat; if(deep>worst){worst=deep;any=1;on=1;memcpy(way,o,12);}
                    for(int j=0;j<md.n;j++)if(md.j[j].kind==3 && md.j[j].hand==hand){
                        const int n=own && mh.of[j]>=0?mh.of[j]%3:0; deep=md_depth(s,md.at[j],yaw)+(n?thin:flat);if(deep>worst){worst=deep;any=1;on=1;memcpy(way,o,12);}
                        if(n==2){f32 tip[3];for(int k=0;k<3;k++)tip[k]=md.at[j][k]+(md.at[j][k]-md.at[md.j[j].parent][k])*.8f; deep=md_depth(s,tip,yaw)+thin;if(deep>worst){worst=deep;any=1;on=1;memcpy(way,o,12);}}
                    }
                }
                for(int q=0;q<MD_FORE && (s->b>=0 || s->a==md.hips);q++){      /* (a bag at the side is in the hand's way only) */
                    f32 at[3];for(int k=0;k<3;k++)at[k]=md.at[fore][k]+(md.at[place[q]<0?arm:hand][k]-md.at[fore][k])*fabsf(place[q]);
                    const f32 deep=md_depth(s,at,yaw)+md.fore[l/2][q]; if(deep>worst && md_his(o,s,pose,arm,fore,hand,place[q])){worst=deep;any=1;on=place[q];inside=s;thick=md.fore[l/2][q];memcpy(way,o,12);}
                }
            }
            if(skull){
                const MhSide *h=&mh.side[l/2]; f32 way1[3],p1,deep;
                deep=mh_inside(md.at[hand],way1,&p1)+h->flat; if(deep>worst){worst=deep;any=head=1;on=1;memcpy(out,way1,12);part=p1;}
                for(int j=0;j<md.n;j++)if(mh.of[j]>=0 && mh.of[j]/15==l/2){
                    const int n=mh.of[j]%3; deep=mh_inside(md.at[j],way1,&p1)+(n?h->thin:h->flat); if(deep>worst){worst=deep;any=head=1;on=1;memcpy(out,way1,12);part=p1;}
                    if(n==2){f32 tip[3];for(int k=0;k<3;k++)tip[k]=md.at[j][k]+(md.at[j][k]-md.at[md.j[j].parent][k])*.8f; deep=mh_inside(tip,way1,&p1)+h->thin; if(deep>worst){worst=deep;any=head=1;on=1;memcpy(out,way1,12);part=p1;}}
                }
                for(int q=0;q<MD_FORE;q++)if(place[q]>=0){
                    f32 at[3];for(int k=0;k<3;k++)at[k]=md.at[fore][k]+(md.at[hand][k]-md.at[fore][k])*place[q]; deep=mh_inside(at,way1,&p1)+md.fore[l/2][q]; if(deep>worst){worst=deep;any=head=1;on=place[q];memcpy(out,way1,12);part=p1;}
                }
                if(head){
                    const f32 *r=md.rot[mh.skull.joint],*p=pose+12*md.j[mh.skull.joint].role,*e=pose+12*md.j[fore].role,*w=pose+12*md.j[hand].role; f32 mid[3],his[3],arm1[3],up[3],low[3];
                    memcpy(mid,mh.skull.middle,12);md_unit(mid);md_vec(mid,r,mid); for(int k=0;k<3;k++)his[k]=e[4*k+3]+(w[4*k+3]-e[4*k+3])*on-p[4*k+3]-mid[k]*MH_UP; if(md_unit(his)<.1f)his[0]=his[1]=his[2]=0;
                    for(int k=0;k<3;k++){way[k]=out[k]*part+his[k]*.6f+r[k]*mh.skull.left*(l==1?.25f:-.25f);arm1[k]=md.at[hand][k]-md.at[arm][k];up[k]=md.at[fore][k]-md.at[arm][k];low[k]=md.at[hand][k]-md.at[fore][k];}
                    const f32 far=md_unit(arm1),whole=sqrtf(md_dot(up,up))+sqrtf(md_dot(low,low)); f32 full=(far/whole-.9f)/.09f,past=md_dot(way,arm1); full=full<0?0:full>1?1:full; past=past<0?0:past*full;
                    for(int k=0;k<3;k++)way[k]-=arm1[k]*past; md_unit(way); f32 c=md_dot(way,out); worst/=c<.35f?.35f:c; if(worst>.6f)worst=.6f;
                }
            }
            if(!any)break;
            if(on==1){f32 goal[3];for(int k=0;k<3;k++)goal[k]=md.at[hand][k]+way[k]*worst; if(!md_bend(arm,fore,hand,goal))break;}
            else{      /* elbow and hand share the way, so that the place between them moves just far enough; both bones keep their length */
                f32 up[3],low[3],to[3],aim[3],t[9],at[3];for(int k=0;k<3;k++)at[k]=md.at[fore][k]+(md.at[on<0?arm:hand][k]-md.at[fore][k])*fabsf(on);
                const f32 far=head?worst:md_out(inside,at,yaw,thick,way),push=far>1?1:far,both=(1-on)*(1-on)+on*on,first=on<0?1/(1+on):(1-on)/both,second=on<0?0:on/both;
                for(int k=0;k<3;k++){up[k]=md.at[fore][k]-md.at[arm][k];low[k]=md.at[hand][k]-md.at[fore][k];to[k]=up[k]+way[k]*push*first;}
                const f32 len=md_unit(up); md_unit(to);md_unit(low);
                for(int k=0;k<3;k++)aim[k]=md.at[hand][k]+way[k]*push*second-(md.at[arm][k]+to[k]*len);
                md_unit(aim);md_between(t,up,to);md_mul(md.rot[arm],t,md.rot[arm]);md_between(t,low,aim);md_mul(md.rot[fore],t,md.rot[fore]);md_under(arm);
            }
            if(skull)md_raise(l,1);      /* (never out of a leg into the floor) */
        }
    }
}

/* A short arm on a broad body cannot reach across it, and what md_clear pushes out on the far side stays inside. What is still deeper in the trunk than clothes give way is swung about
 * the shoulder instead, round the trunk to the arm's own side, just as far as it takes to lie on it (as builders/masters-models does it for the battle's own motions). COLO_TRAINER_ARMS=0: not done. */
static f32 md_sunk(const MdShape *const *trunk,const f32 *up,f32 angle,int l,f32 yaw)
{
    static const f32 place[MD_FORE]={-.4f,-.2f,0,1/3.f,2/3.f}; const f32 *from=md.at[md.limb[l][0]]; f32 t[9],e[3],h[3],most=-9; md_about(t,up,angle);
    for(int k=0;k<3;k++){e[k]=md.at[md.limb[l][1]][k]-from[k];h[k]=md.at[md.limb[l+1][1]][k]-from[k];}
    md_vec(e,t,e);md_vec(h,t,h);for(int k=0;k<3;k++){e[k]+=from[k];h[k]+=from[k];}
    for(int i=0;i<2;i++){
        for(int q=0;q<MD_FORE;q++)if(place[q]>=0){f32 p[3];for(int k=0;k<3;k++)p[k]=e[k]+(h[k]-e[k])*place[q]; const f32 d=md_depth(trunk[i],p,yaw)+md.fore[l/2][q]; if(d>most)most=d;}
        const f32 d=md_depth(trunk[i],h,yaw)+.14f; if(d>most)most=d;
    }
    return most;
}
static void md_swing(f32 yaw)
{
    const f32 sunk=.5f; const int swings=24; const MdShape *trunk[2]; int n=0; static int on=-1; if(on<0){const char *e=getenv("COLO_TRAINER_ARMS");on=!(e && *e=='0');} if(!on)return;
    for(int i=0;i<md.shapes && n<2;i++){int leg=0;for(int l=6;l<10;l++)leg|=md.shape[i].a==md.limb[l][0]; if(md.shape[i].b>=0 && !leg)trunk[n++]=&md.shape[i];}      /* (hips and chest, in this order) */
    if(n<2 || md.limb[1][0]<0 || md.limb[3][0]<0)return;
    f32 up[3]; md_vec(up,md.rot[trunk[1]->a],trunk[1]->d);
    for(int l=1;l<=3;l+=2){
        const int arm=md.limb[l][0],fore=md.limb[l][1],hand=md.limb[l+1][1]; if(fore<0 || hand<0)continue;
        f32 way[3],own[3],side[3]; for(int k=0;k<3;k++){way[k]=md.at[hand][k]-md.at[arm][k];own[k]=md.at[arm][k]-md.at[md.limb[4-l][0]][k];}
        const f32 a=md_dot(way,up),b=md_dot(own,up);for(int k=0;k<3;k++){way[k]-=up[k]*a;own[k]-=up[k]*b;} if(md_dot(way,way)<.09f || md_dot(own,own)<.09f)continue;
        f32 was=md_sunk(trunk,up,0,l,yaw); if(was<=sunk)continue;
        for(int k=0;k<3;k++)side[k]=way[(k+1)%3]*own[(k+2)%3]-way[(k+2)%3]*own[(k+1)%3]; const f32 full=atan2f(md_dot(side,up),md_dot(way,own)); f32 turn=full,t[9];
        for(int i=1;i<=swings;i++){const f32 now=md_sunk(trunk,up,full*i/swings,l,yaw); if(now<=sunk){turn=full*(i-1+(was-sunk)/(was-now))/swings;break;} was=now;}
        static u8 below[MD_MAX]; md_about(t,up,turn);
        for(int j=0;j<md.n;j++){const int p=md.j[j].parent; below[j]=j==arm || (p>=0 && below[p]); if(below[j] && (j==arm || md.j[j].kind))md_mul(md.rot[j],t,md.rot[j]);}      /* (hand and fingers go along) */
        md_under(arm);
    }
}

/* What brings an arm out of the body comes and goes softly: from one tick to the next another way out may be the best one, and the arm would jump. The motion is known, so the ways of the
 * ticks to come are found, too (md_pose), and the arm takes the middle of those around this tick, each with the longest one beside it. A way: what upper arm, forearm and hand were turned by
 * on top of what they had before (`was`), axis times angle, seen from the chest */
enum { MD_AHEAD=4, MD_LONGEST=2, MD_WAYS=32 };
static struct { int tick[MD_WAYS]; f32 way[MD_WAYS][2][3][3]; } mw;
static int md_arm(int s,int *bone)
{
    bone[0]=md.limb[2*s+1][0];bone[1]=md.limb[2*s+1][1];bone[2]=md.limb[2*s+2][1]; return bone[0]>=0 && bone[1]>=0 && bone[2]>=0;
}
static int md_known(int tick){return tick>=0 && mw.tick[tick%MD_WAYS]==tick;}
static void md_note(const f32 *pose,f32 was[2][3][9],int tick)
{
    f32 back[9]; int bone[3]; md_delta(back,pose,md.chest_role);md_inv(back,back); mw.tick[tick%MD_WAYS]=tick;
    for(int s=0;s<2;s++)if(md_arm(s,bone))for(int b=0;b<3;b++){
        f32 t[9],v[3]; md_inv(t,was[s][b]);md_mul(t,md.rot[bone[b]],t); const f32 far=md_axis(v,t); md_vec(v,back,v); for(int k=0;k<3;k++)mw.way[tick%MD_WAYS][s][b][k]=v[k]*far;
    }
}
static void md_calm(const f32 *pose,f32 was[2][3][9],int tick)
{
    f32 chest[9]; int bone[3]; md_delta(chest,pose,md.chest_role);
    for(int s=0;s<2;s++){
        if(!md_arm(s,bone))continue;
        f32 way[3][3]={{0}},all=0,hand[9],t[9]; memcpy(hand,md.rot[bone[2]],36);
        for(int k=-MD_AHEAD;k<=MD_AHEAD;k++){
            if(!md_known(tick+k))continue;
            const f32 (*far)[3]=NULL,share=.5f+.5f*cosf((f32)M_PI*(f32)k/(MD_AHEAD+1)); f32 most=-1;
            for(int i=tick+k-MD_LONGEST;i<=tick+k+MD_LONGEST;i++)if(md_known(i)){const f32 (*w)[3]=mw.way[i%MD_WAYS][s]; const f32 d=md_dot(w[0],w[0])+md_dot(w[1],w[1]); if(d>most){most=d;far=w;}}
            all+=share; for(int b=0;b<3;b++)for(int i=0;i<3;i++)way[b][i]+=share*far[b][i];
        }
        for(int b=0;b<3;b++){for(int i=0;i<3;i++)way[b][i]/=all; md_vec(way[b],chest,way[b]); const f32 turn=md_unit(way[b]); md_about(t,way[b],turn);md_mul(md.rot[bone[b]],t,was[s][b]);}
        md_inv(t,hand);md_mul(t,md.rot[bone[2]],t);
        for(int j=bone[2]+1;j<md.n;j++){int top=j;while(top>bone[2])top=md.j[top].parent; if(top==bone[2] && md.j[j].kind)md_mul(md.rot[j],t,md.rot[j]);}      /* (the fingers go along with the hand) */
        md_under(bone[0]);
    }
}

/* straight down, a little away from the body */
static void md_down(f32 *o,const f32 *at)
{
    const f32 *h=md.at[md.hips],x=at[0]-h[0],z=at[2]-h[2],l=sqrtf(x*x+z*z);
    o[0]=l>.3f?.12f*x/l:0;o[1]=-1;o[2]=l>.3f?.12f*z/l:0;md_unit(o);
}

/* A joint's turn after its cloth is out of the legs and above the floor: each leg carries the side a point is on along as it swings. Cloth only folds
 * outward, about the level line in its sheet: turned any other way a strip would run across the one beside it. */
static void md_cover(int c,f32 *r,const f32 *at)
{
    const f32 pi=3.14159265f; f32 dir[MD_LEGS][3],lng[MD_LEGS],carry[MD_LEGS][9];
    for(int i=0;i<MD_LEGS;i++){
        const MdLeg *b=&md.leg[i]; f32 was[3],t[9]; for(int k=0;k<3;k++)dir[i][k]=md.at[b->b][k]-md.at[b->a][k];
        lng[i]=md_unit(dir[i]);md_vec(was,md.rot[md.hips],b->dir);md_between(t,was,dir[i]);md_mul(carry[i],t,md.rot[md.hips]);
    }
    for(int round=0;round<8;round++){
        f32 n[3],fold=0; md_vec(n,r,md.cl[c].out); const f32 flat=sqrtf(n[0]*n[0]+n[2]*n[2]); if(flat<.1f)break;
        const f32 x=n[0]/flat,z=n[2]/flat;
        for(int p=0;p<md.cl[c].n;p++){
            const MdPoint *q=&md.cl[c].p[p]; f32 v[3]; md_vec(v,r,q->at);
            const f32 out=v[0]*x+v[2]*z,reach=sqrtf(v[1]*v[1]+out*out),now=atan2f(out,-v[1]); if(reach<.15f)continue;      /* (its angle from straight down) */
            const f32 room=at[1]>q->low?at[1]-q->low:0; if(-v[1]>room+.01f){const f32 g=room/reach,t=acosf(g>1?1:g)-now;if(t>fold)fold=t;}
            for(int i=0;i<MD_LEGS;i++){
                if(q->leg[i].room<=0)continue;
                const f32 *from=md.at[md.leg[i].a]; f32 w[3],o[3]; for(int k=0;k<3;k++)w[k]=at[k]+v[k]-from[k];
                const f32 s=md_dot(w,dir[i]); if(s<-.1f || s>lng[i]+md.leg[i].more)continue;
                for(int k=0;k<3;k++)w[k]-=dir[i][k]*s;
                md_vec(o,carry[i],q->leg[i].side); const f32 up=md_dot(w,o); for(int k=0;k<3;k++)w[k]-=o[k]*up;
                const f32 aside=sqrtf(md_dot(w,w))/(md.leg[i].radius*1.5f); if(aside>=1)continue;
                const f32 deep=q->leg[i].room*sqrtf(1-aside*aside)-up; if(deep<.02f)continue;
                const f32 a=o[0]*x+o[2]*z,size=sqrtf(o[1]*o[1]+a*a)*reach; if(size<.15f)continue;
                f32 way=atan2f(a,-o[1])-now; if(way>pi)way-=2*pi; if(way<-2.2f)way+=2*pi; if(way<=0)continue;      /* (further round than that: over the outside) */
                f32 g=cosf(way)+deep/size,most=way-pi/2; g=way-acosf(g>1?1:g);most=(most>0?most:0)+.25f; if(g>most)g=most; if(g>fold)fold=g;      /* (no further than along the leg) */
            }
        }
        if(fold<.005f)break;
        const f32 u[3]={-z,0,x}; f32 t[9]; md_about(t,u,fold<.45f?fold:.45f);md_mul(r,t,r);
    }
}

/* How far each strip of a skirt or coat is turned from the way it hangs once those sewn beside it have pulled at it (axis times angle): when a knee lifts one, those beside
 * it come along in part, or the cloth between them would be stretched and the knee come through it */
static void md_pull(void)
{
    static f32 start[MD_CLOTH][3],last[MD_CLOTH][3];
    for(int c=0;c<md.cloths;c++){f32 a[3];const f32 t=md_axis(a,md.lift[c]);for(int k=0;k<3;k++)md.pull[c][k]=start[c][k]=a[k]*t;}
    for(int round=0;round<3;round++){
        memcpy(last,md.pull,sizeof last[0]*(size_t)md.cloths);
        for(int c=0;c<md.cloths;c++){
            f32 most=.01f,by[3]={0,0,0};
            for(int i=0;i<MD_BESIDE;i++){
                const int k=md.cl[c].beside[i]; if(k<0)continue;
                const f32 *v=last[k],t=sqrtf(md_dot(v,v)); if(t<.02f)continue;
                const f32 need=md.cl[c].along[i]*t-md_dot(last[c],v)/t; if(need>most){most=need;for(int x=0;x<3;x++)by[x]=v[x]/t;}
            }
            if(most>.01f)for(int x=0;x<3;x++)md.pull[c][x]=last[c][x]+by[x]*most;
        }
    }
    for(int c=0;c<md.cloths;c++){f32 d[3];for(int x=0;x<3;x++)d[x]=md.pull[c][x]-start[c][x];md.pulled[c]=sqrtf(md_dot(d,d))>.01f;}
}

/* In a closed sleeve the hand bends no further than the cloth lets it: where its arm was moved after that, it comes along with all that is on it */
static void md_cuff(void)
{
    for(int s=0;s<2;s++){
        const int j=mh.side[s].hand,e=md.limb[2*s+1][1]; if(!mh.on || j<0 || e<0 || mh.side[s].stiff<=0 || md.j[j].role<0)continue;
        f32 line[3],w[9],t[9],v[3],side[3]; md_vec(line,md.rot[e],md.j[j].offset);md_unit(line);md_inv(t,md.rot[e]);md_mul(w,md.rot[j],t);md_vec(v,w,line);
        const f32 c=md_dot(line,v),far=acosf(c<-1?-1:c>1?1:c); side[0]=v[1]*line[2]-v[2]*line[1];side[1]=v[2]*line[0]-v[0]*line[2];side[2]=v[0]*line[1]-v[1]*line[0];
        if(far<=mh.side[s].stiff || md_unit(side)<=1e-4f)continue;
        md_about(t,side,far-mh.side[s].stiff);
        for(int k=j;k<md.n;k++){
            int top=k; while(top>j)top=md.j[top].parent; if(top!=j)continue;
            f32 r[9],o[3],d[3]; md_mul(r,t,md.rot[k]);memcpy(md.rot[k],r,36); if(k==j)continue;
            for(int x=0;x<3;x++)d[x]=md.at[k][x]-md.at[j][x]; md_vec(o,t,d); for(int x=0;x<3;x++)md.at[k][x]=md.at[j][x]+o[x];
        }
    }
}

/* The throw's ball in this model's own right hand, its left hand on the great ball: where the ball lies now (mh.own), and how far that is from where the file has it (mh.shift, in
 * the trainer's space). Thrown, it comes over to the line it flies on. */
static void mh_hold(const f32 *pose,int tick,f32 yaw)
{
    const MhSide *h=&mh.side[1],*l=&mh.side[0]; const int hand=md.limb[4][1],left=md.limb[2][1];
    if(tick<0 || tick>=MH_BALL || h->hand<0 || h->hand!=hand || md.j[hand].role<0)return;
    if(tick<=MH_HELD){
        const int stiff[2]={l->stiff>0,h->stiff>0};      /* (in a closed sleeve a hand keeps to its forearm: the arm brings the ball itself to its place) */
        const f32 *m=pose+12*md.j[hand].role,*c=mh.ball[tick]+1,cm=.108f,r=cm*mh.ball[tick][0];
        const f32 on=left>=0 && l->hand==left?mh_ramp(tick,334,348)*(1-mh_ramp(tick,MH_HELD-2,MH_HELD+10)):0;
        f32 at[2][3],from[2][3],arm[2],goal[3]; mh_place(at[1],h,tick);md_vec(at[1],md.rot[hand],at[1]); if(on>0){mh_place(at[0],l,tick);md_vec(at[0],md.rot[left],at[0]);}
        for(int s=on>0?0:1;s<2;s++){      /* (where the ball can be for each hand: this far from here) */
            const int up=md.limb[2*s+1][0],low=md.limb[2*s+1][1],end=md.limb[2*s+2][1]; f32 u[3],v[3]; for(int k=0;k<3;k++){u[k]=md.at[low][k]-md.at[up][k];v[k]=md.at[end][k]-md.at[low][k]+(stiff[s]?at[s][k]:0);from[s][k]=md.at[up][k]+(stiff[s]?0:at[s][k]);}
            arm[s]=.99f*(sqrtf(md_dot(u,u))+sqrtf(md_dot(v,v)));
        }
        for(int k=0;k<3;k++)mh.own[k]=md.at[hand][k]+at[1][k];
        /* The ball out of the head, the trunk and the legs, which are larger than Wes's or wear more, and no further from either shoulder than the hands reach */
        for(int turn=0;turn<8;turn++){
            f32 way[3],moved=0;
            if(mh.head>=0){md_vec(way,md.rot[mh.head],mh.middle); for(int k=0;k<3;k++)way[k]=mh.own[k]-md.at[mh.head][k]-way[k]; md_unit(way); const f32 need=mh_beside(mh.own,r+.03f,way); for(int k=0;k<3;k++)mh.own[k]+=way[k]*need; moved+=need;}
            for(int i=0;i<md.shapes;i++){
                const MdShape *s=&md.shape[i]; const f32 deep=md_depth(s,mh.own,yaw)+r+.03f; if(deep<=0)continue;
                f32 line[3]={0,-1,0}; if(s->b>=0)md_vec(line,md.rot[s->a],s->d); for(int k=0;k<3;k++)way[k]=mh.own[k]-md.at[s->a][k]; const f32 u=md_dot(way,line); for(int k=0;k<3;k++)way[k]-=line[k]*u;
                if(md_unit(way)<.05f)continue; for(int k=0;k<3;k++)mh.own[k]+=way[k]*deep; moved+=deep;
            }
            for(int s=on>0?0:1;s<2;s++){f32 v[3]; for(int k=0;k<3;k++)v[k]=mh.own[k]-from[s][k]; const f32 far=md_unit(v)-arm[s]; if(far>0){for(int k=0;k<3;k++)mh.own[k]-=v[k]*far*(s?1:on); moved+=far;}}
            if(moved<.02f)break;
        }
        for(int k=0;k<3;k++)goal[k]=mh.own[k]-(stiff[1]?0:at[1][k]); md_bend_with(md.limb[3][0],md.limb[3][1],hand,goal,stiff[1]?at[1]:NULL);
        for(int k=0;k<3;k++){mh.own[k]=md.at[hand][k]+at[1][k]; mh.shift[k]=mh.own[k]-(m[4*k+3]+cm*(m[4*k]*c[0]+m[4*k+1]*c[1]+m[4*k+2]*c[2]));}
        memcpy(mh.held,mh.shift,12);
        if(on>0){      /* the left hand where the great ball lies as its own grip has it, and on its way there never nearer to the ball's middle than that */
            f32 v[3]; for(int k=0;k<3;k++){goal[k]=md.at[left][k]+(mh.own[k]-at[0][k]-md.at[left][k])*on;v[k]=goal[k]-mh.own[k]-.1f*at[0][k];}
            const f32 lies=sqrtf(md_dot(at[0],at[0])),far=md_unit(v); if(far<lies)for(int k=0;k<3;k++)goal[k]=mh.own[k]+v[k]*lies;
            if(stiff[0])for(int k=0;k<3;k++)goal[k]+=at[0][k];
            md_bend_with(md.limb[1][0],md.limb[1][1],left,goal,stiff[0]?at[0]:NULL);
        }
    }else{const f32 u=mh_ramp(tick,MH_HELD,MH_HELD+18); for(int k=0;k<3;k++)mh.shift[k]=mh.held[k]*(1-u)+.108f*mh.fly[k]*u;}
    mh.tick=tick;
}

/* What hangs moves softly: its turn on its parent (`up`) follows the last frame's, by no more than `most` a tick */
static void md_softly(int j,const f32 *up,f32 *r,int fresh,f32 most)
{
    f32 t[9],loc[9]; md_inv(t,up);md_mul(loc,t,r);
    if(!fresh){f32 w[9],a[3];md_inv(t,md.soft[j]);md_mul(w,loc,t);const f32 by=md_axis(a,w)*.3f;md_about(w,a,by<most?by:most);md_mul(loc,w,md.soft[j]);md_mul(r,up,loc);}
    memcpy(md.soft[j],loc,36);
}

/* and so does what is moved off its seam (host/xd_drape.inc) */
static void md_gently(int j,const f32 *up,const f32 *off,f32 *o,int fresh)
{
    static f32 shift[MD_MAX][3]; f32 t[9],loc[3]; md_inv(t,up);md_vec(loc,t,off);
    if(!fresh){f32 by[3];for(int k=0;k<3;k++)by[k]=(loc[k]-shift[j][k])*.3f; const f32 far=sqrtf(md_dot(by,by)),s=far>.2f?.2f/far:1; for(int k=0;k<3;k++)loc[k]=shift[j][k]+by[k]*s;}
    memcpy(shift[j],loc,12);md_vec(o,up,loc);
}

/* every joint's turn and place at one frame of Wes's dance, in the dance's own space; `clip`: which of the pack's it is (MH_THROW: the Dynamax throw; -1: neither, the fingers
 * share his finger joint's turn); `reach`: his hands' places too; `next`: the poses that follow, `left` of them, each `step` numbers behind the one before (`left` below 0: only the
 * arms' way out of the body, for a tick to come) */
static void md_pose(const f32 *pose,int clip,int tick,int reach,const f32 *next,int step,int left)
{
    if(left>=0){
        if(md.tick<0 || tick<md.tick || tick>md.tick+4)for(int i=0;i<MD_WAYS;i++)mw.tick[i]=-1;
        for(int k=1;k<=left && k<=MD_AHEAD+MD_LONGEST;k++)if(!md_known(tick+k))md_pose(next+step*(k-1),clip,tick+k,reach,NULL,0,-1);
    }
    const int hands=mh.on && clip>=0 && clip<MH_CLIPS; if(hands)mh_pose(clip,tick);
    f32 d[9],hd[9],line[3],a[3],heading[2];
    md_delta(d,pose,md.hips_role);heading[0]=atan2f(d[6],d[8]);
    md_delta(d,pose,md.chest_role);heading[1]=atan2f(d[6],d[8]);
    const int fresh=md.tick<0 || tick<md.tick || tick>md.tick+4; 
    static u8 loose[MD_MAX]; int laid=0;
    for(int pass=0;pass<3;pass++)for(int j=0;j<md.n;j++){
        if(pass==2 && !j){md_pull();laid=dr_solve(heading[0]);}      /* (once more, now that every strip's own way is known; skirts and coats that have a table: all at once) */
        if(pass==1 && !j){
            md_plant(reach && hands);dr_rise(pose);if(reach){md_reach(pose,1);md_reach(pose,3);}
            f32 was[2][3][9]; for(int w=0;w<6;w++){const int bone=md.limb[2*(w/3)+1+(w%3==2)][w%3>0];if(bone>=0)memcpy(was[w/3][w%3],md.rot[bone],36);}
            md_clear(pose,heading[0]);md_swing(heading[0]);md_note(pose,was,tick); if(left<0)return;
            md_calm(pose,was,tick);md_cuff();if(mh.on)md_lay();if(hands && clip==MH_THROW)mh_hold(pose,tick,heading[0]);
        }
        const MdJoint *q=&md.j[j]; const int up=q->parent;
        if(!pass)loose[j]=q->next>=0 || (up>=0 && loose[up]);
        else if(!loose[j])continue;
        static const f32 one[9]={1,0,0,0,1,0,0,0,1};
        const f32 *ur=up>=0?md.rot[up]:one; f32 r[9],at[3];
        memcpy(r,ur,36);
        if(q->role>=0){
            md_delta(d,pose,q->role);md_mul(r,d,q->turn);
            if(q->kind==2 && q->hand>=0 && md.j[q->hand].role>=0){      /* half of the wrist's twist is the forearm's */
                f32 h[9],w[9],t[9]; md_delta(hd,pose,md.j[q->hand].role);md_mul(h,hd,md.j[q->hand].turn);
                md_vec(line,r,md.j[q->hand].offset);md_unit(line);md_inv(t,r);md_mul(w,h,t);
                const f32 ang=md_axis(a,w); f32 tw=2*atan2f(md_dot(a,line)*sinf(ang*.5f),cosf(ang*.5f));
                if(tw>3.14159f)tw-=6.28319f; if(tw<-3.14159f)tw+=6.28319f;
                md_about(t,line,tw*.5f);md_mul(r,t,r);
            }
            for(int s=0;s<2;s++)if(mh.on && mh.side[s].hand==j && mh.side[s].stiff>0 && md.limb[2*s+1][1]>=0){      /* in a closed sleeve the hand bends no further than the cloth lets it */
                const f32 *e=md.rot[md.limb[2*s+1][1]]; f32 w[9],t[9],v[3],side[3]; md_vec(line,e,q->offset);md_unit(line);md_inv(t,e);md_mul(w,r,t);md_vec(v,w,line);
                const f32 c=md_dot(line,v),far=acosf(c<-1?-1:c>1?1:c); side[0]=v[1]*line[2]-v[2]*line[1];side[1]=v[2]*line[0]-v[0]*line[2];side[2]=v[0]*line[1]-v[1]*line[0];
                if(far>mh.side[s].stiff && md_unit(side)>1e-4f){md_about(t,side,far-mh.side[s].stiff);md_mul(r,t,r);}
            }
        }else if(q->kind==4 && q->hand>=0 && q->hand<j)memcpy(r,md.rot[q->hand],36);      /* a backpack's strap turns as the chest does */
        else if(q->kind==3 && hands && mh.of[j]>=0)md_mul(r,md.rot[q->hand],mh.now[mh.of[j]/15][mh.of[j]%15]);
        else if(q->kind==3 && md.j[q->hand].role>=0){
            f32 c[9],t[9]; md_delta(hd,pose,md.j[q->hand].role);md_delta(d,pose,q->curl);md_inv(t,hd);md_mul(c,t,d);md_part(c,c,q->share);
            md_inv(t,md.j[q->hand].turn);md_mul(c,c,md.j[q->hand].turn);md_mul(c,t,c);md_mul(r,ur,c);
        }
        if(j==md.hips){const f32 *m=pose+12*md.hips_role;for(int k=0;k<3;k++)at[k]=0;
            for(int i=j;i>=0;i=md.j[i].parent)for(int k=0;k<3;k++)at[k]+=md.j[i].offset[k];
            for(int k=0;k<3;k++)at[k]+=(m[4*k+3]-md.rest[md.hips_role][9+k])*md.scale;}
        else{md_vec(at,ur,q->offset);if(up>=0)for(int k=0;k<3;k++)at[k]+=md.at[up][k];}
        if(laid && dr.of[j]>=0){f32 off[3]; md_gently(j,ur,dr.off[dr.of[j]],off,fresh); for(int k=0;k<3;k++)at[k]+=off[k]; memcpy(r,dr.rot[j],36);md_about(md.push[j],one,0);if(pass==2)md_softly(j,ur,r,fresh,.24f);}      /* (now and then a strip changes the side it lies on from one tick to the next) */
        else if(pass && q->next>=0){
            static const f32 y[3]={0,1,0}; const f32 yaw=heading[q->upper&1]; const int strip=md.cloth[j]; f32 hung[9],t[9],free3[9],away[3],own[9]; md_down(away,at);
            if(q->upper&2){f32 v[3];md_vec(v,r,q->fall);md_between(t,v,away);}             /* a sleeve, a strap, a bag: it only swings down */
            else{md_about(hung,y,yaw);md_inv(t,r);md_mul(t,hung,t);}
            md_part(t,t,q->hang);md_mul(r,t,r);memcpy(own,r,36);
            if(up>=0 && md.j[up].next>=0){md_part(t,md.push[up],md.cloth[j]>=0?.3f:.6f);md_mul(r,t,r);}      /* (cloth over a knee drops behind it) */
            memcpy(free3,r,36);
            if(pass==2 && strip>=0 && md.pulled[strip]){f32 u[3];memcpy(u,md.pull[strip],12);const f32 far=md_unit(u);md_about(t,u,far);md_mul(r,t,own);}
            for(int turn=0;turn<3;turn++)for(int l=0;l<MD_LIMBS;l++){
                if(q->room[l]<=0)continue;
                f32 end[3],c0[3],c1[3],ln[3],best=1e9f,along=0,off[3]={0,0,1}; md_vec(end,r,md.j[q->next].offset);for(int k=0;k<3;k++)end[k]+=at[k];
                md_spot(c0,md.limb[l][0]);md_spot(c1,md.limb[l][1]);for(int k=0;k<3;k++)ln[k]=c1[k]-c0[k];
                const f32 len=md_dot(ln,ln);
                for(int i=1;i<=6;i++){f32 p[3],v[3];const f32 s=i/6.f;for(int k=0;k<3;k++){p[k]=at[k]+(end[k]-at[k])*s;v[k]=p[k]-c0[k];}
                    f32 u=len>1e-6f?md_dot(v,ln)/len:0;u=u<0?0:u>1?1:u;for(int k=0;k<3;k++)v[k]=p[k]-c0[k]-ln[k]*u;const f32 far=sqrtf(md_dot(v,v));if(far<best){best=far;along=s;memcpy(off,v,12);}}
                if(best>=q->room[l] || best<1e-4f || along<.3f)continue;
                f32 way[3]={off[0]/best,off[1]/best,off[2]/best};
                if(l>=1 && l<=4){way[0]=way[0]*.35f-sinf(yaw);way[1]*=.35f;way[2]=way[2]*.35f-cosf(yaw);md_unit(way);}      /* behind an arm */
                f32 gap=q->room[l]-best; if(gap>1.2f)gap=1.2f; f32 from[3],to[3]; for(int k=0;k<3;k++){from[k]=end[k]-at[k];to[k]=from[k]+way[k]*gap/along;} md_unit(from);md_unit(to);
                md_between(t,from,to);md_mul(r,t,r);
            }
            if(md.cloth[j]>=0)md_cover(md.cloth[j],r,at);
            md_inv(t,free3);md_mul(t,r,t); const f32 ang=md_axis(a,t); if(ang>q->fall[3]){md_about(t,a,q->fall[3]);md_mul(r,t,free3);}
            if(md.cloth[j]<0){   /* the floor, or where the end is at rest when that is lower: what reaches it lies on it, away from the body */
                f32 v[3],to[3]; md_vec(v,r,md.j[q->next].offset); const f32 len=md_unit(v),low=q->floor;
                if(len>1e-3f && at[1]+v[1]*len<low-.01f){
                    f32 down=(low-at[1])/len; down=down>1?1:down<-1?-1:down;
                    const f32 x=v[0]+2*away[0],z=v[2]+2*away[2],l=sqrtf(x*x+z*z),out=sqrtf(1-down*down);
                    if(l>1e-3f){to[0]=x/l*out;to[1]=down;to[2]=z/l*out;md_between(t,v,to);md_mul(r,t,r);}
                }
            }
            md_inv(t,free3);md_mul(md.push[j],r,t); if(strip>=0 && pass==1){md_inv(t,own);md_mul(md.lift[strip],r,t);}
            if(pass==2)md_softly(j,ur,r,fresh,9);
        }
        memcpy(md.rot[j],r,36);memcpy(md.at[j],at,12);
    }
    if(mh.away)for(int j=1;j<md.n;j++){      /* (what the hands hold is put away while they dance or throw, with all that hangs on it) */
        static const f32 dot[9]={1e-3f,0,0,0,1e-3f,0,0,0,1e-3f}; static u8 gone[MD_MAX]; gone[j]=md.j[j].parent>0 && gone[md.j[j].parent]; for(int i=0;i<mh.away;i++)if(mh.put[i]==j)gone[j]=1;
        if(gone[j]){memcpy(md.rot[j],dot,36);md.at[j][1]=-60;}
    }
    for(int i=0;i<md.extra;i++){memcpy(md.rot[md.n+i],md.rot[0],36);memcpy(md.at[md.n+i],md.at[0],12);}
    md.tick=tick;
}
