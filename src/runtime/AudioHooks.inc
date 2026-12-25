// Read the actual merged audio INIs, including MIX files and Ares includes.
DEFINE_HOOK(0x750440,SF_SoundAudience,6) {
    auto handle=R->ECX<VocClass**>();
    if(handle && *handle) {
        auto ini=R->Stack<CCINIClass*>(4);
        AudioRules::load(AudioRules::sounds,handle,(*handle)->Name,ini);
    }
    return 0;
}
DEFINE_HOOK(0x752DC0,SF_VoiceAudience,9) {
    auto voice=R->ECX<VoxClass*>();
    if(voice) AudioRules::load(AudioRules::voices,voice,voice->Name,R->EBP<CCINIClass*>());
    return 0;
}

// GattlingRateUp has finished updating heat and stage. Skip only the
// start of a new native loop, leaving the playing flag clear for retry.
DEFINE_HOOK(0x70DF8A,SF_GattlingReportOnFire,6) {
    auto unit=R->ESI<TechnoClass*>();
    if(!ReportAudio::rules.empty()) {
        // RateUp uses the ground weapon even against aircraft. Check the paired
        // slot during spin-up; FireAt below has the definitive weapon.
        auto gun=R->EBP<WeaponTypeClass*>();
        if(unit->Target && unit->Target->IsInAir()) {
            const int slot=unit->CurrentGattlingStage*2+1;
            if(slot>0 && slot<TechnoTypeClass::MaxWeapons)
                if(auto mount=unit->GetWeapon(slot);mount && mount->WeaponType) gun=mount->WeaponType;
        }
        const bool managed=ReportAudio::rules.contains(gun);
        if(!ReportAudio::voices.empty()) ReportAudio::switchWeapon(unit,managed?gun:nullptr);
        if(managed) return 0x70DFE9;
    }
    return AudioRules::gattlingReportOnFire &&
        !AudioRules::firingGattlings.contains(unit) ? 0x70DFE9 : 0;
}
// Native RateDown and unit audio teardown both end the current loop.
DEFINE_HOOK_AGAIN(0x6F6C70,SF_EndGattlingReport,6)
DEFINE_HOOK(0x70E006,SF_EndGattlingReport,6) {
    auto unit=R->ESI<TechnoClass*>();
    AudioRules::endGattling(unit);
    if(!ReportAudio::voices.empty()) {
        if(R->Origin()==0x70E006) ReportAudio::stop(unit);
        else ReportAudio::switchWeapon(unit);
    }
    return 0;
}

// FireAt normally skips Report entirely for IsGattling. Route only opted-in
// weapons through the normal sound selection, including the firer's report seed.
DEFINE_HOOK(0x6FF35D,SF_GattlingResumeReport,6) {
    if(ReportAudio::rules.empty() || !R->EAX<TechnoTypeClass*>()->IsGattling) return 0;
    auto unit=R->ESI<TechnoClass*>();
    if(!ReportAudio::rules.contains(R->EBX<WeaponTypeClass*>())) {
        ReportAudio::switchWeapon(unit);
        return 0;
    }
    // A previous slot may still own the native loop when the target changes.
    if(unit->IsGattlingSoundPlaying) {
        unit->GattlingSoundController.Stop();
        unit->IsGattlingSoundPlaying=false;
    }
    return 0x6FF367;
}

