#pragma once
#include "leviathan-fish-mesh.hpp"
#include <functional>

namespace leviathan {
// A second, deliberately friendly reef species: the Loveling.
// It keeps the same two-segment DynamicTail mount and vertex format as the
// realistic reef fish, but swaps the silhouette for a plush round bean, a
// heart-shaped caudal fin, soft ear fins, hug-like pectoral fans, a small
// stitched smile, rosy cheeks and oversized glossy eyes with white glints.
namespace lovelingdetail {
using namespace fishdetail;

inline Profile lovelingTorsoProfile(double t){
    static constexpr double ts[]={0.,.05,.12,.22,.34,.48,.62,.76,.88,1.};
    static constexpr double up[]={.008,.060,.120,.180,.220,.235,.225,.190,.130,.072};
    static constexpr double down[]={.006,.052,.105,.158,.192,.205,.195,.160,.108,.060};
    static constexpr double width[]={.008,.058,.108,.150,.176,.190,.180,.150,.102,.052};
    static constexpr double yc[]={0.,.002,.004,.006,.005,.003,.001,-.001,-.001,0.};
    return profileAt(ts,up,down,width,yc,sizeof(ts)/sizeof(ts[0]),t);
}
inline Profile lovelingTailProfile(double t){
    static constexpr double ts[]={0.,.25,.5,.75,1.};
    static constexpr double up[]={.060,.053,.047,.041,.036};
    static constexpr double down[]={.052,.046,.041,.036,.031};
    static constexpr double width[]={.050,.044,.039,.034,.029};
    static constexpr double yc[]={0.,.001,.001,0.,0.};
    return profileAt(ts,up,down,width,yc,sizeof(ts)/sizeof(ts[0]),t);
}
inline Rgb lovelingBodyColor(double t,double s){
    // Warm apricot back, soft coral flank, vanilla belly and a few pale
    // freckles. Kept lighter and warmer than the realistic blue reef fish.
    const Rgb back{float(.92),float(.36),float(.34)};
    const Rgb flank{float(.99),float(.64),float(.46)};
    const Rgb upperMid{float(.99),float(.73),float(.50)};
    const Rgb belly{float(.99),float(.88),float(.70)};
    const Rgb bellyPale{float(1.0),float(.96),float(.83)};
    Rgb c;
    if(s>=0.){
        if(s<.55)c=mix(flank,upperMid,float(s/.55));
        else c=mix(upperMid,back,float((s-.55)/.45));
    }else{
        const double u=-s;
        if(u<.55)c=mix(flank,belly,float(u/.55));
        else c=mix(belly,bellyPale,float((u-.55)/.45));
    }
    const float freckle=bump(float(s-.34),.16f)*bump(float(t-.38),.05f);
    c=mix(c,{float(1.0),float(.94),float(.76)},float(.32*freckle));
    const float brow=bump(float(s-.62),.22f)*bump(float(t-.20),.09f);
    c=mix(c,{float(.93),float(.42),float(.36)},float(.22*brow));
    const float collar=smooth(.92f,.995f,float(t));
    c=mix(c,{float(.86),float(.34),float(.38)},float(.42*collar));
    return c;
}
inline Rgb lovelingTailColor(double t,double s){
    Rgb c=lovelingBodyColor(1.,s);
    const float warm=smooth(0.f,.9f,float(t));
    c=mix(c,{float(.98),float(.51),float(.48)},float(.62*warm));
    return c;
}
inline Rgb finColor(float u,Rgb root,Rgb mid,Rgb tip){
    if(u<.5f)return mix(root,mid,u*2.f);
    return mix(mid,tip,(u-.5f)*2.f);
}
inline Vec sidePoint(const Profile& p,double z,double theta,double scale,double side){
    const double c=std::cos(theta),s=std::sin(theta);
    return {side*p.halfWidth*c*scale,(p.yCenter+(s>=0?p.hUp:p.hDown)*s)*scale,z};
}
inline Vec flankPoint(double torsoZ0,double trunkLength,double t,double theta,double scale,double side,double out=0.){
    const Profile p=lovelingTorsoProfile(t);
    Vec v=sidePoint(p,torsoZ0+trunkLength*t,theta,scale,side);
    v.x+=side*out*scale;
    return v;
}
inline void addPatch(FishMesh& m,const std::vector<Vec>& edge,Vec center,
                     std::function<Rgb(float)> color){
    const auto vStart=m.vertices.size(),iStart=m.indices.size();
    const Rgb rc=tidy(color(0.f));
    m.vertices.push_back({center,{0,1,0},rc.r,rc.g,rc.b});
    for(std::size_t i=0;i<edge.size();++i){
        const Rgb c=tidy(color(float(i+1)/float(edge.size()+1)));
        m.vertices.push_back({edge[i],{0,1,0},c.r,c.g,c.b});
    }
    for(std::size_t i=0;i+1<edge.size();++i)
        pushTri(m,std::uint16_t(vStart),std::uint16_t(vStart+1+i),std::uint16_t(vStart+2+i));
    computeNormals(m,vStart,iStart);
}
} // namespace lovelingdetail

// Small, pure choreography helper shared by the Quest hook and tests.
// Coordinates are local pool coordinates; the Quest code adds the pool's
// surface offset and converts yaw to a quaternion. The tail pivot sits on the
// real two-segment hinge, so a wag never opens a gap at the peduncle.
struct LovelingSwimPose {
    Vec torso{},tail{};
    double yaw{},tailYaw{};
    double pitch{},roll{};
};
inline Vec lovelingRotateY(double yaw,Vec v){
    const double c=std::cos(yaw),s=std::sin(yaw);
    return {v.x*c+v.z*s,v.y,-v.x*s+v.z*c};
}
// Full local orientation used for rendering: roll around the body axis, then
// pitch, then yaw. Matches the yaw * pitch * roll quaternion in Quest.
inline Vec lovelingRotate(double yaw,double pitch,double roll,Vec v){
    const double cr=std::cos(roll),sr=std::sin(roll);
    const double cp=std::cos(pitch),sp=std::sin(pitch);
    const Vec r{v.x*cr-v.y*sr,v.x*sr+v.y*cr,v.z};
    const Vec p{r.x,r.y*cp-r.z*sp,r.y*sp+r.z*cp};
    return lovelingRotateY(yaw,p);
}
inline LovelingSwimPose lovelingSwimPose(double time,double phase,const Vec& center,
    double radiusX,double radiusZ,double bob,double speed,double wag=0.18,
    double speciesLength=ReefFish.length){
    if(!std::isfinite(time)||!std::isfinite(phase)||!std::isfinite(speed))time=phase=0.;
    if(!std::isfinite(radiusX))radiusX=0.;
    if(!std::isfinite(radiusZ))radiusZ=0.;
    if(!std::isfinite(bob))bob=0.;
    if(!std::isfinite(wag))wag=0.;
    const double orbit=time*speed+phase;
    const double dx=-radiusX*std::sin(orbit);
    const double dz=radiusZ*std::cos(orbit);
    const double yaw=std::atan2(-dx,-dz);
    const double tailYaw=yaw+wag*std::sin(time*3.1+phase*1.3);
    const Vec torso{center.x+radiusX*std::cos(orbit),
        center.y+bob*std::sin(orbit*1.7+phase),
        center.z+radiusZ*std::sin(orbit)};
    const double trunkLength=speciesLength*(1-DynamicTail::TailLengthFraction);
    const double tailHalf=speciesLength*DynamicTail::TailLengthFraction*.5;
    const Vec hinge=torso+lovelingRotateY(yaw,{0,0,trunkLength*.5});
    const Vec tail=hinge+lovelingRotateY(tailYaw,{0,0,tailHalf});
    return {torso,tail,yaw,tailYaw};
}

// Player-aware Loveling school. Three small agents steer toward friendly
// orbiting slots near the swimmer, keep personal space from each other and
// from the player, and stay inside the pool. The motion is deterministic and
// runs at the fixed physics step, so Quest frames only render the state.
struct LovelingAgent {
    Vec position{},velocity{};
    double yaw{},tailYaw{},phase{},wagTime{},previousYaw{};
    double pitch{},roll{};
    // 0..1: how strongly this fish is hovering and looking at the swimmer.
    double lookBlend{};
    // Startle dash: a short dodge when the swimmer rushes straight at the fish.
    double startle{},startleCooldown{};
    Vec startleDir{};
    // Happiness: grows near the swimmer and during play. A happy fish does an
    // occasional full barrel roll (a happy flip) when it is safe to do so.
    double joy{},flip{},flipPhase{},flipCooldown{};
    bool flipActive{};
    // A brief greeting when two friends pass close: turn to the friend and
    // wag a little harder before rejoining the school.
    double greet{},greetCooldown{};
    int greetPartner{-1};
};
struct LovelingSchool {
    static constexpr int Count=3;
    std::array<LovelingAgent,Count> agents{};
    bool initialized=false;
    double elapsed=0.;
    double slotPhase=0.;
    double excitement=0.;
    Vec previousPlayer{};
    bool hasPlayerSample=false;
    // Seconds of calm swimming. A shy fish slowly warms up to a still swimmer.
    double calmTime=0.;

