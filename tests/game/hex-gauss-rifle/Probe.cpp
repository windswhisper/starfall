#include "../../../src/Starfall.cpp"

namespace {
void check(bool ok,const char* message) {
    std::ofstream("hex-gauss-rifle.log",std::ios::app)<<(ok?"PASS ":"FAIL ")<<message<<'\n';
    if(!ok) TerminateProcess(GetCurrentProcess(),2);
}

void settle() {tickGains();dispatch();tickStates();}

TechnoClass* place(const char* id,HouseClass* owner,CellStruct center) {
    auto type=TechnoTypeClass::Find(id);
    check(type!=nullptr,"fixture type available");
    auto unit=static_cast<TechnoClass*>(type->CreateObject(owner));
    check(unit!=nullptr,"fixture object allocated");
    for(int radius=0;radius<=6;++radius) {
        for(int y=-radius;y<=radius;++y) for(int x=-radius;x<=radius;++x) {
            if(std::max(std::abs(x),std::abs(y))!=radius) continue;
            CellStruct site{static_cast<short>(center.X+x),static_cast<short>(center.Y+y)};
            auto cell=MapClass::Instance.TryGetCellAt(site);
            if(!cell || !MapClass::Instance.IsWithinUsableArea(site,false) || cell->LandType==LandType::Water) continue;
            if(!BuildingSpawn::available(BuildingTypeClass::Find("NALASR"),owner,site)) continue;
            if(!unit->Unlimbo(cell->GetCoords(),DirType::North)) continue;
            unit->QueueMission(Mission::Sleep,false);unit->NextMission();
            return unit;
        }
    }
    check(false,"fixture map placement");
    return nullptr;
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

void gaussRifle(HouseClass* owner,HouseClass* foe) {
    place("GAPILE",owner,{70,53});
    auto sniper=place("SNIPE",owner,{73,54});
    auto elite=place("SNIPE",owner,{75,54});
    elite->Veterancy.SetElite();
    settle();
    const auto normal=sniper->GetWeapon(0)->WeaponType;
    const auto veteran=elite->GetWeapon(0)->WeaponType;
    check(normal==WeaponTypeClass::Find("AWP") && veteran==WeaponTypeClass::Find("AWPE"),
        "snipers use the original weapons before the Gauss Rifle project");
    check(Research::grantNamed(owner->ArrayIndex,"Americans","sf_hx_gaussrifle")<0,
        "non-British players need the sniper license for Gauss Rifle");
    check(Research::grantNamed(owner->ArrayIndex,"Americans","sf_hx_sniperlicense")>=0,"sniper license granted");
    settle();
    const int project=Research::grantNamed(owner->ArrayIndex,"Americans","sf_hx_gaussrifle");
    check(project>=0 && Research::options[project].rarity==Research::Rarity::Epic,"license unlocks the epic Gauss Rifle project");
    settle();
    const auto warhead=WarheadTypeClass::Find("Electric");
    auto verifyWeapon=[&](TechnoClass* shooter,WeaponTypeClass* original,const char* id) {
        const auto weapon=shooter->GetWeapon(0)->WeaponType;
        return warhead && weapon && weapon==WeaponTypeClass::Find(id) && weapon->Warhead==warhead &&
            weapon->Damage==original->Damage && weapon->ROF==original->ROF && weapon->Range==original->Range;
    };
    check(verifyWeapon(sniper,normal,"SF_HX_GaussShot") && verifyWeapon(elite,veteran,"SF_HX_GaussShotE"),
        "Gauss rifles use the Tesla warhead and keep each sniper weapon cadence and range");
    auto tank=place("MTNK",foe,{74,56});
    auto building=place("GAPILL",foe,{76,56});
    auto shoot=[&](TechnoClass* shooter,TechnoClass* target) {
        const auto error=shooter->GetFireError(target,0,true);
        check(error!=FireError::ILLEGAL && error!=FireError::CANT,"Gauss rifle can target the enemy");
        const int health=target->Health;
        auto bullet=fire(shooter,target);
        const auto impact=target->GetCoords();
        bullet->SetLocation(impact);bullet->Detonate(impact);bullet->UnInit();
        return target->Health<health;
    };
    check(shoot(sniper,tank) && shoot(elite,building),"Gauss rifle hits vehicles and buildings");

    // Keep this case independent of the base mod's garrison setting and entry permissions.
    CCINIClass::INI_Rules->WriteBool("General","BetterGarrison.Enabled",true);
    BetterGarrison::reset();
    auto post=static_cast<BuildingClass*>(place("NABNKR",owner,{69,57}));
    auto soldier=static_cast<InfantryClass*>(sniper);
    const auto origin=sniper->GetCoords();
    check(soldier->Limbo() && post->Occupants.AddItem(soldier),"sniper entered bunker");
    soldier->RearmTimer.Start(10);
    BetterGarrison::tick();settle();
    check(BetterGarrison::isOccupant(soldier) && verifyWeapon(soldier,normal,"SF_HX_GaussShot"),
        "advanced garrison retains Gauss rifle");
    soldier->RearmTimer.Stop();
    soldier->SetTarget(tank);
    BetterGarrison::tick();
    bool fired=false;
    for(auto bullet:BulletClass::Array)
        if(bullet->Owner==soldier && bullet->WH==warhead && bullet->WeaponType==WeaponTypeClass::Find("SF_HX_GaussShot")) fired=true;
    check(fired,"garrison fired Gauss projectile");
    soldier->SetTarget(nullptr);
    check(post->Occupants.RemoveItem(0) && soldier->Unlimbo(origin,DirType::North),"sniper exited bunker");
    BetterGarrison::tick();settle();
    check(!BetterGarrison::isOccupant(soldier) && verifyWeapon(soldier,normal,"SF_HX_GaussShot"),
        "sniper retains Gauss rifle after leaving bunker");

    auto carrier=static_cast<UnitClass*>(place("BFRT",owner,{79,54}));
    const auto hullWeapon=carrier->GetWeapon(0)->WeaponType;
    check(carrier->Type->OpenTopped && soldier->Limbo(),"sniper ready to board battle fortress");
    carrier->EnterAsPassenger(soldier);soldier->Transporter=carrier;
    if(!soldier->InOpenToppedTransport) carrier->EnteredOpenTopped(soldier);
    soldier->SetLocation(carrier->GetCoords());settle();
    check(soldier->InOpenToppedTransport && verifyWeapon(soldier,normal,"SF_HX_GaussShot"),
        "battle fortress retains passenger Gauss rifle");
    soldier->Veterancy.SetElite();settle();
    check(verifyWeapon(soldier,veteran,"SF_HX_GaussShotE") && carrier->GetWeapon(0)->WeaponType==hullWeapon,
        "passenger promotion switches only its own weapon");
    check(shoot(soldier,building),"elite passenger fires Gauss rifle inside battle fortress");
    check(carrier->RemoveFirstPassenger()==soldier,"sniper left passenger list");
    carrier->ExitedOpenTopped(soldier);soldier->Transporter=nullptr;
    check(soldier->Unlimbo(origin,DirType::North),"sniper exited battle fortress");
    settle();
    check(verifyWeapon(soldier,veteran,"SF_HX_GaussShotE"),"disembarked sniper retains elite Gauss rifle");
}
}

DEFINE_HOOK(0x55B4EB,SF_TestHexGaussRifle,5) {
    if(GetFileAttributesA("Starfall.test")==INVALID_FILE_ATTRIBUTES || Unsorted::CurrentFrame!=30) return 0;
    Research::ensureReady();
    auto owner=HouseClass::FindByPlayerAt(HouseClass::PlayerAtA);
    auto foe=HouseClass::FindByPlayerAt(HouseClass::PlayerAtB);
    gaussRifle(owner,foe);
    TerminateProcess(GetCurrentProcess(),0);
    return 0;
}
