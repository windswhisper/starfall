#include "../../../src/Starfall.cpp"
namespace {
void check(bool ok,const char* message) {
    std::ofstream("bunker-conversion.log",std::ios::app)<<Unsorted::CurrentFrame<<" "<<(ok?"PASS ":"FAIL ")<<message<<"\n";
    if(!ok) TerminateProcess(GetCurrentProcess(),2);
}
CoordStruct at(short x,short y) {return MapClass::Instance.GetCellAt(CellStruct{x,y})->GetCoords();}
struct Ids {DWORD bunker=0,tank=0,control=0;};
Ids ids;
bool linked(BuildingClass* b,TechnoClass* t) {
    return b && t && b->BunkerLinkedItem==t && t->BunkerLinkedItem==b &&
        b->TankBunkerState==TankBunkerState::Bunkered && t->Owner==b->Owner;
}
}
DEFINE_HOOK(0x55B4EB,SF_TestBunkerConversion,5) {
    if(GetFileAttributesA("Starfall.test")==INVALID_FILE_ATTRIBUTES) return 0;
    const auto frame=Unsorted::CurrentFrame;
    if(frame<30) return 0;
    static const bool load=GetFileAttributesA("reload.flag")!=INVALID_FILE_ATTRIBUTES;
    static int step=0,start=0;
    static DWORD dummyID=0;
    static int dummyHP=0;
    auto owner=HouseClass::FindByPlayerAt(HouseClass::PlayerAtA);
    if(!ids.tank) {
        Research::ensureReady();
        if(load) {
            std::ifstream("bunker.ids")>>ids.bunker>>ids.tank>>ids.control;
            check(ids.tank!=0,"saved IDs");
            step=3;
        } else {
            auto cell=MapClass::Instance.GetCellAt(CellStruct{73,73});
            check(BuildingSpawn::create(BuildingTypeClass::Find("NATBNK"),owner,cell->GetCoords(),0),"created bunker");
            auto b=cell->GetBuilding();
            auto t=spawnUnit(UnitTypeClass::Find("MTNK"),owner,at(73,80));
            auto c=spawnUnit(UnitTypeClass::Find("MTNK"),owner,at(59,75));
            check(b && t && c,"test vehicles");
            ids={b->UniqueID,t->UniqueID,c->UniqueID};
            t->SetDestination(b,true);
            t->SendCommand(RadioCommand::RequestLink,b);
            t->QueueMission(Mission::Enter,true);
        }
        start=frame;
    }
    auto b=abstract_cast<BuildingClass*>(resolve(ids.bunker));
    auto t=abstract_cast<UnitClass*>(resolve(ids.tank));
    auto c=abstract_cast<UnitClass*>(resolve(ids.control));
    if(!b || !t || !c) check(false,"objects still present");
    if(frame-start>350) check(false,"phase timeout");
    if(step==0 && linked(b,t)) {
        check(true,"entered bunker");
        step=1;start=frame;
    }
    if((step==1 || step==2) && frame-start>=10) {
        auto to=UnitTypeClass::Find(step==1?"HTNK":"APOC");
        std::ofstream("bunker-conversion.log",std::ios::app)<<t->Type->ID<<" -> "<<to->ID<<" onMap="<<t->IsOnMap
            <<" limbo="<<t->InLimbo<<" eligible="<<canTransformUnit(t,to)<<" publicConverter="<<(publicPhobosConverter()!=nullptr)<<"\n";
        Research::award(owner->ArrayIndex,100);
        check(Research::purchase(owner->ArrayIndex,step-1,owner->Type->ID),"bought conversion research");
        check(c->Type==to,"control converted");
        check(t->Type==to && t->UniqueID==ids.tank && t->Owner==owner,step==1?"bunkered rhino":"bunkered apocalypse");
        check(linked(b,t),"links intact after conversion");
        ++step;start=frame;
    }
    if(step==3 && frame-start>=10) {
        check(linked(b,t) && t->Type==UnitTypeClass::Find("APOC") && c->Type==t->Type,"apocalypse retained in bunker");
        if(!load) {
            std::ofstream("bunker.ids")<<ids.bunker<<" "<<ids.tank<<" "<<ids.control;
            check(ScenarioClass::SaveGame("Saved Games\\BunkerConversion.sav",L"BunkerConversion"),"saved after research");
        }
        auto enemy=HouseClass::FindByPlayerAt(HouseClass::PlayerAtB);
        auto dummy=spawnUnit(UnitTypeClass::Find("HTNK"),enemy,at(77,73));
        check(dummy!=nullptr,"attack target");
        dummyID=dummy->UniqueID;dummyHP=dummy->Health;
        dummy->Deactivate();
        t->SetTarget(dummy);
        t->QueueMission(Mission::Attack,true);
        step=4;start=frame;
    }
    if(step==4) {
        auto dummy=resolve(dummyID);
        if(t->LastFireBulletFrame>=start && (!dummy || dummy->Health<dummyHP)) {
            check(linked(b,t),"fired and damaged target inside bunker");
            b->UnloadBunker();
            step=5;start=frame;
        }
    }
    if(step==5 && frame-start>=50 && !b->BunkerLinkedItem && !t->BunkerLinkedItem) {
        check(t->IsAlive && t->IsOnMap && !t->InLimbo && t->Type==UnitTypeClass::Find("APOC"),"unloaded converted tank");
        t->SetTarget(nullptr);
        t->SetDestination(MapClass::Instance.GetCellAt(CellStruct{73,83}),true);
        t->QueueMission(Mission::Move,true);
        step=6;start=frame;
    }
    if(step==6 && t->GetCoords().DistanceFrom(at(73,83))<384) {
        check(true,"moved after unload");
        TerminateProcess(GetCurrentProcess(),0);
    }
    return 0;
}
