#include "../../../src/Starfall.cpp"

namespace {
void check(bool ok,const char* message) {
    std::ofstream("hex-promotions.log",std::ios::app)<<(ok?"PASS ":"FAIL ")<<message<<'\n';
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

void kill(TechnoClass* killer,TechnoClass* victim) {
    int damage=10000;
    victim->ReceiveDamage(&damage,0,WarheadTypeClass::Find("AP"),killer,true,false,killer->Owner);
    settle();
}

void promotions(HouseClass* owner) {
    auto unit=place("E1",owner);
    auto speed=statFields(unit)[0];
    check(speed!=nullptr,"infantry speed is adjustable");
    const auto baseSpeed=*speed;
    const auto credits=owner->Available_Money();
    const int reward=unit->GetTechnoType()->Cost*3/10;
    grant(owner,"sf_hx_diligenttraining",Research::Rarity::Common);
    grant(owner,"sf_hx_homecoming",Research::Rarity::Rare);
    check(experienceState.contains(unit->UniqueID) && experienceState.at(unit->UniqueID)==0.5,"experience gain is halved");
    for(int rank:{1,2}) {
        unit->Health=1;
        unit->Veterancy.Veterancy=static_cast<float>(rank);
        settle();
        check(unit->Health==UnitHealth::read(unit).maximum && owner->Available_Money()==credits+rank*reward &&
            std::abs(unitFactor(unit->UniqueID,fireRateBase,fireRateState)-(1+0.25*rank))<1e-6 &&
            std::abs(*speed-baseSpeed*(1+0.15*rank))<1e-6,"promotion reward at each rank");
    }
    check(true,"promotions heal, stack permanent perks, and pay the base cost share");
}

void ivanThrow(HouseClass* owner,HouseClass* foe) {
    auto ivan=place("IVAN",owner),otherIvan=place("IVAN",foe);
    grant(owner,"sf_hx_ivanthrow",Research::Rarity::Rare);
    auto weapon=ivan->GetWeapon(0)->WeaponType;
    check(string(weapon->ID)=="SF_HX_IvanThrowBomb" && weapon->Range==5*256 && weapon->Projectile->Arcing,"Ivan receives a five-cell arcing weapon");
    auto target=place("MTNK",foe);
    const auto site=ivan->GetMapCoords();
    CellStruct fiveAway{short(site.X+5),site.Y};
    target->SetLocation(MapClass::Instance.GetCellAt(fiveAway)->GetCoords());
    ivan->SetTarget(target);
    ivan->PrimaryFacing.SetCurrent(ivan->GetTargetDirection(target));
    ivan->RearmTimer.Stop();
    auto bullet=ivan->Fire(target,0);
    check(bullet!=nullptr,"Ivan throws a native bomb projectile");
    auto point=target->GetCoords();
    bullet->SetLocation(point);bullet->Detonate(point);bullet->UnInit();
    check(target->AttachedBomb!=nullptr,"Ivan attaches a bomb at five cells");
    grant(owner,"sf_hx_fireworks",Research::Rarity::Rare);
    grant(foe,"sf_hx_fireworks",Research::Rarity::Rare);
    grant(foe,"sf_hx_ivanthrow",Research::Rarity::Rare);
    for(auto unit:{ivan,otherIvan}) for(int rank:{0,2}) {
        unit->Veterancy.Veterancy=static_cast<float>(rank);
        settle();
        weapon=unit->GetWeapon(0)->WeaponType;
        check(string(weapon->ID)==(rank==2?"SF_HX_FireworksBomberE":"SF_HX_FireworksBomber") &&
            adjustedWeaponRange(unit,weapon->Range)==5*256,"combined bomb variant and range");
    }
    check(true,"Fireworks and Ivan Throw both apply in either acquisition order");
}

void revenge(HouseClass* owner,HouseClass* foe) {
    grant(owner,"sf_hx_revengemissile",Research::Rarity::Common);
    auto victim=place("MTNK",owner),killer=place("APOC",foe);
    settle();kill(killer,victim);
    int count=0;
    for(auto bullet:BulletClass::Array) if(bullet->WeaponType==WeaponTypeClass::Find("SF_HX_RevengeRocket") &&
        bullet->Target==killer && bullet->Health==150) ++count;
    check(count==1,"vehicle death launches one 150-damage missile at its killer");
}

int crates() {
    int count=0;
    for(const auto& crate:MapClass::Instance.Crates) if(crate.CrateTimer.HasTimeLeft()) ++count;
    return count;
}

void defenseReward(HouseClass* owner,HouseClass* foe) {
    grant(owner,"sf_hx_defensereward",Research::Rarity::Epic);
    auto first=place("NALASR",owner),second=place("NAFLAK",owner);
    auto type=TechnoTypeClass::Find("MTNK");
    const int oldCost=type->Cost;
    const int start=crates();
    type->Cost=1600;
    kill(first,place("MTNK",foe));kill(second,place("MTNK",foe));
    check(crates()==start,"towers do not pool kill value");
    kill(first,place("MTNK",foe));
    check(crates()==start+1,"first reward threshold");
    type->Cost=2800;
    kill(first,place("MTNK",foe));
    type->Cost=oldCost;
    check(crates()==start+2,"each tower drops a reward crate per 3000 cost and keeps its remainder");
}
}

DEFINE_HOOK(0x55B4EB,SF_TestHexPromotions,5) {
    if(GetFileAttributesA("Starfall.test")==INVALID_FILE_ATTRIBUTES || Unsorted::CurrentFrame!=30) return 0;
    Research::ensureReady();
    auto owner=HouseClass::FindByPlayerAt(HouseClass::PlayerAtA);
    auto foe=HouseClass::FindByPlayerAt(HouseClass::PlayerAtB);
    promotions(owner);
    ivanThrow(owner,foe);
    revenge(owner,foe);
    defenseReward(owner,foe);
    TerminateProcess(GetCurrentProcess(),0);
    return 0;
}
