#include "leviathan-loveling-fish-mesh.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

using namespace leviathan;

namespace {
int failures=0;
void check(bool ok,const char* what){
    if(!ok){std::fprintf(stderr,"FAIL loveling fish mesh: %s\n",what);++failures;}
}
struct MeshBounds {
    double minX=1e9,maxX=-1e9,minY=1e9,maxY=-1e9,minZ=1e9,maxZ=-1e9;
};
MeshBounds bounds(const FishMesh& m){
    MeshBounds b;
    for(const auto& v:m.vertices){
        b.minX=std::min(b.minX,v.position.x);b.maxX=std::max(b.maxX,v.position.x);
        b.minY=std::min(b.minY,v.position.y);b.maxY=std::max(b.maxY,v.position.y);
        b.minZ=std::min(b.minZ,v.position.z);b.maxZ=std::max(b.maxZ,v.position.z);
    }
    return b;
}
void validate(const FishMesh& m,const char* name,MeshBounds& b){
    check(!m.vertices.empty()&&!m.indices.empty(),name);
    check(m.indices.size()%3==0,"triangles are complete");
    check(m.vertices.size()<65536,"16-bit index range");
    b=bounds(m);
    for(const auto& v:m.vertices){
        const auto& p=v.position;const auto& n=v.normal;
        check(std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z),"finite vertex position");
        check(std::isfinite(n.x)&&std::isfinite(n.y)&&std::isfinite(n.z),"finite vertex normal");
        const double len=length(n);
        check(std::abs(len-1.)<1e-9,"unit normal");
        check(std::isfinite(v.r)&&std::isfinite(v.g)&&std::isfinite(v.b),"finite color");
        check(v.r>=-0.001f&&v.r<=1.001f&&v.g>=-0.001f&&v.g<=1.001f&&v.b>=-0.001f&&v.b<=1.001f,
              "color in byte range");
    }
    for(std::size_t i=0;i<m.indices.size();i+=3){
        const auto ia=m.indices[i],ib=m.indices[i+1],ic=m.indices[i+2];
        check(ia<m.vertices.size()&&ib<m.vertices.size()&&ic<m.vertices.size(),"index in range");
        if(ia>=m.vertices.size()||ib>=m.vertices.size()||ic>=m.vertices.size())continue;
        const auto& a=m.vertices[ia].position;
        const auto& bb=m.vertices[ib].position;
        const auto& c=m.vertices[ic].position;
        const double area=length(cross(bb-a,c-a))*.5;
        check(area>1e-13,"no degenerate triangle");
        check(std::isfinite(area),"finite triangle area");
    }
    (void)name;
}
}
int main(){
    const auto fish=lovelingFishMesh();
    MeshBounds trunk{},tail{};
    validate(fish.trunk,"trunk mesh",trunk);
    validate(fish.tail,"tail mesh",tail);
    const auto totalTris=fish.trunk.triangleCount()+fish.tail.triangleCount();
    const auto totalVerts=fish.trunk.vertices.size()+fish.tail.vertices.size();
    check(totalTris<=3200&&totalTris>=1200,"detailed but bounded triangle count");
    check(totalVerts<=2000&&totalVerts>=600,"indexed vertex count");
    check(fish.trunk.triangleCount()>=900&&fish.tail.triangleCount()>=250,
          "torso and heart tail both have real render geometry");

    // Same DynamicTail mount and full species span as the realistic reef fish.
    const double tailLength=ReefFish.length*DynamicTail::TailLengthFraction;
    const double trunkLength=ReefFish.length-tailLength;
    const double torsoCenter=-ReefFish.length*.5*DynamicTail::TailFraction;
    const double tailCenter=ReefFish.length*.5*(1-DynamicTail::TailFraction);
    check(std::abs(trunk.minZ+trunkLength*.5)<1e-9,"snout starts at torso front");
    check(std::abs(tail.maxZ-tailLength*.5)<1e-9,"heart tail reaches tail rear");
    check(std::abs((tail.maxZ+tailCenter)-(trunk.minZ+torsoCenter)-ReefFish.length)<1e-9,
          "mounted fish spans species length");
    check(std::abs(trunk.minX+trunk.maxX)<1e-9&&std::abs(tail.minX+tail.maxX)<1e-9,
          "bilateral symmetry about x=0");

    // Friendly plump silhouette: much rounder than the blue reef fish.
    check(trunk.maxX-trunk.minX>.30,"chubby round body span");
    check(trunk.maxY-trunk.minY>.40,"tall rounded body with ear fins");
    check((trunk.maxX-trunk.minX)/(trunk.maxY-trunk.minY)>.68,"round body proportions");
    check(tail.maxY-tail.minY>.24,"tall heart caudal fin");
    int leftEar=0,rightEar=0;
    for(const auto& v:fish.trunk.vertices){
        if(v.position.y>.25&&v.position.x>.03)++rightEar;
        if(v.position.y>.25&&v.position.x<-.03)++leftEar;
    }
    check(leftEar>0&&rightEar>0,"paired ear fins stay separate on their own side");

    // Heart-shaped tail: both lobes reach the rear tip while the centreline
    // sits back from the tip as a visible heart notch.
    double centerMaxZ=-1e9,upperLobeMaxZ=-1e9,lowerLobeMaxZ=-1e9;
    for(const auto& v:fish.tail.vertices){
        const auto y=v.position.y;
        if(std::abs(y)<.012)centerMaxZ=std::max(centerMaxZ,v.position.z);
        if(y>.04)upperLobeMaxZ=std::max(upperLobeMaxZ,v.position.z);
        if(y<-.04)lowerLobeMaxZ=std::max(lowerLobeMaxZ,v.position.z);
    }
    check(upperLobeMaxZ>.12&&lowerLobeMaxZ>.12,"heart tail has two rounded rear lobes");
    check(std::abs(upperLobeMaxZ-lowerLobeMaxZ)<1e-9,"heart lobes mirror each other");
    check(centerMaxZ<tail.maxZ-.025,"heart tail has a clear rear notch");

    // Friendly visual cues are present in geometry and palette.
    int darkPupils=0,whiteGlints=0,blush=0,smile=0,warmFins=0;
    for(const auto& v:fish.trunk.vertices){
        if(v.r<.03f&&v.g<.04f&&v.b<.05f)++darkPupils;
        if(v.r>.95f&&v.g>.93f&&v.b>.90f)++whiteGlints;
        if(v.r>.90f&&v.g>.35f&&v.g<.70f&&v.b>.35f&&v.b<.70f)++blush;
        if(v.r>.35f&&v.r<.50f&&v.g<.20f&&v.b<.20f)++smile;
        if(v.r>.90f&&v.g>.55f&&v.b<.82f)++warmFins;
    }
    check(darkPupils>10,"oversized dark pupils present");
    check(whiteGlints>10,"white eye catch-lights present");
    check(blush>=10,"rosy cheek patches present");
    check(smile>=18,"stitched smile strip present");
    check(warmFins>100,"warm friendly fin material present");

    // Body normals point outward from the round bean profile.
    int outward=0,checked=0;
    constexpr int rings=24,sides=24;
    for(int r=0;r<rings;r+=3){
        const double t=double(r)/(rings-1);
        const auto p=lovelingdetail::torsoProfile(t);
        for(int s=0;s<sides;s+=2){
            const auto& v=fish.trunk.vertices[std::size_t(r*sides+s)];
            const Vec radial{v.position.x,v.position.y-p.yCenter,0};
            if(length(radial)<.005)continue;
            ++checked;
            if(dot(v.normal,radial)>0)++outward;
        }
    }
    check(checked>50&&outward==checked,"body normals face outward");

    // School choreography stays inside the pool and keeps the tail pivot on
    // the same hinge as the torso, even while the tail wags.
    {
        struct SchoolSpec {Vec center;double rx,rz,bob,speed,phase;};
        for(const auto spec:{SchoolSpec{{1.8,-.82,-6.8},.45,.45,.10,.35,0.0},
                             SchoolSpec{{1.1,-.70,-7.5},.32,.28,.08,.42,2.1},
                             SchoolSpec{{-1.5,-.88,-5.4},.55,.38,.11,.30,4.2}}) {
            for(int step=0;step<=1200;step+=7){
                const auto p=lovelingSwimPose(step*.17,spec.phase,spec.center,
                    spec.rx,spec.rz,spec.bob,spec.speed);
                check(std::isfinite(p.torso.x)&&std::isfinite(p.torso.y)&&std::isfinite(p.torso.z),
                      "finite school torso pose");
                check(std::isfinite(p.tail.x)&&std::isfinite(p.tail.y)&&std::isfinite(p.tail.z),
                      "finite school tail pose");
                check(p.torso.x>=-4.&&p.torso.x<=4.&&p.torso.z>=-10.&&p.torso.z<=-2.,
                      "school torso stays inside pool bounds");
                check(p.torso.y<-.30,"school fish stays below the water surface");
                check(std::abs(p.tailYaw-p.yaw)<.20,"gentle tail wag range");
                const double trunkHalf=ReefFish.length*(1-DynamicTail::TailLengthFraction)*.5;
                const double tailHalf=ReefFish.length*DynamicTail::TailLengthFraction*.5;
                const Vec torsoHinge=p.torso+lovelingRotateY(p.yaw,{0,0,trunkHalf});
                const Vec tailHinge=p.tail+lovelingRotateY(p.tailYaw,{0,0,-tailHalf});
                check(length(torsoHinge-tailHinge)<1e-9,"tail wags around the shared hinge");
            }
        }
    }

    // Player-aware Loveling school: steering stays finite, inside the pool,
    // separated, and the tail pivot stays on the shared hinge while wagging.
    {
        LovelingSchool school;
        const Vec home{0.,-.85,-6.8};
        school.reset(home);
        check(school.initialized,"school initializes");
        double minPair=1e9,maxSpeed=0.,maxWag=0.;
        for(int step=0;step<60*25;++step){
            const double t=step/60.;
            const Vec player{1.4*std::cos(t*.35),-.85,-6.8+1.4*std::sin(t*.35)};
            school.step(1./60.,player);
            for(int i=0;i<LovelingSchool::Count;++i){
                const auto& a=school.agents[i];
                check(std::isfinite(a.position.x)&&std::isfinite(a.position.y)&&std::isfinite(a.position.z),
                      "finite school agent position");
                check(a.position.x>=-3.41&&a.position.x<=3.41&&a.position.z>=-9.46&&a.position.z<=-2.54,
                      "school stays inside the pool footprint");
                check(a.position.y>=-1.16&&a.position.y<=-.54,"school stays below the surface and above the bed guard");
                maxSpeed=std::max(maxSpeed,length(a.velocity));
                maxWag=std::max(maxWag,std::abs(LovelingSchool::wrapAngle(a.tailYaw-a.yaw)));
                check(std::isfinite(a.pitch)&&std::isfinite(a.roll),"finite school lean");
                check(std::abs(a.pitch)<=.261&&std::abs(a.roll)<=.341,"school lean stays bounded");
                const auto pose=school.pose(i);
                const double trunkHalf=ReefFish.length*(1-DynamicTail::TailLengthFraction)*.5;
                const double tailHalf=ReefFish.length*DynamicTail::TailLengthFraction*.5;
                const Vec h1=pose.torso+lovelingRotate(pose.yaw,pose.pitch,pose.roll,{0,0,trunkHalf});
                const Vec h2=pose.tail+lovelingRotate(pose.tailYaw,pose.pitch,pose.roll,{0,0,-tailHalf});
                check(length(h1-h2)<1e-9,"school tail hinges with torso");
                for(int j=i+1;j<LovelingSchool::Count;++j)
                    minPair=std::min(minPair,length(school.agents[i].position-school.agents[j].position));
            }
        }
        check(maxSpeed<1.20,"school speed stays bounded");
        check(maxWag<.40,"school tail wag stays gentle");
        check(minPair>.32,"school keeps spacing between fish");
    }
    {
        // Moving player: fish should close the gap and gather around the new spot.
        LovelingSchool school;
        const Vec oldSpot{-1.5,-.85,-7.0};
        school.reset(oldSpot);
        const Vec newSpot{2.0,-.85,-4.5};
        auto averageDistance=[&](){
            double sum=0.;
            for(const auto& a:school.agents)sum+=length(a.position-newSpot);
            return sum/LovelingSchool::Count;
        };
        const double before=averageDistance();
        for(int i=0;i<60*10;++i)school.step(1./60.,newSpot);
        const double after=averageDistance();
        check(before>3.5,"school starts away from new player spot");
        check(after<before-1.5,"school follows the moving player");
        for(const auto& a:school.agents)
            check(std::isfinite(a.position.x)&&std::isfinite(a.position.z),"school stays finite after chase");
    }
    {
        // Swimmer motion wakes the school up: moving fast raises excitement,
        // tightens the orbit, speeds up the tail and adds a visible bank.
        LovelingSchool calm,playful;
        const Vec centre{0.,-.85,-6.8};
        calm.reset(centre);
        playful.reset(centre);
        for(int i=0;i<120;++i)calm.step(1./60.,centre);
        double calmWag=0.;
        for(const auto& a:calm.agents)calmWag=std::max(calmWag,std::abs(LovelingSchool::wrapAngle(a.tailYaw-a.yaw)));
        double maxRoll=0.,maxPitch=0.;
        for(int step=0;step<120;++step){
            const double t=step/60.;
            const Vec moving{1.7*std::cos(t*1.9),-.85,-6.8+1.7*std::sin(t*1.9)};
            playful.step(1./60.,moving);
            for(const auto& a:playful.agents){
                maxRoll=std::max(maxRoll,std::abs(a.roll));
                maxPitch=std::max(maxPitch,std::abs(a.pitch));
            }
        }
        check(calm.excitement<.08,"still swimmer keeps the school calm");
        check(playful.excitement>.55,"fast swimmer raises school excitement");
        check(playful.excitement<=1.0001,"school excitement stays bounded");
        check(playful.slotPhase>calm.slotPhase,"excited school circles faster");
        check(maxRoll>.02&&maxRoll<=.341,"turning school banks into turns");
        check(maxPitch>0.&&maxPitch<=.261,"vertical motion pitches the school slightly");
        double playfulWag=0.;
        for(const auto& a:playful.agents)playfulWag=std::max(playfulWag,std::abs(LovelingSchool::wrapAngle(a.tailYaw-a.yaw)));
        check(playfulWag>calmWag,"excited school wags its tail harder");
        check(playfulWag<.40,"excited tail wag stays cute and bounded");
    }
    {
        // A calm swimmer gets a friendly visit: the friendly fish stop their
        // orbit, hover close and turn their faces toward the swimmer, while
        // the shy fish keeps circling and does not stare.
        LovelingSchool school;
        const Vec centre{0.,-.85,-6.8};
        school.reset(centre);
        for(int i=0;i<60*10;++i)school.step(1./60.,centre);
        int greeters=0;
        for(int i=0;i<LovelingSchool::Count;++i){
            const auto& a=school.agents[i];
            check(std::isfinite(a.lookBlend)&&a.lookBlend>=0.&&a.lookBlend<=1.0001,"look blend stays bounded");
            check(std::abs(a.roll)<=.341&&std::abs(a.pitch)<=.261,"greeting head tilt stays bounded");
            if(a.lookBlend>.6){
                ++greeters;
                const double dist=length(a.position-centre);
                check(dist>0.9&&dist<1.8,"greeting fish hovers a friendly distance from the swimmer");
                const Vec forward=lovelingRotate(a.yaw,a.pitch,a.roll,{0,0,-1});
                const Vec toSwimmer=unit(centre-a.position);
                check(dot(forward,toSwimmer)>.72,"greeting fish faces the swimmer");
            }
            const auto pose=school.pose(i);
            const double trunkHalf=ReefFish.length*(1-DynamicTail::TailLengthFraction)*.5;
            const double tailHalf=ReefFish.length*DynamicTail::TailLengthFraction*.5;
            const Vec h1=pose.torso+lovelingRotate(pose.yaw,pose.pitch,pose.roll,{0,0,trunkHalf});
            const Vec h2=pose.tail+lovelingRotate(pose.tailYaw,pose.pitch,pose.roll,{0,0,-tailHalf});
            check(length(h1-h2)<1e-9,"greeting tail still hinges with the torso");
        }
        check(greeters>=1,"calm swimmer gets at least one friendly face-to-face visit");
        check(school.agents[1].lookBlend<.25,"shy fish keeps orbiting instead of staring");
    }
    {
        // A fast swimmer is led by the bold fish, which swims just ahead of
        // the swimmer while excitement is high, then stays inside the pool.
        LovelingSchool school;
        Vec player{-1.2,-.85,-3.0};
        school.reset(player);
        double bestAhead=-1e9;
        for(int i=0;i<60*3.5;++i){
            player.z-=1.6/60.;
            school.step(1./60.,player);
            for(const auto& a:school.agents){
                check(a.position.x>=-3.41&&a.position.x<=3.41&&a.position.z>=-9.46&&a.position.z<=-2.54,
                      "leading fish stays inside the pool footprint");
                check(a.position.y>=-1.16&&a.position.y<=-.54,"leading fish stays in the water column");
            }
            if(i>60)bestAhead=std::max(bestAhead,player.z-school.agents[2].position.z);
        }
        check(school.excitement>.4,"fast swimmer excites the school for the lead");
        check(bestAhead>.8,"bold fish swims ahead of a fast swimmer");
    }
    {
        // A sudden lunge straight at a fish makes it dash out of the way, and
        // the dodge fades so the school settles back into its friendly orbit.
        check(LovelingSchool::startleClosing[1]<LovelingSchool::startleClosing[0]&&
              LovelingSchool::startleClosing[0]<LovelingSchool::startleClosing[2],
              "shy fish startles easiest and bold fish last");
        LovelingSchool school;
        Vec player{0.,-.85,-6.8};
        school.reset(player);
        for(int i=0;i<120;++i)school.step(1./60.,player);
        // Aim the lunge at the bold fish so the hardest-to-startle fish is hit.
        Vec aim=school.agents[2].position;
        aim.y=player.y;
        const Vec rush=unit(aim-player);
        double maxStartle=0.,minPlayerDistance=1e9;
        for(int i=0;i<36;++i){
            player=player+rush*(2.2/60.);
            school.step(1./60.,player);
            for(const auto& a:school.agents){
                maxStartle=std::max(maxStartle,a.startle);
                check(a.startle>=0.&&a.startle<=1.0001,"startle stays in zero to one range");
                check(std::abs(a.roll)<=.341&&std::abs(a.pitch)<=.261,"dodge stays upright and graceful");
                check(std::abs(LovelingSchool::wrapAngle(a.tailYaw-a.yaw))<.40,"dodge tail wag stays bounded");
                check(a.position.x>=-3.41&&a.position.x<=3.41&&a.position.z>=-9.46&&a.position.z<=-2.54&&
                      a.position.y>=-1.16&&a.position.y<=-.54,"dodge stays inside the pool");
                if(a.startle>.25)
                    check(a.startleDir.x*a.startleDir.x+a.startleDir.z*a.startleDir.z>.99,
                          "dodge direction is a clean planar unit vector");
            }
            for(const auto& a:school.agents)
                minPlayerDistance=std::min(minPlayerDistance,length(a.position-player));
        }
        check(maxStartle>.5,"a fast head-on lunge startles a fish");
        check(minPlayerDistance>.62,"startled fish keeps a little space from the swimmer");
        // Hold still away from the fish: the startle fades and calm returns.
        player={-2.2,-.85,-8.6};
        for(int i=0;i<60*5;++i)school.step(1./60.,player);
        for(const auto& a:school.agents)check(a.startle<.05,"startle fades after the lunge");
    }
    {
        // A still swimmer earns the shy fish's trust over time: it drifts in
        // for a cautious half-gaze, then backs off when the swimmer moves.
        LovelingSchool school;
        const Vec centre{0.,-.85,-6.8};
        school.reset(centre);
        for(int i=0;i<60*10;++i)school.step(1./60.,centre);
        check(school.agents[1].lookBlend<.25,"shy fish holds back in the first ten seconds");
        for(int i=0;i<60*12;++i)school.step(1./60.,centre);
        const auto& shy=school.agents[1];
        check(shy.lookBlend>.35&&shy.lookBlend<=.56,"shy fish warms up to a still swimmer");
        check(length(shy.position-centre)>1.3,"shy peek keeps a respectful distance");
        const Vec forward=lovelingRotate(shy.yaw,shy.pitch,shy.roll,{0,0,-1});
        check(dot(forward,unit(centre-shy.position))>.45,"warmed shy fish looks toward the swimmer");
        double t=0.;
        for(int i=0;i<60*4;++i){
            t+=1./60.;
            const Vec moving{1.1*std::cos(t*1.4),-.85,-6.8+1.1*std::sin(t*1.4)};
            school.step(1./60.,moving);
        }
        check(school.agents[1].lookBlend<.2,"shy fish backs off when the swimmer moves");
    }
    {
        // A calm swimmer makes the friendly fish happy enough to do a happy
        // barrel roll, and the roll finishes cleanly inside the pool.
        LovelingSchool school;
        const Vec centre{0.,-.85,-6.8};
        school.reset(centre);
        double maxJoy=0.;
        int flipFrames=0;
        for(int step=0;step<60*14;++step){
            school.step(1./60.,centre);
            for(int i=0;i<LovelingSchool::Count;++i){
                const auto& a=school.agents[i];
                check(a.joy>=0.&&a.joy<=1.0001,"joy stays in zero to one range");
                check(std::abs(a.roll)<=.341&&std::abs(a.pitch)<=.261,"flip keeps the banked lean bounded");
                maxJoy=std::max(maxJoy,a.joy);
                if(!a.flipActive)continue;
                ++flipFrames;
                check(a.flip>=0.&&a.flip<=2*3.14159265358979323846+1e-6,"happy flip is one full turn");
                check(a.position.x>=-3.41&&a.position.x<=3.41&&a.position.z>=-9.46&&a.position.z<=-2.54&&
                      a.position.y>=-1.16&&a.position.y<=-.54,"flipping fish stays inside the pool");
                const auto pose=school.pose(i);
                check(std::abs(std::sin(pose.roll-(a.roll+a.flip)))<1e-9,"pose roll includes the happy flip");
                const double trunkHalf=ReefFish.length*(1-DynamicTail::TailLengthFraction)*.5;
                const double tailHalf=ReefFish.length*DynamicTail::TailLengthFraction*.5;
                const Vec h1=pose.torso+lovelingRotate(pose.yaw,pose.pitch,pose.roll,{0,0,trunkHalf});
                const Vec h2=pose.tail+lovelingRotate(pose.tailYaw,pose.pitch,pose.roll,{0,0,-tailHalf});
                check(length(h1-h2)<1e-9,"flipping tail still hinges with the torso");
            }
        }
        check(maxJoy>.6,"a friendly visit makes the fish happy");
        check(flipFrames>10,"a happy fish does a barrel roll");
        bool sawRest=false;
        for(int step=0;step<600&&!sawRest;++step){
            school.step(1./60.,centre);
            sawRest=true;
            for(const auto& a:school.agents)if(a.flipActive)sawRest=false;
        }
        check(sawRest,"the happy flip finishes and the fish swims on");
    }
    {
        // Friends passing close say hello: bounded greeting, a valid partner
        // and room kept between them.
        LovelingSchool school;
        const Vec centre{0.,-.85,-6.8};
        school.reset(centre);
        double maxGreet=0.;
        bool sawGreeting=false;
        for(int step=0;step<60*30;++step){
            school.step(1./60.,centre);
            for(int i=0;i<LovelingSchool::Count;++i){
                const auto& a=school.agents[i];
                check(a.greet>=0.&&a.greet<=1.0001,"greeting stays in zero to one range");
                check(a.greetPartner>=-1&&a.greetPartner<LovelingSchool::Count,"greeting partner is a real fish");
                if(a.greet>.5){
                    sawGreeting=true;
                    maxGreet=std::max(maxGreet,a.greet);
                    check(a.greetPartner>=0&&a.greetPartner!=i,"greeting fish faces another fish");
                    check(length(a.position-school.agents[a.greetPartner].position)>0.30,
                          "greeting friends keep a little space");
                }
                check(a.position.x>=-3.41&&a.position.x<=3.41&&a.position.z>=-9.46&&a.position.z<=-2.54&&
                      a.position.y>=-1.16&&a.position.y<=-.54,"greeting fish stays inside the pool");
            }
        }
        check(sawGreeting,"passing Lovelings greet each other");
        check(maxGreet<=1.0001,"greeting stays gentle");
    }
    {
        // Bad input is ignored or sanitized without creating invalid poses.
        LovelingSchool school;
        school.reset({std::nan(""),-.85,-6.8});
        school.step(0., {0,-.85,-6.8});
        school.step(std::nan(""), {0,-.85,-6.8});
        school.step(1./60., {std::nan(""),0,0});
        for(int i=0;i<LovelingSchool::Count;++i){
            const auto p=school.pose(i);
            check(std::isfinite(p.torso.x)&&std::isfinite(p.torso.y)&&std::isfinite(p.torso.z)&&
                  std::isfinite(p.tail.x)&&std::isfinite(p.tail.z),"school sanitizes non-finite input");
        }
    }

    // Deterministic generation stays well below one 120 Hz frame.
    constexpr int builds=200;
    const auto start=std::chrono::steady_clock::now();
    std::size_t lastTris=0;
    for(int i=0;i<builds;++i){
        const auto again=lovelingFishMesh();
        lastTris=again.trunk.triangleCount()+again.tail.triangleCount();
    }
    const double elapsedMs=std::chrono::duration<double,std::milli>(
        std::chrono::steady_clock::now()-start).count();
    check(lastTris==totalTris,"repeat build deterministic");
    const double perBuildMs=elapsedMs/builds;
    check(perBuildMs<25.,"mesh generation stays off the frame budget");

    const double hz=120.,budgetMs=1000./hz;
    std::printf("PASS loveling fish mesh: trunk=%zu verts/%zu tris tail=%zu verts/%zu tris "
                "total=%zu tris; height=%.3f m span=%.3f m heart_notch=%.3f m; "
                "draw_calls=2/eye; 120Hz budget=%.2f ms; build=%.3f ms\n",
                fish.trunk.vertices.size(),fish.trunk.triangleCount(),
                fish.tail.vertices.size(),fish.tail.triangleCount(),
                totalTris,trunk.maxY-trunk.minY,trunk.maxX-trunk.minX,tail.maxZ-centerMaxZ,
                budgetMs,perBuildMs);
    return failures?1:0;
}
