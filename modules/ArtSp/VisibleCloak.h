#pragma once
#include <optional>
#include <set>
#include <GeneralDefinitions.h>
#include <string>
class TechnoTypeClass;

namespace ArtSp::VisibleCloak {
// Runtime grants are rebuilt by the passive state pass.
inline std::set<DWORD> passiveUnits;
void reset();
void readGlobal(const std::string& visible,const std::string& opacity);
void bind(TechnoTypeClass* type,const std::optional<std::string>& visible);
}
