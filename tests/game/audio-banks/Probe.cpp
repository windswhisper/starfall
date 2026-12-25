#include "../../../src/Starfall.cpp"
#include <dsound.h>
namespace {
int sound=-1,voice=-1,globals=0,spatial=0,speech=0,positions=0,world=0;
void check(bool ok,const char* label) {
    std::ofstream("audio-banks.log",std::ios::app)<<(ok?"PASS ":"FAIL ")<<label<<'\n';
    if(!ok) TerminateProcess(GetCurrentProcess(),2);
}
}
// Edit only the isolated game's merged INIs before their native loading loops.
DEFINE_HOOK(0x7512AA,SF_TestSoundIni,5) {
    R->EDI<CCINIClass*>()->WriteString("TeslaCoilAttack","Sounds","sfreport");
    R->EDI<CCINIClass*>()->WriteString("TeslaCoilSuper","Sounds","sfreport");
    R->EDI<CCINIClass*>()->WriteString("TeslaCoilAttack","FShift","35 35");
    R->EDI<CCINIClass*>()->WriteString("HornetTakeoff","Audience","Allies");return 0;
}
DEFINE_HOOK(0x752DB0,SF_TestVoiceIni,6) {
    auto voiceEntry=R->ECX<VoxClass*>();
    if(voiceEntry && !_stricmp(voiceEntry->Name,"EVA_InsufficientFunds"))
        R->Stack<CCINIClass*>(4)->WriteString(voiceEntry->Name,"Audience","Self");
    return 0;
}
DEFINE_HOOK(0x750926,SF_TestSoundGlobalGate,6) {
    if(sound>=0 && R->ECX<int>()==sound) ++globals;
    return 0;
}
DEFINE_HOOK(0x7509E0,SF_TestSoundAtGate,5) {
    if(sound>=0 && R->ECX<int>()==sound) ++spatial;
    return 0;
}
DEFINE_HOOK(0x750E33,SF_TestWaypointGate,6) {
    if(sound>=0 && R->EBP<int>()==sound) ++positions;
    return 0;
}
DEFINE_HOOK(0x7509F2,SF_TestSpatialGate,5) {
    if(sound>=0 && R->ECX<int>()==sound) ++world;
    return 0;
}
DEFINE_HOOK(0x75248B,SF_TestVoiceGate,6) {
    if(voice>=0 && R->ECX<int>()==voice) ++speech;
    return R->EAX()?0x752491:0x75257F;
}
DEFINE_HOOK(0x55B4EB,SF_TestAudioBanks,5) {
    if(GetFileAttributesA("Starfall.test")==INVALID_FILE_ATTRIBUTES || Unsorted::CurrentFrame!=30) return 0;
    Research::ensureReady();
    HouseClass* local=HouseClass::CurrentPlayer;
    auto other=HouseClass::FindByPlayerAt(HouseClass::PlayerAtB);
    sound=VocClass::FindIndex("HornetTakeoff");voice=VoxClass::FindIndex("EVA_InsufficientFunds");
    check(local && other && sound>=0 && voice>=0,"fixture");
    check(AudioRules::lookup(AudioRules::sounds,sound)==AudioAudience::Allies,"soundmd audience");
    check(AudioRules::lookup(AudioRules::voices,voice)==AudioAudience::Self,"evamd audience");
    auto& skill=skills.at("audiodefaults");
    const auto location=MapClass::Instance.GetCellAt(CellStruct{65,75})->GetCoords();
    check(skill.actions.front().audience==AudioAudience::Inherit,"default inherits");
    playTriggerAudio(skill,other,location);
    check(!spatial && !speech,"enemy filtered");
    auto saved=other->Allies;other->Allies.Add(local);
    playTriggerAudio(skill,other,location);
    check(spatial==1 && !speech,"allied sound only");
    other->Allies=saved;
    playTriggerAudio(skill,local,location);
    check(spatial==2 && speech==1,"owner hears both");
    playEVA("EVA_InsufficientFunds",other,AudioAudience::All);
    playActionSound("HornetTakeoff",location,other,AudioAudience::All);
    check(spatial==3 && speech==2,"explicit all overrides");
    TActionClass a;
    CellStruct cell{65,75};
    auto exercise=[&](HouseClass* house) {
        a.Value=sound;a.ActionKind=TriggerAction::PlaySoundEffect;
        a.PlayAudio(house,nullptr,nullptr,cell);a.Execute(house,nullptr,nullptr,cell);
        a.Waypoint=0;a.ActionKind=TriggerAction::PlaySoundEffectAtWaypoint;
        a.PlayAudioAtSpecificWP(house,nullptr,nullptr,cell);a.Execute(house,nullptr,nullptr,cell);
        a.Value=voice;a.ActionKind=TriggerAction::PlaySpeech;
        a.PlayEVA(house,nullptr,nullptr,cell);a.Execute(house,nullptr,nullptr,cell);
    };
    globals=speech=positions=0;
    exercise(other);
    check(!globals && !speech && !positions,"native enemy filtered");
    exercise(local);
    std::ofstream("audio-banks.log",std::ios::app)<<"global "<<globals<<" voice "<<speech<<" waypoint "<<positions<<'\n';
    check(globals==2 && speech==2,"native owner hears both");
    check(positions==2,"native waypoint");
    const auto old=RulesClass::Instance->CloakSound;
    const bool enabled=VocClass::VoicesEnabled;
    VocClass::VoicesEnabled=true;RulesClass::Instance->CloakSound=sound;
    auto cloak=[&](HouseClass* house,short x) {
        auto unit=static_cast<UnitClass*>(UnitTypeClass::Find("MTNK")->CreateObject(house));
        check(unit && unit->Unlimbo(MapClass::Instance.GetCellAt(CellStruct{x,75})->GetCoords(),DirType::North),"unit");
        unit->Cloak(false);
    };
    world=0;cloak(other,65);
    check(!world,"enemy positional sound filtered");
    cloak(local,68);
    check(world==1,"owner positional sound");
    RulesClass::Instance->CloakSound=old;VocClass::VoicesEnabled=enabled;
    VocClass::PlayGlobal(sound,0x2000,1.0f);VoxClass::PlayIndex(voice);
    check(globals==3 && speech==3,"unknown caller unchanged");
    auto tank=[](short x,HouseClass* owner) {
        auto unit=static_cast<UnitClass*>(UnitTypeClass::Find("MTNK")->CreateObject(owner));
        check(unit && unit->Unlimbo(MapClass::Instance.GetCellAt(CellStruct{x,79})->GetCoords(),DirType::North),"place tank");
        return unit;
    };
    auto one=tank(65,local),two=tank(66,local),enemy=tank(69,other);
    auto focus=one->GetCoords();
    TacticalClass::Instance->SetTacticalPosition(&focus);
    auto gun=one->GetWeapon(0)->WeaponType;
    auto fire=[&](TechnoClass* unit) {
        unit->SetTarget(enemy);unit->RearmTimer.Stop();
        auto dir=unit->GetTargetDirection(enemy);
        unit->PrimaryFacing.SetCurrent(dir);unit->SecondaryFacing.SetCurrent(dir);
        unit->Fire(enemy,0);
    };
    fire(one);
    check(!ReportAudio::voices.contains(one),"ordinary report unchanged");
    auto ini=CCINIClass::INI_Rules;
    ini->WriteString(gun->ID,"Report.Resume","yes");
    ReportAudio::bindRules(gun,ini);
    // Service the native event queue after a shot. PlayAt itself only queues it.
    auto pump=[] { reinterpret_cast<void(__cdecl*)()>(0x4041D0)(); };
    auto report=[&](TechnoClass* unit)->ReportAudio::Voice& {
        check(ReportAudio::voices.contains(unit) && ReportAudio::voices.at(unit).contains(gun),
            "report tracked");
        return ReportAudio::voices.at(unit).at(gun);
    };
    auto buffer=[&](ReportAudio::Voice& v) {
        auto e=v.event();
        auto c=e?e->channel():nullptr;
        check(c!=nullptr,"event still owns its native channel");
        auto stream=*reinterpret_cast<BYTE**>(reinterpret_cast<BYTE*>(c)+0x158);
        auto b=stream?*reinterpret_cast<IDirectSoundBuffer**>(stream+0x64):nullptr;
        check(b!=nullptr,"native output buffer");
        return b;
    };
    fire(one);
    auto& bankVoice=report(one);
    check(bankVoice.event()!=nullptr,"native bank report");
    pump();
    check(bankVoice.event() && bankVoice.event()->channel(),"bank channel assigned");
    ReportAudio::forget(one);
    check(!ReportAudio::voices.contains(one),"unit cleanup");
    auto external=VocClass::FindIndex("TeslaCoilAttack");
    auto fx=external<0?nullptr:*reinterpret_cast<VocClass**>(VocClass::Array[external]);
    check(fx && fx->NumSamples==1 && fx->MinFDelta==35 && fx->MaxFDelta==35,"custom WAV with FShift");
    gun->Report.Count=1;
    gun->Report[0]=external;
    pump();
    fire(one);fire(two);pump();
    auto& aVoice=report(one);
    auto& bVoice=report(two);
    auto first=buffer(aVoice),second=buffer(bVoice);
    check(first!=second && aVoice.event()!=bVoice.event(),"independent native voices");
    DWORD status=0,hz=0,cursor=0;
    check(SUCCEEDED(first->GetStatus(&status)) && (status&DSBSTATUS_PLAYING),"playing");
    check(SUCCEEDED(first->GetFrequency(&hz)) && hz==64800,"engine applies FShift");
    const auto stamp=aVoice.controller.Stamp;
    Sleep(120);
    fire(one);
    check(aVoice.controller.Stamp==stamp && buffer(aVoice)==first,"same volley keeps controller");
    ReportAudio::stop(one);
    check(aVoice.paused && SUCCEEDED(first->GetStatus(&status)) && !(status&DSBSTATUS_PLAYING),"pause one");
    check(SUCCEEDED(second->GetStatus(&status)) && (status&DSBSTATUS_PLAYING),"other firer unaffected");
    DWORD pos=0;
    check(SUCCEEDED(first->GetCurrentPosition(&pos,nullptr)) && pos>0,"nonzero cursor");
    reinterpret_cast<void(__cdecl*)()>(0x406EA0)();
    reinterpret_cast<void(__cdecl*)()>(0x406EC0)();
    check(SUCCEEDED(first->GetStatus(&status)) && !(status&DSBSTATUS_PLAYING) &&
        SUCCEEDED(second->GetStatus(&status)) && (status&DSBSTATUS_PLAYING),"global resume respects stopped gun");
    Sleep(70);
    check(SUCCEEDED(first->GetCurrentPosition(&cursor,nullptr)) && cursor==pos,"paused cursor stationary");
    aVoice.stoppedFrame-=900;
    fire(one);
    check(!aVoice.paused && aVoice.controller.Stamp==stamp &&
        SUCCEEDED(first->GetStatus(&status)) && (status&DSBSTATUS_PLAYING) &&
        SUCCEEDED(first->GetCurrentPosition(&cursor,nullptr)) && cursor>=pos && cursor-pos<12000,"resume saved position");
    check(aVoice.delay==one->RearmTimer.GetTimeLeft() && aVoice.delay>0,"actual reload");
    aVoice.frame-=aVoice.delay+3;
    ReportAudio::tick();
    check(!aVoice.paused,"reload grace");
    --aVoice.frame;
    two->SetTarget(nullptr);
    ReportAudio::tick();
    check(aVoice.paused && bVoice.paused,"automatic pause and lost target");
    ReportAudio::forget(two);
    ini->WriteString(gun->ID,"Report.ResumeTimeout","30");
    ReportAudio::bindRules(gun,ini);
    aVoice.stoppedFrame=Unsorted::CurrentFrame-29;
    fire(one);
    check(aVoice.controller.Stamp==stamp && !aVoice.paused,"resume before timeout");
    ReportAudio::stop(one);
    fx->MinFDelta=fx->MaxFDelta=-20;
    aVoice.stoppedFrame-=30;
    fire(one);pump();
    check(aVoice.controller.Stamp!=stamp && SUCCEEDED(buffer(aVoice)->GetFrequency(&hz)) &&
        hz==38400,"fresh native event at timeout with new pitch");
    ReportAudio::stop(one);
    aVoice.stoppedFrame-=30;
    ReportAudio::tick();
    check(!ReportAudio::voices.contains(one),"timeout frees channel even without another shot");
    pump();
    fx->Limit=1;
    AudioController ordinary;
    VocClass::PlayAt(external,focus,&ordinary);
    pump();
    check(ordinary.GetEvent() && ReportAudio::Native::role(
        static_cast<ReportAudio::Native::Event*>(ordinary.GetEvent()))==ReportAudio::Native::Role::Unmanaged,"ordinary sound not tagged as report");
    fire(one);pump();
    check(bool(ordinary.GetEvent())!=bool(report(one).event()),"shared native Limit");
    ReportAudio::forget(one);
    ordinary.Stop();
    pump();
    fire(one);pump();
    auto& held=report(one);
    const auto oldStamp=held.controller.Stamp;
    check(held.event() && held.event()->channel(),"held report assigned");
    ReportAudio::stop(one);
    VocClass::PlayAt(external,focus,&ordinary);pump();
    check(ordinary.GetEvent() && !held.event(),"same sound Limit recycles paused report");
    ordinary.Stop();pump();
    fire(one);pump();
    check(held.event() && held.controller.Stamp!=oldStamp,"reclaimed report starts fresh");
    ReportAudio::forget(one);pump();

    auto alt=VocClass::FindIndex("TeslaCoilSuper");
    auto altFx=alt<0?nullptr:*reinterpret_cast<VocClass**>(VocClass::Array[alt]);
    check(altFx && altFx->NumSamples==1,"alternate sample");
    fx->Limit=altFx->Limit=0;
    fx->Control=altFx->Control=SoundControl::Loop;
    fx->Loop=altFx->Loop=0;
    fx->Priority=SoundPriority::High;
    altFx->Priority=SoundPriority::Low;
    // Clear unrelated sounds from the fixture before filling the effects channels.
    reinterpret_cast<void(__cdecl*)()>(0x406E80)();pump();
    for(bool different:{false,true}) {
        fire(one);
        gun->Report[0]=different?alt:external;
        fire(two);pump();
        gun->Report[0]=external;
        auto& older=report(one);
        auto& newer=report(two);
        check(older.event() && older.event()->channel() && newer.event() && newer.event()->channel(),
            "two reports assigned");
        auto kind=older.event()->channel()->kind;
        ReportAudio::stop(one);
        ReportAudio::stop(two);
        auto freeChannels=[kind] {
            using namespace ReportAudio::Native;
            auto head=reinterpret_cast<Link*>(*reinterpret_cast<BYTE**>(0x87E29C)+0xF8);
            int available=0;
            for(auto it=head->next;it!=head;it=it->next) {
                auto ch=CONTAINING_RECORD(it,Channel,link);
                if(ch->kind==kind && !ch->busy()) ++available;
            }
            return available;
        };
        AudioController fillers[16];
        int count=freeChannels();
        std::ofstream("audio-banks.log",std::ios::app)<<"free effects channels before fill "<<count<<'\n';
        check(count>0 && count<=16,"free effects channels");
        for(int i=0;i<count;++i) {
            VocClass::PlayAt(external,focus,&fillers[i]);pump();
        }
        check(!freeChannels() && older.event() && newer.event(),"free channels preserve pauses");
        VocClass::PlayAt(alt,focus,&ordinary);pump();
        check(ordinary.GetEvent() && bool(older.event())==different && bool(newer.event())!=different,
            different?"full mixer recycles lower priority first":"full mixer recycles oldest pause first");
        for(int i=0;i<count;++i) {
            check(fillers[i].GetEvent()!=nullptr,"playing effect retained");
            fillers[i].Stop();
        }
        ordinary.Stop();
        ReportAudio::forget(one);ReportAudio::forget(two);pump();
    }
    auto hasTail=[](TechnoClass* unit) {
        auto it=ReportAudio::tails.find(unit);
        return it!=ReportAudio::tails.end() && it->second.event() && it->second.event()->channel();
    };
    check(ReportAudio::tails.empty(),"missing stop sound stays silent");
    ini->WriteString(gun->ID,"Report.StopSound","TeslaCoilSuper");
    ReportAudio::bindRules(gun,ini);
    fire(one);pump();
    auto& main=report(one);
    auto mainStamp=main.controller.Stamp;
    check(main.stopSound==alt && main.event() && main.event()->channel(),"stop sound resolved");
    main.frame-=main.delay+3;
    ReportAudio::tick();
    check(!main.paused && ReportAudio::tails.empty(),"no tail during reload");
    --main.frame;
    ReportAudio::tick();pump();
    check(main.paused && hasTail(one) && ReportAudio::tails.at(one).event()->sound==altFx,
        "automatic stop plays configured tail");
    auto tailStamp=ReportAudio::tails.at(one).controller.Stamp;
    ReportAudio::stop(one);pump();
    check(ReportAudio::tails.at(one).controller.Stamp==tailStamp,"one tail per stop");
    fire(one);pump();
    check(ReportAudio::tails.empty() && !main.paused && main.controller.Stamp==mainStamp,
        "refire cuts tail and resumes main voice");
    one->SetTarget(nullptr);
    ReportAudio::tick();pump();
    check(hasTail(one),"lost target plays tail");
    main.stoppedFrame-=30;
    ReportAudio::tick();
    check(!ReportAudio::voices.contains(one) && hasTail(one),"timeout leaves tail playing");
    // The sample is configured with Control=loop. Only its tail instance must end.
    for(int i=0;i<80 && hasTail(one);++i) { Sleep(50);pump(); }
    ReportAudio::tick();
    check(!ReportAudio::tails.contains(one),"looping sound used as a tail ends once");
    fire(one);pump();
    ReportAudio::forget(one);pump();
    check(ReportAudio::tails.empty(),"destroyed firer silent");
    fire(one);pump();
    report(one).controller.Stop();pump();
    ReportAudio::stop(one);
    check(ReportAudio::tails.empty(),"lost voice silent");
    ReportAudio::forget(one);
    fire(one);pump();
    check(transformUnit(one,UnitTypeClass::Find("HTNK"),nullptr),"firing tank converts");
    pump();
    check(hasTail(one) && !ReportAudio::voices.contains(one),"conversion plays tail");
    ReportAudio::forget(one);pump();
    check(transformUnit(one,two->Type,nullptr),"tank type restored");
    fx->Limit=1;
    fx->Control=SoundControl::Predelay;
    fx->MinDelay=fx->MaxDelay=500;
    fire(one);pump();
    auto pending=report(one).event();
    check(pending && *reinterpret_cast<int*>(reinterpret_cast<BYTE*>(pending)+0x1C)==2,"native predelay");
    ReportAudio::stop(one);
    check(ReportAudio::tails.empty(),"predelay stop stays silent");
    ReportAudio::forget(one);
    check(ReportAudio::Native::controllers.empty(),"report controllers released");
    auto gat=static_cast<UnitClass*>(UnitTypeClass::Find("YTNK")->CreateObject(local));
    check(gat && gat->Unlimbo(MapClass::Instance.GetCellAt(CellStruct{66,80})->GetCoords(),DirType::North),"place gattling");
    gat->GattlingRateUp(1);
    check(!AudioRules::gattlingReportOnFire && gat->IsGattlingSoundPlaying,"default gattling report during spin-up");
    gat->GattlingRateDown(0);
    ini->WriteString("CombatDamage","Gattling.ReportOnFire","yes");
    TypeRecipes::bindGlobalRules();
    gat->GattlingRateUp(1);
    check(AudioRules::gattlingReportOnFire && gat->GattlingValue>0 && !gat->IsGattlingSoundPlaying,"silent spin-up preserves heat");
    fire(gat);
    gat->GattlingRateUp(1);
    check(gat->IsGattlingSoundPlaying,"committed shot opens gattling loop");
    gat->GattlingRateDown(0);
    gat->GattlingRateUp(1);
    check(!gat->IsGattlingSoundPlaying,"rate-down resets gattling report");
    CCINIClass overrides;
    overrides.WriteString("CombatDamage","Gattling.ReportOnFire","no");
    TypeRecipes::readMap(&overrides);
    TypeRecipes::bindGlobalRules();
    gat->GattlingRateUp(1);
    check(!AudioRules::gattlingReportOnFire && gat->IsGattlingSoundPlaying,"map restores native gattling report");
    auto shorter=UnitTypeClass::Find("TTNK");
    auto charge=[](TechnoClass* unit) {
        for(int i=0;i<4;++i) unit->GattlingRateUp(1024);
    };
    auto reset=[](TechnoClass* unit) {
        return !unit->CurrentGattlingStage && !unit->GattlingValue &&
            !unit->IsGattlingSoundPlaying && !unit->GattlingSoundController.GetEvent() &&
            !AudioRules::firingGattlings.contains(unit);
    };
    charge(gat);
    check(shorter && shorter->IsGattling && shorter->WeaponStages==2 &&
        gat->CurrentGattlingStage==2 && gat->IsGattlingSoundPlaying,"charged third stage");
    auto heat=gat->GattlingValue;
    check(!transformUnit(gat,gat->Type) && gat->CurrentGattlingStage==2 &&
        gat->GattlingValue==heat && gat->IsGattlingSoundPlaying,"rejected conversion keeps stage");
    AudioRules::firingGattlings.insert(gat);
    gat->RearmTimer.Start(17);
    auto target=gat->Target;
    check(transformUnit(gat,shorter) && reset(gat) && gat->RearmTimer.GetTimeLeft()==17 &&
        gat->Target==target,"shorter gattling conversion resets stage and preserves orders");
    charge(gat);
    check(gat->CurrentGattlingStage==1 && gat->IsGattlingSoundPlaying,"new gattling can spin up");
    check(transformUnit(gat,one->Type,nullptr) && reset(gat) &&
        transformUnit(gat,UnitTypeClass::Find("YTNK"),nullptr) && reset(gat),"ordinary round trip clears gattling heat");
    auto firstGun=gat->GetWeapon(0)->WeaponType;
    auto nextGun=gat->GetWeapon(2)->WeaponType;
    auto resume=[&](WeaponTypeClass* w,bool enabled) {
        ini->WriteString(w->ID,"Report.Resume",enabled?"yes":"no");
        ReportAudio::bindRules(w,ini);
    };
    ini->WriteString(firstGun->ID,"Report.StopSound","TeslaCoilSuper");
    ini->WriteString(nextGun->ID,"Report.StopSound","TeslaCoilSuper");
    resume(firstGun,true);
    resume(nextGun,true);
    gat->GattlingRateUp(1);
    check(!gat->IsGattlingSoundPlaying && !ReportAudio::voices.contains(gat),"resumable gattling waits for first shot");
    fire(gat);pump();
    check(ReportAudio::voices.contains(gat) && ReportAudio::voices.at(gat).contains(firstGun),
        "gattling shot enters resume path");
    auto& firstStage=ReportAudio::voices.at(gat).at(firstGun);
    auto firstStageBuffer=buffer(firstStage);
    auto firstStageStamp=firstStage.controller.Stamp;
    gat->GattlingRateUp(1);
    fire(gat);pump();
    check(!gat->IsGattlingSoundPlaying && !gat->GattlingSoundController.GetEvent() &&
        firstStage.controller.Stamp==firstStageStamp && buffer(firstStage)==firstStageBuffer,
        "continuous gattling fire has one voice");
    gat->GattlingRateDown(0);
    check(firstStage.paused && SUCCEEDED(firstStageBuffer->GetStatus(&status)) && !(status&DSBSTATUS_PLAYING),
        "gattling spin down pauses report");
    pump();
    check(hasTail(gat),"gattling spin down plays tail");
    gat->GattlingRateUp(1);
    fire(gat);pump();
    check(!firstStage.paused && firstStage.controller.Stamp==firstStageStamp &&
        SUCCEEDED(firstStageBuffer->GetStatus(&status)) && (status&DSBSTATUS_PLAYING),
        "gattling resumes previous event");
    gat->GattlingRateUp(1024);
    check(gat->CurrentGattlingStage==1 && !gat->IsGattlingSoundPlaying,"gattling stage change without native loop");
    check(!ReportAudio::tails.contains(gat),"gattling stage switch stays silent");
    gat->RearmTimer.Stop();gat->Fire(enemy,2);pump();
    check(firstStage.paused && ReportAudio::voices.at(gat).contains(nextGun) &&
        ReportAudio::voices.at(gat).at(nextGun).event(),"new stage uses its own report");
    gat->GattlingRateUp(1);
    check(gat->CurrentGattlingStage==2 && gat->IsGattlingSoundPlaying &&
        ReportAudio::voices.at(gat).at(nextGun).paused,"unconfigured stage returns to native audio");
    gat->GattlingRateDown(0);gat->GattlingRateDown(0);
    ReportAudio::forget(gat);
    resume(firstGun,false);
    resume(nextGun,false);
    auto airGun=gat->GetWeapon(1)->WeaponType;
    resume(airGun,true);
    auto air=static_cast<AircraftClass*>(AircraftTypeClass::Find("ORCA")->CreateObject(other));
    auto airPos=enemy->GetCoords();airPos.Z+=512;
    check(air && air->Unlimbo(airPos,DirType::North),"place airborne target");
    air->SetHeight(512);
    gat->SetTarget(air);gat->RearmTimer.Stop();
    auto airDir=gat->GetTargetDirection(air);
    gat->PrimaryFacing.SetCurrent(airDir);gat->SecondaryFacing.SetCurrent(airDir);
    gat->GattlingRateUp(1);
    check(gat->SelectWeapon(air)==1 && !gat->IsGattlingSoundPlaying,"air-only resume avoids ground loop");
    gat->Fire(air,1);pump();
    check(ReportAudio::voices.contains(gat) && ReportAudio::voices.at(gat).contains(airGun) &&
        ReportAudio::voices.at(gat).at(airGun).event(),"gattling air weapon uses resume");
    gat->GattlingRateDown(0);
    ReportAudio::forget(gat);
    resume(airGun,false);
    auto cannon=BuildingTypeClass::Find("YAGGUN");
    auto upgrade=BuildingTypeClass::Find("SFShortGattling");
    auto cannonCell=MapClass::Instance.GetCellAt(CellStruct{63,73});
    check(cannon && upgrade && BuildingSpawn::create(cannon,local,cannonCell->GetCoords(),0),"place gattling cannon");
    auto building=cannonCell->GetBuilding();
    check(building && building->Type==cannon,"gattling building placed");
    charge(building);
    check(building->CurrentGattlingStage==2 && transformUnit(building,upgrade) &&
        cannonCell->GetBuilding()==building && building->Type==upgrade && reset(building),"in-place cannon conversion resets stage");
    AudioRules::gattlingReportOnFire=true;
    auto cannonGun=building->GetWeapon(0)->WeaponType;
    resume(cannonGun,true);
    building->GattlingRateUp(1);
    fire(building);pump();
    building->GattlingRateUp(1);
    check(!building->IsGattlingSoundPlaying && ReportAudio::voices.contains(building) &&
        ReportAudio::voices.at(building).contains(cannonGun) && ReportAudio::voices.at(building).at(cannonGun).event(),
        "gattling cannon resumes with ReportOnFire enabled");
    TerminateProcess(GetCurrentProcess(),0);return 0;
}
