#include "../../../src/Starfall.cpp"

namespace {
constexpr auto logFile="hex-targeted-upgrades.log";
TechnoClass *disk=nullptr,*erosionTarget=nullptr,*chrono=nullptr,*tank=nullptr;
BuildingClass* tankBunker=nullptr;
DWORD chronoTargetId=0,bunkerId=0,deathDefierId=0;
int erosionStart=0,credits=0,targetCost=0,tankRange=0;

void check(bool ok,const char* message) {
    std::ofstream(logFile,std::ios::app)<<(ok?"PASS ":"FAIL ")<<message<<'\n';
    if(!ok) TerminateProcess(GetCurrentProcess(),2);
}

TechnoClass* place(const char* id,HouseClass* house,short x,short y) {
    const CellStruct site{x,y};
    auto type=TechnoTypeClass::Find(id);
    auto cell=MapClass::Instance.GetCellAt(site);
    check(type && cell,id);
    if(type->WhatAmI()==AbstractType::BuildingType) {
        check(BuildingSpawn::createAt(static_cast<BuildingTypeClass*>(type),house,site),"building placed");
        return cell->GetBuilding();
    }
    auto unit=static_cast<TechnoClass*>(type->CreateObject(house));
    check(unit && unit->Unlimbo(cell->GetCoords(),DirType::North),"unit placed");
    unit->ForceMission(Mission::Sleep);
    return unit;
}

void grant(HouseClass* owner,const char* country,const char* id,Research::Rarity rarity) {
    const auto i=Research::grantNamed(owner->ArrayIndex,country,id);
    check(i>=0 && Research::options[i].rarity==rarity,id);
}

TechnoClass* findUnit(DWORD id) {
    for(auto unit:TechnoClass::Array) if(alive(unit) && unit->UniqueID==id) return unit;
    return nullptr;
}

void hit(TechnoClass* target) {
    int damage=1;
    target->ReceiveDamage(&damage,0,disk->GetWeapon(0)->WeaponType->Warhead,disk,true,false,disk->Owner);
}

void hitDeathDefier(TechnoClass* unit,int damage) {
    unit->ReceiveDamage(&damage,0,WarheadTypeClass::Find("AP"),erosionTarget,false,false,erosionTarget->Owner);
}
}

