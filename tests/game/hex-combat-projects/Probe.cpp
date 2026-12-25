#include "../../../src/Starfall.cpp"
#include <IsometricTileTypeClass.h>
#include "../../../modules/ArtSp/TrailTexture.h"

namespace {
DWORD trooperId=0,controllerId=0,controlledId=0,zeppelinId=0,lastStandAttackerId=0;
double zeppelinBaseSpeed=1.0;
std::array<std::pair<DWORD,int>,2> rocketeerTargets{};
std::array<std::pair<DWORD,int>,2> rocketeerAirTargets{};

void check(bool ok,const char* message) {
    std::ofstream("hex-combat-projects.log",std::ios::app)<<(ok?"PASS ":"FAIL ")<<message<<'\n';
    if(!ok) TerminateProcess(GetCurrentProcess(),2);
}

void settle() {tickGains();dispatch();tickStates();}

TechnoClass* place(const char* id,HouseClass* owner,CellStruct center,bool water=false) {
    auto type=TechnoTypeClass::Find(id);
    check(type!=nullptr,"fixture type available");
    auto unit=static_cast<TechnoClass*>(type->CreateObject(owner));
    check(unit!=nullptr,"fixture object allocated");
    for(int radius=0;radius<=50;++radius) {
        if(!water && radius>6) break;
        for(int y=-radius;y<=radius;++y) for(int x=-radius;x<=radius;++x) {
            if(std::max(std::abs(x),std::abs(y))!=radius) continue;
            CellStruct site{static_cast<short>(center.X+x),static_cast<short>(center.Y+y)};
            auto cell=MapClass::Instance.TryGetCellAt(site);
            if(!cell || !MapClass::Instance.IsWithinUsableArea(site,false) || (cell->LandType==LandType::Water)!=water) continue;
            if(!water && !BuildingSpawn::available(BuildingTypeClass::Find("NALASR"),owner,site)) continue;
            if(!unit->Unlimbo(cell->GetCoords(),DirType::North)) continue;
            unit->QueueMission(Mission::Sleep,false);unit->NextMission();
            return unit;
        }
    }
    check(false,"fixture map placement");
    return nullptr;
}

TechnoClass* find(DWORD id) {
    for(auto unit:TechnoClass::Array) if(alive(unit) && unit->UniqueID==id) return unit;
    return nullptr;
}

void checkAnimation(const char* file,const char* id,TechnoClass* unit,const char* message) {
    if(GetFileAttributesA(file)==INVALID_FILE_ATTRIBUTES) return;
    const auto type=AnimTypeClass::Find(id);
    int count=0;
    for(auto anim:AnimClass::Array) if(anim && anim->Type==type && anim->OwnerObject==unit && !anim->TimeToDie) ++count;
    check(unit && type && count==1,message);
}

void checkGroundAnimation(const char* id,CellStruct cell,const char* message) {
    const auto type=AnimTypeClass::Find(id);
    int count=0;
    for(auto anim:AnimClass::Array) {
        if(anim && anim->Type==type && !anim->OwnerObject && !anim->TimeToDie && CellClass::Coord2Cell(anim->Location)==cell) ++count;
    }
    check(type && count==1,message);
}

void grant(HouseClass* owner,const char* country,const char* id,Research::Rarity rarity) {
    const auto index=Research::grantNamed(owner->ArrayIndex,country,id);
    check(index>=0 && Research::options[index].rarity==rarity,id);
    settle();
}

void lethal(TechnoClass* source,TechnoClass* victim) {
    int damage=100000;
    victim->ReceiveDamage(&damage,0,WarheadTypeClass::Find("AP"),source,false,false,source->Owner);
    settle();
}

BulletClass* fire(TechnoClass* shooter,TechnoClass* target) {
    shooter->SetTarget(target);
    shooter->RearmTimer.Stop();
    auto facing=shooter->GetTargetDirection(target);
    shooter->PrimaryFacing.SetCurrent(facing);shooter->SecondaryFacing.SetCurrent(facing);
    auto bullet=shooter->Fire(target,0);
    check(bullet!=nullptr,"native projectile launched");
    shooter->SetTarget(nullptr);
    return bullet;
}

void rocketeers(HouseClass* owner,HouseClass* foe) {
    grant(owner,"Americans","sf_hx_heavyrocketeer",Research::Rarity::Rare);
    const auto cannon=WeaponTypeClass::Find("105mm");
    const auto originalProjectile=BulletTypeClass::Find("InvisibleLow");
    check(cannon && cannon->Projectile && !cannon->Projectile->Inviso,"ordinary 105mm still has the visible shell");
    check(originalProjectile && !originalProjectile->AA,"shared InvisibleLow remains ground-only");
    for(int rank:{0,2}) {
        const short x=static_cast<short>(60+rank*3);
        auto rocketeer=place("JUMPJET",owner,{x,70});
        auto target=place("MTNK",foe,{x,72});
        auto air=static_cast<UnitClass*>(place("ZEP",foe,{x,71}));
        auto flight=locomotion_cast<JumpjetLocomotionClass*>(air->Locomotor);
        check(flight!=nullptr,"Kirov uses jumpjet locomotion");
        flight->State=JumpjetLocomotionClass::Hovering;
        flight->CurrentHeight=flight->Height;
        air->SetHeight(flight->Height);
        // Cell-spread warheads find airborne targets through the aircraft tracker.
        AircraftTrackerClass::Instance.Add(air);
        rocketeer->Veterancy.Veterancy=static_cast<float>(rank);
        settle();
        const auto weapon=rocketeer->GetWeapon(0)->WeaponType;
        check(weapon && weapon!=cannon && weapon->Projectile==BulletTypeClass::Find("SF_HX_RocketeerProj") &&
            weapon->Projectile->Inviso && !weapon->Projectile->Arcing && weapon->Projectile->AA && weapon->Projectile->AG &&
            weapon->Projectile->SubjectToCliffs==originalProjectile->SubjectToCliffs &&
            weapon->Projectile->SubjectToElevation==originalProjectile->SubjectToElevation &&
            weapon->Projectile->SubjectToWalls==originalProjectile->SubjectToWalls && weapon->Damage==cannon->Damage &&
            weapon->ROF==cannon->ROF && weapon->Range==cannon->Range && weapon->Warhead==cannon->Warhead,
            "Heavy Rocketeer uses a non-arcing invisible 105mm at both ranks");
        rocketeerTargets[rank/2]={target->UniqueID,target->Health};
        fire(rocketeer,target);
        rocketeer->RearmTimer.Stop();
        const auto error=rocketeer->GetFireError(air,0,true);
        check(air->IsInAir() && error!=FireError::ILLEGAL && error!=FireError::CANT,"Heavy Rocketeer can target a Kirov in flight");
        rocketeerAirTargets[rank/2]={air->UniqueID,air->Health};
        fire(rocketeer,air);
    }
}

void spider(HouseClass* owner,TechnoClass* enemy) {
    check(Research::grantNamed(owner->ArrayIndex,"Americans","sf_hx_trojanspider")<0,"Trojan Spider is Soviet only");
    grant(owner,"Russians","sf_hx_trojanspider",Research::Rarity::Common);
    auto& passive=skills.at("sf_hx_trojanspider_p");
    check(passive.chance==40,"Trojan Spider rolls 40 percent");
    passive.chance=100;
    auto drones=[&]() {
        int count=0;
        for(auto u:UnitClass::Array) if(alive(u) && u->Owner==owner && u->Type==UnitTypeClass::Find("DRON")) ++count;
        return count;
    };
    const int before=drones();
    auto vehicle=place("MTNK",owner,{45,60});
    settle();lethal(enemy,vehicle);
    check(drones()==before+1,"Trojan Spider spawns one Terror Drone for a destroyed ground vehicle");
}

void multiPoint(HouseClass* owner,HouseClass* foe) {
    grant(owner,"Americans","sf_hx_multipointstrike",Research::Rarity::Rare);
    auto target=place("MTNK",foe,{64,63});
    place("MTNK",foe,{65,63});place("MTNK",foe,{64,64});
    for(const char* type:{"ORCA","BEAG"}) {
        auto aircraft=place(type,owner,{62,63});
        settle();
        auto shot=fire(aircraft,target);
        check(shot->WeaponType && splitTargets.contains(aircraft->UniqueID),"aircraft takes multi-shot path");
        const auto& branches=splitTargets.at(aircraft->UniqueID).branches;
        check(branches.size()==2 && branches[0] && branches[1] && branches[0]!=branches[1],"two distinct additional targets");
    }
    check(true,"Intruder and Black Eagle shoot two additional enemies");
}

void conch(HouseClass* owner,HouseClass* foe) {
    for(const CellStruct site: {CellStruct{74,64},CellStruct{76,64}}) {
        auto water=MapClass::Instance.GetCellAt(site);
        for(int i=0;i<IsometricTileTypeClass::Array.Count;++i) {
            water->IsoTileTypeIndex=i;
            if(water->Tile_Is_Water()) break;
        }
        water->SlopeIndex=0;
        water->RecalcAttributes(-1);
        check(water->LandType==LandType::Water,"fixture makes a water lane");
    }
    auto ship=place("HYD",owner,{74,64},true);
    auto target=place("HYD",foe,{76,64},true);
    auto regular=fire(ship,target);
    const auto baseDamage=regular->Health,baseDelay=ship->RearmTimer.GetTimeLeft();
    regular->UnInit();
    check(baseDamage>0 && baseDelay>0,"Sea Scorpion has baseline damage and rearm");
    grant(owner,"Russians","sf_hx_magicconch",Research::Rarity::Epic);
    auto boosted=fire(ship,target);
    const auto it=VisualScale::projectiles.find(boosted->UniqueID);
    const int scale=it==VisualScale::projectiles.end()?100:it->second;
    const int rearm=ship->RearmTimer.GetTimeLeft();
    check(scale>100 && scale<=400 && std::abs(boosted->Health-baseDamage*scale/100.0)<=1 &&
        std::abs(rearm-baseDelay*(1+(scale-100)/200.0))<=1,
        "Sea Scorpion rolls correlated damage, scale and rearm for this shot");
}

int wakePixels(TechnoClass* ship) {
    auto tactical=TacticalClass::Instance;
    const auto saved=tactical->TacticalPos;
    Point2D center{210,130};
    tactical->TacticalPos=TacticalClass::CoordsToScreen(ship->Location)-center;
    RectangleStruct view{0,0,420,260};
    auto surface=GameCreate<BSurface>(420,260);
    surface->Fill(0);
    ArtSp::MotionTrails::draw(surface,view,Unsorted::CurrentFrame);
    int lit=0;
    for(int y=0;y<260;++y) for(int x=0;x<420;++x) {
        Point2D p{x,y};
        if(surface->GetPixel(&p)) ++lit;
    }
    GameDelete(surface);
    tactical->TacticalPos=saved;
    return lit;
}

void airship(HouseClass* owner) {
    auto ship=place("ZEP",owner,{68,68});
    auto flight=locomotion_cast<JumpjetLocomotionClass*>(static_cast<UnitClass*>(ship)->Locomotor);
    check(flight!=nullptr,"Kirov boost fixture uses jumpjet locomotion");
    flight->State=JumpjetLocomotionClass::Hovering;
    flight->CurrentHeight=flight->Height;
    ship->SetHeight(flight->Height);
    AircraftTrackerClass::Instance.Add(ship);
    zeppelinId=ship->UniqueID;
    zeppelinBaseSpeed=*statFields(ship)[0];
    grant(owner,"Russians","sf_hx_jetboost",Research::Rarity::Rare);
    MapClass::Instance.Reveal(owner);
    const auto& trails=skills.at("sf_hx_jetboost_buff").motionTrails;
    check(trails.size()==1 && trails[0].style.texture && trails[0].style.texture->frameCount()>1 &&
        trails[0].flh.X<0 && trails[0].style.jetLength>0,"Kirov boost uses animated exhaust texture");
    check(!wakePixels(ship),"no exhaust before deploy");
    const int index=ActiveSkills::deploySkill(ship);
    check(index>=0,"Kirov deploy skill is available");
    EventClass command(owner->ArrayIndex,EventType::Deploy);
    command.Deploy.Whom=TargetClass(ship);
    auto execute=reinterpret_cast<void(__thiscall*)(EventClass*)>(0x4C6CB0);
    execute(&command);settle();
    const auto& spec=ActiveSkills::specs[index];
    check(std::abs(*statFields(ship)[0]-zeppelinBaseSpeed*1.5)<1e-6 &&
        ActiveSkills::remaining(ship,spec)==300 &&
        !ActiveSkills::execute(owner->ArrayIndex,index,zeppelinId,0,ship->GetMapCoords()),
        "Kirov deploy grants speed and respects its cooldown");
}

void bruteKills(HouseClass* owner,HouseClass* foe) {
    auto attacker=place("BRUTE",owner,{63,65});
    auto own=place("BRUTE",owner,{64,65});
    grant(owner,"YuriCountry","sf_hx_biocrisis",Research::Rarity::Rare);
    grant(owner,"YuriCountry","sf_hx_scavenger",Research::Rarity::Common);
    auto countBrutes=[&]() {
        int count=0;
        for(auto u:InfantryClass::Array)
            if(alive(u) && u->Owner==owner && u->Type==InfantryTypeClass::Find("BRUTE")) ++count;
        return count;
    };
    const int before=countBrutes(),health=UnitHealth::read(attacker).maximum;
    const auto ownId=own->UniqueID;
    lethal(attacker,own);
    check(!find(ownId),"Last Stand cannot save a native Brute");
    check(countBrutes()==before-1 && UnitHealth::read(attacker).maximum==health+50,
        "Scavenger grants one bonus without Biocrisis replacing the fallen Brute");

    const auto allies=owner->Allies,otherAllies=foe->Allies;
    owner->Allies.Add(foe);foe->Allies.Add(owner);
    auto ally=place("BRUTE",foe,{63,66});
    const auto allyId=ally->UniqueID;
    lethal(attacker,ally);
    owner->Allies=allies;foe->Allies=otherAllies;
    check(!find(allyId) && countBrutes()==before-1,"Biocrisis ignores allied Brute kills");
    lethal(attacker,place("BRUTE",foe,{64,66}));
    check(countBrutes()==before,"Biocrisis spawns one Brute for an enemy Brute kill");
}

void beginLastStand(HouseClass* owner,TechnoClass* enemy) {
    check(Research::grantNamed(owner->ArrayIndex,"Russians","sf_hx_laststand")<0,"Last Stand is Yuri only");
    grant(owner,"YuriCountry","sf_hx_laststand",Research::Rarity::Common);
    auto infantry=place("E2",owner,{51,59});
    trooperId=infantry->UniqueID;
    lastStandAttackerId=enemy->UniqueID;
    auto& chance=skills.at("sf_hx_laststand_p").scriptParams.at("chance");
    check(chance=="60","Last Stand rolls 60 percent");
    chance="100";
    grantToUnit(infantry,PassiveGrant{{"sf_hx_legacy_buff"},-1});
    settle();
    lethal(enemy,infantry);
    check(find(trooperId)==infantry,"lethal damage is blocked until the safe transform");
    // The released GI must be out of range of the first transformed unit.
    auto controller=place("YURI",owner,{51,51});
    auto controlled=place("E1",enemy->Owner,{52,51});
    controllerId=controller->UniqueID;controlledId=controlled->UniqueID;
    check(controller->CaptureManager && controller->CaptureManager->CaptureUnit(controlled),
        "Yuri Clone controls a unit before transformation");
    settle();lethal(enemy,controller);
}
}

