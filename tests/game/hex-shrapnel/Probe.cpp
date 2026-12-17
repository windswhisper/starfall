#include "../../../src/Starfall.cpp"

namespace {
void check(bool ok,const char* message) {
    std::ofstream("hex-shrapnel.log",std::ios::app)<<(ok?"PASS ":"FAIL ")<<message<<'\n';
    if(!ok) TerminateProcess(GetCurrentProcess(),2);
}
CellStruct position(short x,short y) {return {x,y};}
CellStruct openGround() {
    auto& map=MapClass::Instance;
    for(short y=50;y<100;++y) for(short x=50;x<100;++x) {
        bool clear=true;
        for(short dy=-5;dy<=5 && clear;++dy) for(short dx=-5;dx<=5;++dx) {
            const auto point=position(x+dx,y+dy);
            auto cell=map.TryGetCellAt(point);
            if(!cell || !map.IsWithinUsableArea(point,false) || cell->LandType!=LandType::Clear ||
                cell->SlopeIndex || cell->GetContent()) {clear=false;break;}
        }
        if(clear) return {x,y};
    }
    check(false,"clear fixture ground");return {};
}
TechnoClass* place(const char* id,HouseClass* owner,CellStruct point) {
    auto type=TechnoTypeClass::Find(id);
    check(type!=nullptr,"fixture type registered");
    auto unit=static_cast<TechnoClass*>(type->CreateObject(owner));
    check(unit && unit->Unlimbo(MapClass::Instance.GetCellAt(point)->GetCoords(),DirType::North),"fixture unit placed");
    unit->QueueMission(Mission::Sleep,false);unit->NextMission();
    return unit;
}
void hit(TechnoClass* source,TechnoClass* victim,int damage) {
    victim->ReceiveDamage(&damage,0,WarheadTypeClass::Find("SF_HX_ShrapnelWH"),source,false,false,source->Owner);
    dispatch();
    check(std::none_of(pending.begin(),pending.end(),[&](const Event& event) {
        return event.trigger=="ondealdamage" && event.holder==source->UniqueID;
    }),"fragment damage does not queue a new damage event for the firer");
}
CellStruct lab;
HouseClass* owner=nullptr;
TechnoClass *first=nullptr,*second=nullptr,*closest=nullptr,*friendly=nullptr,*air1=nullptr,*air2=nullptr;
int hp1,hp2,hp3,hpf,hpa;
}

DEFINE_HOOK(0x55B4EB,SF_TestHexShrapnel,5) {
    if(GetFileAttributesA("Starfall.test")==INVALID_FILE_ATTRIBUTES) return 0;
    const int frame=Unsorted::CurrentFrame;
    if(frame==38) {
        check(first->Health==hp1-6 && second->Health==hp2-6 && closest->Health==hp3 && friendly->Health==hpf &&
            air1->Health==hpa,"fragments hit the first two eligible ground enemies in query order without chaining");
        auto cannon=place("SF_HX_GiantYAGGUN",owner,position(lab.X-5,lab.Y+3));
        check(ownsPassive(cannon,"sf_hx_shrapnel_p"),"giant cannon inherits the research target");
        air1->SetHeight(400);air2->SetHeight(400);
        const int airHp=air2->Health;
        hit(cannon,air1,2);
        check(air2->Health==airHp-1 && first->Health==hp1-6 && closest->Health==hp3 && friendly->Health==hpf,
            "giant Gatling cannon selects only airborne targets");
        TerminateProcess(GetCurrentProcess(),0);
    }
    if(frame!=30) return 0;
    Research::ensureReady();
    owner=HouseClass::FindByPlayerAt(HouseClass::PlayerAtA);
    auto enemy=HouseClass::FindByPlayerAt(HouseClass::PlayerAtB);
    lab=openGround();
    auto site=[&](int x,int y) {return position(lab.X+x,lab.Y+y);};
    auto gatt=place("YTNK",owner,site(-4,0));
    auto primary=place("MTNK",enemy,site(0,0));
    air1=place("ZEP",enemy,site(1,0));
    air2=place("ZEP",enemy,site(1,-1));
    first=place("MTNK",enemy,site(0,-3));
    second=place("MTNK",enemy,site(2,0));
    closest=place("MTNK",enemy,site(0,1));
    friendly=place("MTNK",owner,site(0,-1));
    check(air2->UniqueID<first->UniqueID && first->UniqueID<second->UniqueID && second->UniqueID<closest->UniqueID,
        "query fixture places air targets first and nearest ground target last");
    air1->SetHeight(400);air2->SetHeight(400);
    check(air1->IsInAir() && air2->IsInAir(),"fixture aircraft above ground");
    check(Research::grantNamed(owner->ArrayIndex,"Americans","sf_hx_shrapnel")<0,"shrapnel restricted to Yuri");
    const auto index=Research::grantNamed(owner->ArrayIndex,"YuriCountry","sf_hx_shrapnel");
    check(index>=0 && Research::options[index].rarity==Research::Rarity::Epic,"registered epic research");
    check(ownsPassive(gatt,"sf_hx_shrapnel_p"),"Gattling tank receives the passive");
    check(ArtSp::Tracers::select(gatt->UniqueID,WeaponTypeClass::Find("SF_HX_ShrapnelShot"))!=nullptr,
        "fragment weapon has a tracer style");

    hp1=first->Health;hp2=second->Health;hp3=closest->Health;hpf=friendly->Health;hpa=air1->Health;
    primary->Health=12;
    hit(gatt,primary,100);
    check(first->Health==hp1-6 && second->Health==hp2-6 && closest->Health==hp3,
        "lethal hit applies two half-damage fragments from the impact");
    return 0;
}