DEFINE_HOOK(0x55B4EB,SF_TestHexTargetedUpgrades,5) {
    if(GetFileAttributesA("Starfall.test")==INVALID_FILE_ATTRIBUTES) return 0;
    const auto frame=Unsorted::CurrentFrame;
    if(frame==30) {
        Research::ensureReady();
        auto owner=HouseClass::FindByPlayerAt(HouseClass::PlayerAtA);
        auto enemy=HouseClass::FindByPlayerAt(HouseClass::PlayerAtB);
        disk=place("DISK",owner,82,65);
        erosionTarget=place("HTNK",enemy,89,65);
        chrono=place("CLEG",owner,84,89);
        auto target=place("HTNK",enemy,86,89);
        chronoTargetId=target->UniqueID;
        targetCost=target->GetTechnoType()->Cost;
        tankBunker=static_cast<BuildingClass*>(place("NATBNK",owner,73,73));
        tank=place("MTNK",owner,73,76);
        tankRange=tank->GetWeapon(0)->WeaponType->Range;
        tank->SetDestination(tankBunker,true);
        tank->SendCommand(RadioCommand::RequestLink,tankBunker);
        tank->QueueMission(Mission::Enter,true);
        auto bunker=place("NABNKR",owner,73,91);
        bunkerId=bunker->UniqueID;
        UnitHealth::change(bunker,10000);
        check(spawnInside(InfantryTypeClass::Find("E1"),owner,bunker)!=nullptr,"existing bunker has a garrison");

        grant(owner,"YuriCountry","sf_hx_assistedaim",Research::Rarity::Epic);
        grant(owner,"YuriCountry","sf_hx_erosionray",Research::Rarity::Common);
        grant(owner,"Americans","sf_hx_equivalentexchange",Research::Rarity::Rare);
        grant(owner,"Russians","sf_hx_bunkerexpansion",Research::Rarity::Common);
        grant(owner,"Russians","sf_hx_bunkerdefense",Research::Rarity::Epic);
        auto& exchange=skills.at("sf_hx_equivalentexchange_p");
        check(exchange.chance==30,"exchange chance is 30 percent");
        exchange.chance=100;
    } else if(frame==36) {
        hit(erosionTarget);
    } else if(frame==42) {
        hit(erosionTarget);
        erosionStart=UnitHealth::read(erosionTarget).current;
        credits=chrono->Owner->Available_Money();
        auto target=findUnit(chronoTargetId);
        check(target && chrono->TemporalImUsing,"native temporal weapon available");
        chrono->SetTarget(target);
        chrono->TemporalImUsing->Fire(target);
        check(target->TemporalTargetingMe!=nullptr,"native temporal beam starts warping target");
        chrono->TemporalImUsing->WarpRemaining=1;
    } else if(frame==60) {
        check(UnitHealth::read(erosionTarget).current==erosionStart-15,"repeated laser hits do not stack erosion pulses");
        if(GetFileAttributesA("hxerode.shp")!=INVALID_FILE_ATTRIBUTES) {
            auto type=AnimTypeClass::Find("HXERODE");
            int count=0;
            for(auto anim:AnimClass::Array) if(anim && anim->Type==type && anim->OwnerObject==erosionTarget && !anim->TimeToDie) ++count;
            check(type && count==1,"repeated hits leave one erosion animation on the victim");
        }
        auto bunker=abstract_cast<BuildingClass*>(findUnit(bunkerId));
        check(bunker && bunker->Type==BuildingTypeClass::Find("NABNKR") && bunker->Occupants.Count==1,"occupied bunker waits for its garrison to leave");
        bunker->ObjectClickedAction(Action::Self_Deploy,bunker,false);
    } else if(frame==110) {
        check(UnitHealth::read(erosionTarget).current==erosionStart-45,"erosion deals exactly 45 health on an unprotected target");
        if(GetFileAttributesA("hxerode.shp")!=INVALID_FILE_ATTRIBUTES) {
            check(!attachedAnims.contains({erosionTarget->UniqueID,"sf_hx_erosionray_drain"}),"erosion animation ends with the passive");
        }
        check(!findUnit(chronoTargetId) && chrono->Owner->Available_Money()==credits+targetCost,"native temporal erase pays the victim base cost");
        auto expanded=BuildingTypeClass::Find("SF_HX_ExpandedBunker");
        auto bunker=abstract_cast<BuildingClass*>(findUnit(bunkerId));
        check(expanded && expanded->MaxNumberOccupants==8,"expanded bunker type has eight places");
        auto original=BuildingTypeClass::Find("NABNKR");
        check(Research::Detail::productionType(tank->Owner,original)==expanded,"sidebar builds the expanded bunker");
        check(BuildingTransform::sameFoundation(original,expanded),"expanded bunker has matching base art and foundation");
        check(bunker && bunker->Type==expanded,"existing bunker upgraded in place");
        check(bunker->Owner==tank->Owner,"expanded bunker keeps its owner");
        auto infantry=InfantryTypeClass::Find("E1");
        auto first=spawnInside(infantry,bunker->Owner,bunker);
        check(first!=nullptr,"added first garrison member");
        for(int i=1;i<8;++i) check(spawnInside(infantry,bunker->Owner,bunker)!=nullptr,"added garrison member");
        check(!spawnInside(infantry,bunker->Owner,bunker),"expanded bunker accepts eight soldiers and rejects the ninth");
        refreshOccupantGrants();
        tickStates();
        check(ownsPassive(first,"sf_hx_bunker_occupant"),"battle bunker upgrades to eight places and keeps its other research");
    } else if(frame==116) {
        auto owner=chrono->Owner;
        auto infantry=place("E2",owner,83,91);
        deathDefierId=infantry->UniqueID;
        grant(owner,"YuriCountry","sf_hx_deathdefier",Research::Rarity::Common);
        hitDeathDefier(infantry,10);
    } else if(frame==122) {
        auto infantry=findUnit(deathDefierId);
        check(infantry && !passiveTints.contains(deathDefierId),"ordinary damage does not tint Death Defier infantry");
        hitDeathDefier(infantry,100000);
        check(alive(infantry),"Death Defier blocks the first lethal hit");
    } else if(frame==126) {
        auto infantry=findUnit(deathDefierId);
        const auto tint=passiveTints.find(deathDefierId);
        check(infantry && tint!=passiveTints.end() && tint->second==PassiveTint{ColorStruct{255,38,32},70},
            "Death Defier turns invulnerable infantry bright red");
        hitDeathDefier(infantry,100000);
        check(alive(infantry),"Death Defier still blocks damage during the red tint");
    } else if(frame==168) {
        auto infantry=findUnit(deathDefierId);
        check(infantry && !passiveTints.contains(deathDefierId),"Death Defier restores the original tint when invulnerability ends");
        hitDeathDefier(infantry,100000);
        check(!findUnit(deathDefierId),"Death Defier cannot trigger again after the red tint expires");
    } else if(frame==180) {
        check(tankBunker->BunkerLinkedItem==tank && adjustedWeaponRange(tank,tankRange)==std::lround(tankRange*1.8),"tank bunker grants 80 percent weapon range");
        tankBunker->UnloadBunker();
    } else if(frame==225) {
        check(!tankBunker->BunkerLinkedItem && adjustedWeaponRange(tank,tankRange)==tankRange,"leaving the tank bunker removes the range boost");
        TerminateProcess(GetCurrentProcess(),0);
    }
    return 0;
}
