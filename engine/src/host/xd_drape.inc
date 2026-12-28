/* Long skirts and coats of a converted trainer over the legs, all strips of one at once (host/xd_masters.inc calls this for the Z-Move dances and the Dynamax throw).
 * The rule there turns each strip by itself, outward until its own points are clear of the legs: a knee raised high then lifts a long gown like a plate, or comes out between
 * two strips. Here the cloth is laid over the legs instead: the lower body goes from standing to its pose in a few steps, and at each step the strips fall as far as the
 * legs, the floor and the strips sewn beside them let them. The table is cloth.bin beside the trainer's battle file, made by builders/masters-models, which holds the same rule
 * for the battle's own motions: both have to stay the same. Only trainers whose skirt or coat is better for it have one; the others move as before.
 * The table also says how high the hips stay at least: whoever wears a long gown does not crouch as deep as someone in trousers.
 * COLO_TRAINER_CLOTH=0: no table is read. */
enum { DR_NODES=64, DR_POINTS=240, DR_LINKS=96, DR_OTHERS=48, DR_PARTS=4, DR_STAGES=10, DR_STEPS=12, DR_ROUNDS=4, DR_LAST=10, DR_LEGS=7, DR_WHOLE=-9 };
typedef struct { s32 joint,node; f32 weight,along,from[3]; } DrPart;                              /* node<0: a joint of the body; how far along its strip a point is, and how far from it */
typedef struct { s32 n; DrPart p[DR_PARTS]; } DrSpot;
typedef struct { s32 joint,next,up,above,lead; f32 share,arm[3],first[3],out[3]; } DrNode;                /* a strip: from its joint to the next one; lead: it begins where the one above it ends */
typedef struct { s32 a,b,knee; f32 dir[3],more,place[3],thick[DR_STAGES],lng; } DrLeg;             /* a thigh or shin, how thick it is along its length (a coat often has no thigh under it); b<0: the seat, so long, which does not turn against the hips: all of it, or the half that is thigh -1-b's */
typedef struct { f32 low; DrSpot at; struct { f32 side[3],far,more,share; } leg[DR_LEGS]; } DrPoint;     /* a point of the cloth, and the side of each thigh and shin it is on at rest */
static struct {
    s32 nodes,points,links,others; f32 least,high,stand[2];
    DrNode node[DR_NODES]; struct { s32 joint; f32 place[3]; } other[DR_OTHERS]; DrLeg leg[DR_LEGS]; DrPoint point[DR_POINTS]; struct { DrSpot a,b; f32 most; } link[DR_LINKS];
    s16 of[MD_MAX],follow[DR_NODES]; f32 held[DR_POINTS],hold[DR_LINKS],lng[DR_NODES];
    f32 steep,rot[MD_MAX][9],at[MD_MAX][3],x[DR_NODES][3],e[DR_NODES][3],hang[DR_NODES][9];      /* (x: where a strip begins, e: where it ends) */
    u8 stiff[DR_NODES]; f32 sewn[DR_NODES][3],off[DR_NODES][3];
} dr;
/* (off: how far a strip's upper end is lifted off the place where it is sewn on, as cloth is by a raised thigh: a strip that only turned would stay in it there. What does not hang, the stiff ring of
 * a short skirt, is only moved that way, and does not turn on its own) */

