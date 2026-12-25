#pragma once
#include <Audio.h>
#include <VocClass.h>
#include <WeaponTypeClass.h>
#include <TechnoClass.h>
#include <CCINIClass.h>
#include <Unsorted.h>
#include <map>
#include <mutex>
#include <unordered_map>
#include <cstdint>
#include "../../src/TimeStasis.h"

namespace ArtSp::ReportAudio {
// YR 1.001: the event runs the sample sequence and delay timer, while the
// channel streams audio. The mixer may reassign a channel at any time.
namespace Native {
struct Link {
    Link* next;
    Link* prev;
    DWORD tag;
};
struct Event;
struct Channel {
    Link link;
    int kind;
    BYTE reserved[0xA4-0x10];
    DWORD flags;
    BYTE remaining[0xBC-0xA8];
    DWORD onStop;
    Event* owner;
    bool busy() const { return (flags&0x15)!=0; }
};
struct Event {
    Link all;
    Link bySound;
    DWORD flags;
    int state;
    int nextState;
    VocClass* sound;
    BYTE reserved[0xB0-0x28];
    Channel* output;
    BYTE remaining[0x278-0xB4];
    AudioController* controller;
    Channel* channel() const {
        return output && output->owner==this ? output : nullptr;
    }
};
static_assert(offsetof(Event,bySound)==0xC && offsetof(Event,flags)==0x18 && offsetof(Event,sound)==0x24);
static_assert(offsetof(Channel,flags)==0xA4 && offsetof(Channel,onStop)==0xBC && offsetof(Channel,owner)==0xC0);
static_assert(offsetof(Event,output)==0xB0 && offsetof(Event,controller)==0x278);
static_assert(offsetof(VocClass,unknown_8C)==0x8C);

// The sample callback can run on the audio thread. Zero means firing.
// Record the pause order locally, without changing shared VocClass settings.
// Never call the engine while holding this lock (the mixer has its own lock).
inline std::mutex controllerMutex;
enum class Role { Unmanaged, Report, Tail };
struct Track { Role role; uint64_t order=0; };
inline std::unordered_map<const AudioController*,Track> controllers;
inline uint64_t pauseOrder=0;
inline void setPaused(const AudioController& controller,bool paused) {
    const std::lock_guard lock(controllerMutex);
    controllers.at(&controller).order=paused ? ++pauseOrder : 0;
}
inline Role role(const Event* event) {
    if(!event->controller) return Role::Unmanaged;
    const std::lock_guard lock(controllerMutex);
    auto it=controllers.find(event->controller);
    return it!=controllers.end()?it->second.role:Role::Unmanaged;
}
struct Candidate {
    Event* event=nullptr;
    uint64_t order=0;
    void consider(Event* item) {
        if(!item || !item->controller || item->state==4 || (item->flags&1)) return;
        auto entry=controllers.find(item->controller);
        if(entry==controllers.end() || !entry->second.order || entry->first->Event!=item) return;
        if(!event || item->sound->Priority<event->sound->Priority ||
           (item->sound->Priority==event->sound->Priority && entry->second.order<order)) {
            event=item;
            order=entry->second.order;
        }
    }
};

// Only the entries already inserted into this pass's per-sound list may
// be unlinked by the native Limit branch. Other events may be pending.
inline Event* overLimit(VocClass* sound) {
    const std::lock_guard lock(controllerMutex);
    if(controllers.empty()) return nullptr;
    auto head=reinterpret_cast<Link*>(&sound->unknown_8C);
    Candidate best;
    for(auto link=head->next;link!=head;link=link->next)
        best.consider(CONTAINING_RECORD(link,Event,bySound));
    return best.event;
}

// The native allocator has already failed to find a free effects channel.
// Use its own channel list, never steal from music or an unrelated pause.
inline Channel* reclaimChannel(Channel* selected) {
    if(!selected->busy()) return nullptr;
    const std::lock_guard lock(controllerMutex);
    if(controllers.empty()) return nullptr;
    auto mixer=*reinterpret_cast<BYTE**>(0x87E29C);
    if(!mixer) return nullptr;
    auto head=reinterpret_cast<Link*>(mixer+0xF8);
    Candidate best;
    for(auto link=head->next;link!=head;link=link->next) {
        auto ch=CONTAINING_RECORD(link,Channel,link);
        // Only the game's event-stop callback expects an Event as user data.
        if(ch->kind==selected->kind && ch->busy() && ch->onStop==0x4059F0 &&
           ch->owner && ch->owner->output==ch)
            best.consider(ch->owner);
    }
    return best.event ? best.event->output : nullptr;
}

inline void pause(Event* event) {
    reinterpret_cast<void(__thiscall*)(Event*)>(0x4053E0)(event);
    if(auto ch=event->channel())
        reinterpret_cast<void(__thiscall*)(Channel*)>(0x402600)(ch);
}
inline void resume(Event* event) {
    reinterpret_cast<void(__thiscall*)(Event*)>(0x405430)(event);
    if(auto ch=event->channel())
        reinterpret_cast<void(__thiscall*)(Channel*)>(0x402650)(ch);
}
}

struct Playback {
    // PlayAt keeps a back-reference to this controller. Never move it.
    AudioController controller;
    explicit Playback(Native::Role role) {
        const std::lock_guard lock(Native::controllerMutex);
        Native::controllers.emplace(&controller,Native::Track{role});
    }
    ~Playback() {
        const std::lock_guard lock(Native::controllerMutex);
        Native::controllers.erase(&controller);
    }
    Playback(const Playback&)=delete;
    Playback& operator=(const Playback&)=delete;
    Native::Event* event() {
        return static_cast<Native::Event*>(controller.GetEvent());
    }
};

// One tail per firer. Expiring the main voice must not truncate its tail.
inline std::map<TechnoClass*,Playback> tails;
using AudienceCheck=bool(*)(int,HouseClass*);
inline AudienceCheck allowed=nullptr;
inline bool present(TechnoClass* unit) {
    return unit->IsAlive && unit->Health>0 && !unit->InLimbo && !unit->IsSinking && !unit->IsCrashing;
}

struct Voice : Playback {
    Voice():Playback(Native::Role::Report) {}
    int sound=-1,stopSound=-1,frame=0,delay=0;
    unsigned stoppedFrame=0,timeout=0;
    bool paused=false,lostTarget=false;
    AbstractClass* target=nullptr;