    // One little personality per fish, so the school reads as three friends
    // instead of three copies. Fish 0 is friendly and comes to look at a calm
    // swimmer, fish 1 is shy and keeps orbiting, fish 2 is bold: it peeks
    // closer and races ahead to lead a fast swimmer.
    static constexpr double curiosity[Count]={.95,.12,.90};
    static constexpr double visitRadius[Count]={1.10,1.70,1.24};
    static constexpr double leadBias[Count]={.35,0.,1.};
    // Incoming swimmer speed that startles each fish; the shy fish flinches
    // first and the bold fish only dodges a real lunge.
    static constexpr double startleClosing[Count]={1.15,.95,1.65};

    static double clampValue(double v,double lo,double hi){return std::max(lo,std::min(hi,v));}
    static double wrapAngle(double a){return std::atan2(std::sin(a),std::cos(a));}

    void reset(const Vec& player){
        const Vec p=std::isfinite(player.x)&&std::isfinite(player.y)&&std::isfinite(player.z)?
            player:Vec{0.,-.85,-6.8};
        static constexpr double angles[Count]={0.35,2.45,4.55};
        static constexpr double radii[Count]={1.85,2.30,1.60};
        static constexpr double depths[Count]={-.86,-.74,-.98};
        static constexpr double phases[Count]={0.,2.1,4.2};
        for(int i=0;i<Count;++i){
            auto& a=agents[i];
            const double angle=angles[i];
            a=LovelingAgent{};
            a.position={clampValue(p.x+std::cos(angle)*radii[i],-3.35,3.35),
                        depths[i],
                        clampValue(p.z+std::sin(angle)*radii[i],-9.4,-2.6)};
            a.yaw=0.;
            a.tailYaw=0.;
            a.phase=phases[i];
            a.previousYaw=0.;
            a.pitch=0.;
            a.roll=0.;
            a.lookBlend=0.;
            a.startle=0.;
            a.startleCooldown=0.;
            a.startleDir={};
            a.joy=0.;a.flip=0.;a.flipPhase=0.;a.flipCooldown=0.;a.flipActive=false;
            a.greet=0.;a.greetCooldown=0.;a.greetPartner=-1;
        }
        elapsed=0.;
        slotPhase=0.;
        excitement=0.;
        calmTime=0.;
        previousPlayer=p;
        hasPlayerSample=false;
        initialized=true;
    }

