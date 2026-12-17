#include "MotionTrails.h"
#include "MotionPath.h"
#include "TrailTexture.h"
#include "../../src/ConfigText.h"
#include "../../src/ForceMove.h"
#include "../../src/VisualScale.h"
#include <CCINIClass.h>
#include <BulletClass.h>
#include <TechnoClass.h>
#include <HouseClass.h>
#include <MapClass.h>
#include <Unsorted.h>
#include <algorithm>
#include <cmath>
#include <charconv>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ArtSp::MotionTrails {
namespace {
using Tracers::Style;
std::unordered_map<std::string,Style> styles;
std::unordered_map<TechnoTypeClass*,Slots> units;
std::unordered_map<BulletTypeClass*,Slot> bullets;
bool rebuild=false;

std::string value(const char* section,const std::string& key) {
    char buf[512]{};
    CCINIClass::INI_Art.ReadString(section,key.c_str(),"",buf);
    return ConfigText::trim(buf);
}
void invalid(const char* section,const std::string& key) {
    ConfigText::configLog(std::string("ArtSp: [")+section+"] invalid "+key+" - motion trail skipped");
}
bool boolean(const std::string& raw,bool& v) {
    if(raw.empty()) return true;
    const auto s=ConfigText::lower(raw);
    if(s=="yes" || s=="true" || s=="1") v=true;
    else if(s=="no" || s=="false" || s=="0") v=false;
    else return false;
    return true;
}
const Style* lookup(const std::string& id) {
    if(auto it=styles.find(id);it!=styles.end()) return &it->second;
    auto art=CCINIClass::INI_Art.GetSection(id.c_str());
    if(!art) return nullptr;
    const auto section=art->Name;
    Style s;
    s.length=256; s.duration=12;
    auto number=[&](const char* key,int& dest,int max,int min=1) {
        auto raw=value(section,key);
        if(raw.empty()) return true;
        dest=ConfigText::number(raw);
        if(dest>=min && dest<=max) return true;
        invalid(section,key);return false;
    };
    auto flag=[&](const char* key,bool& dest) {
        if(boolean(value(section,key),dest)) return true;
        invalid(section,key);return false;
    };
    auto color=[&](const char* key,ColorStruct& dest) {
        auto raw=value(section,key);
        if(raw.empty()) return true;
        auto rgb=ConfigText::rgb(raw);
        if(!rgb) {invalid(section,key);return false;}
        dest={BYTE((*rgb)[0]),BYTE((*rgb)[1]),BYTE((*rgb)[2])};return true;
    };
    auto texture=value(section,"Texture");
    if(!texture.empty()) {
        const auto mode=ConfigText::lower(value(section,"Texture.Mode"));
        const auto blend=ConfigText::lower(value(section,"Texture.Blend"));
        s.tile=mode=="tile";
        s.additive=blend=="additive";
        if(!mode.empty() && !s.tile && mode!="stretch") {invalid(section,"Texture.Mode");return nullptr;}
        if(!blend.empty() && !s.additive && blend!="alpha") {invalid(section,"Texture.Blend");return nullptr;}
        if(!number("Texture.FrameDelay",s.frameDelay,120)) return nullptr;
        s.texture=Tracers::loadTexture(texture);
        if(!s.texture) {invalid(section,"Texture="+texture);return nullptr;}
        s.color=s.tailColor={255,255,255};
        s.width=std::min(64,s.texture->height);
    }
    if(!color("Color",s.color) || !flag("Gradient",s.gradient) ||
       (s.gradient && !color("TailColor",s.tailColor)) ||
       !number("Length",s.length,4096) || !number("Width",s.width,s.texture?64:8) ||
       !number("JetLength",s.jetLength,s.length,0) ||
       !number("FadeDuration",s.duration,120) || !number("SegmentLength",s.segment,4096) ||
       !number("BreakDistance",s.limit,8192) || !flag("IsHouseColor",s.house) ||
       !flag("IgnoreVertical",s.ignoreVertical)) return nullptr;
    return &styles.emplace(id,s).first->second;
}
}
bool parseOffset(const std::string& raw,CoordStruct& at) {
    if(raw.empty()) return true;
    size_t start=0;
    for(auto v:{&at.X,&at.Y,&at.Z}) {
        const auto comma=raw.find(',',start);
        if((comma==std::string::npos)!=(v==&at.Z)) return false;
        auto s=ConfigText::trim(raw.substr(start,comma-start));
        auto end=s.data()+s.size();
        auto result=std::from_chars(s.data(),end,*v);
        if(result.ec!=std::errc{} || result.ptr!=end || *v<-4096 || *v>4096) return false;
        start=comma+1;
    }
    return true;
}
namespace {
const char* sectionFor(ObjectTypeClass* type) {
    auto& art=CCINIClass::INI_Art;
    auto section=type->ImageFile[0]?art.GetSection(type->ImageFile):nullptr;
    if(!section) section=art.GetSection(type->ID);
    return section?section->Name:nullptr;
}
void bindBullet(BulletTypeClass* type) {
    if(!type || type->Inviso) return;
    auto section=sectionFor(type);
    if(!section) return;
    auto id=value(section,"MotionTrail");
    if(id.empty()) return;
    Style style;
    if(!resolveStyle(id,style)) {invalid(section,"MotionTrail="+id);return;}
    bullets.emplace(type,Slot{style});
}
struct Track : Path {
    const Slot* source=nullptr;
    bool seen=false;
    explicit Track(const Slot& slot):flh(slot.flh),turret(slot.turret) {style=slot.style;}
    CoordStruct flh{};
    bool turret=false;
    CoordStruct jetOrigin{};
    double extension=0;

