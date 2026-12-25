#include "../../../src/Starfall.cpp"
#include <IsometricTileTypeClass.h>
#include "../../../src/SpawnSite.h"
namespace {
void check(bool ok,const char* msg) {
    std::ofstream("factory-built.log",std::ios::app)<<(ok?"PASS ":"FAIL ")<<msg<<'\n';
    if(!ok) TerminateProcess(GetCurrentProcess(),2);
}
void produce(HouseClass* house,const char* id,const char* factoryId,CellStruct site) {
    auto type=TechnoTypeClass::Find(id);
    auto ft=BuildingTypeClass::Find(factoryId);
    check(type && ft,"types registered");
    check(SpawnSite::find(MapClass::Instance.GetCellAt(site)->GetCoords(),6,[&](CellStruct at){
        if(!BuildingSpawn::createAt(ft,house,at)) return false;
        site=at;
        return true;
    }),factoryId);
    auto producer=MapClass::Instance.GetCellAt(site)->GetBuilding();
    check(producer && producer->Type==ft,"producer placed");
    producer->IsPrimaryFactory=true;
    auto queue=YRMemory::AllocateChecked(sizeof(FactoryClass));
    auto factory=reinterpret_cast<FactoryClass*(__thiscall*)(void*)>(0x4C98B0)(queue);
    factory->Owner=house;
    auto unit=static_cast<TechnoClass*>(type->CreateObject(house));
    factory->SetObject(unit);
    house->SetPrimaryFactory(factory,type->WhatAmI(),type->Naval,BuildCat::DontCare);
    producer->Factory=factory;
    const auto before=UnitHealth::read(producer).maximum;
    const CellStruct exit{-1,-1};
    auto place=reinterpret_cast<bool(__thiscall*)(HouseClass*,AbstractType,int,bool,const CellStruct*)>(0x4FB0E0);
    bool placed=place(house,type->WhatAmI(),type->GetArrayIndex(),type->Naval,&exit);
    std::ofstream("factory-built.log",std::ios::app)<<id<<" placed="<<placed<<" pending="<<pending.size()<<" map="<<unit->IsOnMap<<" limbo="<<unit->InLimbo<<'\n';
    check(placed && unit->IsOnMap && !unit->InLimbo,"completed queue exited");
    check(pending.size()==1 && pending.front().holder==unit->UniqueID && eventTarget(pending.front())==producer->UniqueID,"one event with actual producer");
    dispatch();dispatch();
    check(UnitHealth::read(unit).maximum==type->Strength+37 && UnitHealth::read(producer).maximum==before+51,id);
    producer->Factory=nullptr;
    house->SetPrimaryFactory(nullptr,type->WhatAmI(),type->Naval,BuildCat::DontCare);
    for(auto live:FactoryClass::Array) if(live==factory) {factory->Object=nullptr;delete factory;break;}
}
}
DEFINE_HOOK(0x55B4EB,SF_TestFactoryBuilt,5) {
    if(Unsorted::CurrentFrame!=28) return 0;
    auto house=HouseClass::CurrentPlayer;
    auto tank=static_cast<UnitClass*>(UnitTypeClass::Find("MTNK")->CreateObject(house));
    check(tank->Unlimbo(MapClass::Instance.GetCellAt(CellStruct{48,65})->GetCoords(),DirType::North) &&
        interested(tank,"onbuilt") && pending.empty(),"direct creation ignored");
    produce(house,"E1","GAPILE",{52,65});
    produce(house,"MTNK","GAWEAP",{61,73});
    produce(house,"ORCA","GAAIRC",{71,64});
    int tile=0;
    for(short x=67;x<80;++x) for(short y=71;y<84;++y) {
        auto cell=MapClass::Instance.GetCellAt(CellStruct{x,y});
        for(;tile<IsometricTileTypeClass::Array.Count;++tile) {
            cell->IsoTileTypeIndex=tile;
            if(cell->Tile_Is_Water()) break;
        }
        cell->SlopeIndex=0;
        cell->RecalcAttributes(-1);
    }
    produce(house,"DEST","GAYARD",{72,75});

    // A script or clone can exit a building without a completed player order.
    auto barracks=BuildingTypeClass::Find("GAPILE");
    CellStruct site{};
    check(SpawnSite::find(tank->GetCoords(),8,[&](CellStruct at){
        if(!BuildingSpawn::createAt(barracks,house,at)) return false;
        site=at;
        return true;
    }),"second barracks");
    auto source=MapClass::Instance.GetCellAt(site)->GetBuilding();
    auto clone=static_cast<InfantryClass*>(InfantryTypeClass::Find("E1")->CreateObject(house));
    check(source->KickOutUnit(clone,{-1,-1})==KickOutResult::Succeeded && clone->IsOnMap &&
        interested(clone,"onbuilt") && pending.empty(),"non-queue exit ignored");
    TerminateProcess(GetCurrentProcess(),0);
    return 0;
}
