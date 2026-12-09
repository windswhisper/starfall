#include "../../../src/Starfall.cpp"
namespace {
void check(bool ok,const char* name) {
    std::ofstream("mount.log",std::ios::app)<<(ok?"PASS ":"FAIL ")<<name<<"\n";
    if(!ok) TerminateProcess(GetCurrentProcess(),2);
}
FootClass* make(const char* id,HouseClass* owner,CellStruct cell) {
    auto type=TechnoTypeClass::Find(id);
    auto result=spawnUnit(type,owner,MapClass::Instance.GetCellAt(cell)->GetCoordsWithBridge());
    check(result!=nullptr,"placed fixture");
    return result;
}
BuildingClass* buildingAt(const char* type,HouseClass* owner,CellStruct at) {
    auto cell=MapClass::Instance.GetCellAt(at);
    check(BuildingSpawn::create(BuildingTypeClass::Find(type),owner,cell->GetCoords(),0),"place mount building");
    return cell->GetBuilding();
}
void issue(TechnoClass* source,Mission mission,AbstractClass* aim=nullptr) {
    auto target=mission==Mission::Attack?aim:nullptr;
    auto dst=mission==Mission::Move?aim:nullptr;
    EventClass command(source->Owner->ArrayIndex,TargetClass(source),mission,TargetClass(target),TargetClass(dst),TargetClass{});
    if(mission==Mission::Stop) {command.Type=EventType::Idle;command.Idle.Whom=TargetClass(source);}
    command.IsExecuted=false;
    reinterpret_cast<void(__thiscall*)(EventClass*)>(0x4C6CB0)(&command);
}
FootClass* initiate=nullptr;
CellClass* orderedGround=nullptr;
int initiateShots=0;
struct GroundFireCheck {
    FootClass* parent=nullptr;
    FootClass* gun=nullptr;
    CellClass* ground=nullptr;
    int movingSince=-1;
    FootClass* movingTarget=nullptr;
    CoordStruct moveStart{};
    void start() {
        parent=make("LTNK",HouseClass::CurrentPlayer,{74,74});
        auto installer=skills.at("install").actions.front();
        installer.mountSlot="gun";
        check(Mount::create(parent,installer),"install test gun for native fire");
        gun=UnitMount::links.rbegin()->second.child;
        installer.mountSlot="rider";installer.mountOffset={-72,0,96};
        installer.unitType.fixed=InfantryTypeClass::Find("INIT");
        check(Mount::create(parent,installer),"install Initiate on Lasher");
        initiate=UnitMount::links.rbegin()->second.child;
        ground=MapClass::Instance.GetCellAt(CellStruct{76,74});
        orderedGround=ground;
        issue(parent,Mission::Attack,ground);Mount::tick();
    }
    void observe(int frame) {
        if(movingSince<0) {
            for(auto bullet:BulletClass::Array) if(initiateShots && bullet->Owner==gun && bullet->Target==ground) {
                check(true,"outside transport mounted gun fires at ground");
                check(true,"mounted Initiate fires at Lasher ground target");
                issue(parent,Mission::Move,MapClass::Instance.GetCellAt(CellStruct{85,74}));
                check(!gun->Target && !initiate->Target,"move clears ground fire immediately");
                moveStart=parent->Location;
                movingTarget=make("MTNK",HouseClass::FindByPlayerAt(HouseClass::PlayerAtB),{78,74});
                movingTarget->ForceMission(Mission::Sleep);
                gun->RearmTimer.Stop();
                movingSince=frame;
                break;
            }
        } else {
            for(auto shot:BulletClass::Array) if(shot->Owner==gun && shot->Target==movingTarget &&
                parent->Location!=moveStart && parent->CurrentMission==Mission::Move) {
                check(true,"mounted gun fires during move");TerminateProcess(GetCurrentProcess(),0);
            }
        }
        if(frame>=450) check(false,"mounted gun fires before timeout");
    }
};
void checkTargetTypeActions(HouseClass* owner) {
    auto parent=make("MTNK",owner,{50,73});
    auto model=make("E1",owner,{54,74});
    const auto modelId=model->UniqueID;
    auto event=eventSnapshot("onkill",parent,model,parent,model,30);
    check(consumeTarget(model),"remove the original type source");

    Skill results{};
    results.id="targettypeactions";results.trigger="onkill";
    ScriptFields spawnFields{{"action","spawnunit"},{"action.unittype","Target"}};
    ScriptFields attachFields{{"action","attachunit"},{"action.unittype","Target"},{"action.slot","Left"}};
    check(readAction(results,results.id,&spawnFields) && readAction(results,results.id,&attachFields),
        "target type actions parse");
    const auto& spawn=results.actions[0];
    const auto& attach=results.actions[1];
    Objects objects{{parent->UniqueID,parent}};
    auto invalid=event;
    invalid.targetType=nullptr;
    check(!apply(spawn,invalid,parent,objects,0) && !apply(attach,invalid,parent,objects,0),
        "actions skip events without a target type");
    invalid.targetType=BuildingTypeClass::Find("GAWEAP");
    check(!apply(spawn,invalid,parent,objects,0) && !apply(attach,invalid,parent,objects,0),
        "actions reject building target types");
    check(apply(spawn,event,parent,objects,0) && event.spawned.size()==1,"spawn resolves the event type");
    auto spawned=objects.at(event.spawned.front());
    check(spawned->GetTechnoType()==event.targetType && spawned->UniqueID!=modelId,
        "spawn copies the type of a removed target");
    const auto before=UnitMount::links.size();
    check(apply(attach,event,parent,objects,0,parent->UniqueID) && UnitMount::links.size()==before+1,
        "attach resolves the event type independently of the parent");
    auto& link=UnitMount::links.rbegin()->second;
    check(link.parent==parent && link.child->GetTechnoType()==event.targetType && link.child->UniqueID!=modelId,
        "attach creates a new child of the removed target type");
    check(consumeTarget(spawned) && consumeTarget(parent),"retire target type fixtures");
    Mount::tick();
}
void checkDismantling(HouseClass* owner,const PassiveAction& installer) {
    auto parent=make("MTNK",owner,{48,70});
    auto& links=UnitMount::links;
    auto initial=links.size();
    grantToUnit(parent,PassiveGrant{{"upgradeleft"},-1});dispatch();
    check(links.size()==initial,"missing component stops INI upgrade");
    check(Mount::create(parent,installer),"install original left gun");
    auto old=links.rbegin()->second.child;
    grantToUnit(old,PassiveGrant{{"localshield","paymentondeath"},-1},true,parent);tickStates();
    auto credits=owner->Available_Money();
    removeHeldPassive(parent,"upgradeleft");
    grantToUnit(parent,PassiveGrant{{"upgradeleft"},-1});dispatch();dispatch();
    check(links.size()==initial+1 && links.rbegin()->second.slot=="left" &&
        links.rbegin()->second.child->GetTechnoType()==InfantryTypeClass::Find("E1") &&
        owner->Available_Money()==credits,"immune gun silently replaced in same slot");

    auto loose=installer;loose.mountSlot.clear();
    check(Mount::create(parent,loose),"install free vehicle");
    loose.unitType.fixed=InfantryTypeClass::Find("E1");
    check(Mount::create(parent,loose),"install first free infantry");
    auto older=links.rbegin()->first;
    check(Mount::create(parent,loose),"install second free infantry");
    auto newer=links.rbegin()->first;
    grantToUnit(parent,PassiveGrant{{"checkdismantling"},-1});dispatch();
    check(links.size()==initial+2 && !links.contains(older) && !links.contains(newer) &&
        owner->Available_Money()==credits+1,"Lua filters counts and failed sequence");
    grantToUnit(parent,PassiveGrant{{"recyclenewest"},-1});dispatch();
    check(links.size()==initial+1 && links.rbegin()->second.slot=="left","default removes latest matching attachment");
    check(Mount::create(parent,loose),"install additional gun for full removal");
    grantToUnit(parent,PassiveGrant{{"recycleall"},-1});dispatch();
    check(links.size()==initial,"Count All clears only the selected parent");
    check(consumeTarget(parent),"retire teardown fixture");Mount::tick();
    check(links.size()==initial,"teardown isolates other parents");
}
void installBuildingMount(HouseClass* owner,HouseClass* enemy,const PassiveAction& installer) {
    auto plant=buildingAt("GAPOWR",owner,{50,65});
    grantToUnit(plant,PassiveGrant{{"install"},-1});tickGains();dispatch();Mount::tick();
    auto& link=UnitMount::links.rbegin()->second;
    check(link.parent==plant && link.slot=="roof" && !Mount::create(plant,installer),"building installs via Self and reserves roof slot");
    auto roof=plant->GetCenterCoords()+CoordStruct{-48,-32,128};
    check(link.child->Location==roof && plant->GetCell()->GetBuilding()==plant,"building center and foundation preserved");
    plant->PrimaryFacing.SetCurrent(DirStruct(DirType::East));Mount::tick();
    check(link.child->Location==roof,"body anchor stays fixed while building aims");
    auto barracks=BuildingTypeClass::Find("NAHAND");
    check(canTransformUnit(plant,barracks),"occupied plant eligible for conversion");
    auto speed=barracks->SpeedType;barracks->SpeedType=SpeedType::Float;
    bool converted=transformUnit(plant,barracks);
    barracks->SpeedType=speed;
    check(!converted && link.parent==plant && link.child->IsOnMap && plant->GetCell()->GetBuilding()==plant,
        "failed building placement retains roof and foundation");
    check(transformUnit(plant,barracks),"convert building with occupied roof");
    Mount::tick();
    check(link.parent!=plant && link.parent->UniqueID==link.parentId && link.child->Location==Mount::position(link),"roof follows replacement building");

    link.parent->SetOwningHouse(enemy,false);Mount::tick();
    check(link.child->Owner==enemy,"captured building transfers child");
    link.parent->SetOwningHouse(owner,false);Mount::tick();

    auto tower=buildingAt("GTGCAN",owner,{60,65});
    auto gun=installer;gun.mountSlot.clear();gun.mountAnchor="turret";gun.mountOffset={96,0,112};
    check(Mount::create(tower,gun),"attach to gun turret");
    auto& turret=UnitMount::links.rbegin()->second;
    tower->PrimaryFacing.SetCurrent(DirStruct(DirType::North));Mount::tick();
    const auto north=turret.child->Location;
    tower->PrimaryFacing.SetCurrent(DirStruct(DirType::East));Mount::tick();
    check(turret.child->PrimaryFacing.Current()==tower->TurretFacing() && turret.child->Location==north+CoordStruct{96,96,0},"turret rotates relative to fixed foundation");
    auto target=buildingAt("GAPILL",enemy,{62,65});
    const auto threat=target->Type->ThreatPosed;
    target->Type->ThreatPosed=0;
    check(!Mount::automaticCandidate(turret.child,target),"skip zero-threat building");
    Mount::order(tower,target);Mount::tick();
    check(turret.child->Target==target,"manual attack reaches zero-threat building");
    target->Type->ThreatPosed=threat;
    auto gunID=turret.child->UniqueID;
    int lethal=tower->Health*10;
    tower->ReceiveDamage(&lethal,0,RulesClass::Instance->C4Warhead,target,true,false,enemy);
    Mount::tick();
    check(!UnitMount::links.contains(gunID),"destroying tower removes mounted gun");
}
}
DEFINE_HOOK(0x6FF66C,SF_TestMountGroundShot,6) {
    if(initiate && R->ESI<TechnoClass*>()==initiate && R->Base<AbstractClass*>(8)==orderedGround) ++initiateShots;
    return 0;
}
DEFINE_HOOK(0x55B4EB,SF_TestUnitMount,5) {
    if(GetFileAttributesA("Starfall.test")==INVALID_FILE_ATTRIBUTES) return 0;
    static DWORD soldBuilding=0,soldChild=0;
    static GroundFireCheck groundFire;
    int frame=Unsorted::CurrentFrame;
    if(groundFire.parent) {groundFire.observe(frame);return 0;}
    if(frame==35 && GetFileAttributesA("reload.flag")==INVALID_FILE_ATTRIBUTES) {
        auto owner=HouseClass::CurrentPlayer;
        {
            auto fort=make("BFRT",owner,{80,65});
            auto tank=make("MTNK",owner,{81,65});
            auto spare=make("MTNK",owner,{82,65});
            grantToUnit(fort,PassiveGrant{{"boardturret","unloadturret"},-1});
            tank->Health=100;
            for(auto passenger:{tank,spare}) {
                passenger->Limbo();fort->EnterAsPassenger(passenger);passenger->Transporter=fort;
                fort->EnteredOpenTopped(passenger);
            }
            dispatch();
            check(UnitMount::mounted(tank) && tank->Health==100 && !tank->Transporter && tank->IsOnMap &&
                  !tank->InOpenToppedTransport,"first boarded tank becomes the same live mounted unit");
            check(!UnitMount::mounted(spare) && fort->Passengers.NumPassengers==1 && fort->Passengers.FirstPassenger==spare &&
                  spare->Transporter==fort,"full slot keeps the second tank aboard");
            auto victim=static_cast<UnitClass*>(UnitTypeClass::Find("MTNK")->CreateObject(HouseClass::FindByPlayerAt(HouseClass::PlayerAtB)));
            check(victim && UnitMount::links.at(tank->UniqueID).shareExperience,"shared attachment parsed");
            auto score=owner->PointTotal;
            victim->RegisterDestruction(fort);
            auto points=owner->PointTotal-score;
            float gain=fort->Veterancy.Veterancy;
            check(gain>0 && points>0,"parent baseline");
            fort->Veterancy.Reset();score=owner->PointTotal;
            victim->RegisterDestruction(tank);
            std::ofstream("mount.log",std::ios::app)<<"expected "<<gain<<" score "<<points<<" parent "<<fort->Veterancy.Veterancy
                <<" child "<<tank->Veterancy.Veterancy<<" score "<<owner->PointTotal-score<<" cost "<<fort->GetTechnoType()->GetActualCost(owner)<<"\n";
            check(fort->Veterancy.Veterancy==gain && tank->Veterancy.Veterancy==gain &&
                owner->PointTotal-score==points,"shared kill awards parent once and preserves score");
            auto type=tank->GetTechnoType();
            const bool trained=type->Trainable;
            type->Trainable=false;
            fort->Veterancy.Reset();tank->Veterancy.Reset();
            victim->RegisterDestruction(tank);Mount::tick();
            check(fort->Veterancy.Veterancy==gain && tank->Veterancy.Veterancy==0,"untrainable child transfers experience");
            type->Trainable=trained;
            fort->Veterancy.SetElite();Mount::tick();
            check(tank->Veterancy.IsElite(),"mounted child follows parent elite");
            victim->UnInit();
            capture("onkill",fort,spare,fort,spare,0);dispatch();
            check(!UnitMount::mounted(tank) && tank->IsOnMap && !tank->InLimbo && tank->Health==100 &&
                  tank->GetMapCoords()!=fort->GetMapCoords() && !tank->Transporter,"detach releases the original tank beside its carrier");
        }
        auto parent=make("MTNK",owner,{55,62});
        auto dummy=make("MTNK",HouseClass::FindByPlayerAt(HouseClass::PlayerAtB),{57,62});
        dummy->Health=dummy->EstimatedHealth=16000;
        check(skills.contains("install"),"registered result");
        grantToUnit(parent,PassiveGrant{{"install"},-1});tickGains();dispatch();
        auto& links=UnitMount::links;
        check(links.size()==1,"installation via gained passive");
        auto a=skills.at("install").actions.front();
        check(Mount::create(parent,a) && !Mount::create(parent,a) && links.size()==2,"two slots and full rejection");
        auto child=links.begin()->second.child;
        auto& l=links.begin()->second;
        check(l.slot=="left" && l.parent==parent,"ordered slots");
        auto second=std::next(links.begin())->second.child;
        check(consumeTarget(second),"child removed independently");
        auto named=a;named.mountSlot.clear();named.mountNode="right";
        named.shareExperience=true;
        check(Mount::create(parent,named),"vacated named slot reused");
        auto shared=links.rbegin()->second.child;
        parent->Veterancy.SetElite();Mount::tick();
        check(!l.shareExperience && child->Veterancy.IsRookie() && shared->Veterancy.IsElite(),"independent and shared slots coexist");
        parent->Veterancy.Reset();Mount::tick();
        check(!Mount::create(parent,a),"named install reserves automatic slot");
        Mount::order(parent,dummy);Mount::tick();
        check(child->Target==dummy,"child follows explicit parent attack");
        auto ground=MapClass::Instance.GetCellAt(CellStruct{56,64});
        issue(parent,Mission::Attack,ground);Mount::tick();
        check(child->Target==ground && l.groundOrder==ground->MapCoords,"mount follows synchronized ground attack");
        issue(parent,Mission::Stop);Mount::tick();
        check(!child->Target && l.groundOrder.X<0 && !l.ordered,"stop interrupts ground attack immediately");
        issue(parent,Mission::Attack,dummy);Mount::tick();
        issue(parent,Mission::Move,ground);Mount::tick();
        check(!child->Target && !l.ordered,"move interrupts unit attack immediately");
        Mount::order(parent,nullptr);
        check(!l.ordered && Mount::acquire(child),"child finds enemy independently");
        ForceMove::Spec launch;
        launch.height=384;launch.duration=2;
        check(ForceMove::start(parent,launch,parent->Location),"parent launch");
        ForceMove::motions.at(parent->UniqueID).elapsed=1;
        Mount::tick();
        check(child->IsInAir() && l.trackerIndex>=0 && child->Location==Mount::position(l),"child follows parent into air targeting grid");
        ForceMove::forget(parent->UniqueID);Mount::tick();
        check(!child->IsInAir() && l.trackerIndex==-1,"landing releases air registration");
        auto controller=make("YURI",dummy->Owner,{62,62});
        check(controller->CaptureManager && !controller->CaptureManager->CanCapture(child) &&
            !controller->CaptureManager->CaptureUnit(child),"mounted unit rejects mind control");
        parent->PrimaryFacing.SetCurrent(DirStruct(DirType::East));Mount::tick();
        check(child->PrimaryFacing.Current()==parent->PrimaryFacing.Current() && child->Location==Mount::position(l) && !child->Destination,"turn tracks physical coordinates");
        check(!grantToUnit(child,PassiveGrant{{"localshield"},-1}) && grantToUnit(child,PassiveGrant{{"localshield"},-1},true,parent),"parent-only grants");
        grantToUnit(parent,PassiveGrant{{"parentbuff","skipme","shield"},-1});tickStates();
        check(std::abs(child->FirepowerMultiplier-1.5)<0.01 && std::abs(child->ArmorMultiplier-1.0)<0.01 &&
            multiShotSettings(child,dummy).count==1,"filtered state inheritance");
        auto damage=[&](){int amount=20;child->ReceiveDamage(&amount,0,RulesClass::Instance->C4Warhead,dummy,false,false,dummy->Owner);};
        auto hp=child->Health;
        removeHeldPassive(parent,"shield");tickStates();damage();check(child->Health==hp,"child immunity survives parent loss");
        grantToUnit(parent,PassiveGrant{{"shield"},-1});removeHeldPassive(child,"localshield");tickStates();damage();
        check(child->Health==hp,"parent immunity survives exclusion");
        removeHeldPassive(parent,"shield");tickStates();damage();
        check(child->Health<hp,"damage resumes when both immunities end");
        check(!HouseClass::CurrentPlayer->Defeated,"live owner");
        checkDismantling(owner,a);
        checkTargetTypeActions(owner);
        auto plane=make("ORCA",owner,{60,62});
        for(int i=0;i<4;++i) check(Mount::create(plane,a),"aircraft slot");
        check(!Mount::create(plane,a),"four slots and full rejection");
        auto free=a;free.mountSlot.clear();free.mountOffset={92,-98,36};free.transportFire=false;
        check(Mount::create(parent,free),"free mount on full parent");
        auto silent=links.rbegin()->second.child;
        auto carrier=make("BFRT",owner,{56,62});check(carrier->GetTechnoType()->OpenTopped,"open carrier");
        parent->Limbo();carrier->EnterAsPassenger(parent);parent->Transporter=carrier;
        Mount::order(carrier,dummy);
        child->RearmTimer.Stop();int firedBefore=dummy->Health;
        std::set<DWORD> old;for(auto b:BulletClass::Array) old.insert(b->UniqueID);
        Mount::tick();
        bool fired=false;for(auto b:BulletClass::Array) if(!old.contains(b->UniqueID) && b->Owner==child) fired=true;
        check(fired || dummy->Health<firedBefore,"transport fires");
        check(child->RearmTimer.GetTimeLeft()>0,"transport respects weapon rearm");
        for(auto b:BulletClass::Array) check(old.contains(b->UniqueID) || b->Owner!=silent,"disabled mount holds fire");
        check(carrier->Passengers.NumPassengers==1 && child->InLimbo,"one seat and hidden child");
        issue(carrier,Mission::Attack,ground);child->RearmTimer.Stop();
        Mount::tick();
        bool hitGround=false;
        for(auto bullet:BulletClass::Array) if(bullet->Owner==child && bullet->Target==ground) hitGround=true;
        check(hitGround && child->RearmTimer.GetTimeLeft()>0,"transport mount fires at ordered ground cell");
        issue(carrier,Mission::Stop);Mount::tick();
        check(!child->Target && !l.ordered && l.groundOrder.X<0,"carrier stop interrupts virtual passenger");
        carrier->Passengers.RemoveFirstPassenger();parent->Transporter=nullptr;
        check(parent->Unlimbo(MapClass::Instance.GetCellAt(CellStruct{55,62})->GetCoords(),DirType::East),"parent unload");
        Mount::tick();check(!child->InLimbo && child->Location==Mount::position(l),"unload restores mount");
        parent->SetOwningHouse(dummy->Owner,false);Mount::tick();
        check(child->Owner==dummy->Owner,"child follows capture");
        parent->SetOwningHouse(owner,false);Mount::tick();
        parent->Limbo();carrier->EnterAsPassenger(parent);parent->Transporter=carrier;
        Mount::order(carrier,dummy);Mount::tick();
        installBuildingMount(owner,dummy->Owner,a);
        auto& roof=links.rbegin()->second;
        issue(roof.parent,Mission::Attack,MapClass::Instance.GetCellAt(CellStruct{52,65}));
        check(ScenarioClass::SaveGame("Saved Games\\UnitMount.sav",L"UnitMount"),"mounted save");
    }
    if(frame==42) {
        Mount::bindLoaded();auto& links=UnitMount::links;
        check(links.size()==8 && links.begin()->second.parent && links.begin()->second.child,"restored slots and references");
        auto& l=links.begin()->second;
        check(!l.shareExperience && std::next(links.begin())->second.shareExperience,"sharing flags survive load");
        auto p=static_cast<FootClass*>(l.parent);
        auto carrier=p->Transporter;
        check(carrier && carrier->Passengers.NumPassengers==1 && l.child->InLimbo &&
            l.carrierId==carrier->UniqueID && l.ordered && l.orderId==l.ordered->UniqueID,"transport and attack order survived save");
        auto newest=std::find_if(links.rbegin(),links.rend(),[&](const auto& pair){return pair.second.parent==p;});
        check(newest!=links.rend() && newest->second.slot.empty(),"free gun is newest after save");
        auto newestId=newest->first;
        auto remove=skills.at("recyclenewest").actions.front();
        Event event{};event.holder=carrier->UniqueID;
        Objects objects{{p->UniqueID,p},{carrier->UniqueID,carrier}};
        check(apply(remove,event,carrier,objects,0,p->UniqueID) && !links.contains(newestId) &&
            carrier->Passengers.NumPassengers==1 && p->Transporter==carrier,"recycle last installed gun inside saved transport");
        carrier->Passengers.RemoveFirstPassenger();p->Transporter=nullptr;
        check(p->Unlimbo(MapClass::Instance.GetCellAt(CellStruct{55,62})->GetCoords(),DirType::East),"unload saved passenger");
        Mount::tick();
        check(!l.child->InLimbo && l.child->Location==Mount::position(l),"saved attachment emerges");
        check(consumeTarget(p),"parent silently removed");Mount::tick();
        check(links.size()==5,"parent removal");
        auto& roof=links.rbegin()->second;
        check(roof.parent && roof.parent->WhatAmI()==AbstractType::Building &&
            roof.slot=="roof" && roof.child->Location==Mount::position(roof),"saved building roof restored");
        check(roof.groundOrder==CellStruct{52,65} && roof.child->Target==MapClass::Instance.GetCellAt(roof.groundOrder),"ground order survives save");
        soldBuilding=roof.parentId;soldChild=roof.child->UniqueID;
        roof.parent->Sell(-1);
    }
    if(frame>42) {
        if(UnitMount::links.size()==4 && !UnitMount::links.contains(soldChild)) {
            bool retired=true;
            for(auto unit:TechnoClass::Array)
                if(alive(unit) && (unit->UniqueID==soldBuilding || unit->UniqueID==soldChild)) retired=false;
            check(retired,"sold building clears child");
            groundFire.start();
        }
        if(frame>=400) check(false,"building sale completed in time");
    }
    return 0;
}
