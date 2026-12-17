#include "../../../src/Starfall.cpp"

namespace {
constexpr auto project="sf_hx_cabinexpansion";
constexpr auto flyingProject="sf_hx_flyinggrizzly";
constexpr auto shotProbe="cabintestshots";
CellStruct origin{};
std::map<std::string,DWORD> chassis;
DWORD oldId=0,newId=0,enemyId=0,airFirstId=0,first=0,second=0;

void check(bool ok,const char* message) {
    std::ofstream("hex-cabin-expansion.log",std::ios::app)<<(ok?"PASS ":"FAIL ")<<message<<'\n';
    if(!ok) TerminateProcess(GetCurrentProcess(),2);
}
UnitClass* unit(DWORD id) {
    for(auto object:UnitClass::Array) if(alive(object) && object->UniqueID==id) return object;
    return nullptr;
}
void findOrigin() {
    auto& map=MapClass::Instance;
    for(short y=42;y<88;++y) for(short x=45;x<88;++x) {
        bool clear=true;
        for(int dy=0;dy<11 && clear;++dy) for(int dx=0;dx<14;++dx) {
            const CellStruct site{short(x+dx),short(y+dy)};
            auto cell=map.TryGetCellAt(site);
            if(!cell || !map.IsWithinUsableArea(site,false) || cell->LandType!=LandType::Clear ||
                cell->SlopeIndex || cell->GetContent()) {clear=false;break;}
        }
        if(clear) {origin={x,y};return;}
    }
    check(false,"clear fixture ground");
}
UnitClass* place(const char* id,HouseClass* owner,int x,int y) {
    auto type=UnitTypeClass::Find(id);
    auto object=type?static_cast<UnitClass*>(type->CreateObject(owner)):nullptr;
    const CellStruct p{short(origin.X+x),short(origin.Y+y)};
    auto cell=MapClass::Instance.TryGetCellAt(p);
    check(object && cell && object->Unlimbo(cell->GetCoords(),DirType::North),"fixture vehicle placed");
    object->QueueMission(Mission::Sleep,true);
    return object;
}
bool isCabin(UnitClass* object,const char* type) {
    if(!object) return false;
    auto design=RegisteredTypes::types.find(object->Type);
    return design!=RegisteredTypes::types.end() && design->second.base==UnitTypeClass::Find(type) &&
        TypeRecipes::iniField(object->Type,"SF_HX.CabinExpanded")=="yes";
}
void grant(HouseClass* owner,const char* id) {
    check(Research::grantNamed(owner->ArrayIndex,"Americans",id)>=0,id);
}
}

