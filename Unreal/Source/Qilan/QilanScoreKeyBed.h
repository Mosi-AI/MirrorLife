#pragma once
#include <cmath>

// Slow gravitational loading on a grand piano.  No dependence on rendering,
// MIDI, hammer velocity or the kinematic interpolation used to draw a key.
// See Impacts/KeyBed/README.md for the measurement conditions and references.
namespace QScore::KeyBed
{
inline constexpr double Gravity=9.80665,InsetCm=1.3;
inline constexpr double FrictionG=12.25; // half the 48 / 23.5 g spread
constexpr bool Key(int Slot){return Slot>=0&&Slot<88;}

// Design interpolation, not a factory curve for individual notes. Position
// 0 = A0, 39 = C4, 87 = C8. Calibration mass is centered 13 mm from
// the front of EACH key, including the shorter raised accidentals.
constexpr double DownG(int Slot)
{
    return !Key(Slot)?0.:Slot<=39?51.-3.*Slot/39.:48.-2.*(Slot-39)/48.;
}
constexpr double UpG(int Slot){return Key(Slot)?DownG(Slot)-2.*FrictionG:0.;}
constexpr double RequiredNcm(int Slot,double FrontCm)
{
    return FrontCm>InsetCm?Gravity*.001*DownG(Slot)*(FrontCm-InsetCm):0.;
}

// For an isolated rigid bridge on two parallel keys, solve force and
// lateral moment equilibrium about the two nominal support centre lines.
// Along is dot(COM-this pivot, other pivot-this pivot), Span2=|other-this|^2.
// Beyond the span one would need a tensile support. Clamp to compression.
// For more than two supports statics alone does not determine the split.
inline double Share(int Count,int NoteCount,double Along,double Span2)
{
    if(Count<=0)return 0.;
    if(Count!=2||NoteCount!=2||!(Span2>1.e-12)||!std::isfinite(Along+Span2))
        return 1./Count;
    return Along<=0.?1.:Along>=Span2?0.:1.-Along/Span2;
}

// Quasistatic bridge over three or more *observed* piano supports.
// X is along the common horizontal balance rail, in world centimetres.
// A narrow point reaction at each pivot centre line is an approximation.
// Statics alone admits many distributions: choose the one with least
// squared departure from uniform loading (equal tangent compliance).
struct FRailPoint
{
    int Slot;
    double X;
    double Portion=0.;
    double RestNcm=0.; // zero unless this is an idle white key, with no strike
};
inline bool Distribute(FRailPoint* Points,int Notes,int Supports,double CenterCm) noexcept
{
    // The legacy one/two-key rule, pedals and shared non-note supports are
    // deliberately outside this model. Do not synthesize missing contacts.
    if(!Points||Notes<3||Notes>88||Notes!=Supports||!std::isfinite(CenterCm))return false;
    bool Seen[88]{};
    for(int i=0;i<Notes;++i)
    {
        const auto P=Points[i];
        if(!Key(P.Slot)||Seen[P.Slot]||!std::isfinite(P.X))return false;
        Seen[P.Slot]=true;
        // Fixed operation order regardless of the order of contact reports.
        int j=i;
        while(j>0&&Points[j-1].X>P.X){Points[j]=Points[j-1];--j;}
        Points[j]=P;
    }
    for(int i=1;i<Notes;++i)
        if(!(Points[i].X-Points[i-1].X>1.e-6))return false;
    for(int i=0;i<Notes;++i)Points[i].Portion=0.;
    // A COM outside the support interval cannot be balanced without tension.
    // Put the normal resultant on its nearest boundary; leave tipping to Chaos.
    if(CenterCm<=Points[0].X){Points[0].Portion=1.;return true;}
    if(CenterCm>=Points[Notes-1].X){Points[Notes-1].Portion=1.;return true;}

    // Equality-constrained least norm gives an affine reaction profile.
    // Unilateral contact clips it at zero. Its negative end, if present,
    // is the end farthest from the target and cannot become active again.
    int First=0,Last=Notes-1;
    for(;First<Last;)
    {
        const double Inv=1./(Last-First+1);
        const double Origin=Points[First].X;
        double Mean=0.;
        for(int i=First;i<=Last;++i)Mean+=Points[i].X-Origin;
        Mean*=Inv;
        const double Arm=CenterCm-Origin-Mean;
        double Moment=0.;
        for(int i=First;i<=Last;++i)
        {
            const double DX=Points[i].X-Origin-Mean;
            Moment+=DX*DX;
        }
        if(!(Moment>0.)||!std::isfinite(Moment))return false;
        const double Slope=Arm/Moment;
        const auto Value=[&](int i){return Inv+Slope*(Points[i].X-Origin-Mean);};
        // Near the span boundaries evaluate a two-support barycentric
        // split directly, without subtracting nearly equal affine terms.
        if(Last-First==1)
        {
            const double Span=Points[Last].X-Origin;
            const double Right=(CenterCm-Origin)/Span;
            if(!(Right>=0.&&Right<=1.))return false;
            Points[First].Portion=1.-Right;Points[Last].Portion=Right;
            return true;
        }
        if(Value(First)<=0.){++First;continue;}
        if(Value(Last)<=0.){--Last;continue;}
        for(int i=First;i<=Last;++i)
        {
            const double V=Value(i);
            if(!(V>=0.&&V<=1.))return false;
            Points[i].Portion=V;
        }
        return true;
    }
    return false;
}
inline double PortionFor(const FRailPoint* Points,int Count,int Slot) noexcept
{
    if(Points&&Count<=88)for(int i=0;i<Count;++i)
        if(Points[i].Slot==Slot)return Points[i].Portion;
    return 0.;
}

inline double AppliedNcm(int Slot,double Required,double Kg,double GravityArmCm,double Portion)
{
    if(!Key(Slot)||!(Required>0.&&Kg>0.&&GravityArmCm>0.&&Portion>0.&&Portion<=1.)||
        !std::isfinite(Required+Kg+GravityArmCm+Portion))return 0.;
    // A tilted object cannot bear farther out than the end of the key.
    const double End=InsetCm+Required/(Gravity*.001*DownG(Slot));
    return Gravity*Kg*Portion*(GravityArmCm<End?GravityArmCm:End);
}
inline bool Down(int Slot,double Required,double Applied,bool Loaded)
{
    if(!Key(Slot)||!(Required>0.&&Applied>0.)||!std::isfinite(Required+Applied))return false;
    // A key at rest needs DW to start. On unloading it can raise UW.
    return Loaded?Applied>Required*(UpG(Slot)/DownG(Slot)):Applied>=Required;
}


// Only before breakaway. If H's centre-line solve starts an idle key, check
// for a nonnegative static balance with all three white keys below breakaway.
// Never redistribute a moving, held, pedal, raised, or struck key. Do not
// change the force, lever, friction, travel or contacts to obtain a fit.
inline bool HoldThree(FRailPoint* P,int Count,double C,double Kg,double Arm) noexcept
{
    if(!P||Count!=3||!(Kg>0.&&Arm>0.)||!std::isfinite(C+Kg+Arm))return false;
    double Limit[3]{};
    bool Starts=false;
    for(int i=0;i<3;++i)
    {
        const auto& A=P[i];
        if(!Key(A.Slot)||!(A.RestNcm>0.)||!(A.Portion>=0.&&A.Portion<=1.)||
           !std::isfinite(A.RestNcm+A.X)|| (i&&!(A.X>P[i-1].X)))return false;
        const int Class=(21+A.Slot)%12;
        if(Class==1||Class==3||Class==6||Class==8||Class==10)return false;
        const double Full=AppliedNcm(A.Slot,A.RestNcm,Kg,Arm,1.);
        if(!(Full>0.)||!std::isfinite(Full))return false;
        Limit[i]=A.RestNcm/Full;
        if(!(Limit[i]>0.)||!std::isfinite(Limit[i]))return false;
        Starts|=A.Portion>=Limit[i];
    }
    if(!Starts||!(C>P[0].X&&C<P[2].X))return false;
    // The middle portion u leaves L=1-b-(1-a)u, R=b-au. The larger
    // outside utilization decreases, while u/Limit[1] increases.
    const double Span=P[2].X-P[0].X;
    const double a=(P[1].X-P[0].X)/Span,b=(C-P[0].X)/Span;
    if(!(a>0.&&a<1.&&b>0.&&b<1.))return false;
    const double Left=(1.-b)/(1.-a+Limit[0]/Limit[1]);
    const double Right=b/(a+Limit[2]/Limit[1]);
    const double CapL=(1.-b)/(1.-a),CapR=b/a;
    double Mid=Left>Right?Left:Right;
    if(Mid>CapL)Mid=CapL;
    if(Mid>CapR)Mid=CapR;
    const double Part[3]={Mid==CapL?0.:1.-b-(1.-a)*Mid,Mid,Mid==CapR?0.:b-a*Mid};
    for(int i=0;i<3;++i)
        if(!(Part[i]>=0.&&Part[i]<=1.&&Part[i]<Limit[i]*(1.-1.e-10)))return false;
    for(int i=0;i<3;++i)P[i].Portion=Part[i];
    return true;
}

// Gravity-driven branch only. Preserve the original critically damped
// shape, but bound the rate from available load and actual pivot radius.
// ArcM >= |d(surface height)/d(normalized travel)|. Include the second
// angular derivative in the bound. No fitted key inertia or extra spring.
inline double Capacity(double Required,double Applied,bool Pressed)
{
    if(!(Required>0.&&Applied>0.))return 0.;
    const double Excess=(Pressed?Applied-Required:Required-Applied)/Applied;
    return Excess<=0.?0.:Excess<1.?Excess:1.;
}
template<class T>
inline void Advance(T& X,double Dt,bool Pressed,int Slot,double Required,
                    double Applied,double ArcM,double Radians)
{
    if(!(Dt>0.&&std::isfinite(Dt)))return;
    if(!Key(Slot)||!(Required>0.&&Applied>0.&&ArcM>0.))
    {
        X.Step(Dt,Pressed);
        return;
    }
    const double Target=Pressed?1.:0.;
    if(X.Position==Target&&X.Rate==0.)return;
    const double Limit=Pressed?Required:Required*(UpG(Slot)/DownG(Slot));
    const double Excess=Capacity(Limit,Applied,Pressed);
    if(!(Excess>0.)){X.Rate=0.;return;} // static friction can hold an intermediate position
    const double K=std::sqrt(Gravity*Excess/(ArcM*(1.+std::abs(Radians))));
    // Keep a monotone approach when a sliding mass changes the moment.
    // Do not initiate motion with the former, stronger load's rate.
    const double D=X.Position-Target,Bound=std::abs(D)*K;
    if(X.Rate*D>0.)X.Rate=0.;
    if(std::abs(X.Rate)>Bound)X.Rate=-K*D;
    const double B=X.Rate+K*D,E=std::exp(-K*Dt);
    X.Position=Target+(D+B*Dt)*E;
    X.Rate=(X.Rate-K*B*Dt)*E;
    if(std::abs(X.Position-Target)<.0002&&std::abs(X.Rate)<.02)
    {
        X.Position=Target;X.Rate=0.;
    }
}
}
