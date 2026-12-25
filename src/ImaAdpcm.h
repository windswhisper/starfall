#pragma once
#include <algorithm>
#include <cstdint>
#include <span>
#include <vector>

namespace WaveAudio {
// Microsoft IMA ADPCM blocks in both WAV files and the game's sound bank.
// Each channel starts with a signed predictor. Stereo alternates four-byte groups.
inline std::vector<uint8_t> decodeIMA(std::span<const uint8_t> data,unsigned block,unsigned channels) {
    static constexpr int steps[]={
        7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,
        88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,
        544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,
        2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,
        9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
    static constexpr int changes[]={-1,-1,-1,-1,2,4,6,8};
    if(!channels || channels>2 || block<4*channels || block>65536) return {};
    std::vector<uint8_t> pcm;
    pcm.reserve(data.size()*4);
    for(size_t start=0;start<data.size();start+=block) {
        const size_t length=std::min<size_t>(block,data.size()-start);
        if(length<4*channels) break;
        const auto p=data.data()+start;
        const size_t frames=1+(length-4*channels)/(channels==2?8:1)*(channels==2?8:2);
        const size_t base=pcm.size();
        pcm.resize(base+frames*channels*2);
        for(unsigned c=0;c<channels;++c) {
            int value=static_cast<short>(p[c*4]|p[c*4+1]<<8),index=p[c*4+2];
            if(index>88) return {};
            for(size_t f=0;f<frames;++f) {
                if(f) {
                    const size_t i=f-1;
                    const int code=(p[4*channels+(i/8)*4*channels+4*c+(i%8)/2]>>(4*(i%2)))&15;
                    const int s=steps[index];
                    int d=(s>>3)+((code&1)?s>>2:0)+((code&2)?s>>1:0)+((code&4)?s:0);
                    value=std::clamp(value+((code&8)?-d:d),-32768,32767);
                    index=std::clamp(index+changes[code&7],0,88);
                }
                const size_t at=base+(f*channels+c)*2;
                pcm[at]=static_cast<uint8_t>(value);
                pcm[at+1]=static_cast<uint8_t>(value>>8);
            }
        }
    }
    return pcm;
}
}
