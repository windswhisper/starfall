#include "MotionPath.h"
#include <Drawing.h>
#include <HouseClass.h>
#include <MapClass.h>
#include <Surface.h>
#include <TacticalClass.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace ArtSp::Tracers {
namespace {
struct Trail : MotionTrails::Path {
    CoordStruct from, delta;
    double distance;
    unsigned start, frames, sampled=0;
    unsigned lifetime() const {return frames+(style.duration?style.duration-1:0);}
    CoordStruct worldAt(double offset) const {return from+delta*(offset/distance);}
    void drawMotion(Canvas& canvas,unsigned age) {
        // Replay only samples that can still be visible after a skipped render.
        const unsigned first=age+1>unsigned(style.duration)?age+1-style.duration:0;
        if(!primed || sampled<first || sampled>age+1) {
            reset();
            sampled=first;
            move(worldAt(double(first)*style.speed),start+first);
        }
        const unsigned count=std::min(age+1,frames);
        for(;sampled<count;++sampled) {
            const auto frame=start+sampled;
            expire(frame);
            move(worldAt(std::min(distance,(sampled+1.0)*style.speed)),frame);
        }
        draw(canvas,start+age);
    }
};
constexpr size_t maxTrails=512;
std::vector<Trail> trails;

WORD blend(WORD background, const ColorStruct& tail,const ColorStruct& head,double t,double opacity) {
    const auto under=Drawing::Int_To_RGB(background);
    auto channel=[t,opacity](int back,int low,int high) {
        return static_cast<int>(std::lerp(double(back),std::lerp(double(low),double(high),t),opacity));
    };
    return static_cast<WORD>(Drawing::RGB_To_Int(channel(under.R,tail.R,head.R),
        channel(under.G,tail.G,head.G),channel(under.B,tail.B,head.B)));
}
}

void launch(const Style& style,const CoordStruct& from,const CoordStruct& to,unsigned frame,HouseClass* owner) {
    if(from==to || trails.size()>=maxTrails) return;
    auto delta=to-from;
    double distance=std::hypot(double(delta.X),double(delta.Y),double(delta.Z));
    auto& trail=trails.emplace_back();
    trail.style=style;
    if(style.house && owner) trail.style.color=owner->Color;
    trail.from=from;
    trail.delta=delta;
    trail.distance=distance;
    trail.start=frame;
    trail.frames=static_cast<unsigned>(std::ceil(distance/style.speed));
}
void clearTrails() { trails.clear(); }
void expire(unsigned frame) {
    std::erase_if(trails,[frame](const Trail& trail){return frame-trail.start>=trail.lifetime();});
}
Canvas::Canvas(Surface* target,RectangleStruct bounds):surface(target),viewport(bounds) {
    if(!surface || !TacticalClass::Instance || surface->GetBytesPerPixel()!=2) return;
    left=std::max(viewport.X,0);top=std::max(viewport.Y,0);
    right=std::min(viewport.X+viewport.Width,surface->GetWidth());
    bottom=std::min(viewport.Y+viewport.Height,surface->GetHeight());
    auto z=ZBuffer::Instance;
    if(surface!=DSurface::Temp || !z || !z->BufferHead || !z->Surface ||
       z->Width<=0 || z->Height<=0 || z->BufferSize<=0) return;
    depthSize=z->BufferSize/sizeof(WORD);
    if(z->Height>depthSize/z->Width) return;
    auto first=static_cast<const WORD*>(z->GetBuffer(0,0));
    auto base=static_cast<const WORD*>(z->BufferHead);
    if(first<base || first>=base+depthSize) return;
    depth=base;
    depthStart=int(first-base);
    depthTop=z->Bounds.Y;
    depthWidth=z->Width;
    depthHeight=z->Height;
    // Ground itself occupies MaxValue - row - 1. Keep a ground-level
    // trail just above it, then account for projection and height.
    depthBase=z->MaxValue-2;
}
Canvas::~Canvas() { if(pixels) surface->Unlock(); }

void Canvas::line(const Style& style,const CoordStruct& from,const CoordStruct& to,
                  double low,double high,double opacity,bool skipHead) {
    if(left>=right || top>=bottom || opacity<=0) return;
    auto tactical=TacticalClass::Instance;
    const auto offset=Point2D{viewport.X,viewport.Y};
    const auto a=tactical->CoordsToClient(from).first+offset;
    const auto b=tactical->CoordsToClient(to).first+offset;
    const int radius=style.width/2;
    int x0=std::max(left,std::min(a.X,b.X)-radius), x1=std::min(right-1,std::max(a.X,b.X)+radius);
    int y0=std::max(top,std::min(a.Y,b.Y)-radius), y1=std::min(bottom-1,std::max(a.Y,b.Y)+radius);
    if(x0>x1 || y0>y1) return;
    const WORD solidColor=static_cast<WORD>(Drawing::RGB_To_Int(style.color));
    const int dx=b.X-a.X,dy=b.Y-a.Y;
    const bool horizontal=std::abs(dx)>=std::abs(dy);
    const int steps=std::max(std::abs(dx),std::abs(dy));
    CellClass* previous=nullptr;
    bool visible=false,drawn=false;
    for(int i=0;i<=steps-int(skipHead);++i) {
        const double t=steps?double(i)/steps:1.0;
        const int x=a.X+static_cast<int>(std::lround(dx*t)),y=a.Y+static_cast<int>(std::lround(dy*t));
        if(x<x0-radius || x>x1+radius || y<y0-radius || y>y1+radius) continue;
        const auto world=from+(to-from)*t;
        auto cell=MapClass::Instance.TryGetCellAt(world);
        if(cell!=previous) {
            previous=cell;
            visible=cell && !cell->IsShrouded() && !cell->IsFogged();
        }
        if(!visible) continue;
        if(!pixels) {
            pixels=static_cast<BYTE*>(surface->Lock(left,top));
            if(!pixels) return;
            pitch=surface->GetPitch();
        }
        const double level=style.gradient?std::lerp(low,high,t):1.0;
        const int elevation=2*TacticalClass::AdjustForZ(world.Z);
        for(int k=0;k<style.width;++k) {
            int px=x+(horizontal?0:k-radius),py=y+(horizontal?k-radius:0);
            if(px<left || px>=right || py<top || py>=bottom) continue;
            if(style.duration && occluded(px,py,elevation)) continue;
            auto& pixel=reinterpret_cast<WORD*>(pixels+(py-top)*pitch)[px-left];
            pixel=level==1 && opacity==1 ? solidColor :
                blend(pixel,style.tailColor,style.color,level,level*opacity);
            drawn=true;
        }
    }
    if(drawn) tactical->RegisterDirtyArea({x0-viewport.X,y0-viewport.Y,x1-x0+1,y1-y0+1},false);
}
void draw(Surface* surface,RectangleStruct viewport,unsigned frame) {
    if(trails.empty()) return;
    Canvas canvas(surface,viewport);
    for(auto& trail:trails) {
        const unsigned age=frame-trail.start;
        if(age>=trail.lifetime()) continue;
        const auto& style=trail.style;
        if(style.duration) {
            trail.drawMotion(canvas,age);
            continue;
        }
        const double head=std::min(trail.distance,(double(age)+1)*style.speed);
        const double tail=std::max(0.0,head-style.length);
        canvas.line(style,trail.worldAt(tail),trail.worldAt(head));
    }
}
}
