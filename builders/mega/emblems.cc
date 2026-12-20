// Rebuild the two MGFX jewel masks as native 1024-square GX I4. The paths
// follow the supplied jewel UVs in original 256-unit coordinates (omega
// is upside down in the file), so the animation, hue and timing stay intact.
#include <CoreGraphics/CoreGraphics.h>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
#include <cstdint>
#include <algorithm>
#include <fstream>
using Byte = uint8_t;
using Data = std::vector<Byte>;
constexpr int N = 1024;

static Data glyph(bool alpha) {
    constexpr int K = 2;  // 2x extra coverage sampling
    Data hi((N*K)*(N*K));
    auto space=CGColorSpaceCreateDeviceGray();
    auto c=CGBitmapContextCreate(hi.data(), N*K, N*K, 8, N*K, space, kCGImageAlphaNone);
    assert(c);
    CGContextTranslateCTM(c,0,N*K);
    CGContextScaleCTM(c,N*K/256.,-N*K/256.);
    auto start=[&](double x,double y){ CGContextMoveToPoint(c,x,y); };
    auto line=[&](double x,double y){ CGContextAddLineToPoint(c,x,y); };
    auto curve=[&](double x,double y,double u,double v,double w,double h){ CGContextAddCurveToPoint(c,x,y,u,v,w,h); };
    auto arc=[&](double x,double y,double u,double v){ CGContextAddQuadCurveToPoint(c,x,y,u,v); };
    if(alpha){
        start(46,129);
        curve(46,89,78,54.5,118.5,54.5);
        curve(143.3,54.5,162.5,64.3,175.3,83.6);
        curve(180.8,73.6,168.9,74.7,175,61.6);
        line(188.6,37.1);
        curve(196.4,23.1,210.7,30.3,219,39);
        curve(225.5,46,230.1,55.3,219.3,62.7);
        line(203.1,74.6);
        curve(206.4,90,197.7,100.4,187.1,111.1);
        curve(189.7,122,189.7,136,187.1,146.9);
        curve(197.7,157.6,206.4,168,203.1,183.4);
        line(219.3,195.3);
        curve(230.1,202.7,225.5,212,219,219);
        curve(210.7,227.7,196.4,234.9,188.6,220.9);
        line(175,196.4);
        curve(168.9,183.3,180.8,184.4,175.3,174.4);
        curve(162.5,193.7,143.3,203.5,118.5,203.5);
        curve(78,203.5,46,169,46,129);
        CGContextClosePath(c);
        CGContextAddEllipseInRect(c,CGRectMake(72,81,85,96));
    }else{
        start(128,202);
        curve(76.0,202,39.7,153.6,57.4,95.4);
        line(13.1,77.9);
        curve(8.8,77.1,9.4,73.1,13.4,73);
        curve(40.8,72,64.7,63.8,77.2,51.7);
        arc(81,48.1,83.5,53);
        curve(89.3,68.3,102.6,83.9,117.4,89.8);
        curve(121.1,91.2,120.3,94.3,116.8,94.8);
        curve(95.5,97.2,82,112,82,134.5);
        curve(82,158.8,102.5,177.8,128,177.8);
        curve(153.5,177.8,174,158.8,174,134.5);
        curve(174,112,160.5,97.2,139.2,94.8);
        curve(135.7,94.3,134.9,91.2,138.6,89.8);
        curve(150.7,83.9,162.6,68.3,169.5,53);
        arc(171.5,48.1,174.8,51.7);
        curve(187.3,63.8,209.3,72.1,242.6,73);
        curve(246.6,73.1,247.2,77.1,242.9,77.9);
        line(198.6,95.4);
        curve(216.3,153.6,180.0,202,128,202);
        CGContextClosePath(c);
    }
    CGContextSetGrayFillColor(c,1,1);
    CGContextEOFillPath(c);
    CGContextRelease(c);
    CGColorSpaceRelease(space);
    // Small penumbra only outside the cut. GX I4 supplies both intensity
    // and alpha. Encode the root of optical coverage for their product.
    std::vector<float> mask(N*N);
    for(int y=0;y<N*K;++y) for(int x=0;x<N*K;++x)
        mask[y/K*N+x/K]+=hi[y*N*K+x]/(255.f*K*K);
    auto glow=mask,temp=mask;
    constexpr int R=6;
    for(int pass=0;pass<3;pass++){
        for(int y=0;y<N;y++){
            double sum=0;
            for(int x=-R;x<N;x++){
                if(x+R<N)sum+=glow[y*N+x+R];
                if(x-R>0)sum-=glow[y*N+x-R-1];
                if(x>=0)temp[y*N+x]=float(sum/(2*R+1));
            }
        }
        for(int x=0;x<N;x++){
            double sum=0;
            for(int y=-R;y<N;y++){
                if(y+R<N)sum+=temp[(y+R)*N+x];
                if(y-R>0)sum-=temp[(y-R-1)*N+x];
                if(y>=0)glow[y*N+x]=float(sum/(2*R+1));
            }
        }
    }
    Data out(N*N/2);
    for(int y=0;y<N;++y) for(int x=0;x<N;++x){
        int i=y*N+x;
        float energy=mask[i]+(1-mask[i])*.28f*std::max(0.f,glow[i]);
        // Carry sub-level energy through GX's bilinear filtering. Fixed
        // per texel, so the soft penumbra never animates independently.
        uint32_t v=uint32_t(i)*0x9e3779b9u+0x6d2b79f5u;
        v^=v>>16; v*=0x7feb352du; v^=v>>15;
        int nibble=std::min(15,int(15*std::sqrt(energy)+(v&65535)/65536.f));
        int j=((y/8*(N/8)+x/8)*8+y%8)*4+x%8/2;
        out[j]|=nibble<<((x&1)?0:4);
    }
    return out;
}
static uint32_t word(const Data& d,size_t i){
    assert(i+4<=d.size());
    return uint32_t(d[i])<<24|d[i+1]<<16|d[i+2]<<8|d[i+3];
}
static void put(Data& d,size_t i,uint32_t a){
    assert(i+4<=d.size()); d[i]=a>>24;d[i+1]=a>>16;d[i+2]=a>>8;d[i+3]=a;
}
int main(int argc,char** argv){
    assert(argc==3);
    std::ifstream stream(argv[1],std::ios::binary);
    Data src(std::istreambuf_iterator<char>(stream),{});
    assert(word(src,0)==0x4d474658 && word(src,4)==5 && word(src,16)==29);
    unsigned table=word(src,20), pics=word(src,36), first=word(src,table+12);
    Data dst(src.begin(),src.begin()+first);
    for(unsigned i=0;i<word(src,16);++i){
        unsigned entry=table+16*i, w=word(src,entry)>>16,h=word(src,entry)&65535;
        unsigned off=word(src,entry+12);
        assert(word(src,entry+4)==6 && off+w*h*4==(i==28?pics:word(src,entry+28)));
        put(dst,entry+12,dst.size());
        if(i==24 || i==27){
            assert(w==256 && h==256);
            Data tex=glyph(i==24);
            put(dst,entry,N<<16|N);put(dst,entry+4,0);
            dst.insert(dst.end(),tex.begin(),tex.end());
            continue;
        }
        // Repack monochrome data as exact IA4/IA8 where possible to stay
        // within XD's texture arena. The decoded RGBA values are identical.
        bool gray=true,nibble=true;
        Data intensity(w*h),alpha(w*h);
        for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){
            int t=((y/4)*(w/4)+x/4)*64 + ((y%4)*4+x%4)*2;
            Byte a=src[off+t], r=src[off+t+1];
            gray&=r==src[off+t+32] && r==src[off+t+33];
            nibble&=(r%17==0 && a%17==0);
            intensity[y*w+x]=r;alpha[y*w+x]=a;
        }
        if(!gray) dst.insert(dst.end(),src.begin()+off,src.begin()+off+w*h*4);
        else if(nibble){
            put(dst,entry+4,2);
            for(unsigned ty=0;ty<h;ty+=4)for(unsigned tx=0;tx<w;tx+=8)
             for(unsigned y=ty;y<ty+4;++y)for(unsigned x=tx;x<tx+8;++x)
                dst.push_back((alpha[y*w+x]&240)|(intensity[y*w+x]&15));
        }else{
            put(dst,entry+4,3);
            for(unsigned t=0;t<w*h*4;t+=64)
                dst.insert(dst.end(),src.begin()+off+t,src.begin()+off+t+32);
        }
    }
    unsigned delta=dst.size()-pics;
    dst.insert(dst.end(),src.begin()+pics,src.end());
    for(unsigned h:{9,11,12,13,15})put(dst,h*4,word(src,h*4)+delta);
    for(unsigned row:{8,10}){
        for(unsigned i=0;i<word(src,row*4);++i){
            unsigned p=word(src,row*4+4)+16*i+(row==8?12:0);
            put(dst,p+delta,word(src,p)+delta);
        }
    }
    assert(dst.size()<0x1000000 && dst.size()==src.size()+delta);
    assert(word(dst,52)==word(src,52)+delta && word(dst,word(dst,52))==0x4d505443);
    std::ofstream output(argv[2],std::ios::binary);
    output.write((char*)dst.data(),dst.size()); output.close(); assert(output);
    printf("MGFX v5 %zu bytes. GX %u was %u (+%u).\n",dst.size(),pics-first+delta,pics-first,delta);
}
