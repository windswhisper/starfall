#include "../../../src/Starfall.cpp"

namespace {
void check(bool ok,const char* text) {
    std::ofstream("building-transform.log",std::ios::app)<<(ok?"PASS ":"FAIL ")<<text<<'\n';
    if(!ok) TerminateProcess(GetCurrentProcess(),2);
}
BuildingClass* findBuilding(DWORD id) {
    for(auto b:BuildingClass::Array) if(b && b->UniqueID==id) return b;
    return nullptr;
}
BuildingClass* place(BuildingTypeClass* type,HouseClass* owner,CellStruct cell) {
    check(BuildingSpawn::create(type,owner,MapClass::Instance.GetCellAt(cell)->GetCoords(),0),"place building fixture");
    return MapClass::Instance.GetCellAt(cell)->GetBuilding();
}
int state(DWORD id,const char* key) {
    auto it=scriptTimers.state.find({id,"transformscript",key});
    return it==scriptTimers.state.end()?-1:static_cast<int>(it->second.integer);
}
void occupied(HouseClass* house) {
    auto bunker=BuildingTypeClass::Find("NABNKR"),expanded=BuildingTypeClass::Find("SFBUNK8");
    auto reactor=BuildingTypeClass::Find("YAPOWR"),larger=BuildingTypeClass::Find("SFREACT");
    auto soldier=TechnoTypeClass::Find("E2");
    check(expanded && larger && soldier,"occupied types");
    auto b=place(bunker,house,{63,73});
    auto r=place(reactor,house,{73,91});
    const auto id=b->UniqueID,rid=r->UniqueID;
    auto occupant=spawnInside(soldier,house,b);
    auto passenger=spawnInside(soldier,house,r);
    check(occupant && passenger,"original passengers entered");
    const auto count=BuildingClass::Array.Count;
    check(transformUnit(b,expanded) && findBuilding(id)==b && b->Occupants.Count==1 && b->Occupants[0]==occupant &&
          house->CountOwnedNow(bunker)==0 && house->CountOwnedNow(expanded)==1,"garrison retained in place");
    check(transformUnit(r,larger) && findBuilding(rid)==r && passenger->Transporter==r && passenger->Absorbed &&
          r->Passengers.FirstPassenger==passenger && BuildingClass::Array.Count==count,"absorbed passenger retained in place");
    for(int i=1;i<6;++i) check(spawnInside(soldier,house,b)!=nullptr,"expanded slot");
    check(!transformUnit(b,bunker) && b->Type==expanded && b->Occupants.Count==6,"smaller garrison rejected");
    for(int i=1;i<4;++i) check(spawnInside(soldier,house,r)!=nullptr,"expanded reactor slot");
    check(!transformUnit(r,reactor) && r->Type==larger && r->Passengers.NumPassengers==4,"smaller reactor rejected");
    std::ofstream("building-occupied.ids")<<id<<' '<<rid<<' '<<occupant->UniqueID<<' '<<passenger->UniqueID;
}
void verifyOccupied(HouseClass* house) {
    DWORD id=0,rid=0,oid=0,pid=0;
    std::ifstream("building-occupied.ids")>>id>>rid>>oid>>pid;
    auto b=findBuilding(id),r=findBuilding(rid);
    check(b && b->Type==BuildingTypeClass::Find("SFBUNK8") && b->Occupants.Count==6 &&
        b->Occupants[0]->UniqueID==oid && house->CountOwnedNow(b->Type)==1,"expanded garrison survives save");
    bool found=false;
    if(r) for(auto p=r->Passengers.FirstPassenger;p;p=static_cast<FootClass*>(p->NextObject))
        if(p->UniqueID==pid && p->Transporter==r && p->Absorbed) found=true;
    check(found && r->Type==BuildingTypeClass::Find("SFREACT") && r->Passengers.NumPassengers==4 &&
          house->CountOwnedNow(r->Type)==1,"expanded reactor survives save");
}
void identities() {
    std::set<DWORD> ids;
    bool unique=true;
    for(auto object:TechnoClass::Array) if(object) unique&=ids.insert(object->UniqueID).second;
    check(unique,"unique native object IDs");
}
void shapes(BuildingTypeClass* a,BuildingTypeClass* b) {
    check(BuildingTransform::sameFoundation(a,b),"matching native foundations");
    const bool originalBib=b->Bib;b->Bib=!a->Bib;
    check(!BuildingTransform::sameFoundation(a,b),"different bib footprint rejected");b->Bib=originalBib;
    auto pa=a->FoundationData,pb=b->FoundationData;
    bool ba=a->Bib,bb=b->Bib;a->Bib=b->Bib=false;
    CellStruct left[]={{0,0},{1,0},{0,1},{0x7FFF,0x7FFF}};
    CellStruct right[]={{0,0},{1,0},{1,1},{0x7FFF,0x7FFF}};
    CellStruct reordered[]={{0,1},{1,0},{0,0},{0x7FFF,0x7FFF}};
    a->FoundationData=left;b->FoundationData=right;
    check(a->GetFoundationData(false)==left && b->GetFoundationData(false)==right,"custom foundation fixture");
    check(!BuildingTransform::sameFoundation(a,b),"same bounds different occupied cells rejected");
    b->FoundationData=reordered;
    check(BuildingTransform::sameFoundation(a,b),"foundation order is irrelevant");
    a->FoundationData=pa;b->FoundationData=pb;a->Bib=ba;b->Bib=bb;
}
}
DEFINE_HOOK(0x55B4EB,SF_TestBuildingTransform,5) {
    if(GetFileAttributesA("Starfall.test")==INVALID_FILE_ATTRIBUTES) return 0;
    const int frame=Unsorted::CurrentFrame;
    const bool loading=GetFileAttributesA("reload.flag")!=INVALID_FILE_ATTRIBUTES;
    auto house=HouseClass::FindByPlayerAt(HouseClass::PlayerAtA);
    auto from=BuildingTypeClass::Find("GAPOWR"),to=BuildingTypeClass::Find("NAHAND");
    if(!loading && frame==20) {
        Research::ensureReady();
        check(skills.contains("transformini") && skills.contains("transformscript") && skills.contains("temporarybuilding"),"building Transform parsed");
        shapes(from,to);
        auto unit=place(from,house,{50,65});const auto id=unit->UniqueID;
        grantToUnit(unit,PassiveGrant{{"temporarybuilding"},100});
        grantToUnit(unit,PassiveGrant{{"transformscript","transformini"},-1});
        changeStacks(id,"temporarybuilding",1,INT_MAX);
        check(unitStacks(unit,"temporarybuilding")==2,"two layers before conversion");
        check(UnitHealth::change(unit,100),"permanent health bonus fixture");
        UnitHealth::heal(unit,UnitHealth::read(unit).maximum/2);
        unit->Veterancy.Veterancy=1.0f;
        unit->IronCurtain(90,house,false);
        tickStates();
        auto hp=UnitHealth::read(unit);const auto at=unit->GetMapCoords();
        const auto originalCount=BuildingClass::Array.Count;
        check(!transformUnit(unit,BuildingTypeClass::Find("GAREFN")) && findBuilding(id)==unit && unit->GetMapCoords()==at &&
              UnitHealth::read(unit).current==hp.current && BuildingClass::Array.Count==originalCount,"different footprint leaves original intact");
        unit->Upgrades[0]=to;
        check(!transformUnit(unit,to),"installed upgrade rejects conversion");unit->Upgrades[0]=nullptr;
        auto mission=unit->CurrentMission;unit->CurrentMission=Mission::Selling;
        check(!transformUnit(unit,to),"selling rejects conversion");unit->CurrentMission=mission;
        const int ownedCount=house->Buildings.Count;
        const auto speed=to->SpeedType;to->SpeedType=SpeedType::Float;
        const bool rejected=!transformUnit(unit,to);to->SpeedType=speed;
        check(rejected && findBuilding(id)==unit && unit->IsOnMap && !unit->InLimbo &&
              unit->GetMapCoords()==at && unit->CurrentMission==mission && house->Buildings.Count==ownedCount &&
              UnitHealth::read(unit).current==hp.current && ownsPassive(unit,"temporarybuilding"),"placement failure restores original building and state");
        const int countTo=house->CountOwnedNow(to);
        TargetClass nativeHandle(unit);
        check(nativeHandle.As_Building()==unit,"native handle fixture");
        auto retired=unit;
        capture("onfire",unit,nullptr,unit,unit,0);dispatch();
        unit=findBuilding(id);
        check(unit && unit!=retired,"factory conversion uses rebuild fallback");
        check(unit && unit->Type==to && unit->Owner==house && unit->GetMapCoords()==at && state(id,"count")==2,"Lua identity and immediate continuation");
        check(nativeHandle.As_Building()==unit && TargetClass(unit).As_Building()==unit,"native handle follows replacement");
        const auto after=UnitHealth::read(unit);
        const int maximum=to->Strength+100;
        const int current=static_cast<int>((int64_t(hp.current)*maximum+hp.maximum/2)/hp.maximum)+1;
        check(after.maximum==maximum && after.current==current && unit->Veterancy.IsVeteran(),"health ratio bonus and rank retained");
        int liveCount=0;for(auto b:BuildingClass::Array) if(alive(b) && b->IsOnMap && !b->InLimbo) ++liveCount;
        check(house->CountOwnedNow(to)==countTo+1 && liveCount==originalCount,"one live replacement before deferred cleanup");
        check(warheadGrants.at(id).unit==unit && ownsPassive(unit,"temporarybuilding") && stackCount(id,"temporarybuilding")==2 &&
              unit->IsIronCurtained() && unit->IronCurtainTimer.GetTimeLeft()==90 && unit->IsCloakable() &&
              std::abs(unit->FirepowerMultiplier-1.25)<0.0001,"temporary effects and original deadlines retained");
        bool attached=false;AnimFrame animations;
        for(auto& [key,record]:attachedAnims) if(key.first==id)
            if(auto anim=animations.resolve(record)) attached|=anim->OwnerObject==unit;
        check(attached,"passive animation follows replacement");
        check(counts.at(id).at("transformscript").next==100 && scriptTimers.queue.size()==2,"cooldown and queued callbacks retained");
        auto second=place(from,house,{60,65});const auto secondId=second->UniqueID;
        grantToUnit(second,PassiveGrant{{"transformini"},-1});
        capture("ondeploy",second,nullptr,second,second,0);dispatch();
        check(findBuilding(secondId) && findBuilding(secondId)->Type==to,"INI building conversion");
        identities();
        std::ofstream("building-transform.ids")<<id<<' '<<secondId;
    }
    if(!loading && frame==21) {
        // Save at a frame boundary, after the engine's deferred deletion queue
        // has drained, as the normal save UI does. Callbacks are still pending.
        check(BuildingClass::Array.Count==2 && house->CountOwnedNow(from)==0 && house->CountOwnedNow(to)==2,
              "retired buildings cleaned before save");
        occupied(house);
        const char* file=GetModuleHandleA("CnCNet-Spawner.dll")?"BuildingTransform.sav":"Saved Games\\BuildingTransform.sav";
        check(ScenarioClass::SaveGame(file,L"Building Transform"),"saved conversion with queued scripts");
    }
    if(frame==65 || frame==125) {
        verifyOccupied(house);
        DWORD id,second;std::ifstream("building-transform.ids")>>id>>second;
        auto unit=findBuilding(id);
        check(unit && unit->Type==from && unit->Owner==house && unit->GetMapCoords()==CellStruct{50,65} &&
              state(id,"count")==5 && scriptTimers.queue.empty(),"repeated conversion and callbacks survive save load");
        TargetClass originalHandle;originalHandle.m_ID=id;originalHandle.m_RTTI=static_cast<unsigned char>(AbstractType::Abstract);
        check(originalHandle.As_Building()==unit,"native target index survives cleanup and load");
        if(frame==65) {
            check(house->CountOwnedNow(from)==1 && house->CountOwnedNow(to)==1,"native ownership counts updated once");
            check(ownsPassive(unit,"temporarybuilding") && stackCount(id,"temporarybuilding")==2 && unit->IsIronCurtained() &&
                  counts.at(id).at("transformscript").next==100,"effects and cooldown persist across second conversion");
            check(house->PowerOutput>0 && findBuilding(second)->Type==to,"converted buildings participate in power");
            check(Research::producers.contains(id) && Research::producers.at(id).elapsed>0 &&
                  !Research::producers.contains(second),"research income follows the transformed type and retained ID");
        } else {
            tickStates();
            check(!ownsPassive(unit,"temporarybuilding") && !unit->IsIronCurtained() && !unit->IsCloakable() &&
                  std::abs(unit->FirepowerMultiplier-1.0)<0.0001,"temporary effects expire at original time");
            auto outsider=place(to,HouseClass::FindNeutral(),{60,70});
            auto other=place(to,house,{56,70});
            const DWORD otherId=other->UniqueID;
            Research::award(house->ArrayIndex,100);
            check(Research::available(0) && Research::purchase(house->ArrayIndex,0,house->Type->ID),
                  "purchased building conversion research");
            check(findBuilding(second)->Type==from && findBuilding(otherId)->Type==from &&
                  outsider->Type==to && !Research::canApply(house->ArrayIndex,0),"converted both owned targets only");
            auto flashes=[](TechnoClass* owner) {
                int count=0;
                for(auto a:AnimClass::Array) if(a && a->Type==AnimTypeClass::Find("EXPLOSML") &&
                    a->OwnerObject==owner && a->Owner==owner->Owner && a->IsInert && a->RemainingIterations==1) ++count;
                return count;
            };
            check(flashes(findBuilding(second))==1 && flashes(findBuilding(otherId))==1 &&
                  !flashes(outsider) && !flashes(unit),"conversion animation on both replacements only");
            identities();
        }
    }
    static BuildingClass* shelter=nullptr;
    static TechnoClass* tank=nullptr;
    static int converted=0,shot=0;
    static DWORD dummyID=0,bunkerID=0;
    static int dummyHP=0;
    if(frame==125) {
        auto dummy=spawnUnit(UnitTypeClass::Find("MTNK"),HouseClass::FindByPlayerAt(HouseClass::PlayerAtB),
            MapClass::Instance.GetCellAt(CellStruct{63,77})->GetCoords());
        check(dummy!=nullptr,"garrison target");
        dummyID=dummy->UniqueID;dummyHP=dummy->Health;
        dummy->Deactivate();
        std::ifstream("building-occupied.ids")>>bunkerID;
        auto b=findBuilding(bunkerID);
        b->SetTarget(dummy);b->QueueMission(Mission::Attack,true);
        shelter=place(BuildingTypeClass::Find("NATBNK"),house,{73,73});
        tank=spawnUnit(UnitTypeClass::Find("MTNK"),house,MapClass::Instance.GetCellAt(CellStruct{73,80})->GetCoords());
        check(tank!=nullptr,"tank fixture");
        tank->SetDestination(shelter,true);
        tank->SendCommand(RadioCommand::RequestLink,shelter);
        tank->QueueMission(Mission::Enter,true);
    }
    if(shelter && !converted && shelter->TankBunkerState==TankBunkerState::Bunkered) {
        auto larger=BuildingTypeClass::Find("SFTANKBNK");
        check(larger && transformUnit(shelter,larger) && shelter->Type==larger,"occupied tank bunker converted");
        converted=frame;
    }
    if(dummyID && !shot) {
        bool damaged=true;
        for(auto u:UnitClass::Array) if(u && u->UniqueID==dummyID) damaged=u->Health<dummyHP;
        if(damaged) {
            check(true,"expanded bunker can engage");
            shot=frame;
            findBuilding(bunkerID)->Sell(-1);
        }
    }
    if(frame>440 && !shot) check(false,"expanded bunker can engage");
    if(converted && frame>=converted+30 && shot && frame>shot+100) {
        check(house->CountOwnedNow(BuildingTypeClass::Find("SFBUNK8"))==0 &&
              house->CountOwnedNow(BuildingTypeClass::Find("NABNKR"))==0,"sold building clears ownership");
        check(shelter->BunkerLinkedItem==tank && tank->BunkerLinkedItem==shelter &&
            shelter->TankBunkerState==TankBunkerState::Bunkered,"tank remains linked");
        TerminateProcess(GetCurrentProcess(),0);
    }
    if(frame>540) check(false,"tank entered bunker");
    return 0;
}
