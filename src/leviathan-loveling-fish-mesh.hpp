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
};
inline Vec lovelingRotateY(double yaw,Vec v){
    const double c=std::cos(yaw),s=std::sin(yaw);
    return {v.x*c+v.z*s,v.y,-v.x*s+v.z*c};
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

    // Soft rounded ear fins on top, one on each side of the broad forehead.
    for(double side:{-1.,1.}){
        const Vec root=flankPoint(torsoZ0,trunkLength,.24,1.05,scale,side,.004);
        const std::array<Vec,8> edge{{
            flankPoint(torsoZ0,trunkLength,.20,1.42,scale,side,.006),
            flankPoint(torsoZ0,trunkLength,.17,1.70,scale,side,.012)+Vec{0,.012*scale,0},
            flankPoint(torsoZ0,trunkLength,.17,1.98,scale,side,.020)+Vec{0,.026*scale,0},
            flankPoint(torsoZ0,trunkLength,.20,2.22,scale,side,.026)+Vec{0,.024*scale,.008*scale},
            flankPoint(torsoZ0,trunkLength,.26,2.34,scale,side,.022)+Vec{0,.010*scale,.020*scale},
            flankPoint(torsoZ0,trunkLength,.32,2.18,scale,side,.016),
            flankPoint(torsoZ0,trunkLength,.34,1.82,scale,side,.008),
            flankPoint(torsoZ0,trunkLength,.30,1.32,scale,side,.004),
        }};
        addFan(out.trunk,root,edge,[&](float u){
            return finColor(u,{float(.94),float(.35),float(.42)},{float(.99),float(.61),float(.56)},
                {float(1.),float(.86),float(.74)});
        });
    }

    // Short, rounded back crest between the ear fins for a clear silhouette.
    {
        const Vec root=flankPoint(torsoZ0,trunkLength,.47,1.57,scale,1,.002);
        const std::array<Vec,7> edge{{
            flankPoint(torsoZ0,trunkLength,.39,1.35,scale,1,.004),
            flankPoint(torsoZ0,trunkLength,.35,1.57,scale,1,.012)+Vec{0,.020*scale,0},
            flankPoint(torsoZ0,trunkLength,.37,1.78,scale,1,.010)+Vec{0,.026*scale,0},
            flankPoint(torsoZ0,trunkLength,.44,1.90,scale,1,.006)+Vec{0,.018*scale,.018*scale},
            flankPoint(torsoZ0,trunkLength,.52,1.80,scale,1,.004)+Vec{0,.010*scale,.022*scale},
            flankPoint(torsoZ0,trunkLength,.57,1.57,scale,1,.002),
            flankPoint(torsoZ0,trunkLength,.54,1.32,scale,1,.002),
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
