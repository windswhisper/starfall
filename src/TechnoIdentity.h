#pragma once
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace TechnoIdentity {
// Folded INI identifiers, in order from the direct parent to the root.
inline std::map<std::string,std::vector<std::string>,std::less<>> ancestors;
// Static ResearchAs entries are expanded when research is parsed. Runtime
// types arrive later and must not broaden unrelated combat or Lua filters.
inline std::map<std::string,std::string,std::less<>> registeredResearchAs;
inline bool matches(std::string_view actual,std::string_view required) {
    if(actual==required) return true;
    if(ancestors.empty()) return false;
    auto it=ancestors.find(actual);
    if(it!=ancestors.end()) for(const auto& parent:it->second) if(parent==required) return true;
    return false;
}
inline bool matchesResearch(std::string_view actual,std::string_view required) {
    if(matches(actual,required)) return true;
    if(registeredResearchAs.empty()) return false;
    auto direct=[&](std::string_view id) {
        auto it=registeredResearchAs.find(id);
        return it!=registeredResearchAs.end() && it->second==required;
    };
    if(direct(actual)) return true;
    // A CountsAs child also matches effects aimed at its parent's research alias.
    auto it=ancestors.find(actual);
    if(it!=ancestors.end()) for(const auto& parent:it->second) if(direct(parent)) return true;
    return false;
}
}
