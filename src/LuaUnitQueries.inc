// Included in ScriptActions after handle, live, pushPoint and charge.
int unitState(lua_State* L) {
    charge(L,1);
    auto u=live(L,handle(L,1));
    if(!u) {lua_pushnil(L);return 1;}
    const auto name=lower(luaL_checkstring(L,2));
    bool yes=false;
    if(name=="moving") {
        auto foot=abstract_cast<FootClass*>(u);
        yes=foot && foot->Locomotor && foot->Locomotor->Is_Really_Moving_Now();
    } else if(name=="attacking") yes=u->Target!=nullptr;
    else if(name=="cloaked") yes=u->CloakState==CloakState::Cloaked;
    else if(name=="deployed") yes=deploymentOf(u)==DeployPosture::Deployed;
    else if(name=="ironcurtained") yes=u->IsIronCurtained() && !u->ForceShielded;
    else if(name=="forceshielded") yes=u->IsIronCurtained() && u->ForceShielded;
    else if(name=="emp") yes=u->IsUnderEMP() || empLocked(u);
    else if(name=="stunned") yes=Stun::remaining(u)>0;
    else if(name=="timestasis") yes=Stasis::frozen(u);
    else if(name=="powered") yes=!u->Deactivated && !u->IsUnderEMP() && u->IsPowerOnline();
    else if(name=="inair") yes=u->IsInAir();
    else if(name=="intransport") yes=u->Transporter!=nullptr;
    else if(name=="inbunker") yes=inTankBunker(u);
    else if(name=="mounted") yes=UnitMount::mounted(u);
    else if(name=="onmap") yes=u->IsOnMap && !u->InLimbo;
    else return luaL_error(L,"unknown unit state: %s",name.c_str());
    lua_pushboolean(L,yes);return 1;
}
int unitQuery(lua_State* L) {
    charge(L,1);
    auto id=handle(L,1);
    auto u=live(L,id);
    if(!u) {lua_pushnil(L);return 1;}
    std::string_view key=lua_tostring(L,lua_upvalueindex(1));
    if(key=="target" || key=="transport" || key=="parent") {
        TechnoClass* other=nullptr;
        if(key=="parent") {
            auto it=UnitMount::links.find(id);
            if(it!=UnitMount::links.end()) other=live(L,it->second.parentId);
        } else if(key=="transport") other=u->Transporter;
        else other=abstract_cast<TechnoClass*>(u->Target);
        pushUnit(L,alive(other)?other->UniqueID:0);
    } else if(key=="targetPoint" || key=="destination") {
        if(key=="destination") {
            auto cell=moveDestination(u);
            if(cell) pushPoint(L,cell->MapCoords);else lua_pushnil(L);
        } else if(u->Target) pushPoint(L,CellClass::Coord2Cell(u->Target->GetCoords()));
        else lua_pushnil(L);
    } else if(key=="mission") {
        const auto mission=u->CurrentMission;
        const auto name=static_cast<unsigned>(mission)<32?MissionControlClass::FindName(mission):nullptr;
        if(name) lua_pushstring(L,name);else lua_pushnil(L);
    } else if(key=="facing") lua_pushnumber(L,static_cast<unsigned short>(u->PrimaryFacing.Current().Raw)*(360.0/65536));
    else if(key=="turretFacing") {
        if(u->HasTurret()) lua_pushnumber(L,static_cast<unsigned short>(u->TurretFacing().Raw)*(360.0/65536));else lua_pushnil(L);
    } else if(key=="speed") {
        auto foot=abstract_cast<FootClass*>(u);
        lua_pushnumber(L,foot?foot->GetCurrentSpeed()/256.0:0.0);
    } else if(key=="experience") lua_pushnumber(L,u->Veterancy.Veterancy);
    else if(key=="armor") {
        static constexpr const char* names[]={"none","flak","plate","light","medium","heavy",
            "wood","steel","concrete","special_1","special_2"};
        const auto armor=static_cast<unsigned>(UnitArmor::effective(u));
        if(armor<std::size(names)) lua_pushstring(L,names[armor]);else lua_pushinteger(L,armor);
    } else if(key=="weapon" || key=="range") {
        const auto index=luaL_optinteger(L,2,0);
        if(index<0 || index>1) return luaL_error(L,"weapon index out of bounds");
        const int slot=static_cast<int>(index);
        auto rule=slotRule(id,slot);
        auto mount=rule && rule->disabled?nullptr:u->GetWeapon(slot);
        if(!mount || !mount->WeaponType) lua_pushnil(L);
        else if(key=="weapon") lua_pushstring(L,mount->WeaponType->ID);
        else lua_pushnumber(L,u->GetWeaponRange(slot)/256.0);
    } else if(key=="cargo") {
        auto value=Logistics::cargoCount(id,lower(trim(luaL_checkstring(L,2))));
        if(value) lua_pushinteger(L,*value);else lua_pushnil(L);
    } else if(key=="cooldown") {
        auto skill=lower(trim(luaL_checkstring(L,2)));
        if(!ownsPassive(u,skill,GrantRead::Snapshot)) {lua_pushnil(L);return 1;}
        for(const auto& spec:ActiveSkills::specs) if(spec.id==skill) {
            lua_pushinteger(L,ActiveSkills::remaining(u,spec));return 1;
        }
        unsigned now=Unsorted::CurrentFrame,next=0;
        if(auto it=counts.find(id);it!=counts.end())
            if(auto p=it->second.find(skill);p!=it->second.end()) next=p->second.next;
        lua_pushinteger(L,next>now?next-now:0);
    } else if(key=="passives") {
        auto held=unitSkills(u);extraSkills(u,&held,GrantRead::Snapshot);
        lua_newtable(L);int n=0;
        for(const auto& skill:held) if(skills.contains(skill) && !suppressed(id,skill)) {
            lua_pushstring(L,skill.c_str());lua_rawseti(L,-2,++n);
        }
    } else if(key=="children") {
        charge(L,static_cast<unsigned>(UnitMount::links.size()/16));
        lua_newtable(L);int n=0;
        for(const auto& [child,link]:UnitMount::links) if(link.parentId==id && live(L,child)) {
            pushUnit(L,child);lua_rawseti(L,-2,++n);
        }
    } else return luaL_error(L,"unknown unit property");
    return 1;
}
int unitById(lua_State* L) {
    charge(L,1);
    const auto id=luaL_checkinteger(L,2);
    pushUnit(L,id>0 && id<=UINT32_MAX && live(L,static_cast<DWORD>(id))?static_cast<DWORD>(id):0);
    return 1;
}
