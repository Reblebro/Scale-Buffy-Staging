#pragma once
#include "leviathan-dynamic-tail.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace leviathan {
// Procedural render mesh for the articulated reef fish in the Quest lab.
// The two shells use the same torso/tail split as DynamicTail; the physics
// body remains the reduced-order rigid segments. Geometry is built once on
// load into static GPU buffers so the frame path only submits two draws.
struct FishVertex {
    Vec position, normal;
    float r, g, b;
};
struct FishMesh {
    std::vector<FishVertex> vertices;
    std::vector<std::uint16_t> indices;
    std::size_t triangleCount()const{return indices.size()/3;}
};
struct ReefFishMesh {
    FishMesh trunk, tail;
};

namespace fishdetail {
struct Rgb {float r,g,b;};
inline Rgb tidy(Rgb c){
    return {std::clamp(c.r,0.f,1.f),std::clamp(c.g,0.f,1.f),std::clamp(c.b,0.f,1.f)};
}
inline Rgb mix(Rgb a,Rgb b,float u){
    return tidy({a.r+(b.r-a.r)*u,a.g+(b.g-a.g)*u,a.b+(b.b-a.b)*u});
}
inline float smooth(float a,float b,float x){
    if(a==b)return x>=b?1.f:0.f;
    const float u=std::clamp((x-a)/(b-a),0.f,1.f);
    return u*u*(3.f-2.f*u);
}
inline float bump(float x,float width){
    const float u=x/width;
    return std::exp(-u*u);
}
struct Profile {double hUp{},hDown{},halfWidth{},yCenter{};};
inline double sampleKeys(const double* t,const double* v,std::size_t n,double x){
    if(x<=t[0])return v[0];
    if(x>=t[n-1])return v[n-1];
    for(std::size_t i=1;i<n;++i)if(x<=t[i]){
        double u=(x-t[i-1])/(t[i]-t[i-1]);
        u=u*u*(3.-2.*u);
        return v[i-1]+(v[i]-v[i-1])*u;
    }
    return v[n-1];
}
inline Profile profileAt(const double* t,const double* up,const double* down,
                         const double* width,const double* yc,std::size_t n,double x){
    return {sampleKeys(t,up,n,x),sampleKeys(t,down,n,x),
            sampleKeys(t,width,n,x),sampleKeys(t,yc,n,x)};
}
inline Profile torsoProfile(double t){
    static constexpr double ts[]={0.,.06,.14,.24,.36,.50,.64,.78,.90,1.};
    static constexpr double up[]={.004,.032,.072,.110,.135,.143,.130,.095,.058,.038};
    static constexpr double down[]={.003,.025,.056,.086,.108,.122,.112,.082,.050,.033};
    static constexpr double width[]={.003,.014,.026,.038,.047,.051,.046,.036,.025,.016};
    static constexpr double yc[]={0.,.002,.004,.004,.002,0.,-.003,-.004,-.002,0.};
    return profileAt(ts,up,down,width,yc,sizeof(ts)/sizeof(ts[0]),t);
}
inline Profile tailProfile(double t){
    static constexpr double ts[]={0.,.25,.5,.75,1.};
    static constexpr double up[]={.038,.032,.028,.026,.024};
    static constexpr double down[]={.033,.028,.025,.023,.021};
    static constexpr double width[]={.016,.014,.012,.011,.010};
    static constexpr double yc[]={0.,.001,.001,0.,0.};
    return profileAt(ts,up,down,width,yc,sizeof(ts)/sizeof(ts[0]),t);
}
inline Rgb bodyColor(double t,double s){
    const Rgb back{float(.015),float(.045),float(.19)};
    const Rgb flank{float(.025),float(.34),float(.67)};
    const Rgb upperMid{float(.06),float(.60),float(.82)};
    const Rgb belly{float(.62),float(.87),float(.90)};
    const Rgb bellyPale{float(.84),float(.96),float(.95)};
    Rgb c;
    if(s>=0.){
        if(s<.55)c=mix(flank,upperMid,float(s/.55));
        else c=mix(upperMid,back,float((s-.55)/.45));
    }else{
        const double u=-s;
        if(u<.55)c=mix(flank,belly,float(u/.55));
        else c=mix(belly,bellyPale,float((u-.55)/.45));
    }
    const float stripe=bump(float(s+.08),.18f);
    c=mix(c,{float(.22),float(.95),float(.99)},float(.38*stripe));
    const float saddle=smooth(.10f,.25f,float(t))*(1.f-smooth(.78f,.96f,float(t)))*
        bump(float(s-.34),.24f);
    c=mix(c,{float(.008),float(.018),float(.09)},float(.34*saddle));
    const float gill=bump(float(t-.17),.028f)*(1.f-smooth(.15f,.62f,float(std::abs(s))));
    c=mix(c,{float(.02),float(.07),float(.12)},float(.34*gill));
    const float snout=1.f-smooth(0.f,.06f,float(t));
    c=mix(c,{float(.11),float(.19),float(.23)},float(.46*snout));
    const float collar=smooth(.90f,.99f,float(t));
    c=mix(c,{float(.01),float(.025),float(.11)},float(.46*collar));
    return c;
}
inline Rgb tailColor(double t,double s){
    // Start exactly on the torso's dark rear collar at the hinge and warm
    // toward gold as the peduncle meets the caudal fin.
    Rgb c=bodyColor(1.,s);
    const float warm=smooth(0.f,.88f,float(t));
    c=mix(c,{float(.92),float(.58),float(.11)},float(.56*warm));
    return c;
}
inline void pushTri(FishMesh& m,std::uint16_t a,std::uint16_t b,std::uint16_t c){
    m.indices.insert(m.indices.end(),{a,b,c});
}
inline void pushTriFacing(FishMesh& m,std::uint16_t a,std::uint16_t b,std::uint16_t c,Vec away){
    const auto& v=m.vertices;
    if(dot(cross(v[b].position-v[a].position,v[c].position-v[a].position),away)<0)
        std::swap(b,c);
    pushTri(m,a,b,c);
}
inline void computeNormals(FishMesh& m,std::size_t vStart,std::size_t iStart){
    for(std::size_t i=vStart;i<m.vertices.size();++i)m.vertices[i].normal={};
    for(std::size_t i=iStart;i+2<m.indices.size();i+=3){
        const auto ia=m.indices[i],ib=m.indices[i+1],ic=m.indices[i+2];
        const auto& a=m.vertices[ia];const auto& b=m.vertices[ib];const auto& c=m.vertices[ic];
        const Vec n=cross(b.position-a.position,c.position-a.position);
        if(!std::isfinite(n.x)||!std::isfinite(n.y)||!std::isfinite(n.z))continue;
        m.vertices[ia].normal+=n;m.vertices[ib].normal+=n;m.vertices[ic].normal+=n;
    }
    for(std::size_t i=vStart;i<m.vertices.size();++i){
        Vec n=m.vertices[i].normal;
        const double len=length(n);
        if(!std::isfinite(len)||len<1e-12)m.vertices[i].normal={0,1,0};
        else m.vertices[i].normal=n*(1./len);
    }
}
template<class ProfileFn,class ColorFn>
inline void addBody(FishMesh& m,double z0,double z1,int rings,int sides,
                    ProfileFn profile,ColorFn color,double scale){
    const auto vStart=m.vertices.size(),iStart=m.indices.size();
    for(int r=0;r<rings;++r){
        const double t=double(r)/(rings-1);
        const Profile p=profile(t);
        const double z=z0+(z1-z0)*t;
        for(int s=0;s<sides;++s){
            const double angle=2*Pi*s/sides;
            const double side=std::cos(angle),vertical=std::sin(angle);
            const double x=p.halfWidth*scale*side;
            const double y=(p.yCenter+(vertical>=0?p.hUp*vertical:p.hDown*vertical))*scale;
            const Rgb c=tidy(color(t,vertical));
            m.vertices.push_back({{x,y,z},{0,1,0},c.r,c.g,c.b});
        }
    }
    for(int r=0;r+1<rings;++r)for(int s=0;s<sides;++s){
        const auto a=std::uint16_t(r*sides+s);
        const auto b=std::uint16_t(r*sides+(s+1)%sides);
        const auto c=std::uint16_t((r+1)*sides+(s+1)%sides);
        const auto d=std::uint16_t((r+1)*sides+s);
        pushTri(m,a,b,c);pushTri(m,a,c,d);
    }
    const Profile first=profile(0.),last=profile(1.);
    const auto frontColor=tidy(color(0.,0.));
    const auto rearColor=tidy(color(1.,0.));
    const auto front=std::uint16_t(m.vertices.size());
    m.vertices.push_back({{0,first.yCenter*scale,z0},{0,0,-1},frontColor.r,frontColor.g,frontColor.b});
    const auto rear=std::uint16_t(m.vertices.size());
    m.vertices.push_back({{0,last.yCenter*scale,z1},{0,0,1},rearColor.r,rearColor.g,rearColor.b});
    for(int s=0;s<sides;++s){
        const auto a=std::uint16_t(s),b=std::uint16_t((s+1)%sides);
        const auto ra=std::uint16_t((rings-1)*sides+s),rb=std::uint16_t((rings-1)*sides+(s+1)%sides);
        pushTri(m,front,b,a);
        pushTri(m,rear,ra,rb);
    }
    computeNormals(m,vStart,iStart);
}
template<class PointFn,class ColorFn>
inline void addSheet(FishMesh& m,int cols,int rows,PointFn point,ColorFn color){
    const auto vStart=m.vertices.size(),iStart=m.indices.size();
    for(int r=0;r<rows;++r)for(int c=0;c<cols;++c){
        const Vec p=point(c,r);
        const Rgb col=tidy(color(c,r));
        m.vertices.push_back({p,{0,1,0},col.r,col.g,col.b});
    }
    for(int r=0;r+1<rows;++r)for(int c=0;c+1<cols;++c){
        const auto base=std::uint16_t(vStart);
        const auto a=std::uint16_t(base+r*cols+c),b=std::uint16_t(base+r*cols+c+1);
        const auto d=std::uint16_t(base+(r+1)*cols+c),e=std::uint16_t(base+(r+1)*cols+c+1);
        pushTri(m,a,b,e);pushTri(m,a,e,d);
    }
    computeNormals(m,vStart,iStart);
}
template<std::size_t N,class ColorFn>
inline void addFan(FishMesh& m,Vec root,const std::array<Vec,N>& edge,
                   ColorFn color){
    const auto vStart=m.vertices.size(),iStart=m.indices.size();
    const Rgb rc=tidy(color(0.f));
    m.vertices.push_back({root,{0,1,0},rc.r,rc.g,rc.b});
    for(std::size_t i=0;i<N;++i){
        const Rgb c=tidy(color(float(i+1)/float(N)));
        m.vertices.push_back({edge[i],{0,1,0},c.r,c.g,c.b});
    }
    for(std::size_t i=0;i+1<N;++i)
        pushTri(m,std::uint16_t(vStart),std::uint16_t(vStart+1+i),std::uint16_t(vStart+2+i));
    computeNormals(m,vStart,iStart);
}
template<class ColorFn>
inline void addEye(FishMesh& m,Vec center,double radius,ColorFn color){
    constexpr int lon=10,lat=6;
    const auto vStart=m.vertices.size();
    auto add=[&](Vec dir){
        const Vec p=center+dir*radius;
        const Rgb c=tidy(color(dir));
        m.vertices.push_back({p,dir,c.r,c.g,c.b});
        return std::uint16_t(m.vertices.size()-1);
    };
    const auto top=add({0,1,0});
    std::vector<std::array<std::uint16_t,lon>> rings(lat-1);
    for(int ring=1;ring<lat;++ring){
        const double phi=Pi*double(ring)/lat;
        for(int s=0;s<lon;++s){
            const double theta=2*Pi*s/lon;
            const Vec dir{std::sin(phi)*std::cos(theta),std::cos(phi),std::sin(phi)*std::sin(theta)};
            rings[ring-1][s]=add(dir);
        }
    }
    const auto bottom=add({0,-1,0});
    for(int s=0;s<lon;++s){
        const auto a=rings[0][s],b=rings[0][(s+1)%lon];
        pushTriFacing(m,top,a,b,m.vertices[top].normal+m.vertices[a].normal+m.vertices[b].normal);
    }
    for(int ring=0;ring+1<lat-1;++ring)for(int s=0;s<lon;++s){
        const auto a=rings[ring][s],b=rings[ring][(s+1)%lon];
        const auto c=rings[ring+1][(s+1)%lon],d=rings[ring+1][s];
        pushTriFacing(m,a,c,b,m.vertices[a].normal+m.vertices[c].normal+m.vertices[b].normal);
        pushTriFacing(m,a,d,c,m.vertices[a].normal+m.vertices[d].normal+m.vertices[c].normal);
    }
    for(int s=0;s<lon;++s){
        const auto a=rings[lat-2][s],b=rings[lat-2][(s+1)%lon];
        pushTriFacing(m,bottom,b,a,m.vertices[bottom].normal+m.vertices[b].normal+m.vertices[a].normal);
    }
    for(std::size_t i=vStart;i<m.vertices.size();++i){
        Vec n=m.vertices[i].normal;
        const double len=length(n);
        if(len>1e-12)m.vertices[i].normal=n*(1./len);
    }
}
} // namespace fishdetail

