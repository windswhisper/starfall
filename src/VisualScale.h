#pragma once

#include <TechnoClass.h>
#include <map>
class BuildingTypeClass;
class AnimClass;
class BuildingClass;

namespace VisualScale {
    // Only non-default scales. State factors are derived except during a crash or sinking.
    inline std::map<DWORD,double> base;
    inline std::map<DWORD,double> state;
    inline int minimum=25;
    // Non-default launch snapshots. Rendering and detonation read the same value.
    inline std::map<DWORD,int> projectiles;
    inline std::map<DWORD,int> explosions;
    // Attached animation ID -> owning unit ID; its scale is read at draw time.
    inline std::map<DWORD,DWORD> attachedAnims;
    BuildingClass* buildingAnimationOwner(AnimClass* anim);
    int percent(DWORD id);
    void setStateFactor(TechnoClass* unit,double factor);
    int placementPercent(BuildingTypeClass* type);
    void clearSprites();
}
