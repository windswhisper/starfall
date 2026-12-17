#include "BuildingTransform.h"
#include "BuildingSpawn.h"
#include "UnitHealth.h"
#include <BuildingClass.h>
#include <HouseClass.h>
#include <FootClass.h>
#include <WeaponTypeClass.h>
#include <WarheadTypeClass.h>
#include <MapClass.h>
#include <algorithm>
#include <vector>

namespace BuildingTransform {
namespace {
using Cells=std::vector<std::pair<short,short>>;
Cells foundation(const BuildingTypeClass* type,bool bib) {
    Cells result;
    if(auto cells=type->GetFoundationData(bib))
        for(;*cells!=CellStruct{0x7FFF,0x7FFF};++cells) result.emplace_back(cells->X,cells->Y);
    std::sort(result.begin(),result.end());
    result.erase(std::unique(result.begin(),result.end()),result.end());
    return result;
}
}
bool sameFoundation(const BuildingTypeClass* from,const BuildingTypeClass* to) {
    if(!from || !to) return false;
    // Vanilla YR ignores GetFoundationData's IncludeBib argument. Explicitly
    // match bib bounds too; extensions may additionally return distinct cells.
    if(from->Bib!=to->Bib || (from->Bib &&
       (from->GetFoundationWidth()!=to->GetFoundationWidth() ||
        from->GetFoundationHeight(true)!=to->GetFoundationHeight(true)))) return false;
    // Compare the actual occupied cells and the bib separately. Matching only
    // dimensions would incorrectly accept rotated / hollow custom foundations.
    for(bool bib:{false,true}) {
        const auto a=foundation(from,bib),b=foundation(to,bib);
        if(a.empty() || a!=b) return false;
    }
    return true;
}
namespace {
// B48 TechnoExt detects a type change on its next OnEarlyUpdate. BuildingExt
// only binds its type in the constructor and serializes the cached pointer.
struct CacheChange {
    void** slot=nullptr;
    void* next=nullptr;
};
bool supportedPhobos(const BYTE* base) {
    const auto dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto nt=reinterpret_cast<const IMAGE_NT_HEADERS*>(base+dos->e_lfanew);
    if(nt->FileHeader.TimeDateStamp!=0x68BF1EFA || nt->OptionalHeader.SizeOfImage!=0x14F000) return false;
    const auto& debug=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
    const auto entries=reinterpret_cast<const IMAGE_DEBUG_DIRECTORY*>(base+debug.VirtualAddress);
    constexpr BYTE signature[]={0x52,0x53,0x44,0x53,0x05,0xba,0x6e,0xa1,0x59,0x28,0xd4,0x45,
        0xad,0x3c,0x1e,0x38,0x34,0xec,0x4c,0xd4,9,0,0,0};
    for(size_t i=0;i<debug.Size/sizeof(*entries);++i)
        if(entries[i].Type==IMAGE_DEBUG_TYPE_CODEVIEW && entries[i].SizeOfData>=sizeof(signature) &&
           entries[i].AddressOfRawData && entries[i].AddressOfRawData<=nt->OptionalHeader.SizeOfImage-sizeof(signature) &&
           !memcmp(base+entries[i].AddressOfRawData,signature,sizeof(signature))) return true;
    return false;
}
bool prepareCache(BuildingClass* b,BuildingTypeClass* to,CacheChange& cache) {
    auto base=reinterpret_cast<const BYTE*>(GetModuleHandleW(L"Phobos.dll"));
    if(!base) return true;
    static const bool supported=supportedPhobos(base);
    if(!supported) return false;
    // Extension<T>: vtable, owner, initialization state, then derived data.
    auto extension=[](void* object,size_t offset) {
        return *reinterpret_cast<void***>(static_cast<BYTE*>(object)+offset);
    };
    auto building=extension(b,0x6FC),from=extension(b->Type,0x18),next=extension(to,0x18);
    if(!building || !from || !next || building[1]!=b || from[1]!=b->Type || next[1]!=to ||
       building[3]!=from || building[4]!=extension(b,0x34C)) return false;
    cache={building+3,next};
    return true;
}
bool simpleType(const BuildingTypeClass* t) {
    // A different native controller cannot be created just by changing Type.
    for(int i=0;i<TechnoTypeClass::MaxWeapons;++i)
        for(auto weapon:{t->Weapon[i].WeaponType,t->EliteWeapon[i].WeaponType})
            if(weapon && weapon->Warhead && (weapon->Warhead->MindControl ||
               weapon->Warhead->Temporal || weapon->Warhead->Parasite)) return false;
    return t->Factory==AbstractType::None && !t->HasSuperWeapon() && !t->Spawns && !t->Enslaves &&
        !t->ConstructionYard && !t->FactoryPlant && !t->Refinery && !t->WeaponsFactory &&
        !t->Grinding && !t->Cloning && !t->Hospital && !t->Armory && !t->UnitRepair && !t->DockUnload &&
        !t->Gate && !t->LaserFence && !t->LaserFencePost && !t->FirestormWall && !t->BridgeRepairHut &&
        !t->SensorArray && !t->GapGenerator && !t->CloakGenerator && !t->Radar && !t->SpySat &&
        !t->OrePurifier && !t->SecretLab && !t->LightIntensity && !t->HasSpotlight && !t->Helipad;
}
bool compatible(BuildingClass* b,BuildingTypeClass* to,bool bySize) {
    const auto from=b->Type;
    if(!simpleType(from) || !simpleType(to) || from->SpeedType!=to->SpeedType || from->Naval!=to->Naval ||
       from->Bunker!=to->Bunker || from->Turret!=to->Turret || from->IsGattling!=to->IsGattling ||
       from->NumberImpassableRows!=to->NumberImpassableRows || from->NumberOfDocks!=to->NumberOfDocks || from->IsBaseDefense!=to->IsBaseDefense ||
       from->Powered!=to->Powered || from->CanBeOccupied!=to->CanBeOccupied ||
       from->InfantryAbsorb!=to->InfantryAbsorb || from->UnitAbsorb!=to->UnitAbsorb) return false;
    if(b->Occupants.Count && (!to->CanBeOccupied || b->Occupants.Count>to->MaxNumberOccupants)) return false;
    if(auto tank=b->BunkerLinkedItem) {
        if(!to->Bunker || b->TankBunkerState!=TankBunkerState::Bunkered || tank->BunkerLinkedItem!=b ||
           (to->SizeLimit>0 && tank->GetTechnoType()->Size>to->SizeLimit)) return false;
        for(int i=0;i<b->RadioLinks.Capacity;++i)
            if(auto link=b->GetNthLink(i);link && link!=tank) return false;
    } else if(b->HasAnyLink() || (from->Bunker && b->TankBunkerState!=TankBunkerState::Idle)) return false;
    if(b->Passengers.NumPassengers || b->Passengers.FirstPassenger) {
        const auto used=bySize?b->Passengers.GetTotalSize():b->Passengers.NumPassengers;
        if(used>to->Passengers) return false;
        int left=b->Passengers.NumPassengers;
        for(auto p=b->Passengers.FirstPassenger;p;p=static_cast<FootClass*>(p->NextObject))
            if(--left<0 || !p->Absorbed || p->Transporter!=b || p->GetTechnoType()->Size>to->SizeLimit ||
               !(p->WhatAmI()==AbstractType::Infantry?to->InfantryAbsorb:to->UnitAbsorb)) return false;
        if(left) return false;
    }
    return true;
}
enum class Method { Reject, InPlace, Rebuild };
Method choose(BuildingClass* b,BuildingTypeClass* to,bool bySize,CacheChange& cache) {
    if(!b || !b->IsAlive || b->Health<=0 || !b->IsOnMap || b->InLimbo || !b->Owner ||
       b->Owner->Defeated || b->Owner->IsObserver() || !BuildingSpawn::supported(b->Type) ||
       !BuildingSpawn::supported(to) || b->Type==to || b->Type->Strength<=0 || to->Strength<=0 ||
       !sameFoundation(b->Type,to)) return Method::Reject;
    if(b->Factory || b->SpawnManager || b->SlaveManager || b->CaptureManager ||
       b->IsMindControlled() || b->MindControlledByHouse || b->TemporalTargetingMe ||
       b->TemporalImUsing || b->Airstrike || b->DrainingMe || b->DrainTarget || b->AttachedTag ||
       b->C4Applied || b->Overpowerers.Count || b->BeingWarpedOut || b->WarpingOut ||
       b->IsImmobilized || b->IsBeingManipulated || b->CurrentMission==Mission::Construction ||
       b->CurrentMission==Mission::Selling) return Method::Reject;
    for(auto upgrade:b->Upgrades) if(upgrade) return Method::Reject;
    if(compatible(b,to,bySize) && prepareCache(b,to,cache)) return Method::InPlace;
    if(b->Passengers.NumPassengers || b->Passengers.FirstPassenger || b->Occupants.Count ||
       b->HasAnyLink() || b->BunkerLinkedItem) return Method::Reject;
    return Method::Rebuild;
}
}
bool eligible(BuildingClass* b,BuildingTypeClass* to,bool bySize) {
    CacheChange cache;
    return choose(b,to,bySize,cache)!=Method::Reject;
}
BuildingClass* convert(BuildingClass* old,BuildingTypeClass* to,bool bySize,Rebind rebind) {
    CacheChange cache;
    const auto method=choose(old,to,bySize,cache);
    if(method==Method::Reject) return nullptr;
    auto owner=old->Owner;
    const auto location=old->Location;
    auto anchor=old->GetMapCoords();
    const auto hp=UnitHealth::read(old);
    const int maximum=static_cast<int>(std::clamp<int64_t>(int64_t(to->Strength)+hp.maximum-old->Type->Strength,1,INT_MAX));
    const int health=static_cast<int>(std::clamp<int64_t>((int64_t(hp.current)*maximum+hp.maximum/2)/hp.maximum,1,maximum));
    auto setHealth=[&](BuildingClass* current) {
        if(maximum==to->Strength) {
            UnitHealth::pools.erase(current->UniqueID);
            current->Health=current->EstimatedHealth=health;
        } else {
            auto& pool=UnitHealth::pools[current->UniqueID];
            pool.base=to->Strength;pool.maximum=maximum;pool.set(current,health);
        }
    };
    if(method==Method::InPlace) {
        if(to->CanBeOccupied && to->MaxNumberOccupants>old->Occupants.Capacity &&
           !old->Occupants.Reserve(to->MaxNumberOccupants)) return nullptr;
        auto from=old->Type;
        owner->RegisterLoss(old,false);
        owner->RemoveTracking(old);
        old->Type=to;
        if(cache.slot) *cache.slot=cache.next;
        old->Ammo=to->Ammo<0?-1:old->Ammo<0?to->Ammo:std::min(old->Ammo,to->Ammo);
        old->PrimaryFacing.SetROT(to->ROT);
        old->Cloakable=old->Cloakable || to->Cloakable;
        setHealth(old);
        owner->AddTracking(old);
        owner->RegisterGain(old,false);
        if(memcmp(from->BuildingAnim,to->BuildingAnim,sizeof(to->BuildingAnim))) {
            for(int i=0;i<21;i++) if(old->Anims[i]) old->DestroyNthAnim(static_cast<BuildingAnimSlot>(i));
            old->BeginMode(static_cast<BStateType>(old->BState));
            old->UpdateAnimations();
        }
        if(rebind) rebind(old,old);
        owner->RecheckPower=true;
        owner->RecheckTechTree=true;
        old->MarkForRedraw();
        return old;
    }
    const bool selected=old->IsSelected;
    const auto mission=old->CurrentMission,suspended=old->SuspendedMission,queued=old->QueuedMission;
    const int status=old->MissionStatus,start=old->CurrentMissionStartTime,elapsed=old->MissionAccumulateTime;
    const int bstate=old->BState,queuedBstate=old->QueueBState;
    const auto updateTimer=old->UpdateTimer;
    const bool ready=old->IsReadyToCommence;
    auto current=static_cast<BuildingClass*>(to->CreateObject(owner));
    if(!current) return nullptr;
    auto& index=AbstractClass::TargetIndex;
    const int oldKey=old->Fetch_ID(),newKey=current->Fetch_ID();
    if(oldKey!=static_cast<int>(old->UniqueID) || newKey!=static_cast<int>(current->UniqueID) ||
       !index.IsPresent(oldKey) || !index.IsPresent(newKey)) {
        current->UnInit();return nullptr;
    }
    current->QueueMission(Mission::Construction,false);
    current->NextMission();
    if(!old->Limbo()) {current->UnInit();return nullptr;}
    // The old building still exists until placement succeeds, allowing rollback.
    if(!to->CanPlaceHere(&anchor,owner) || !current->Unlimbo(location,DirType::North)) {
        current->UnInit();
        if(!old->Unlimbo(location,DirType::North))
            OutputDebugStringA("Starfall: building conversion rollback could not restore placement\n");
        else {
            // Unlimbo starts construction even for an already completed object.
            // Restore its activity without Place(), which would grant free units
            // and other construction rewards a second time.
            old->BeginMode(static_cast<BStateType>(bstate));
            old->CurrentMission=mission;old->SuspendedMission=suspended;old->QueuedMission=queued;
            old->MissionStatus=status;old->CurrentMissionStartTime=start;old->MissionAccumulateTime=elapsed;
            old->UpdateTimer=updateTimer;old->QueueBState=queuedBstate;old->IsReadyToCommence=ready;
        }
        if(selected) old->Select();
        return nullptr;
    }
    current->Veterancy=old->Veterancy;
    current->CurrentRanking=old->CurrentRanking;
    current->FirepowerMultiplier=old->FirepowerMultiplier;
    current->ArmorMultiplier=old->ArmorMultiplier;
    current->Ammo=to->Ammo<0?-1:old->Ammo<0?to->Ammo:std::min(old->Ammo,to->Ammo);
    current->ReloadTimer=old->ReloadTimer;
    current->RearmTimer=old->RearmTimer;
    current->IronCurtainTimer=old->IronCurtainTimer;
    current->IronTintTimer=old->IronTintTimer;
    current->IronTintStage=old->IronTintStage;
    current->ForceShielded=old->ForceShielded;
    current->Cloakable=old->Cloakable || current->Cloakable;
    current->CloakState=old->CloakState;
    current->CloakProgress=old->CloakProgress;
    current->CloakDelayTimer=old->CloakDelayTimer;
    current->Berzerk=old->Berzerk;
    current->BerzerkDurationLeft=old->BerzerkDurationLeft;
    current->EMPLockRemaining=old->EMPLockRemaining;
    current->Deactivated=old->Deactivated;
    current->Group=old->Group;
    current->HasBeenCaptured=old->HasBeenCaptured;
    current->HasEngineer=old->HasEngineer;
    current->ShouldRebuild=old->ShouldRebuild;
    current->AI_Sellable=old->AI_Sellable;
    current->BeginMode(BStateType::Idle);
    current->QueueMission(Mission::Guard,false);
    current->NextMission();
    current->Place(false);
    // Preserve the public object identity, leaving the allocation counter alone.
    // No engine calls occur between these assignments. The retiring object now
    // owns the fresh, unused ID, so its cleanup cannot erase persistent state.
    // Entries hold native interface pointers; swap their values rather than
    // constructing a pointer with an assumed multiple-inheritance offset.
    std::swap(index.FetchIndex(oldKey),index.FetchIndex(newKey));
    std::swap(old->UniqueID,current->UniqueID);
    setHealth(current);
    if(rebind) rebind(old,current);
    old->UnInit();
    owner->RecheckPower=true;
    owner->RecheckTechTree=true;
    current->MarkForRedraw();
    if(selected) current->Select();
    return current;
}
}
