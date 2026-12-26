#pragma once
// Cadenza | right-handed placement coordinates from scorestage.Rig.
// All points, full dimensions, tolerances and distances use metres. Yaw is
// in degrees. No engine types, heap allocations, exceptions or mutable state.
#include <cmath>

namespace QScore
{
struct V3
{
    double x{}, y{}, z{};
};
enum class Role { Key, Bar, Pedal, String, Drum, Cymbal, Hat, Kick };

struct Region
{
    int id = -1, slot = -1;
    Role role = Role::Key;
    V3 center{}, dims{}, normal{0.,0.,1.};
    double yaw = 0.;
    bool round = false;
    V3 start{}, end{}, left{};
    double radius = 0.;
    bool hasLeft = false;
};

struct Result
{
    int instrument = -1, slot = -1, hit = -1;
    double distance = 0., fraction = 0., offset = 0., eccentricity = 0.;
    bool toLeft = false;
    V3 point{};
};

namespace PickDetail
{
inline double Dot(V3 a,V3 b) noexcept { return a.x*b.x+a.y*b.y+a.z*b.z; }
inline V3 Add(V3 a,V3 b) noexcept { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
inline V3 Sub(V3 a,V3 b) noexcept { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
inline V3 Scale(V3 a,double t) noexcept { return {a.x*t,a.y*t,a.z*t}; }
inline double Clip(double x) noexcept { return x<0. ? 0. : x>1. ? 1. : x; }
inline bool Finite(V3 v) noexcept { return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z); }
inline bool Unit(V3& v) noexcept
{
    const double n = Dot(v,v);
    if (!(n>1.e-24) || !std::isfinite(n)) return false;
    v=Scale(v,1./std::sqrt(n));
    return true;
}
inline bool Valid(const Region& b) noexcept
{
    return b.id>=0 && b.id<7 && b.slot>=0 && b.slot<=127
        && static_cast<unsigned>(b.role)<=static_cast<unsigned>(Role::Kick);
}
inline bool Within(double t,double limit) noexcept
{
    return t>1.e-8 && t<=limit;
}

// Compare the ray to a finite centreline, NOT the near wall of an inflated
// string cylinder. Strings of the same instrument are ordered by perpendicular
// error even if one string curves a little closer to the player than another.
inline void StringSpan(Result& best,const Region& b,int idx,bool bend,
                       V3 eye,V3 dir,double limit) noexcept
{
    const V3 end = bend ? b.left : b.end;
    if(!Finite(b.start) || !Finite(end) || !(b.radius>0.) || !std::isfinite(b.radius)) return;
    const V3 rel=Sub(b.start,eye), line=Sub(end,b.start);
    const double len2=Dot(line,line);
    if(!(len2>1.e-14) || !std::isfinite(len2)) return;
    const double a=Dot(rel,dir), d=Dot(line,dir);
    const V3 across=Sub(line,Scale(dir,d));
    const double projected=Dot(across,across);
    // A truly end-on string has no observable longitudinal resolution. Choose
    // the nearer positive endpoint rather than generating an unstable ratio.
    double f;
    if(projected>len2*1.e-14)
    {
        f=Clip(-Dot(Sub(rel,Scale(dir,a)),across)/projected);
    }
    else
    {
        f=(a>1.e-8 && (a+d<=1.e-8 || d>=0.)) ? 0. : 1.;
    }
    const double t=a+d*f;
    if(!Within(t,limit)) return;
    const V3 offset=Sub(Add(rel,Scale(line,f)),Scale(dir,t));
    const double error2=Dot(offset,offset);
    if(!(error2<=b.radius*b.radius+1.e-19)) return;
    const double error=std::sqrt(error2);
    if(best.hit>=0)
    {
        // A sub-micrometre tolerance resolves only numerical ties. The
        // shared zheng bridge belongs to the sounding side exactly at f=0.
        constexpr double tie=1.e-9;
        if(error>best.offset+tie) return;
        if(std::abs(error-best.offset)<=tie)
        {
            if(t>best.distance+tie) return;
            if(std::abs(t-best.distance)<=tie)
            {
                if(b.slot>best.slot) return;
                if(b.slot==best.slot && (bend || !best.toLeft)) return;
            }
        }
    }
    best={b.id,b.slot,idx,t,f,error,Clip(error/b.radius),bend,Add(b.start,Scale(line,f))};
}

inline bool Slab(double x,double d,double half,double& nearT,double& farT) noexcept
{
    if(std::abs(d)<1.e-12) return std::abs(x)<=half;
    const double a=(-half-x)/d, b=(half-x)/d;
    const double lo=a<b?a:b, hi=a<b?b:a;
    nearT=lo>nearT?lo:nearT;
    farT=hi<farT?hi:farT;
    return nearT<=farT;
}

inline bool ClipPlane(double x,double v,double ceiling,double& nearT,double& farT) noexcept
{
    if(std::abs(v)<1.e-12) return x<=ceiling;
    const double t=(ceiling-x)/v;
    if(v<0.) nearT=t>nearT?t:nearT;
    else farT=t<farT?t:farT;
    return nearT<=farT;
}

// The concert grand's black key is a tapered loft. Clipping only the
// registered OBB can cover a neighbouring white stem in an oblique view.
// Reconstruct the three 30-degree bevel spans from scoregrand.keys and
// scorewood.loft. These cuts only narrow the matching Cadenza proxy.
inline bool GrandCrown(const Region& b,V3 pos,V3 dir,double& nearT,double& farT) noexcept
{
    if(b.role!=Role::Key || b.id!=0 || b.slot>=88 ||
       std::abs(b.dims.x-.01064)>1.e-6 || std::abs(b.dims.y-.105)>1.e-6 ||
       std::abs(b.dims.z-.0092)>1.e-6) return true;
    constexpr double shoulder=.75655-.75210-.00067;
    constexpr double half=.01192*.5-.00087;
    constexpr double bevel=.00067;
    constexpr double diagonal=.86602540378443865;
    constexpr double x[]={half,half-bevel*(1.-diagonal),half-bevel*.5,half-bevel};
    constexpr double z[]={shoulder,shoulder+bevel*.5,shoulder+bevel*diagonal,shoulder+bevel};
    if(!ClipPlane(pos.z,dir.z,z[3],nearT,farT))return false;
    constexpr double taper=.00087/(.75655-.7362-2.*bevel);
    if(!ClipPlane( pos.x+taper*pos.z, dir.x+taper*dir.z,half+taper*shoulder,nearT,farT)
      || !ClipPlane(-pos.x+taper*pos.z,-dir.x+taper*dir.z,half+taper*shoulder,nearT,farT))return false;
    for(int i=0;i<3;++i)
    {
        const double slope=(x[i]-x[i+1])/(z[i+1]-z[i]);
        const double rhs=x[i]+slope*z[i];
        if(!ClipPlane( pos.x+slope*pos.z, dir.x+slope*dir.z,rhs,nearT,farT)
          || !ClipPlane(-pos.x+slope*pos.z,-dir.x+slope*dir.z,rhs,nearT,farT))return false;
    }
    return true;
}

inline bool Box(const Region& b,V3 eye,V3 dir,double limit,Result& out) noexcept
{
    if(!std::isfinite(b.yaw)) return false;
    const double theta=b.yaw*0.01745329251994329577;
    const double c=std::cos(theta), s=std::sin(theta);
    const auto local=[c,s](V3 p) noexcept -> V3 {return {c*p.x+s*p.y,c*p.y-s*p.x,p.z};};
    const V3 pos=local(Sub(eye,b.center)), ray=local(dir), h=Scale(b.dims,.5);
    double nearT=0., farT=1.e100;
    if(!Slab(pos.x,ray.x,h.x,nearT,farT) || !Slab(pos.y,ray.y,h.y,nearT,farT)
       || !Slab(pos.z,ray.z,h.z,nearT,farT)) return false;
    if(!GrandCrown(b,pos,ray,nearT,farT))return false;
    const double t=nearT>1.e-8?nearT:farT;
    if(!Within(t,limit)) return false;
    const V3 p=Add(pos,Scale(ray,t));
    const double x=std::abs(p.x)/h.x, y=std::abs(p.y)/h.y;
    out.distance=t;
    out.point=Add(eye,Scale(dir,t));
    out.offset=std::sqrt(p.x*p.x+p.y*p.y);
    out.eccentricity=Clip(x>y ? x : y);
    return true;
}

// scorestage's round regions are circular, including the annular ride bell
// approximated by smaller discs. The face, not its AABB or parallel planes,
// defines the strike. No through-the-back action from below the heads.
inline bool Disc(const Region& b,V3 eye,V3 dir,double limit,Result& out) noexcept
{
    V3 n=b.normal;
    if(!Unit(n)) return false;
    const double k=Dot(n,dir);
    if(!(k < -1.e-8)) return false;
    const double t=Dot(Sub(b.center,eye),n)/k;
    if(!Within(t,limit)) return false;
    const V3 point=Add(eye,Scale(dir,t)), delta=Sub(point,b.center);
    const double r=.5*(b.dims.x<b.dims.y ? b.dims.x : b.dims.y);
    const double d2=Dot(delta,delta);
    if(!(d2<=r*r+1.e-17)) return false;
    out.distance=t;
    out.point=point;
    out.offset=std::sqrt(d2);
    out.eccentricity=Clip(out.offset/r);
    return true;
}
inline bool InFront(const Result& a,const Result& b) noexcept
{
    if(a.hit<0) return false;
    if(b.hit<0) return true;
    if(std::abs(a.distance-b.distance)>1.e-8) return a.distance<b.distance;
    if(a.instrument!=b.instrument) return a.instrument<b.instrument;
    if(a.slot!=b.slot) return a.slot<b.slot;
    if(a.eccentricity!=b.eccentricity) return a.eccentricity<b.eccentricity;
    return a.hit<b.hit;
}
} // namespace PickDetail

// maxDistance is the ray-clipping depth supplied by the caller (including
// any external wall or blocker). onlyInstrument=-1 searches the full list.
// For strings point lies on the selected span, distance is its ray projection,
// fraction runs from start towards end (left when toLeft). For solid controls
// point is the actual contact and fraction remains zero. Offset is transverse
// error or footprint-centre distance in metres. Eccentricity is unitless.
[[nodiscard]] inline Result Pick(V3 eye,V3 direction,const Region* regions,int count,
                                double maxDistance=5.,int onlyInstrument=-1) noexcept
{
    using namespace PickDetail;
    Result best{};
    if(!regions || count<=0 || !(maxDistance>0.) || !std::isfinite(maxDistance)
       || onlyInstrument < -1 || onlyInstrument>6 || !Finite(eye) || !Unit(direction)) return best;
    Result strings[7]{};
    for(int i=0;i<count;++i)
    {
        const Region& b=regions[i];
        if(!Valid(b) || (onlyInstrument>=0 && b.id!=onlyInstrument)) continue;
        if(b.role==Role::String)
        {
            Result& found=strings[b.id];
            StringSpan(found,b,i,false,eye,direction,maxDistance);
            if(b.hasLeft) StringSpan(found,b,i,true,eye,direction,maxDistance);
            continue;
        }
        if(!Finite(b.center) || !Finite(b.dims)
           || !(b.dims.x>0. && b.dims.y>0. && b.dims.z>0.)) continue;
        Result v{};
        if(!(b.round ? Disc(b,eye,direction,maxDistance,v) : Box(b,eye,direction,maxDistance,v))) continue;
        v.instrument=b.id; v.slot=b.slot; v.hit=i;
        if(InFront(v,best)) best=v;
    }
    for(const auto& hit : strings) if(InFront(hit,best)) best=hit;
    return best;
}

// Intensity only. Several raised discs approximate a *single* cymbal; a
// transition between them must not set a new origin for velocity or tint.
// Use the broad face as one reference, keeping the hit test itself intact.
// The ride bell is a separate articulation made of equal, coplanar discs.
[[nodiscard]] inline double CymbalReach(const Result& hit,V3 eye,
                                        const Region* regions,int count) noexcept
{
    using namespace PickDetail;
    if(!regions || hit.hit<0 || hit.hit>=count || regions[hit.hit].role!=Role::Cymbal)
        return hit.eccentricity;
    const Region* face=nullptr;
    double radius=0.,top=-1.e100,bottom=1.e100;
    V3 n=regions[hit.hit].normal;
    if(!Unit(n))return hit.eccentricity;
    for(int j=0;j<count;++j)
    {
        const Region& d=regions[j];
        if(d.id!=hit.instrument || d.slot!=hit.slot || d.role!=Role::Cymbal || !d.round)continue;
        const double r=.5*(d.dims.x<d.dims.y?d.dims.x:d.dims.y);
        if(r>radius){radius=r;face=&d;}
        const double h=Dot(d.center,n);
        if(h>top)top=h;
        if(h<bottom)bottom=h;
    }
    if(!face || !(top-bottom>1.e-6))return hit.eccentricity;
    V3 ray=Sub(hit.point,eye);
    if(!Unit(ray))return hit.eccentricity;
    const double den=Dot(ray,n);
    if(!(den< -1.e-8))return hit.eccentricity;
    const V3 from=Sub(eye,face->center);
    const V3 base=Add(from,Scale(ray,-Dot(from,n)/den));
    // Approximate the crown with a smooth quadratic between the highest
    // and widest pick planes. Bound the projected slope below one even
    // for side-on views; do not branch on which tiny proxy won the hit.
    V3 delta=Scale(Sub(Scale(ray,1./den),n),top-Dot(face->center,n));
    const double offset=std::sqrt(Dot(delta,delta));
    if(offset>.4*radius)delta=Scale(delta,.4*radius/offset);
    double r=Clip(std::sqrt(Dot(base,base))/radius);
    for(int j=0;j<6;++j)
    {
        const V3 p=Add(base,Scale(delta,(1.-r)*(1.-r)));
        r=Clip(std::sqrt(Dot(p,p))/radius);
    }
    return std::isfinite(r)?r:hit.eccentricity;
}
} // namespace QScore
