#include "MountedAsset.h"
#include <CCFileClass.h>
#include <MixFileClass.h>

std::vector<unsigned char> Resources::mountedBytes(const std::string& name,std::size_t limit) {
    if(name.empty() || name.size()>=MAX_PATH || name.find_first_of("/\\:")!=std::string::npos) return {};
    void* cached=nullptr;
    MixFileClass* archive=nullptr;
    int offset=0,length=0;
    if(!MixFileClass::Offset(name.c_str(),cached,archive,offset,length) || length<=0 ||
       static_cast<std::size_t>(length)>limit) return {};
    if(cached) {
        const auto* first=static_cast<const unsigned char*>(cached);
        return {first,first+length};
    }
    CCFileClass file(name.c_str());
    if(!file.Open(FileAccessMode::Read) || file.GetFileSize()!=length) return {};
    std::vector<unsigned char> data(length);
    if(file.ReadBytes(data.data(),length)!=length) return {};
    return data;
}
