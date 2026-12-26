#pragma once
#include <cmath>

// Passive loads on keys and strings. SI at the public boundary. The cross
// products and principal moments supplied by Chaos use the same length unit.
namespace QScore::Load
{
inline double EffectiveKg(double Kg,double X,double Y,double Z,double IX,double IY,double IZ)
{
    if(!(Kg>0.)||!(IX>1.e-12&&IY>1.e-12&&IZ>1.e-12))return Kg;
    const double Den=1./Kg+X*X/IX+Y*Y/IY+Z*Z/IZ;
    return std::isfinite(Den)&&Den>0.?1./Den:Kg;
}
struct FAttack
{
    double Work{};
    int V{};
};
inline FAttack Excite(double Kg,double ImpulseNS,double NeedJ)
{
    if(!(Kg>=.00005&&ImpulseNS>.00004)||!std::isfinite(Kg+ImpulseNS))return {};
    const double Speed=ImpulseNS/Kg;
    const double J=.5*ImpulseNS*Speed;
    // A supported object is allowed to move the lever without firing the hammer.
    if(Speed<.31||J<NeedJ)return {J,0};
    const int V=int(std::lround(23.+94.*std::sqrt(J/(J+.021))));
    return {J,V};
}
// Chaos reports the total normal impulse on the body pair across substeps.
// ImpactPoint, on the other hand, can be a single corner of the contact
// patch. Dividing that total by the corner's reduced mass can amplify the
// reaction to gravity enough to sound a resting key.
// Recover the COM approach speed from the momentum balance along the
// upward normal. Use it as a second, independent limit on excitation.
// Reaction forces still enter the key balance in full.
inline FAttack KeyStrike(double MassKg,double ContactKg,double ImpulseNs,double PostMps,
    double GravityMps,double NeedJ)
{
    if(!(MassKg>0.&&ContactKg>0.)||!std::isfinite(PostMps+GravityMps+ImpulseNs))return {};
    const auto Local=Excite(ContactKg,ImpulseNs,NeedJ);
    if(!Local.V)return Local;
    const double Approach=ImpulseNs/MassKg-PostMps-GravityMps;
    if(!(Approach>0.))return {};
    const auto Body=Excite(MassKg,MassKg*Approach,NeedJ);
    return Body.Work<Local.Work||!Body.V?Body:Local;
}
inline double BearingN(double Kg,double Factor,int Supports)
{
    // Static, level bearing approximation. Never assign the entire weight
    // to every key of one rigid object. The impact solver already splits impulses.
    return Kg>0.&&Factor>0.&&Supports>0?9.80665*Kg*Factor/double(Supports):0.;
}
inline bool Push(double Force,double Need,bool WasDown)
{
    return Force>=Need*(WasDown?.84:1.);
}
struct FTravel
{
    double Position{},Rate{};
    void Step(double Dt,bool Down)
    {
        if(!(Dt>0.))return;
        const double To=Down?1.:0.;
        if(Position==To&&Rate==0.)return;
        const double K=Down?54.:72.;
        const double D=Position-To,M=Rate+K*D,E=std::exp(-K*Dt);
        Rate=(Rate-K*M*Dt)*E;
        Position=To+(D+M*Dt)*E;
        if(std::abs(Position-To)<.0002&&std::abs(Rate)<.02){Position=To;Rate=0.;}
        if(Position<0.){Position=0.;Rate=0.;}
        if(Position>1.){Position=1.;Rate=0.;}
    }
};
}
