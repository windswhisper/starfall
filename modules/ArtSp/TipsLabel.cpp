#include "TipsLabel.h"
#include "../../src/ActionSequence.h"
#include "../../src/ConfigText.h"
#include "../../src/PassiveRules.h"
#include "../../src/ResearchText.h"
#include <BuildingClass.h>
#include <CellClass.h>
#include <HouseClass.h>
#include <TacticalClass.h>
#include <algorithm>
#include <array>
#include <unordered_map>
#include <vector>

namespace ArtSp::TipsLabel {
namespace {
struct LabelImage {
    std::wstring text;
    std::unique_ptr<BSurface,GameDeleter> image;
};
struct Label : LabelImage {
    std::vector<PassiveRules::TooltipSegment> parts;
};
// Share identical formatted lines without retaining every value seen during a match.
std::array<LabelImage,256> dynamicImages;
std::unordered_map<TechnoTypeClass*,Label> labels;
struct LabeledUnit {
    TechnoClass* unit;
    TechnoTypeClass* type;
    Label* label;
};
std::vector<LabeledUnit> candidates;
// The constructor runs before the concrete type is ready. Resolve changes at
// draw time, when creation, conversion and deferred destruction have finished.
enum class Change { Refresh, Remove };
std::unordered_map<TechnoClass*,Change> changes;
bool rebuild=false;

Label* labelFor(TechnoTypeClass* type) {
    auto it=labels.find(type);
    return it==labels.end() ? nullptr : &it->second;
}

void updateCandidates() {
    if(rebuild) {
        for(auto unit:TechnoClass::Array) {
            if(!unit) continue;
            auto type=unit->GetTechnoType();
            if(auto label=labelFor(type)) candidates.push_back({unit,type,label});
        }
        rebuild=false;
        return;
    }
    if(changes.empty()) return;
    std::erase_if(candidates,[](const LabeledUnit& entry){return changes.contains(entry.unit);});
    const auto previousSize=candidates.size();
    for(auto [unit,change]:changes) {
        if(change==Change::Remove) continue;
        auto type=unit->GetTechnoType();
        if(auto label=labelFor(type)) candidates.push_back({unit,type,label});
    }
    changes.clear();
    if(candidates.size()>previousSize) {
        auto byCreation=[](const LabeledUnit& a,const LabeledUnit& b){return a.unit->UniqueID<b.unit->UniqueID;};
        auto added=candidates.begin()+previousSize;
        std::sort(added,candidates.end(),byCreation);
        if(previousSize && byCreation(*added,*(added-1))) std::stable_sort(candidates.begin(),candidates.end(),byCreation);
    }
}

bool visible(TechnoClass* unit,HouseClass* viewer) {
    auto cell=unit->GetCell();
    if(!cell || cell->IsFogged() || cell->IsShrouded() || unit->InWhichLayer()==Layer::Underground ||
       unit->VisualCharacter(false,nullptr)==VisualType::Hidden) return false;
    if(viewer->IsObserver() || unit->Owner==viewer) return true;
    if(unit->Disguised && !unit->IsClearlyVisibleTo(viewer)) return false;
    return unit->CloakState==CloakState::Uncloaked || (unit->Owner && viewer->IsAlliedWith(unit->Owner)) ||
        (viewer->ArrayIndex>=0 && viewer->ArrayIndex<24 && cell->Sensors_InclHouse(viewer->ArrayIndex));
}

Point2D aboveBracket(TechnoClass* unit,TechnoTypeClass* type,Point2D point) {
    if(auto building=abstract_cast<BuildingClass*>(unit)) {
        CoordStruct size{};
        type->Dimension2(&size);
        auto top=TacticalClass::CoordsToScreen({-size.X/2,size.Y/2,size.Z});
        const int depth=building->Type->GetFoundationHeight(false);
        const int halfEdge=7*depth+depth/2;
        point.X+=top.X+3+4*halfEdge;
        point.Y+=top.Y+4-2*halfEdge;
    } else point.Y-=unit->WhatAmI()==AbstractType::Infantry?27:28;
    point.Y+=type->PixelSelectionBracketDelta-4;
    return point;
}

void paint(LabelImage& label,Point2D anchor,DSurface* target,int width,int height) {
    if(!label.image) {
        const auto& mask=ResearchText::maskFor(label.text.c_str(),13);
        if(mask.alpha.empty()) return;
        label.image.reset(GameCreate<BSurface>(mask.w+8,mask.h+4));
        label.image->Fill(Drawing::RGB_To_Int(14,27,43));
        ResearchText::draw(label.text.c_str(),4,2,Drawing::RGB_To_Int(232,242,251),13,mask.w,label.image.get());
    }
    const int x=anchor.X-label.image->Width/2,y=anchor.Y-label.image->Height;
    const int left=std::max(0,x),top=std::max(0,y);
    RectangleStruct dest{left,top,std::min(width,x+label.image->Width)-left,std::min(height,y+label.image->Height)-top};
    if(dest.Width<=0 || dest.Height<=0) return;
    RectangleStruct source{left-x,top-y,dest.Width,dest.Height};
    if(target->CopyFromPart(&dest,label.image.get(),&source,false,true))
        TacticalClass::Instance->RegisterDirtyArea(dest,false);
}
}

void clear() {
    candidates.clear();
    changes.clear();
    labels.clear();
    for(auto& entry:dynamicImages) entry={};
    rebuild=false;
}
void refresh(TechnoClass* unit) {
    if(!labels.empty() && !rebuild) changes[unit]=Change::Refresh;
}
void forget(TechnoClass* unit) {
    if(!labels.empty() && !rebuild) changes[unit]=Change::Remove;
}
void readRules() {
    clear();
    for(auto type:TechnoTypeClass::Array) {
        auto raw=PassiveRules::readLiteral(type->ID,"TipsLabel");
        if(auto section=ActionSequence::mapFields.find(ConfigText::lower(type->ID));section!=ActionSequence::mapFields.end()) {
            if(auto field=section->second.find("tipslabel");field!=section->second.end()) raw=field->second;
        }
        if(raw.empty()) continue;
        if(raw.find("$(")==std::string::npos) {
            labels[type].text=ConfigText::displayText(raw);
            continue;
        }
        std::vector<PassiveRules::TooltipSegment> parts;
        if(!PassiveRules::compileUnitText(type->ID,"TipsLabel",raw,parts) ||
           std::any_of(parts.begin(),parts.end(),[](const auto& p){return p.number.expression.usesCurrentPassive();})) {
            ConfigText::configLog(std::string("[")+type->ID+"] invalid or unsupported TipsLabel formula: "+raw);
            continue;
        }
        labels[type].parts=std::move(parts);
    }
    rebuild=!labels.empty();
}
bool project(TechnoClass* unit,HouseClass* viewer,Point2D& anchor) {
    if(!unit->IsAlive || unit->Health<=0 || !unit->IsOnMap || unit->InLimbo || unit->Transporter || unit->Absorbed) return false;
    auto type=unit->GetTechnoType();
    if(!type || type->Invisible) return false;
    auto [point,nearView]=TacticalClass::Instance->CoordsToClient(unit->GetCoords());
    if(!nearView || !visible(unit,viewer)) return false;
    anchor=aboveBracket(unit,type,point);
    return true;
}
void draw(int (*lift)(DWORD)) {
    auto surface=DSurface::Temp;
    auto tactical=TacticalClass::Instance;
    auto viewer=HouseClass::CurrentPlayer;
    if(labels.empty() || !surface || !tactical || !viewer) return;
    updateCandidates();
    if(candidates.empty()) return;
    const int width=std::min(surface->GetWidth(),DSurface::ViewBounds.Width);
    const int height=std::min(surface->GetHeight(),DSurface::ViewBounds.Height);
    std::wstring text;
    for(auto [unit,type,label]:candidates) {
        if(!unit->IsAlive || unit->Health<=0 || !unit->IsOnMap || unit->InLimbo || unit->Transporter || unit->Absorbed || type->Invisible) continue;
        auto [point,nearView]=tactical->CoordsToClient(unit->GetCoords());
        if(nearView && visible(unit,viewer)) {
            auto anchor=aboveBracket(unit,type,point);
            if(lift) anchor.Y-=lift(unit->UniqueID);
            if(label->parts.empty()) {
                paint(*label,anchor,surface,width,height);
            } else if(format(text,unit,label->parts)) {
                auto& entry=dynamicImages[std::hash<std::wstring>{}(text)%dynamicImages.size()];
                if(entry.text!=text) {
                    entry.text=text;
                    entry.image.reset();
                }
                paint(entry,anchor,surface,width,height);
            }
        }
    }
}
}