DEFINE_HOOK(0x55B4EB,SF_TestHexCabinExpansion,5) {
    if(GetFileAttributesA("Starfall.test")==INVALID_FILE_ATTRIBUTES) return 0;
    const int frame=Unsorted::CurrentFrame;
    if(frame!=30 && frame!=40 && frame!=50 && frame!=125 && frame!=330) return 0;
    auto owner=HouseClass::FindByPlayerAt(HouseClass::PlayerAtA);
    auto foe=HouseClass::FindByPlayerAt(HouseClass::PlayerAtB);
    if(frame==30) {
        Research::ensureReady();findOrigin();
        auto custom=UnitTypeClass::Find("SREF");
        check(custom && !_stricmp(custom->ImageFile,"GTNK"),"map overrides the chassis art before refitting");
        int slot=0;
        for(const char* id:{"MTNK","SREF","MGTK","TNKD","HTNK","APOC","TTNK","LTNK","YTNK","TELE"}) {
            check(!UnitTypeClass::Find((std::string("SF_HX_Cabin")+id).c_str()),"no pre-registered cabin type");
            chassis[id]=place(id,owner,1+slot++,1)->UniqueID;
        }
        for(const char* id:{"SF_HX_SuperFortressUnit","SF_HX_FortressHeliUnit","SF_HX_FlyingGrizzlyUnit","SF_HX_SplitDrone"}) {
            auto variant=UnitTypeClass::Find(id);
            check(variant && !variant->CrateGoodie,"other HexBrawl variants are excluded from random crates");
        }
        auto tank=place("MTNK",owner,4,4);oldId=tank->UniqueID;
        tank->Veterancy.SetVeteran();
        auto other=place("MTNK",foe,11,8);airFirstId=other->UniqueID;
        grant(owner,"sf_hx_survivors");grant(owner,project);grant(foe,flyingProject);
    }
    if(frame==40) {
        for(const auto& [name,uid]:chassis) {
            const auto id=name.c_str();
            check(isCabin(unit(uid),id),"registered from actual tank type");
            auto base=UnitTypeClass::Find(id),variant=unit(uid)->Type;
            check(TypeRecipes::iniField(variant,"Experience.PromotePassengers")=="yes" &&
                TypeRecipes::iniField(variant,"OpenTopped.ShareTransportTarget")=="yes","passenger rules retained");
            check(base && variant && variant->TechLevel==-1 && variant->Passengers==2 && !passengersBySize(variant) &&
                variant->SizeLimit==1 && variant->OpenTopped &&
                !_stricmp(variant->ImageFile,base->ImageFile) && variant->Strength==base->Strength && variant->Speed==base->Speed &&
                variant->Cost==base->Cost && variant->Armor==base->Armor && variant->Locomotor==base->Locomotor &&
                variant->GetWeapon(0,false).WeaponType==base->GetWeapon(0,false).WeaponType &&
                variant->GetWeapon(0,true).WeaponType==base->GetWeapon(0,true).WeaponType,
                id);
            check(!variant->CrateGoodie,"cabin refit is excluded from random crates");
        }
        check(true,"ten tank chassis keep the original gun and art");
        auto tank=unit(oldId);
        check(isCabin(tank,"MTNK") && tank->Veterancy.IsVeteran() && ownsPassive(tank,"sf_hx_survivorsallied_p"),
            "existing tank refits in place and keeps its other research");
        check(tank->Type==unit(chassis.at("MTNK"))->Type,"two tanks reuse one recipe");
        newId=place("HTNK",owner,1,8)->UniqueID;
        auto enemy=place("HTNK",foe,6,5);enemyId=enemy->UniqueID;
        UnitHealth::change(enemy,30000);UnitHealth::heal(enemy,30000);
        auto gi=InfantryTypeClass::Find("E1");
        auto a=spawnInside(gi,owner,tank),b=spawnInside(gi,owner,tank);
        check(a && b && a->InOpenToppedTransport && b->InOpenToppedTransport && tank->Passengers.NumPassengers==2 &&
            !spawnInside(gi,owner,tank),"two soldiers enter and a third cannot board");
        first=a->UniqueID;second=b->UniqueID;
        grantToUnit(a,PassiveGrant{{shotProbe},-1});grantToUnit(b,PassiveGrant{{shotProbe},-1});
        tank->ObjectClickedAction(Action::Attack,enemy,false);
    }
    if(frame==50) {
        check(isCabin(unit(newId),"HTNK") && unit(newId)->Type==unit(chassis.at("HTNK"))->Type && !isCabin(unit(enemyId),"HTNK") &&
            Research::Detail::productionType(owner,UnitTypeClass::Find("HTNK"))==UnitTypeClass::Find("HTNK"),
            "new tank refits and production keeps the base model");
    }
    if(frame==125) {
        check(triggerTotals[first][shotProbe]>0 && triggerTotals[second][shotProbe]>0,"both passengers fire from the tank");
        auto tank=unit(oldId);
        check(tank && tank->Passengers.NumPassengers==2,"the refitted tank still has its passengers");
        check(unit(airFirstId) && unit(airFirstId)->Type==UnitTypeClass::Find("SF_HX_FlyingGrizzlyUnit"),"flying-first fixture has switched");
        tank->Veterancy.SetElite();
        auto passenger=tank->Passengers.FirstPassenger;
        check(passenger && passenger->Transporter==tank,"passenger remains aboard the elite tank");
        const float xp=passenger->Veterancy.Veterancy;
        auto victim=place("HTNK",foe,11,4);
        int fatal=10000;
        victim->ReceiveDamage(&fatal,0,WarheadTypeClass::Find("AP"),passenger,true,false,owner);
        check(passenger->Veterancy.Veterancy>xp,"passenger gets kill experience in an elite cabin");
        grant(foe,project);grant(owner,flyingProject);
        tank->QueueMission(Mission::Unload,true);
    }
    if(frame==330) {
        auto flying=UnitTypeClass::Find("SF_HX_FlyingGrizzlyUnit");
        auto existing=unit(oldId),other=unit(airFirstId);
        check(existing && existing->Type==flying && existing->GetHeight()>0 && !existing->Type->Passengers,
            "existing refit converts to Flying Grizzly after unloading");
        check(other && other->Type==flying && other->GetHeight()>0 && !other->Type->OpenTopped,
            "Flying Grizzly stays airborne when cabin research is granted later");
        TerminateProcess(GetCurrentProcess(),0);
    }
    return 0;
}
