// Writes the four ambient omen clips as stereo 16-bit WAV files so a human
// can listen and tune them without loading the game's 1 GiB world assets.
#include "god-omen-audio.hpp"
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {
void put16(std::ofstream& out,std::uint16_t value) {
    const char bytes[2]{char(value&0xff),char((value>>8)&0xff)};
    out.write(bytes,2);
}
void put32(std::ofstream& out,std::uint32_t value) {
    const char bytes[4]{char(value&0xff),char((value>>8)&0xff),
                        char((value>>16)&0xff),char((value>>24)&0xff)};
    out.write(bytes,4);
}
bool writeWav(const std::filesystem::path& path,const omen::Clip& clip) {
    std::ofstream out(path,std::ios::binary);
    if(!out)return false;
    const std::uint32_t dataBytes=std::uint32_t(clip.stereo.size()*2);
    out.write("RIFF",4);put32(out,36+dataBytes);out.write("WAVE",4);
    out.write("fmt ",4);put32(out,16);put16(out,1);put16(out,2);
    put32(out,std::uint32_t(clip.rate));put32(out,std::uint32_t(clip.rate*4));
    put16(out,4);put16(out,16);
    out.write("data",4);put32(out,dataBytes);
    for(float sample:clip.stereo) {
        const double scaled=std::clamp(double(sample),-1.0,1.0)*32767.0;
        put16(out,std::uint16_t(std::int16_t(std::lround(scaled))));
    }
    return bool(out);
}
}

int main(int argc,char** argv) {
    const std::filesystem::path folder=argc>1?argv[1]:"omen-preview";
    std::filesystem::create_directories(folder);
    struct Entry {omen::Kind kind;const char* name;double strength;double pan;std::uint32_t salt;};
    const Entry entries[]={
        {omen::Kind::NearDrag,"01-near-drag.wav",0.80,-0.45,1},
        {omen::Kind::DistantSnap,"02-distant-snap.wav",0.40,0.35,2},
        {omen::Kind::WatchedBreath,"03-watched-breath.wav",0.50,-0.25,3},
        {omen::Kind::DistantCry,"04-distant-cry.wav",0.28,0.30,4},
    };
    for(const auto& entry:entries) {
        const auto clip=omen::makeClip(entry.kind,entry.pan,entry.strength,entry.salt);
        const auto path=folder/entry.name;
        if(clip.frames<=0 || !writeWav(path,clip)) {
            std::cerr<<"Could not write "<<path.string()<<"\n";
            return 1;
        }
        std::cout<<path.string()<<"  "<<double(clip.frames)/clip.rate<<" s  strength "<<entry.strength<<"  pan "<<entry.pan<<"\n";
    }
    return 0;
}