static int md_bend(int upper,int lower,int end,const f32 *goal);
static f32 dr_len(const f32 *v){return sqrtf(md_dot(v,v));}
static const f32 *dr_x(int k){return dr.node[k].lead?dr.e[dr.node[k].above]:dr.x[k];}
/* how much of a push at a point its strips' ends take (one hardly held by any would turn them far round) */
static f32 dr_holds(const DrSpot *s)
{
    f32 sum=0; for(int i=0;i<s->n;i++){const DrPart *p=&s->p[i];if(p->node<0)continue;const f32 a=p->weight*(dr.stiff[p->node]?1:1-p->along),b=p->weight-a;sum+=a*a+b*b;}
    return sum;
}
static int dr_spot_ok(const DrSpot *s)
{
    if(s->n<1 || s->n>DR_PARTS)return 0;
    for(int i=0;i<s->n;i++)if(s->p[i].joint<0 || s->p[i].joint>=md.n || s->p[i].node<-1 || s->p[i].node>=dr.nodes)return 0;
    return 1;
}
/* the table beside the battle file `file`; without one the strips hang and fold as ever */
static void dr_start(const char *file)
{
    static int on=-1; if(on<0){const char *e=getenv("COLO_TRAINER_CLOTH");on=!(e && *e=='0');}
    const char *slash=strrchr(file,'/'); char path[1200],magic[4]; s32 h[2]; dr.nodes=0;
    if(!on || !slash || snprintf(path,sizeof path,"%.*s/cloth.bin",(int)(slash-file),file)>=(int)sizeof path)return;
    FILE *f=fopen(path,"rb"); if(!f)return;
    int ok=fread(magic,1,4,f)==4 && !memcmp(magic,"MCLO",4) && fread(h,4,2,f)==2 && h[0]==5 && h[1]==md.n && fread(&dr.nodes,4,8,f)==8;
    ok=ok && dr.nodes>1 && dr.nodes<=DR_NODES && dr.points>=0 && dr.points<=DR_POINTS && dr.links>=0 && dr.links<=DR_LINKS && dr.others>0 && dr.others<=DR_OTHERS;
    ok=ok && fread(dr.node,sizeof(DrNode),(size_t)dr.nodes,f)==(size_t)dr.nodes && fread(dr.other,sizeof dr.other[0],(size_t)dr.others,f)==(size_t)dr.others && fread(dr.leg,sizeof(DrLeg),DR_LEGS,f)==DR_LEGS;
    ok=ok && fread(dr.point,sizeof(DrPoint),(size_t)dr.points,f)==(size_t)dr.points && fread(dr.link,sizeof dr.link[0],(size_t)dr.links,f)==(size_t)dr.links && fgetc(f)==EOF;
    fclose(f);
    for(int i=0;ok && i<dr.nodes;i++){const DrNode *q=&dr.node[i];ok=q->joint>=0 && q->joint<md.n && q->next>=0 && q->next<md.n && q->up>=0 && q->up<q->joint && q->above>=-1 && q->above<i && (!q->lead || q->above>=0);}
    for(int i=0;ok && i<dr.others;i++)ok=dr.other[i].joint>=0 && dr.other[i].joint<md.n;
    for(int i=0;ok && i<DR_LEGS;i++)ok=dr.leg[i].a>=0 && dr.leg[i].a<md.n && dr.leg[i].b<md.n && (dr.leg[i].b>=0 || (dr.leg[i].lng>0 && (dr.leg[i].b==DR_WHOLE || -1-dr.leg[i].b<i))) && (!dr.leg[i].knee || i>0);
    for(int i=0;ok && i<dr.points;i++)ok=dr_spot_ok(&dr.point[i].at);
    for(int i=0;ok && i<dr.links;i++)ok=dr_spot_ok(&dr.link[i].a) && dr_spot_ok(&dr.link[i].b);
    if(ok){
        for(int i=0;i<md.n;i++)dr.of[i]=-1;
        for(int i=0;i<dr.nodes;i++){dr.of[dr.node[i].joint]=(s16)i;dr.lng[i]=dr_len(dr.node[i].arm);dr.stiff[i]=dr.node[i].arm[1]>-.5f*dr.lng[i];dr.follow[i]=-1;for(int k=0;k<dr.nodes;k++)if(dr.node[k].joint==dr.node[i].next)dr.follow[i]=(s16)k;}
        for(int i=0;i<dr.points;i++)dr.held[i]=dr_holds(&dr.point[i].at);
        for(int i=0;i<dr.links;i++)dr.hold[i]=dr_holds(&dr.link[i].a)+dr_holds(&dr.link[i].b);
    }else dr.nodes=0;
    colo_log("[Converted trainer] %s: %s, %d strips\n",path,ok?"skirt or coat laid over the legs":"is damaged",dr.nodes);
}

