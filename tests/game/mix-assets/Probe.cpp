#include "../../../src/ResearchUI.cpp"
#include "../../../src/PassiveRules.h"
#include <UnitClass.h>
#include <Unsorted.h>
#include <fstream>

namespace {
void check(bool ok,const char* label) {
    std::ofstream("mix-assets.log",std::ios::app)<<(ok?"PASS ":"FAIL ")<<label<<"\n";
    if(!ok) TerminateProcess(GetCurrentProcess(),2);
}
}

DEFINE_HOOK(0x55B4EB,SF_TestMixAssets,5) {
    if(GetFileAttributesA("Starfall.test")==INVALID_FILE_ATTRIBUTES || Unsorted::CurrentFrame!=45) return 0;
    Research::ensureReady();
    for(auto name:{"sfmix.png","sfmix.pcx","sfmix.wav","sfmix.lua","sflegacy.lua"})
        check(GetFileAttributesA(name)==INVALID_FILE_ATTRIBUTES,"archive-only fixture");
    auto png=imageFor("sfmix.png",0,{},true);
    check(png->width==1 && png->height==1 && png->pixels.size()==4 && png->pixels[3]==128,"packed PNG pixels");
    auto pcx=imageFor("sfmix.pcx",0,{},false);
    check(pcx->width>0 && pcx->height>0 && !pcx->pixels.empty(),"packed PCX pixels");
    check(ResearchAudio::load("sfmix.wav").data.size()==4,"packed PCM WAV");
    auto shadow=PassiveRules::scriptFunctions("sfshadow.lua");
    check(shadow && std::find(shadow->begin(),shadow->end(),"looseOnly")!=shadow->end(),"loose script overrides MIX");
    check(PassiveRules::findSkill("mixlegacy")!=nullptr,"listed legacy script registered");
    check(!PassiveRules::scriptFunctions("../sfmix.lua"),"root-only module names");
    auto& specs=ActiveSkills::specs;
    auto skill=std::find_if(specs.begin(),specs.end(),[](const auto& s){return s.id=="packedactive";});
    check(skill!=specs.end(),"INI resolves packed script");
    UnitClass* caster=nullptr;
    for(auto u:UnitClass::Array) if(u->Owner==HouseClass::CurrentPlayer && !_stricmp(u->Type->ID,"MTNK")) {caster=u;break;}
    check(caster!=nullptr,"active caster");
    caster->Health=12;
    check(ActiveSkills::execute(caster->Owner->ArrayIndex,int(skill-specs.begin()),caster->UniqueID,0,{}) &&
        caster->Health==19,"packed Lua executes once");
    check(true,"packed resources and script execution");
    TerminateProcess(GetCurrentProcess(),0);
    return 0;
}