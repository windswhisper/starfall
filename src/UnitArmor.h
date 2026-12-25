#pragma once
#include <TechnoClass.h>
#include <TechnoTypeClass.h>
#include <unordered_map>

namespace UnitArmor {
// Derived from active passives. Type data remains shared and untouched.
inline std::unordered_map<DWORD,Armor> overrides;
inline const Armor* find(const ObjectClass* object) {
    if(overrides.empty() || !object) return nullptr;
    const auto it=overrides.find(object->UniqueID);
    return it==overrides.end()?nullptr:&it->second;
}
inline Armor effective(TechnoClass* unit) {
    if(auto value=find(unit)) return *value;
    return unit->GetTechnoType()->Armor;
}
}
