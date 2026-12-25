// Included inside ScriptActions. Read-only lookups never create a ticket or draw a card.
int grantFreeResearch(lua_State* L) {return freeResearchScope(L,false);}
int researchCandidates(lua_State* L) {return freeResearchScope(L,true);}

HouseClass* queryHouse(lua_State* L,int arg=0) {
    auto index=(!arg || lua_isnoneornil(L,arg))?contextHouse(L):luaL_checkinteger(L,arg);
    return index>=0 && index<HouseClass::Array.Count?HouseClass::Array.Items[index]:nullptr;
}
string queryKey(lua_State* L,int arg=2) {return lower(trim(luaL_checkstring(L,arg)));}
void pushUtf8(lua_State* L,const std::wstring& text) {
    const int len=static_cast<int>(text.size());
    const int bytes=WideCharToMultiByte(CP_UTF8,0,text.data(),len,nullptr,0,nullptr,nullptr);
    string utf8(bytes,0);
    if(bytes) WideCharToMultiByte(CP_UTF8,0,text.data(),len,utf8.data(),bytes,nullptr,nullptr);
    lua_pushlstring(L,utf8.data(),utf8.size());
}
int researchList(lua_State* L) {
    charge(L,1);
    auto house=queryHouse(L,2);
    lua_newtable(L);
    if(!house) return 1;
    const int h=house->ArrayIndex;
    auto it=Research::unlocked.find(h);
    if(it==Research::unlocked.end()) return 1;
    charge(L,static_cast<unsigned>(it->second.size()/8));
    int n=0;
    auto append=[&](const string& id){lua_pushstring(L,id.c_str());lua_rawseti(L,-2,++n);};
    auto order=Research::unlockOrder.find(h);
    if(order!=Research::unlockOrder.end() && order->second.size()==it->second.size()) {
        for(const auto& id:order->second) append(id);
    } else {
        for(int i:Research::completedProjects(h)) append(Research::options[i].id);
    }
    return 1;
}
int researchInfo(lua_State* L) {
    charge(L,1);
    const auto id=queryKey(L);
    auto house=queryHouse(L,3);
    const auto& options=Research::options;
    auto it=std::find_if(options.begin(),options.end(),[&](const auto& o){return o.id==id;});
    if(!house || it==options.end()) {lua_pushnil(L);return 1;}
    constexpr const char* tiers[]={"Common","Rare","Epic","Insane","Invalid"};
    lua_createtable(L,0,7);
    lua_pushstring(L,it->id.c_str());lua_setfield(L,-2,"id");
    lua_pushstring(L,tiers[static_cast<int>(it->rarity)]);lua_setfield(L,-2,"rarity");
    pushUtf8(L,it->name);lua_setfield(L,-2,"name");
    pushUtf8(L,it->summary);lua_setfield(L,-2,"summary");
    pushUtf8(L,Research::describe(static_cast<int>(it-options.begin()),house->ArrayIndex));lua_setfield(L,-2,"detail");
    lua_pushboolean(L,it->repeatable);lua_setfield(L,-2,"repeatable");
    lua_pushboolean(L,it->grantOnly);lua_setfield(L,-2,"grantOnly");
    return 1;
}
int canResearch(lua_State* L) {
    charge(L,1);
    auto house=queryHouse(L,3);
    const auto id=queryKey(L);
    if(!Research::Detail::Runtime::eligibleHouse(house) || !house->Type || id.empty()) {lua_pushboolean(L,false);return 1;}
    auto rows=Research::freeCandidates(house->ArrayIndex,house->Type->ID,{id},{},{});
    lua_pushboolean(L,!rows.empty() && Research::canApply(house->ArrayIndex,rows.front()));
    return 1;
}
int researchCount(lua_State* L) {
    charge(L,1);
    auto house=queryHouse(L,3);
    int count=house?Research::acquisitionCount(house->ArrayIndex,queryKey(L)):0;
    lua_pushinteger(L,count);return 1;
}
int hasResearch(lua_State* L) {
    researchCount(L);
    bool owned=lua_tointeger(L,-1)>0;
    lua_pop(L,1);lua_pushboolean(L,owned);return 1;
}
int researchCounter(lua_State* L) {
    charge(L,1);
    auto house=queryHouse(L,4);
    auto key=queryKey(L)+"."+queryKey(L,3);
    if(!house || !Research::counterProjects.contains(key)) lua_pushnil(L);
    else lua_pushinteger(L,Research::counter(house->ArrayIndex,key));
    return 1;
}
int bondCount(lua_State* L) {
    charge(L,1);
    auto house=queryHouse(L,3);
    auto it=Research::bondIndex.find(queryKey(L));
    if(!house || it==Research::bondIndex.end()) lua_pushnil(L);
    else lua_pushinteger(L,Research::bondCount(house->ArrayIndex,Research::bonds[it->second]));
    return 1;
}
int globalVariable(lua_State* L) {
    charge(L,1);
    auto it=GlobalVariables::values.find(queryKey(L));
    if(it==GlobalVariables::values.end()) lua_pushnil(L);
    else lua_pushinteger(L,it->second);
    return 1;
}
int playerVariable(lua_State* L) {
    charge(L,1);
    auto house=queryHouse(L,3);
    auto it=PlayerVariables::variables.find(queryKey(L));
    if(!house || it==PlayerVariables::variables.end()) lua_pushnil(L);
    else lua_pushinteger(L,it->second.read(house->ArrayIndex));
    return 1;
}
static constexpr luaL_Reg researchMethods[]={
    {"researchCandidates",researchCandidates},{"researchInfo",researchInfo},{"researchList",researchList},
    {"researchCount",researchCount},{"hasResearch",hasResearch},{"canResearch",canResearch},
    {"researchCounter",researchCounter},{"bondCount",bondCount},
    {"globalVariable",globalVariable},{"playerVariable",playerVariable},{nullptr,nullptr}
};
