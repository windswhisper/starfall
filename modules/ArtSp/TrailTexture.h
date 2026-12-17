#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ArtSp::Tracers {
struct Texture {
    int width=0,height=0;
    size_t budget=0;
    std::vector<unsigned char> pixels; // Full BGRA canvases, including transparent margins.
    size_t frameCount() const {return pixels.size()/(4*width*height);}
    bool start(int w,int h,int frames,size_t available);
    void append(const unsigned char* bgra,int pitch);
};
std::shared_ptr<const Texture> loadTexture(const std::string& name);
void clearTextures();
}
namespace ArtSp::ExtendedSprites {
std::vector<unsigned char> readAsset(const std::string& name);
bool decodeTexture(Tracers::Texture& image,const std::vector<unsigned char>& bytes,bool webp);
}
