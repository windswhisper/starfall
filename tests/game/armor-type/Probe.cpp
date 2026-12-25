#include "../../../src/Starfall.cpp"
namespace {
void check(bool ok,const char* label) {
    std::ofstream("armor-type.log",std::ios::app)<<(ok?"PASS ":"FAIL ")<<label<<'\n';
    if(!ok) TerminateProcess(GetCurrentProcess(),2);
}
int hit(TechnoClass* tank,TechnoClass* enemy) {
    int before=tank->Health,amount=40;
    tank->ReceiveDamage(&amount,0,WarheadTypeClass::Find("AP"),enemy,false,false,enemy?enemy->Owner:nullptr);
    return before-tank->Health;
}
}
DEFINE_HOOK(0x55B4EB,SF_TestArmorType,5) {
    if(GetFileAttributesA("Starfall.test")==INVALID_FILE_ATTRIBUTES) return 0;
    bool loading=GetFileAttributesA("reload.flag")!=INVALID_FILE_ATTRIBUTES;
    if(Unsorted::CurrentFrame!=(loading?35:20)) return 0;
    auto owner=HouseClass::FindByPlayerAt(HouseClass::PlayerAtA);
    auto foe=HouseClass::FindByPlayerAt(HouseClass::PlayerAtB);
    std::vector<UnitClass*> tanks;
    for(auto u:UnitClass::Array) if(u->Owner==owner && !_stricmp(u->Type->ID,"MTNK")) tanks.push_back(u);
    check(foe && tanks.size()>=4,"fixtures");
    auto tank=tanks[0],other=tanks[1],custom=tanks[2],medium=tanks[3];
    if(loading) {
        DWORD id=0;
        std::ifstream("tank.id")>>id;
        tank=nullptr;
        for(auto u:tanks) if(u->UniqueID==id) tank=u;
        check(tank && UnitArmor::effective(tank)==Armor::Light && hit(tank,nullptr)==20,"loaded armor");
        check(removeHeldPassive(tank,"lightarmor"),"remove grant");
        tickStates();
        check(!UnitArmor::find(tank) && hit(tank,nullptr)==40,"remove restores armor");
    } else {
        check(skills.contains("lightarmor") && skills.contains("noarmor") && !skills.contains("badarmor") &&
            !skills.contains("eventarmor") && skills.contains("mediumarmor"),"validation");
        auto enemy=spawnUnit(tank->Type,foe,tank->Location);
        check(enemy && tank->Type->Armor==Armor::Heavy,"attacker");
        enemy->Deactivate();
        grantToUnit(tank,PassiveGrant{{"lightarmor"},-1});
        UnitHealth::heal(tank,tank->Type->Strength/2);
        tickStates();
        check(hit(tank,enemy)==20 && hit(other,enemy)==40 && tank->Type->Armor==Armor::Heavy,"damage and isolation");
        grantToUnit(tank,PassiveGrant{{"doublearmor"},-1});
        tickStates();
        check(hit(tank,enemy)==10,"multiplier");
        removeHeldPassive(tank,"doublearmor");
        UnitHealth::heal(tank,tank->Type->Strength);
        tickStates();
        check(hit(tank,enemy)==40,"condition off");
        UnitHealth::heal(tank,tank->Type->Strength/2);
        grantToUnit(tank,PassiveGrant{{"noarmor"},-1});
        tickStates();
        check(UnitArmor::effective(tank)==Armor::None && hit(tank,enemy)==50,"none armor");
        removeHeldPassive(tank,"noarmor");
        grantToUnit(custom,PassiveGrant{{"customarmor"},-1});
        grantToUnit(medium,PassiveGrant{{"mediumarmor"},-1});
        tickStates();
        check(UnitArmor::effective(tank)==Armor::Light,"previous active armor restored");
        check(UnitArmor::effective(custom)>Armor::Special_2 && hit(custom,enemy)==0,"custom armor");
        enemy->Reactivate();
        const int slot=enemy->SelectWeapon(medium);
        const auto error=enemy->GetFireError(medium,0,true);
        std::ofstream("armor-type.log",std::ios::app)<<"slot="<<slot<<" error="<<int(error)<<'\n';
        check(slot==1 && error==FireError::ILLEGAL && enemy->SelectWeapon(other)==0,"weapon fallback");
        enemy->Deactivate();
        std::ofstream("tank.id")<<tank->UniqueID;
        check(ScenarioClass::SaveGame("Saved Games\\ArmorType.sav",L"ArmorType"),"saved");
    }
    TerminateProcess(GetCurrentProcess(),0);
    return 0;
}
