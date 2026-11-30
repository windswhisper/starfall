#include "../../../src/Starfall.cpp"

namespace {
constexpr const char* ids[]={"entertransport","entergarrison","enterbunker","receive","legacy","captured","infiltrated","groundinfantry","groundvehicle","enterreactor","acceptreactor","acceptinitiate"};
constexpr std::array<unsigned,std::size(ids)> expected={1,2,1,4,1,1,1,1,1,3,3,2};

void check(bool ok,const char* message) {
    std::ofstream("interactions.log",std::ios::app)<<(ok?"PASS ":"FAIL ")<<message<<"\n";
    if(!ok) TerminateProcess(GetCurrentProcess(),2);
}

TechnoClass* place(const char* id,HouseClass* house,short x,short y) {
    auto type=TechnoTypeClass::Find(id);
    auto unit=type?static_cast<TechnoClass*>(type->CreateObject(house)):nullptr;
    check(unit && unit->Unlimbo(MapClass::Instance.GetCellAt(CellStruct{x,y})->GetCoordsWithBridge(),DirType::North),id);
    unit->ForceMission(Mission::Guard);
    return unit;
}

void send(TechnoClass* actor,TechnoClass* host,Mission mission,bool link=false) {
    actor->SetDestination(host,true);
    if(link) actor->SendCommand(RadioCommand::RequestLink,host);
    if(mission==Mission::Capture && actor->Owner!=host->Owner) actor->SetTarget(host);
    actor->QueueMission(mission,true);
}

BuildingClass* findReactor() {
    auto type=BuildingTypeClass::Find("YAPOWR");
    for(auto b:BuildingClass::Array) if(b->Type==type && b->Owner==HouseClass::CurrentPlayer) return b;
    return nullptr;
}

std::array<unsigned,std::size(ids)> totals() {
    std::array<unsigned,std::size(ids)> result{};
    for(const auto& [unit,skills]:triggerTotals)
        for(size_t i=0;i<result.size();++i)
            if(auto it=skills.find(ids[i]);it!=skills.end()) result[i]+=it->second;
    return result;
}
}

