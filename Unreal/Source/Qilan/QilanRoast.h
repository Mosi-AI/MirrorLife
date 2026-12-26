#pragma once
// Short, deterministic steps in the drawing frame of the Yunnan jar.
// Positions and velocities are centimetres and cm/s. Only the confined grains
// use this small solver. After crossing the lip they belong to the world.
#include <array>
#include <cmath>
#include <algorithm>
#include <cstdint>

namespace QRoast
{
struct V
{
    double x=0.,y=0.,z=0.;
    V operator+(V b)const{return {x+b.x,y+b.y,z+b.z};}
    V operator-(V b)const{return {x-b.x,y-b.y,z-b.z};}
    V operator*(double t)const{return {x*t,y*t,z*t};}
    double Dot(V b)const{return x*b.x+y*b.y+z*b.z;}
    double Square()const{return Dot(*this);}
};
inline double Smooth(double f)
{
    f=std::clamp(f,0.,1.);return f*f*(3.-2.*f);
}
inline double Hash(std::uint32_t n)
{
    n^=n>>16;n*=0x7feb352du;n^=n>>15;n*=0x846ca68bu;n^=n>>16;
    return (n&0xffffu)/65535.;
}
inline double PourDegrees(double seconds)
{
    // Start gently at the shoulder. Keep V held to turn past the last beans.
    return 101.*Smooth(seconds/.82)+27.*Smooth((seconds-.82)/2.38);
}
struct Grain
{
    V P,U;
    double R=.383,Roll=0.;
    bool In=true;
};
class Batch
{
    // Single linked lists in occupied cells keep pair searches local.
    enum : int { NX=18,NZ=32,Stride=NX*NX };
    std::array<int,Stride*NZ> Head;
    std::array<int,725> Next;
    std::array<V,725> Start;
    int Cell(V p)const
    {
        constexpr double Inv=1./.86;
        return std::clamp(int(p.x*Inv+9.),1,NX-2)+NX*std::clamp(int(p.y*Inv+9.),1,NX-2)
             +Stride*std::clamp(int(p.z*Inv+1.),1,NZ-2);
    }
    void Separate()
    {
        Head.fill(-1);
        for(int i=0;i<Count;++i)
        {
            auto& a=Beans[i];
            if(!a.In)continue;
            const int ix=Cell(a.P);
            for(int z=-Stride;z<=Stride;z+=Stride)
            for(int y=-NX;y<=NX;y+=NX)
            for(int k=ix+z+y-1;k<=ix+z+y+1;++k)
            for(int j=Head[k];j>=0;j=Next[j])
            {
                auto& b=Beans[j];
                const V d=a.P-b.P;
                const double sq=d.Square(),r=a.R+b.R;
                if(sq>=r*r || sq<1.e-13)continue;
                const V e=d*(.465*(r/std::sqrt(sq)-1.));
                a.P=a.P+e;b.P=b.P-e;
            }
            Next[i]=Head[ix];Head[ix]=i;
        }
    }
    void Confine(Grain& b,double c,double s)const
    {
        auto& p=b.P;
        const double r=b.R;
        const double z=std::clamp(p.z/M,9.,212.);
        // Inward normals of the base, shoulder and the neck.
        const double slope=z<162. || z>204.?0.:z<180.?-.052:z<192.?-.668:-.086;
        const double wall=M*(z<162.?58.52:z<180.?58.52-(z-162.)*.052:
                           z<192.?57.584-(z-180.)*.668:z<204.?49.568-(z-192.)*.086:48.536);
        const double radius=std::sqrt(p.x*p.x+p.y*p.y);
        const double penetration=radius+r*std::sqrt(1.+slope*slope)-wall;
        if(penetration>0. && radius>1.e-7)
        {
            const double d=penetration/(1.+slope*slope);
            p.x-=p.x*d/radius;p.y-=p.y*d/radius;p.z+=slope*d;
        }
        // Clearance beneath the rotating seal depends on distance to the hinge.
        const double top=(p.z-M*215.5)*c-(p.y+M*58.)*s+M*3.5+r;
        if(top>0. && c>0.){p.y+=s*top;p.z-=c*top;}
        p.z=std::max(p.z,9.*M+r);
    }
public:
    static constexpr int Count=725;
    static constexpr double Step=1./120.;
    double M=.1032;
    std::array<Grain,Count> Beans;
    int Left=Count;
    V Mean;
    void Reset(double cmPerMm)
    {
        M=cmPerMm;Left=Count;
        int n=0;
        for(int l=0;n<Count && l<16;++l)
        {
            const double z=9.*M+.394+l*.715;
            const double c=std::cos(l*.734),s=std::sin(l*.734);
            for(int i=-8;i<=8 && n<Count;++i)
            for(int j=-7;j<=7 && n<Count;++j)
            {
                const double x=.793*(j+.5*(i&1)+.05*std::sin(7.*i+12.*j+l));
                const double y=.687*i+.033*std::cos(17.*i+8.*j+l);
                if(x*x+y*y>std::pow(58.52*M-.417,2.))continue;
                auto& b=Beans[n];b=Grain{};
                b.R=.37+.021*Hash(n*7+18);
                b.P={c*x-s*y,s*x+c*y,z+.01*Hash(n*13+33)};
                ++n;
            }
        }
        for(int i=0;i<36;++i)Advance({0.,0.,-981.},0.,[](int,const Grain&){});
        for(auto& b:Beans)b.U={};
    }
    template<class Crossing>
    void Advance(V gravity,double coverRadians,Crossing&& cross)
    {
        if(Left==0)return;
        const double c=std::cos(coverRadians),s=std::sin(coverRadians);
        for(int i=0;i<Count;++i)
        {
            auto& b=Beans[i];
            if(!b.In)continue;
            Start[i]=b.P;
            b.U=(b.U+gravity*Step)*.917;
            b.P=b.P+b.U*Step;
            Confine(b,c,s);
        }
        for(int pass=0;pass<3;++pass)
        {
            Separate();
            for(auto& b:Beans)if(b.In)Confine(b,c,s);
        }
        Mean={};
        for(int i=0;i<Count;++i)
        {
            auto& b=Beans[i];
            if(!b.In)continue;
            const V d=b.P-Start[i];
            b.Roll+=std::sqrt(d.Square())/b.R;
            b.U=d*(1./Step);
            const double sq=b.U.Square();
            if(sq>180.*180.)b.U=b.U*(180./std::sqrt(sq));
            // Losing support is a one-way ownership transfer, never a timer.
            if(coverRadians>.002 && b.P.z>212.*M+.43*b.R)
            {
                b.In=false;--Left;
                cross(i,b);
            }
            else Mean=Mean+b.P;
        }
        if(Left)Mean=Mean*(1./double(Left));
    }
};
}
