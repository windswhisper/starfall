#pragma once
#include "Tracers.h"
#include <vector>
namespace ArtSp::MotionTrails {struct Leg;}
namespace ArtSp::Tracers {
// Share one surface lock across all visible segments in a pass.
class Canvas {
    Surface* surface;
    RectangleStruct viewport;
    int left=0,top=0,right=0,bottom=0,pitch=0;
    unsigned char* pixels=nullptr;
    // The map scrolls inside a circular depth buffer. Read it without
    // claiming depth for translucent pixels or for other trails.
    const WORD* depth=nullptr;
    int depthTop=0,depthWidth=0,depthHeight=0,depthStart=0,depthSize=0,depthBase=0;
    bool occluded(int x,int y,int elevation) const {
        const int row=y-depthTop;
        if(!depth || unsigned(row)>=unsigned(depthHeight) || unsigned(x)>=unsigned(depthWidth)) return false;
        int at=depthStart+row*depthWidth+x;
        if(at>=depthSize) at-=depthSize;
        return depthBase-row-elevation>=depth[at];
    }
public:
    Canvas(Surface* target,RectangleStruct bounds);
    ~Canvas();
    Canvas(const Canvas&)=delete;
    Canvas& operator=(const Canvas&)=delete;
    void ribbon(const Style& style,const std::vector<MotionTrails::Leg>& path,double total,unsigned frame);
    void line(const Style& style,const CoordStruct& from,const CoordStruct& to,
              double low=0,double high=1,double opacity=1,bool skipHead=false);
};
}