/* Whoever wears a long gown does not go down as deep as someone in trousers: the hips keep at least dr.least of the height they have at rest, softly from .12 above that on. The
 * feet stay where they are (one that is out of reach then is drawn in); a leg that is off the floor goes along with the body, and its knee is lowered. But a hand that rests on the
 * floor has to stay there: the lower Wes's lower one is, beside his hips, the less the body is held up, and not at all on the floor. */
static void dr_rise(const f32 *pose)
{
    if(!dr.nodes || dr.least<=0)return;
    f32 now[2][2][3],air[2],lng[2],hand=99; int leg[2][3];
    for(int l=2;l<=4;l+=2){const int j=md.limb[l][1],r=j>=0?md.j[j].role:-1; if(r>=0 && pose[12*r+7]<hand)hand=pose[12*r+7];}
    const f32 his=pose[12*md.hips_role+7],deep=(dr.least+.12f-md.at[md.hips][1]/dr.high)/.12f; f32 free=(.95f-hand/(his>.1f?his:.1f))/.65f; free=free<0?0:free>1?1:free;
    f32 up=deep>0?dr.high*.12f*(deep-tanhf(deep))*(1-free):0;
    for(int s=0;s<2;s++){
        leg[s][0]=md.limb[6+2*s][0];leg[s][1]=md.limb[6+2*s][1];leg[s][2]=md.limb[7+2*s][1]; const f32 *a=md.at[leg[s][0]],*b=md.at[leg[s][1]],*c=md.at[leg[s][2]]; memcpy(now[s][0],a,12);memcpy(now[s][1],c,12);
        f32 u[3],v[3]; for(int k=0;k<3;k++){u[k]=b[k]-a[k];v[k]=c[k]-b[k];} lng[s]=(dr_len(u)+dr_len(v))*.985f; air[s]=(c[1]-dr.stand[s]-.4f)/.8f; air[s]=air[s]<0?0:air[s]>1?1:air[s];
        const f32 room=(lng[s]-(a[1]-c[1]))/(1-air[s]>.05f?1-air[s]:.05f); if(room<up)up=room;
    }
    if(up>.005f){
        md.at[md.hips][1]+=up;md_under(md.hips);
        for(int s=0;s<2;s++){
            const f32 *a=now[s][0],*c=now[s][1],y=c[1]+up*air[s],down=md.at[leg[s][0]][1]-y,x=c[0]-a[0],z=c[2]-a[2],far=sqrtf(x*x+z*z),left=lng[s]*lng[s]-down*down,reach=left>0?sqrtf(left):0,k=far>reach?reach/far:1;
            const f32 goal[3]={a[0]+x*k,y,a[2]+z*k}; md_bend(leg[s][0],leg[s][1],leg[s][2],goal);
        }
    }
    for(int s=0;s<2;s++){      /* (the raised knee of a kick: no higher than 60 degrees, softly from 45 on) */
        f32 v[3],t[9],shin[9]; for(int k=0;k<3;k++)v[k]=md.at[leg[s][1]][k]-md.at[leg[s][0]][k]; const f32 c=-v[1]/dr_len(v),lean=acosf(c>1?1:c<-1?-1:c),low=(f32)M_PI/4,more=(f32)M_PI/12; if(lean<low)continue;
        const f32 over=(lean-low-more*tanhf((lean-low)/more))*air[s]; if(over<.005f)continue;
        f32 axis[3]={v[2],0,-v[0]}; if(md_unit(axis)<.05f)continue;
        memcpy(shin,md.rot[leg[s][1]],36);md_about(t,axis,over);md_mul(md.rot[leg[s][0]],t,md.rot[leg[s][0]]);md_under(leg[s][0]);memcpy(md.rot[leg[s][1]],shin,36);md_under(leg[s][0]);
        const f32 *foot=md.at[leg[s][2]]; if(dr.stand[s]-foot[1]<.02f)continue; const f32 goal[3]={foot[0],dr.stand[s],foot[2]}; md_bend(leg[s][0],leg[s][1],leg[s][2],goal);
    }
}

