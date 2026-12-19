#pragma once
#include "god-omen.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// Procedural stereo clips for the four ambient omen kinds. Each kind has its
// own duration and shape so the player can tell a near drag from a far snap,
// a watching breath or a distant cry. No external audio assets are used.
namespace omen {

inline double safePan(double pan) {
    if(!std::isfinite(pan))return 0.0;
    return std::clamp(pan,-1.0,1.0);
}

struct Clip {
    int rate=24000;
    int frames=0;
    std::vector<float> stereo;
};

// Build a short linear fade from the next unplayed sample so cutting an omen
// clip on a quiet transition does not leave a hard step/click. Returns an
// empty vector when the clip is already finished or has invalid channels.
inline std::vector<float> fadeOutTail(const std::vector<float>& stereo,std::size_t position,
    int channels,int frames=120) {
    if(channels<=0 || frames<=0 || position+std::size_t(channels)>stereo.size())return {};
    const std::size_t ch=std::size_t(channels);
    if(position%ch!=0)return {};
    const std::size_t available=(stereo.size()-position)/ch;
    const std::size_t count=std::min(available,std::size_t(frames));
    std::vector<float> tail(count*ch);
    for(std::size_t i=0;i<count;i++) {
        // Start the fade at full amplitude so the cut joins the last played
        // sample without a step, and end on zero.
        const float gain=count>1?1.0f-float(i)/float(count-1):0.0f;
        for(std::size_t c=0;c<ch;c++)
            tail[i*ch+c]=stereo[position+i*ch+c]*gain;
    }
    return tail;
}

inline Clip makeClip(Kind kind,double pan,double strength,std::uint32_t salt=0) {
    Clip clip;
    if(kind==Kind::None)return clip;
    double duration=3.0;
    switch(kind) {
    case Kind::NearDrag: duration=2.6; break;
    case Kind::DistantSnap: duration=0.55; break;
    case Kind::WatchedBreath: duration=2.2; break;
    case Kind::DistantCry: duration=2.8; break;
    case Kind::None: break;
    default: return clip; // Unknown kind values must not occupy the omen slot.
    }
    clip.frames=int(duration*clip.rate);
    clip.stereo.resize(std::size_t(clip.frames)*2);
    constexpr double Pi=3.14159265358979323846;
    const double p=safePan(pan);
    const double gain=std::isfinite(strength)?std::clamp(strength,0.0,1.0):0.0;
    const double left=0.70-p*0.27,right=0.70+p*0.27;
    std::uint32_t state=247621u+(salt+1u)*0x9e3779b9u;
    double low=0,grain=0,phase=0;
    for(int i=0;i<clip.frames;i++) {
        const double t=double(i)/clip.rate;
        const double u=std::min(1.0,t/duration);
        state=1664525u*state+1013904223u;
        const double white=double(state>>16)/32768.0-1.0;
        low=0.987*low+0.013*white;
        grain=0.83*grain+0.17*white;
        double sampleValue=0.0;
        switch(kind) {
        case Kind::NearDrag: {
            // Heavy wet drag close by: low pulsing rasp with slow attack.
            phase+=2*Pi*(36.0-9.0*u+4.0*std::sin(t*2.7))/clip.rate;
            const double rasp=0.22+0.78*std::pow(std::sin(t*7.3+t*t*1.4),2);
            const double pulse=std::sin(phase)+0.34*std::sin(phase*2.013+0.8*low)+0.16*std::sin(phase*5.07+grain*4);
            const double env=std::min(t/0.18,1.0)*std::pow(1.0-u,2.0);
            sampleValue=gain*env*(0.10*pulse+rasp*(0.24*low+0.040*grain));
            break;
        }
        case Kind::DistantSnap: {
            // Short dry crack, quieter and faster than the other cues.
            const double hp=white-low;
            const double crack=hp*std::exp(-t*32.0);
            const double body=std::sin(2*Pi*(310.0*t-190.0*t*t))*std::exp(-t*17.0);
            const double env=std::min(t/0.004,1.0);
            sampleValue=gain*env*(0.15*crack+0.20*body);
            break;
        }
        case Kind::WatchedBreath: {
            // Soft held breath while the player is being watched.
            const double swell=std::sin(Pi*u);
            const double flutter=0.72+0.28*std::pow(std::sin(t*4.2),2);
            sampleValue=gain*swell*swell*(1.00*low*flutter+0.140*grain*flutter);
            break;
        }
        case Kind::DistantCry: {
            // Long borrowed-sounding wail far away, falling slightly.
            phase+=2*Pi*(228.0-30.0*u+13.0*std::sin(t*3.1)+4.0*std::sin(t*8.7))/clip.rate;
            const double tremolo=0.78+0.22*std::sin(t*5.4);
            const double env=std::min(t/0.55,1.0)*std::pow(1.0-u,1.5);
            sampleValue=gain*tremolo*env*(0.185*std::sin(phase)+0.058*std::sin(phase*2.006+0.8)+0.014*low);
            break;
        }
        case Kind::None: break;
        }
        const float sample=float(std::clamp(sampleValue,-0.85,0.85));
        clip.stereo[std::size_t(i)*2]=float(double(sample)*left);
        clip.stereo[std::size_t(i)*2+1]=float(double(sample)*right);
    }
    return clip;
}

}  // namespace omen
