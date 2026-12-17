#pragma once
#include <string>
#include <vector>
struct SHPStruct;
class TechnoTypeClass;
class ConvertClass;
namespace ArtSp::ExtendedSprites {
inline bool active=false;
struct BodyTint {ConvertClass* source; unsigned short color; int strength;};
BodyTint resolveTint(ConvertClass* palette);
void reset();
void bindBody(TechnoTypeClass* type);
void configure(const std::string& value);
SHPStruct* scaled(SHPStruct* shape,int frame,int percent,bool pair=false);
SHPStruct* replacement(SHPStruct* source);
SHPStruct* commandImage(const std::string& name,SHPStruct* original);
bool owns(SHPStruct* shape);
ConvertClass* select(SHPStruct* shape,int frame,ConvertClass* original,unsigned flags,int tint);
bool png(const std::vector<unsigned char>& bytes,int& w,int& h,std::vector<unsigned char>& bgra);
}
