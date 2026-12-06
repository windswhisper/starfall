#include "../../../src/Starfall.cpp"

namespace {
void check(bool ok,const char* message) {
    std::ofstream("map-drop-pods.log",std::ios::app)<<(ok?"PASS ":"FAIL ")<<message<<'\n';
    if(!ok) TerminateProcess(GetCurrentProcess(),2);
}
void reinforce(TeamTypeClass* type,int waypoint,HouseClass* owner) {
    const auto kind=waypoint>=0?TriggerAction::ReinforcementAt:TriggerAction::Reinforcement;
    for(auto action:TActionClass::Array) {
        if(action->ActionKind!=kind || action->TeamType!=type || (waypoint>=0 && action->Waypoint!=waypoint)) continue;
        check(action->Execute(owner,nullptr,nullptr,CellStruct{56,73}),"reinforcement action executed");
        return;
    }
    check(false,"reinforcement action is present in the map");
}
}

DEFINE_HOOK(0x55B4EB,SF_TestMapDropPods,5) {
    if(GetFileAttributesA("Starfall.test")==INVALID_FILE_ATTRIBUTES) return 0;
    const int frame=Unsorted::CurrentFrame;
    const bool load=GetFileAttributesA("reload.flag")!=INVALID_FILE_ATTRIBUTES;
    if(frame==40 && !load) {
        check(ScenarioClass::SaveGame("Saved Games\\MapDropPods.sav",L"Map Drop Pods"),"saved during descent");
        return 0;
    }
    if(frame!=30 && frame!=100) return 0;
    const auto podTeam=TeamTypeClass::Find("SFTestPodTeam");
    const auto groundTeam=TeamTypeClass::Find("SFTestGroundTeam");
    const auto owner=HouseClass::FindByPlayerAt(HouseClass::PlayerAtA);
    check(podTeam && groundTeam && owner,"loaded map team definitions");
    if(frame==30) {
        reinforce(podTeam,20,owner);
        reinforce(groundTeam,21,owner);
        vector<CellStruct> landing;
        int ground=0;
        for(auto unit:FootClass::Array) {
            if(!unit->Team) continue;
            const auto pod=locomotion_cast<DropPodLocomotionClass*>(unit->Locomotor);
            if(unit->Team->Type==groundTeam && !pod && unit->GetHeight()==0) ++ground;
            if(unit->Team->Type!=podTeam || !pod) continue;
            check(unit->Owner==owner && unit->GetHeight()>0,"pod is descending with the team owner");
            const auto site=CellClass::Coord2Cell(pod->DestinationCoords);
            check(std::abs(site.X-56)<=4 && std::abs(site.Y-73)<=4 &&
                std::find(landing.begin(),landing.end(),site)==landing.end(),"pod picked a nearby unused landing cell");
            landing.push_back(site);
        }
        check(landing.size()==3,"three pods have distinct landing cells near the action waypoint");
        check(ground==1,"regular reinforcement remains on the ground");
    } else {
        int gi=0,conscript=0;
        for(auto unit:FootClass::Array) {
            if(!unit->Team || unit->Team->Type!=podTeam || !alive(unit)) continue;
            check(unit->Owner==owner && unit->IsOnMap && unit->GetHeight()==0 && unit->Team->CurrentScript &&
                locomotion_cast<WalkLocomotionClass*>(unit->Locomotor),"landed infantry restored normal locomotion and kept its team script");
            gi+=unit->GetTechnoType()==InfantryTypeClass::Find("E1");
            conscript+=unit->GetTechnoType()==InfantryTypeClass::Find("E2");
        }
        check(gi==2 && conscript==1,"all three infantry landed in the original team");
        reinforce(podTeam,-1,owner);
        int airborne=0;
        for(auto unit:FootClass::Array) {
            if(!unit->Team || unit->Team->Type!=podTeam) continue;
            if(auto pod=locomotion_cast<DropPodLocomotionClass*>(unit->Locomotor)) {
                const auto site=CellClass::Coord2Cell(pod->DestinationCoords);
                if(std::abs(site.X-58)<=4 && std::abs(site.Y-76)<=4) ++airborne;
            }
        }
        check(airborne==3,"action 7 launches a second wave at the team waypoint");
        TerminateProcess(GetCurrentProcess(),0);
    }
    return 0;
}
