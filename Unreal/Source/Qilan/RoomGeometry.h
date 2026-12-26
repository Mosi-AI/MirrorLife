#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace QRoom {
struct Vec { double x, y, z; };
struct Vertex { Vec p; double u, v; };
struct Face { int a,b,c; };
struct Hit { int jack=0, x=0, y=0; double cm=1e9; };
inline Vec Sub(Vec a, Vec b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
inline double Dot(Vec a, Vec b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
inline Vec Cross(Vec a, Vec b) { return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x}; }
inline constexpr int Width=1280, Height=720;
// 1708 x 720 approximates the physical 64:27 arc within 0.08%. Exactly
// one source pixel per texel. Input uses these identical integer margins.
inline constexpr int PixelWidth(int jack,int dp=Width) {return jack==2?dp:Width;}
inline constexpr int PixelHeight(int jack,int dp=Width) {return jack==2 && dp!=Width?dp/64*27:Height;}
inline constexpr int Pad(int jack,int dp=Width) { return jack==2 && dp==Width ? 214 : 0; }
inline constexpr int TexWidth(int jack,int dp=Width) { return PixelWidth(jack,dp) + 2*Pad(jack,dp); }
}

#include "RoomMeshData.h"

namespace QRoom {
inline int Pixel(double a, int limit) {
    return a <= 0. ? 0 : a >= limit ? limit-1 : int(a);
}
template <std::size_t Count>
inline bool Intersect(Vec eye, Vec ray, int jack, const Vertex* points,
                      const Face (&indices)[Count], Hit& out,int dp=Width) {
    if (ray.y>=-1e-7 || eye.y<(jack==2?340.:867.70)) return false;
    const double limit = jack==2 ? 205. : 850.;
    bool found=false;
    for (const Face& f: indices) {
        const auto& a=points[f.a]; const auto& b=points[f.b]; const auto& c=points[f.c];
        const Vec e1=Sub(b.p,a.p), e2=Sub(c.p,a.p), n=Cross(e1,e2);
        const Vec pv=Cross(ray,e2);
        const double det=Dot(e1,pv);
        // Actual geometry is wound with its geometric cross product towards
        // -Y. Authored surface normals face the viewer at +Y.
        if (std::abs(det)<1e-9 || n.y*Dot(n,ray)>=0.) continue;
        const Vec delta=Sub(eye,a.p), q=Cross(delta,e1);
        const double u=Dot(delta,pv)/det, v=Dot(ray,q)/det, w=1.-u-v;
        if (u< -1e-7 || v< -1e-7 || w< -1e-7) continue;
        const double t=Dot(e2,q)/det;
        if (t<1. || t>limit || t>=out.cm) continue;
        const int pw=PixelWidth(jack,dp),ph=PixelHeight(jack,dp);
        const double x=(w*a.u+u*b.u+v*c.u)*TexWidth(jack,dp)-Pad(jack,dp);
        const double y=(w*a.v+u*b.v+v*c.v)*ph;
        if (x< -1e-6 || x>pw+1e-6 || (Pad(jack,dp) && x>=pw) || y< -1e-6 || y>ph+1e-6) continue;
        out={jack,Pixel(x,pw),Pixel(y,ph),t};
        found=true;
    }
    return found;
}
inline Hit Pick(Vec eye, Vec ray, unsigned visible,int dp=Width) {
    Hit h;
    if (visible&2u) Intersect(eye,ray,2,Points2,Indices2,h,dp);
    if (visible&1u) Intersect(eye,ray,1,Points1,Indices1,h);
    return h;
}

// Match the room's oriented solid and hand-support boxes. Caller filters
// walk-only volumes, and the curved monitor's own fitted protective hulls.
inline bool Blocks(Vec eye, Vec ray, double before, Vec center, Vec half, double cs, double sn) {
    const Vec diff=Sub(eye,center);
    const double p[]={cs*diff.x+sn*diff.y,-sn*diff.x+cs*diff.y,diff.z};
    const double d[]={cs*ray.x+sn*ray.y,-sn*ray.x+cs*ray.y,ray.z};
    const double h[]={half.x,half.y,half.z};
    double lo=0., hi=before;
    for(int i=0;i<3;++i) {
        if (std::abs(d[i])<1e-10) {
            if (std::abs(p[i])>h[i]) return false;
            continue;
        }
        const double a=(-h[i]-p[i])/d[i], b=(h[i]-p[i])/d[i];
        const double enter=a<b?a:b, leave=a>b?a:b;
        if(enter>lo)lo=enter;
        if(leave<hi)hi=leave;
        if(hi<=lo)return false;
    }
    return lo>0.01 && hi>lo;
}
}