    void step(double dt,const Vec& player){
        if(!std::isfinite(dt)||dt<=0.)return;
        dt=std::min(dt,.05);
        const Vec p=std::isfinite(player.x)&&std::isfinite(player.y)&&std::isfinite(player.z)?
            player:Vec{0.,-.85,-6.8};
        if(!initialized)reset(p);
        // The school reads swimmer motion: a moving swimmer makes the fish
        // excited and playful, and a still swimmer lets them settle down.
        Vec playerVelocity{};
        if(hasPlayerSample){
            playerVelocity=(p-previousPlayer)*(1./dt);
            const double playerSpeed=clampValue(length(playerVelocity),0.,4.);
            const double targetExcitement=clampValue(playerSpeed/2.2,0.,1.);
            const double rate=targetExcitement>excitement?2.2:.8;
            excitement+=(targetExcitement-excitement)*(1.-std::exp(-dt*rate));
        }else{
            hasPlayerSample=true;
        }
        previousPlayer=p;
        const double playerSpeed=clampValue(length(playerVelocity),0.,4.);
        const double playerHoriz=std::hypot(playerVelocity.x,playerVelocity.z);
        const bool stillSwimmer=playerSpeed<.30&&excitement<.35&&elapsed>.6;
        if(stillSwimmer)calmTime+=dt;
        else calmTime=std::max(0.,calmTime-dt*4.);
        // After a few quiet seconds the shy fish trusts the swimmer enough to
        // come closer for a cautious look, keeping a soft partial gaze.
        const double shyTrust=clampValue((calmTime-8.)/6.,0.,1.);
        slotPhase+=dt*.22*(1.+.85*excitement);
        static constexpr double maxSpeed[Count]={.82,.70,.90};
        static constexpr double depths[Count]={-.84,-.70,-.96};
        static constexpr double baseAngles[Count]={0.35,2.45,4.55};
        static constexpr double radii[Count]={1.85,2.30,1.60};
        for(int i=0;i<Count;++i){
            auto& a=agents[i];
            const double slotAngle=baseAngles[i]+slotPhase+i*.14;
            const double targetRadius=radii[i]*(1.-.12*excitement)+.12*std::sin(elapsed*.55+i*1.7);
            Vec target{p.x+std::cos(slotAngle)*targetRadius,
                depths[i]+.055*std::sin(elapsed*.9+i*1.3),
                p.z+std::sin(slotAngle)*targetRadius};
            target.x=clampValue(target.x,-3.35,3.35);
            target.z=clampValue(target.z,-9.4,-2.6);
            // A calm swimmer is worth a look: friendly fish stop their orbit
            // and hover close, turned to face the swimmer. Shy fish keep
            // circling and the bold one peeks a little nearer.
            const Vec fromPlayer{a.position.x-p.x,0.,a.position.z-p.z};
            const double distanceToPlayer=length(p-a.position);
            const bool canVisit=curiosity[i]>.5&&stillSwimmer&&
                distanceToPlayer<2.9&&distanceToPlayer>.9;
            const bool shyPeek=i==1&&stillSwimmer&&shyTrust>.01&&
                distanceToPlayer<3.2&&distanceToPlayer>.9;
            const double lookAway=1.-clampValue(a.startle*2.,0.,1.);
            const double lookTarget=(canVisit?1.:(shyPeek?shyTrust*.55:0.))*lookAway;
            a.lookBlend+=(lookTarget-a.lookBlend)*(1.-std::exp(-dt*2.6));
            if(canVisit||shyPeek){
                Vec bearing{a.position.x-p.x,0.,a.position.z-p.z};
                double bearingLength=length(bearing);
                if(bearingLength<.05){
                    bearing={std::cos(a.phase),0.,std::sin(a.phase)};
                    bearingLength=1.;
                }
                const double radius=visitRadius[i]+.05*std::sin(elapsed*.7+i);
                const Vec visitTarget{
                        clampValue(p.x+bearing.x/bearingLength*radius,-3.35,3.35),
                        depths[i]+.05*std::sin(elapsed*1.1+i*1.3),
                        clampValue(p.z+bearing.z/bearingLength*radius,-9.4,-2.6)};
                const double weight=canVisit?1.:shyTrust*.8;
                target=target+(visitTarget-target)*weight;
            }
            // A sudden lunge straight at a fish makes it dash sideways out of
            // the way. The dodge decays quickly and the fish rejoins its orbit.
            a.startleCooldown=std::max(0.,a.startleCooldown-dt);
            const double flat=length(fromPlayer);
            const double closing=flat>.001?dot(playerVelocity,fromPlayer*(1./flat)):0.;
            if(a.startleCooldown<=0.&&a.startle<.05&&closing>startleClosing[i]&&
               distanceToPlayer<2.0){
                const Vec away=flat>.001?fromPlayer*(1./flat):
                    Vec{std::cos(a.phase),0.,std::sin(a.phase)};
                const Vec side{-away.z,0.,away.x};
                const double sign=(i==1)?-1.:1.;
                Vec dodge{away.x*.75+side.x*.65*sign,0.,away.z*.75+side.z*.65*sign};
                const double dodgeLength=length(dodge);
                a.startleDir=dodgeLength>.001?dodge*(1./dodgeLength):away;
                a.startle=1.;
                a.startleCooldown=2.2;
                // A scare aborts a happy flip or greeting.
                a.flipActive=false;a.flip=0.;a.flipPhase=0.;a.greet=0.;
            }
            a.startle*=std::exp(-dt*2.8);
            if(a.startle<.001)a.startle=0.;
            if(a.startle>0.)target=target+a.startleDir*(1.9*a.startle);
            // Happiness rises near the swimmer and while greeting. A calm visit
            // or playful swim makes it high enough for a happy barrel roll.
            const double nearBonus=1.-clampValue((distanceToPlayer-1.0)/1.3,0.,1.);
            const double joyTarget=clampValue(nearBonus*(.35+.5*excitement)+.45*a.lookBlend,0.,1.)*lookAway;
            const double joyRate=joyTarget>a.joy?1.6:.45;
            a.joy+=(joyTarget-a.joy)*(1.-std::exp(-dt*joyRate));
            a.joy=clampValue(a.joy,0.,1.);
            a.flipCooldown=std::max(0.,a.flipCooldown-dt);
            if(a.flipActive){
                a.flipPhase+=dt/.72;
                if(a.flipPhase>=1.){a.flipActive=false;a.flip=0.;a.flipPhase=0.;}
                else{
                    a.flip=2*Pi*a.flipPhase;
                    // A tiny happy hop up while turning over.
                    target.y+=.07*std::sin(Pi*a.flipPhase);
                }
            }else if(a.joy>.72&&a.flipCooldown<=0.&&a.startle<.05&&distanceToPlayer<2.4){
                a.flipActive=true;a.flipPhase=0.;a.flip=0.;
                a.flipCooldown=3.4+.6*i+.6*(1.-curiosity[i]);
            }
            // Passing friends say hello: the nearer fish turns to its friend
            // for a moment, then both drift back into their own orbits.
            a.greetCooldown=std::max(0.,a.greetCooldown-dt);
            if(a.greetCooldown<=0.&&a.greet<.1&&a.startle<.05){
                for(int j=0;j<Count;++j)if(j!=i){
                    if(agents[j].startle<.05&&length(a.position-agents[j].position)<1.20){
                        a.greet=1.;a.greetCooldown=4.5;a.greetPartner=j;
                        break;
                    }
                }
            }
            a.greet*=std::exp(-dt*1.15);
            if(a.greet<.001)a.greet=0.;
            // An excited bold fish races just ahead of a fast swimmer, like a
            // puppy leading the way, then drifts back to its orbit slot.
            const double leadWeight=leadBias[i]*clampValue((excitement-.35)/.45,0.,1.)*(1.-clampValue(a.startle*2.,0.,1.));
            const bool leading=leadWeight>.001&&playerHoriz>.45;
            if(leading){
                const Vec dir{playerVelocity.x/playerHoriz,0.,playerVelocity.z/playerHoriz};
                // Aim well ahead so the fish meets the swimmer's path at
                // a steady distance instead of trailing at a fixed point.
                const double leadDistance=1.15+.85*playerHoriz+.15*std::sin(elapsed*1.5+i);
                const double sway=.22*std::sin(elapsed*2.1+i*1.4);
                const Vec ahead{p.x+dir.x*leadDistance-dir.z*sway,
                                depths[i]+.05*std::sin(elapsed*.9+i*1.3),
                                p.z+dir.z*leadDistance+dir.x*sway};
                target=target+(ahead-target)*leadWeight;
                target.x=clampValue(target.x,-3.35,3.35);
                target.z=clampValue(target.z,-9.4,-2.6);
            }
            Vec desired=target-a.position;
            const double dist=length(desired);
            // The bold fish gets a playful sprint so it can actually pull
            // ahead of a fast swimmer instead of trailing behind.
            const double leadBurst=leading?1.+1.55*leadWeight:1.;
            const double startleBoost=1.+1.35*a.startle;
            const double cruise=maxSpeed[i]*(.82+.30*excitement)*leadBurst*startleBoost;
            if(dist>.001)desired=desired*(std::min(cruise,dist*1.25)/dist);
            else desired={};
            // Personal space from the swimmer: do not crowd or bump the player.
            const double playerDistance=length(a.position-p);
            if(playerDistance<1.05&&playerDistance>.001)
                desired+=fromPlayer*(.9/playerDistance);
            // Separation keeps the three Lovelings from stacking on one spot.
            Vec separation{};
            for(int j=0;j<Count;++j)if(j!=i){
                const Vec d=a.position-agents[j].position;
                const double dd=length(d);
                if(dd<.95&&dd>.001)separation+=d*(1.0/dd)*((.95-dd)/.95);
            }
            desired+=separation*1.5;
            // Soft pool walls and depth guard.
            if(a.position.x<-3.25)desired.x+=(-3.25-a.position.x)*2.2;
            if(a.position.x>3.25)desired.x+=(3.25-a.position.x)*2.2;
            if(a.position.z<-9.25)desired.z+=(-9.25-a.position.z)*2.2;
            if(a.position.z>-2.75)desired.z+=(-2.75-a.position.z)*2.2;
            if(a.position.y<-.56)desired.y+=(-.56-a.position.y)*1.5;
            if(a.position.y>-1.14)desired.y+=(-1.14-a.position.y)*1.5;
            const double desiredLength=length(desired);
            if(desiredLength>cruise)desired=desired*(cruise/desiredLength);
            const double response=1.-std::exp(-dt*(2.8+2.2*excitement+4.5*a.startle));
            a.velocity+=(desired-a.velocity)*response;
            const double speed=length(a.velocity);
            const double velocityLimit=(maxSpeed[i]+.25)*leadBurst*startleBoost;
            if(speed>velocityLimit)a.velocity=a.velocity*(velocityLimit/speed);
            a.position+=a.velocity*dt;
            a.position.x=clampValue(a.position.x,-3.40,3.40);
            a.position.z=clampValue(a.position.z,-9.45,-2.55);
            a.position.y=clampValue(a.position.y,-1.15,-.55);
            const Vec heading=length(a.velocity)>.08?a.velocity:target-a.position;
            double desiredYaw=a.previousYaw;
            if(length(heading)>.001)desiredYaw=std::atan2(-heading.x,-heading.z);
            // While greeting, turn the face toward the swimmer so the big
            // glossy eyes and smile actually meet the player's eyes.
            const Vec toPlayer=p-a.position;
            const double faceFlat=std::hypot(toPlayer.x,toPlayer.z);
            if(a.lookBlend>.001&&faceFlat>.25){
                const double faceYaw=std::atan2(-toPlayer.x,-toPlayer.z);
                desiredYaw=wrapAngle(desiredYaw+wrapAngle(faceYaw-desiredYaw)*a.lookBlend);
            }
            // A greeting fish turns toward its passing friend unless it is busy
            // looking at the swimmer.
            if(a.greet>.001&&a.greetPartner>=0&&a.greetPartner<Count){
                const Vec toFriend=agents[a.greetPartner].position-a.position;
                const double friendFlat=std::hypot(toFriend.x,toFriend.z);
                if(friendFlat>.05&&friendFlat<1.8){
                    const double friendYaw=std::atan2(-toFriend.x,-toFriend.z);
                    const double friendWeight=a.greet*lookAway*(1.-.55*a.lookBlend);
                    desiredYaw=wrapAngle(desiredYaw+wrapAngle(friendYaw-desiredYaw)*friendWeight);
                }
            }
            const double turnLimit=(2.4+1.2*excitement)*dt;
            const double turn=std::clamp(wrapAngle(desiredYaw-a.yaw),-turnLimit,turnLimit);
            a.previousYaw=a.yaw;
            a.yaw=wrapAngle(a.yaw+turn);
            const double signedTurnRate=turn/dt;
            const double turnRate=std::abs(signedTurnRate);
            // Bank into turns and pitch slightly with vertical motion, the way
            // a soft-bodied fish leans through the water instead of sliding flat.
            double rollTarget=-signedTurnRate*.16;
            // A small playful head tilt while looking at the swimmer.
            rollTarget+=a.lookBlend*.09*std::sin(elapsed*.8+a.phase*1.9);
            // A friendly nod while saying hello to another Loveling.
            rollTarget+=a.greet*.10*std::sin(elapsed*3.1+i);
            rollTarget=clampValue(rollTarget,-.34,.34);
            const double horizontal=std::hypot(a.velocity.x,a.velocity.z);
            double pitchTarget=clampValue(std::atan2(a.velocity.y,horizontal+.25)*.8,-.26,.26);
            if(a.lookBlend>.001&&faceFlat>.25){
                const double lookPitch=clampValue(std::atan2(toPlayer.y,faceFlat+.15)*.7,-.22,.22);
                pitchTarget+= (lookPitch-pitchTarget)*a.lookBlend;
                pitchTarget=clampValue(pitchTarget,-.26,.26);
            }
            const double leanResponse=1.-std::exp(-dt*(4.5+1.5*excitement));
            a.roll+=(rollTarget-a.roll)*leanResponse;
            a.pitch+=(pitchTarget-a.pitch)*leanResponse;
            a.wagTime+=dt;
            const double vigour=clampValue(length(a.velocity)/.85,0.,1.);
            const double effort=clampValue(turnRate/2.2,0.,1.);
            const double amplitude=.09+.15*vigour+.05*effort+.035*excitement+.04*a.startle+.03*a.greet;
            const double frequency=2.4+3.8*vigour+1.6*effort+1.4*excitement+3.2*a.startle+1.6*a.greet;
            a.tailYaw=wrapAngle(a.yaw+amplitude*std::sin(a.wagTime*frequency+a.phase));
        }
        elapsed+=dt;
    }