DEFINE_HOOK(0x55B4EB,SF_TestHexCombatProjects,5) {
    if(GetFileAttributesA("Starfall.test")==INVALID_FILE_ATTRIBUTES) return 0;
    const int frame=Unsorted::CurrentFrame;
    if(frame==30) {
        Research::ensureReady();
        auto owner=HouseClass::FindByPlayerAt(HouseClass::PlayerAtA);
        auto foe=HouseClass::FindByPlayerAt(HouseClass::PlayerAtB);
        auto enemy=place("MTNK",foe,{47,59});
        spider(owner,enemy);
        multiPoint(owner,foe);
        conch(owner,foe);
        airship(owner);
        beginLastStand(owner,enemy);
        rocketeers(owner,foe);
    } else if(frame==34) {
        auto ship=find(zeppelinId);
        check(ship && wakePixels(ship)>30,"Kirov boost draws a jet while hovering");
        ship->SetDestination(MapClass::Instance.GetCellAt(CellStruct{83,53}),true);
        ship->QueueMission(Mission::Move,true);
        for(const auto& [id,health]:rocketeerTargets) {
            const auto target=find(id);
            check(target && target->Health<health,"Heavy Rocketeer cannon hits without a traveling shell");
        }
        for(const auto& [id,health]:rocketeerAirTargets) {
            const auto target=find(id);
            check(target && target->Health<health,"Heavy Rocketeer cannon damages an airborne unit without a traveling shell");
        }
        checkAnimation("hxgather.shp","HXGATHER",find(trooperId),"Last Stand plays one gather animation during the delay");
    } else if(frame==52) {
        auto infantry=find(trooperId);
        auto enemy=find(lastStandAttackerId);
        check(infantry && enemy && infantry->GetTechnoType()==InfantryTypeClass::Find("E2"),"Last Stand waits before its scheduled transformation");
        lethal(enemy,infantry);
        check(find(trooperId)==infantry,"Last Stand blocks another lethal hit during the delay");
    } else if(frame==54) {
        auto brute=find(trooperId);
        check(brute && brute->GetTechnoType()==InfantryTypeClass::Find("BRUTE") &&
            brute->Health==UnitHealth::read(brute).maximum && ownsPassive(brute,"sf_hx_legacy_buff"),
            "transformed Brute has full health and retains the original buff");
        auto foe=HouseClass::FindByPlayerAt(HouseClass::PlayerAtB);
        lethal(place("MTNK",foe,{49,59}),brute);
        check(!find(trooperId),"Yuri infantry converts with full health and buffs, and Brute cannot convert again");
        const auto controller=find(controllerId),controlled=find(controlledId);
        check(controller && controller->GetTechnoType()==InfantryTypeClass::Find("BRUTE") &&
            !controller->CaptureManager && controlled && controlled->Owner==foe,
            "transformed Yuri Clone releases its controlled units");
        bruteKills(controller->Owner,foe);
    } else if(frame==65 && GetFileAttributesA("hxreborn.shp")!=INVALID_FILE_ATTRIBUTES) {
        auto enemy=find(lastStandAttackerId);
        check(enemy!=nullptr,"rebirth attacker is available");
        auto owner=HouseClass::FindByPlayerAt(HouseClass::PlayerAtA);
        auto vehicle=place("MTNK",owner,{45,62});
        const auto oldId=vehicle->UniqueID;
        grantToUnit(vehicle,PassiveGrant{{"sf_hx_enemyrebirthone"},-1});
        settle();lethal(enemy,vehicle);
        auto type=AnimTypeClass::Find("HXREBORN");
        bool found=false;
        for(auto anim:AnimClass::Array) {
            if(!anim || anim->Type!=type || !anim->OwnerObject || anim->TimeToDie) continue;
            auto unit=abstract_cast<TechnoClass*>(anim->OwnerObject);
            if(alive(unit) && unit->Owner==owner && unit->UniqueID!=oldId && unit->GetTechnoType()==UnitTypeClass::Find("MTNK")) found=true;
        }
        check(type && found,"Rebirth plays its animation on the successfully spawned tank");
    } else if(frame==75 && GetFileAttributesA("hxsplit.shp")!=INVALID_FILE_ATTRIBUTES) {
        auto enemy=find(lastStandAttackerId);
        check(enemy!=nullptr,"split attacker is available");
        auto owner=HouseClass::FindByPlayerAt(HouseClass::PlayerAtA);
        auto vehicle=place("HTNK",owner,{58,61});
        const auto cell=vehicle->GetMapCoords();
        auto countTanks=[&]() {
            int count=0;
            for(auto unit:UnitClass::Array) if(alive(unit) && unit->Owner==owner && unit->Type==UnitTypeClass::Find("HTNK")) ++count;
            return count;
        };
        const int before=countTanks();
        skills.at("sf_hx_enemysplitdeath").chance=100;
        grantToUnit(vehicle,PassiveGrant{{"sf_hx_enemysplitdeath"},-1});
        settle();lethal(enemy,vehicle);
        check(countTanks()==before+1,"split produces two smaller copies");
        checkGroundAnimation("HXSPLIT",cell,"successful split plays once at the death cell");
    } else if(frame==85 && GetFileAttributesA("hxrancor.shp")!=INVALID_FILE_ATTRIBUTES) {
        auto enemy=find(lastStandAttackerId);
        check(enemy!=nullptr,"rancor attacker is available");
        auto owner=HouseClass::FindByPlayerAt(HouseClass::PlayerAtB);
        auto attacker=place("MTNK",HouseClass::FindByPlayerAt(HouseClass::PlayerAtA),{50,59});
        auto vehicle=place("HTNK",owner,{48,59});
        const auto cell=vehicle->GetMapCoords();
        grantToUnit(vehicle,PassiveGrant{{"sf_hx_enemyrancorform"},-1});
        settle();lethal(attacker,vehicle);
        check(ownsPassive(enemy,"sf_hx_enemyrancorbuff"),"rancor still grants the nearby ally its buff");
        checkGroundAnimation("HXRANCOR",cell,"rancor plays once at the death cell");
    } else if(frame==118) {
        auto ship=find(zeppelinId);
        check(ship && ship->IsInAir() && ship->GetMapCoords().X>68 && wakePixels(ship)>30,
            "Kirov boost keeps its jet in flight");
    } else if(frame==151) {
        auto ship=find(zeppelinId);
        check(ship && std::abs(*statFields(ship)[0]-zeppelinBaseSpeed)<1e-6,
            "Kirov speed expires after 120 frames");
    } else if(frame==168) {
        auto ship=find(zeppelinId);
        check(ship && !wakePixels(ship),"Kirov jet fades after boost ends");
        TerminateProcess(GetCurrentProcess(),0);
    }
    return 0;
}
