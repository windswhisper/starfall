#pragma once
#include "ExtendedSprites.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>

namespace ArtSp::ExtendedSprites::AnimatedPng {
using Bytes=std::vector<unsigned char>;
enum class Result { Still, Animation, Invalid };

inline uint32_t read32(const unsigned char* p) {
    return (uint32_t(p[0])<<24)|(uint32_t(p[1])<<16)|(uint32_t(p[2])<<8)|p[3];
}
inline void write32(unsigned char* p,uint32_t n) {
    for(int i=3;i>=0;--i,n>>=8) p[i]=static_cast<unsigned char>(n);
}
inline uint32_t crc(const unsigned char* p,size_t n) {
    static constexpr auto table=[] {
        std::array<uint32_t,256> values{};
        for(uint32_t i=0;i<256;++i) {
            uint32_t v=i;
            for(int b=0;b<8;++b) v=(v>>1)^((v&1)?0xedb88320u:0u);
            values[i]=v;
        }
        return values;
    }();
    uint32_t v=0xffffffffu;
    while(n--) v=table[(v^*p++)&255]^(v>>8);
    return ~v;
}

// GDI+ decodes the compressed rectangle of each frame. Rebuild only the PNG
// envelope, sharing the original color type, palette and transparency.
struct Frame {
    uint32_t w=0,h=0,x=0,y=0;
    unsigned dispose=0,blend=0;
    bool usesDefault=false;
    Bytes compressed,pixels;
    bool begin(const unsigned char* p,uint32_t width,uint32_t height,bool firstImage) {
        w=read32(p+4); h=read32(p+8); x=read32(p+12); y=read32(p+16);
        dispose=p[24];blend=p[25];usesDefault=firstImage;
        compressed.clear();
        return w && h && w<=width && h<=height && x<=width-w && y<=height-h &&
            dispose<=2 && blend<=1 && (!firstImage || (w==width && h==height));
    }
    bool unpack(Bytes& file,size_t prefix) {
        if(compressed.empty()) return false;
        file.resize(prefix+compressed.size()+24);
        write32(file.data()+16,w);write32(file.data()+20,h);
        write32(file.data()+29,crc(file.data()+12,17));
        auto chunk=file.data()+prefix;
        write32(chunk,uint32_t(compressed.size()));
        memcpy(chunk+4,"IDAT",4);
        memcpy(chunk+8,compressed.data(),compressed.size());
        write32(chunk+8+compressed.size(),crc(chunk+4,compressed.size()+4));
        static constexpr unsigned char end[]={0,0,0,0,'I','E','N','D',174,66,96,130};
        memcpy(chunk+12+compressed.size(),end,sizeof(end));
        int fw=0,fh=0;
        return png(file,fw,fh,pixels) && fw==int(w) && fh==int(h);
    }
    template<class Output>
    void composite(Bytes& canvas,uint32_t width,Output& out) {
        const size_t pitch=width*4;
        auto dest=canvas.data()+y*pitch+x*4;
        // Both buffers use straight BGRA. Reuse the decoded rectangle for
        // PREVIOUS so restoring a small patch never copies the full canvas.
        for(uint32_t row=0;row<h;++row) {
            auto d=dest+row*pitch;
            auto s=pixels.data()+row*w*4;
            for(uint32_t col=0;col<w;++col,d+=4,s+=4) {
                unsigned char previous[4];
                if(dispose==2) memcpy(previous,d,4);
                if(!blend || s[3]==255 || !d[3]) memcpy(d,s,4);
                else if(s[3]) {
                    const unsigned src=s[3]*255,dst=d[3]*(255-s[3]),a=src+dst;
                    for(int i=0;i<3;++i) d[i]=(s[i]*src+d[i]*dst+a/2)/a;
                    d[3]=(a+127)/255;
                }
                if(dispose==2) memcpy(s,previous,4);
            }
        }
        out.append(canvas.data(),int(pitch));
        if(dispose) for(uint32_t row=0;row<h;++row) {
            if(dispose==1) memset(dest+row*pitch,0,w*4);
            else memcpy(dest+row*pitch,pixels.data()+row*w*4,w*4);
        }
    }
};

template<class Output>
Result decode(const Bytes& data,Output& out,size_t available) {
    constexpr auto bad=Result::Invalid;
    if(data.size()<33 || memcmp(data.data(),"\x89PNG\r\n\x1a\n",8) ||
       read32(data.data()+8)!=13 || memcmp(data.data()+12,"IHDR",4)) return bad;
    const auto width=read32(data.data()+16),height=read32(data.data()+20);
    if(!width || !height || width>4096 || height>4096) return bad;
    uint32_t count=0,sequence=0;
    bool idat=false,haveFrame=false,palette=false,transparency=false;
    Frame frame;
    Bytes canvas,file;
    size_t prefix=33;
    auto finish=[&] {
        if(!frame.unpack(file,prefix)) return false;
        frame.composite(canvas,width,out);
        return true;
    };
    for(size_t pos=33;data.size()-pos>=12;) {
        auto chunk=data.data()+pos;
        const size_t n=read32(chunk);
        if(n>data.size()-pos-12) return bad;
        pos+=12+n;
        const auto p=chunk+8;
        auto is=[&](const char* name){return !memcmp(chunk+4,name,4);};
        if(!count && is("IDAT")) return Result::Still;
        if(read32(p+n)!=crc(chunk+4,n+4)) return bad;
        if(is("acTL")) {
            if(count || n!=8 || read32(data.data()+29)!=crc(data.data()+12,17)) return bad;
            count=read32(p);
            if(!count || count>4096 || !out.start(width,height,count,available)) return bad;
            canvas.resize(width*height*4);
        } else if(is("PLTE") || is("tRNS")) {
            if(idat) return bad;
            if(is("PLTE")) {
                if(palette || transparency || !n || n>768 || n%3) return bad;
                palette=true;
            } else {
                if(transparency || n>256) return bad;
                transparency=true;
            }
            if(file.empty()) file.assign(data.data(),data.data()+33);
            file.insert(file.end(),chunk,p+n+4);
            prefix=file.size();
        } else if(is("fcTL")) {
            if(!count || n!=26 || read32(p)!=sequence++) return bad;
            if(haveFrame && !finish()) return bad;
            if(out.frameCount()>=count || !frame.begin(p,width,height,!idat)) return bad;
            haveFrame=true;
        } else if(is("IDAT")) {
            idat=true;
            if(file.empty()) file.assign(data.data(),data.data()+33);
            // Without a preceding fcTL the default image is a poster only.
            if(haveFrame) {
                if(!frame.usesDefault) return bad;
                frame.compressed.insert(frame.compressed.end(),p,p+n);
            }
        } else if(is("fdAT")) {
            if(!idat || !haveFrame || frame.usesDefault || n<4 || read32(p)!=sequence++) return bad;
            frame.compressed.insert(frame.compressed.end(),p+4,p+n);
        } else if(is("IEND")) {
            if(n || !idat || !haveFrame || !finish() || out.frameCount()!=count) return bad;
            return Result::Animation;
        } else if(!(chunk[4]&32)) return bad;
    }
    return bad;
}
}
