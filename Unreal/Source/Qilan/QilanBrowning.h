#pragma once
// The five terrace portions use the same accelerated clock and electric
// elements as the appliance panel. Surface samples stay in food coordinates,
// so a mark stays under the same flake or pepper blister after a turn.
// All distances at the scene boundary are centimetres. The thermal solver
// uses metres, joules, seconds and degrees Celsius internally.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace QBrowning
{
constexpr int Width=128,Height=352;
constexpr double Cold=21.;
inline double Sat(double v){return v<0.?0.:v>1.?1.:v;}
inline double Ramp(double v){v=Sat(v);return v*v*(3.-2.*v);}
struct Point
{
    double X=0.,Y=0.,Z=0.;
    Point operator+(Point p)const{return {X+p.X,Y+p.Y,Z+p.Z};}
    Point operator*(double k)const{return {X*k,Y*k,Z*k};}
};
struct Pose
{
    Point Base,X,Y,Z;
    Point At(Point p)const{return Base+X*p.X+Y*p.Y+Z*p.Z;}
};
struct Trace
{
    int Plate=-1;
    double Transfer=0.,Hood=0.;
    double Bare=12.;
    bool Touch=false;
    double Gain(double lid)const{return Transfer+Hood*lid;}
};
inline Trace TraceAt(Point p,double lean)
{
    const double x=p.X-1502.2,y=p.Y-494.;
    // Left is the oil-brushed continuous griddle, right the twenty-five
    // enamel bars on a 19.6 mm pitch. The centre separator is unheated.
    const bool grill=x>=.70 && x<=35.70 && y>=-23.35 && y<=24.59;
    const bool flat=x>=-35.9 && x<=-.90 && y>=-24.20 && y<=25.40;
    if(!flat && !grill)return {};
    const double gap=p.Z-(grill?837.8:837.7);
    if(gap<-.56 || gap>=16.)return {};
    const double dz=std::max(gap,0.);
    const double fall=1.-Ramp((dz-.045)/.46);
    const double away=1.-Ramp((dz-.40)/4.20);
    const double facing=Sat(.54-.59*lean);
    const double pressure=Sat(.76-.26*lean);
    double land=1.;
    if(grill)
    {
        const double row=(y+22.9)/1.96;
        const double b=std::clamp(std::floor(row+.5),0.,24.);
        const double distance=std::abs((row-b)*1.96);
        land=1.-Ramp((distance-.16)/.32);
    }
    // Radiation reaches a collar held slightly above the wire. Only a
    // touching crown transfers the concentrated stripe of conductive heat.
    const double contact=fall*pressure*(grill?505.*land:334.);
    const double radiant=(grill?66.:20.)*away*(.11+.89*facing);
    const double trapped=14.2*(1.-Ramp((dz-8.)/8.));
    return {grill?1:0,contact+radiant,trapped,12.2-8.1*fall,fall*land>.135};
}
struct Skin
{
    Trace H;
    double Moist=0.,Protein=0.,Toast=0.,Start=0.;
    double Brown()const{return Toast/(Toast+.94);}
};
struct Cell
{
    Point Loc;
    double High=0.,Low=0.,Mass=0.;
    // Thin surface, two shoulders, centre. Capacities are per square metre.
    double Cs=0.,Ci=0.,G=0.,K=0.;
    double T[5]{Cold,Cold,Cold,Cold,Cold};
    double Core=0.;
    Skin S[2];
    int Neighbour[2]{-1,-1},Pixel=0;
    double Lateral[2]{};
};
struct Balance
{
    double From[2]{},Air=0.,Vapour=0.;
    Balance& operator+=(const Balance& b)
    {
        From[0]+=b.From[0];From[1]+=b.From[1];Air+=b.Air;Vapour+=b.Vapour;
        return *this;
    }
};
struct Reading
{
    double Core=Cold,Face[2]{Cold,Cold},Cook=0.,Colour[2]{},Mean=Cold;
};
class Portion
{
    std::vector<Cell> Grid;
    std::vector<int> Source;
    double Area=0.,Mass=0.,Capacity=0.;
    bool Warm=false;
    static double Protein(double old,double t,double dt,bool veg)
    {
        const double d=std::max(0.,t-(veg?50.:44.));
        const double k=dt*d*d*(veg?.000019:.000038);
        return (old+k)/(1.+k);
    }
    static double Season(Skin& s,double& t,double dt,double cs,bool veg)
    {
        // Enthalpy sink for mobile water. A wet face is held close to
        // evaporation temperature before the drier protein or sugars brown.
        const double latent=std::min(s.Moist,std::max(0.,t-98.)*cs);
        s.Moist-=latent;
        t-=latent/cs;
        s.Protein=Protein(s.Protein,t,dt,veg);
        const double hot=std::max(0.,t-(veg?103.:109.));
        const double rate=hot*hot*(veg?.0000024:.00000193);
        s.Toast=std::min(16.,s.Toast+dt*rate*(.08+.92*(1.-s.Moist/s.Start)));
        return latent;
    }
public:
    int Slot=-1,Nx=0,Ny=0,Left=0,Top=0,Zone=0,Down=1,Hits[2]{};
    Point Half;
    bool Vegetable=false;
    Reading Value;
    int Count()const{return int(Grid.size());}
    const std::vector<Cell>& Cells()const{return Grid;}
    double CellArea()const{return Area;}
    bool Setup(int slot,int nx,int ny,Point half,const uint8_t* levels,int bytes)
    {
        if(slot<0 || slot>=5 || nx<4 || ny<8 || nx>60 || ny>172 ||
           !levels || bytes!=nx*ny*2 || half.X<=0. || half.Y<=0. || half.Z<=0.)return false;
        Slot=slot;Nx=nx;Ny=ny;Half=half;Vegetable=slot>=2;
        Left=Vegetable?2+(slot-2)*20:6;
        Top=Vegetable?178:2+slot*88;
        if(Left+nx>=Width/2 || Top+ny>=Height ||
           (Vegetable && nx>18) || (!Vegetable && ny>84))return false;
        const double dx=2.*Half.X*.01/nx,dy=2.*Half.Y*.01/ny;
        const double cap=Vegetable?3.31e6:3.53e6;
        const double conductivity=Vegetable?.526:.485;
        Area=dx*dy;Mass=Capacity=0.;
        Grid.clear();Source.assign(nx*ny,-1);
        for(int j=0;j<ny;++j)for(int i=0;i<nx;++i)
        {
            const int k=j*nx+i;
            const int high=levels[k*2],low=levels[k*2+1];
            if(high<=low)continue;
            Source[k]=int(Grid.size());
            Grid.emplace_back();
            Cell& c=Grid.back();c.Pixel=k;
            c.Loc={((2.*i+1.)/nx-1.)*Half.X,((2.*j+1.)/ny-1.)*Half.Y,0.};
            c.High=(high/127.5-1.)*Half.Z;c.Low=(low/127.5-1.)*Half.Z;
            const double size=(c.High-c.Low)*.01;
            const double thickness=std::max(.0032,size);
            const double skin=std::min(.00084,.16*thickness);
            const double middle=(thickness-2.*skin)/3.;
            c.Mass=size;Mass+=size;
            c.Cs=cap*skin;c.Ci=cap*middle;
            Capacity+=2.*c.Cs+3.*c.Ci;
            c.G=2.*conductivity/(skin+middle);
            c.K=conductivity/middle;
            for(auto& s:c.S)s.Start=(Vegetable?.322:.294)*2257000.*skin/.00084;
            for(int axis=0;axis<2;++axis)
            {
                if((axis==0?i:j)==0)continue;
                const int peer=Source[k-(axis?nx:1)];
                if(peer<0)continue;
                const auto& other=Grid[peer];
                const double same=std::min(c.High,other.High)-std::max(c.Low,other.Low);
                if(same<=0.)continue;
                const double d=axis?dy:dx;
                c.Neighbour[axis]=peer;
                c.Lateral[axis]=conductivity*std::min(c.Ci,other.Ci)/(cap*d*d)*Sat(.01*same/size);
            }
        }
        if(Grid.empty())return false;
        // Replicate one texel beyond the actual contour. Thin bevels and
        // oblique silhouettes then filter to their own surface, not black.
        const auto mask=Source;
        for(int i=0;i<nx*ny;++i)if(mask[i]<0)
        {
            double best=1.e10;
            for(int y=std::max(i/nx-2,0);y<=std::min(i/nx+2,ny-1);++y)
                for(int x=std::max(i%nx-2,0);x<=std::min(i%nx+2,nx-1);++x)
                {
                    const int p=mask[y*nx+x];
                    if(p<0)continue;
                    const double d=(x-i%nx)*(x-i%nx)+(y-i/nx)*(y-i/nx);
                    if(d<best){best=d;Source[i]=p;}
                }
        }
        Reset();
        return true;
    }
    void Reset()
    {
        Value={};Warm=false;
        for(auto& c:Grid)
        {
            for(double& t:c.T)t=Cold;
            c.Core=0.;
            for(auto& s:c.S){s.Moist=s.Start;s.Protein=0.;s.Toast=0.;}
        }
    }
    void Project(const Pose& transform)
    {
        Hits[0]=Hits[1]=0;
        Down=transform.Z.Z>.43?1:transform.Z.Z<-.43?0:-1;
        for(auto& c:Grid)
        {
            const Point xy=transform.At(c.Loc);
            c.S[0].H=TraceAt(xy+transform.Z*c.High,transform.Z.Z);
            c.S[1].H=TraceAt(xy+transform.Z*c.Low,-transform.Z.Z);
            for(const auto& s:c.S)if(s.H.Touch)++Hits[s.H.Plate];
        }
        Zone=(Hits[0]+Hits[1])==0?0:Hits[0]>=Hits[1]?1:2;
    }
    double Sensible()const
    {
        double energy=0.;
        for(const auto& c:Grid)
            energy+=c.Cs*(c.T[0]+c.T[4]-2.*Cold)+c.Ci*(c.T[1]+c.T[2]+c.T[3]-3.*Cold);
        return energy*Area;
    }
    // The caller subdivides the accelerated cooking clock into intervals
    // no longer than one second. The implicit five-node solve remains stable
    // on a paper-thin curled pepper even at the lowest visual frame rates.
    void Step(double dt,const double* plate,double lid,Balance& total)
    {
        if(dt<=0. || dt>1.000001)return;
        if(!Warm && std::max(plate[0],plate[1])<Cold+.0001)return;
        double absorbed[2]{},loss=0.,steam=0.,sensible=0.,peak=0.;
        for(auto& c:Grid)
        {
            // Conservative pair flux links adjacent columns through their
            // shared depth. Only the two inner shoulders and core exchange
            // laterally; the contact crust retains individual wire imprints.
            for(int axis=0;axis<2;++axis)if(c.Neighbour[axis]>=0)
            {
                auto& n=Grid[c.Neighbour[axis]];
                const double k=c.Lateral[axis]*dt;
                for(int j=1;j<4;++j)
                {
                    const double q=k*(n.T[j]-c.T[j]);
                    c.T[j]+=q/c.Ci;n.T[j]-=q/n.Ci;
                }
            }
            const auto& a=c.S[0].H;
            const auto& b=c.S[1].H;
            const double ca=a.Gain(lid),cb=b.Gain(lid);
            const double ta=a.Plate<0?Cold:plate[a.Plate],tb=b.Plate<0?Cold:plate[b.Plate];
            const double l=dt*c.G,k=dt*c.K;
            const double d0=1./(c.Cs+l+dt*(ca+a.Bare));
            const double d1=1./(c.Ci+l+k-l*l*d0);
            const double d2=1./(c.Ci+2.*k-k*k*d1);
            const double d3=1./(c.Ci+l+k-k*k*d2);
            const double d4=1./(c.Cs+l+dt*(cb+b.Bare)-l*l*d3);
            double* t=c.T;
            const double r0=(t[0]*c.Cs+dt*(ca*ta+a.Bare*Cold))*d0;
            const double r1=(t[1]*c.Ci+l*r0)*d1;
            const double r2=(t[2]*c.Ci+k*r1)*d2;
            const double r3=(t[3]*c.Ci+k*r2)*d3;
            t[4]=(t[4]*c.Cs+dt*(cb*tb+b.Bare*Cold)+l*r3)*d4;
            t[3]=r3+l*d3*t[4];t[2]=r2+k*d2*t[3];t[1]=r1+k*d1*t[2];t[0]=r0+l*d0*t[1];
            if(a.Plate>=0)absorbed[a.Plate]+=ca*(ta-t[0]);
            if(b.Plate>=0)absorbed[b.Plate]+=cb*(tb-t[4]);
            loss+=a.Bare*(t[0]-Cold)+b.Bare*(t[4]-Cold);
            steam+=Season(c.S[0],t[0],dt,c.Cs,Vegetable);
            steam+=Season(c.S[1],t[4],dt,c.Cs,Vegetable);
            c.Core=Protein(c.Core,t[2],dt,Vegetable);
            sensible+=c.Cs*(t[0]+t[4])+c.Ci*(t[1]+t[2]+t[3]);
            peak=std::max(peak,std::max(t[0],std::max(t[2],t[4])));
        }
        total.From[0]+=absorbed[0]*Area*dt;total.From[1]+=absorbed[1]*Area*dt;
        total.Air+=loss*Area*dt;total.Vapour+=steam*Area;
        Value.Mean=sensible/Capacity;
        Warm=peak>Cold+.0001;
    }
    void Measure()
    {
        Reading r;r.Core=0.;r.Face[0]=r.Face[1]=0.;
        for(const auto& c:Grid)
        {
            const double w=c.Mass/Mass;
            r.Core+=c.T[2]*w;r.Cook+=c.Core*w;
            for(int s=0;s<2;++s)
            {
                r.Face[s]+=c.T[s?4:0]*w;
                r.Colour[s]+=c.S[s].Brown()*w;
            }
        }
        r.Mean=Value.Mean;Value=r;
    }
    // BGRA8 in memory, linear sampling. The alpha channel carries the two
    // measured heights so the sidewall blends across its own thickness.
    void Render(uint8_t* buffer)const
    {
        auto byte=[](double x){return uint8_t(255.*Sat(x)+.5);};
        for(int i=0;i<Nx*Ny;++i)
        {
            const int p=Source[i];
            if(p<0)continue;
            const Cell& c=Grid[p];
            for(int s=0;s<2;++s)
            {
                const Skin& f=c.S[s];
                uint8_t* q=buffer+4*((Top+i/Nx)*Width+Left+i%Nx+s*(Width/2));
                q[0]=byte(1.-f.Moist/f.Start);
                q[1]=byte(f.Brown());
                q[2]=byte(f.Protein);
                q[3]=byte(.5+.5*(s?c.Low:c.High)/Half.Z);
            }
        }
    }
};
} // namespace QBrowning
