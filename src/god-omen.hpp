#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

// Portable ambient omen cues for "god." (internal name: witness).
// The game still owns audio playback; this module only decides when a cue
// happens, which kind it is, and its stereo pan and strength.
namespace omen {

enum class Kind : std::uint8_t { None, NearDrag, DistantSnap, WatchedBreath, DistantCry };

struct Cue {
    Kind kind=Kind::None;
    double pan=0.0;
    double strength=0.0;
};

struct Input {
    bool active=false;   // "god." is stalking and audible in the current mode
    bool watched=false;  // the player currently has "god." in view
    double range=0.0;    // distance in body-scale units, like the stalk range checks
    double pan=0.0;      // lateral direction of "god." from the player, -1 left .. 1 right
};

class Director {
public:
    explicit Director(std::uint64_t seed=0x6f6d656e73ULL) {
        reset(seed);
    }

    void reset(std::uint64_t seed=0x6f6d656e73ULL) {
        state_=seed?seed:0x6f6d656e73ULL;
        cooldown_=0.0;
        wasActive_=false;
        justStopped_=false;
        last_=Kind::None;
    }

    double cooldown() const {return cooldown_;}
    Kind last() const {return last_;}
    // True for the single tick where an active stalk becomes quiet, so the
    // game can cut an omen clip that is still playing.
    bool justStopped() const {return justStopped_;}

    std::optional<Cue> tick(double dt,const Input& in) {
        justStopped_=false;
        if(!(dt>0.0) || !std::isfinite(dt))return std::nullopt;
        if(!in.active) {
            if(wasActive_)justStopped_=true;
            wasActive_=false;
            cooldown_=0.0;
            return std::nullopt;
        }
        if(!std::isfinite(in.range) || in.range<3.0 || in.range>64.0) {
            cooldown_=std::max(0.0,cooldown_-dt);
            return std::nullopt;
        }
        if(!wasActive_) {
            wasActive_=true;
            cooldown_=3.5+3.5*next01();
            return std::nullopt;
        }
        cooldown_=std::max(0.0,cooldown_-dt);
        if(cooldown_>0.0)return std::nullopt;
        const auto cue=choose(in);
        if(cue.kind==Kind::None) {
            cooldown_=1.0;
            return std::nullopt;
        }
        last_=cue.kind;
        cooldown_=5.0+6.0*next01();
        return cue;
    }

private:
    static double safePan(double pan) {
        if(!std::isfinite(pan))return 0.0;
        return std::clamp(pan,-1.0,1.0);
    }

    Cue choose(const Input& in) {
        // The game only counts "god." as watched within 20 body scales. Treat a
        // watched flag beyond that range as not watched so the distance cues
        // still play instead of going silent.
        const bool watched=in.watched && in.range<=20.0;
        Kind options[4];
        int count=0;
        if(!watched && in.range<14.0) options[count++]=Kind::NearDrag;
        if(!watched && in.range>=10.0 && in.range<=34.0) options[count++]=Kind::DistantSnap;
        if(!watched && in.range>=34.0) options[count++]=Kind::DistantCry;
        if(watched && in.range>=8.0) options[count++]=Kind::WatchedBreath;
        if(count==0)return {};
        if(count>1) {
            int kept=0;
            for(int i=0;i<count;++i)if(options[i]!=last_)options[kept++]=options[i];
            count=kept;
        }
        const Kind kind=options[std::min(count-1,int(next01()*count))];
        const double pan=safePan(in.pan);
        Cue cue;
        cue.kind=kind;
        switch(kind) {
        case Kind::NearDrag:
            cue.pan=pan;
            cue.strength=std::clamp(0.95-0.028*(in.range-3.0),0.55,0.95);
            break;
        case Kind::DistantSnap:
            cue.pan=pan*0.7;
            cue.strength=std::clamp(0.52-0.011*(in.range-10.0),0.25,0.52);
            break;
        case Kind::WatchedBreath:
            cue.pan=pan*0.45;
            cue.strength=std::clamp(0.62-0.009*(in.range-8.0),0.35,0.62);
            break;
        case Kind::DistantCry:
            cue.pan=pan*0.6;
            cue.strength=std::clamp(0.34-0.003*(in.range-34.0),0.22,0.34);
            break;
        case Kind::None:
            break;
        }
        return cue;
    }

    std::uint64_t next() {
        std::uint64_t z=(state_+=0x9e3779b97f4a7c15ULL);
        z=(z^(z>>30))*0xbf58476d1ce4e5b9ULL;
        z=(z^(z>>27))*0x94d049bb133111ebULL;
        return z^(z>>31);
    }

    double next01() {
        return double(next()>>11)*(1.0/9007199254740992.0);
    }

    std::uint64_t state_{};
    double cooldown_{};
    bool wasActive_{};
    bool justStopped_{};
    Kind last_=Kind::None;
};

}  // namespace omen
