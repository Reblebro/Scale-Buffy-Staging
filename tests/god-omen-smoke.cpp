#include "../src/god-omen.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

namespace {
std::vector<omen::Cue> collect(std::uint64_t seed,const omen::Input& in,int steps,double dt=1.0/60.0) {
    omen::Director director(seed);
    std::vector<omen::Cue> cues;
    for(int i=0;i<steps;++i) {
        if(const auto cue=director.tick(dt,in))cues.push_back(*cue);
    }
    return cues;
}
}

int main() {
    // Deterministic: same seed and same inputs give the same sequence.
    omen::Input hidden;
    hidden.active=true;
    hidden.watched=false;
    hidden.range=12.0;
    hidden.pan=-0.6;
    const auto first=collect(7,hidden,60*300);
    const auto second=collect(7,hidden,60*300);
    assert(first.size()>20 && first.size()==second.size());
    for(std::size_t i=0;i<first.size();++i) {
        assert(first[i].kind==second[i].kind && first[i].pan==second[i].pan && first[i].strength==second[i].strength);
    }
    const auto cueTimes=[&](std::uint64_t seed) {
        omen::Director director(seed);
        std::vector<double> times;
        double t=0.0;
        for(int i=0;i<60*300;++i) {
            t+=1.0/60.0;
            if(director.tick(1.0/60.0,hidden))times.push_back(t);
        }
        return times;
    };
    const auto firstTimes=cueTimes(7);
    const auto otherTimes=cueTimes(4099);
    assert(firstTimes==cueTimes(7));
    bool differed=firstTimes.size()!=otherTimes.size();
    for(std::size_t i=0;!differed && i<firstTimes.size();++i)if(firstTimes[i]!=otherTimes[i])differed=true;
    assert(differed);

    // No cue while inactive, and the first cue waits after activation.
    {
        omen::Director director(7);
        omen::Input in;
        in.range=12.0;
        for(int i=0;i<60*120;++i)assert(!director.tick(1.0/60.0,in));
        in.active=true;
        double firstAt=0.0,elapsed=0.0;
        for(int i=0;i<60*30 && firstAt==0.0;++i) {
            elapsed+=1.0/60.0;
            if(director.tick(1.0/60.0,in))firstAt=elapsed;
        }
        assert(firstAt>=3.5 && firstAt<=7.2);
        // Going inactive resets the cooldown so re-entry does not fire at once.
        for(int i=0;i<60*30;++i)director.tick(1.0/60.0,{});
        elapsed=0.0;
        firstAt=0.0;
        for(int i=0;i<60*30 && firstAt==0.0;++i) {
            elapsed+=1.0/60.0;
            if(director.tick(1.0/60.0,in))firstAt=elapsed;
        }
        assert(firstAt>=3.5 && firstAt<=7.2);
    }

    // Cooldown bounds and strength bounds under steady conditions.
    {
        omen::Director director(11);
        omen::Input in;
        in.active=true;
        in.range=20.0;
        double previous=-1.0,now=0.0;
        int cues=0;
        for(int i=0;i<60*400;++i) {
            now+=1.0/60.0;
            if(const auto cue=director.tick(1.0/60.0,in)) {
                if(previous>=0.0) {
                    const double gap=now-previous;
                    assert(gap>=4.98 && gap<=11.2);
                }
                assert(cue->kind==omen::Kind::DistantSnap);
                assert(cue->strength>=0.25 && cue->strength<=0.52);
                previous=now;
                ++cues;
            }
        }
        assert(cues>30);
    }

    // Active ranges only, with clear gaps outside the windows.
    {
        omen::Director director(3);
        omen::Input in;
        in.active=true;
        in.watched=false;
        in.range=2.0;
        for(int i=0;i<60*90;++i)assert(!director.tick(1.0/60.0,in));
        in.range=65.0;
        for(int i=0;i<60*90;++i)assert(!director.tick(1.0/60.0,in));
        in.watched=true;
        in.range=5.0;
        for(int i=0;i<60*90;++i)assert(!director.tick(1.0/60.0,in));
        in.range=41.0;
        for(int i=0;i<60*90;++i)director.tick(1.0/60.0,in);
        in.range=65.0;
        for(int i=0;i<60*90;++i)assert(!director.tick(1.0/60.0,in));
    }

    // Every kind can appear, and two eligible kinds alternate rather than repeat.
    {
        omen::Director director(5);
        omen::Input in;
        in.active=true;
        in.watched=false;
        in.range=12.0;
        in.pan=0.0;
        omen::Kind last=omen::Kind::None;
        int near=0,far=0;
        for(int i=0;i<60*300;++i) {
            if(const auto cue=director.tick(1.0/60.0,in)) {
                assert(cue->kind==omen::Kind::NearDrag || cue->kind==omen::Kind::DistantSnap);
                if(last!=omen::Kind::None)assert(cue->kind!=last);
                last=cue->kind;
                if(cue->kind==omen::Kind::NearDrag)++near; else ++far;
            }
        }
        assert(near>1 && far>1);
    }
    bool sawBreath=false,sawCry=false;
    for(const auto& cue:collect(13,omen::Input{true,true,16.0,0.3},60*300)) {
        assert(cue.kind==omen::Kind::WatchedBreath);
        assert(cue.pan>=-1.0 && cue.pan<=1.0);
        assert(cue.strength>=0.35 && cue.strength<=0.62);
        sawBreath=true;
    }
    for(const auto& cue:collect(17,omen::Input{true,false,48.0,-0.2},60*400)) {
        assert(cue.kind==omen::Kind::DistantCry);
        assert(cue.pan>=-1.0 && cue.pan<=1.0);
        assert(cue.strength>=0.22 && cue.strength<=0.34);
        sawCry=true;
    }
    assert(sawBreath && sawCry);

    // Every kind keeps the lateral side of the input pan; only the width
    // changes between close and distant cues.
    {
        struct PanCase {double range;bool watched;omen::Kind kind;double factor;};
        for(const auto test:{PanCase{5.0,false,omen::Kind::NearDrag,1.0},
                             PanCase{20.0,false,omen::Kind::DistantSnap,0.7},
                             PanCase{20.0,true,omen::Kind::WatchedBreath,0.45},
                             PanCase{48.0,false,omen::Kind::DistantCry,0.6}}) {
            for(double side:{1.0,-1.0}) {
                omen::Director director(41);
                omen::Input in;
                in.active=true;
                in.watched=test.watched;
                in.range=test.range;
                in.pan=0.6*side;
                bool saw=false;
                for(int i=0;i<60*30 && !saw;++i) {
                    if(const auto cue=director.tick(1.0/60.0,in)) {
                        assert(cue->kind==test.kind);
                        assert(cue->pan*side>0.0);
                        assert(std::abs(cue->pan-test.factor*0.6*side)<1e-9);
                        saw=true;
                    }
                }
                assert(saw);
            }
        }
    }

    // Boundary ranges select the expected kind and use sane endpoint levels.
    {
        struct Edge {double range;bool watched;omen::Kind kind;double minStrength;double maxStrength;};
        for(const auto test:{Edge{3.0,false,omen::Kind::NearDrag,0.94,0.95},
                             Edge{14.0,false,omen::Kind::DistantSnap,0.47,0.48},
                             Edge{33.999,false,omen::Kind::DistantSnap,0.25,0.26},
                             Edge{34.001,false,omen::Kind::DistantCry,0.33,0.34},
                             Edge{64.0,false,omen::Kind::DistantCry,0.24,0.26},
                             Edge{8.0,true,omen::Kind::WatchedBreath,0.61,0.62},
                             Edge{20.0,true,omen::Kind::WatchedBreath,0.51,0.52},
                             Edge{20.001,true,omen::Kind::DistantSnap,0.40,0.41},
                             Edge{40.0,true,omen::Kind::DistantCry,0.32,0.34}}) {
            omen::Director director(53);
            omen::Input in;
            in.active=true;
            in.watched=test.watched;
            in.range=test.range;
            bool saw=false;
            for(int i=0;i<60*30 && !saw;++i) {
                if(const auto cue=director.tick(1.0/60.0,in)) {
                    assert(cue->kind==test.kind);
                    assert(cue->strength>=test.minStrength && cue->strength<=test.maxStrength);
                    saw=true;
                }
            }
            assert(saw);
        }
    }

    // NaN and out-of-range inputs fail safe.
    {
        omen::Director director(19);
        omen::Input in;
        in.active=true;
        in.range=std::nan("");
        for(int i=0;i<120;++i)assert(!director.tick(1.0/60.0,in));
        assert(!director.tick(0.0,in));
        assert(!director.tick(-1.0,in));
        assert(!director.tick(std::nan(""),in));
        in.range=12.0;
        in.pan=99.0;
        bool saw=false;
        for(int i=0;i<60*60 && !saw;++i) {
            if(const auto cue=director.tick(1.0/60.0,in)) {
                assert(cue->pan>=-1.0 && cue->pan<=1.0);
                saw=true;
            }
        }
        assert(saw);
        director.reset(19);
        in.pan=std::nan("");
        saw=false;
        for(int i=0;i<60*60 && !saw;++i) {
            if(const auto cue=director.tick(1.0/60.0,in)) {
                assert(std::isfinite(cue->pan) && cue->pan==0.0);
                saw=true;
            }
        }
        assert(saw);
    }


    // The single stop transition fires only when an active stalk goes quiet.
    {
        omen::Director director(23);
        omen::Input in;
        in.active=true;
        in.range=12.0;
        for(int i=0;i<60*20;++i)director.tick(1.0/60.0,in);
        director.tick(1.0/60.0,{});
        assert(director.justStopped());
        director.tick(1.0/60.0,{});
        assert(!director.justStopped());
        director.tick(1.0/60.0,in);
        assert(!director.justStopped());
        in.active=false;
        director.tick(1.0/60.0,in);
        assert(director.justStopped());
    }

    // Deterministic fuzz over changing states never emits an invalid cue.
    {
        omen::Director director(99);
        std::uint32_t rng=99u;
        const auto next=[&](){rng=rng*1664525u+1013904223u;return rng;};
        int count=0;
        bool active=true;
        for(int i=0;i<200000;++i) {
            const auto r=next();
            if((r%1800u)==0u)active=!active;
            omen::Input in;
            in.active=active;
            in.watched=((r>>4)%3u)==0u;
            in.range=3.0+double((r>>8)%6100u)/100.0;
            in.pan=double(int((r>>20)%2001u)-1000)/500.0;
            if(const auto cue=director.tick(1.0/60.0,in)) {
                assert(cue->kind!=omen::Kind::None);
                assert(std::isfinite(cue->strength) && cue->strength>=0.0 && cue->strength<=1.0);
                assert(std::isfinite(cue->pan) && cue->pan>=-1.0 && cue->pan<=1.0);
                ++count;
            }
            if(director.justStopped())assert(!in.active);
        }
        assert(count>100);
    }

    // Reset mid-stalk restores the exact opening sequence and clears stop state.
    {
        omen::Director director(31);
        omen::Input in;
        in.active=true;
        in.range=12.0;
        for(int i=0;i<120;++i)director.tick(1.0/60.0,in);
        const auto opening=collect(31,in,60*120);
        director.reset(31);
        assert(!director.justStopped() && director.last()==omen::Kind::None && director.cooldown()==0.0);
        std::vector<omen::Cue> again;
        for(int i=0;i<60*120;++i)if(const auto cue=director.tick(1.0/60.0,in))again.push_back(*cue);
        assert(again.size()==opening.size());
        for(std::size_t i=0;i<opening.size();++i)
            assert(opening[i].kind==again[i].kind && opening[i].pan==again[i].pan && opening[i].strength==again[i].strength);
        // Invalid dt while becoming inactive still reports the stop on the next valid tick.
        director.tick(1.0/60.0,in);
        assert(!director.tick(std::nan(""),{}));
        director.tick(1.0/60.0,{});
        assert(director.justStopped());
    }

    std::cout<<"PASS: god omen cues deterministic with bounded ranges, gaps and values\n";
    return 0;
}
