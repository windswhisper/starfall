#pragma once
#include <GeneralDefinitions.h>
#include <memory>

class HouseClass;
class Surface;
class BulletClass;
class WeaponTypeClass;
class CCINIClass;

namespace ArtSp::Tracers {
struct Texture;
struct Style {
    ColorStruct color{255,205,96}, tailColor{210,92,28};
    int length=96, width=2, speed=192;
    bool gradient=false;
    // A zero fade duration keeps the original moving line renderer.
    int duration=0,segment=32,limit=1024,jetLength=0;
    bool house=false,ignoreVertical=false;
    std::shared_ptr<const Texture> texture;
    int frameDelay=1;
    bool tile=false,additive=false;
};

void readRules();
void bindRules(WeaponTypeClass* weapon,CCINIClass* rules);
void clearRules();
void forget(unsigned firer);
// Sample cadence once for the entire shot, including any additional targets.
const Style* select(unsigned firer, WeaponTypeClass* weapon);
const Style* onShot(unsigned firer,WeaponTypeClass* weapon,BulletClass* bullet,const CoordStruct& muzzle,unsigned frame);
void launch(const Style& style, const CoordStruct& from, const CoordStruct& to, unsigned frame,HouseClass* owner=nullptr);
void expire(unsigned frame);
void clearTrails();
void draw(Surface* surface, RectangleStruct viewport, unsigned frame);
}