/* where a point of the cloth is now */
static void dr_where(f32 *o,const DrSpot *s)
{
    o[0]=o[1]=o[2]=0;
    for(int i=0;i<s->n;i++){
        const DrPart *p=&s->p[i]; const f32 *r=dr.rot[p->joint],*x=p->node<0?dr.at[p->joint]:dr_x(p->node),*e=p->node<0?x:dr.e[p->node];
        for(int k=0;k<3;k++)o[k]+=p->weight*(x[k]+(e[k]-x[k])*p->along+r[k]*p->from[0]+r[3+k]*p->from[1]+r[6+k]*p->from[2]);
    }
}
/* a point is moved by the ends of its strips, each as much as it carries of it */
static void dr_move(const DrSpot *s,const f32 *by,f32 all,const f32 *from,const f32 *dir,f32 clear)
{
    for(int i=0;i<s->n;i++){
        const DrPart *p=&s->p[i]; if(p->node<0)continue; f32 *e=dr.e[p->node],share=all;
        if(from){      /* (out of a leg: a strip that is well clear of it goes no further for what hangs between it and one on the other side) */
            const f32 *x=dr_x(p->node); f32 c[3];for(int k=0;k<3;k++)c[k]=x[k]+(e[k]-x[k])*p->along-from[k]; const f32 q=md_dot(c,dir);for(int k=0;k<3;k++)c[k]-=dir[k]*q;
            const f32 own=(clear-dr_len(c))/.5f; share*=own<0?0:own>1?1:own;
        }
        const f32 a=p->weight*(dr.stiff[p->node]?1:1-p->along)*share,b=p->weight*share-a; f32 *top=dr.node[p->node].lead?dr.e[dr.node[p->node].above]:dr.off[p->node];
        for(int k=0;k<3;k++){top[k]+=by[k]*a;e[k]+=by[k]*b;}
    }
}
/* a strip's upper end, lifted off its seam by no more than so much, up and outward only: drawn down or in it would bare what it covers */
static void dr_top(int k)
{
    f32 out[3],*o=dr.off[k]; md_vec(out,dr.hang[k],dr.node[k].out); const f32 wide=sqrtf(out[0]*out[0]+out[2]*out[2]),in=wide>.1f?(o[0]*out[0]+o[2]*out[2])/wide:0; if(in<0){o[0]-=out[0]/wide*in;o[2]-=out[2]/wide*in;} if(o[1]<0)o[1]=0;
    const f32 far=dr_len(dr.off[k]); for(int i=0;i<3;i++){if(far>2)dr.off[k][i]*=2/far;dr.x[k][i]=dr.sewn[k][i]+dr.off[k][i];}
}
/* every strip as long as it is, from the top down, and turned the way it lies */
static void dr_place(void)
{
    for(int k=0;k<dr.nodes;k++){
        const DrNode *q=&dr.node[k]; if(q->above>=0 && !q->lead){md_vec(dr.sewn[k],dr.rot[q->up],q->first);const f32 *o=dr_x(q->above);for(int i=0;i<3;i++)dr.sewn[k][i]+=o[i];}
        if(!q->lead)dr_top(k);
        if(dr.stiff[k]){f32 a[3];const f32 *o=dr_x(k);md_vec(a,dr.hang[k],q->arm);for(int i=0;i<3;i++)dr.e[k][i]=o[i]+a[i];memcpy(dr.rot[q->joint],dr.hang[k],36);continue;}
        const f32 *x=dr_x(k); f32 line[3],was[3],t[9]; for(int i=0;i<3;i++)line[i]=dr.e[k][i]-x[i];
        if(md_unit(line)<1e-6f){line[0]=line[2]=0;line[1]=-1;}
        /* (nothing holds it up any steeper than the legs lie, and on the wrong side of its body it hangs) */
        f32 out[3]; md_vec(out,dr.hang[k],q->out); const f32 flat=sqrtf(line[0]*line[0]+line[2]*line[2]),wide=sqrtf(out[0]*out[0]+out[2]*out[2]); f32 in=-2*(line[0]*out[0]+line[2]*out[2])/((flat>1e-6f?flat:1)*(wide>1e-6f?wide:1)); in=in<0?0:in>1?1:in;
        const f32 most=dr.steep+(-.5f-dr.steep)*in; if(line[1]>most){const f32 s=sqrtf(1-most*most)/(flat>1e-6f?flat:1);line[0]*=s;line[1]=most;line[2]*=s;}
        for(int i=0;i<3;i++)dr.e[k][i]=x[i]+line[i]*dr.lng[k];
        md_vec(was,dr.hang[k],q->arm);md_unit(was);md_between(t,was,line);md_mul(dr.rot[q->joint],t,dr.hang[k]);
    }
}
/* The strips' turns for the pose the body has now (dr.rot of their joints), and how far each is moved off its seam (dr.off): 0 when this trainer has no such skirt or coat */
static int dr_solve(f32 heading)
{
    if(!dr.nodes)return 0;
    static const f32 y[3]={0,1,0}; static f32 turn[DR_OTHERS][3],angle[DR_OTHERS],place[DR_OTHERS][3];
    f32 yaw[9],back[9],t9[9],axis[3],swing[DR_LEGS][3],swung[DR_LEGS],lng[DR_LEGS],bent[DR_LEGS]; const f32 *hips=md.at[md.hips];
    md_about(yaw,y,heading);md_inv(back,md.rot[md.hips]);md_inv(t9,yaw);md_mul(t9,md.rot[md.hips],t9); const f32 tilt=md_axis(axis,t9);
    for(int i=0;i<DR_LEGS;i++){
        const DrLeg *b=&dr.leg[i]; if(b->b<0){lng[i]=b->lng;swung[i]=0;swing[i][0]=1;swing[i][1]=swing[i][2]=0;continue;}
        f32 v[3]; for(int k=0;k<3;k++)v[k]=md.at[b->b][k]-md.at[b->a][k];
        lng[i]=dr_len(v);md_vec(v,back,v);md_unit(v);md_between(t9,b->dir,v);swung[i]=md_axis(swing[i],t9);
    }
    for(int i=0;i<DR_LEGS;i++){bent[i]=dr.leg[i].b==DR_WHOLE?0:swung[dr.leg[i].b<0?-1-dr.leg[i].b:i];if(dr.leg[i].knee && swung[i-1]>bent[i])bent[i]=swung[i-1];}
    memset(dr.off,0,sizeof dr.off);
    for(int i=0;i<dr.others;i++){
        const int j=dr.other[i].joint; f32 v[3]; md_mul(t9,back,md.rot[j]);angle[i]=md_axis(turn[i],t9);
        for(int k=0;k<3;k++)v[k]=md.at[j][k]-hips[k];md_vec(place[i],back,v);
    }
    for(int step=0;step<=DR_STEPS;step++){
        const f32 t=(f32)step/DR_STEPS,at[3]={hips[0],dr.high+(hips[1]-dr.high)*t,hips[2]}; f32 body[9],leg[DR_LEGS][9],dir[DR_LEGS][3],from[DR_LEGS][3];
        md_about(t9,axis,tilt*t);md_mul(body,t9,yaw);
        for(int i=0;i<dr.others;i++){
            const int j=dr.other[i].joint; f32 v[3]; md_about(t9,turn[i],angle[i]*t);md_mul(dr.rot[j],body,t9);
            for(int k=0;k<3;k++)v[k]=dr.other[i].place[k]+(place[i][k]-dr.other[i].place[k])*t; md_vec(v,body,v);for(int k=0;k<3;k++)dr.at[j][k]=v[k]+at[k];
        }
        for(int i=0;i<DR_LEGS;i++){
            const DrLeg *b=&dr.leg[i]; md_about(t9,swing[i],swung[i]*t);md_mul(leg[i],body,t9);md_vec(dir[i],leg[i],b->dir);
            if(b->knee)for(int k=0;k<3;k++)from[i][k]=from[i-1][k]+dir[i-1][k]*lng[i-1];
            else{md_vec(from[i],body,b->place);for(int k=0;k<3;k++)from[i][k]+=at[k];}
        }
        dr.steep=0; for(int i=0;i<DR_LEGS;i++)if(dir[i][1]>dr.steep)dr.steep=dir[i][1]; if(dr.steep>.9f)dr.steep=.9f;
        for(int k=0;k<dr.nodes;k++){      /* how each would hang, and all of it carried along with the body */
            const DrNode *q=&dr.node[k]; f32 up[9],w[9],v[3]; memcpy(up,q->above>=0?dr.hang[q->above]:dr.rot[q->up],36);
            md_inv(w,up);md_mul(w,yaw,w);md_part(w,w,q->share);md_mul(dr.hang[k],w,up);
            if(q->above<0){
                f32 was[3]; memcpy(was,dr.x[k],12); md_vec(dr.sewn[k],dr.rot[q->up],q->first);for(int i=0;i<3;i++)dr.sewn[k][i]+=dr.at[q->up][i];dr_top(k);
                if(step)for(int c=k;c>=0;c=dr.follow[c])for(int i=0;i<3;i++)dr.e[c][i]+=dr.x[k][i]-was[i];
            }
            if(!step){
                if(q->above>=0 && !q->lead){md_vec(dr.x[k],dr.hang[q->above],q->first);const f32 *o=dr_x(q->above);for(int i=0;i<3;i++)dr.x[k][i]+=o[i];}
                md_vec(v,dr.hang[k],q->arm);const f32 *x=dr_x(k);for(int i=0;i<3;i++)dr.e[k][i]=x[i]+v[i];
            }
        }
        dr_place();
        const int rounds=step<DR_STEPS?DR_ROUNDS:DR_ROUNDS+DR_LAST;
        for(int round=0;round<rounds;round++){
            const f32 fall=round<DR_ROUNDS?1:1-(f32)(round-DR_ROUNDS+1)/DR_LAST;      /* (down again, no faster than the legs can hold it up; less and less at the end: it comes to lie on them) */
            if(fall>0)for(int k=0;k<dr.nodes;k++){
                f32 by[3]; md_vec(by,dr.hang[k],dr.node[k].arm);const f32 *x=dr_x(k);for(int i=0;i<3;i++)by[i]=(x[i]+by[i]-dr.e[k][i])*.3f;
                const f32 far=dr_len(by); f32 most=far>1e-6f?.06f*dr.lng[k]/far:1; most=(most<1?most:1)*fall; for(int i=0;i<3;i++){dr.e[k][i]+=by[i]*most;dr.off[k][i]*=1-.3f*fall;}
            }
            dr_place();
            if(round<DR_ROUNDS)for(int i=0;i<dr.links;i++){      /* strips sewn side by side do not come apart */
                if(dr.hold[i]<.02f)continue;
                f32 a[3],b[3]; dr_where(a,&dr.link[i].a);dr_where(b,&dr.link[i].b); for(int k=0;k<3;k++)b[k]-=a[k]; const f32 far=dr_len(b); if(far<=dr.link[i].most)continue;
                for(int k=0;k<3;k++)b[k]*=(far-dr.link[i].most)/far; const f32 pull=.5f/(dr.hold[i]+.15f); dr_move(&dr.link[i].a,b,pull,NULL,NULL,0);dr_move(&dr.link[i].b,b,-pull,NULL,NULL,0);
            }
            for(int i=0;i<dr.points;i++){
                const DrPoint *p=&dr.point[i]; const f32 held=dr.held[i],push=(held<.06f?held/.06f:1)/(held+.15f); if(held<.02f)continue;      /* (a point close to where its strip begins would turn all of it far round) */
                f32 v[3]; dr_where(v,&p->at);
                if(v[1]<p->low){const f32 by[3]={0,p->low-v[1],0};dr_move(&p->at,by,push,NULL,NULL,0);v[1]=p->low;}
                for(int l=0;l<DR_LEGS;l++){
                    if(p->leg[l].share<=0)continue;
                    const DrLeg *b=&dr.leg[l]; f32 w[3],o[3],way[3]; for(int k=0;k<3;k++)w[k]=v[k]-from[l][k];
                    f32 s=md_dot(w,dir[l]); const f32 whole=lng[l]+b->more; if(s<(b->knee?-1.2f:0) || s>whole)continue; if(s<0)s=0;      /* (a bent knee is round: over it the distance is that from the joint) */
                    f32 g=s/whole*DR_STAGES-.5f; g=g<0?0:g>DR_STAGES-1?DR_STAGES-1:g; const int k0=(int)g,k1=k0<DR_STAGES-1?k0+1:k0; const f32 r=b->thick[k0]+(b->thick[k1]-b->thick[k0])*(g-k0); if(r<.1f)continue;
                    /* (no further off than it is from a leg that hangs down, a little more from a bent one; and nothing right at the hip, where both are sewn on) */
                    f32 room=r*1.05f+p->leg[l].more+.4f,wide=(bent[l]*t-.15f)/.5f; wide=p->leg[l].far*(1+(b->b<0?.05f:.4f)*(wide<0?0:wide>1?1:wide)); if(room>wide)room=wide; room*=p->leg[l].share; if(!b->knee && b->b>=0 && s<.1f*lng[l])room*=s/(.1f*lng[l]);
                    for(int k=0;k<3;k++)w[k]-=dir[l][k]*s;
                    /* (while it is still on its own side of the leg it is pushed straight out and may slide round; what comes near the other side is held back; what has come out there is not in it) */
                    md_vec(o,leg[l],p->leg[l].side); const f32 up=md_dot(w,o),far=dr_len(w); f32 free=(up/(far+.01f)-.1f)/.5f,near=far/(.4f*room+.01f); free=(free<0?0:free>1?1:free)*(near<1?near:1);
                    for(int k=0;k<3;k++)way[k]=w[k]-o[k]*up; const f32 aside=dr_len(way)/(r*1.5f); f32 in=(up+1.3f*r)/(.4f*r); in=in<0?0:in>1?1:in; const f32 over=aside<1?(room*sqrtf(1-aside*aside)-up)*in:0;
                    const f32 deep=free*(room-far)+(1-free)*over; if(deep<=0)continue;
                    for(int k=0;k<3;k++)way[k]=o[k]*(1-free)+(free>0?w[k]/far*free:0); const f32 size=dr_len(way); if(size<1e-6f)continue;
                    /* (cloth is not pushed up along itself, as a stick would be: it turns away, and lies down on the leg) */
                    int m=0; while(m<p->at.n-1 && p->at.p[m].node<0)m++; m=p->at.p[m].node; f32 line[3]={0,0,0}; if(m>=0){const f32 *x=dr_x(m);for(int k=0;k<3;k++)line[k]=(dr.e[m][k]-x[k])/dr.lng[m];}
                    for(int k=0;k<3;k++)way[k]/=size; const f32 back=md_dot(way,line),left=1-back*back; f32 turn=back<0?(left-.04f)/.2f:0; turn=turn<0?0:turn>1?1:turn;
                    for(int k=0;k<3;k++)way[k]=deep*(turn>0?way[k]*(1-turn)+(way[k]-line[k]*back)/left*turn:way[k]);
                    /* (the front of a shin that is bent back under its thigh faces down: it does not press the cloth below the knee that has to lie on it) */
                    if(b->knee && p->leg[l-1].share>0){f32 u[3]; md_vec(u,leg[l-1],p->leg[l-1].side); const f32 down=md_dot(way,u),own=p->leg[l-1].share*2; if(down<0)for(int k=0;k<3;k++)way[k]-=u[k]*down*(own<1?own:1);}
                    dr_move(&p->at,way,push,from[l],dir[l],room+1.8f);for(int k=0;k<3;k++)v[k]+=way[k];
                }
            }
        }
        dr_place();
    }
    return 1;
}