    bool expired() const {
        return paused && timeout && static_cast<unsigned>(Unsorted::CurrentFrame)-stoppedFrame>=timeout;
    }
    // Silent pauses are used for weapon/stage switches and teardown.
    void pause(TechnoClass* firer=nullptr) {
        if(paused) return;
        bool playTail=false;
        if(auto e=event()) {
            // A queued, pre-delayed or evicted report never started sounding.
            if(firer && stopSound>=0 && e->state==3 && !(e->flags&1)) {
                auto channel=e->channel();
                playTail=channel && (channel->flags&1) && present(firer) &&
                    allowed(stopSound,firer->Owner) && allowed(sound,firer->Owner);
            }
            Native::pause(e);
            Native::setPaused(controller,true);
        }
        target=nullptr;
        stoppedFrame=Unsorted::CurrentFrame;
        paused=true;
        if(playTail) {
            auto& tail=tails.try_emplace(firer,Native::Role::Tail).first->second;
            VocClass::PlayAt(stopSound,firer->GetCoords(),&tail.controller);
        }
    }
};
struct Rule { unsigned timeout; int stopSound; };
inline std::unordered_map<WeaponTypeClass*,Rule> rules;
inline std::map<TechnoClass*,std::map<WeaponTypeClass*,Voice>> voices;

inline void bindRules(WeaponTypeClass* gun,CCINIClass* ini) {
    if(!ini->ReadBool(gun->ID,"Report.Resume",false)) {
        rules.erase(gun);
        return;
    }
    char name[128]{};
    ini->ReadString(gun->ID,"Report.StopSound","",name,sizeof(name));
    const int index=*name && VocClass::Array.Count ? VocClass::FindIndex(name) : -1;
    rules[gun]={static_cast<unsigned>(std::max(0,ini->ReadInteger(gun->ID,"Report.ResumeTimeout",0))),index};
}
inline void reset() {
    tails.clear();
    voices.clear();
    rules.clear();
}
inline void readRules(AudienceCheck check) {
    reset();
    allowed=check;
    if(auto ini=CCINIClass::INI_Rules)
        for(auto gun:WeaponTypeClass::Array) bindRules(gun,ini);
}
inline void switchWeapon(TechnoClass* unit,WeaponTypeClass* keep=nullptr) {
    if(auto it=voices.find(unit);it!=voices.end())
        for(auto& [gun,v]:it->second) if(gun!=keep) v.pause();
}
inline void stop(TechnoClass* unit) {
    if(auto it=voices.find(unit);it!=voices.end())
        for(auto& [_,v]:it->second) v.pause(unit);
}
inline void transformed(TechnoClass* previous,TechnoClass* current) {
    if(auto it=voices.find(previous);it!=voices.end()) {
        for(auto& [_,v]:it->second) v.pause(current);
        voices.erase(it);
    }
}
inline void forget(TechnoClass* unit) {
    tails.erase(unit);
    voices.erase(unit);
    // Defer target loss to the next simulation tick. Destruction during a
    // scenario reset or load must not enqueue any sounds.
    for(auto& [_,guns]:voices)
        for(auto& [gun,v]:guns)
            if(v.target==unit) {v.target=nullptr;v.lostTarget=true;}
}
inline bool keepPaused(Native::Channel* channel) {
    for(auto& [_,guns]:voices)
        for(auto& [gun,v]:guns)
            if(v.paused)
                if(auto e=v.event();e && e->channel()==channel) return true;
    return false;
}
inline bool shot(TechnoClass* unit,WeaponTypeClass* gun,int sound,const CoordStruct& at) {
    if(!tails.empty()) tails.erase(unit);
    auto rule=rules.find(gun);
    if(rule==rules.end() || sound<0) {switchWeapon(unit);return false;}
    if(!allowed(sound,unit->Owner)) {switchWeapon(unit);return true;}
    auto& guns=voices[unit];
    for(auto& [other,v]:guns) if(other!=gun) v.pause();
    auto& v=guns[gun];
    v.timeout=rule->second.timeout;
    v.stopSound=rule->second.stopSound;
    v.lostTarget=false;
    if(v.expired() || (v.sound>=0 && v.sound!=sound)) v.controller.Stop();
    v.sound=sound;
    if(v.paused) {
        Native::setPaused(v.controller,false);
        if(auto e=v.event()) Native::resume(e);
    }
    v.paused=false;
    v.frame=Unsorted::CurrentFrame;
    v.target=unit->Target;
    v.delay=std::max(0,unit->RearmTimer.GetTimeLeft());
    // A live controller makes PlayAt update the existing event in place.
    VocClass::PlayAt(sound,at,&v.controller);
    return true;
}
inline void committed(TechnoClass* unit) {
    // Also covers weapons without a Report entry.
    if(!tails.empty()) tails.erase(unit);
    if(auto it=voices.find(unit);it!=voices.end())
        for(auto& [_,v]:it->second)
            if(!v.paused && v.frame==Unsorted::CurrentFrame)
                v.delay=std::max(0,unit->RearmTimer.GetTimeLeft());
}
inline void tick() {
    for(auto it=tails.begin();it!=tails.end();) {
        if(!present(it->first) || !it->second.event()) it=tails.erase(it);
        else ++it;
    }
    for(auto it=voices.begin();it!=voices.end();) {
        auto unit=it->first;
        auto& guns=it->second;
        for(auto g=guns.begin();g!=guns.end();) {
            auto& v=g->second;
            if(v.expired() || !v.event() || !present(unit) || !allowed(v.sound,unit->Owner)) {
                g=guns.erase(g);
                continue;
            }
            if(!v.paused) {
                const auto elapsed=static_cast<unsigned>(Unsorted::CurrentFrame)-v.frame;
                if(elapsed>static_cast<unsigned>(v.delay)+3 || unit->Deactivated ||
                   unit->IsUnderEMP() || TimeStasis::frozen(unit->UniqueID) || v.lostTarget || (v.target && !unit->Target)) {
                    v.pause(unit);
                } else {
                    if(v.target) v.target=unit->Target;
                    VocClass::PlayAt(v.sound,unit->GetCoords(),&v.controller);
                }
            }
            ++g;
        }
        if(guns.empty()) it=voices.erase(it);
        else ++it;
    }
}
} // namespace ArtSp::ReportAudio
