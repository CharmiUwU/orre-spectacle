/* Native XD particle pass for eg_ball01. The active XD scene owns the
   character meshes, projection and depth. Only the props and effects
   are submitted here. The GPU backend is the port's built-in sms_gx. */
#include "colo.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "gl_funcs.h"
namespace gx { void flushBatch(); void glcInvalidate(); void rendererEfbSize(int *,int *); }
extern "C" void GXGetViewportv(float*);
extern "C" float GXPC_GetWidescreen(void);
extern "C" int xdmax_polish(void);
extern "C" int colo_backdrop_on(void);
namespace {
struct UmScene { float view[3][4]; };
struct UmVertex { float clip[4],color[4],uv[6]; };
static float proj[7],vp[6],cm;
// The whirl laid over the finished arena, before the Pokemon; and how high the
// lowest thing under the ceiling is over the eye, in cm, less a little.
static bool skyOver;
static float roofOver;
static bool grade;
static void um_clip(float *p,const float *v){
    const float w=-v[2];
    p[0]=proj[1]*v[0]+proj[2]*v[2]; p[1]=-(proj[3]*v[1]+proj[4]*v[2]);
    const float z=proj[5]*v[2]+proj[6]/cm;
    p[2]=(2.f*vp[5]-1.f)*w+2.f*(vp[5]-vp[4])*z;
    p[3]=w;
}
static void mxUniform4f(GLint loc,float x,float y,float z,float w){
    float v[4]={x,y,z,w};glUniform4fv(loc,1,v);
}
static GLuint compile(GLenum type,const char* text){
    GLuint id=glCreateShader(type);
    glShaderSource(id,1,&text,nullptr);glCompileShader(id);
    GLint ok=0;glGetShaderiv(id,GL_COMPILE_STATUS,&ok);
    if(!ok){
        char log[2048]={};glGetShaderInfoLog(id,sizeof log,nullptr,log);
        fprintf(stderr,"[XD Max] shader error %s\n",log);glDeleteShader(id);return 0;
    }
    return id;
}
#include "max_submit.inc"
#include "max_ball.inc"
#include "max_particles.inc"
static UmActor balls[2];
static uint8_t *props,*vfx;
static size_t vsize;
static GLuint basic;
static uint8_t* readData(const char *name,size_t& bytes){
    const char* base=getenv("XD_MAX_ASSETS");
    char path[2048];
    if(!base || snprintf(path,sizeof path,"%s/%s",base,name)>=(int)sizeof path)return nullptr;
    FILE *fp=fopen(path,"rb");
    if(!fp)return nullptr;
    fseek(fp,0,SEEK_END);
    long n=ftell(fp);rewind(fp);
    uint8_t *buf=n>40 && n<256*1024*1024?(uint8_t*)malloc(n):nullptr;
    if(buf && fread(buf,1,n,fp)!=(size_t)n){free(buf);buf=nullptr;}
    fclose(fp);bytes=buf?n:0;return buf;
}
static bool init(){
    static int status;
    if(status)return status>0;
    status=-1;
    size_t n;
    props=readData("max-ball.ract",n);
    vfx=readData("eg_ball01.mptf",vsize);
    if(!props || !vfx || memcmp(props,"RACT",4) || memcmp(vfx,"MPTF",4) || um32(vfx,12)!=2496)return false;
    size_t off=32;
    for(int k=0;k<2;k++){
        if(!um_rig(balls+k,props+off,n-off) || balls[k].rig->nframes!=(k?524u:828u))return false;
        off+=balls[k].rig->size;
    }
    const char *vs=R"(#version 330 core
        layout(location=0) in vec4 pos;
        layout(location=1) in vec4 shade;
        layout(location=2) in vec2 tc;
        layout(location=3) in vec2 xy;
        layout(location=4) in vec2 zc;
        out vec2 uv; out vec4 lit; out vec4 surface;
        void main() {
            gl_Position=pos; uv=tc; lit=shade; surface=vec4(xy,zc);
        })";
    const char *fs=R"(#version 330 core
        in vec2 uv; in vec4 lit; in vec4 surface; out vec4 result;
        uniform sampler2D albedo; uniform int flatColor;
        void main() {
            if(flatColor==1) {result=lit;return;}
            vec4 texel=texture(albedo,uv);
            if(flatColor!=3 && texel.a<.05)discard;
            result=texel*lit;
            if(flatColor==3) {
                vec3 n=normalize(surface.xyz);
                float s=max(0.,dot(n,normalize(vec3(-.36,.47,.83))));
                float rim=1.-clamp(n.z,0.,1.);
                vec3 core=mix(vec3(.62,.06,.24),vec3(1.,.42,.63),.35+.5*s);
                core+=vec3(.10,.23,.16)*(rim*rim+.6*pow(s,9.));
                result=vec4(mix(result.rgb,core,surface.w),1.);
            }
            if(flatColor==2) {
                vec3 n=normalize(surface.xyz);
                float s=max(0.,dot(n,normalize(vec3(-.36,.47,.83))));
                float edge=pow(1.-clamp(n.z,0.,1.),3.);
                float outline=.12+.28*surface.w;
                result.rgb+=vec3(1.,.94,.94)*(.24*pow(s,94.)+.09*pow(s,8.));
                result.rgb+=edge*outline*mix(vec3(.75,.79,1.),vec3(1.,.32,.57),surface.w);
            }
        })";
    GLuint v=compile(GL_VERTEX_SHADER,vs),f=compile(GL_FRAGMENT_SHADER,fs);
    if(!v||!f)return false;
    basic=glCreateProgram();glAttachShader(basic,v);glAttachShader(basic,f);
    glBindAttribLocation(basic,0,"pos");
    glBindAttribLocation(basic,1,"shade");
    glBindAttribLocation(basic,2,"tc");
    glBindAttribLocation(basic,3,"xy");glBindAttribLocation(basic,4,"zc");
    glBindFragDataLocation(basic,0,"result");
    glLinkProgram(basic);
    glDeleteShader(v);glDeleteShader(f);
    GLint ok=0;glGetProgramiv(basic,GL_LINK_STATUS,&ok);
    if(!ok || !mxp_shader() || !mx_shell_shader())return false;
    glUseProgram(basic);glUniform1i(glGetUniformLocation(basic,"albedo"),0);
    fprintf(stderr,"[XD Max] Loaded Sword ball, shell, two hand tracks and %u VFX frames\n",um32(vfx,12));
    status=1;return true;
}
// Quantized pivot and mean radius in cm. Unopened plates collapse to
// the origin in the source pose and would drag the centre off the palm.
static float mx_extent(const UmActor* a,int sample,float pivot[3]){
    const UmRig *r=a->rig;
    if((unsigned)sample>=r->nframes)return 0.f;
    const int16_t *p=a->poses+6*sample*r->nverts;
    float lo[3]={32768,32768,32768},hi[3]={-32768,-32768,-32768};
    for(unsigned i=0;i<r->nverts;i++,p+=6)if(p[0]||p[1]||p[2]){
        for(int k=0;k<3;k++){lo[k]=fminf(lo[k],p[k]);hi[k]=fmaxf(hi[k],p[k]);}
    }
    float span=0;
    for(int k=0;k<3;k++){pivot[k]=.5f*(lo[k]+hi[k]);span+=hi[k]-lo[k];}
    return span*r->unit/6.f;
}
static void mx_prop(const UmScene* s,const UmActor* a,int sample,const UmActor* shell,int phase){
    const UmRig *r=a->rig;
    if((unsigned)sample>=r->nframes)return;
    const bool plain=grade && r->nframes==524;
    glUseProgram(basic);glUniform1i(glGetUniformLocation(basic,"flatColor"),shell?3:plain?2:0);
    glActiveTexture(GL_TEXTURE0);glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);
    glDisable(GL_BLEND);glDisable(GL_CULL_FACE);glDepthMask(GL_TRUE);
    const int16_t *pose=a->poses+6*sample*r->nverts;
    // Tighten the palm contact on the two smaller XD hands while retaining
    // the exact animated socket. The original radius is back before unfolding.
    const int tick=sample%262;
    const float hold=plain ? fminf(1.f,(261-tick)/30.f) : 0.f;
    const float grip=(.06f+.025f*fminf(1.f,fmaxf(0.f,(tick-82.f)/24.f)))*hold*hold*(3.f-2.f*hold);
    float pivot[3]={},offset[3]={},scale=1.f;
    if(grip>0.f || shell){
        const float radius=mx_extent(a,sample,pivot);
        if(shell){
            // Keep the held sphere inside the moving plates for their
            // opening beat. Both layers share depth with the fingers.
            float here[3];
            const float outer=mx_extent(shell,phase,here);
            if(!(outer>0.f && radius>0.f))return;
            scale=.955f*outer/radius;
            for(int k=0;k<3;k++)offset[k]=shell->rig->unit*here[k]-r->unit*scale*pivot[k];
        }
    }
    UmVertex *tri=(UmVertex*)calloc(r->nidx,sizeof(UmVertex));
    if(!tri)return;
    for(unsigned j=0;j<r->nidx;j++){
        unsigned i=a->idx[j];
        const int16_t *p=pose+6*i;
        const uint8_t *attr=a->uv+12*i;
        float eye[3];
        for(int k=0;k<3;k++){
            const float* m=s->view[k];
            const float pos=m[0]*p[0]+m[1]*p[1]+m[2]*p[2];
            const float center=m[0]*pivot[0]+m[1]*pivot[1]+m[2]*pivot[2];
            eye[k]=m[3]+r->unit*(scale*pos+grip*(pos-center));
            if(shell)eye[k]+=m[0]*offset[0]+m[1]*offset[1]+m[2]*offset[2];
            if(plain)tri[j].uv[k+2]=(m[0]*p[3]+m[1]*p[4]+m[2]*p[5])/32767.f;
        }
        if(shell)tri[j].uv[5]=fminf(1.f,(phase%414-180.f)/3.f);
        else if(plain)tri[j].uv[5]=fminf(1.f,fmaxf(0.f,(tick-100.f)/100.f));
        um_clip(tri[j].clip,eye);
        memcpy(tri[j].uv,attr,8);
        float l=(.83f+.25f*(p[4]*.8f-p[3]*.45f+p[5]*.37f)/32767.f)*attr[8]/255.f;
        tri[j].color[0]=tri[j].color[1]=tri[j].color[2]=l;tri[j].color[3]=1.f;
    }
    for(unsigned j=0;j<r->nparts;j++){
        const uint32_t* part=a->parts+4*j;
        glBindTexture(GL_TEXTURE_2D,a->tex[part[2]]);um_submit(tri+part[0],part[1]);
    }
    free(tri);
}
static void mx_plain(const UmScene* s,const UmActor* a,int sample){
    mx_prop(s,a,sample,nullptr,0);
}
static void flash(const float* color,float depth=0.f){
    if(!(color[3]>.001f))return;
    UmVertex tri[3]={};
    for(int i=0;i<3;i++){
        tri[i].clip[0]=i==1?3:-1;tri[i].clip[1]=i==2?3:-1;tri[i].clip[3]=1;
        if(depth>0.f)tri[i].clip[2]=2.f*vp[5]-1.f+2.f*(vp[5]-vp[4])*(proj[6]/(cm*depth)-proj[5]);
        memcpy(tri[i].color,color,16);
    }
    glUseProgram(basic);glUniform1i(glGetUniformLocation(basic,"flatColor"),1);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D,balls[1].tex[0]); glDepthMask(GL_FALSE);
    if(depth>0.f){glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);}
    else glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);glEnable(GL_BLEND);glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ZERO,GL_ONE);
    um_submit(tri,3);
}
/* Camera channel 333 is a background key. Put a stepped veil behind XD's
   opaque actors, then render the storm and props into the same depth range. */
