#pragma once

class TechnoClass;

namespace ArtSp::TipsLabel {
void readRules();
void clear();
void refresh(TechnoClass* unit);
void forget(TechnoClass* unit);
void draw();
}
