#pragma once
#include <TechnoClass.h>
#include <map>
#include <string>
#include <vector>

namespace UnitMount {
struct Link {
    unsigned long long installation=0;
    DWORD parentId=0;
    TechnoClass* parent=nullptr;
    FootClass* child=nullptr;
    std::string slot;
    CoordStruct offset{};
    bool turret=false, transportFire=true;
    std::vector<std::string> excluded;
    int trackerIndex=-1;
    DWORD carrierId=0,orderId=0;
    TechnoClass* ordered=nullptr;
    CellStruct groundOrder{-1,-1};
    bool holdWhileMoving=false;
    int interruptedFrame=-1;
    void clearOrder() {
        ordered=nullptr;orderId=0;groundOrder={-1,-1};holdWhileMoving=false;interruptedFrame=-1;
    }
};
inline std::map<DWORD,Link> links;
inline bool mounted(const AbstractClass* unit) {
    return unit && !links.empty() && links.contains(unit->UniqueID);
}
}
