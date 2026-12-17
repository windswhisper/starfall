#pragma once

#include <GeneralStructures.h>
#include <string>
#include <vector>
class TechnoClass;
class HouseClass;
namespace PassiveRules {struct TooltipSegment;}

namespace ArtSp::TipsLabel {
bool format(std::wstring& text,TechnoClass* unit,const std::vector<PassiveRules::TooltipSegment>& parts);
void readRules();
void clear();
void refresh(TechnoClass* unit);
void forget(TechnoClass* unit);
bool project(TechnoClass*,HouseClass*,Point2D&);
void draw(int (*lift)(DWORD)=nullptr);
}