inline ReefFishMesh reefFishMesh(const Species& species=ReefFish){
    using namespace fishdetail;
    ReefFishMesh out;
    const double scale=species.length/.8;
    const double tailLength=species.length*DynamicTail::TailLengthFraction;
    const double trunkLength=species.length-tailLength;
    const double torsoZ0=-trunkLength*.5,torsoZ1=trunkLength*.5;
    const double tailZ0=-tailLength*.5,tailBodyEnd=-tailLength*(.075/.28);

    // Torso: laterally compressed oval reef fish, deep body, tapered snout.
    addBody(out.trunk,torsoZ0,torsoZ1,20,20,torsoProfile,
        [](double t,double s){return bodyColor(t,s);},scale);

    // Tail segment: peduncle behind the dynamic hinge and a large forked
    // caudal fin. Local +Z points aft, matching DynamicTail's reset pose.
    addBody(out.tail,tailZ0,tailBodyEnd,9,14,tailProfile,
        [](double t,double s){return tailColor(t,s);},scale);

    addSheet(out.trunk,15,3,
        [&](int c,int r){
            const double u=double(c)/14.;
            const double t=.22+.75*u;
            const Profile p=torsoProfile(t);
            const double z=torsoZ0+trunkLength*t;
            const double rootY=(p.yCenter+p.hUp-.012)*scale;
            const double height=(.004+.086*std::pow(std::sin(Pi*u),.58))*scale;
            const double v=double(r)/2.;
            const double sweep=.042*scale*v*(.35+.65*u);
            return Vec{0.,rootY+height*v,z+sweep};
        },
        [&](int c,int r){
            const Rgb root{float(.012),float(.045),float(.17)};
            const Rgb middle{float(.035),float(.46),float(.72)};
            const Rgb edge{float(.98),float(.78),float(.20)};
            const float v=float(r)/2.f;
            const float ray=float(c%2?.86:1.08);
            Rgb col;
            if(v<.55f)col=mix(root,middle,v/.55f*ray);
            else col=mix(middle,edge,(v-.55f)/.45f);
            if(r==2)col=mix(col,edge,.45f);
            return col;
        });

    // Anal fin under the rear half of the body.
    addSheet(out.trunk,11,3,
        [&](int c,int r){
            const double u=double(c)/10.;
            const double t=.53+.44*u;
            const Profile p=torsoProfile(t);
            const double z=torsoZ0+trunkLength*t;
            const double rootY=(p.yCenter-p.hDown+.010)*scale;
            const double height=(.004+.060*std::pow(std::sin(Pi*u),.60))*scale;
            const double v=double(r)/2.;
            return Vec{0.,rootY-height*v,z+.030*scale*v*(.35+.65*u)};
        },
        [&](int c,int r){
            const Rgb root{float(.012),float(.042),float(.16)};
            const Rgb middle{float(.04),float(.50),float(.68)};
            const Rgb edge{float(.98),float(.68),float(.14)};
            const float v=float(r)/2.f;
            Rgb col;
            if(v<.55f)col=mix(root,middle,v/.55f);
            else col=mix(middle,edge,(v-.55f)/.45f);
            if(r==2)col=mix(col,edge,.40f);
            (void)c;
            return col;
        });

    // Paired pectoral fins: swept-back leaf fans on both flanks.
    for(double side:{-1.,1.}){
        const double t=.28;
        const Profile p=torsoProfile(t);
        const double z=torsoZ0+trunkLength*t;
        const Vec root{side*(p.halfWidth*.94)*scale,(p.yCenter-.012)*scale,z};
        const std::array<Vec,5> edge{{
            {side*(p.halfWidth+.020)*scale,(p.yCenter+.052)*scale,z+.012*scale},
            {side*(p.halfWidth+.047)*scale,(p.yCenter+.036)*scale,z+.030*scale},
            {side*(p.halfWidth+.062)*scale,(p.yCenter+.004)*scale,z+.055*scale},
            {side*(p.halfWidth+.052)*scale,(p.yCenter-.028)*scale,z+.076*scale},
            {side*(p.halfWidth+.020)*scale,(p.yCenter-.042)*scale,z+.086*scale},
        }};
        addFan(out.trunk,root,edge,[&](float u){
            const Rgb base{float(.025),float(.34),float(.52)};
            const Rgb mid{float(.08),float(.68),float(.80)};
            const Rgb tip{float(.96),float(.79),float(.24)};
            if(u<.5f)return mix(base,mid,u*2.f);
            return mix(mid,tip,(u-.5f)*2.f);
        });
    }

    // Small pelvic fins below the belly.
    for(double side:{-1.,1.}){
        const double t=.42;
        const Profile p=torsoProfile(t);
        const double z=torsoZ0+trunkLength*t;
        const double rootY=(p.yCenter-p.hDown+.008)*scale;
        const Vec root{side*(p.halfWidth*.48)*scale,rootY,z};
        const std::array<Vec,4> edge{{
            {side*(p.halfWidth*.56+.025)*scale,rootY-.050*scale,z+.025*scale},
            {side*(p.halfWidth*.50+.040)*scale,rootY-.066*scale,z+.045*scale},
            {side*(p.halfWidth*.42+.028)*scale,rootY-.056*scale,z+.064*scale},
            {side*(p.halfWidth*.38+.010)*scale,rootY-.044*scale,z+.058*scale},
        }};
        addFan(out.trunk,root,edge,[&](float u){
            const Rgb base{float(.02),float(.10),float(.28)};
            const Rgb tip{float(.95),float(.68),float(.18)};
            return mix(base,tip,u);
        });
    }

    // Forked caudal fin, built as a curved ray sheet so the tail keeps a
    // readable crescent silhouette while the hinge bends it.
    const double finK=tailLength/.28;
    const double finRootZ=-.100*finK;
    const double finTipZ=.140*finK;
    addSheet(out.tail,11,4,
        [&](int c,int r){
            const double u=double(c)/10.;
            const double across=2.*u-1.;
            const double lobe=std::abs(across);
            const double rootY=across*.025*scale;
            const double tipY=across*.138*scale;
            const double notch=.055*finK;
            const double tipZ=notch+(finTipZ-notch)*std::pow(lobe,.85);
            const double v=double(r)/3.;
            const double y=rootY+(tipY-rootY)*std::pow(v,.92);
            const double z=finRootZ+(tipZ-finRootZ)*v;
            return Vec{0.,y,z};
        },
        [&](int c,int r){
            const Rgb root{float(.015),float(.05),float(.17)};
            const Rgb mid{float(.96),float(.66),float(.13)};
            const Rgb tip{float(1.),float(.91),float(.48)};
            const double u=double(c)/10.;
            const float ray=float(c%2?.82:1.10);
            const float v=float(r)/3.f;
            Rgb col=mix(root,mid,smooth(0.f,.42f,v)*ray);
            col=mix(col,tip,smooth(.55f,1.f,v)*.58f);
            const float edge=1.f-smooth(0.f,.14f,float(1.-std::abs(2.*u-1.)));
            return mix(col,{float(.99),float(.92),float(.62)},.32f*edge);
        });

    // Glassy eyes on both flanks: dark pupil, warm iris ring, cool rim.
    for(double side:{-1.,1.}){
        const double t=.19;
        const Profile p=torsoProfile(t);
        const Vec center{side*(p.halfWidth*.93)*scale,(p.yCenter+.014)*scale,
                         torsoZ0+trunkLength*t};
        addEye(out.trunk,center,.017*scale,[side](Vec dir){
            const double out=dir.x*side;
            if(out>.57)return Rgb{float(.006),float(.009),float(.014)};
            if(out>.22)return Rgb{float(.72),float(.45),float(.08)};
            return Rgb{float(.05),float(.10),float(.13)};
        });
    }
    return out;
}
} // namespace leviathan
