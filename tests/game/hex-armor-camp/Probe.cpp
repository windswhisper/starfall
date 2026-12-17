#include "../../../src/Starfall.cpp"
#include <GameModeOptionsClass.h>

namespace {
std::set<DWORD> originalMcvIds;

void check(bool ok,const char* message) {
    std::ofstream("hex-armor-camp.log",std::ios::app)<<(ok?"PASS ":"FAIL ")<<message<<'\n';
    if(!ok) TerminateProcess(GetCurrentProcess(),2);
}

void settle() {tickGains();observeTransitions();dispatch();tickStates();}

TechnoClass* place(const char* id,HouseClass* owner) {
    const auto type=TechnoTypeClass::Find(id);
    check(type!=nullptr,"fixture type");
    auto unit=static_cast<TechnoClass*>(type->CreateObject(owner));
    check(unit!=nullptr,"fixture object");
    const bool building=type->WhatAmI()==AbstractType::BuildingType;
    auto footprint=building?static_cast<BuildingTypeClass*>(type):BuildingTypeClass::Find("NALASR");
    bool placed=false;
    for(short y=40;y<95 && !placed;y+=4) for(short x=40;x<95 && !placed;x+=4) {
        CellStruct cell{x,y};
        if(BuildingSpawn::available(footprint,owner,cell))
            placed=unit->Unlimbo(MapClass::Instance.GetCellAt(cell)->GetCoords(),DirType::North);
    }
    check(placed,"fixture placement");
    if(building) {
        auto b=static_cast<BuildingClass*>(unit);
        b->BeginMode(BStateType::Idle);
        b->Place(false);
    }
    unit->QueueMission(Mission::Sleep,false);
    unit->NextMission();
    return unit;
}

void grant(HouseClass* house,const char* id,Research::Rarity rarity) {
    const auto index=Research::grantNamed(house->ArrayIndex,"Russians",id);
    check(index>=0 && Research::options[index].rarity==rarity,id);
    settle();
}

void armorCamp(HouseClass* owner) {
    auto tank=place("MTNK",owner);
    const std::array<const char*,3> mcvTypes{"AMCV","SMCV","PCV"};
    std::array<TechnoClass*,3> existing{};
    for(size_t i=0;i<mcvTypes.size();++i) existing[i]=place(mcvTypes[i],owner);
    grant(owner,"sf_hx_armorcamp",Research::Rarity::Common);
    auto newTank=place("MTNK",owner);
    auto newMcv=place("AMCV",owner);
    settle();
    check(tank->Veterancy.IsVeteran() && newTank->Veterancy.IsVeteran(),"armor camp trains existing and new tanks");
    check(std::all_of(existing.begin(),existing.end(),[](auto mcv){return mcv->GetTechnoType()->Trainable && mcv->Veterancy.IsRookie();}) &&
        newMcv->Veterancy.IsRookie(),"armor camp excludes all three construction vehicles");

    auto yard=static_cast<BuildingClass*>(place("GACNST",owner));
    for(auto unit:UnitClass::Array) if(alive(unit) && unit->Owner==owner && unit->Type==UnitTypeClass::Find("AMCV"))
        originalMcvIds.insert(unit->UniqueID);
    GameModeOptionsClass::Instance.MCVRedeploy=true;
    const auto goal=yard->GetMapCoords()+CellStruct{4,0};
    yard->SetArchiveTarget(MapClass::Instance.GetCellAt(goal));
    yard->Sell(1);
}

}

DEFINE_HOOK(0x55B4EB,SF_TestHexArmorCamp,5) {
    if(GetFileAttributesA("Starfall.test")==INVALID_FILE_ATTRIBUTES) return 0;
    const int frame=Unsorted::CurrentFrame;
    if(frame!=30 && frame!=250) return 0;
    auto owner=HouseClass::FindByPlayerAt(HouseClass::PlayerAtA);
    if(frame==30) {
        Research::ensureReady();
        armorCamp(owner);
        return 0;
    }
    auto type=UnitTypeClass::Find("AMCV");
    TechnoClass* repacked=nullptr;
    for(auto unit:UnitClass::Array) if(alive(unit) && unit->Owner==owner && unit->Type==type && !originalMcvIds.contains(unit->UniqueID)) {
        repacked=unit;
        break;
    }
    check(repacked && repacked->Veterancy.IsRookie(),"packing up the construction yard does not promote the new MCV");
    TerminateProcess(GetCurrentProcess(),0);
    return 0;
}
