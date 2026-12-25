#include "../../../src/Starfall.cpp"

namespace {
void checkRestart(bool ok,const char* label) {
    std::ofstream("research-restart.log",std::ios::app)<<(ok?"PASS ":"FAIL ")<<label<<'\n';
    if(!ok) TerminateProcess(GetCurrentProcess(),2);
}
}

DEFINE_HOOK(0x55B4EB,SF_TestResearchRestart,5) {
    if(GetFileAttributesA("Starfall.test")==INVALID_FILE_ATTRIBUTES) return 0;
    const bool loading=GetFileAttributesA("reload.flag")!=INVALID_FILE_ATTRIBUTES;
    if(Unsorted::CurrentFrame!=(loading?40:20)) return 0;
    auto player=HouseClass::CurrentPlayer;
    int h=player->ArrayIndex;
    if(loading) {
        checkRestart(Research::owns(h,"restartbonus") && Research::completedRounds[h]==1,"saved research restored");
        checkRestart(Research::balance(h)==187,"saved balance without duplicate initial points");
        TerminateProcess(GetCurrentProcess(),0);
        return 0;
    }
    checkRestart(Research::balance(h)==37,"first balance");
    Research::award(h,250);
    const auto& cards=Research::offers(h,player->Type->ID);
    checkRestart(!cards.empty() && Research::purchase(h,cards.front(),player->Type->ID) &&
        Research::owns(h,"restartbonus") && Research::balance(h)==187,"research purchase");
    checkRestart(ScenarioClass::SaveGame("Saved Games\\ResearchRestart.sav",L"ResearchRestart"),"saved");
    // Reuse the game process and scenario object, like starting another skirmish
    // from the menu. Do not call any Starfall reset hook directly.
    std::string map=ScenarioClass::Instance->FileName;
    checkRestart(ScenarioClass::StartScenario(map.c_str(),false,-1),"next scenario");
    player=HouseClass::CurrentPlayer;
    checkRestart(player && player->ArrayIndex==h,"same player slot");
    BuildingResearch::tickBuildings();
    BuildingResearch::tickBuildings();
    std::ofstream("research-restart.log",std::ios::app)<<"second balance="<<Research::balance(h)
        <<" ownership="<<Research::owns(h,"restartbonus")<<'\n';
    checkRestart(Research::unlocked.empty() && Research::completedRounds.empty(),"previous research cleared");
    checkRestart(Research::balance(h)==37 && Research::globalIncome.initialized,"fresh initial points");
    checkRestart(!Research::offers(h,player->Type->ID).empty(),"project available again");
    TerminateProcess(GetCurrentProcess(),0);
    return 0;
}
