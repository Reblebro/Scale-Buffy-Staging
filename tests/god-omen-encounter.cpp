#include "../src/god-omen.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

// Drives the real omen Director through a scripted encounter and models the
// two audio slots the game uses now: combat/voice cue on one slot and ambient
// omens on their own slot. A slot refuses a new clip while one is playing.
namespace {
enum class Phase {Watch,Hunt,Feed,Concealed,Retreat,Inspect};

struct Encounter {
    omen::Director director{21};
    Phase phase=Phase::Watch;
    bool combat=true,wantsCapture=true,watched=false,alive=true,paused=false;
    double range=20.0,pan=0.25;
    double t=0.0,stare=0.0,combatCooldown=0.0,combatEnd=-1.0,omenEnd=-1.0;
    int combatCues=0,omenCues=0,pileUps=0,combatBuried=0,stopEvents=0;
    std::vector<double> omenTimes;
    std::vector<omen::Kind> omenKinds;

    bool active() const {return alive && !paused && combat && wantsCapture && (phase==Phase::Watch || phase==Phase::Hunt);}
    bool omenBusy() const {return t<omenEnd;}
    bool combatBusy() const {return t<combatEnd;}

    void step(double dt) {
        // Combat cue mirrors the existing game rule: 0.4 s of direct sight,
        // then an 18 s cooldown, queued on the shared "god." voice slot.
        if(active() && watched) {
            const double prior=stare;
            stare=std::min(1.0,stare+dt);
            if(prior<0.40 && stare>=0.40 && combatCooldown==0.0) {
                if(combatBusy())++combatBuried;
                else {combatEnd=t+3.0;++combatCues;}
                combatCooldown=18.0;
            }
        } else stare=0.0;
        combatCooldown=std::max(0.0,combatCooldown-dt);

        omen::Input in;
        in.active=active();
        in.watched=watched;
        in.range=range;
        in.pan=pan;
        if(const auto cue=director.tick(dt,in)) {
            if(omenBusy())++pileUps;
            else {omenEnd=t+3.0;omenTimes.push_back(t+dt);omenKinds.push_back(cue->kind);++omenCues;}
        } else if(director.justStopped()) {
            ++stopEvents;
            if(omenBusy())omenEnd=t;
        }
        t+=dt;
    }
    void run(double seconds,double dt=1.0/60.0) {
        for(int i=0;i<int(std::lround(seconds/dt));++i)step(dt);
    }
};
}

int main() {
    Encounter e;
    // 1. Watch, unseen, then seen: omens start, and a combat cue is not buried.
    e.run(2.0); // intro: no cue yet
    assert(e.omenCues==0 && e.stopEvents==0);
    e.watched=true;
    e.run(10.0);
    e.watched=false;
    e.run(1.0);
    e.watched=true;
    e.run(20.0);
    e.watched=false;
    e.run(1.0);
    e.watched=true;
    e.run(20.0);
    assert(e.omenCues>=3);
    assert(e.combatCues>=2);
    assert(e.combatBuried==0);
    assert(e.pileUps==0);

    // 2. Watch -> Hunt does not restart or reset the omen timer.
    const std::size_t beforeHunt=e.omenTimes.size();
    e.phase=Phase::Hunt;
    e.run(12.0);
    assert(e.omenTimes.size()>beforeHunt);
    assert(e.omenKinds.back()==omen::Kind::WatchedBreath);
    double lastGap=e.omenTimes[beforeHunt]-e.omenTimes[beforeHunt-1];
    assert(lastGap>=4.98 && lastGap<=11.2);

    // 3. Move out of range and back. Quiet while far; timer kept running
    //    instead of restarting from zero.
    e.range=70.0;
    const double outStart=e.t;
    const int whileOut=e.omenCues;
    e.run(15.0);
    assert(e.omenCues==whileOut);
    assert(e.stopEvents==0); // out of earshot is still an active stalk, not a quiet state
    e.range=20.0;
    e.run(12.0);
    assert(e.omenCues>=whileOut+1);
    // The retained countdown already expired while out, so the first cue
    // comes on re-entry instead of waiting a fresh 3.5-7 s.
    const double firstAfterOut=e.omenTimes[static_cast<std::size_t>(whileOut)];
    assert(firstAfterOut-outStart<=15.0+0.1);

    // 4. Changing range every tick must not restart the timer every tick.
    const int beforeOsc=e.omenCues;
    for(int i=0;i<60*20;++i) {
        e.range=(i%2)?20.0:21.0;
        e.step(1.0/60.0);
    }
    assert(e.omenCues>beforeOsc);
    assert(e.pileUps==0);

    // 5. Conceal or feed while an omen clip is playing: stop it at once and
    //    stay quiet. Walk through each quiet transition with a fresh clip.
    for(const Phase quiet:{Phase::Concealed,Phase::Feed,Phase::Retreat,Phase::Inspect}) {
        Encounter q;
        q.phase=Phase::Watch;
        q.watched=false;
        q.range=12.0;
        // Wait for an omen to start, then go quiet mid-clip.
        for(int i=0;i<60*30 && q.omenCues==0;++i)q.step(1.0/60.0);
        assert(q.omenCues==1 && q.omenBusy());
        const double cueTime=q.omenTimes.back();
        const int stopsBefore=q.stopEvents;
        q.phase=quiet;
        q.run(20.0);
        assert(q.stopEvents==stopsBefore+1);
        assert(!q.omenBusy());
        assert(q.omenCues==1);
        assert(q.omenTimes.back()==cueTime);
        assert(q.combatBuried==0);
    }

    // 6. Losing capture (menu/inventory) also goes quiet and stops a clip.
    {
        Encounter q;
        q.watched=false;
        q.range=12.0;
        for(int i=0;i<60*30 && q.omenCues==0;++i)q.step(1.0/60.0);
        assert(q.omenCues==1 && q.omenBusy());
        q.wantsCapture=false;
        q.run(5.0);
        assert(q.stopEvents==1 && !q.omenBusy() && q.omenCues==1);
        q.wantsCapture=true;
        q.run(2.0);
        assert(q.omenCues==1); // fresh activation waits again
        q.run(8.0);
        assert(q.omenCues>=2);
    }

    // 7. Death, pause and losing combat while an omen plays also cut the clip.
    //    Each quiet transition restarts the activation wait on return.
    for(int kind=0;kind<3;++kind){
        Encounter q;
        q.watched=false;
        q.range=12.0;
        for(int i=0;i<60*30 && q.omenCues==0;++i)q.step(1.0/60.0);
        assert(q.omenCues==1 && q.omenBusy());
        if(kind==0)q.alive=false;
        else if(kind==1)q.paused=true;
        else q.combat=false;
        q.run(5.0);
        assert(q.stopEvents==1 && !q.omenBusy() && q.omenCues==1);
        if(kind==0)q.alive=true;
        else if(kind==1)q.paused=false;
        else q.combat=true;
        q.run(2.0);
        assert(q.omenCues==1); // fresh activation waits again
        q.run(8.0);
        assert(q.omenCues>=2);
    }

    std::cout<<"PASS: omen encounter quiet states, timer continuity, no pile-up, combat cue not buried\n";
    return 0;
}
