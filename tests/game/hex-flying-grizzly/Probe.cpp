#include "../../../src/Starfall.cpp"

namespace {
DWORD tankId=0;

void check(bool ok,const char* message) {
    std::ofstream("hex-flying-grizzly.log",std::ios::app)<<(ok?"PASS ":"FAIL ")<<message<<'\n';
    if(!ok) TerminateProcess(GetCurrentProcess(),2);
}
}

DEFINE_HOOK(0x55B4EB,SF_TestFlyingGrizzly,5) {
    if(GetFileAttributesA("Starfall.test")==INVALID_FILE_ATTRIBUTES) return 0;
    const int frame=Unsorted::CurrentFrame;
    if(frame==30) {
        Research::ensureReady();
        auto owner=HouseClass::FindByPlayerAt(HouseClass::PlayerAtA);
        auto original=UnitTypeClass::Find("MTNK");
        check(owner && original,"original tank available");
        auto tank=static_cast<UnitClass*>(original->CreateObject(owner));
        auto cell=MapClass::Instance.GetCellAt(CellStruct{56,74});
        check(tank && tank->Unlimbo(cell->GetCoords(),DirType::North),"placed original tank");
        tankId=tank->UniqueID;
        tank->Veterancy.Veterancy=1;
        check(Research::grantNamed(owner->ArrayIndex,"Americans","sf_hx_flyinggrizzly")>=0,"granted Flying Grizzly");
    } else if(frame==110 || frame==170) {
        UnitClass* tank=nullptr;
        for(auto unit:UnitClass::Array) if(alive(unit) && unit->UniqueID==tankId) {tank=unit;break;}
        auto flying=UnitTypeClass::Find("SF_HX_FlyingGrizzlyUnit");
        const bool airborne=tank && flying && tank->Type==flying && tank->GetHeight()>0;
        if(frame==110) {
            check(airborne && tank->Veterancy.IsVeteran() && flying->BalloonHover && flying->TurretSpins,
                "converted veteran airborne with spinning turret");
            for(bool elite:{false,true}) {
                auto weapon=flying->GetWeapon(0,elite).WeaponType;
                auto original=WeaponTypeClass::Find(elite?"105mmE":"105mm");
                check(weapon && original && weapon->OmniFire && weapon->Projectile &&
                    weapon->Projectile->Inviso && !weapon->Projectile->Arcing &&
                    weapon->ROF==original->ROF && weapon->Damage==original->Damage &&
                    weapon->Range==original->Range && weapon->Warhead==original->Warhead,
                    "regular and elite cannons fire without a visible shell or turning");
            }
        } else {
            check(airborne,"existing tank remains airborne at idle");
            TerminateProcess(GetCurrentProcess(),0);
        }
    }
    return 0;
}
