#pragma once
#include "TracerCanvas.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace ArtSp::MotionTrails {
struct Leg {
    CoordStruct from,to;
    double length;
    unsigned frame;
};
struct Path {
    Tracers::Style style;
    CoordStruct last{};
    bool primed=false;
    double total=0;
    std::vector<Leg> path;
    void reset() {primed=false;total=0;path.clear();}
    void expire(unsigned frame) {
        size_t drop=0;
        while(drop<path.size() && (frame-path[drop].frame>=unsigned(style.duration) ||
              total-path[drop].length>=style.length)) total-=path[drop++].length;
        if(drop) path.erase(path.begin(),path.begin()+drop);
        if(path.empty()) total=0;
    }
    void move(CoordStruct at,unsigned frame) {
        const auto& s=style;
        if(!primed) {last=at;primed=true;return;}
        if(last==at) return;
        auto delta=at-last;
        const double dist=std::hypot(double(delta.X),double(delta.Y),double(delta.Z));
        if(dist>s.limit || (s.ignoreVertical && !delta.X && !delta.Y)) {
            reset();last=at;primed=true;return;
        }
        // A short unfinished segment follows its emitter until it is long
        // enough to keep. Never stretch a corner or a reversal into a chord.
        if(!path.empty() && path.back().length<s.segment) {
            auto& leg=path.back();
            auto dir=leg.to-leg.from;
            const double dot=double(dir.X)*delta.X+double(dir.Y)*delta.Y+double(dir.Z)*delta.Z;
            if(dot>0.98*dist*leg.length) {
                total-=leg.length;
                delta=at-leg.from;
                leg.length=std::hypot(double(delta.X),double(delta.Y),double(delta.Z));
                leg.to=last=at;leg.frame=frame;
                total+=leg.length;return;
            }
        }
        path.push_back({last,at,dist,frame});total+=dist;last=at;
    }
    void draw(Tracers::Canvas& canvas,unsigned frame,double limit=0) const {
        const auto& s=style;
        const double maximum=limit>0?limit:s.length;
        if(s.texture) {
            if(!path.empty()) canvas.ribbon(s,path,std::min(total,maximum),frame);
            return;
        }
        double used=0;
        for(auto it=path.rbegin();it!=path.rend() && used<maximum;++it) {
            const double opacity=1.0-double(frame-it->frame)/s.duration;
            if(opacity<=0) break;
            double length=std::min(maximum-used,it->length);
            auto from=length==it->length?it->from:it->to+(it->from-it->to)*(length/it->length);
            canvas.line(s,from,it->to,1-(used+length)/maximum,1-used/maximum,opacity,used>0);
            used+=length;
        }
    }
};
}
