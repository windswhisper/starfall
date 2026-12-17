#include "../../../src/Starfall.cpp"
#include <TacticalClass.h>
#include <FileSystem.h>
#include <WWMouseClass.h>
#include <ColorScheme.h>
#include <AlphaLightingRemapClass.h>
#include <Blitters/Blitter.h>
#include <TerrainTypeClass.h>
#include <OverlayTypeClass.h>
namespace {
void check(bool ok,const char* label) {
    std::ofstream("sprites.log",std::ios::app)<<(ok?"PASS ":"FAIL ")<<label<<"\n";
    if(!ok) TerminateProcess(GetCurrentProcess(),2);
}
int ink(FootClass* unit) {
    auto view=DSurface::ViewBounds;
    auto surface=DSurface::Temp;
    auto tactical=TacticalClass::Instance;
    const auto camera=tactical->TacticalPos;
    tactical->TacticalPos=TacticalClass::CoordsToScreen(unit->GetRenderCoords())-Point2D{view.Width/2,view.Height/2};
    surface->FillRect(&view,0x79EF);
    ZBuffer::Instance->Fill(0xFFFF);ABuffer::Instance->Fill(0x7F);
    unit->DrawIfVisible(&view,true,0);
    const auto bits=static_cast<BYTE*>(surface->Lock(view.X,view.Y));
    int distance=0;
    for(int y=0;y<view.Height;++y) {
        auto pixels=reinterpret_cast<const WORD*>(bits+y*surface->GetPitch());
        for(int x=0;x<view.Width;++x) if(pixels[x]!=0x79EF) {
            RGBClass a(pixels[x],true),b(0x79EF,true);
            distance+=abs(a.Red-b.Red)+abs(a.Green-b.Green)+abs(a.Blue-b.Blue);
        }
    }
    surface->Unlock(); tactical->TacticalPos=camera;
    return distance;
}
int draw(ObjectClass* anim,WORD expected,WORD depth=0xFFFF,WORD background=0) {
    Point2D anchor{200,180};RectangleStruct bounds=DSurface::ViewBounds,area{120,100,160,160};
    auto surface=DSurface::Temp;
    ZBuffer::Instance->Fill(depth);
    ABuffer::Instance->Fill(anim->WhatAmI()==AbstractType::Infantry?108:127);
    surface->FillRect(&area,background);
    auto tactical=TacticalClass::Instance;
    auto previous=tactical->TacticalPos;
    tactical->TacticalPos=tactical->CoordsToScreen(anim->GetRenderCoords())-anchor;
    if(anim->WhatAmI()==AbstractType::Building) {
        auto building=static_cast<BuildingClass*>(anim);
        building->DrawBehind(&anchor,&bounds);
        building->Draw(anchor,bounds);
    }
    anim->DrawIt(&anchor,&bounds);
    tactical->TacticalPos=previous;
    auto ptr=static_cast<BYTE*>(surface->Lock(area.X,area.Y));
    int count=0;
    for(int y=0;y<area.Height;y++) {
        auto line=reinterpret_cast<WORD*>(ptr+y*surface->GetPitch());
        count+=std::count(line,line+area.Width,expected);
    }
    surface->Unlock();
    std::ofstream("sprites.log",std::ios::app)<<anim->UniqueID<<" color count "<<count<<"\n";
    return count;
}
WORD pixel(ObjectTypeClass* type,int frame,SHPStruct* shape=nullptr,ConvertClass* palette=FileSystem::PALETTE_PAL,int alpha=-1,int brightness=1000,int tint=0) {
    auto surface=DSurface::Temp;
    RectangleStruct clip=DSurface::ViewBounds,area{160,140,80,80};
    Point2D p{200,180};
    surface->FillRect(&area,0);
    if(alpha>=0) ABuffer::Instance->Fill(alpha);
    surface->DrawSHP(palette,shape?shape:type->Image,frame,&p,&clip,BlitterFlags(alpha>=0?0xe00:0x600),0,0,ZGradient::Ground,brightness,tint,nullptr,0,0,0);
    auto ptr=static_cast<WORD*>(surface->Lock(p.X,p.Y));
    auto color=*ptr;surface->Unlock();
    std::ofstream("sprites.log",std::ios::app)<<type->ID<<" "<<frame<<" rgb "<<std::hex<<color<<"\n";
    return color;
}
}
DEFINE_HOOK(0x55B4EB,SF_TestSprites,5) {
    if(Unsorted::CurrentFrame<45) return 0;
    static DWORD live=0;
    static BuildingClass* plant=nullptr;
    static bool first=false,second=false;
    static DWORD selling=0;
    static int saleStart=0;
    static bool sawSale=false;
    if(selling) {
        for(auto b:BuildingClass::Array) if(b && b->UniqueID==selling) {
            if(!sawSale && b->GetImage()==b->Type->Buildup && ArtSp::ExtendedSprites::owns(b->GetImage()))
                sawSale=draw(b,Drawing::RGB_To_Int(255,0,0))>100;
            if(Unsorted::CurrentFrame-saleStart>250) check(false,"sale timeout");
            return 0;
        }
        check(sawSale,"sale uses replacement buildup");
        TerminateProcess(GetCurrentProcess(),0);
        return 0;
    }
    if(live) {
        for(auto a:AnimClass::Array) if(a && a->UniqueID==live) {
            if(!first && a->Animation.Value==0) first=draw(a,WORD(255>>Drawing::RedShiftRight<<Drawing::RedShiftLeft));
            if(!second && a->Animation.Value==1) second=draw(a,WORD(128>>Drawing::GreenShiftRight<<Drawing::GreenShiftLeft));
            if(Unsorted::CurrentFrame>150) check(false,"animation timeout");
            return 0;
        }
        if(plant->GetImage()!=plant->Type->Image) {
            if(Unsorted::CurrentFrame>=300) check(false,"building construction timeout");
            return 0;
        }
        // Fill the entry limit with cropped bodies and shadows. Reserving
        // full canvases would exhaust the byte budget well before 512.
        using namespace ArtSp::ExtendedSprites;
        static SHPStruct* hot=nullptr;
        auto infantry=InfantryTypeClass::Find("E1")->Image;
        if(!hot) {
            hot=scaled(infantry,0,150,true);
            bool filled=hot!=nullptr;
            for(int i=1;i<512 && filled;++i)
                filled=scaled(infantry,i%372,150+i/372,true)!=nullptr;
            check(filled && !scaled(infantry,140,151,true) &&
                scaled(infantry,0,150,true)==hot,"pinned scaled frame limit");
            return 0;
        }
        check(owns(hot) && scaled(infantry,0,150,true)==hot && scaled(infantry,140,151,true) &&
            scaled(infantry,0,150,true)==hot && hot->Frames==2 &&
            pixel(InfantryTypeClass::Find("E1"),0,hot)==Drawing::RGB_To_Int(255,0,255),
            "scaled LRU keeps active body and shadow");
        auto full=AnimTypeClass::Find("PIFF")->Image;
        auto large=scaled(full,0,5000);
        check(large && !scaled(full,1,5000) && !scaled(full,0,10000) &&
            scaled(full,0,5000)==large && owns(hot),"scaled byte limit preserves current draws");
        auto yellow=Drawing::RGB_To_Int(255,255,0);
        check(draw(plant,yellow)>100,"building native draw");
        check(draw(plant,Drawing::RGB_To_Int(252,0,0))==21,"explicit mask overrides red");
        auto palette=ColorScheme::Array.GetItem(plant->Owner->ColorSchemeIndex)->LightConvert;
        check(draw(plant,static_cast<WORD*>(palette->PaletteData)[23])>0,"building WebP mask uses native shade");
        check(draw(plant,Drawing::RGB_To_Int(0,255,0))>100,"bib native draw");
        auto occluded=draw(plant,yellow,0);
        ArtSp::ExtendedSprites::configure("no");
        check(!owns(hot) && !owns(large),"scaled cache reset");
        auto nativeClear=draw(plant,0),nativeCovered=draw(plant,0,0);
        ArtSp::ExtendedSprites::configure("yes");
        check(occluded==0 && nativeCovered>nativeClear,"building depth matches native");
        check(first && second,"native animation plays and expires");
        if(GetFileAttributesA("reload.flag")==INVALID_FILE_ATTRIBUTES) check(ScenarioClass::SaveGame("Sprites.sav",L"Sprites"),"saved");
        selling=plant->UniqueID;
        saleStart=Unsorted::CurrentFrame;
        plant->Sell(-1);
        return 0;
    }
    Research::ensureReady();
    using namespace ArtSp::ExtendedSprites;
    auto webp=AnimTypeClass::Find("PIFF"),pngType=AnimTypeClass::Find("SFSHEET"),solid=AnimTypeClass::Find("SFSOLID"),native=AnimTypeClass::Find("PIFFPIFF");
    WORD red=255>>Drawing::RedShiftRight<<Drawing::RedShiftLeft,blue=255>>Drawing::BlueShiftRight<<Drawing::BlueShiftLeft;
    WORD green=255>>Drawing::GreenShiftRight<<Drawing::GreenShiftLeft;
    check(webp && owns(webp->Image) && webp->Image->Frames==2 && pixel(webp,0)==blue && pixel(webp,1)==(red|green),"WebP priority");
    check(pngType && owns(pngType->Image) && pngType->Image->Frames==2 && pixel(pngType,0)==red,"APNG animation");
    check(pixel(pngType,1)==(128>>Drawing::GreenShiftRight<<Drawing::GreenShiftLeft),"alpha");
    auto still=AnimTypeClass::Find("SFSTILL");
    check(still && owns(still->Image) && still->Image->Frames==1 && still->Image->Width==120 &&
        still->Image->Height==24,"static PNG never split");
    auto patch=commandImage("sfpatch.shp",nullptr);
    check(patch && patch->Frames==6 && pixel(pngType,0,patch)==red &&
        pixel(pngType,1,patch)==Drawing::RGB_To_Int(127,0,128) &&
        pixel(pngType,2,patch)==red && pixel(pngType,3,patch)==0 &&
        pixel(pngType,4,patch)==blue && pixel(pngType,5,patch)==0,"APNG poster blend and disposal");
    auto indexed=commandImage("sfindex.shp",nullptr);
    check(indexed && indexed->Frames==3 && pixel(pngType,0,indexed)==red &&
        pixel(pngType,1,indexed)==Drawing::RGB_To_Int(0,128,0) &&
        pixel(pngType,2,indexed)==blue,"APNG palette transparency");
    check(!commandImage("sfbad.shp",nullptr),"reject damaged APNG");
    auto currentPalette=ColorScheme::Array.GetItem(HouseClass::CurrentPlayer->ColorSchemeIndex)->LightConvert;
    check(solid && owns(solid->Image) && pixel(solid,0,nullptr,currentPalette)==red,"static WebP");
    check(native && !owns(native->Image) && native->GetImage(),"oversized animation falls back to native SHP");
    auto big=ArtSp::ExtendedSprites::scaled(webp->Image,1,150);
    check(big && big->Width==48 && big->Height==48 && pixel(webp,0,big)==(red|green) &&
        ArtSp::ExtendedSprites::scaled(webp->Image,1,150)==big,"scaled WebP cache");
    auto gi=InfantryTypeClass::Find("E1"),cons=InfantryTypeClass::Find("E2");
    auto drone=UnitTypeClass::Find("DRON");
    auto power=BuildingTypeClass::Find("GAPOWR");
    auto factory=BuildingTypeClass::Find("GAWEAP");
    auto cursor=WWMouseClass::Instance?WWMouseClass::Instance->Image:nullptr;
    check(owns(power->LoadBuildup()) && power->Buildup->Frames==50 && pixel(power,0,power->Buildup)==red,"APNG buildup");
    check(owns(factory->BibShape) && factory->BibShape->Frames==4 && pixel(factory,0,factory->BibShape)==blue,"independent APNG bib");
    check(owns(power->BibShape) && power->BibShape->Frames==4,"new bib without SHP");
    check(owns(gi->Image) && gi->Image->Frames==744 && pixel(gi,0)==(red|blue),"GI APNG skips wrong WebP frame count");
    check(owns(drone->Image) && drone->Image->Frames==176,"SHP vehicle WebP");
    check(owns(power->Image) && power->Image->Frames==6,"building theater name");
    check(owns(cons->Image) && cons->Image->Frames==602,"infantry without SHP");
    check(!owns(InfantryTypeClass::Find("DOG")->Image) && !owns(UnitTypeClass::Find("MTNK")->Image),"mismatch and voxel untouched");
    auto pair=ArtSp::ExtendedSprites::scaled(gi->Image,0,150,true);
    check(pair && pair->Frames==2 && pixel(gi,0,pair)==(red|blue) &&
        pair->AsFile()->GetFrameHeader(1).Top>pair->Height/2,"scaled body and shadow frames");
    auto ball=BulletTypeClass::Find("Cannon");
    auto tree=TerrainTypeClass::Find("TREE01");
    auto wall=OverlayTypeClass::Find("GASAND");
    check(ball && owns(ball->Image) && pixel(ball,0)==blue,"static PNG projectile");
    check(tree && owns(tree->Image) && pixel(tree,0)==blue,"APNG terrain");
    check(wall && pixel(wall,0)==blue,"APNG overlay");
    check(pixel(factory,0,factory->DeployingAnim)==blue && !owns(factory->Image),"independent factory doors");
    check(pixel(gi,0,gi->Cameo,FileSystem::SIDEBAR_PAL)==blue && pixel(gi,0,gi->AltCameo,FileSystem::SIDEBAR_PAL)==blue,"sidebar icons");
    auto bar=commandImage("redbar.shp",nullptr);
    check(bar && bar->Frames==3 && pixel(gi,1,bar)==blue,"APNG command bar");
    check(cursor && pixel(gi,0,cursor,FileSystem::MOUSE_PAL)==blue,"APNG cursor");
    auto mouse=WWMouseClass::Instance;
    auto bounds=cursor->GetFrameBounds(mouse->ImageFrameIndex);
    auto surface=DSurface::Temp;
    RectangleStruct mouseArea{0,0,120,120};
    surface->FillRect(&mouseArea,0);
    auto previous=mouse->Rect1;
    mouse->Rect1={18,20,bounds.Width,bounds.Height};
    using MouseDraw=void(__thiscall*)(WWMouseClass*,Surface*,int,int);
    reinterpret_cast<MouseDraw>(0x7B93F0)(mouse,surface,10,8);
    mouse->Rect1=previous;
    auto output=static_cast<WORD*>(surface->Lock(28,28));
    const bool cursorColor=*output==blue;
    surface->Unlock();
    check(cursorColor && bounds.Width==18 && bounds.Height==20,"native cursor draw and bounds");
    auto dim=pixel(gi,0,nullptr,currentPalette,63);
    auto lit=pixel(gi,0,nullptr,currentPalette,127);
    check(lit==(red|blue) && dim!=0 && dim<lit && pixel(gi,0,nullptr,currentPalette,0)==0,"map light levels");
    check(pixel(gi,0,nullptr,currentPalette,127,500)<lit && pixel(gi,0,nullptr,currentPalette,127,1000,green)==(lit|green),"intensity and native tint");
    const auto originalLight=currentPalette->Color1;
    currentPalette->Color1={0,1000,1000};
    auto cold=pixel(gi,0,nullptr,currentPalette,127);
    currentPalette->Color1=originalLight;
    check(cold==blue && pixel(gi,0,nullptr,currentPalette,127)==lit,"light table invalidation");
    // Compare contiguous spans, exact tail hits and independent A/Z wraps.
    const auto dimBlue=pixel(webp,0,nullptr,currentPalette,63);
    auto drawer=ArtSp::ExtendedSprites::select(webp->Image,0,currentPalette,0x4e00,0);
    auto src=reinterpret_cast<BYTE*>(webp->Image)+webp->Image->AsFile()->GetFrameHeader(0).Offset;
    auto span=[&](int aLeft,int zLeft) {
        auto a=ABuffer::Instance;
        auto z=ZBuffer::Instance;
        WORD* ab=static_cast<WORD*>(a->BufferTail)-aLeft;
        WORD* zb=static_cast<WORD*>(z->BufferTail)-zLeft;
        WORD* az=ab+2;
        WORD* zz=zb+1;
        a->AdjustPointer(az);
        z->AdjustPointer(zz);
        a->Fill(127);z->Fill(0xffff);
        *az=63;*zz=0;
        WORD result[4]{};
        drawer->Blitters[0]->Blit_Copy(result,src,4,400,zb,ab,1000,0);
        for(int i=0;i<4;++i) {
            if(zb[0]!=(i==1?0:400)) return false;
            ++zb;z->AdjustPointer(zb);
        }
        return result[0]==blue && !result[1] && result[2]==dimBlue && result[3]==blue;
    };
    check(drawer && dimBlue && dimBlue<blue && span(8,8) && span(4,4) && span(2,4) &&
        span(4,1) && span(2,1),"light and depth ring boundaries");
    ABuffer::Instance->Fill(127);
    ZBuffer::Instance->Fill(0xffff);
    auto fallback=native->Image;
    ArtSp::ExtendedSprites::configure("no");
    check(!ArtSp::ExtendedSprites::active && webp->Image && webp->Image->Frames!=2 && native->Image==fallback &&
        !owns(webp->Image),"disabled restores SHP");
    check(!owns(ball->Image) && !owns(tree->Image) && replacement(gi->Cameo)==gi->Cameo && replacement(factory->DeployingAnim)==factory->DeployingAnim,"restore auxiliary SHPs");
    check(!owns(gi->Image) && gi->Image && gi->Image->IsReference() && gi->Image->Frames==744 &&
        power->Image && power->Image->IsReference() && drone->Image && drone->Image->IsReference() && !cons->Image,
        "disabled restores bodies");
    check(power->LoadBuildup() && power->Buildup->IsReference() && factory->BibShape && factory->BibShape->IsReference() &&
        !power->BibShape,"disabled restores building art");
    ArtSp::ExtendedSprites::configure("yes");
    check(owns(webp->Image) && owns(pngType->Image),"reload resources");
    auto place=[](TechnoTypeClass* type,CellStruct cell)->TechnoClass* {
        auto house=HouseClass::CurrentPlayer;
        for(auto u:TechnoClass::Array)
            if(u && u->Owner==house && u->GetTechnoType()==type && u->IsOnMap) return u;
        auto u=static_cast<TechnoClass*>(type->CreateObject(house));
        check(u && u->Unlimbo(MapClass::Instance.GetCellAt(cell)->GetCoordsWithBridge(),DirType::North),"unit placed");
        u->DiscoveredBy(house);
        u->QueueMission(Mission::Guard,true);u->NextMission();
        if(u->WhatAmI()==AbstractType::Building) static_cast<BuildingClass*>(u)->BeginMode(BStateType::Idle);
        return u;
    };
    MapClass::Instance.Reveal(HouseClass::CurrentPlayer);
    auto soldier=place(gi,{48,70});
    int normal=draw(soldier,red|blue);
    auto withDepth=draw(soldier,red|blue,0);
    const bool prevShadows=std::exchange(Game::bDrawShadow,true);
    auto shadowClear=draw(soldier,0xffff,0xffff,0xffff);
    Game::bDrawShadow=false;
    auto noShadow=draw(soldier,0xffff,0xffff,0xffff);
    Game::bDrawShadow=prevShadows;
    check(shadowClear<noShadow,"infantry native shadow");
    ArtSp::ExtendedSprites::configure("no");
    auto clear=draw(soldier,0),covered=draw(soldier,0,0);
    ArtSp::ExtendedSprites::configure("yes");
    check(withDepth==0 && covered>clear,"infantry depth matches native");
    check(normal>100,"infantry native draw");
    auto house=soldier->Owner;
    auto playerColor=[](HouseClass* h) {
        auto palette=ColorScheme::Array.GetItem(h->ColorSchemeIndex)->LightConvert;
        return static_cast<WORD*>(palette->PaletteData)[16];
    };
    auto other=HouseClass::Array.GetItem(1);
    auto firstColor=playerColor(house),secondColor=playerColor(other);
    check(firstColor!=secondColor,"two distinct player palettes");

    passiveTints[soldier->UniqueID]={ColorStruct{32,176,88},100};
    check(draw(soldier,Drawing::RGB_To_Int(32,176,88))==399,"full passive tint");
    passiveTints[soldier->UniqueID].strength=50;
    check(draw(soldier,mixBodyColor(red|blue,Drawing::RGB_To_Int(32,176,88),50))==normal,"half passive tint");
    passiveTints.erase(soldier->UniqueID);
    auto colored=draw(soldier,firstColor);
    check(colored>0 && normal+colored==399,"native owner remap");
    check(soldier->SetOwningHouse(other,false) && draw(soldier,secondColor)==colored &&
        draw(soldier,firstColor)==0 && draw(soldier,red|blue)==normal,"capture updates only masked pixels");
    auto cloakCell=MapClass::Instance.GetCellAt(soldier->GetCoords());
    cloakCell->Unshroud();cloakCell->CleanFog();
    soldier->CloakState=CloakState::Cloaked;
    ArtSp::VisibleCloak::readGlobal("no","60%");
    auto cloaked=static_cast<FootClass*>(soldier);
    check(soldier->VisualCharacter(false,nullptr)==VisualType::Hidden && !ink(cloaked),"hidden infantry");
    auto count=TacticalClass::Instance->SelectableCount;
    const bool selectable=soldier->CanBeSelectedNow();
    ArtSp::VisibleCloak::readGlobal("yes","60%");
    ArtSp::VisibleCloak::bind(gi,{});
    check(ink(cloaked)>0 && count==TacticalClass::Instance->SelectableCount &&
        soldier->CanBeSelectedNow()==selectable,"visible cloak preserves picking");
    soldier->CloakState=CloakState::Uncloaked;
    ArtSp::VisibleCloak::readGlobal("no","60%");
    check(soldier->SetOwningHouse(house,false),"restore owner");
    VisualScale::setStateFactor(soldier,1.5);
    check(draw(soldier,firstColor)>colored*1.8,"scaled owner mask");
    check(draw(soldier,red|blue)>normal*1.8,"scaled infantry native draw");
    VisualScale::setStateFactor(soldier,1.0);
    auto conscript=place(cons,{47,71});
    check(draw(conscript,green|blue)>100,"new infantry native draw");
    auto shades=static_cast<WORD*>(currentPalette->PaletteData);
    for(int i=16;i<32;++i) {
        if(draw(conscript,shades[i],0xffff,0x39e7)!=6) check(false,"native color index");
    }
    check(draw(conscript,red)==12,"near reds keep original RGB");
    check(conscript->SetOwningHouse(other,false) && draw(conscript,secondColor)==6 &&
        draw(conscript,red)==12 && conscript->SetOwningHouse(house,false),"all 16 red shades follow owner");
    check(pixel(drone,87,nullptr,currentPalette)==shades[17],"WebP red remap");
    auto scaledRed=ArtSp::ExtendedSprites::scaled(drone->Image,87,150,true);
    check(scaledRed && pixel(drone,0,scaledRed,currentPalette)==shades[17],"scaled red remap");
    auto robot=place(drone,{72,70});
    check(draw(robot,green)>100,"vehicle native draw");
    check(draw(robot,green,0)==0,"vehicle depth");
    auto bullet=ball->CreateBullet(robot,soldier,1,WarheadTypeClass::Find("AP"),8,false);
    bullet->SetWeaponType(WeaponTypeClass::Find("105mm"));
    auto at=soldier->GetCoords();at.Z+=300;
    bullet->MoveTo(at,{2,1,0});
    const int ballPixels=draw(bullet,blue);
    VisualScale::projectiles[bullet->UniqueID]=150;
    check(ballPixels>0 && draw(bullet,blue)>ballPixels*1.8,"scaled projectile native draw");
    bullet->UnInit();
    robot->IronCurtain(1000,house,false);
    // Sample the dim phase. The initial white flash clips saturated green.
    robot->IronTintStage=6;
    check(robot->IsIronCurtained() && robot->GetInvulnerabilityTintIntensity(1000)<500 &&
        draw(robot,green)<100,"iron curtain native tint");
    robot->IronCurtainTimer.Stop();
    robot->IronTintTimer.Stop();
    robot->IronTintStage=0;
    plant=static_cast<BuildingClass*>(place(power,{50,65}));
    MapClass::Instance.Reveal(HouseClass::CurrentPlayer);
    if(plant->GetImage()!=power->Image)
        check(plant->GetImage()==power->Buildup && draw(plant,red)>100,"construction native draw");
    auto where=MapClass::Instance.GetCellAt(CellStruct{56,65})->GetCoords();
    auto effect=GameCreate<AnimClass>(webp,where);
    check(effect && draw(effect,blue),"native WebP draw");
    auto anim=GameCreate<AnimClass>(pngType,where);
    check(anim && pngType->GetImage()==pngType->Image,"no SHP placeholder");
    live=anim->UniqueID;
    first=draw(anim,red);
    return 0;
}