    LovelingSwimPose pose(int i,double speciesLength=ReefFish.length) const{
        const auto& a=agents[std::clamp(i,0,Count-1)];
        const double trunkLength=speciesLength*(1-DynamicTail::TailLengthFraction);
        const double tailHalf=speciesLength*DynamicTail::TailLengthFraction*.5;
        // The happy flip adds a full roll on top of the small banked lean.
        const double rolled=wrapAngle(a.roll+(a.flipActive?a.flip:0.));
        const Vec hinge=a.position+lovelingRotate(a.yaw,a.pitch,rolled,{0,0,trunkLength*.5});
        const Vec tail=hinge+lovelingRotate(a.tailYaw,a.pitch,rolled,{0,0,tailHalf});
        return {a.position,tail,a.yaw,a.tailYaw,a.pitch,rolled};
    }
};

inline ReefFishMesh lovelingFishMesh(const Species& species=ReefFish){
    using namespace fishdetail;
    using namespace lovelingdetail;
    ReefFishMesh out;
    const double scale=species.length/.8;
    const double tailLength=species.length*DynamicTail::TailLengthFraction;
    const double trunkLength=species.length-tailLength;
    const double torsoZ0=-trunkLength*.5,torsoZ1=trunkLength*.5;
    const double tailZ0=-tailLength*.5,tailBodyEnd=-tailLength*(.075/.28);

    // Plump bean torso: wide, tall and nearly round in cross-section. The
    // blunt forehead leaves room for two generous eyes and a small smile.
    addBody(out.trunk,torsoZ0,torsoZ1,24,24,lovelingTorsoProfile,
        [](double t,double s){return lovelingBodyColor(t,s);},scale);

    // Stubby peduncle matching the rear torso collar at the hinge.
    addBody(out.tail,tailZ0,tailBodyEnd,8,16,lovelingTailProfile,
        [](double t,double s){return lovelingTailColor(t,s);},scale);

    // Heart-shaped caudal fin. The front point grows from the peduncle, the
    // two rounded lobes reach the tail tip, and a visible notch sits between
    // them, so the silhouette reads as a sideways heart from either side.
    {
        const double rootZ=-.088*scale;
        const double finTipZ=tailLength*.5;
        constexpr int N=25;
        std::vector<double> hy(N);
        double minHy=1e9,maxHy=-1e9;
        for(int i=0;i<N;++i){
            const double u=double(i)/double(N-1);
            const double t=Pi+.16+(2*Pi-.32)*u;
            const double h=13*std::cos(t)-5*std::cos(2*t)-2*std::cos(3*t)-std::cos(4*t);
            hy[std::size_t(i)]=h;
            minHy=std::min(minHy,h);maxHy=std::max(maxHy,h);
        }
        const auto finPoint=[&](int i){
            const double u=double(i)/double(N-1);
            const double t=Pi+.16+(2*Pi-.32)*u;
            const double hx=16*std::pow(std::sin(t),3);
            const double y=hx/16.0*.148*scale;
            const double z=rootZ+(hy[std::size_t(i)]-minHy)/(maxHy-minHy)*(finTipZ-rootZ);
            return Vec{0.,y,z};
        };
        const auto vStart=out.tail.vertices.size(),iStart=out.tail.indices.size();
        const Vec root{0.,0.,rootZ};
        const Rgb rootCol{float(.91),float(.31),float(.40)};
        out.tail.vertices.push_back({root,{0,1,0},rootCol.r,rootCol.g,rootCol.b});
        for(int i=0;i<N;++i){
            const double u=double(i)/double(N-1);
            const float rim=float(1.-std::abs(2.*u-1.));
            Rgb c=mix({float(.98),float(.48),float(.50)},{float(1.),float(.86),float(.72)},.42f+.36f*rim);
            if(u<.12 || u>.88)c=mix(c,{float(.93),float(.36),float(.42)},.45f);
            out.tail.vertices.push_back({finPoint(i),{1,0,0},c.r,c.g,c.b});
        }
        for(int i=0;i+1<N;++i){
            const auto a=std::uint16_t(vStart+1+std::size_t(i));
            const auto b=std::uint16_t(vStart+2+std::size_t(i));
            const auto base=std::uint16_t(vStart);
            const auto& pa=out.tail.vertices[base].position;
            const auto& pb=out.tail.vertices[a].position;
            const auto& pc=out.tail.vertices[b].position;
            const double area=length(cross(pb-pa,pc-pa));
            if(area>1e-14)pushTri(out.tail,base,a,b);
        }
        computeNormals(out.tail,vStart,iStart);
    }

    // Soft rounded ear fins on the upper sides of the broad forehead. Keep
    // every point on its own side of the top centreline so the two ears stay
    // separate rounded lobes instead of wrapping over the head.
    for(double side:{-1.,1.}){
        const Vec root=flankPoint(torsoZ0,trunkLength,.25,1.18,scale,side,.004);
        const std::array<Vec,8> edge{{
            flankPoint(torsoZ0,trunkLength,.18,.95,scale,side,.012)+Vec{0,.040*scale,0},
            flankPoint(torsoZ0,trunkLength,.15,1.08,scale,side,.022)+Vec{0,.075*scale,0},
            flankPoint(torsoZ0,trunkLength,.17,1.25,scale,side,.030)+Vec{0,.085*scale,0},
            flankPoint(torsoZ0,trunkLength,.23,1.38,scale,side,.034)+Vec{0,.070*scale,0},
            flankPoint(torsoZ0,trunkLength,.31,1.38,scale,side,.028)+Vec{0,.045*scale,0},
            flankPoint(torsoZ0,trunkLength,.36,1.18,scale,side,.018)+Vec{0,.030*scale,0},
            flankPoint(torsoZ0,trunkLength,.33,.92,scale,side,.008)+Vec{0,.010*scale,0},
            flankPoint(torsoZ0,trunkLength,.28,.78,scale,side,.004),
        }};
        addFan(out.trunk,root,edge,[&](float u){
            return finColor(u,{float(.94),float(.35),float(.42)},{float(.99),float(.61),float(.56)},
                {float(1.),float(.86),float(.74)});
        });
    }

    // Small symmetric back crest between the ear fins, built in the x=0 plane.
    {
        const auto topPoint=[&](double t,double lift){
            const Profile p=lovelingTorsoProfile(t);
            return Vec{0.,(p.yCenter+p.hUp+lift)*scale,torsoZ0+trunkLength*t};
        };
        const Vec root=topPoint(.47,.002);
        const std::array<Vec,7> edge{{
            topPoint(.37,.006),topPoint(.34,.034),topPoint(.35,.060),
            topPoint(.42,.068),topPoint(.52,.052),topPoint(.60,.026),topPoint(.62,.004),
        }};
        addFan(out.trunk,root,edge,[&](float u){
            return finColor(u,{float(.93),float(.36),float(.42)},{float(.99),float(.67),float(.55)},
                {float(1.),float(.90),float(.76)});
        });
    }

    // Big rounded hug fins on the flanks, shaped like soft mitten paddles.
    for(double side:{-1.,1.}){
        const Vec root=flankPoint(torsoZ0,trunkLength,.34,-.12,scale,side,.004);
        const std::array<Vec,7> edge{{
            flankPoint(torsoZ0,trunkLength,.30,.42,scale,side,.020),
            flankPoint(torsoZ0,trunkLength,.36,.49,scale,side,.052),
            flankPoint(torsoZ0,trunkLength,.44,.42,scale,side,.074),
            flankPoint(torsoZ0,trunkLength,.52,.16,scale,side,.080),
            flankPoint(torsoZ0,trunkLength,.56,-.20,scale,side,.070),
            flankPoint(torsoZ0,trunkLength,.52,-.55,scale,side,.044),
            flankPoint(torsoZ0,trunkLength,.42,-.58,scale,side,.018),
        }};
        addFan(out.trunk,root,edge,[&](float u){
            return finColor(u,{float(.95),float(.41),float(.45)},{float(1.),float(.68),float(.60)},
                {float(1.),float(.90),float(.78)});
        });
    }

    // Two tiny rounded belly fins.
    for(double side:{-1.,1.}){
        const Vec root=flankPoint(torsoZ0,trunkLength,.50,-1.12,scale,side,.003);
        const std::array<Vec,5> edge{{
            flankPoint(torsoZ0,trunkLength,.45,-1.32,scale,side,.006),
            flankPoint(torsoZ0,trunkLength,.49,-1.52,scale,side,.012)+Vec{0,-.010*scale,0},
            flankPoint(torsoZ0,trunkLength,.55,-1.56,scale,side,.010)+Vec{0,-.012*scale,0},
            flankPoint(torsoZ0,trunkLength,.60,-1.35,scale,side,.004),
            flankPoint(torsoZ0,trunkLength,.58,-1.12,scale,side,.002),
        }};
        addFan(out.trunk,root,edge,[&](float u){
            return finColor(u,{float(.95),float(.45),float(.46)},{float(1.),float(.76),float(.62)},
                {float(1.),float(.92),float(.80)});
        });
    }

    // Oversized glossy eyes, set wide on the front face so they read from the
    // side and from the front. Each has a dark pupil, amber iris, cream rim
    // and a separate white catch-light.
    for(double side:{-1.,1.}){
        const double t=.135;
        const Profile p=lovelingTorsoProfile(t);
        const Vec center{side*(p.halfWidth*.90)*scale,(p.yCenter+p.hUp*.24)*scale,
                         torsoZ0+trunkLength*t};
        const double eyeR=.058*scale;
        addEye(out.trunk,center,eyeR,[side](Vec dir){
            const double out=dir.x*side;
            if(out>.30)return Rgb{float(.012),float(.016),float(.032)};
            if(out>.06)return Rgb{float(.82),float(.52),float(.20)};
            return Rgb{float(.99),float(.95),float(.86)};
        });
        const Vec glintDir=unit(Vec{side*.52,.62,-.58});
        addEye(out.trunk,center+glintDir*eyeR*.88,.017*scale,[](Vec){
            return Rgb{float(1.),float(.995),float(.98)};
        });
    }

    // Rosy cheek patches below and behind the eyes.
    for(double side:{-1.,1.}){
        const double t0=.215,theta0=-.26;
        const Vec center=flankPoint(torsoZ0,trunkLength,t0,theta0,scale,side,.002);
        std::vector<Vec> edge;
        for(int i=0;i<8;++i){
            const double a=2*Pi*double(i)/8.0;
            const double t=t0+.050*std::cos(a);
            const double theta=theta0+.44*std::sin(a);
            edge.push_back(flankPoint(torsoZ0,trunkLength,t,theta,scale,side,.002));
        }
        addPatch(out.trunk,edge,center,[&](float u){
            return mix({float(.99),float(.47),float(.48)},{float(1.),float(.62),float(.58)},u*.74f);
        });
    }

    // Small stitched smile across the blunt front face, curving up at the
    // corners. It follows the actual front ring ellipse and sits a few
    // millimetres proud of the surface so it stays visible from the front.
    {
        const auto smilePoint=[&](double s,double row){
            const double theta=-Pi*.5+s*.80+(row<.5?-.10:.10);
            const double t=.055+.013*s*s;
            const Profile p=lovelingTorsoProfile(t);
            const double sinT=std::sin(theta);
            const double x=p.halfWidth*std::cos(theta)*scale;
            const double y=(p.yCenter+(sinT>=0?p.hUp: p.hDown)*sinT)*scale;
            const double z=torsoZ0+trunkLength*t-.006*scale;
            return Vec{x,y,z};
        };
        addSheet(out.trunk,9,2,
            [&](int c,int r){
                const double s=2.0*double(c)/8.0-1.0;
                return smilePoint(s,double(r));
            },
            [](int,double){return Rgb{float(.42),float(.12),float(.16)};});
    }

    return out;
}
} // namespace leviathan
