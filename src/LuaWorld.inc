// Game-side operations for the regular skill context. Never use the local player
// to select a house: multiplayer peers must agree on all gameplay results.
int spawnedUnits(lua_State* L) {
    auto& ids=frame(L).event.spawned;
    charge(L,1+static_cast<unsigned>(ids.size()));
    lua_newtable(L);int n=0;
    for(auto id:ids) if(live(L,id)) {pushUnit(L,id);lua_rawseti(L,-2,++n);}
    return 1;
}
int spawnOne(lua_State* L) {
    auto& f=frame(L);
    if(f.damage || !f.eventObjects) return luaL_error(L,"cannot spawn in a damage callback");
    const std::string_view method=lua_tostring(L,lua_upvalueindex(1));
    const auto id=luaL_checkstring(L,2);
    const auto at=firingPoint(L,3);
    if(method=="spawnUnit") {
        ScriptFields fields{{"action","spawnunit"},{"action.unittype",lower(id)},{"action.target","victimlocation"}};
        ActionPositions positions;
        positions.point=CellClass::Coord2Cell(at);
        const bool ok=action(L,fields,f.skill.id,positions);
        pushUnit(L,ok && !f.event.spawned.empty()?f.event.spawned.back():0);
        return 1;
    }
    const bool terrain=method=="spawnTerrain";
    auto radius=luaL_optinteger(L,4,terrain?0:3);
    if(radius<0 || radius>32) return luaL_error(L,"expected a search radius of 0..32");
    charge(L,1+static_cast<unsigned>(radius*radius/8));
    if(terrain) {
        CellStruct cell{};
        if(SpawnSite::terrain(TerrainTypeClass::Find(id),at,static_cast<int>(radius),&cell)) {
            f.changed=true;pushPoint(L,cell);
        } else lua_pushnil(L);
    } else {
        BuildingClass* building=nullptr;
        if(BuildingSpawn::create(BuildingTypeClass::Find(id),queryHouse(L),at,static_cast<int>(radius),&building)) {
            (*f.eventObjects)[building->UniqueID]=building;
            f.changed=true;pushUnit(L,building->UniqueID);
        } else lua_pushnil(L);
    }
    return 1;
}
int players(lua_State* L) {
    charge(L,1);
    lua_newtable(L);int n=0;
    for(auto h:HouseClass::Array) if(Research::Detail::Runtime::eligibleHouse(h)) {
        lua_pushinteger(L,h->ArrayIndex);lua_rawseti(L,-2,++n);
    }
    return 1;
}
int isAllied(lua_State* L) {
    charge(L,1);
    auto a=queryHouse(L,2),b=queryHouse(L,3);
    lua_pushboolean(L,a && b && (a==b || a->IsAlliedWith(b)));return 1;
}
int owned(lua_State* L) {
    const bool count=lua_toboolean(L,lua_upvalueindex(1))!=0;
    auto house=queryHouse(L,2);
    NearbyFilter filter;
    if(count) {
        if(!lua_isnoneornil(L,3)) filter.types=list(L,3);
    } else filter.read(L,3);
    int n=0;
    if(!count) lua_newtable(L);
    if(house) {
        auto& objects=frame(L).nearbyObjects();
        charge(L,1+static_cast<unsigned>(objects.size()/8));
        for(const auto& [id,u]:objects) {
            if(!alive(u) || u->Owner!=house || u->InLimbo || !u->IsOnMap || !filter.matches(u,house)) continue;
            ++n;
            if(!count) {pushUnit(L,id);lua_rawseti(L,-2,n);}
        }
    }
    if(count) lua_pushinteger(L,n);
    return 1;
}
int canBuild(lua_State* L) {
    charge(L,2);
    auto house=queryHouse(L,2);
    auto type=TechnoTypeClass::Find(luaL_checkstring(L,3));
    lua_pushboolean(L,Research::Detail::Runtime::eligibleHouse(house) && type && house->CanBuild(type,false,false)==CanBuildResult::Buildable);
    return 1;
}
int superWeaponInfo(lua_State* L) {
    charge(L,1);
    auto type=SuperWeaponTypeClass::Find(luaL_checkstring(L,2));
    auto house=queryHouse(L,3);
    auto sw=house && type?house->Supers.GetItemOrDefault(type->ArrayIndex):nullptr;
    if(!sw) {lua_pushnil(L);return 1;}
    lua_createtable(L,0,5);
    lua_pushboolean(L,sw->IsPresent);lua_setfield(L,-2,"present");
    lua_pushboolean(L,sw->IsReady);lua_setfield(L,-2,"ready");
    lua_pushboolean(L,sw->IsSuspended);lua_setfield(L,-2,"suspended");
    lua_pushboolean(L,sw->IsOneTime);lua_setfield(L,-2,"oneTime");
    lua_pushinteger(L,sw->RechargeTimer.GetTimeLeft());lua_setfield(L,-2,"remaining");
    return 1;
}
int hasSuperWeapon(lua_State* L) {
    superWeaponInfo(L);
    if(lua_isnil(L,-1)) lua_pushboolean(L,false);else lua_getfield(L,-1,"present");
    return 1;
}
int spend(lua_State* L) {
    charge(L,1);
    auto& f=frame(L);
    if(f.damage) return luaL_error(L,"cannot spend during damage interception");
    auto amount=luaL_checkinteger(L,2);
    if(amount<=0 || amount>INT_MAX) return luaL_error(L,"expected a positive 32-bit amount");
    auto house=queryHouse(L,3);
    bool success=false;
    if(Research::Detail::Runtime::eligibleHouse(house)) {
        if(lua_toboolean(L,lua_upvalueindex(1))) {
            const int h=house->ArrayIndex;
            if(Research::balance(h)>=amount) {Research::points[h]-=static_cast<int>(amount);success=true;}
        } else if(house->Available_Money()>=amount) {
            house->TakeMoney(static_cast<int>(amount));success=true;
        }
    }
    f.changed|=success;
    lua_pushboolean(L,success);return 1;
}
int scriptLog(lua_State* L) {
    charge(L,64);
    string line;
    for(int i=2;i<=lua_gettop(L);++i) {
        if(i>2) line+=" ";
        if(lua_isboolean(L,i)) line+=lua_toboolean(L,i)?"true":"false";
        else if(lua_isnil(L,i)) line+="nil";
        else line+=luaL_checkstring(L,i);
        if(line.size()>1024) return luaL_error(L,"log line exceeds 1024 bytes");
    }
    for(auto& c:line) if(c=='\r' || c=='\n') c=' ';
    configLog("Lua ["+frame(L).skill.id+"] "+line);
    return 0;
}
int scriptMessage(lua_State* L) {
    ScriptFields fields{{"action","showmessage"},{"action.text",luaL_checkstring(L,2)}};
    return result(L,action(L,fields,frame(L).skill.id,{}));
}
int scriptDebug(lua_State* L) {
    auto& f=frame(L);
    lua_createtable(L,0,4);
    lua_pushstring(L,f.skill.id.c_str());lua_setfield(L,-2,"skill");
    lua_pushstring(L,f.event.trigger.c_str());lua_setfield(L,-2,"trigger");
    lua_pushinteger(L,f.operations);lua_setfield(L,-2,"operations");
    lua_pushinteger(L,4096-f.operations);lua_setfield(L,-2,"remaining");
    return 1;
}
void worldMethods(lua_State* L) {
    for(auto name:{"spawnUnit","spawnBuilding","spawnTerrain"}) {
        lua_pushstring(L,name);lua_pushcclosure(L,spawnOne,1);lua_setfield(L,-2,name);
    }
    for(bool second:{false,true}) {
        lua_pushboolean(L,second);lua_pushcclosure(L,owned,1);lua_setfield(L,-2,second?"unitCount":"ownedUnits");
        lua_pushboolean(L,second);lua_pushcclosure(L,spend,1);lua_setfield(L,-2,second?"spendResearchPoints":"spendCredits");
    }
    static constexpr luaL_Reg methods[]={{"spawnedUnits",spawnedUnits},{"players",players},
        {"isAllied",isAllied},{"canBuild",canBuild},{"superWeaponInfo",superWeaponInfo},
        {"hasSuperWeapon",hasSuperWeapon},{"log",scriptLog},{"debug",scriptDebug},{"message",scriptMessage},
        {nullptr,nullptr}};
    luaL_setfuncs(L,methods,0);
}