static void mx_background(const UmScene& scene,const float* back,bool trainer){
    if(!grade || back[3]<=.001f || colo_backdrop_on())return; /* (now the whole stage is darkened: host/xd/backdrop.inc) */
    const float size=trainer?150.f:2290.f;
    const float* z=scene.view[2];
    const float range=fmaxf(size*.2f,-z[3]+fmaxf(0.f,-size*z[1]));
    const float alpha=1.f-powf(1.f-fminf(1.f,back[3])*(trainer?.74f:.64f),.25f);
    const float color[]={.035f+.79f*back[0],.018f+.73f*back[1],.082f+.85f*back[2],alpha};
    for(int i=0;i<4;i++)flash(color,range+size*(.23f+.19f*i*i));
}
}
// Once, soon after the start (host/xd_throw.inc, xd_max_run_fifo): the files,
// the textures and the three programs. Left to the first draw, they stop the
// picture in which the first giant is called.
extern "C" void xd_max_ahead_impl(void){
    gx::flushBatch();gx::glcInvalidate();
    init();
    glBindVertexArray(0);glActiveTexture(GL_TEXTURE0);
    gx::glcInvalidate();
}
// part: 0 all of it, 1 only the whirl (over the finished arena, before the
// Pokemon), 2 all but the whirl.
extern "C" int xd_max_draw_impl(const float* view,float unit,int t,int which,const float* back,const float* fade,const float* lens,const float* ball,int part){
    if(unit<=0 || t<0 || t>=1036 || (unsigned)which>1)return 0;
    gx::flushBatch();
    // The particle pass can follow a texture projection. Use the same
    // perspective and depth range as XD's active character camera.
    GXGetViewportv(vp);
    const float nearZ=lens[2],farZ=lens[3];
    if(!(lens[0]>1 && lens[0]<175 && lens[1]>.1f && farZ>nearZ && nearZ>0))return 0;
    proj[3]=1.f/tanf(lens[0]*.00872664626f);
    proj[1]=proj[3]/(lens[1]*GXPC_GetWidescreen());
    proj[5]=-nearZ/(farZ-nearZ);proj[6]=proj[5]*farZ;
    gx::glcInvalidate();
    if(!init()){gx::glcInvalidate();return 0;}
    cm=unit;grade=xdmax_polish()!=0;
    int w,h;gx::rendererEfbSize(&w,&h);
    int hview=(int)roundf(h*480.f/528.f);
    glViewport(0,0,w,hview);
    glDisable(GL_SCISSOR_TEST);glDisable(GL_CULL_FACE);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_FALSE);
    UmScene scene={};memcpy(scene.view,view,sizeof scene.view);
    if(getenv("XD_THROW_LOG") && (t<2 || t%100==0))fprintf(stderr,"[XD Max] draw t%d side %d projection %.2f %.2f %.6f %.6f vp %.1f %.1f eye %.1f %.1f %.1f\n",t,which,proj[1],proj[3],proj[5],proj[6],vp[4],vp[5],view[3],view[7],view[11]);
    int f=which*1248+t;
    if(part!=1)mx_background(scene,back,t<450);
    if(t>=450 && part!=2){
        // Keep the storm above the crown even at the lowest camera angle.
        // This arena has a low ceiling compared to the Sword stadium.
        UmScene sky=scene;
        for(int i=0;i<3;i++)sky.view[i][3]+=1140.f*scene.view[i][1];
        skyOver=part==1;
        roofOver=0.f;
        if(skyOver && lens[4]>0.f){
            float eye=0.f;
            for(int i=0;i<3;i++)eye-=scene.view[i][1]*scene.view[i][3];
            roofOver=fmaxf(0.f,lens[4]-eye-1.5f/cm);
        }
        rb_max_storm(vfx,vsize,f,sky.view);
        skyOver=false;
    }
    if(part!=1){
    // (while a trainer has it, the ball and what glows around it are drawn where the trainer's own palm is)
    if(t<450)for(int i=0;i<3;i++)scene.view[i][3]+=view[i*4]*ball[0]+view[i*4+1]*ball[1]+view[i*4+2]*ball[2];
    if(t<=261)mx_plain(&scene,balls+1,t+262*which);
    if(grade && t>261 && t<278)mx_prop(&scene,balls+1,261+262*which,balls,t-81+414*which);
    if(t>=261 && t<=494){
        if(t>=450)for(int i=0;i<3;i++)scene.view[i][3]-=200*view[i*4+1]+2500*view[i*4+2];
        mx_shell_draw(&scene,balls,t-81+414*which,t);
        if(t>=450)memcpy(scene.view,view,sizeof scene.view);
    }
    rb_max_particles(vfx,vsize,f,scene.view);
    if(grade && t>=900 && t<1000 && fade[0]>.5f){
        // Keep some silhouette through the white crest.
        const float light[]={1.f,.93f,.97f,.71f*fade[3]};
        flash(light);
    } else flash(fade);
    }
    glDepthMask(GL_TRUE);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glBindVertexArray(0);glActiveTexture(GL_TEXTURE0);
    gx::glcInvalidate();
    return 1;
}