    void jet(CoordStruct origin,CoordStruct nozzle,double angle,unsigned frame) {
        const int length=style.jetLength;
        const auto tip=nozzle+CoordStruct{-int(std::lround(length*std::cos(angle))),
                                          int(std::lround(length*std::sin(angle))),0};
        // Keep the live flame as the last leg so the whole wake shares
        // one texture mapping. Only the tip's travel becomes history.
        if(!path.empty()) {
            total-=path.back().length;
            path.pop_back();
            if(origin==jetOrigin && tip!=last) reset(); // turn in place
        }
        jetOrigin=origin;
        expire(frame);
        move(tip,frame);
        if(path.empty()) extension=0;
        else if(path.back().frame==frame) extension=std::min(total,double(style.length-length));
        path.push_back({tip,nozzle,double(length),frame});
        total+=length;
    }
    void draw(Tracers::Canvas& canvas,unsigned frame) const {
        if(!style.jetLength || path.empty()) return Path::draw(canvas,frame);
        // Shorten the visible part without editing the recorded bends.
        double length=style.jetLength;
        if(path.size()>1) {
            const unsigned idle=frame-path[path.size()-2].frame;
            length+=extension*std::max(0.,1.-double(idle)/style.duration);
        }
        Path::draw(canvas,frame,std::min(total,length));
    }
};
struct Emitter {
    ObjectTypeClass* type;
    bool projectile;
    bool newLaunch=false;
    std::vector<Track> tracks;
};
std::unordered_map<ObjectClass*,Emitter> emitters,passiveEmitters;
std::unordered_set<ObjectClass*> pending;
std::vector<Track> fading;
void attach(ObjectClass* object,ObjectTypeClass* type,std::span<const Slot> slots,bool projectile,HouseClass* owner) {
    Emitter e{type,projectile,projectile};
    e.tracks.reserve(slots.size());
    for(const auto& slot:slots) {
        auto& track=e.tracks.emplace_back(slot);
        if(projectile) track.style.jetLength=0;
        if(owner && slot.style.house) track.style.color=owner->Color;
    }
    emitters.insert_or_assign(object,std::move(e));
}
void registerUnit(TechnoClass* unit) {
    auto type=unit->GetTechnoType();
    auto it=units.find(type);
    if(it==units.end()) emitters.erase(unit);
    else attach(unit,type,it->second,false,unit->Owner);
}
void sampleUnit(TechnoClass* unit,TechnoTypeClass* type,Track& slot,CoordStruct pos,unsigned frame) {
    if(slot.flh==CoordStruct::Empty && !slot.turret && !slot.style.jetLength) {
        slot.expire(frame);
        slot.move(pos,frame);
        return;
    }
    const auto origin=pos;
    const bool turret=slot.turret && type->Turret;
    const double body=unit->PrimaryFacing.Current().GetRadian<256>();
    const double angle=turret?unit->TurretFacing().GetRadian<256>():body;
    const int pivot=turret?type->TurretOffset:0;
    const double k=VisualScale::percent(unit->UniqueID)/100.0;
    pos.X+=int(std::lround(k*(pivot*std::cos(body)+slot.flh.X*std::cos(angle)-slot.flh.Y*std::sin(angle))));
    pos.Y-=int(std::lround(k*(pivot*std::sin(body)+slot.flh.X*std::sin(angle)+slot.flh.Y*std::cos(angle))));
    pos.Z+=int(std::lround(k*slot.flh.Z));
    if(slot.style.jetLength) slot.jet(origin,pos,angle,frame);
    else {slot.expire(frame);slot.move(pos,frame);}
}
bool visible(ObjectClass* obj,TechnoClass* unit) {
    if(!obj->IsAlive || obj->InLimbo || !obj->IsOnMap) return false;
    if(unit && unit->Disguised && HouseClass::CurrentPlayer && unit->Owner!=HouseClass::CurrentPlayer &&
       !unit->IsClearlyVisibleTo(HouseClass::CurrentPlayer)) return false;
    if(unit && (unit->Health<=0 || unit->Transporter || unit->Absorbed ||
       unit->CloakState!=CloakState::Uncloaked || unit->InWhichLayer()==Layer::Underground ||
       unit->VisualCharacter(false,nullptr)==VisualType::Hidden)) return false;
    auto cell=MapClass::Instance.TryGetCellAt(obj->Location);
    return cell && !cell->IsShrouded() && !cell->IsFogged();
}
}
bool resolveStyle(const std::string& id,Tracers::Style& out) {
    if(id.empty() || id.find(',')!=std::string::npos) return false;
    auto style=lookup(id);
    if(!style) return false;
    out=*style;
    return true;
}
void bind(TechnoTypeClass* type) {
    if(!type || type->WhatAmI()==AbstractType::BuildingType || type->Invisible) return;
    auto section=sectionFor(type);
    if(!section) return;
    for(int i=0;i<8;++i) {
        auto key="MotionTrail"+std::to_string(i)+".";
        auto id=value(section,key+"Type");
        if(id.empty()) break;
        auto style=lookup(id);
        if(!style) {invalid(section,key+"Type="+id);continue;}
        Slot slot{*style};
        if(!parseOffset(value(section,key+"FLH"),slot.flh)) {invalid(section,key+"FLH");continue;}
        if(!boolean(value(section,key+"IsOnTurret"),slot.turret)) {invalid(section,key+"IsOnTurret");continue;}
        units[type].push_back(slot);
    }
}
// Each registered passive owns stable slots until the rules are reset.
// Maintain these tracks independently of the type's permanent art emitters.
void maintain(TechnoClass* unit,const Slots& slots) {
    auto type=unit->GetTechnoType();
    if(!type || type->Invisible || type->WhatAmI()==AbstractType::BuildingType) return;
    auto& e=passiveEmitters.try_emplace(unit,type,false).first->second;
    if(e.type!=type) {e.type=type;e.tracks.clear();}
    for(const auto& slot:slots) {
        auto it=std::find_if(e.tracks.begin(),e.tracks.end(),[&](const Track& t){return t.source==&slot;});
        auto& track=it==e.tracks.end()?e.tracks.emplace_back(slot):*it;
        track.source=&slot;
        track.seen=true;
        if(slot.style.house) track.style.color=unit->Owner?unit->Owner->Color:slot.style.color;
    }
}
static void fade(Track& t) {
    if(t.path.empty() || fading.size()>=1024) return;
    t.source=nullptr;
    fading.push_back(std::move(t));
}
void finishPassives() {
    for(auto it=passiveEmitters.begin();it!=passiveEmitters.end();) {
        auto unit=static_cast<TechnoClass*>(it->first);
        auto& tracks=it->second.tracks;
        std::erase_if(tracks,[unit](Track& t) {
            if(t.seen || unit->TemporalTargetingMe) {t.seen=false;return false;}
            if(visible(unit,unit)) fade(t);
            return true;
        });
        if(tracks.empty()) it=passiveEmitters.erase(it);
        else ++it;
    }
}
void clear() {
    emitters.clear();passiveEmitters.clear();pending.clear();fading.clear();rebuild=false;
    units.clear();bullets.clear();styles.clear();
    Tracers::clearTextures();
}
void readRules() {
    clear();
    for(auto type:TechnoTypeClass::Array) bind(type);
    for(auto type:BulletTypeClass::Array) bindBullet(type);
    rebuild=!units.empty() || !bullets.empty();
}
void refresh(TechnoClass* unit) {
    // Constructor notifications precede the concrete unit's type assignment.
    if(!units.empty() && !rebuild) pending.insert(unit);
}
void launch(BulletClass* bullet) {
    if(bullets.empty() || rebuild) return;
    auto it=bullets.find(bullet->Type);
    if(it!=bullets.end()) attach(bullet,bullet->Type,{&it->second,1},true,bullet->Owner?bullet->Owner->Owner:nullptr);
}
void forget(ObjectClass* object) {
    if(!pending.empty()) pending.erase(object);
    for(auto table:{&emitters,&passiveEmitters}) {
        if(table->empty()) continue;
        auto it=table->find(object);
        if(it==table->end()) continue;
        for(auto& track:it->second.tracks) fade(track);
        table->erase(it);
    }
}
// A fast projectile may impact before the first end-of-frame sample.
static void seedLaunch(Emitter& e,BulletClass* bullet,unsigned frame) {
    e.newLaunch=false;
    auto from=bullet->SourceCoords;
    if(from==CoordStruct::Empty) return;
    auto cell=MapClass::Instance.TryGetCellAt(from);
    if(cell && !cell->IsShrouded() && !cell->IsFogged())
        for(auto& t:e.tracks) t.move(from,frame);
}
void impact(BulletClass* bullet,const CoordStruct& at) {
    if(bullets.empty()) return;
    auto it=emitters.find(bullet);
    if(it==emitters.end()) return;
    if(it->second.newLaunch) seedLaunch(it->second,bullet,Unsorted::CurrentFrame);
    for(auto& track:it->second.tracks) track.move(at,Unsorted::CurrentFrame);
    forget(bullet);
}
void tick(unsigned frame) {
    if(!rebuild && pending.empty() && emitters.empty() && passiveEmitters.empty() && fading.empty()) return;
    if(rebuild) {
        rebuild=false;
        if(!units.empty()) for(auto unit:TechnoClass::Array) if(unit) registerUnit(unit);
        if(!bullets.empty()) for(auto bullet:BulletClass::Array) if(bullet) {
            launch(bullet);
            if(auto it=emitters.find(bullet);it!=emitters.end()) it->second.newLaunch=false;
        }
    }
    for(auto unit:pending) registerUnit(static_cast<TechnoClass*>(unit));
    pending.clear();
    std::erase_if(fading,[frame](Track& t){t.expire(frame);return t.path.empty();});
    for(auto table:{&emitters,&passiveEmitters}) for(auto& [object,e]:*table) {
        auto unit=e.projectile?nullptr:static_cast<TechnoClass*>(object);
        if(unit && e.type!=unit->GetTechnoType()) {
            if(table==&emitters) pending.insert(unit);
            for(auto& t:e.tracks) t.reset();
            continue;
        }
        if(e.newLaunch) seedLaunch(e,static_cast<BulletClass*>(object),frame);
        if(!visible(object,unit)) {
            for(auto& t:e.tracks) t.reset();
            continue;
        }
        auto pos=object->Location;
        if(unit) {
            auto motion=ForceMove::motions.find(unit->UniqueID);
            if(motion!=ForceMove::motions.end()) pos.Z+=motion->second.lift();
        }
        for(auto& t:e.tracks) {
            if(unit) sampleUnit(unit,static_cast<TechnoTypeClass*>(e.type),t,pos,frame);
            else {t.expire(frame);t.move(pos,frame);}
        }
    }
}
void draw(Surface* surface,RectangleStruct viewport,unsigned frame) {
    if(emitters.empty() && passiveEmitters.empty() && fading.empty()) return;
    Tracers::Canvas canvas(surface,viewport);
    for(const auto& track:fading) track.draw(canvas,frame);
    for(auto table:{&emitters,&passiveEmitters}) for(const auto& [object,e]:*table)
        for(const auto& track:e.tracks) track.draw(canvas,frame);
}
}
