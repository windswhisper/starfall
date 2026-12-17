#pragma once

class BuildingClass;
class BuildingTypeClass;

namespace BuildingTransform {
bool sameFoundation(const BuildingTypeClass* from,const BuildingTypeClass* to);
bool eligible(BuildingClass* building,BuildingTypeClass* to,bool bySize);
// Both arguments are identical when the native building survived.
using Rebind=void(*)(BuildingClass* previous,BuildingClass* current);
BuildingClass* convert(BuildingClass* building,BuildingTypeClass* to,bool bySize,Rebind rebind);
}
