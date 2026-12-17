#include "../../../src/Starfall.cpp"

namespace WallFortificationTest {
constexpr std::array<const char*,3> wallTypes{"GAWALL","NAWALL","GAFWLL"};

void check(bool ok,const char* message) {
    std::ofstream("hex-wall-fortification.log",std::ios::app)<<(ok?"PASS ":"FAIL ")<<message<<'\n';
    if(!ok) TerminateProcess(GetCurrentProcess(),2);
}

CellStruct offset(CellStruct point,int x,int y) {
    return {short(point.X+x),short(point.Y+y)};
}

CellStruct findOrigin() {
    auto& map=MapClass::Instance;
    for(short y=45;y<80;++y) for(short x=45;x<80;++x) {
        const CellStruct origin{x,y};
        auto start=map.TryGetCellAt(origin);
        if(!start) continue;
        bool clear=true;
        for(int dy=0;dy<6 && clear;++dy) for(int dx=0;dx<8;++dx) {
            const auto site=offset(origin,dx,dy);
            auto cell=map.TryGetCellAt(site);
            if(!cell || !map.IsWithinUsableArea(site,false) || cell->LandType!=LandType::Clear ||
               cell->SlopeIndex || cell->GetContent() || cell->Level!=start->Level) {
                clear=false;
                break;
            }
        }
        if(clear) return origin;
    }
    check(false,"clear fixture ground");
    return {};
}

BuildingClass* place(const char* id,HouseClass* owner,CellStruct site) {
    auto type=BuildingTypeClass::Find(id);
    check(type && EntityWalls::rules(type) && BuildingSpawn::createAt(type,owner,site),id);
    auto building=MapClass::Instance.GetCellAt(site)->GetBuilding();
    check(building && building->Type==type && building->Owner==owner,"entity wall placed");
    return building;
}

int bonus(int maximum) { return (150*maximum+50)/100; }
}

DEFINE_HOOK(0x55B4EB,SF_TestHexWallFortification,5) {
    using namespace WallFortificationTest;
    if(GetFileAttributesA("Starfall.test")==INVALID_FILE_ATTRIBUTES || Unsorted::CurrentFrame!=30) return 0;
    Research::ensureReady();
    auto owner=HouseClass::FindByPlayerAt(HouseClass::PlayerAtA);
    auto enemy=HouseClass::FindByPlayerAt(HouseClass::PlayerAtB);
    const auto origin=findOrigin();
    std::array<BuildingClass*,3> walls{};
    for(int i=0;i<3;++i) walls[i]=place(wallTypes[i],owner,offset(origin,0,i*2));
    auto enemyWall=place(wallTypes[0],enemy,offset(origin,7,5));
    walls[0]->Health-=20;
    std::array<UnitHealth::Values,3> original{};
    for(int i=0;i<3;++i) original[i]=UnitHealth::read(walls[i]);
    const auto enemyOriginal=UnitHealth::read(enemyWall);

    check(Research::grantNamed(owner->ArrayIndex,"Americans","sf_hx_wallfortification")>=0,"fortification research can be granted");
    tickGains();dispatch();
    bool fortified=true;
    for(int i=0;i<3;++i) {
        const auto values=UnitHealth::read(walls[i]);
        const int increase=bonus(original[i].maximum);
        fortified &= values.maximum==original[i].maximum+increase && values.current==original[i].current+increase;
    }
    check(fortified,"owned walls gain 150 percent maximum health and keep prior damage");
    check(UnitHealth::read(enemyWall).maximum==enemyOriginal.maximum,"enemy wall keeps its original health");

    auto endpoint=place(wallTypes[0],owner,offset(origin,4,0));
    // Direct spawn bypasses the factory placement hook that joins wall segments.
    buildingProduced(endpoint);
    tickGains();dispatch();
    const int expected=original[0].maximum+bonus(original[0].maximum);
    for(int x=1;x<=4;++x) {
        auto wall=MapClass::Instance.GetCellAt(offset(origin,x,0))->GetBuilding();
        check(wall && wall->Owner==owner && wall->Type==walls[0]->Type,"connected wall segment is present");
        check(UnitHealth::read(wall).maximum==expected,"new wall segment starts fortified");
    }
    check(true,"newly placed and automatically connected wall segments are fortified");

    queueGainCheck(walls[0]->UniqueID);
    tickGains();dispatch();
    check(UnitHealth::read(walls[0]).maximum==expected,"each wall is fortified once");
    TerminateProcess(GetCurrentProcess(),0);
    return 0;
}
