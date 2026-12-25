// All distances are horizontal map cells. Headings use the same north/clockwise
// convention as DirStruct and unit:facing().
namespace Spatial {
constexpr double radians=3.14159265358979323846/180;
double numberAt(lua_State* L,int index,double lo,double hi) {
    double value=luaL_checknumber(L,index);
    if(!std::isfinite(value) || value<lo || value>hi) luaL_argerror(L,index,"value outside supported range");
    return value;
}
double heading(lua_State* L,int index) {
    return std::fmod(numberAt(L,index,-1e9,1e9),360.0)*radians;
}
int distance(lua_State* L) {
    charge(L,1);
    const auto a=firingPoint(L,2),b=firingPoint(L,3);
    lua_pushnumber(L,distanceCells(a,b));return 1;
}
int angle(lua_State* L) {
    charge(L,1);
    const auto a=firingPoint(L,2),b=firingPoint(L,3);
    double degrees=std::atan2(double(b.X-a.X),double(a.Y-b.Y))/radians;
    lua_pushnumber(L,degrees<0?degrees+360:degrees);return 1;
}
int offset(lua_State* L) {
    charge(L,1);
    auto p=firingPoint(L,2);
    const double yaw=heading(L,3),length=numberAt(L,4,-512,512)*256;
    p.X+=static_cast<int>(std::round(std::sin(yaw)*length));
    p.Y-=static_cast<int>(std::round(std::cos(yaw)*length));
    auto cell=CellClass::Coord2Cell(p);
    if(p.X<0 || p.Y<0 || p.X>=512*256 || p.Y>=512*256 || !MapClass::Instance.IsWithinUsableArea(cell,false)) {
        lua_pushnil(L);return 1;
    }
    lua_createtable(L,0,2);
    lua_pushnumber(L,p.X/256.0-0.5);lua_setfield(L,-2,"x");
    lua_pushnumber(L,p.Y/256.0-0.5);lua_setfield(L,-2,"y");
    return 1;
}
int cellInfo(lua_State* L) {
    charge(L,1);
    const auto pos=CellClass::Coord2Cell(firingPoint(L,2));
    auto cell=MapClass::Instance.TryGetCellAt(pos);
    if(!cell) {lua_pushnil(L);return 1;}
    pushPoint(L,pos);
    static constexpr const char* land[]={"Clear","Road","Water","Rock","Wall","Tiberium","Beach",
        "Rough","Ice","Railroad","Tunnel","Weeds"};
    const auto index=static_cast<unsigned>(cell->LandType);
    lua_pushstring(L,index<std::size(land)?land[index]:"None");lua_setfield(L,-2,"land");
    lua_pushinteger(L,cell->Level);lua_setfield(L,-2,"level");
    lua_pushboolean(L,cell->ContainsBridge());lua_setfield(L,-2,"bridge");
    auto b=cell->GetBuilding();
    pushUnit(L,alive(b)?b->UniqueID:0);lua_setfield(L,-2,"building");
    return 1;
}
bool freeAt(TechnoTypeClass* type,HouseClass* house,CellStruct p) {
    if(!type) return false;
    if(type->WhatAmI()==AbstractType::BuildingType) {
        auto building=static_cast<BuildingTypeClass*>(type);
        return house && BuildingSpawn::supported(building) && BuildingSpawn::available(building,house,p);
    }
    auto& map=MapClass::Instance;
    if(p.X<0 || p.Y<0 || p.X>=512 || p.Y>=512 || !map.IsWithinUsableArea(p,false)) return false;
    auto cell=map.TryGetCellAt(p);
    if(!cell || cell->GetBuilding() || cell->GetContent() || cell->Jumpjet) return false;
    auto speed=type->SpeedType==SpeedType::Winged?SpeedType::Wheel:type->SpeedType;
    if(speed<SpeedType::Foot || speed>SpeedType::FloatBeach) return false;
    const bool bridge=cell->ContainsBridge();
    if(bridge && GroundType::Array[static_cast<int>(LandType::Clear)].Cost[static_cast<int>(speed)]<=0) return false;
    return cell->IsClearToMove(speed,false,false,-1,type->MovementZone,-1,bridge);
}
int findFreeCell(lua_State* L) {
    auto at=firingPoint(L,2);
    auto type=TechnoTypeClass::Find(luaL_checkstring(L,3));
    auto radius=luaL_optinteger(L,4,3);
    if(radius<0 || radius>32) return luaL_error(L,"expected a search radius of 0..32");
    charge(L,1+static_cast<unsigned>(radius*radius/8));
    auto house=queryHouse(L);
    CellStruct chosen{};
    if(type && SpawnSite::find(at,static_cast<int>(radius),[&](CellStruct p){
        if(!freeAt(type,house,p)) return false;
        chosen=p;return true;
    })) pushPoint(L,chosen);else lua_pushnil(L);
    return 1;
}
int canEnter(lua_State* L) {
    charge(L,1);
    auto foot=abstract_cast<FootClass*>(live(L,handle(L,2)));
    auto pos=CellClass::Coord2Cell(firingPoint(L,3));
    lua_pushboolean(L,foot && (foot->GetMapCoords()==pos || freeAt(foot->GetTechnoType(),foot->Owner,pos)));
    return 1;
}
int search(lua_State* L) {
    const std::string_view mode=lua_tostring(L,lua_upvalueindex(1));
    const bool line=mode=="lineUnits",nearest=mode=="nearestUnit";
    auto start=firingPoint(L,2),center=start;
    auto unit=luaL_testudata(L,2,"Starfall.Unit")?live(L,handle(L,2)):nullptr;
    NearbyFilter filter;
    double radius=0,dx=0,dy=0,half=0,cosine=0;
    if(line) {
        auto end=firingPoint(L,3);
        dx=(end.X-start.X)/256.0;dy=(end.Y-start.Y)/256.0;
        half=numberAt(L,4,0,128)/2;
        center.X=(start.X+end.X)/2;center.Y=(start.Y+end.Y)/2;
        radius=std::hypot(dx,dy)/2+half+1.0/256;
        filter.read(L,5);
    } else if(nearest) {
        bool options=lua_istable(L,3);
        radius=options || lua_isnoneornil(L,3)?128:numberAt(L,3,0,128);
        filter.read(L,options?3:4);
    } else {
        double yaw=heading(L,3);
        dx=std::sin(yaw);dy=-std::cos(yaw);
        cosine=std::cos(numberAt(L,4,0,360)*radians/2);
        radius=numberAt(L,5,0,128);
        filter.read(L,6);
    }
    auto owner=queryHouse(L);
    int n=0;DWORD best=0;double closest=radius;
    if(!nearest) lua_newtable(L);
    if(owner) {
        const auto& objects=frame(L).nearbyObjects();
        charge(L,1+static_cast<unsigned>(objects.size()/16));
        LuaNearby::visit(objects,center,radius,[&](DWORD id,TechnoClass* u){
            if(!alive(u) || !u->Owner || !u->IsOnMap || u->InLimbo || (u==unit && !filter.includeSelf)) return;
            auto at=u->GetCenterCoords();
            double x=(at.X-start.X)/256.0,y=(at.Y-start.Y)/256.0;
            if(line) {
                double len2=dx*dx+dy*dy;
                double t=len2?std::clamp((x*dx+y*dy)/len2,0.0,1.0):0;
                if(std::hypot(x-dx*t,y-dy*t)>half) return;
            } else {
                double d=std::hypot(x,y);
                if(d>closest || (nearest && best && d==closest && id>best)) return;
                if(!nearest && x*dx+y*dy+1e-9<cosine*d) return;
                if(nearest) {
                    if(filter.matches(u,owner)) {best=id;closest=d;}
                    return;
                }
            }
            if(filter.matches(u,owner)) {pushUnit(L,id);lua_rawseti(L,-2,++n);}
        });
    }
    if(nearest) pushUnit(L,best);
    return 1;
}
}
void spatialMethods(lua_State* L) {
    for(auto name:{"lineUnits","coneUnits","nearestUnit"}) {
        lua_pushstring(L,name);lua_pushcclosure(L,Spatial::search,1);lua_setfield(L,-2,name);
    }
    static constexpr luaL_Reg methods[]={{"distance",Spatial::distance},{"angle",Spatial::angle},
        {"offset",Spatial::offset},{"cell",Spatial::cellInfo},{"findFreeCell",Spatial::findFreeCell},
        {"canEnter",Spatial::canEnter},{nullptr,nullptr}};
    luaL_setfuncs(L,methods,0);
}
