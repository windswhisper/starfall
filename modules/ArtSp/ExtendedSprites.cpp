#include "ExtendedSprites.h"
#include "TrailTexture.h"
#include "AnimatedPng.h"
#include "../../src/ConfigText.h"
#include "../../src/MountedAsset.h"
#include "../../references/libwebp/src/webp/demux.h"
#include <AnimTypeClass.h>
#include <InfantryTypeClass.h>
#include <UnitTypeClass.h>
#include <BuildingTypeClass.h>
#include <Theater.h>
#include <BulletTypeClass.h>
#include <TerrainTypeClass.h>
#include <OverlayTypeClass.h>
#include <SmudgeTypeClass.h>
#include <SuperWeaponTypeClass.h>
#include <WWMouseClass.h>
#include <CCINIClass.h>
#include <ConvertClass.h>
#include <ColorScheme.h>
#include <Blitters/Blitter.h>
#include <Drawing.h>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <shared_mutex>
#include <array>
#include <fstream>
#include <memory>
#include <list>
#include <Unsorted.h>
#include <unordered_map>

namespace ArtSp::ExtendedSprites {
namespace {
using Bytes=std::vector<BYTE>;
constexpr size_t MiB=1024*1024,limit=96*MiB;
constexpr int maxFrames=4096;
// Vanilla unit palettes store indices 16..31 as 6-bit pure red. The engine
// expands each channel by shifting left twice. Match the original bytes
// before RGB565 conversion so adjacent reds cannot acquire player colors.
constexpr auto redShades=[] {
    constexpr BYTE ramp[]={63,59,55,52,48,44,41,37,33,30,26,22,19,15,11,8};
    std::array<WORD,256> table{};
    for(int i=0;i<16;++i) table[ramp[i]<<2]=WORD(0xff00 | (16+i));
    return table;
}();
struct Frame { size_t offset,first,count; };
struct Sprite {
    // A derived frame may itself be scaled. A recycled SHP address must
    // never resolve to a cached frame of the previous image.
    inline static uint64_t nextSerial=0;
    uint64_t serial=++nextSerial;
    Bytes shp;
    std::vector<WORD> color;
    // Packed mask opacity and the native player color index for each cropped pixel.
    std::vector<WORD> remap;
    std::vector<Frame> frames;
    int w=0,h=0;
    bool matchRed=false;
    size_t maxMaskPixels=0;
    SHPStruct* shape() {return reinterpret_cast<SHPStruct*>(shp.data());}
    bool start(int width,int height,int count,size_t available) {
        if(width<1 || height<1 || width>4096 || height>4096 || count<1 || count>maxFrames) return false;
        const size_t header=sizeof(SHPStruct)+count*sizeof(SHPFrame);
        // A compressed animation's full canvas times its frame count can exceed 32 bits.
        const uint64_t totalPixels=uint64_t(width)*height*count;
        if(header+3*totalPixels+sizeof(Frame)*count>available) return false;
        const auto pixels=static_cast<size_t>(totalPixels);
        allocate(width,height,count,pixels);
        if(matchRed && available>bytes())
            maxMaskPixels=std::min(pixels,(available-bytes())/sizeof(WORD));
        return true;
    }
    void allocate(int width,int height,int count,size_t pixels) {
        const size_t header=sizeof(SHPStruct)+count*sizeof(SHPFrame);
        w=width;h=height;
        shp.reserve(header+pixels);shp.resize(header);
        color.reserve(pixels);frames.reserve(count);
        const short meta[]={0,short(w),short(h),short(count)};
        static_assert(sizeof(meta)==sizeof(SHPStruct) && sizeof(SHPFrame)==24);
        memcpy(shp.data(),meta,sizeof(meta));
    }
    void append(const BYTE* bgra,int pitch) {
        int x0=w,y0=h,x1=0,y1=0;
        for(int y=0;y<h;y++) for(int x=0;x<w;x++) if(bgra[y*pitch+x*4+3]) {
            x0=std::min(x0,x);x1=std::max(x1,x+1);
            y0=std::min(y0,y);y1=std::max(y1,y+1);
        }
        if(x1==0) {x0=y0=0;x1=y1=1;}
        SHPFrame f{};
        f.Left=short(x0);f.Top=short(y0);f.Width=short(x1-x0);f.Height=short(y1-y0);
        f.Flags=1;f.Offset=int(shp.size());
        memcpy(shp.data()+sizeof(SHPStruct)+sizeof(f)*frames.size(),&f,sizeof(f));
        frames.push_back({shp.size(),color.size(),size_t(f.Width)*f.Height});
        for(int y=y0;y<y1;++y) for(int x=x0;x<x1;++x) {
            const auto p=bgra+y*pitch+x*4;
            if(matchRed) {
                const WORD shade=(p[3] && !p[0] && !p[1])?redShades[p[2]]:0;
                if(shade || !remap.empty()) {
                    if(color.size()>=maxMaskPixels) {
                        std::vector<WORD>().swap(remap);
                        matchRed=false;
                    } else {
                        if(remap.empty()) {
                            remap.reserve(maxMaskPixels);
                            remap.resize(color.size());
                        }
                        remap.push_back(shade);
                    }
                }
            }
            shp.push_back(p[3]);
            color.push_back(WORD((p[2]>>Drawing::RedShiftRight<<Drawing::RedShiftLeft)|
                (p[1]>>Drawing::GreenShiftRight<<Drawing::GreenShiftLeft)|
                (p[0]>>Drawing::BlueShiftRight<<Drawing::BlueShiftLeft)));
        }
    }
    size_t frameCount() const {return frames.size();}
    size_t bytes() const {return shp.capacity()+(color.capacity()+remap.capacity())*2+frames.capacity()*sizeof(Frame);}
};
struct Binding {
    SHPStruct *original,*proxy;
    bool allocated;
    int end,loopEnd,mid,width,height;
};
std::unordered_map<AnimTypeClass*,Binding> bound;
struct BodyBinding {
    SHPStruct *original,*proxy;
    bool allocated;
};
struct BuildingArt {
    SHPStruct *buildup=nullptr,*bib=nullptr;
    SHPStruct *originalBuildup=nullptr,*originalBib=nullptr;
    bool loaded=false,demand=false,release=false,bibLoaded=false;
};
std::unordered_map<BuildingTypeClass*,BuildingArt> buildingArt;
bool enabled=false;
std::unordered_map<TechnoTypeClass*,BodyBinding> bodies;
std::unordered_map<std::string,std::unique_ptr<Sprite>> images;
std::unordered_map<SHPStruct*,Sprite*> shapes;
size_t used=0;

Bytes read(const std::string& name) {
    std::ifstream file(name,std::ios::binary|std::ios::ate);
    if(!file) return Resources::mountedBytes(name,32*MiB);
    const auto n=file.tellg();
    if(n<=0 || n>std::streamoff(32*MiB)) return {};
    Bytes data(static_cast<size_t>(n));
    if(!file.seekg(0).read(reinterpret_cast<char*>(data.data()),data.size())) return {};
    return data;
}
// Use the same image decoders for masks. Sample directly against the art's
// cropped rectangles, even when the mask's visible bounds are different.
struct Mask {
    Sprite& target;
    std::vector<WORD> pixels;
    size_t current=0;
    size_t frameCount() const {return current;}
    bool start(int width,int height,int count,size_t available) {
        if(width!=target.w || height!=target.h || count!=int(target.frameCount()) ||
            target.bytes()>available || target.color.size()>(available-target.bytes())/sizeof(WORD)) return false;
        pixels.resize(target.color.size());
        return true;
    }
    void append(const BYTE* bgra,int pitch) {
        const auto& rect=target.shape()->AsFile()->GetFrameHeader(int(current));
        size_t offset=target.frames[current++].first;
        for(int y=0;y<rect.Height;++y) for(int x=0;x<rect.Width;++x) {
            const auto p=bgra+(rect.Top+y)*pitch+(rect.Left+x)*4;
            const int gray=(77*p[2]+150*p[1]+29*p[0]+128)>>8;
            if(gray && p[3]) pixels[offset]=WORD((p[3]<<8) | (31-(gray>>4)));
            ++offset;
        }
    }
};
template<class Output>
bool decode(Output& sprite,const Bytes& data,bool webp,size_t available=limit-used) {
    int w=0,h=0;
    Bytes pixels;
    if(webp) {
        WebPBitstreamFeatures features{};
        if(WebPGetFeatures(data.data(),data.size(),&features)!=VP8_STATUS_OK || features.width>4096 || features.height>4096) return false;
        w=features.width;h=features.height;
        if(features.has_animation) {
            WebPData input{data.data(),data.size()};
            WebPAnimDecoderOptions options;
            if(!WebPAnimDecoderOptionsInit(&options)) return false;
            options.color_mode=MODE_BGRA;
            std::unique_ptr<WebPAnimDecoder,decltype(&WebPAnimDecoderDelete)> decoder(
                WebPAnimDecoderNew(&input,&options),WebPAnimDecoderDelete);
            WebPAnimInfo info{};
            if(!decoder || !WebPAnimDecoderGetInfo(decoder.get(),&info) ||
               !sprite.start(info.canvas_width,info.canvas_height,info.frame_count,available)) return false;
            while(WebPAnimDecoderHasMoreFrames(decoder.get())) {
                BYTE* canvas=nullptr;int timestamp=0;
                if(sprite.frameCount()>=info.frame_count || !WebPAnimDecoderGetNext(decoder.get(),&canvas,&timestamp)) return false;
                sprite.append(canvas,int(info.canvas_width)*4);
            }
            return sprite.frameCount()==info.frame_count;
        }
        pixels.resize(w*h*4);
        if(!WebPDecodeBGRAInto(data.data(),data.size(),pixels.data(),pixels.size(),w*4)) return false;
    } else {
        switch(AnimatedPng::decode(data,sprite,available)) {
        case AnimatedPng::Result::Animation: return true;
        case AnimatedPng::Result::Invalid: return false;
        case AnimatedPng::Result::Still:
            if(!png(data,w,h,pixels)) return false;
            break;
        }
    }
    if(!sprite.start(w,h,1,available)) return false;
    sprite.append(pixels.data(),w*4);
    return true;
}
void loadRemap(Sprite& target,const std::string& name) {
    auto prefix=name.substr(0,name.rfind('.'))+".remap.";
    for(bool webp:{true,false}) {
        auto path=prefix+(webp?"webp":"png");
        auto data=read(path);
        if(data.empty()) continue;
        // An explicit sidecar controls the whole image, including unmasked reds.
        std::vector<WORD>().swap(target.remap);
        Mask mask{target};
        if(decode(mask,data,webp) &&
           mask.pixels.capacity()*sizeof(WORD)<=limit-used-target.bytes()) {
            target.remap=std::move(mask.pixels);
            return;
        }
        ConfigText::configLog("ArtSp: "+path+" invalid remap mask, dimensions, frame count or memory limit; trying fallback");
    }
}
std::string field(const char* id,const char* key) {
    auto section=CCINIClass::INI_Art.GetSection(id);
    if(!section) {
        std::string upper(id);
        for(char& ch:upper) if(ch>='a' && ch<='z') ch-=32;
        if(upper!=id) section=CCINIClass::INI_Art.GetSection(upper.c_str());
    }
    if(!section) return {};
    char value[128]{};
    CCINIClass::INI_Art.ReadString(section->Name,key,"",value);
    return ConfigText::trim(value);
}
std::string imageName(SHPStruct* shape,const char* file) {
    if(shape && shape->IsReference()) {
        auto resolved=shape->AsReference()->Filename;
        if(resolved && *resolved) file=resolved;
    }
    auto name=ConfigText::lower(file);
    if(name.ends_with(".shp")) name.resize(name.size()-4);
    return name;
}
// Cache each candidate separately: the same image may satisfy an AnimType
// but have too few frames for a unit sharing its art.
Sprite* candidate(const std::string& name,bool webp,bool matchRed) {
    if(name.find_first_of("/\\:")!=std::string::npos) return nullptr;
    auto [it,fresh]=images.try_emplace(name+(matchRed?"|red":"|rgb"));
    if(!fresh) return it->second.get();
    auto data=read(name);
    if(data.empty()) return nullptr;
    auto image=std::make_unique<Sprite>();
    image->matchRed=matchRed;
    if(!decode(*image,data,webp) || image->bytes()>limit-used) {
        ConfigText::configLog("ArtSp: "+name+" invalid image or sprite memory limit; trying fallback");
        return nullptr;
    }
    if(image->shp.size()<image->shp.capacity()/2) {
        image->shp.shrink_to_fit();image->color.shrink_to_fit();image->remap.shrink_to_fit();
    }
    loadRemap(*image,name);
    used+=image->bytes();
    shapes.emplace(image->shape(),image.get());
    it->second=std::move(image);
    return it->second.get();
}
bool validFrames(TechnoTypeClass* type,int count) {
    // Keep native frame indices and the second-half shadow offset intact.
    if(type->Image && type->Image->Frames>0) return type->Image->Frames==count;
    if(!type->NoShadow && count%2) return false;
    const int available=type->NoShadow?count:count/2;
    if(type->WhatAmI()==AbstractType::InfantryType) {
        auto seq=static_cast<InfantryTypeClass*>(type)->Sequence;
        if(!seq) return false;
        for(const auto& part:seq->Sequences) {
            if(part.StartFrame<0 || part.CountFrames<=0) continue;
            if(int64_t(part.StartFrame)+part.CountFrames+7LL*std::max(0,part.FacingMultiplier)>available) return false;
        }
    } else if(type->WhatAmI()==AbstractType::UnitType) {
        auto unit=static_cast<UnitTypeClass*>(type);
        auto fits=[&](int start,int frames) {
            return start<0 || frames<=0 || int64_t(start)+int64_t(frames)*std::max(1,unit->Facings)<=available;
        };
        if(!fits(unit->StartStandFrame,unit->StandingFrames) || !fits(unit->StartWalkFrame,unit->WalkFrames) ||
           !fits(unit->StartFiringFrame,unit->FiringFrames) || available<unit->Facings) return false;
    }
    return available>=1;
}
Sprite* lookup(ObjectTypeClass* type,TechnoTypeClass* body=nullptr) {
    auto name=imageName(type->Image,type->ImageFile[0]?type->ImageFile:type->ID);
    auto art=body && type->ImageFile[0]?type->ImageFile:type->ID;
    auto generic=body?ConfigText::lower(art):name;
    const bool matchRed=body?body->Remapable:CCINIClass::INI_Art.ReadBool(art,"Remapable",false);
    for(bool webp:{true,false}) {
        for(int i=0;i<(generic==name?1:2);++i) {
            auto file=(i?generic:name)+(webp?".webp":".png");
            auto image=candidate(file,webp,matchRed);
            if(!image) continue;
            if(!body || validFrames(body,int(image->frames.size()))) return image;
            ConfigText::configLog("ArtSp: "+file+" frame count incompatible with ["+type->ID+"]; trying fallback");
        }
    }
    return nullptr;
}

// The two art sections may resolve to different theaters than the main body.
// Only borrow the auxiliary slots when a validated replacement exists.
SHPStruct* component(BuildingTypeClass* type,bool buildup) {
    auto art=type->ImageFile[0]?type->ImageFile:type->ID;
    auto key=buildup?"Buildup":"BibShape";
    auto id=field(art,key);
    if(id.empty() && buildup) id=type->BuildupFile;
    auto original=buildup?type->Buildup:type->BibShape;
    if(id.empty() && !original) return nullptr;
    auto name=imageName(original,id.c_str());
    if(name.empty() || name=="none" || name=="<none>") return nullptr;
    auto generic=id.empty()?name:imageName(nullptr,id.c_str());
    std::vector<std::string> names;
    if(!original && type->NewTheater && generic.size()>1 && generic[1]=='a' &&
       unsigned(Theater::LastTheater)<6) {
        auto variant=generic;
        variant[1]=Theater::Get(Theater::LastTheater)->Letter[0];
        names.push_back(ConfigText::lower(variant));
        variant[1]='g';
        if(names.front()!=variant) names.push_back(variant);
    }
    names.push_back(name);
    if(generic!=name) names.push_back(generic);
    for(bool webp:{true,false}) for(const auto& base:names) {
        auto file=base+(webp?".webp":".png");
        auto image=candidate(file,webp,type->Remapable);
        if(!image) continue;
        // Resolve demand-loaded SHP metadata only when replacement art exists.
        if(!original && buildup && type->DemandLoadBuildup) original=type->LoadBuildup();
        const int n=int(image->frameCount());
        if(original && original->Frames>0 ? n!=original->Frames : (n<2 || n%2)) {
            ConfigText::configLog("ArtSp: "+file+" frame count incompatible with ["+art+"] "+key+"; trying fallback");
            continue;
        }
        return image->shape();
    }
    return nullptr;
}
void bindBuilding(BuildingTypeClass* type) {
    if(buildingArt.contains(type)) return;
    BuildingArt entry;
    entry.buildup=component(type,true);
    entry.bib=component(type,false);
    if(!entry.buildup && !entry.bib) return;
    if(entry.buildup) {
        entry.originalBuildup=type->Buildup;
        entry.loaded=type->BuildupLoaded;
        entry.demand=type->DemandLoadBuildup;
        entry.release=type->FreeBuildup;
        type->Buildup=entry.buildup;
        type->BuildupLoaded=type->DemandLoadBuildup=type->FreeBuildup=false;
    }
    if(entry.bib) {
        entry.originalBib=type->BibShape;
        entry.bibLoaded=type->BibShapeLoaded;
        type->BibShape=entry.bib;
        type->BibShapeLoaded=false;
    }
    buildingArt.emplace(type,entry);
    active=true;
}
void restoreBuildings() {
    if(buildingArt.empty()) return;
    for(auto type:BuildingTypeClass::Array) {
        auto it=buildingArt.find(type);
        if(it==buildingArt.end()) continue;
        const auto& b=it->second;
        if(b.buildup && type->Buildup==b.buildup) {
            type->Buildup=b.originalBuildup;
            type->BuildupLoaded=b.loaded;
            type->DemandLoadBuildup=b.demand;
            type->FreeBuildup=b.release;
        }
        if(b.bib && type->BibShape==b.bib) {
            type->BibShape=b.originalBib;
            type->BibShapeLoaded=b.bibLoaded;
        }
    }
    buildingArt.clear();
}

// Auxiliary art stays owned by the game. Redirect only the draw, so
// foundation checks, animation timing and resource teardown see native SHPs.
std::unordered_map<SHPStruct*,SHPStruct*> replacements;
std::unordered_map<std::string,SHPStruct*> commandImages;
std::unordered_map<ObjectTypeClass*,BodyBinding> extraObjects;
SHPStruct* auxiliary(SHPStruct* original,const char* fallback,bool remap,bool fixedSize=false) {
    auto generic=imageName(nullptr,fallback);
    auto name=imageName(original,fallback);
    if(name.empty() || name=="none" || name=="<none>") return nullptr;
    for(bool webp:{true,false}) for(int i=0;i<(!generic.empty() && generic!=name?2:1);++i) {
        const auto path=(i?generic:name)+(webp?".webp":".png");
        auto sprite=candidate(path,webp,remap);
        if(!sprite) continue;
        if(original && ((original->Frames>0 && sprite->shape()->Frames!=original->Frames) ||
            (fixedSize && (original->Width!=sprite->w || original->Height!=sprite->h)))) {
            ConfigText::configLog("ArtSp: "+path+" incompatible SHP dimensions or frame count; trying fallback");
            continue;
        }
        return sprite->shape();
    }
    return nullptr;
}
void redirect(SHPStruct* shape,const char* fallback,bool remap,bool fixedSize=false) {
    if(!shape || replacements.contains(shape) || shapes.contains(shape)) return;
    if(auto image=auxiliary(shape,fallback,remap,fixedSize)) {
        replacements.emplace(shape,image);
        active=true;
    }
}
void bindAccessories(TechnoTypeClass* type) {
    const auto art=type->ImageFile[0]?type->ImageFile:type->ID;
    redirect(type->Cameo,type->CameoFile,false,true);
    redirect(type->AltCameo,type->AltCameoFile,false,true);
    if(type->WhatAmI()!=AbstractType::BuildingType) return;
    auto b=static_cast<BuildingTypeClass*>(type);
    auto layer=[&](SHPStruct* shape,const char* key) {
        if(!shape) return;
        auto id=field(art,key);
        redirect(shape,id.c_str(),type->Remapable);
    };
    layer(b->DeployingAnim,"DeployingAnim");
    layer(b->RoofDeployingAnim,"RoofDeployingAnim");
    layer(b->UnderDoorAnim,"UnderDoorAnim");
    layer(b->UnderRoofDoorAnim,"UnderRoofDoorAnim");
    layer(b->DoorAnim,"DoorAnim");
    layer(b->Rubble,"Rubble");
}
void bindObject(ObjectTypeClass* type) {
    if(!type || type->Voxel || extraObjects.contains(type)) return;
    auto kind=type->WhatAmI();
    const bool projectile=kind==AbstractType::BulletType;
    if(projectile && static_cast<BulletTypeClass*>(type)->Inviso) return;
    if(!type->Image && !projectile) return;
    const char* art=type->ImageFile[0]?type->ImageFile:type->ID;
    const bool remap=projectile && static_cast<BulletTypeClass*>(type)->FirersPalette;
    auto image=auxiliary(type->Image,art,remap);
    if(!image) return;
    if(!type->Image) {
        const auto bullet=static_cast<BulletTypeClass*>(type);
        const int frames=image->Frames/(bullet->Shadow?2:1);
        if(!frames || (bullet->Shadow && image->Frames%2) || (!bullet->NoRotate && frames<32) ||
           bullet->AnimHigh>=frames) return;
    }
    if(kind==AbstractType::OverlayType || kind==AbstractType::SmudgeType) {
        // These types also own indexed data outside ObjectTypeClass.
        replacements.emplace(type->Image,image);
    } else {
        extraObjects.emplace(type,BodyBinding{type->Image,image,type->ImageAllocated});
        type->Image=image;
        type->ImageAllocated=false;
    }
    active=true;
}
template<class T>
void restoreObjects() {
    if(extraObjects.empty()) return;
    for(auto t:T::Array) {
        auto it=extraObjects.find(t);
        if(it==extraObjects.end() || t->Image!=it->second.proxy) continue;
        t->Image=it->second.original;
        t->ImageAllocated=it->second.allocated;
    }
}

struct PixelFormat {
    int shifts[3]{Drawing::RedShiftLeft,Drawing::GreenShiftLeft,Drawing::BlueShiftLeft};
    int masks[3]{255>>Drawing::RedShiftRight,255>>Drawing::GreenShiftRight,255>>Drawing::BlueShiftRight};
    bool operator==(const PixelFormat&) const = default;
    WORD mix(WORD src,WORD dst,int a) const {
        if(a==255) return src;
        unsigned result=0;
        for(int i=0;i<3;i++) {
            int s=(src>>shifts[i])&masks[i],d=(dst>>shifts[i])&masks[i];
            result|=((s*a+d*(255-a)+127)/255)<<shifts[i];
        }
        return WORD(result);
    }
};

// Use the original uncompressed SHP scan converter for positioning, clip,
// Z gradients and row traversal. Its source bytes are our alpha plane.
struct Raster final:Blitter,PixelFormat {
    const BYTE* alpha=nullptr;
    const WORD* colors=nullptr;
    const WORD* remap=nullptr;
    const WORD* playerPalette=nullptr;
    const WORD* shades=nullptr;
    AlphaLightingRemapClass* lighting=nullptr;
    int neutral=0;
    TintStruct light{1000,1000,1000};
    BodyTint passive{};
    bool distort=false;
    WORD nativeTint=0;
    void prepare(ConvertClass* palette,unsigned flags) {
        const PixelFormat format;
        if(format!=static_cast<const PixelFormat&>(*this)) {
            static_cast<PixelFormat&>(*this)=format;
            ready.fill(false);
        }
        passive=resolveTint(palette);
        auto source=passive.source;
        playerPalette=static_cast<const WORD*>(source->PaletteData);
        lighting=nullptr;
        distort=(flags&unsigned(BlitterFlags::Warp))!=0;
        if(!(flags&unsigned(BlitterFlags::Alpha)) || !source->FullColorData ||
           source->ShadeCount<2 || source->ShadeCount>256) return;
        for(auto entry:AlphaLightingRemapClass::Array) if(entry && entry->IntensityCount==source->ShadeCount) {
            lighting=entry;
            break;
        }
        if(!lighting) return;
        shades=static_cast<const WORD*>(source->FullColorData);
        TintStruct next{1000,1000,1000};
        // The engine does not expose RTTI. Compare to an actual light
        // converter before accessing the extra LightConvertClass fields.
        auto known=LightConvertClass::Array.GetItemOrDefault(0);
        if(!known) if(auto scheme=ColorScheme::Array.GetItemOrDefault(0)) known=scheme->LightConvert;
        if(known && *reinterpret_cast<void**>(known)==*reinterpret_cast<void**>(source))
            next=static_cast<LightConvertClass*>(source)->Color1;
        if(light!=next || neutral!=source->ShadeCount/2) {
            light=next;
            neutral=source->ShadeCount/2;
            ready.fill(false);
        }
    }
    size_t count=0;
    int opacity=255;
    bool depth=false,writeZ=false;
    // Only RGB conversion depends on these tables. Read remap colors from
    // the live palette even when two houses share the same lighting.
    struct Shade {
        WORD channel[3][64];
        bool identity;
    };
    Shade tables[256];
    std::array<bool,256> ready{};
    int factor(int value,int shade) const {
        return (std::clamp(value,0,8000)*shade*256+500*neutral)/(1000*neutral);
    }
    void buildShade(int shade) {
        const int lights[]={light.Red,light.Green,light.Blue};
        auto& table=tables[shade];
        table.identity=true;
        for(int c=0;c<3;++c) {
            const int k=factor(lights[c],shade);
            table.identity&=k==256;
            for(int v=0;v<=masks[c];++v)
                table.channel[c][v]=WORD(std::min(masks[c],(v*k+128)>>8)<<shifts[c]);
        }
        ready[shade]=true;
    }
    template<bool Depth,bool Lit,bool Remap>
    void line(WORD* dst,const BYTE* src,int len,int z,WORD* zb,const WORD* ab,
              const WORD* row,WORD tint,size_t first) {
        for(int i=0;i<len;++i) {
            const int a=src[i];
            if(!a || (Depth && z>=zb[i])) continue;
            WORD color=colors[first+i];
            auto palette=playerPalette;
            if constexpr(Lit) {
                const int shade=row[std::min<int>(ab[i],255)]>>8;
                if constexpr(Remap) palette=shades+shade*256;
                if(!ready[shade]) buildShade(shade);
                const auto& table=tables[shade];
                if(!table.identity) {
                    color=table.channel[0][(color>>shifts[0])&masks[0]] |
                          table.channel[1][(color>>shifts[1])&masks[1]] |
                          table.channel[2][(color>>shifts[2])&masks[2]];
                }
            }
            if constexpr(Remap) {
                if(const WORD m=remap[first+i]) color=mix(palette[m&255],color,m>>8);
            }
            color|=tint;
            if(a==255 && opacity==255) dst[i]=color;
            else dst[i]=mix(color,dst[i],(a*opacity+127)/255);
            if constexpr(Depth) if(writeZ) zb[i]=WORD(z);
        }
    }
    void blit(void* dest,byte* src,int len,int z,WORD* zb,WORD* ab,int level,int warp,WORD tint) {
        const auto first=uintptr_t(src)-uintptr_t(alpha);
        if(len<=0 || first>=count || size_t(len)>count-first) return;
        auto dst=static_cast<WORD*>(dest);
        const bool test=depth && zb && ZBuffer::Instance;
        const auto row=lighting && ab && ABuffer::Instance?
            Lookup_Alpha_Remapper(std::clamp(level,0,2000),lighting):nullptr;
        tint|=nativeTint;

        // Both buffers wrap independently. Check the span once without
        // constructing an out-of-bounds pointer at the end of a ring.
        const auto fits=[len](const WORD* p,const void* tail) {
            return uintptr_t(p)<=uintptr_t(tail) && size_t(len)<=(uintptr_t(tail)-uintptr_t(p))/sizeof(WORD);
        };
        if(distort || passive.strength || (test && !fits(zb,ZBuffer::Instance->BufferTail)) ||
           (row && (!fits(ab,ABuffer::Instance->BufferTail) || masks[0]>63 || masks[1]>63 || masks[2]>63))) {
            specialLine(dst,src,len,z,zb,ab,row,tint,first,test,warp);
            return;
        }
        auto dispatch=[&]<bool Depth,bool Lit>() {
            if(remap) line<Depth,Lit,true>(dst,src,len,z,zb,ab,row,tint,first);
            else line<Depth,Lit,false>(dst,src,len,z,zb,ab,row,tint,first);
        };
        if(test) {
            if(row) dispatch.operator()<true,true>();
            else dispatch.operator()<true,false>();
        } else {
            if(row) dispatch.operator()<false,true>();
            else dispatch.operator()<false,false>();
        }
    }
    void specialLine(WORD* dst,const BYTE* src,int len,int z,WORD* zb,WORD* ab,
                     const WORD* row,WORD tint,size_t first,bool test,int warp) const {
        if(!distort || warp<=-len || warp>=len) warp=0;
        int last=-1,scale[3]{};
        bool change=false;
        const WORD* palette=playerPalette;
        for(int i=0;i<len;++i) {
            if(src[i] && (!test || z<*zb)) {
                auto color=colors[first+i];
                if(row) {
                    const int shade=row[std::min<int>(*ab,255)]>>8;
                    if(last!=shade) {
                        last=shade;
                        palette=shades+shade*256;
                        scale[0]=factor(light.Red,shade);scale[1]=factor(light.Green,shade);scale[2]=factor(light.Blue,shade);
                        change=scale[0]!=256 || scale[1]!=256 || scale[2]!=256;
                    }
                    if(change) {
                        unsigned result=0;
                        for(int c=0;c<3;++c) {
                            const int v=(color>>shifts[c])&masks[c];
                            result|=std::min(masks[c],(v*scale[c]+128)>>8)<<shifts[c];
                        }
                        color=WORD(result);
                    }
                }
                if(remap && remap[first+i]) {
                    const WORD shade=remap[first+i];
                    color=mix(palette[shade&255],color,shade>>8);
                }
                if(tint) color|=tint;
                else if(passive.strength) {
                    unsigned result=0;
                    for(int c=0;c<3;++c) {
                        const int v=(color>>shifts[c])&masks[c],t=(passive.color>>shifts[c])&masks[c];
                        result|=((v*(100-passive.strength)+t*passive.strength+50)/100)<<shifts[c];
                    }
                    color=WORD(result);
                }
                const int behind=i+warp;
                const WORD background=dst[behind>=0 && behind<len?behind:i];
                dst[i]=mix(color,background,(src[i]*opacity+127)/255);
                if(test && writeZ) *zb=WORD(z);
            }
            if(test) {++zb;ZBuffer::Instance->AdjustPointer(zb);}
            if(row) {++ab;ABuffer::Instance->AdjustPointer(ab);}
        }
    }
    void Blit_Copy(void* d,byte* s,int n,int z,WORD* zb,WORD* a,int l,int w) override {blit(d,s,n,z,zb,a,l,w,0);}
    void Blit_Copy_Tinted(void* d,byte* s,int n,int z,WORD* zb,WORD* a,int l,int w,WORD t) override {blit(d,s,n,z,zb,a,l,w,t);}
    void Blit_Move(void* d,byte* s,int n,int z,WORD* zb,WORD* a,int l,int w) override {blit(d,s,n,z,zb,a,l,w,0);}
    void Blit_Move_Tinted(void* d,byte* s,int n,int z,WORD* zb,WORD* a,int l,int w,WORD t) override {blit(d,s,n,z,zb,a,l,w,t);}
};
// The software cursor saves the covered rectangle, then draws raw indexed
// pixels without going through CC_Draw_Shape. Use the replacement's cropped
// bounds for both passes, keeping the original canvas and hotspot.
std::atomic<SHPStruct*> mouseSource=nullptr;
std::shared_mutex mouseLock;
Sprite* mouseSprite=nullptr;
void setMouse(SHPStruct* shape) {
    std::unique_lock guard(mouseLock);
    mouseSprite=shape?shapes.at(replacements.at(shape)):nullptr;
    mouseSource.store(shape);
}
bool drawMouse(Surface* dest,const WWMouseClass* mouse,int x,int y) {
    if(!mouse->Image || mouse->Image!=mouseSource.load() || dest->GetBytesPerPixel()!=2) return false;
    std::shared_lock guard(mouseLock);
    const int index=mouse->ImageFrameIndex;
    if(!mouseSprite || mouse->Image!=mouseSource.load() || index<0 || size_t(index)>=mouseSprite->frames.size()) return false;
    const auto& bounds=mouseSprite->shape()->AsFile()->GetFrameHeader(index);
    const auto& f=mouseSprite->frames[index];
    x+=mouse->Rect1.X;y+=mouse->Rect1.Y;
    // A cursor change can race a scenario switch. Never draw outside the
    // region actually saved for restoring the background.
    const int x0=std::max(0,-x),y0=std::max(0,-y);
    const int x1=std::min({int(bounds.Width),mouse->Rect1.Width,dest->GetWidth()-x});
    const int y1=std::min({int(bounds.Height),mouse->Rect1.Height,dest->GetHeight()-y});
    if(x0>=x1 || y0>=y1) return true;
    auto ptr=static_cast<BYTE*>(dest->Lock(x+x0,y+y0));
    if(!ptr) return false;
    const int pitch=dest->GetPitch();
    const PixelFormat painter;
    for(int j=y0;j<y1;++j,ptr+=pitch) {
        auto row=reinterpret_cast<WORD*>(ptr);
        for(int i=x0;i<x1;++i) {
            auto at=j*bounds.Width+i;
            if(auto alpha=mouseSprite->shp[f.offset+at])
                row[i-x0]=painter.mix(mouseSprite->color[f.first+at],row[i-x0],alpha);
        }
    }
    dest->Unlock();
    return true;
}
// Scaled SHPs are borrowed by the native draw (including its shadow pass).
// Never evict an entry returned in this frame. Older entries are LRU victims.
constexpr size_t resizeLimit=12*MiB,resizeEntries=512;
struct ScaleKey {
    uint64_t source;
    int frame,percent;
    bool pair;
    bool operator==(const ScaleKey&) const = default;
};
struct ScaleHash {
    size_t operator()(const ScaleKey& k) const {
        const size_t id=size_t(k.source)^size_t(k.source>>32);
        return (id*2654435761u) ^ (size_t(k.frame)*2246822519u) ^ (size_t(k.percent)*3266489917u) ^ size_t(k.pair);
    }
};
struct ScaledFrame {
    ScaleKey key;
    Sprite image;
    int lastUse;
};
struct ScaleCache {
    using Queue=std::list<ScaledFrame>;
    Queue recent;
    std::unordered_map<ScaleKey,Queue::iterator,ScaleHash> index;
    size_t bytes=0,pinned=0;
    int current=-1;