DEFINE_HOOK(0x55B4EB,SF_TestBuildingInteractions,5) {
    if(GetFileAttributesA("Starfall.test")==INVALID_FILE_ATTRIBUTES) return 0;
    int frame=Unsorted::CurrentFrame;
    const bool load=GetFileAttributesA("reload.flag")!=INVALID_FILE_ATTRIBUTES;
    if(!load && frame==30) {
        auto own=HouseClass::FindByPlayerAt(HouseClass::PlayerAtA);
        auto foe=HouseClass::FindByPlayerAt(HouseClass::PlayerAtB);
        for(auto id:ids) check(skills.contains(id),id);
        auto carrier=place("FV",own,55,72);
        auto barracks=place("NABNKR",own,63,73);
        auto bunker=place("NATBNK",own,73,73);
        auto power=place("GAPOWR",foe,89,65);
        auto target=place("NAHAND",foe,81,65);
        auto grinder=place("YAGRND",own,60,91);
        auto reactor=static_cast<BuildingClass*>(place("YAPOWR",own,73,91));
        reactor->BeginMode(BStateType::Idle);
        reactor->Place(false);
        reactor->GoOnline();
        auto rider=place("ENGINEER",own,55,78);
        rider->Health=1;
        send(rider,carrier,Mission::Enter);
        send(place("E1",own,63,79),barracks,Mission::Capture);
        send(place("E1",own,65,79),barracks,Mission::Capture);
        send(place("MTNK",own,73,80),bunker,Mission::Enter,true);
        static_cast<BuildingClass*>(power)->Type->Capturable=true;
        send(place("ENGINEER",own,89,69),power,Mission::Capture);
        auto spy=place("SPY",own,81,69);
        spy->DisguiseAs(place("E2",foe,81,74));
        auto click=spy->MouseOverObject(target,true);
        check(click==Action::Capture,"native infiltration cursor");
        spy->ObjectClickedAction(click,target,false);
        send(place("E2",own,60,95),grinder,Mission::Eaten);
        send(place("HTNK",own,64,96),grinder,Mission::Eaten);
    } else if(!load && frame>30) {
        auto reactor=findReactor();
        static int sent=0;
        if(frame>=45 && sent<3 && reactor && reactor->Passengers.NumPassengers==sent) {
            auto unit=place(sent==2?"LTNK":"INIT",reactor->Owner,74,97);
            auto action=unit->MouseOverObject(reactor,true);
            check(action==Action::Enter || action==Action::Repair,"reactor accepts admission order");
            unit->ObjectClickedAction(action,reactor,false);
            ++sent;
        }
        auto counts=totals();
        if(counts==expected) {
            auto surplus=place("INIT",reactor->Owner,74,97);
            check(surplus->SendCommand(RadioCommand::QueryCanEnter,reactor)!=RadioCommand::AnswerPositive,
                "full reactor rejects another unit");
            check(reactor && reactor->Passengers.NumPassengers==3,"two infantry and a vehicle stored");
            check(buildingPower.contains(reactor->UniqueID) && buildingPower.at(reactor->UniqueID).multiplier==1.5,
                "three occupants enable power bonus");
            auto owner=reactor->Owner;
            owner->UpdatePower();
            const int boosted=owner->PowerOutput,base=reactor->GetPowerOutput();
            updateBuildingPower(reactor,1);
            owner->UpdatePower();
            check(base>0 && boosted-owner->PowerOutput==(base+1)/2,"reactor bonus applied to house output");
            tickStates();
            owner->UpdatePower();
            bool healed=false;
            for(auto u:InfantryClass::Array) if(u->Transporter && u->Type==InfantryTypeClass::Find("ENGINEER"))
                healed=u->Health==26;
            check(healed,"entrant healed inside transport");
            check(true,"all interactions counted once");
            check(ScenarioClass::SaveGame("Saved Games\\Interactions.sav",L"Building interactions"),"saved");
            TerminateProcess(GetCurrentProcess(),0);
        } else if(frame>=720) {
            std::ofstream log("interactions.log",std::ios::app);
            for(size_t i=0;i<counts.size();++i) log<<ids[i]<<" "<<counts[i]<<" / "<<expected[i]<<"\n";
            if(auto reactor=findReactor()) log<<"reactor occupants "<<reactor->Passengers.NumPassengers<<"\n";
            for(auto actor:TechnoClass::Array) if(actor->GetTechnoType()==InfantryTypeClass::Find("INIT") ||
                actor->GetTechnoType()==UnitTypeClass::Find("LTNK")) {
                log<<actor->GetTechnoType()->ID<<" mission "<<static_cast<int>(actor->CurrentMission)
                   <<" limbo "<<actor->InLimbo<<"\n";
            }
            for(auto actor:InfantryClass::Array) if(actor->Type==InfantryTypeClass::Find("SPY")) {
                auto cell=actor->GetMapCoords();
                log<<"spy mission "<<static_cast<int>(actor->CurrentMission)<<" cell "<<cell.X<<" "<<cell.Y<<"\n";
            }
            log.close();
            check(false,"all interactions counted once");
        }
    } else if(load) {
        static int first=frame;
        if(frame==first+20) {
            auto reactor=findReactor();
            check(reactor && reactor->Passengers.NumPassengers==3 && buildingPower.contains(reactor->UniqueID),
                "occupied reactor and power restored");
            check(totals()==expected,"load preserves counts without replay");
            reactor->ForceMission(Mission::Unload);
        }
        if(frame>first+20) {
            auto reactor=findReactor();
            if(reactor && reactor->Passengers.NumPassengers<3 && !buildingPower.contains(reactor->UniqueID)) {
                check(totals()==expected,"unloading clears power bonus without entry rewards");
                TerminateProcess(GetCurrentProcess(),0);
            }
            if(frame>=first+400) check(false,"reactor unload");
        }
    }
    return 0;
}
