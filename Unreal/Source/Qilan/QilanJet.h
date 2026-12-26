#pragma once
// Standalone transport and contact rules for the washstands. The UE boundary
// uses centimetres. Everything below uses metres, seconds, and mL.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace QJet
{
constexpr double Earth=9.81;
constexpr double Circle=6.28318530717958647693;
constexpr double TurnSeconds=.234;
constexpr int Around=48;
constexpr int Rings=20;
constexpr int Knots=Around*Rings;
inline double Min(double a,double b){return a<b?a:b;}
inline double Max(double a,double b){return a>b?a:b;}
inline double Clamp(double x,double a,double b){return x<a?a:x>b?b:x;}
inline double Unit(double x){return Clamp(x,0.,1.);}
inline double Mix(double a,double b,double w){return a+w*(b-a);}
inline double S(double t){t=Unit(t);return t*t*(3.-2.*t);}
inline double Smooth(double a,double b,double t){return S((t-a)/(b-a));}
inline double SaturatePositive(double x){return x>0.?x:0.;}
inline double Sq(double a){return a*a;}

// Each mixer has a pressure-compensated aerator. The open area follows the
// cartridge, the emerging speed is regulated. The free section narrows under
// gravity as Q=A*v with an explicit flight time to every visible cross section.
inline double Speed(double v0,double h){return std::sqrt(v0*v0+2.*Earth*Max(0.,h));}
inline double TimeTo(double v0,double h){return 2.*Max(0.,h)/(Speed(v0,h)+v0);}
inline double Fall(double v0,double t){return t<=0.?0.:t*(v0+.5*Earth*t);}
inline double Radius(double q,double v){return std::sqrt(Max(0.,q)*(2.e-6/Circle)/v);}

// Zero-volume impulse for the existing shallow water domain. Velocities are
// integrated by the domain's fixed step, not the display rate.
inline double BathPressure(double now,double power,double seconds,double domainStep)
{
    const double pulse=1.+.21*std::sin(43.1*now)+.119*std::sin(72.4*now+1.27)+.23*std::cos(14.3*now);
    return -.086*Unit(power)*pulse*seconds/domainStep;
}

struct Aperture
{
    // dx,dy are relative to a rim in the XY plane. The flared upper edge is
    // distinct from the countertop outside. A negative return denotes the
    // asymmetric cast stone bath, whose original plan uses powers of cos/sin.
    double X=0.,Y=0.,R=0.,Below=0.;
    bool Captures(double dx,double dy,double dz)const
    {
        if(!std::isfinite(dx)||!std::isfinite(dy)||!std::isfinite(dz)||
           dz>.0031||dz< -Below||X<=0.||Y<=0.)return false;
        if(R<0.)
        {
            const double u=dx/X;
            if(std::abs(u)>1.)return false;
            return std::pow(std::abs(u),2./.813)+std::pow(std::abs(dy/(Y*(1.+.027*u))),2./.827)<=1.;
        }
        const double u=std::abs(dx)-X+R,v=std::abs(dy)-Y+R;
        return Sq(Max(0.,u))+Sq(Max(0.,v))<=R*R;
    }
};

struct Receiver
{
    // 20 polar rings, measured at the actual basin triangles. Local zero is
    // the ray immediately below the nozzle, not the centre of the drain.
    std::array<double,Knots> Z{};
    double Reach=.07;
    bool Bath=false;
    double At(int i,int j)const
    {
        if(i<=0)return 0.;
        if(i>Rings)i=Rings;
        if(j<0)j+=Around;
        if(j>=Around)j-=Around;
        return Z[(i-1)*Around+j];
    }
    double Sample(double r,double a)const
    {
        const double g=Unit(r/Reach)*Rings;
        const double theta=a*(Around/Circle);
        const double f=theta-Around*std::floor(theta/Around);
        const int i=int(g),j=int(f);
        return Mix(Mix(At(i,j),At(i,j+1),f-j),Mix(At(i+1,j),At(i+1,j+1),f-j),g-i);
    }
};

struct History
{
    // Keep an emission clock independent of the rendering cadence. Aggregate
    // volume is a trapezoidal integral. Retarded flow samples and volume at the
    // receiving lip therefore use exactly the same inflow, including transients.
    constexpr static int Count=192;
    constexpr static double Step=1./240.;
    struct Entry {double Rate=0.,Ml=0.;};
    std::array<Entry,Count> Grid{};
    std::int64_t Head=0;
    double Clock=0.;
    Entry Latest;
    const Entry& Item(std::int64_t k)const{return Grid[std::size_t(k%Count)];}
    static Entry Extend(Entry p,double q,double duration)
    {
        return {q,p.Ml+.5*(p.Rate+q)*Max(0.,duration)};
    }
    template<class Inlet> void StepBy(double seconds,const Inlet& flux)
    {
        const double stop=Clock+seconds;
        while(double(Head+1)*Step<=stop)
        {
            const double flow=flux(Clamp(double(Head+1)*Step-Clock,0.,seconds));
            const Entry e=Extend(Item(Head),flow,Step);
            ++Head;
            Grid[std::size_t(Head%Count)]=e;
        }
        Latest=Extend(Item(Head),flux(seconds),stop-double(Head)*Step);
        Clock=stop;
    }
    Entry Read(double t)const
    {
        if(t<=0.)return {};
        if(t>=Clock)return Latest;
        std::int64_t k=std::int64_t(t/Step);
        if(k<Head+1-Count)return Item(Head+1-Count);
        if(k>Head)k=Head;
        const double dt=Max(0.,t-double(k)*Step);
        const double width=k==Head?Clock-double(k)*Step:Step;
        const Entry a=Item(k);
        const Entry b=k==Head?Latest:Item(k+1);
        return Extend(a,Mix(a.Rate,b.Rate,Unit(dt/Max(1.e-14,width))),dt);
    }
    double Mean(double from,double to)const
    {
        if(to<=from+1.e-10)return 0.;
        return Max(0.,(Read(to).Ml-Read(from).Ml)/(to-from));
    }
};

struct Arrival
{
    // A negative inlet is the basin. An actual rim is an interception only
    // after the stream reaches it. CatchML integrates at the crossing plane.
    double HeadTime=0.;
    double Drop=0.;
    double CatchMl=0.;
    double BowlMl=0.;
    double ImpactQ=0.;
    double Blade=0.;
    bool Clipped=false;
};
struct Line
{
    double Rating=100.,Exit=1.;
    double Pressure=1.,Travel=0.,Dwell=0.;
    bool Open=false;
    History Feed;
    double Consumed=-2.;
    double LastSource=-10.,FirstSource=-10.;
    double LastHit=-10.,FirstHit=-10.,LastStrength=0.;
    int LastCatch=-1;
    void Reset(double supply)
    {
        Open=false;Travel=0.;Pressure=Unit(supply);Dwell=0.;
        LastSource=FirstSource=LastHit=FirstHit=-10.;
        Consumed=-2.;LastStrength=0.;LastCatch=-1;Feed=History{};
    }
    double Now()const{return Feed.Clock;}
    double Q()const{return Feed.Latest.Rate;}
    bool Running()const{return Open||Travel>0.||Now()-LastSource<.46||Now()-LastHit<.42;}
    double Position(double seconds)const
    {
        return Unit(Travel+(Open?1.:-1.)*seconds/TurnSeconds);
    }
    double RateAt(double depth)const
    {
        return Feed.Read(Now()-TimeTo(Exit,depth)).Rate;
    }
    static double OpenArea(double position)
    {
        // Dead band at the compressed gasket and progressive return at full lift.
        return Smooth(.048,.976,S(position));
    }
    void Advance(double dt,double supplied,double allowed)
    {
        if(!(dt>0.))return;
        supplied=Unit(supplied);allowed=Unit(allowed);
        const auto flux=[&](double elapsed)
        {
            const double travel=Open?Min(allowed,Position(elapsed)):Max(allowed,Position(elapsed));
            const double pressure=Mix(Pressure,supplied,Unit(elapsed/dt));
            const double q=Rating*OpenArea(travel)*pressure;
            return q<.013?0.:q;
        };
        const bool dry=Q()<=0.;
        Feed.StepBy(dt,flux);
        Pressure=supplied;Travel=allowed;
        if(Q()>0.)
        {
            if(dry)
            {
                // First wet point, so the front cannot jump an entire frame
                // on the way out of a newly opened tap.
                // A newly committed trapezoid can start just before the
                // previous frame boundary. Search that short interval too.
                const double t0=Max(0.,Now()-dt-History::Step);
                double a=0.,b=Now()-t0;
                for(int i=0;i<16;++i)
                {
                    const double t=.5*(a+b);
                    if(Feed.Read(t0+t).Rate>0.)b=t;else a=t;
                }
                if(Now()-LastSource>.32)FirstSource=t0+a;
            }
            LastSource=Now();
        }
    }
    Arrival Land(double dt,double distance,int intercept=-1,double height=0.)
    {
        Arrival a;
        if(!(dt>0.&&distance>0.))return a;
        const double now=Now();
        const bool clipped=intercept>=0 && height>=0. && height<distance;
        const double delay=TimeTo(Exit,clipped?height:distance);
        const double arrival=now-delay;
        const double start=clipped && intercept==LastCatch ? Consumed : Max(Consumed,arrival-dt);
        const double amount=Max(0.,Feed.Read(arrival).Ml-Feed.Read(start).Ml);
        const double available=Min(now-Consumed,now-FirstSource);
        a.HeadTime=Max(0.,Min(delay,available));
        a.Drop=Min(distance,Fall(Exit,a.HeadTime));
        if(clipped)
        {
            // The same parcel cannot be credited a second time if a moving
            // cup is lowered. A newly uncovered front accelerates away from
            // its last interception and has a finite travel time to the drain.
            if(arrival>Consumed)Consumed=arrival;
            a.CatchMl=amount;
            a.Clipped=amount>1.e-9 || (available>=delay && Feed.Read(arrival).Rate>.01);
            if(a.Clipped)a.Drop=height;
            LastCatch=intercept;
            LastHit=FirstHit=-10.;LastStrength=0.;
        }
        else
        {
            LastCatch=-1;
            a.BowlMl=amount;
            a.ImpactQ=amount/dt;
            if(a.ImpactQ>.012)
            {
                if(now-LastHit>.18)FirstHit=Max(now-dt,Max(FirstSource,Consumed)+delay);
                LastHit=now;
                LastStrength=Unit(a.ImpactQ/Rating);
            }
        }
        a.Blade=S(Travel);
        return a;
    }
    double Wetness()const
    {
        return LastStrength*(1.-Smooth(.0,.39,Now()-LastHit));
    }
};
}
