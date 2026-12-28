/* A small textured rasteriser that draws finished models off-screen, and the reader of their pictures (look3d.py). */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
typedef uint8_t u8; typedef uint16_t u16;
static void c565(u16 c,u8*o){int r=c>>11,g=c>>5&63,b=c&31;o[0]=r<<3|r>>2;o[1]=g<<2|g>>4;o[2]=b<<3|b>>2;o[3]=255;}
static void c5a3(u16 c,u8*o){if(c&0x8000){int r=c>>10&31,g=c>>5&31,b=c&31;o[0]=r<<3|r>>2;o[1]=g<<3|g>>2;o[2]=b<<3|b>>2;o[3]=255;}
 else{int a=c>>12&7;o[0]=(c>>8&15)*17;o[1]=(c>>4&15)*17;o[2]=(c&15)*17;o[3]=a<<5|a<<2|a>>1;}}
static void pal(int f,u16 c,u8*o){if(f==0){o[0]=o[1]=o[2]=c&255;o[3]=c>>8;}else if(f==1)c565(c,o);else c5a3(c,o);}
#define BE(p) ((u16)((p)[0]<<8|(p)[1]))
int decode(int f,int w,int h,const u8*d,long n,int tf,const u8*t,int tn,u8*out){
 int bw=f==0||f==8||f==14?8:f==1||f==2||f==9?8:4,bh=f==0||f==8||f==14?8:4; const u8*p=d,*e=d+n; memset(out,0,(size_t)w*h*4);
 for(int by=0;by<h;by+=bh)for(int bx=0;bx<w;bx+=bw){
  int sz=f==6?64:32; if(p+sz>e)return 0;
  if(f==14){ for(int s=0;s<4;s++){const u8*q=p+s*8;u16 a=BE(q),b=BE(q+2);u8 c[4][4];c565(a,c[0]);c565(b,c[1]);
     for(int k=0;k<3;k++){if(a>b){c[2][k]=(c[0][k]*2+c[1][k])/3;c[3][k]=(c[0][k]+c[1][k]*2)/3;}else{c[2][k]=c[3][k]=(c[0][k]+c[1][k])/2;}}c[2][3]=255;c[3][3]=a>b?255:0;
     for(int y=0;y<4;y++)for(int x=0;x<4;x++){int X=bx+(s&1)*4+x,Y=by+(s>>1)*4+y;if(X<w&&Y<h)memcpy(out+(Y*w+X)*4,c[q[4+y]>>(6-2*x)&3],4);}} }
  else for(int y=0;y<bh;y++)for(int x=0;x<bw;x++){int X=bx+x,Y=by+y;if(X>=w||Y>=h)continue;u8*o=out+(Y*w+X)*4;int i=y*bw+x;
     switch(f){case 0:{int v=p[i/2]>>(i&1?0:4)&15;o[0]=o[1]=o[2]=o[3]=v*17;break;}case 1:o[0]=o[1]=o[2]=o[3]=p[i];break;
      case 2:o[0]=o[1]=o[2]=(p[i]&15)*17;o[3]=(p[i]>>4)*17;break;case 3:o[3]=p[i*2];o[0]=o[1]=o[2]=p[i*2+1];break;
      case 4:c565(BE(p+i*2),o);break;case 5:c5a3(BE(p+i*2),o);break;case 6:o[3]=p[i*2];o[0]=p[i*2+1];o[1]=p[32+i*2];o[2]=p[33+i*2];break;
      case 8:{int v=p[i/2]>>(i&1?0:4)&15;if(v<tn)pal(tf,BE(t+v*2),o);break;}case 9:if(p[i]<tn)pal(tf,BE(t+p[i]*2),o);break;
      case 10:{int v=BE(p+i*2)&0x3fff;if(v<tn)pal(tf,BE(t+v*2),o);break;}default:return 0;}}
  p+=sz;}
 return 1;}
static int wrap(float x,int n,int m){int i=(int)floorf(x*n);if(m==0)return i<0?0:i>=n?n-1:i;if(m==2){i=((i%(2*n))+2*n)%(2*n);return i<n?i:2*n-1-i;}return((i%n)+n)%n;}
/* xyz: screen x, y and depth (nearer smaller); nl: light per vertex 0..1; mode 0 opaque, 1 cut (alpha test), 2 blended with depth, 3 blended without */
void draw(int W,int H,u8*img,float*zb,int nt,const int*tri,const float*xyz,const float*uv,const float*nl,const u8*vis,
          const u8*tex,int tw,int th,int ws,int wt,const float*col,float alpha,int mode,int cull,int texalpha){
 for(int t=0;t<nt;t++){const int*v=tri+t*3;if(!vis[v[0]]||!vis[v[1]]||!vis[v[2]])continue;const float*a=xyz+v[0]*3,*b=xyz+v[1]*3,*c=xyz+v[2]*3;
  float ar=(b[0]-a[0])*(c[1]-a[1])-(c[0]-a[0])*(b[1]-a[1]);if(fabsf(ar)<1e-9f)continue;if(cull&&ar<0)continue;
  int x0=(int)floorf(fminf(a[0],fminf(b[0],c[0]))),x1=(int)ceilf(fmaxf(a[0],fmaxf(b[0],c[0]))),y0=(int)floorf(fminf(a[1],fminf(b[1],c[1]))),y1=(int)ceilf(fmaxf(a[1],fmaxf(b[1],c[1])));
  if(x0<0)x0=0;if(y0<0)y0=0;if(x1>W-1)x1=W-1;if(y1>H-1)y1=H-1;
  for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++){float px=x+.5f,py=y+.5f;
   float w0=((b[0]-px)*(c[1]-py)-(c[0]-px)*(b[1]-py))/ar,w1=((c[0]-px)*(a[1]-py)-(a[0]-px)*(c[1]-py))/ar,w2=1-w0-w1;if(w0<0||w1<0||w2<0)continue;
   float z=a[2]*w0+b[2]*w1+c[2]*w2;int k=y*W+x;if(z>=zb[k])continue;
   float r=col[0],g=col[1],bl=col[2],al=alpha,l=nl[v[0]]*w0+nl[v[1]]*w1+nl[v[2]]*w2;
   if(tex){const float*A=uv+v[0]*2,*B=uv+v[1]*2,*C=uv+v[2]*2;const u8*q=tex+(wrap(A[1]*w0+B[1]*w1+C[1]*w2,th,wt)*tw+wrap(A[0]*w0+B[0]*w1+C[0]*w2,tw,ws))*4;
     r*=q[0]/255.f;g*=q[1]/255.f;bl*=q[2]/255.f;if(texalpha)al*=q[3]/255.f;}
   if(mode==1&&al<.5f)continue;if(al<=.004f)continue;if(mode<2)al=1;
   if(mode>=4){u8*o=img+k*4;float v[3]={r*al*255,g*al*255,bl*al*255};for(int q=0;q<3;q++){float s=o[q]+v[q];o[q]=s>255?255:(u8)s;}if(mode==4)zb[k]=z;continue;}   /* (light added) */
   u8*o=img+k*4;r=fminf(1,r*l);g=fminf(1,g*l);bl=fminf(1,bl*l);
   o[0]=(u8)(255*(r*al)+o[0]*(1-al)+.5f);o[1]=(u8)(255*(g*al)+o[1]*(1-al)+.5f);o[2]=(u8)(255*(bl*al)+o[2]*(1-al)+.5f);o[3]=255;
   if(mode!=3)zb[k]=z;}}}
