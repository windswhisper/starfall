#include "../../../src/Starfall.cpp"
#include "../../../modules/ArtSp/MotionPath.h"
#include "../../../modules/ArtSp/TrailTexture.h"
#include <TacticalClass.h>
namespace {
void check(bool pass,const char* name) {
    std::ofstream("trails.log",std::ios::app)<<(pass?"PASS ":"FAIL ")<<name<<"\n";
    if(!pass) TerminateProcess(GetCurrentProcess(),2);
}
}
DEFINE_HOOK(0x55B4EB,SF_TestMotionTrails,5) {
    if(Unsorted::CurrentFrame<45) return 0;
    Research::ensureReady();
    namespace Trails=ArtSp::MotionTrails;
    auto viewer=HouseClass::CurrentPlayer;
    static int launched=-1;
    static BuildingClass* plant=nullptr;
    if(launched<0 && !plant) {
        for(short i=50;i<66 && !plant;++i) {
            CellStruct site{i,65};
            if(BuildingSpawn::createAt(BuildingTypeClass::Find("GAPOWR"),viewer,site))
                plant=MapClass::Instance.GetCellAt(site)->GetBuilding();
        }
        check(plant!=nullptr,"depth fixture");
    }
    if(plant && plant->GetImage()!=plant->Type->Image) {
        if(Unsorted::CurrentFrame>500) check(false,"building construction timeout");
        return 0;
    }
    MapClass::Instance.Reveal(viewer);
    auto type=InfantryTypeClass::Find("E1");
    InfantryClass* unit=nullptr;
    for(auto u:InfantryClass::Array) if(u->Type==type && u->Owner==viewer && !u->InLimbo) {unit=u;break;}
    if(!unit) {
        unit=static_cast<InfantryClass*>(type->CreateObject(viewer));
        check(unit && unit->Unlimbo(MapClass::Instance.GetCellAt(CellStruct{45,74})->GetCoordsWithBridge(),DirType::North),"placed");
    }
    auto tactical=TacticalClass::Instance;
    const auto previous=tactical->TacticalPos;
    const auto origin=unit->Location;
    tactical->TacticalPos=TacticalClass::CoordsToScreen(origin)-Point2D{200,150};
    auto surface=GameCreate<BSurface>(400,300);
    unsigned frame=Unsorted::CurrentFrame;
    auto draw=[&](){
        surface->Fill(0);
        Trails::draw(surface,{0,0,400,300},frame);
    };
    auto sample=[&](int x,int y,int z=0) {
        auto p=tactical->CoordsToClient(origin+CoordStruct{x,y,z}).first;
        return surface->GetPixel(&p);
    };
    auto step=[&](int x,int y) {
        unit->Location=origin+CoordStruct{x,y,0};
        Trails::tick(++frame);draw();
    };
    if(launched>=0) {
        if(Unsorted::CurrentFrame-launched>=4) {
            // No manual samples here. Verify the normal frame hook followed
            // a projectile driven by the engine for several actual ticks.
            draw();
            int litPixels=0;
            for(int y=0;y<300;++y) for(int x=0;x<400;++x) {
                Point2D p{x,y};
                if(surface->GetPixel(&p)!=0) ++litPixels;
            }
            check(litPixels>=12,"native movement");
            TerminateProcess(GetCurrentProcess(),0);
        }
        GameDelete(surface);
        tactical->TacticalPos=previous;
        return 0;
    }
    auto blue=Drawing::RGB_To_Int(0,128,255);
    auto gold=Drawing::RGB_To_Int(255,192,0);
    step(0,0);step(256,0);
    check(sample(256,0)==blue && sample(256,0,240)==gold &&
        sample(128,0,240)!=0 && sample(128,0,240)!=gold && !sample(0,0,240),"dual emitters");
    step(256,256);
    check(sample(256,0) && sample(256,256)==blue && !sample(128,128) && !sample(0,0),"corner");
    step(1024,256);
    check(!sample(512,256) && !sample(256,256),"teleport gap");
    step(0,0);step(256,0);
    unit->CloakState=CloakState::Cloaked;
    step(384,0);
    check(!sample(256,0) && !sample(384,0),"hidden");
    unit->CloakState=CloakState::Uncloaked;
    check(skills.contains("twinwake") && skills.at("twinwake").motionTrails.size()==2 &&
          skills.at("twinwake").motionTrails[1].turret,"passive slots");
    const auto hp=unit->Health;
    unit->Health=type->Strength;
    grantToUnit(unit,PassiveGrant{{"twinwake","extrawake"},-1});
    auto stateStep=[&](int x) {tickStates();step(x,-x);};
    stateStep(0);stateStep(128);
    check(sample(64,-64,320)==blue && !sample(64,-64,80) && !sample(64,-64,160),"passive condition");
    unit->Health=type->Strength/2;
    stateStep(128);stateStep(256);
    check(sample(192,-192,80)!=0 && sample(192,-192,160)==blue &&
          sample(192,-192,320)==blue && sample(192,-192)==blue,"passive and art coexist");
    unit->Health=type->Strength;
    stateStep(384);
    check(sample(192,-192,80)!=0 && !sample(320,-320,80) && !sample(320,-320,160) &&
          sample(320,-320,320)==blue,"passive fade and independent slots");
    frame+=14;stateStep(384);
    check(!sample(192,-192,80) && !sample(192,-192,160),"passive expires");
    unit->Health=type->Strength/2;
    stateStep(512);stateStep(640);
    check(!sample(448,-448,80) && sample(576,-576,80)!=0,"passive restart without bridge");
    check(removeHeldPassive(unit,"twinwake") && removeHeldPassive(unit,"extrawake"),"remove passive trails");
    stateStep(768);
    check(!sample(704,-704,80) && !sample(704,-704,320) && sample(704,-704)==blue,"passive removal");
    unit->Health=hp;
    frame+=14;
    unit->Location=origin;
    Trails::tick(++frame);
    auto ball=BulletTypeClass::Find("Cannon");
    auto b=ball->CreateBullet(unit,unit,1,WarheadTypeClass::Find("AP"),8,false);
    b->SetWeaponType(WeaponTypeClass::Find("105mm"));
    auto start=origin+CoordStruct{0,0,300};
    check(b->MoveTo(start,{2,1,0}),"bullet placed");
    Trails::tick(++frame);
    b->Location=start+CoordStruct{0,256,0};
    Trails::tick(++frame);draw();
    check(sample(0,256,300)==gold && !sample(0,32,300),"projectile");
    check(sample(0,128,300)!=0,"middle visible");
    b->UnInit();
    Trails::tick(++frame);draw();
    check(sample(0,128,300)!=0 && sample(0,256,300)!=gold,"lingering");
    frame+=6;Trails::tick(frame);draw();
    check(!sample(0,128,300),"expires");
    auto& art=CCINIClass::INI_Art;
    art.WriteString("120MM","MotionTrail.Types","SFBlueTrail,SFGoldTrail");
    auto checkNoTrail=[&](const char* id,const char* label) {
        art.WriteString("120MM","MotionTrail",id);
        Trails::readRules();
        auto probe=ball->CreateBullet(unit,unit,1,WarheadTypeClass::Find("AP"),8,false);
        probe->SetWeaponType(WeaponTypeClass::Find("105mm"));
        check(probe->MoveTo(start,{2,1,0}),"probe placed");
        Trails::tick(++frame);
        probe->Location=start+CoordStruct{0,256,0};
        Trails::tick(++frame);draw();
        check(!sample(0,128,300) && !sample(0,256,300),label);
        probe->UnInit();
    };
    checkNoTrail("","legacy key ignored");
    checkNoTrail("SFBlueTrail,SFGoldTrail","list rejected");
    art.WriteString("120MM","MotionTrail","SFGoldTrail");
    namespace Tracers=ArtSp::Tracers;
    Tracers::clearTrails();
    auto rifle=WeaponTypeClass::Find("M60");
    auto cannon=WeaponTypeClass::Find("105mm");
    check(cannon && !Tracers::select(unit->UniqueID,cannon),"weapon MotionTrail ignored");
    auto slow=Tracers::select(unit->UniqueID,WeaponTypeClass::Find("Para"));
    auto texturedRound=Tracers::select(unit->UniqueID,WeaponTypeClass::Find("ParaE"));
    auto invalid=WeaponTypeClass::Find("M60E");
    check(invalid && !Tracers::select(unit->UniqueID,invalid),"invalid tracer speed rejected");
    check(texturedRound && texturedRound->texture && texturedRound->speed==192,"direct textured tracer default speed");
    auto tracer=Tracers::select(unit->UniqueID,rifle);
    check(tracer && tracer->speed==128 && tracer->duration==6 && tracer->length==384 &&
        !Tracers::select(unit->UniqueID,rifle) && Tracers::select(unit->UniqueID,rifle)==tracer,
        "art motion tracer and cadence");
    check(slow && slow->speed==20 && slow->duration==6 && slow->length==384 &&
        tracer->speed==128,"shared trail independent speeds");
    auto renderShot=[&](unsigned age) {
        surface->Fill(0);
        Tracers::expire(frame+age);
        Tracers::draw(surface,{0,0,400,300},frame+age);
    };
    Tracers::launch(*tracer,origin,origin+CoordStruct{384,0,0},frame,viewer);
    renderShot(0);
    check(sample(128,0)==blue && !sample(256,0),"motion tracer speed");
    renderShot(2);
    check(sample(384,0)==blue && sample(64,0)!=0 && sample(64,0)!=blue,"motion tracer skipped frame");
    renderShot(3);
    check(sample(384,0)!=blue && sample(384,0)!=0,"motion tracer fades after arrival");
    renderShot(8);
    check(!sample(384,0),"motion tracer expires");
    auto nested=Tracers::select(unit->UniqueID,WeaponTypeClass::Find("Vulcan"));
    check(nested && nested->speed==160 && nested->duration==12 && nested->house,"tracer references trail");
    Tracers::launch(*nested,origin,origin+CoordStruct{320,0,0},frame,viewer);
    renderShot(0);
    check(sample(160,0)==Drawing::RGB_To_Int(viewer->Color),"motion tracer house color");
    Tracers::clearTrails();
    Tracers::Style stretch,tile,anim,apng,shp,bad,glow;
    check(Trails::resolveStyle("SFStretch",stretch) && Trails::resolveStyle("SFTile",tile) &&
          stretch.texture && stretch.texture==tile.texture && !Trails::resolveStyle("SFBadTrail",bad),"texture cache and validation");
    check(Trails::resolveStyle("SFShpTrail",shp) && shp.texture && shp.texture->frameCount()>0 &&
          shp.texture==Tracers::loadTexture("piff.shp"),"SHP trail");
    check(Trails::resolveStyle("GlowWake",glow) && glow.texture &&
          glow.texture==Tracers::loadTexture("sfglow.png"),"extensionless sfglow");
    check(Trails::resolveStyle("SFAnimTrail",anim) && anim.texture->frameCount()>1 && anim.frameDelay==2 &&
          Trails::resolveStyle("SFAPNGTrail",apng) && apng.texture->frameCount()==2 &&
          anim.texture==Tracers::loadTexture("sftanim.webp") && anim.texture!=apng.texture,"animated WebP and APNG");
    auto startPixel=tactical->CoordsToClient(origin).first;
    auto get=[&](int x,int y=0){
        auto p=startPixel+Point2D{x,y};
        return surface->GetPixel(&p);
    };
    const auto red=Drawing::RGB_To_Int(255,0,0),green=Drawing::RGB_To_Int(0,255,0);
    const auto bg=Drawing::RGB_To_Int(0,0,128);
    Trails::Path path;
    path.style=stretch;
    path.move(origin,frame);
    path.move(origin+CoordStruct{128,-128,0},frame);
    path.move(origin+CoordStruct{256,-256,0},frame);
    auto ribbon=[&](unsigned time) {
        surface->Fill(bg);
        Tracers::Canvas canvas(surface,{0,0,400,300});
        path.draw(canvas,time);
    };
    ribbon(frame);
    check(get(7)==red && get(23)==red && get(37)==green && get(53)==green &&
          get(7,3)==bg && get(7,-6)==bg,"stretch across segments and transparency");
    path.style=tile;
    ribbon(frame);
    check(get(57)==(green|bg) && get(49)==(red|bg) && get(41)==(green|bg) &&
          get(33)==(red|bg),"additive tile repeat");
    ribbon(frame+6);
    check(get(57)!=(green|bg) && get(57)!=bg,"texture fade");
    path.style=stretch;
    path.move(origin+CoordStruct{512,0,0},frame);
    ribbon(frame);
    check(get(60,0)!=bg && get(60,9)==green && get(38,9)==bg,"texture corner");
    Tracers::launch(stretch,origin,origin+CoordStruct{256,-256,0},frame,viewer);
    renderShot(1);
    // The first half is one frame older, hence 11/12 opacity.
    check(get(10)==Drawing::RGB_To_Int(234,0,0) && get(50)==green,"textured tracer");
    Tracers::clearTrails();
    // Use a native structure's actual silhouette. Project a ground trail
    // and an elevated trail onto the same pixels of its roof.
    {
        auto target=DSurface::Temp;
        auto z=ZBuffer::Instance;
        auto bounds=DSurface::ViewBounds;
        Point2D anchor{200,180};
        const auto location=plant->GetRenderCoords();
        tactical->TacticalPos=TacticalClass::CoordsToScreen(location)-anchor;
        z->Fill(0xffff);
        ABuffer::Instance->Fill(127);
        plant->DrawBehind(&anchor,&bounds);
        plant->Draw(anchor,bounds);
        plant->DrawIt(&anchor,&bounds);
        auto depthAt=[&](int x,int y) {return *static_cast<WORD*>(z->GetBuffer(x,y-z->Bounds.Y));};
        int best=0,row=0;
        for(int y=90;y<204;y++) {
            int covered=0;
            for(int x=160;x<240;x++) if(depthAt(x,y)<z->MaxValue-y-12) ++covered;
            if(covered>best) {best=covered;row=y;}
        }
        check(best>=8,"native building depth");
        auto render=[&](Tracers::Style style,int height) {
            auto center=location;
            center.Z=height;
            const auto offset=row-tactical->CoordsToClient(center).first.Y;
            center.X+=int(std::lround(offset*256./30));
            center.Y+=int(std::lround(offset*256./30));
            const int y=tactical->CoordsToClient(center).first.Y;
            RectangleStruct area{60,70,280,160};
            target->FillRect(&area,0);
            style.width=8;style.length=2048;style.limit=2048;
            Trails::Path test;test.style=style;
            test.move(center+CoordStruct{-512,512,0},frame);
            test.move(center+CoordStruct{512,-512,0},frame);
            {
                Tracers::Canvas canvas(target,bounds);
                test.draw(canvas,frame);
            }
            int roof=0,open=0;
            for(int x=100;x<300;x++) {
                Point2D p{x,y};
                const bool lit=target->GetPixel(&p)!=0;
                const auto d=depthAt(x,y);
                if(d<z->MaxValue-y-12) {
                    ++roof;
                    if(lit!=(height>0)) return false;
                } else if(d==0xffff && lit) ++open;
            }
            return roof>=6 && open>50;
        };
        Tracers::Style solid;
        solid.duration=12;
        check(render(solid,0) && render(solid,768),"line behind and above building");
        check(render(stretch,0) && render(stretch,768),"texture behind and above building");
        plant->UnInit();
        plant=nullptr;
        tactical->TacticalPos=TacticalClass::CoordsToScreen(origin)-Point2D{200,150};
    }
    art.WriteString("GI","MotionTrail0.Type","SFStretch");
    art.WriteString("120MM","MotionTrail","SFStretch");
    Trails::readRules();
    unit->Location=origin;
    auto textured=ball->CreateBullet(unit,unit,1,WarheadTypeClass::Find("AP"),8,false);
    check(textured->MoveTo(start,{2,1,0}),"textured projectile placed");
    Trails::tick(++frame);
    textured->Location=start+CoordStruct{256,-256,0};
    step(256,-256);
    check(get(10)==red && get(50)==green && sample(64,-64,300)==red &&
          sample(192,-192,300)==green,"unit and projectile textures");
    textured->UnInit();
    {
        const FacingClass facing(unit->PrimaryFacing);
        unit->PrimaryFacing.SetCurrent(DirStruct(0x4000));
        art.WriteString("GI","MotionTrail0.Type","SFJet");
        art.WriteString("GI","MotionTrail1.Type","");
        Trails::readRules();
        check(!Trails::resolveStyle("SFBadJet",bad),"jet longer than trail rejected");
        step(0,0);
        check(sample(-96,0) && !sample(-224,0),"stationary jet");
        step(320,0);
        check(sample(-96,0) && sample(224,0),"jet extends along path");
        frame+=3;step(320,0);
        check(!sample(-96,0) && sample(96,0) && sample(224,0),"jet retracts");
        frame+=8;step(320,0);
        check(!sample(96,0) && sample(224,0),"idle jet persists");
        unit->PrimaryFacing.SetCurrent(DirStruct(0xc000));
        step(320,0);
        check(!sample(224,0) && sample(416,0),"idle jet rotates");
        unit->CloakState=CloakState::Cloaked;
        step(320,0);
        check(!sample(416,0),"hidden jet");
        unit->CloakState=CloakState::Uncloaked;
        unit->PrimaryFacing.SetCurrent(DirStruct(0x4000));
        Tracers::Style jet;
        check(Trails::resolveStyle("SFJet",jet),"passive jet style");
        jet.texture=stretch.texture;
        jet.color={255,255,255};
        Trails::Slots slots{{jet,{0,0,240}}};
        Trails::maintain(unit,slots);
        Trails::finishPassives();
        step(0,0);
        check(sample(-96,0,240) && !sample(-224,0,240),"stationary passive textured jet");
        Trails::finishPassives();
        frame+=9;step(0,0);
        check(!sample(-96,0,240),"jet fades after passive loss");
        unit->PrimaryFacing=facing;
        art.WriteString("GI","MotionTrail1.Type","SFGoldTrail");
    }
    art.WriteString("GI","MotionTrail0.Type","SFBlueTrail");
    art.WriteString("120MM","MotionTrail","SFGoldTrail");
    GameDelete(surface);
    tactical->TacticalPos=previous;
    if(GetFileAttributesA("reload.flag")==INVALID_FILE_ATTRIBUTES)
        check(ScenarioClass::SaveGame("Trails.sav",L"Trails"),"saved");
    Trails::readRules();
    auto destination=MapClass::Instance.TryGetCellAt(origin+CoordStruct{1792,0,0});
    auto live=ball->CreateBullet(destination,unit,1,WarheadTypeClass::Find("AP"),65,false);
    live->SetWeaponType(WeaponTypeClass::Find("105mm"));
    check(live->MoveTo(start,{65,0,0}),"native launch");
    launched=Unsorted::CurrentFrame;
    return 0;
}
