#include "TrailTexture.h"
#include "MotionPath.h"
#include "../../src/ConfigText.h"
#include <Drawing.h>
#include <FileFormats/SHP.h>
#include <MapClass.h>
#include <Surface.h>
#include <TacticalClass.h>
#include <unordered_map>

namespace ArtSp::Tracers {
bool Texture::start(int w,int h,int frames,size_t available) {
    if(w<1 || h<1 || w>4096 || h>4096 || frames<1 || frames>4096) return false;
    const auto size=uint64_t(w)*h*frames*4;
    if(size>available) return false;
    width=w;height=h;
    pixels.reserve(size_t(size));
    return true;
}
void Texture::append(const unsigned char* bgra,int pitch) {
    for(int y=0;y<height;y++,bgra+=pitch) pixels.insert(pixels.end(),bgra,bgra+width*4);
}
namespace {
constexpr size_t memoryLimit=32*1024*1024;
size_t used=0;
std::unordered_map<std::string,std::shared_ptr<const Texture>> images;
using Bytes=std::vector<unsigned char>;

// SHP frames are cropped. Reconstruct the original canvas so animations do
// not change width or jump when a frame's transparent margins change.
bool decodeShp(Texture& out,const Bytes& bytes) {
    if(bytes.size()<sizeof(SHPFile)) return false;
    const auto file=reinterpret_cast<const SHPFile*>(bytes.data());
    if(file->Type || file->Frames<1) return false;
    const size_t header=sizeof(SHPStruct)+sizeof(SHPFrame)*file->Frames;
    if(header>bytes.size() || !out.start(file->Width,file->Height,file->Frames,out.budget)) return false;
    const auto palette=ExtendedSprites::readAsset("anim.pal");
    if(palette.size()!=768) return false;
    const int stride=out.width*4;
    out.pixels.resize(stride*out.height*file->Frames);
    for(int i=0;i<file->Frames;++i) {
        const auto& f=file->GetFrameHeader(i);
        if(!f.Width || !f.Height) continue;
        if(f.Left<0 || f.Top<0 || f.Width<0 || f.Height<0 ||
           f.Left+f.Width>out.width || f.Top+f.Height>out.height ||
           f.Offset<0 || size_t(f.Offset)<header) return false;
        const int format=f.Flags&3;
        size_t pos=f.Offset;
        for(int y=0;y<f.Height;++y) {
            if(pos>bytes.size()) return false;
            size_t end=pos+f.Width;
            if(format>=2) {
                if(bytes.size()-pos<2) return false;
                const int count=bytes[pos]+256*bytes[pos+1];
                if(count<2) return false;
                end=pos+count;
                pos+=2;
            }
            if(end>bytes.size()) return false;
            auto row=out.pixels.data()+((i*out.height+f.Top+y)*stride+4*f.Left);
            int x=0;
            while(pos<end) {
                auto index=bytes[pos++];
                if(!index && format==3) {
                    if(pos==end) return false;
                    x+=bytes[pos++];
                    if(x>f.Width && pos!=end) return false;
                    continue;
                }
                if(x>=f.Width) return false;
                if(index) {
                    for(int c=0;c<3;c++) row[x*4+c]=BYTE(palette[index*3+2-c]<<2);
                    row[x*4+3]=255;
                }
                ++x;
            }
        }
    }
    return true;
}
}
void clearTextures() {images.clear();used=0;}
std::shared_ptr<const Texture> loadTexture(const std::string& name) {
    if(name.empty() || name.size()>=MAX_PATH-5 || name.find_first_of("/\\:")!=std::string::npos) return {};
    auto key=ConfigText::lower(name);
    auto dot=key.rfind('.');
    for(auto ext:{".webp",".png",".shp"}) {
        if(dot!=std::string::npos && key.compare(dot,std::string::npos,ext)) continue;
        auto path=dot==std::string::npos?key+ext:key;
        auto [it,fresh]=images.try_emplace(path);
        if(fresh) {
            const auto data=ExtendedSprites::readAsset(path);
            if(data.empty()) continue;
            auto texture=std::make_shared<Texture>();
            texture->budget=memoryLimit-used;
            if(!(path.ends_with(".shp")?decodeShp(*texture,data):
                ExtendedSprites::decodeTexture(*texture,data,path.ends_with(".webp"))) ||
                texture->pixels.capacity()>texture->budget) {
                ConfigText::configLog("ArtSp: invalid trail texture or texture memory limit exceeded: "+path);
                continue;
            }
            used+=texture->pixels.capacity();
            it->second=std::move(texture);
        }
        if(it->second) return it->second;
    }
    return {};
}

namespace {
struct Vertex {double x,y,t,v;};
Vertex intersect(const Vertex& a,const Vertex& b,int y) {
    const double d=(y-a.y)/(b.y-a.y);
    return {a.x+(b.x-a.x)*d,double(y),a.t+(b.t-a.t)*d,a.v+(b.v-a.v)*d};
}
struct Edge {
    double x,y,nx,ny;
    Vertex side(double t,int sign) const {
        return {x+sign*nx,y+sign*ny,t,sign<0?0.:1.};
    }
};
struct Strip {
    Edge head,tail;
    CoordStruct from,to;
    double offset,length,screenOffset,screenLength,opacity;
};
WORD composite(WORD pixel,const BYTE* src,const Style& style,double level,double opacity) {
    auto dst=Drawing::Int_To_RGB(pixel);
    const int alpha=int(src[3]*opacity*level+0.5);
    const int retain=style.additive?255:255-alpha;
    auto channel=[&](int background,int value,int tail,int head) {
        int tint=style.gradient?int(tail+(head-tail)*level+0.5):head;
        return std::min(255,(background*retain+(value*tint+127)/255*alpha+127)/255);
    };
    return WORD(Drawing::RGB_To_Int(channel(dst.R,src[2],style.tailColor.R,style.color.R),
        channel(dst.G,src[1],style.tailColor.G,style.color.G),
        channel(dst.B,src[0],style.tailColor.B,style.color.B)));
}
}

void Canvas::ribbon(const Style& s,const std::vector<MotionTrails::Leg>& path,double total,unsigned frame) {
    if(left>=right || top>=bottom || total<=0) return;
    const auto& tex=*s.texture;
    const auto image=tex.pixels.data()+((frame/s.frameDelay)%tex.frameCount())*tex.width*tex.height*4;
    const double length=std::min(total,double(s.length)),radius=s.width*0.5;
    const double repeat=double(tex.height)/(s.width*tex.width);
    auto tactical=TacticalClass::Instance;
    auto project=[&](CoordStruct p){return tactical->CoordsToClient(p).first+Point2D{viewport.X,viewport.Y};};
    auto paint=[&](const Strip& strip) {
        const auto& a=strip.head;
        const auto& b=strip.tail;
        const int x0=std::max(left,int(std::floor(std::min(a.x-std::abs(a.nx),b.x-std::abs(b.nx)))));
        const int x1=std::min(right,int(std::ceil(std::max(a.x+std::abs(a.nx),b.x+std::abs(b.nx)))));
        const int y0=std::max(top,int(std::floor(std::min(a.y-std::abs(a.ny),b.y-std::abs(b.ny)))));
        const int y1=std::min(bottom,int(std::ceil(std::max(a.y+std::abs(a.ny),b.y+std::abs(b.ny)))));
        if(x0>=x1 || y0>=y1) return;

        // Share visibility samples across the width of the ribbon.
        constexpr int samples=128;
        bool visible[samples+1];
        const int steps=std::clamp(int(std::ceil(strip.length/32)),1,samples);
        bool any=false;
        CellClass* last=nullptr;
        bool shown=false;
        for(int i=0;i<=steps;i++) {
            auto cell=MapClass::Instance.TryGetCellAt(strip.from+(strip.to-strip.from)*(double(i)/steps));
            if(cell!=last) {
                last=cell;
                shown=cell && !cell->IsShrouded() && !cell->IsFogged();
            }
            visible[i]=shown;any|=shown;
        }
        if(!any) return;
        const int headZ=TacticalClass::AdjustForZ(strip.from.Z);
        const int deltaZ=TacticalClass::AdjustForZ(strip.to.Z)-headZ;
        if(!pixels) {
            pixels=static_cast<BYTE*>(surface->Lock(left,top));
            if(!pixels) return;
            pitch=surface->GetPitch();
        }
        // Half-open scanlines give shared edges a single owner, including
        // diagonal joins where a second additive pass would leave a seam.
        auto triangle=[&](Vertex p,Vertex q,Vertex r) {
            if(p.y>q.y) std::swap(p,q);
            if(q.y>r.y) std::swap(q,r);
            if(p.y>q.y) std::swap(p,q);
            const int end=std::min(y1,int(std::ceil(r.y)));
            for(int y=std::max(y0,int(std::ceil(p.y)));y<end;y++) {
                auto lo=intersect(p,r,y);
                auto hi=y<q.y?intersect(p,q,y):intersect(q,r,y);
                if(lo.x>hi.x) std::swap(lo,hi);
                const int start=std::max(x0,int(std::ceil(lo.x)));
                const int stop=std::min(x1,int(std::ceil(hi.x)));
                if(start>=stop) continue;
                const double dt=(hi.t-lo.t)/(hi.x-lo.x),dv=(hi.v-lo.v)/(hi.x-lo.x);
                double t=lo.t+(start-lo.x)*dt,v=lo.v+(start-lo.x)*dv;
                auto row=reinterpret_cast<WORD*>(pixels+(y-top)*pitch);
                for(int x=start;x<stop;x++,t+=dt,v+=dv) {
                    const double fraction=std::clamp(t,0.,1.);
                    if(!visible[int(fraction*steps+0.5)]) continue;
                    const double distance=strip.offset+fraction*strip.length;
                    double u=distance/length;
                    if(s.tile) {
                        u=(strip.screenOffset+fraction*strip.screenLength)*repeat;
                        u-=std::floor(u);
                    }
                    const int col=tex.width-1-std::clamp(int(u*tex.width),0,tex.width-1);
                    const int line=std::clamp(int(v*tex.height),0,tex.height-1);
                    auto src=image+(line*tex.width+col)*4;
                    if(!src[3] || occluded(x,y,2*headZ+int(2*deltaZ*fraction))) continue;
                    auto& pixel=row[x-left];
                    pixel=composite(pixel,src,s,s.gradient?std::max(0.,1-distance/s.length):1.,strip.opacity);
                }
            }
        };
        triangle(a.side(0,-1),a.side(0,1),b.side(1,-1));
        triangle(b.side(1,-1),a.side(0,1),b.side(1,1));
        tactical->RegisterDirtyArea({x0-viewport.X,y0-viewport.Y,x1-x0,y1-y0},false);
    };
    double offset=0,screen=0;
    Strip prior{};
    for(auto it=path.rbegin();it!=path.rend() && offset<length;++it) {
        const double opacity=1.-double(frame-it->frame)/s.duration;
        if(opacity<=0) break;
        const double span=std::min(length-offset,it->length);
        auto end=span==it->length?it->from:it->to+(it->from-it->to)*(span/it->length);
        const auto a=project(it->to),b=project(end);
        const double dx=b.X-a.X,dy=b.Y-a.Y,dist=std::hypot(dx,dy);
        if(dist>0) {
            const double nx=radius*dy/dist,ny=-radius*dx/dist;
            Strip next{{double(a.X),double(a.Y),nx,ny},{double(b.X),double(b.Y),nx,ny},
                       it->to,end,offset,span,screen,dist,opacity};
            if(prior.screenLength>0) {
                // A shared cross-section keeps UVs continuous through turns.
                // Limit the miter at sharp corners and very short segments.
                const double px=prior.tail.nx,py=prior.tail.ny;
                const double denom=1+(nx*px+ny*py)/(radius*radius);
                if(denom>0.1) {
                    const double jx=(nx+px)/denom,jy=(ny+py)/denom;
                    const double shift=std::abs(jx*ny-jy*nx)/radius;
                    const double maxShift=std::min({radius,dist*0.48,prior.screenLength*0.48});
                    const double factor=shift>maxShift?maxShift/shift:1.;
                    prior.tail.nx=next.head.nx=jx*factor;
                    prior.tail.ny=next.head.ny=jy*factor;
                }
                paint(prior);
            }
            prior=next;
            screen+=dist;
        }
        offset+=span;
    }
    if(prior.screenLength>0) paint(prior);
}
}
