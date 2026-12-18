#include "leviathan-fish-mesh.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <limits>

using namespace leviathan;

namespace {
int failures=0;
void check(bool ok,const char* what){
    if(!ok){std::fprintf(stderr,"FAIL fish mesh: %s\n",what);++failures;}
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
void validate(const FishMesh& m,const char* name,MeshBounds& b,bool requireVisuals){
    check(!m.vertices.empty()&&!m.indices.empty(),name);
    check(m.indices.size()%3==0,"triangles are complete");
    check(m.vertices.size()<65536,"16-bit index range");
    b=bounds(m);
    int darkEyes=0,brightFin=0;
    for(const auto& v:m.vertices){
        const auto& p=v.position;const auto& n=v.normal;
        check(std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z),"finite vertex position");
        check(std::isfinite(n.x)&&std::isfinite(n.y)&&std::isfinite(n.z),"finite vertex normal");
        const double len=length(n);
        check(std::abs(len-1.)<1e-9,"unit normal");
        check(std::isfinite(v.r)&&std::isfinite(v.g)&&std::isfinite(v.b),"finite color");
        check(v.r>=-0.001f&&v.r<=1.001f&&v.g>=-0.001f&&v.g<=1.001f&&v.b>=-0.001f&&v.b<=1.001f,
              "color in byte range");
        if(v.r<.03f&&v.g<.04f&&v.b<.05f)++darkEyes;
        if(v.r>.88f&&v.g>.60f&&v.b<.42f)++brightFin;
    }
    if(requireVisuals){
        check(darkEyes>0,"glassy pupil material present");
        check(brightFin>20,"yellow reef-fin material present");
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
    const auto fish=reefFishMesh();
    MeshBounds trunk{},tail{};
    validate(fish.trunk,"trunk mesh",trunk,true);
    validate(fish.tail,"tail mesh",tail,false);
    const auto totalTris=fish.trunk.triangleCount()+fish.tail.triangleCount();
    const auto totalVerts=fish.trunk.vertices.size()+fish.tail.vertices.size();
    check(totalTris<=2400&&totalTris>=1200,"detailed but bounded triangle count");
    check(totalVerts<=1600&&totalVerts>=600,"indexed vertex count");
    check(fish.trunk.triangleCount()>=900&&fish.tail.triangleCount()>=250,
          "torso and tail both have real render geometry");

    // The render shells must line up with DynamicTail's two rigid segments.
    const double tailLength=ReefFish.length*DynamicTail::TailLengthFraction;
    const double trunkLength=ReefFish.length-tailLength;
    const double torsoCenter=-ReefFish.length*.5*DynamicTail::TailFraction;
    const double tailCenter=ReefFish.length*.5*(1-DynamicTail::TailFraction);
    check(std::abs(trunk.minZ+trunkLength*.5)<1e-9,"snout starts at torso front");
    check(std::abs(tail.maxZ-tailLength*.5)<1e-9,"caudal tip reaches tail rear");
    check(std::abs((tail.maxZ+tailCenter)-(trunk.minZ+torsoCenter)-ReefFish.length)<1e-9,
          "mounted fish spans species length");
    check(std::abs(trunk.minX+trunk.maxX)<1e-9&&std::abs(tail.minX+tail.maxX)<1e-9,
          "bilateral symmetry about x=0");
    check(trunk.maxX-trunk.minX>.10&&trunk.maxX-trunk.minX<.28,"broad realistic fin span");
    check(trunk.maxY-trunk.minY>.34&&trunk.maxY-trunk.minY<.52,"deep reef-fish body and fins");
    check(tail.maxY-tail.minY>.22&&tail.maxY-tail.minY<.32,"tall forked caudal fin");

    // Body normals point outward, not merely normalized.
    int outward=0,checked=0;
    constexpr int rings=20,sides=20;
    for(int r=0;r<rings;r+=3){
        const double t=double(r)/(rings-1);
        const auto p=fishdetail::torsoProfile(t);
        for(int s=0;s<sides;s+=2){
            const auto& v=fish.trunk.vertices[std::size_t(r*sides+s)];
            const Vec radial{v.position.x,v.position.y-p.yCenter,0};
            if(length(radial)<.005)continue;
            ++checked;
            if(dot(v.normal,radial)>0)++outward;
        }
    }
    check(checked>50&&outward==checked,"body normals face outward");

    // A second build is deterministic and cheap; this is generation only,
    // not a hardware FPS claim. Frame path submits two static indexed draws.
    constexpr int builds=200;
    const auto start=std::chrono::steady_clock::now();
    std::size_t lastTris=0;
    for(int i=0;i<builds;++i){
        const auto again=reefFishMesh();
        lastTris=again.trunk.triangleCount()+again.tail.triangleCount();
    }
    const double elapsedMs=std::chrono::duration<double,std::milli>(
        std::chrono::steady_clock::now()-start).count();
    check(lastTris==totalTris,"repeat build deterministic");
    const double perBuildMs=elapsedMs/builds;
    check(perBuildMs<25.,"mesh generation stays off the frame budget");

    const double hz=120.,budgetMs=1000./hz;
    std::printf("PASS reef fish mesh: trunk=%zu verts/%zu tris tail=%zu verts/%zu tris "
                "total=%zu tris; height=%.3f m span=%.3f m; draw_calls=2/eye; "
                "120Hz budget=%.2f ms; build=%.3f ms\n",
                fish.trunk.vertices.size(),fish.trunk.triangleCount(),
                fish.tail.vertices.size(),fish.tail.triangleCount(),
                totalTris,trunk.maxY-trunk.minY,trunk.maxX-trunk.minX,
                budgetMs,perBuildMs);
    return failures?1:0;
}
