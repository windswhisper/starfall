#pragma once
#include "Tracers.h"
#include <string>
#include <vector>
class ObjectClass;
class TechnoClass;
class TechnoTypeClass;

namespace ArtSp::MotionTrails {
struct Slot {
    Tracers::Style style;
    CoordStruct flh{};
    bool turret=false;
};
using Slots=std::vector<Slot>;
bool parseOffset(const std::string& raw,CoordStruct& at);
bool resolveStyle(const std::string& id,Tracers::Style& out);
void maintain(TechnoClass* unit,const Slots& slots);
void finishPassives();
void readRules();
void bind(TechnoTypeClass* type);
void clear();
void refresh(TechnoClass* unit);
void launch(BulletClass* bullet);
void impact(BulletClass* bullet,const CoordStruct& at);
void forget(ObjectClass* object);
void tick(unsigned frame);
void draw(Surface* surface,RectangleStruct viewport,unsigned frame);
}
