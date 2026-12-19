#include "../src/god-omen-audio.hpp"
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <vector>

namespace {
double rms(const std::vector<float>& samples) {
    double sum=0.0;
    for(float value:samples)sum+=double(value)*double(value);
    return samples.empty()?0.0:std::sqrt(sum/double(samples.size()));
}
std::uint64_t fingerprint(const std::vector<float>& samples) {
    std::uint64_t hash=1469598103934665603ULL;
    for(float value:samples) {
        std::uint32_t bits{};
        static_assert(sizeof(bits)==sizeof(value));
        std::memcpy(&bits,&value,sizeof(bits));
        hash^=bits;hash*=1099511628211ULL;
    }
    return hash;
}
}

int main() {
    // Silence and invalid input produce no clip or no sound.
    {
        const auto none=omen::makeClip(omen::Kind::None,0.0,1.0,1);
        assert(none.frames==0 && none.stereo.empty());
        for(const auto kind:{omen::Kind::NearDrag,omen::Kind::DistantSnap,omen::Kind::WatchedBreath,omen::Kind::DistantCry}) {
            const auto quiet=omen::makeClip(kind,0.0,0.0,1);
            assert(quiet.frames>0 && rms(quiet.stereo)==0.0);
        }
    }

    // An unknown kind value produces no clip instead of a silent long clip.
    assert(omen::makeClip(static_cast<omen::Kind>(99),0.0,0.8,1).frames==0);

    std::vector<std::uint64_t> hashes;
    std::vector<int> lengths;
    for(const auto kind:{omen::Kind::NearDrag,omen::Kind::DistantSnap,omen::Kind::WatchedBreath,omen::Kind::DistantCry}) {
        const auto clip=omen::makeClip(kind,0.4,0.8,77);
        const auto same=omen::makeClip(kind,0.4,0.8,77);
        const auto other=omen::makeClip(kind,0.4,0.8,78);
        assert(clip.rate==24000 && clip.frames>0 && clip.stereo.size()==std::size_t(clip.frames)*2);
        assert(clip.stereo==same.stereo);
        assert(fingerprint(clip.stereo)!=fingerprint(other.stereo));
        assert(rms(clip.stereo)>1e-4 && rms(clip.stereo)<0.25);
        for(float sample:clip.stereo)assert(std::isfinite(sample) && std::abs(sample)<=0.85);
        hashes.push_back(fingerprint(clip.stereo));
        lengths.push_back(clip.frames);
    }
    // All four kinds are distinct in shape and three have distinct lengths.
    for(std::size_t i=0;i<hashes.size();++i)for(std::size_t j=i+1;j<hashes.size();++j)assert(hashes[i]!=hashes[j]);
    assert(lengths[0]==int(2.6*24000));
    assert(lengths[1]==int(0.55*24000));
    assert(lengths[2]==int(2.2*24000));
    assert(lengths[3]==int(2.8*24000));

    // Typical playing strengths stay above an audible floor while remaining
    // below the combat cue's level.
    struct Level {omen::Kind kind; double strength; double floor; double ceiling;};
    for(const auto level:{Level{omen::Kind::NearDrag,0.8,0.010,0.030},
                          Level{omen::Kind::DistantSnap,0.4,0.006,0.020},
                          Level{omen::Kind::WatchedBreath,0.5,0.008,0.024},
                          Level{omen::Kind::DistantCry,0.28,0.006,0.018}}) {
        const auto clip=omen::makeClip(level.kind,0.0,level.strength,1);
        const double value=rms(clip.stereo);
        assert(value>=level.floor && value<=level.ceiling);
    }

    // Strength is clamped to 0..1: negative is silent, above 1 matches 1.
    {
        for(const auto kind:{omen::Kind::NearDrag,omen::Kind::DistantSnap,omen::Kind::WatchedBreath,omen::Kind::DistantCry}) {
            const auto negative=omen::makeClip(kind,0.2,-0.5,9);
            assert(rms(negative.stereo)==0.0);
            const auto full=omen::makeClip(kind,0.2,1.0,9);
            const auto over=omen::makeClip(kind,0.2,5.0,9);
            assert(full.stereo==over.stereo);
            for(float sample:over.stereo)assert(std::isfinite(sample) && std::abs(sample)<=0.85);
            for(double bad:{std::nan(""), std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()}) {
                const auto invalid=omen::makeClip(kind,0.2,bad,9);
                assert(rms(invalid.stereo)==0.0);
                for(float sample:invalid.stereo)assert(std::isfinite(sample));
            }
        }
    }

    // Clips fade in and out without a click and have almost no DC offset.
    for(const auto kind:{omen::Kind::NearDrag,omen::Kind::DistantSnap,omen::Kind::WatchedBreath,omen::Kind::DistantCry}) {
        const auto clip=omen::makeClip(kind,0.0,0.8,42);
        assert(std::abs(clip.stereo.front())<=0.002f);
        assert(std::abs(clip.stereo[clip.stereo.size()-1])<=0.002f);
        double sum=0.0;
        for(float sample:clip.stereo)sum+=double(sample);
        assert(std::abs(sum/double(clip.stereo.size()))<0.005);
    }

    // Pan is finite, clamped and moves the balance left or right.
    const auto left=omen::makeClip(omen::Kind::NearDrag,-2.0,0.7,5);
    const auto right=omen::makeClip(omen::Kind::NearDrag,2.0,0.7,5);
    double leftL=0,leftR=0,rightL=0,rightR=0;
    for(int i=0;i<left.frames;i++) {
        leftL+=std::abs(left.stereo[std::size_t(i)*2]);leftR+=std::abs(left.stereo[std::size_t(i)*2+1]);
        rightL+=std::abs(right.stereo[std::size_t(i)*2]);rightR+=std::abs(right.stereo[std::size_t(i)*2+1]);
    }
    assert(leftL>leftR && rightR>rightL);
    for(double badPan:{std::nan(""), std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()}) {
        const auto nan=omen::makeClip(omen::Kind::WatchedBreath,badPan,0.6,5);
        for(float sample:nan.stereo)assert(std::isfinite(sample));
        // Non-finite pan centers the clip, matching pan 0.0.
        const auto center=omen::makeClip(omen::Kind::WatchedBreath,0.0,0.6,5);
        assert(nan.stereo==center.stereo);
    }

    // Every kind pans across the full valid range and is identical at centre;
    // out-of-range pan values clamp to the same stereo field.
    for(const auto kind:{omen::Kind::NearDrag,omen::Kind::DistantSnap,omen::Kind::WatchedBreath,omen::Kind::DistantCry}) {
        const auto center=omen::makeClip(kind,0.0,0.7,5);
        for(int i=0;i<center.frames;++i)
            assert(center.stereo[std::size_t(i)*2]==center.stereo[std::size_t(i)*2+1]);
        const auto leftPan=omen::makeClip(kind,-1.0,0.7,5);
        const auto rightPan=omen::makeClip(kind,1.0,0.7,5);
        double leftL=0,leftR=0,rightL=0,rightR=0;
        for(int i=0;i<leftPan.frames;++i) {
            leftL+=std::abs(leftPan.stereo[std::size_t(i)*2]);
            leftR+=std::abs(leftPan.stereo[std::size_t(i)*2+1]);
            rightL+=std::abs(rightPan.stereo[std::size_t(i)*2]);
            rightR+=std::abs(rightPan.stereo[std::size_t(i)*2+1]);
        }
        assert(leftL>leftR && rightR>rightL);
        assert(omen::makeClip(kind,-7.0,0.7,5).stereo==leftPan.stereo);
        assert(omen::makeClip(kind,7.0,0.7,5).stereo==rightPan.stereo);
    }

    // Cutting an active clip builds a short click-free fade from the current
    // sample, and finished clips produce no tail.
    {
        std::vector<float> stereo(1000*2);
        for(int i=0;i<1000;i++){stereo[std::size_t(i)*2]=0.4f;stereo[std::size_t(i)*2+1]=-0.3f;}
        const auto tail=omen::fadeOutTail(stereo,500,2,120);
        assert(tail.size()==240);
        for(std::size_t i=0;i<120;i++) {
            assert(std::isfinite(tail[i*2]) && std::isfinite(tail[i*2+1]));
            assert(tail[i*2]>=0.0f && tail[i*2]<=0.4f);
            assert(tail[i*2+1]<=0.0f && tail[i*2+1]>=-0.3f);
        }
        // The tail starts at the next unplayed sample's full level (no step)
        // and falls monotonically to zero.
        assert(tail.front()==0.4f && tail[1]==-0.3f);
        for(std::size_t i=1;i<120;i++) {
            assert(tail[i*2]<=tail[(i-1)*2]);
            assert(tail[i*2+1]>=tail[(i-1)*2+1]);
        }
        assert(tail[tail.size()-2]==0.0f && tail[tail.size()-1]==0.0f);
        const auto single=omen::fadeOutTail(stereo,500,2,1);
        assert(single.size()==2 && single[0]==0.0f && single[1]==0.0f);
        const auto nearEnd=omen::fadeOutTail(stereo,1980,2,120);
        assert(nearEnd.size()==20);
        assert(nearEnd.back()==0.0f);
        assert(omen::fadeOutTail(stereo,2000,2,120).empty());
        assert(omen::fadeOutTail(stereo,1999,2,120).empty());
        assert(omen::fadeOutTail(stereo,0,0,120).empty());
        assert(omen::fadeOutTail(stereo,0,2,0).empty());
        assert(omen::fadeOutTail(stereo,1,2,120).empty()); // misaligned stereo frame
    }

    std::cout<<"PASS: omen clips have distinct kinds, safe levels and clamped pan\n";
    return 0;
}
