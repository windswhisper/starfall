// Launch restrictions are separate from effect masks. Bonus actions only use the latter.
namespace LaunchRules {
struct Rules {
    int money=0, shots=-1;
    double minimum=-1,maximum=-1;
    bool human=true,ai=true,shroud=true,anyDesignator=false,anyInhibitor=false;
    std::set<HouseTypeClass*> required,forbidden;
    std::set<BuildingTypeClass*> aux,negative;
    std::set<TechnoTypeClass*> designators,inhibitors;
};
std::map<SuperWeaponTypeClass*,Rules> rules;
std::map<TechnoTypeClass*,int> designatorRanges,inhibitorRanges;
std::map<BuildingTypeClass*,std::set<SuperWeaponTypeClass*>> extraProviders;

bool field(const string& key) {
    static const std::set<string,std::less<>> names={
        "money.amount","sw.shots","sw.allowplayer","sw.allowai","sw.fireintoshroud",
        "sw.requiredhouses","sw.forbiddenhouses","sw.auxbuildings","sw.negbuildings",
        "sw.rangeminimum","sw.rangemaximum","sw.designators","sw.inhibitors",
        "sw.anydesignator","sw.anyinhibitor","designatorrange","inhibitorrange","superweapons"};
    return names.contains(key);
}
void reset() {
    rules.clear();designatorRanges.clear();inhibitorRanges.clear();extraProviders.clear();
}
void readUnits(const Sections& sections) {
    for(const auto& [id,values]:sections) {
        for(const auto& [key,text]:values) {
            if(key=="superweapons") {
                if(auto b=BuildingTypeClass::Find(id.c_str())) {
                    auto& types=extraProviders[b];types.clear();
                    for(const auto& name:ConfigText::split(text))
                        if(auto sw=SuperWeaponTypeClass::Find(name.c_str())) types.insert(sw);
                }
            } else if(key=="designatorrange" || key=="inhibitorrange") {
                if(auto t=TechnoTypeClass::Find(id.c_str())) {
                    auto& ranges=key=="designatorrange"?designatorRanges:inhibitorRanges;
                    int n=number(text);
                    if(n>=0) ranges[t]=n;
                    else {ranges.erase(t);invalidField(id,key+"="+text);}
                }
            }
        }
    }
}
bool configure(SuperWeaponTypeClass* sw,const ScriptFields& values) {
    Rules r;
    auto read=[&](const char* key,auto& out) {
        auto it=values.find(lower(key));
        if(it==values.end() || it->second.empty()) return true;
        const auto value=lower(it->second);
        using T=std::decay_t<decltype(out)>;
        if constexpr(std::is_same_v<T,bool>) {
            if(includes({"yes","true","1"},value)) {out=true;return true;}
            if(includes({"no","false","0"},value)) {out=false;return true;}
        } else if constexpr(std::is_arithmetic_v<T>) {
            auto begin=value.data(),end=begin+value.size();
            if(*begin=='+') ++begin;
            auto parsed=std::from_chars(begin,end,out);
            if(parsed.ec==std::errc{} && parsed.ptr==end && std::isfinite(static_cast<double>(out)) &&
               (value.front()!='+' || out>=0) && out!=INT_MIN && (std::string_view(key)!="SW.Shots" || out>=-1)) return true;
        } else {
            if(value=="none" || value=="<none>") return true;
            using Type=std::remove_pointer_t<typename T::value_type>;
            for(const auto& token:ConfigText::split(value)) {
                auto type=Type::Find(token.c_str());
                if(!type) {invalidField(sw->ID,string(key)+"="+token);return false;}
                out.insert(type);
            }
            if(!out.empty()) return true;
        }
        invalidField(sw->ID,string(key)+"="+value);return false;
    };
    const bool valid=read("Money.Amount",r.money) && read("SW.Shots",r.shots) &&
        read("SW.AllowPlayer",r.human) && read("SW.AllowAI",r.ai) && read("SW.FireIntoShroud",r.shroud) &&
        read("SW.RequiredHouses",r.required) && read("SW.ForbiddenHouses",r.forbidden) &&
        read("SW.AuxBuildings",r.aux) && read("SW.NegBuildings",r.negative) &&
        read("SW.RangeMinimum",r.minimum) && read("SW.RangeMaximum",r.maximum) &&
        read("SW.AnyDesignator",r.anyDesignator) && (r.anyDesignator || read("SW.Designators",r.designators)) &&
        read("SW.AnyInhibitor",r.anyInhibitor) && (r.anyInhibitor || read("SW.Inhibitors",r.inhibitors));
    if(valid) rules.emplace(sw,std::move(r));
    return valid;
}

bool online(TechnoClass* u) {
    return u && u->IsAlive && u->Health>0 && u->IsOnMap && !u->InLimbo && !u->Deactivated &&
        !u->BeingWarpedOut && !u->IsUnderEMP() && !TimeStasis::frozen(u->UniqueID);
}
bool inRange(const Rules& r,SuperWeaponTypeClass* sw,HouseClass* house,CellStruct point) {
    if(r.minimum<0 && r.maximum<0) return true;
    for(auto b:house->Buildings) {
        if(!online(b) || b->CurrentMission==Mission::Selling || b->CurrentMission==Mission::Construction ||
           (sw->IsPowered && !b->IsPowerOnline())) continue;
        if(!b->HasSuperWeapon(sw->ArrayIndex)) {
            auto it=extraProviders.find(b->Type);
            if(it==extraProviders.end() || !it->second.contains(sw)) continue;
        }
        const auto distance=point.DistanceFrom(CellClass::Coord2Cell(b->GetCenterCoords()));
        if(distance>=r.minimum && (r.maximum<0 || distance<=r.maximum)) return true;
    }
    return false;
}
bool covered(const Rules& r,HouseClass* house,CellStruct point) {
    bool marked=!r.anyDesignator && r.designators.empty();
    const bool checkEnemy=r.anyInhibitor || !r.inhibitors.empty();
    if(marked && !checkEnemy) return true;
    for(auto u:TechnoClass::Array) {
        if(!u || !u->Owner) continue;
        const bool own=u->Owner==house;
        if(own?marked:!checkEnemy) continue;
        auto type=u->GetTechnoType();
        if(own?(!r.anyDesignator && !r.designators.contains(type)):
               (!r.anyInhibitor && !r.inhibitors.contains(type))) continue;
        if(!online(u) || (!own && house->IsAlliedWith(u->Owner))) continue;
        const auto& ranges=own?designatorRanges:inhibitorRanges;
        auto it=ranges.find(type);
        const auto range=it==ranges.end()?type->Sight:it->second;
        if(point.DistanceFrom(CellClass::Coord2Cell(u->GetCenterCoords()))>range) continue;
        if(!own) {
            if(auto building=abstract_cast<BuildingClass*>(u);building && !building->IsPowerOnline()) continue;
            return false;
        }
        marked=true;
        if(!checkEnemy) break;
    }
    return marked;
}
bool allowed(const Rules& r,SuperWeaponTypeClass* sw,HouseClass* h,CellStruct point) {
    if(!(h->IsControlledByHuman()?r.human:r.ai) || (!r.required.empty() && !r.required.contains(h->Type)) ||
       r.forbidden.contains(h->Type) || (r.money<0 && !h->CanTransactMoney(r.money))) return false;
    if(r.shots>=0) {
        auto it=shotCounts.find({h->ArrayIndex,sw->ID});
        if(!r.shots || (it!=shotCounts.end() && it->second>=r.shots)) return false;
    }
    auto owned=[h](BuildingTypeClass* b){return h->CountOwnedAndPresent(b)>0;};
    if((sw->AuxBuilding && !owned(sw->AuxBuilding)) ||
       (!r.aux.empty() && std::none_of(r.aux.begin(),r.aux.end(),owned)) ||
       std::any_of(r.negative.begin(),r.negative.end(),owned)) return false;
    return inRange(r,sw,h,point) && covered(r,h,point);
}
bool cursor(SuperWeaponTypeClass* sw,HouseClass* h,CellStruct point) {
    if(!h || !Targeting::canAim(sw,h,point)) return false;
    auto it=rules.find(sw);
    if(it==rules.end()) return false;
    // Shroud is local presentation data. Never consult it on receipt of a network event.
    if(!it->second.shroud) {
        auto cell=MapClass::Instance.TryGetCellAt(point);
        if(!cell || cell->IsShrouded()) return false;
    }
    return allowed(it->second,sw,h,point);
}
bool commit(SuperWeaponTypeClass* sw,HouseClass* h,CellStruct point) {
    auto it=rules.find(sw);
    if(it==rules.end() || !allowed(it->second,sw,h,point)) return false;
    const auto& r=it->second;
    if(r.shots>=0) ++shotCounts[{h->ArrayIndex,sw->ID}];
    if(r.money) h->TransactMoney(r.money);
    return true;
}
}
