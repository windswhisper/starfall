#include "../../../src/Starfall.cpp"
#include <DisplayClass.h>
#include "../WindowMouse.h"

namespace {
void check(bool ok,const char* name) {
    std::ofstream("hex-test-lab.log",std::ios::app)<<(ok?"PASS ":"FAIL ")<<name<<'\n';
    if(!ok) TerminateProcess(GetCurrentProcess(),2);
}
int countElite(HouseClass* owner) {
    int result=0;
    for(auto unit:InfantryClass::Array)
        if(alive(unit) && unit->Owner==owner && unit->Type->ID==std::string("E1") && unit->Veterancy.IsElite()) ++result;
    return result;
}
int countHydrofoils(HouseClass* owner) {
    int result=0;
    for(auto unit:UnitClass::Array)
        if(alive(unit) && unit->Owner==owner && !_stricmp(unit->Type->ID,"HYD")) ++result;
    return result;
}
}
DEFINE_HOOK(0x55B4EB,SF_TestHexLab,5) {
    if(GetFileAttributesA("Starfall.test")==INVALID_FILE_ATTRIBUTES) return 0;
    static int step=0,initial=0,started=0,initialShips=0;
    const auto frame=Unsorted::CurrentFrame;
    if(frame<25 && step!=3) return 0;
    const auto owner=HouseClass::CurrentPlayer;
    if(!owner) return 0;
    static const bool mapOnly=GetFileAttributesA("lab-disabled.flag")!=INVALID_FILE_ATTRIBUTES;
    if(mapOnly) {
        if(step==0) {
            check(mapRules.contains("starfall.testlab"),"test map requested the lab");
            PostMessageW(Game::hWnd,WM_KEYDOWN,VK_F8,0);
            started=frame;step=1;
        } else if(frame>=started+4) {
            check(ResearchLab::enabled() && ResearchLab::hasBaseline() && FindWindowW(L"StarfallResearchLab",nullptr),
                "map opt-in alone enables F8");
            auto mapSetting=mapRules.extract("starfall.testlab");
            check(!ResearchLab::enabled(),"both switches off disable lab");
            ResearchLab::setGlobalEnabled(true);
            check(ResearchLab::enabled(),"global opt-in alone enables lab");
            ResearchLab::setGlobalEnabled(false);
            mapRules.insert(std::move(mapSetting));
            TerminateProcess(GetCurrentProcess(),0);
        }
        return 0;
    }
    if(step==0) {
        check(ResearchLab::enabled() && ResearchLab::hasBaseline(),"lab enabled on standalone map with baseline");
        initial=countElite(owner);
        initialShips=countHydrofoils(owner);
        PostMessageW(Game::hWnd,WM_KEYDOWN,VK_F8,0);
        started=frame;step=1;
    } else if(step==1 && frame>=started+4) {
        const auto panel=FindWindowW(L"StarfallResearchLab",nullptr);
        check(panel && IsWindowVisible(panel),"panel visible after F8");
        SetDlgItemTextW(panel,100,L"电磁炮弹");
        check(SendDlgItemMessageW(panel,101,LB_GETCOUNT,0,0)==1,"F8 opened the lab and Chinese search found the card");
        SendMessageW(panel,WM_COMMAND,MAKEWPARAM(102,BN_CLICKED),0);
        started=frame;step=2;
    } else if(step==2 && frame>=started+4) {
        check(Research::owns(owner->ArrayIndex,"sf_hx_empcannon"),"lab granted the named project");
        const auto panel=FindWindowW(L"StarfallResearchLab",nullptr);
        check(panel!=nullptr,"lab panel available for formation");
        SetDlgItemTextW(panel,103,L"E1");
        const auto list=GetDlgItem(panel,104);
        bool selected=false;
        for(int index=0;index<SendMessageW(list,LB_GETCOUNT,0,0);++index) {
            const auto size=SendMessageW(list,LB_GETTEXTLEN,index,0);
            std::wstring label(size+1,L'\0');
            SendMessageW(list,LB_GETTEXT,index,reinterpret_cast<LPARAM>(label.data()));
            if(label.find(L"[E1]")==std::wstring::npos) continue;
            SendMessageW(list,LB_SETCURSEL,index,0);selected=true;break;
        }
        check(selected,"unit search found E1");
        SendDlgItemMessageW(panel,107,BM_SETCHECK,BST_CHECKED,0);
        SendMessageW(panel,WM_COMMAND,MAKEWPARAM(108,BN_CLICKED),0);
        const auto view=DSurface::ViewBounds;
        std::optional<Point2D> dry;
        for(int y=view.Y+40;y<view.Y+view.Height-20 && !dry;y+=20)
            for(int x=view.X+40;x<view.X+view.Width-20 && !dry;x+=20) {
                const Point2D point{x,y};
                auto coordinate=TacticalClass::Instance->ClientToCoords(point);
                Point2D relative{point.X-view.X,point.Y-view.Y};
                CellStruct site{-1,-1};
                ObjectClass* object=nullptr;
                BYTE a=0,b=0;
                DisplayClass::Instance.ProcessClickCoords(&relative,&site,&coordinate,&object,&a,&b);
                auto& map=MapClass::Instance;
                if(auto cell=map.TryGetCellAt(site);cell && map.IsWithinUsableArea(site,false) &&
                   cell->LandType==LandType::Clear && !cell->GetContent()) dry=point;
            }
        check(dry.has_value(),"found visible dry ground for map click");
        check(WindowMouse::button(*dry,1) && WindowMouse::button(*dry,4),"placement click consumed by the lab");
        started=frame;step=4;
    } else if(step==4 && frame>=started+4) {
        if(countElite(owner)!=initial+1) {
            const auto& status=ResearchLab::status();
            std::ofstream("hex-test-lab.log",std::ios::app)<<"placement status "<<std::string(status.begin(),status.end())<<'\n';
        }
        check(countElite(owner)==initial+1,"lab placed an elite unit");
        const CellStruct pond{71,71};
        check(MapClass::Instance.GetCellAt(pond)->LandType==LandType::Water &&
            ResearchLab::enqueue({ResearchLab::Kind::Spawn,owner->ArrayIndex,"HYD",pond}),"lab map contains usable water");
        started=frame;step=5;
    } else if(step==5 && frame>=started+4) {
        check(countHydrofoils(owner)==initialShips+1,"lab placed a ship in the pond");
        const auto panel=FindWindowW(L"StarfallResearchLab",nullptr);
        check(panel!=nullptr,"lab panel available for reset");
        step=3;
        SendMessageW(panel,WM_COMMAND,MAKEWPARAM(109,BN_CLICKED),0);
    } else if(step==3 && frame<25) {
        check(!Research::owns(owner->ArrayIndex,"sf_hx_empcannon") && countElite(owner)==initial &&
            countHydrofoils(owner)==initialShips && ResearchLab::enabled(),"reset removed the unit and project");
        TerminateProcess(GetCurrentProcess(),0);
    } else if(step==3 && frame>started+100) check(false,"reset did not return to opening");
    return 0;
}