    SHPStruct* find(const ScaleKey& key) {
        if(current!=Unsorted::CurrentFrame) {
            current=Unsorted::CurrentFrame;
            pinned=0;
        }
        const auto it=index.find(key);
        if(it==index.end()) return nullptr;
        const auto node=it->second;
        if(node->lastUse!=current) {
            node->lastUse=current;
            pinned+=node->image.bytes();
        }
        if(node!=recent.begin()) recent.splice(recent.begin(),recent,node);
        return node->image.shape();
    }
    bool makeRoom(size_t required,const Sprite& source) {
        // A request that cannot fit this frame must not flush the useful set.
        if(required>resizeLimit-pinned) return false;
        while(bytes+required>resizeLimit || recent.size()>=resizeEntries) {
            auto& old=recent.back();
            if(old.lastUse==current || &old.image==&source) return false;
            bytes-=old.image.bytes();
            shapes.erase(old.image.shape());
            index.erase(old.key);
            recent.pop_back();
        }
        return true;
    }
    SHPStruct* insert(const ScaleKey& key,Sprite&& image) {
        auto& node=recent.emplace_front(ScaledFrame{key,std::move(image),current});
        const auto amount=node.image.bytes();
        bytes+=amount;
        pinned+=amount;
        index.emplace(key,recent.begin());
        auto result=node.image.shape();
        shapes.emplace(result,&node.image);
        return result;
    }
    void clear() {
        for(auto& node:recent) shapes.erase(node.image.shape());
        index.clear();
        recent.clear();
        bytes=pinned=0;
        current=-1;
    }
} scaleCache;

// Generate only the cropped rectangle. The original canvas still determines
// the hotspot and the native body/shadow offsets.
void resizePixels(Sprite& image,Sprite& source,int index,const SHPFrame& out) {
    const auto& in=source.frames[index];
    const auto& rect=source.shape()->AsFile()->GetFrameHeader(index);
    const auto first=image.color.size();
    const size_t count=size_t(out.Width)*out.Height;
    image.frames.push_back({image.shp.size(),first,count});
    image.shp.resize(image.shp.size()+count);
    image.color.resize(first+count);
    if(!source.remap.empty()) image.remap.resize(first+count);

    // Both axes use the same nearest-neighbor rounding as the original path.
    // Calculate each column once instead of dividing for every pixel.
    uint16_t columns[4096];
    for(int x=0;x<out.Width;++x) columns[x]=uint16_t(x*rect.Width/out.Width);
    for(int y=0;y<out.Height;++y) {
        const auto row=(y*rect.Height/out.Height)*rect.Width;
        const auto dst=y*out.Width;
        for(int x=0;x<out.Width;++x) {
            const size_t i=row+columns[x];
            image.shp[out.Offset+dst+x]=source.shp[in.offset+i];
            image.color[first+dst+x]=source.color[in.first+i];
            if(!source.remap.empty()) image.remap[first+dst+x]=source.remap[in.first+i];
        }
    }
}
}
Bytes readAsset(const std::string& name) {return read(name);}
bool decodeTexture(Tracers::Texture& image,const Bytes& bytes,bool webp) {
    return decode(image,bytes,webp,image.budget);
}
SHPStruct* scaled(SHPStruct* shape,int frame,int percent,bool pair) {
    if(percent<=0 || percent==100 || percent>100000) return nullptr;
    auto entry=shapes.find(shape);
    if(entry==shapes.end() || frame<0 || size_t(frame)>=entry->second->frames.size()) return nullptr;
    auto& source=*entry->second;
    const ScaleKey key{source.serial,frame,percent,pair};
    if(auto result=scaleCache.find(key)) return result;

    auto size=[percent](int n) {return int((int64_t(n)*percent+50)/100);};
    const int w=std::max(1,size(source.w)),h=std::max(1,size(source.h));
    if(w>4096 || h>4096) return nullptr;
    const int slots=pair?2:1;
    SHPFrame rects[2]{};
    size_t pixels=0;
    for(int slot=0;slot<slots;++slot) {
        const int index=frame+slot*(shape->Frames/2);
        if(index>=shape->Frames || !source.frames[index].count) continue;
        const auto& in=shape->AsFile()->GetFrameHeader(index);
        auto& out=rects[slot];
        out.Left=short(std::min(w-1,size(in.Left)));
        out.Top=short(std::min(h-1,size(in.Top)));
        out.Width=short(std::max(1,size(in.Left+in.Width)-out.Left));
        out.Height=short(std::max(1,size(in.Top+in.Height)-out.Top));
        pixels+=size_t(out.Width)*out.Height;
    }
    const size_t required=sizeof(SHPStruct)+slots*(sizeof(SHPFrame)+sizeof(Frame))+
        pixels*(source.remap.empty()?3:5);
    if(!scaleCache.makeRoom(required,source)) return nullptr;
    Sprite image;
    image.allocate(w,h,slots,pixels);
    if(!source.remap.empty()) image.remap.reserve(pixels);
    for(int slot=0;slot<slots;++slot) {
        auto& out=rects[slot];
        if(!out.Width) {
            image.frames.push_back({});
            continue;
        }
        out.Flags=1;out.Offset=int(image.shp.size());
        memcpy(image.shp.data()+sizeof(SHPStruct)+slot*sizeof(SHPFrame),&out,sizeof(out));
        resizePixels(image,source,frame+slot*(shape->Frames/2),out);
    }
    if(image.bytes()>resizeLimit-scaleCache.bytes) return nullptr;
    return scaleCache.insert(key,std::move(image));
}
DEFINE_HOOK(0x69E7E0,SF_ExtendedCursorBounds,5) {
    auto source=R->ECX<SHPStruct*>();
    if(!source || source!=mouseSource.load()) return 0;
    std::shared_lock guard(mouseLock);
    auto index=R->Stack<int>(8);
    if(!mouseSprite || source!=mouseSource.load() || index<0 || size_t(index)>=mouseSprite->frames.size()) return 0;
    const auto& h=mouseSprite->shape()->AsFile()->GetFrameHeader(index);
    auto result=R->Stack<RectangleStruct*>(4);
    *result={h.Left,h.Top,h.Width,h.Height};
    R->EAX(result);
    return 0x69E826;
}
DEFINE_HOOK(0x7B941E,SF_ExtendedCursor,6) {
    if(!mouseSource.load()) return 0;
    return drawMouse(R->Stack<Surface*>(0x4C),R->EAX<WWMouseClass*>(),R->Stack<int>(0x50),R->Stack<int>(0x54))?0x7B9528:0;
}
SHPStruct* replacement(SHPStruct* source) {
    if(!source || replacements.empty()) return source;
    auto it=replacements.find(source);
    return it==replacements.end()?source:it->second;
}
SHPStruct* commandImage(const std::string& name,SHPStruct* original) {
    if(!enabled || name.empty()) return nullptr;
    auto [it,fresh]=commandImages.try_emplace(name);
    if(fresh) {
        auto result=auxiliary(original,name.c_str(),false,true);
        if(result && result->Frames>=3) {it->second=result;active=true;}
    }
    return it->second;
}
bool owns(SHPStruct* shape) {return shapes.contains(shape);}
ConvertClass* select(SHPStruct* shape,int index,ConvertClass* original,unsigned flags,int tint) {
    auto found=shapes.find(shape);
    if(found==shapes.end() || !original || original->BytesPerPixel!=2 || index<0 ||
       size_t(index)>=found->second->frames.size() || (flags&unsigned(BlitterFlags::Darken))) return nullptr;
    const auto& sprite=*found->second;
    auto& frame=sprite.frames[index];
    // CC_Draw_Shape consumes a palette synchronously. Never edit a shared
    // palette used by the engine, Phobos or a subsequent native sprite.
    static Raster raster;
    alignas(ConvertClass) static BYTE copy[sizeof(ConvertClass)];
    memcpy(copy,original,sizeof(copy));
    auto palette=reinterpret_cast<ConvertClass*>(copy);
    for(auto& blitter:palette->Blitters) blitter=&raster;
    raster.alpha=sprite.shp.data()+frame.offset;
    raster.colors=sprite.color.data()+frame.first;
    // Resolve the color from this draw (owner, disguise, capture), never
    // from a previously rendered instance sharing the same image.
    raster.prepare(original,flags);
    raster.nativeTint=WORD(tint);
    raster.remap=raster.playerPalette && !sprite.remap.empty()?sprite.remap.data()+frame.first:nullptr;
    raster.count=frame.count;
    raster.opacity=255-int(flags&6)*32;
    // The native plain blitter treats 0x1000..0x3000 as depth reads and
    // 0x4000..0x7000 as read/write. Unit draws often combine Flat with Z.
    raster.writeZ=(flags&unsigned(BlitterFlags::ZReadWrite))!=0;
    raster.depth=(flags&unsigned(BlitterFlags::ZRead|BlitterFlags::ZReadWrite))!=0;
    return palette;
}
void bindBody(TechnoTypeClass* type) {
    if(!enabled || !type) return;
    const auto kind=type->WhatAmI();
    bindAccessories(type);
    if(kind==AbstractType::BuildingType) bindBuilding(static_cast<BuildingTypeClass*>(type));
    if(type->Voxel || bodies.contains(type)) return;
    if(kind!=AbstractType::InfantryType && kind!=AbstractType::UnitType && kind!=AbstractType::BuildingType) return;
    auto image=lookup(type,type);
    if(!image) return;
    // Let native logic choose the sequence, damage state, direction and shadow.
    auto proxy=image->shape();
    bodies.emplace(type,BodyBinding{type->Image,proxy,type->ImageAllocated});
    type->Image=proxy;
    type->ImageAllocated=false;
    active=true;
}
void reset() {
    setMouse(nullptr);
    enabled=false;
    restoreBuildings();
    restoreObjects<BulletTypeClass>();
    restoreObjects<TerrainTypeClass>();
    extraObjects.clear();replacements.clear();commandImages.clear();
    if(!bodies.empty()) for(auto type:TechnoTypeClass::Array) {
        auto it=bodies.find(type);
        if(it==bodies.end() || type->Image!=it->second.proxy) continue;
        type->Image=it->second.original;
        type->ImageAllocated=it->second.allocated;
    }
    bodies.clear();
    if(!bound.empty()) for(auto type:AnimTypeClass::Array) {
        auto it=bound.find(type);
        if(it==bound.end() || type->Image!=it->second.proxy) continue;
        const auto& b=it->second;
        type->Image=b.original;type->ImageAllocated=b.allocated;
        type->End=b.end;type->LoopEnd=b.loopEnd;
        type->MiddleFrameIndex=b.mid;type->MiddleFrameWidth=b.width;type->MiddleFrameHeight=b.height;
    }
    scaleCache.clear();
    bound.clear();shapes.clear();images.clear();used=0;active=false;
}
void configure(const std::string& value) {
    auto setting=ConfigText::lower(ConfigText::trim(value));
    if(setting!="yes" && setting!="true" && setting!="1") {reset();return;}
    for(auto type:AnimTypeClass::Array) {
        if(!type || type->Tiled || bound.contains(type)) continue;
        auto image=lookup(type);
        if(!image) continue;
        auto proxy=image->shape();
        // Borrow the shared proxy. Native teardown must not free its backing store.
        bound.emplace(type,Binding{type->Image,proxy,type->ImageAllocated,type->End,type->LoopEnd,
            type->MiddleFrameIndex,type->MiddleFrameWidth,type->MiddleFrameHeight});
        type->Image=proxy;type->ImageAllocated=false;
        const int count=proxy->Frames;
        if(field(type->ID,"End").empty()) type->End=count;
        if(field(type->ID,"LoopEnd").empty()) type->LoopEnd=type->End;
        type->MiddleFrameIndex=count/2;type->MiddleFrameWidth=image->w;type->MiddleFrameHeight=image->h;
    }
    enabled=true;
    for(auto type:TechnoTypeClass::Array) bindBody(type);
    for(auto type:BulletTypeClass::Array) bindObject(type);
    for(auto type:TerrainTypeClass::Array) bindObject(type);
    for(auto type:OverlayTypeClass::Array) bindObject(type);
    for(auto type:SmudgeTypeClass::Array) bindObject(type);
    for(auto type:SuperWeaponTypeClass::Array) if(type)
        redirect(type->SidebarImage,type->SidebarImageFile,false,true);
    if(auto mouse=WWMouseClass::Instance) {
        redirect(mouse->Image,"mouse",false,true);
        if(replacements.contains(mouse->Image)) setMouse(mouse->Image);
    }
    active=active || !bound.empty() || !bodies.empty() || !buildingArt.empty();
}
}
