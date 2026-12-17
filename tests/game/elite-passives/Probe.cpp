#include "../../../src/Starfall.cpp"

namespace {
void check(bool ok,const char* label) {
    std::ofstream("elite-passives.log",std::ios::app)<<(ok?"PASS ":"FAIL ")<<label<<std::endl;
    if(!ok) TerminateProcess(GetCurrentProcess(),2);
}
void updatePassives() {
    tickRankBindings();tickGains();observeTransitions();tickStates();dispatch();
}
int baseSize(TechnoClass* u) {
    auto it=VisualScale::base.find(u->UniqueID);
    int size=it==VisualScale::base.end()?100:int(it->second);
    std::ofstream("elite-passives.log",std::ios::app)<<u->UniqueID<<" base "<<size<<" scale "<<VisualScale::percent(u->UniqueID)<<std::endl;
    return size;
}
}
DEFINE_HOOK(0x55B4EB,SF_TestElitePassives,5) {
    if(Unsorted::CurrentFrame<45) return 0;
    Research::ensureReady();
    auto house=HouseClass::CurrentPlayer;
    const bool load=GetFileAttributesA("reload.flag")!=INVALID_FILE_ATTRIBUTES;
    if(!load) {
        auto tank=static_cast<UnitClass*>(UnitTypeClass::Find("MTNK")->CreateObject(house));
        auto born=static_cast<InfantryClass*>(InfantryTypeClass::Find("E1")->CreateObject(house));
        auto vet=static_cast<InfantryClass*>(InfantryTypeClass::Find("E2")->CreateObject(house));
        check(tank && tank->Unlimbo(MapClass::Instance.GetCellAt(CellStruct{45,74})->GetCoordsWithBridge(),DirType::North),"tank placed");
        born->Veterancy.Veterancy=2;
        check(born->Unlimbo(MapClass::Instance.GetCellAt(CellStruct{48,74})->GetCoordsWithBridge(),DirType::North),"elite placed");
        vet->Veterancy.Veterancy=1;
        check(vet->Unlimbo(MapClass::Instance.GetCellAt(CellStruct{50,74})->GetCoordsWithBridge(),DirType::North),"veteran placed");
        updatePassives();
        check(baseSize(tank)==105 && !ownsPassive(tank,"elitegain"),"rookie");
        check(baseSize(born)==129 && ownsPassive(born,"eliteonly") && ownsPassive(born,"veterangain"),"born elite includes veteran");
        check(baseSize(vet)==104 && ownsPassive(vet,"veterangain"),"born veteran");
        vet->Veterancy.Veterancy=2;
        tank->Veterancy.Veterancy=1;
        updatePassives();
        check(baseSize(vet)==104 && ownsPassive(vet,"veterangain"),"veteran only retained at elite");
        check(baseSize(tank)==115 && unitSkills(tank).size()==3 && !ownsPassive(tank,"elitegain"),"veteran gain and rank trigger once");
        grantToUnit(tank,PassiveGrant{{"shared"},-1});
        dispatch();
        tank->Veterancy.Veterancy=2;
        check(ownsPassive(tank,"elitegain") && unitSkills(tank).size()==7,"elite list deduplicated");
        updatePassives();updatePassives();
        check(baseSize(tank)==146 && VisualScale::percent(tank->UniqueID)==219,"promotion and gain once");
        tank->Veterancy.Veterancy=1;
        updatePassives();
        check(!ownsPassive(tank,"elitesize") && ownsPassive(tank,"shared") && ownsPassive(tank,"common") &&
              ownsPassive(tank,"veterangain") && VisualScale::percent(tank->UniqueID)==146,"demotion keeps veteran and other grants");
        tank->Veterancy.Veterancy=2;
        updatePassives();
        check(baseSize(tank)==176 && VisualScale::percent(tank->UniqueID)==264,"second promotion");
        vet->Veterancy.Veterancy=1;
        updatePassives();
        std::ofstream("elite-ids.txt")<<tank->UniqueID<<" "<<born->UniqueID<<" "<<vet->UniqueID;
        check(ScenarioClass::SaveGame("ElitePassives.sav",L"ElitePassives"),"saved");
    } else {
        DWORD a=0,b=0,c=0;
        std::ifstream("elite-ids.txt")>>a>>b>>c;
        TechnoClass *tank=nullptr,*born=nullptr,*vet=nullptr;
        for(auto u:TechnoClass::Array) if(u) {
            if(u->UniqueID==a) tank=u;
            if(u->UniqueID==b) born=u;
            if(u->UniqueID==c) vet=u;
        }
        updatePassives();updatePassives();
        check(tank && born && baseSize(tank)==176 && baseSize(born)==129 &&
              VisualScale::percent(tank->UniqueID)==264,"load without repeat");
        check(vet && baseSize(vet)==104 && ownsPassive(vet,"veterangain"),"veteran load without repeat");
        tank->Veterancy.Veterancy=0;
        updatePassives();
        check(!ownsPassive(tank,"veterangain") && !ownsPassive(tank,"elitegain") &&
              ownsPassive(tank,"shared") && ownsPassive(tank,"common"),"demotion to rookie");
        tank->Veterancy.Veterancy=1;
        updatePassives();
        check(baseSize(tank)==186 && ownsPassive(tank,"veterangain"),"veteran re-granted after load");
        born->Veterancy.Veterancy=0;
        updatePassives();
        born->Veterancy.Veterancy=2;
        updatePassives();
        check(baseSize(born)==158 && ownsPassive(born,"veterangain"),"direct elite promotion after load");
    }
    TerminateProcess(GetCurrentProcess(),0);
    return 0;
}