// Only identified game callers have a reliable house. Leave other callers
// (including Starfall's already filtered calls) untouched. The early returns
// use the native fastcall epilogues before any callee-saved register is pushed.
DEFINE_HOOK(0x7509E5,SF_OwnedSoundAt,5) {
    if(R->Stack<DWORD>(0)==0x6FF394 && !ReportAudio::rules.empty() && R->AL() &&
       ReportAudio::shot(R->ESI<TechnoClass*>(),R->EBX<WeaponTypeClass*>(),R->ECX<int>(),*R->EDX<CoordStruct*>())) {
        R->EAX(0);return 0x7509EF;
    }
    if(AudioRules::sounds.empty()) return 0;
    HouseClass* owner=nullptr;
    switch(R->Stack<DWORD>(0)) {
        case 0x42211F: case 0x424D30: case 0x42561D: { // animation start / loop
            auto anim=R->ESI<AnimClass*>();
            if(auto unit=abstract_cast<TechnoClass*>(anim->OwnerObject)) owner=unit->Owner;
            if(!owner) owner=anim->Owner;
            if(!owner) return 0;
            break;
        }
        case 0x4DAAE7: case 0x4DABA5: case 0x4DAC2B: case 0x4DAC79:
        case 0x4DACBC: case 0x4DAD5E: case 0x4DADA7: // Foot movement
        case 0x6FA00A: case 0x6FA0C1: case 0x6FA12F: // Techno update
        case 0x702190: case 0x702200: case 0x70FC6D: case 0x70FD62:
        case 0x739CBE: case 0x739EB8: // deploy and undeploy
        case 0x6FF394: case 0x70270E: case 0x703819: // report, destruction, cloak
            owner=R->ESI<TechnoClass*>()->Owner;break;
        case 0x703766: // Uncloak advances ESI to ObjectClass::Location.
            owner=reinterpret_cast<TechnoClass*>(R->ESI()-0x9C)->Owner;break;
        case 0x739A59: case 0x73A038: owner=R->EBP<TechnoClass*>()->Owner;break;
        case 0x44A85B: case 0x44A89E: case 0x44B9A8: owner=R->EBP<BuildingClass*>()->Owner;break;
        case 0x6CD17B: owner=R->EBX<SuperClass*>()->Owner;break;
        case 0x6CBCD4: owner=R->ESI<SuperClass*>()->Owner;break;
        default:return 0;
    }
    if(AudioRules::allowed(AudioRules::sounds,R->ECX<int>(),owner)) return 0;
    R->EAX(0);return 0x7509EF;
}
// Only replace the eviction candidate. The game owns both lists and
// performs the unlink, event cleanup and channel handoff itself.
DEFINE_HOOK(0x4042FB,SF_ReportSoundLimit,6) {
    if(auto event=ReportAudio::Native::overLimit(R->EDI<VocClass*>())) {
        R->ESI(event);
        return 0x404304;
    }
    return 0;
}
DEFINE_HOOK(0x405B73,SF_ReportChannelPressure,7) {
    if(auto channel=ReportAudio::Native::reclaimChannel(R->ESI<ReportAudio::Native::Channel*>())) {
        R->ESI(channel);
        return 0x405B8A;
    }
    return 0;
}
// At the end of the native sample sequence, bypass the finite Loop count
// for managed reports only. Still honor the engine's end/decay request.
DEFINE_HOOK(0x40484C,SF_ReportLoop,5) {
    auto event=R->ESI<ReportAudio::Native::Event*>();
    const auto role=ReportAudio::Native::role(event);
    if(role==ReportAudio::Native::Role::Tail) return 0x40487E;
    if(role==ReportAudio::Native::Role::Report)
        return (event->flags&0x20) ? 0x40487E : 0x404869;
    return (R->EDX()&1) ? 0x404851 : 0x40487E;
}
// The game's global resume iterates every paused channel, including those
// paused before the menu opened. Only resume these when their gun fires.
DEFINE_HOOK(0x4037D5,SF_KeepReportPaused,7) {
    return ReportAudio::keepPaused(R->ESI<ReportAudio::Native::Channel*>()) ? 0x4037EF : 0;
}
DEFINE_HOOK(0x750920,SF_OwnedGlobalSound,6) {
    if(AudioRules::sounds.empty()) return 0;
    HouseClass* owner=nullptr;
    switch(R->Stack<DWORD>(0)) {
        case 0x6F9EF5:owner=R->ESI<TechnoClass*>()->Owner;break;
        case 0x6DE796:owner=R->Stack<HouseClass*>(0x260);break; // TAction::Execute
        case 0x6E1777:owner=R->Stack<HouseClass*>(0x10);break; // TAction::PlayAudio
        default:return 0;
    }
    if(AudioRules::allowed(AudioRules::sounds,R->ECX<int>(),owner)) return 0;
    R->EAX(0);return 0x750931;
}
DEFINE_HOOK(0x750E20,SF_OwnedSoundPosition,5) {
    if(AudioRules::sounds.empty()) return 0;
    HouseClass* owner=nullptr;
    switch(R->Stack<DWORD>(0)) {
        case 0x702765:case 0x7027AE:owner=R->ESI<TechnoClass*>()->Owner;break;
        case 0x6DE836:case 0x6DE8A8:owner=R->Stack<HouseClass*>(0x25C);break;
        case 0x6E1820:owner=R->Stack<HouseClass*>(0x1BC);break;
        case 0x6E1972:owner=R->Stack<HouseClass*>(0x30);break;
        default:return 0;
    }
    if(AudioRules::allowed(AudioRules::sounds,R->ECX<int>(),owner)) return 0;
    R->EAX(0);return 0x750E30;
}
DEFINE_HOOK(0x752485,SF_OwnedVoiceIndex,6) {
    if(AudioRules::voices.empty()) return 0;
    HouseClass* owner=nullptr;
    switch(R->Stack<DWORD>(0)) {
        case 0x44845E:owner=R->EBX<HouseClass*>();break;
        case 0x6DE916:owner=R->Stack<HouseClass*>(0x25C);break;
        case 0x6E1BC2:owner=R->Stack<HouseClass*>(0xC);break;
        default:return 0;
    }
    return AudioRules::allowed(AudioRules::voices,R->ECX<int>(),owner)?0:0x752581;
}
DEFINE_HOOK(0x752700,SF_OwnedVoiceName,6) {
    if(AudioRules::voices.empty() || !R->ECX()) return 0;
    HouseClass* owner=nullptr;
    switch(R->Stack<DWORD>(0)) {
        case 0x44842D:case 0x44848F:case 0x6FA0D0:case 0x6FA13E:
            owner=R->ESI<TechnoClass*>()->Owner;break;
        case 0x44B978:owner=R->EBP<BuildingClass*>()->Owner;break;
        case 0x6CBE68:owner=R->ESI<SuperClass*>()->Owner;break;
        default:return 0;
    }
    return AudioRules::allowed(AudioRules::voices,VoxClass::FindIndex(R->ECX<const char*>()),owner)?0:0x752748;
}
