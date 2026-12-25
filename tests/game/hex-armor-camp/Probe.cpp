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

// Use the native completed player queue for the two mobile training camps.
TechnoClass* produce(HouseClass* owner,const char* buildingId,const char* id) {
    auto producer=static_cast<BuildingClass*>(place(buildingId,owner));
    producer->QueueMission(Mission::Guard,false);
    producer->NextMission();
    producer->IsPrimaryFactory=true;
    auto type=TechnoTypeClass::Find(id);
    auto unit=static_cast<TechnoClass*>(type->CreateObject(owner));
    auto storage=YRMemory::AllocateChecked(sizeof(FactoryClass));
    auto factory=reinterpret_cast<FactoryClass*(__thiscall*)(void*)>(0x4C98B0)(storage);
    factory->Owner=owner;
    factory->SetObject(unit);
    owner->SetPrimaryFactory(factory,type->WhatAmI(),false,BuildCat::DontCare);
    producer->Factory=factory;
    const CellStruct exit{-1,-1};
    auto deliver=reinterpret_cast<bool(__thiscall*)(HouseClass*,AbstractType,int,bool,const CellStruct*)>(0x4FB0E0);
    check(deliver(owner,type->WhatAmI(),type->GetArrayIndex(),false,&exit) && unit->IsOnMap,id);
    producer->Factory=nullptr;
    owner->SetPrimaryFactory(nullptr,type->WhatAmI(),false,BuildCat::DontCare);
    for(auto live:FactoryClass::Array) if(live==factory) {factory->Object=nullptr;delete factory;break;}
    settle();
    return unit;
}

void trainingCamps(HouseClass* owner) {
    auto infantry=place("E2",owner);
    auto tower=place("NALASR",owner);
    auto tank=place("MTNK",owner);
    const std::array<const char*,3> mcvTypes{"AMCV","SMCV","PCV"};
    std::array<TechnoClass*,3> existing{};
    for(size_t i=0;i<mcvTypes.size();++i) existing[i]=place(mcvTypes[i],owner);
    grant(owner,"sf_hx_armorcamp",Research::Rarity::Common);
    grant(owner,"sf_hx_infcamp",Research::Rarity::Common);
    grant(owner,"sf_hx_towercamp",Research::Rarity::Common);
    auto newInfantry=place("E2",owner);
    auto newTower=static_cast<BuildingClass*>(place("NALASR",owner));
    auto newTank=place("MTNK",owner);
    auto newMcv=place("AMCV",owner);
    settle();
    check(tank->Veterancy.IsRookie() && infantry->Veterancy.IsRookie() && tower->Veterancy.IsRookie() &&
        newInfantry->Veterancy.IsRookie() && newTank->Veterancy.IsRookie() && newTower->Veterancy.IsRookie(),
        "training camps ignore existing and spawned units");
    check(produce(owner,"NAHAND","E2")->Veterancy.IsVeteran(),"infantry camp promotes on production");
    check(produce(owner,"GAWEAP","MTNK")->Veterancy.IsVeteran(),"armor camp promotes on production");
    buildingProduced(newTower);
    settle();
    check(newTower->Veterancy.IsVeteran(),"tower camp promotes on placement");
    auto factory=place("GAWEAP",owner);
    for(auto mcv:existing) capture("onbuilt",mcv,factory,mcv,factory,0);
    settle();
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
        trainingCamps(owner);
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
