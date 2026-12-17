#include "../../../src/Starfall.cpp"
#include <IsometricTileTypeClass.h>

namespace {
void check(bool ok,const char* label) {
    std::ofstream("terminal-scale.log",std::ios::app)<<(ok?"PASS ":"FAIL ")<<label<<std::endl;
    if(!ok) TerminateProcess(GetCurrentProcess(),2);
}
void makeWater() {
    auto& map=MapClass::Instance;
    auto tile=map.GetCellAt(CellStruct{61,80});
    for(int i=0;i<IsometricTileTypeClass::Array.Count;++i) {
        tile->IsoTileTypeIndex=i;
        if(tile->Tile_Is_Water()) break;
    }
    for(short x=59;x<=65;++x) for(short y=77;y<=83;++y) {
        auto cell=map.GetCellAt(CellStruct{x,y});
        cell->IsoTileTypeIndex=tile->IsoTileTypeIndex;
        cell->RecalcAttributes(-1);
    }
}
int pixels(ObjectClass* u) {
    Point2D anchor{200,180};
    RectangleStruct bounds=DSurface::ViewBounds,area{50,30,300,300};
    auto surface=DSurface::Temp;
    ZBuffer::Instance->Fill(0xffff);
    ABuffer::Instance->Fill(127);
    surface->FillRect(&area,0x79ef);
    auto tactical=TacticalClass::Instance;
    const auto saved=tactical->TacticalPos;
    tactical->TacticalPos=tactical->CoordsToScreen(u->GetRenderCoords())-anchor;
    u->DrawIt(&anchor,&bounds);
    tactical->TacticalPos=saved;
    auto ptr=static_cast<BYTE*>(surface->Lock(area.X,area.Y));
    int ink=0;
    for(int y=0;y<area.Height;++y) {
        auto line=reinterpret_cast<WORD*>(ptr+y*surface->GetPitch());
        ink+=area.Width-std::count(line,line+area.Width,WORD(0x79ef));
    }
    surface->Unlock();
    return ink;
}
void verify(TechnoClass* unit,int expected,const char* label) {
    check(unit!=nullptr,"dying object exists");
    const auto id=unit->UniqueID;
    const int size=VisualScale::percent(id);
    const int scaled=pixels(unit);
    auto effect=playSkillAnim(AnimTypeClass::Find("PIFFPIFF"),unit,unit->Location,unit->Owner);
    check(effect && effect->OwnerObject==unit,"effect attached");
    const int effectScaled=pixels(effect);
    auto factor=VisualScale::state.extract(id);
    auto base=VisualScale::base.extract(id);
    const int normal=pixels(unit);
    const int effectNormal=pixels(effect);
    VisualScale::state.insert(std::move(factor));
    VisualScale::base.insert(std::move(base));
    std::ofstream("terminal-scale.log",std::ios::app)<<label<<" "<<size<<" pixels "<<scaled<<"/"<<normal<<" effect "<<effectScaled<<"/"<<effectNormal<<std::endl;
    check(size==expected && normal>0 && (expected>100?scaled>normal*2:scaled>0 && scaled<normal*0.6),label);
    check(effectNormal>0 && (expected>100?effectScaled>effectNormal:effectScaled<effectNormal),"attached effect scale");
    effect->UnInit();
}
}
DEFINE_HOOK(0x55B4EB,SF_TestTerminalScale,5) {
    const int frame=Unsorted::CurrentFrame;
    if(frame<45) return 0;
    static int started=0;
    static const bool load=GetFileAttributesA("reload.flag")!=INVALID_FILE_ATTRIBUTES;
    if(!started) {
        started=frame;
        Research::ensureReady();
        auto house=HouseClass::CurrentPlayer;
        auto& map=MapClass::Instance;
        map.Reveal(house);
        if(!load) {
            makeWater();
            auto plane=static_cast<AircraftClass*>(AircraftTypeClass::Find("ORCA")->CreateObject(house));
            auto ship=static_cast<UnitClass*>(UnitTypeClass::Find("CARRIER")->CreateObject(house));
            check(plane && plane->Unlimbo(map.GetCellAt(CellStruct{42,72})->GetCoords(),DirType::North),"aircraft placed");
            plane->SetHeight(1500);
            check(ship && ship->Unlimbo(map.GetCellAt(CellStruct{61,80})->GetCoords(),DirType::North),"ship placed");
            grantToUnit(plane,PassiveGrant{{"airsize"},-1});
            grantToUnit(ship,PassiveGrant{{"shipsize"},-1});
            VisualScale::base[plane->UniqueID]=120;
            tickStates();
            check(VisualScale::percent(plane->UniqueID)==180 && VisualScale::percent(ship->UniqueID)==50,"live sizes");
            for(TechnoClass* unit:{static_cast<TechnoClass*>(plane),static_cast<TechnoClass*>(ship)}) {
                int damage=unit->Health+100;
                unit->ReceiveDamage(&damage,0,WarheadTypeClass::Find("AP"),nullptr,true,false,nullptr);
            }
            check(plane->IsCrashing && ship->IsSinking,"native crash and sink");
        }
        tickStates();
    }
    if(frame-started<3) return 0;
    AircraftClass* plane=nullptr;
    UnitClass* ship=nullptr;
    for(auto a:AircraftClass::Array) if(a->IsCrashing && !_stricmp(a->Type->ID,"ORCA")) plane=a;
    for(auto u:UnitClass::Array) if(u->IsSinking && !_stricmp(u->Type->ID,"CARRIER")) ship=u;
    verify(plane,180,"crash scale");
    verify(ship,50,"sink scale");
    if(!load) check(ScenarioClass::SaveGame("TerminalScale.sav",L"TerminalScale"),"saved");
    TerminateProcess(GetCurrentProcess(),0);
    return 0;
}
