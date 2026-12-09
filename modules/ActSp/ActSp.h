#pragma once

#include <Windows.h>

struct IStorage;
class TechnoClass;

namespace ActSp {
namespace AirShrapnel { extern bool enabled; }
void reset();
void tick();
void forget(DWORD id);
void stopOrder(TechnoClass* unit,void (*clearWeaponLocks)(TechnoClass*));
bool save(IStorage* storage);
bool load(IStorage* storage);
}
