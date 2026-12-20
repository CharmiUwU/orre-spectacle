// Small, offscreen perspective renderer for the stadium list. One camera per room.
#include <math.h>
#include <stdint.h>
#include <string.h>
typedef struct {float a[9];} Corner; // camera x, y, z, UV, RGBA
typedef struct {
    uint8_t *rgb;
    float *depth;
    int w,h;
    float focal;
    const uint8_t *tex;
    int tw,th,s,t;
} View;

static inline int index_at(int p,int n,int wrapping) {
    if(!wrapping) return p<0?0:(p>=n?n-1:p);
    int edge=wrapping==2?2*n:n;
    p%=edge;
    if(p<0)p+=edge;
    return p>=n?2*n-1-p:p;
}

static void triangle(const View *v,Corner a,Corner b,Corner c) {
    float x[3],y[3];
    Corner p[]={a,b,c};
    for(int i=0;i<3;i++){
        float z=1/p[i].a[2];
        x[i]=v->w*.5f+v->focal*p[i].a[0]*z;
        y[i]=v->h*.5f-v->focal*p[i].a[1]*z;
        p[i].a[2]=z;
        for(int k=3;k<9;k++)p[i].a[k]*=z;
    }
    float area=(y[1]-y[2])*(x[0]-x[2])+(x[2]-x[1])*(y[0]-y[2]);
    if(!isfinite(area)||fabsf(area)<.0001f)return;
    float xmin=fminf(x[0],fminf(x[1],x[2])),xmax=fmaxf(x[0],fmaxf(x[1],x[2]));
    float ymin=fminf(y[0],fminf(y[1],y[2])),ymax=fmaxf(y[0],fmaxf(y[1],y[2]));
    if(xmax<0||ymax<0||xmin>=v->w||ymin>=v->h)return;
    int x0=(int)fmaxf(0,xmin),x1=(int)fminf(v->w-1,xmax);
    int y0=(int)fmaxf(0,ymin),y1=(int)fminf(v->h-1,ymax);
    for(int j=y0;j<=y1;j++) for(int i=x0;i<=x1;i++){
        float dx=i+.5f-x[2],dy=j+.5f-y[2];
        float r=((y[1]-y[2])*dx+(x[2]-x[1])*dy)/area;
        float s=((y[2]-y[0])*dx+(x[0]-x[2])*dy)/area;
        float t=1-r-s;
        if(r<-.00001f||s<-.00001f||t<-.00001f)continue;
        int z=j*v->w+i;
        float a=r*p[0].a[2]+s*p[1].a[2]+t*p[2].a[2];
        if(a<v->depth[z]||a<=0)continue;
        float q[9];
        for(int k=3;k<9;k++)q[k]=(r*p[0].a[k]+s*p[1].a[k]+t*p[2].a[k])/a;
        float u=q[3]*v->tw-.5f, b=q[4]*v->th-.5f;
        if(!(fabsf(u)<1e9f && fabsf(b)<1e9f))continue;
        int l=floorf(u),m=floorf(b);
        u-=l;b-=m;
        int U0=index_at(l,v->tw,v->s),U1=index_at(l+1,v->tw,v->s);
        int V0=index_at(m,v->th,v->t)*v->tw,V1=index_at(m+1,v->th,v->t)*v->tw;
        float pixel[4];
        for(int k=0;k<4;k++){
            const uint8_t *tex=v->tex+k;
            float top=tex[4*(V0+U0)]*(1-u)+tex[4*(V0+U1)]*u;
            float bot=tex[4*(V1+U0)]*(1-u)+tex[4*(V1+U1)]*u;
            pixel[k]=q[k+5]*(top*(1-b)+bot*b);
        }
        if(pixel[3]<55)continue;
        float alpha=fminf(1,pixel[3]/255);
        for(int k=0;k<3;k++){
            uint8_t *out=v->rgb+3*z+k;
            *out=(uint8_t)fminf(255,fmaxf(0,(1-alpha)*(*out)+alpha*pixel[k]+.5f));
        }
        if(pixel[3]>=128)v->depth[z]=a;
    }
}

// Clip to the near plane before perspective division. Large floor and wall polygons
// can cross the eye plane even when their centres are well inside the room.
void draw(uint8_t *rgb,float *depth,int w,int h,float focal,const Corner *src,int n,
          const uint8_t *tex,int tw,int th,int s,int t){
    const View view={rgb,depth,w,h,focal,tex,tw,th,s,t};
    const float near=0.35f;
    for(int i=0;i<n;i++,src+=3){
        Corner poly[4]; int count=0;
        for(int j=0;j<3;j++){
            Corner a=src[j],b=src[(j+1)%3];
            if(a.a[2]>=near)poly[count++]=a;
            if((a.a[2]>=near)!=(b.a[2]>=near)){
                float f=(near-a.a[2])/(b.a[2]-a.a[2]);
                Corner c;
                for(int k=0;k<9;k++)c.a[k]=a.a[k]+(b.a[k]-a.a[k])*f;
                c.a[2]=near;
                poly[count++]=c;
            }
        }
        for(int j=2;j<count;j++)triangle(&view,poly[0],poly[j-1],poly[j]);
    }
}
