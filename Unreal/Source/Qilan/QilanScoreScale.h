#pragma once
// QScore string mechanics diagnostic. Header only, SI, no device, allocator or playback.
// Kgf catalogue values, SKU/scale notes and uncertainty are in Sources.md.
// An open-note fit is a calibration, NOT an independent measurement of linear mass.
#include <cmath>

namespace QScore::Scale
{
inline constexpr double NPerKgf = 9.80665;
inline constexpr double LimitSlope = .05; // both local slopes, for the light transverse load model
struct FSpec
{
    int Id,Slot,OpenMidi,TopCents;
    double LengthM,KgForce;
    const char* Part;
};
inline constexpr FSpec Chart[] = {
    {2,0,40,2200,.6477, 6.531,"NW042"},
    {2,1,45,2200,.6477, 7.048,"NW032"},
    {2,2,50,2200,.6477, 7.148,"NW024"},
    {2,3,55,2200,.6477, 6.675,"PL016"},
    {2,4,59,2200,.6477, 5.008,"PL011"},
    {2,5,64,2200,.6477, 5.973,"PL009"},
    {3,0,55,2400,.3250, 4.8,  "PI04"},
    {3,1,62,2400,.3250, 4.6,  "PI03"},
    {3,2,69,2400,.3250, 5.5,  "PI02"},
    {3,3,76,2400,.3250, 8.3,  "PI01PT"},
    {6,0,28,2000,.8636,17.310,"XLB105"},
    {6,1,33,2000,.8636,20.607,"XLB085"},
    {6,2,38,2000,.8636,21.978,"XLB065"},
    {6,3,43,2000,.8636,19.328,"XLB045"}
};
constexpr const FSpec* Reference(int Id,int Slot) noexcept
{
    if(Slot<0)return nullptr;
    if(Id==2&&Slot<6)return &Chart[Slot];
    if(Id==3&&Slot<4)return &Chart[6+Slot];
    if(Id==6&&Slot<4)return &Chart[10+Slot];
    return nullptr;
}
struct FWire
{
    double LengthM{},TensionN{},MassKgPerM{};
};
inline bool Positive(double X) noexcept {return X>0.&&std::isfinite(X);}
inline bool Good(const FWire& W) noexcept
{
    return Positive(W.LengthM)&&Positive(W.TensionN)&&Positive(W.MassKgPerM);
}
inline double FitMassKgPerM(double LengthM,double TensionN,double FundamentalHz) noexcept
{
    if(!Positive(LengthM)||!Positive(TensionN)||!Positive(FundamentalHz))return 0.;
    const double Speed=2.*LengthM*FundamentalHz;
    const double Mu=TensionN/(Speed*Speed);
    return Positive(Mu)?Mu:0.;
}
inline double TuneN(double LengthM,double MassKgPerM,double FundamentalHz) noexcept
{
    if(!Positive(LengthM)||!Positive(MassKgPerM)||!Positive(FundamentalHz))return 0.;
    const double Speed=2.*LengthM*FundamentalHz;
    const double T=MassKgPerM*Speed*Speed;
    return Positive(T)?T:0.;
}
inline FWire Nominal(int Id,int Slot) noexcept
{
    const FSpec* C=Reference(Id,Slot);
    if(!C)return {};
    const double F=440.*std::exp2((C->OpenMidi-69)/12.);
    const double T=C->KgForce*NPerKgf;
    return {C->LengthM,T,FitMassKgPerM(C->LengthM,T,F)};
}
inline double FrequencyHz(const FWire& W) noexcept
{
    if(!Good(W))return 0.;
    const double Hz=std::sqrt(W.TensionN/W.MassKgPerM)/(2.*W.LengthM);
    return Positive(Hz)?Hz:0.;
}
// StartM is along the complete unbent string from the nut. The bridge is at L.
// An arbitrary rigid stop is independent of instrument-specific UI quantisation.
struct FSpan
{
    double StartM{},LengthM{},TensionN{},Hz{};
    bool Valid() const noexcept
    {
        return StartM>=0.&&std::isfinite(StartM)&&Positive(LengthM)&&Positive(TensionN)&&Positive(Hz);
    }
};
inline FSpan AtPosition(const FWire& W,double StartM) noexcept
{
    if(!Good(W)||!(StartM>=0.&&StartM<W.LengthM))return {};
    const double L=W.LengthM-StartM;
    const double Hz=FrequencyHz({L,W.TensionN,W.MassKgPerM});
    if(!Positive(Hz))return {};
    return {StartM,L,W.TensionN,Hz};
}
// Prefer the already-resolved Concert.Nodes[id][slot].Offset, not a raw pick position.
// A point near the bridge is often the right hand, not a stop.
inline FSpan AtOffset(const FWire& W,int Id,int Cents) noexcept
{
    const auto* C=Reference(Id,0);
    if(!C||Cents<0||Cents>C->TopCents||(Id!=3&&Cents%100))return {};
    return AtPosition(W,W.LengthM*(1.-std::exp2(-Cents/1200.)));
}
inline FSpan Note(int Id,int Slot,int Cents) noexcept
{
    return AtOffset(Nominal(Id,Slot),Id,Cents);
}
// Offline reproduction of QilanScoreCore.h::Fingering for a contact already classified
// as a left-hand stop. Reject positions outside the physical string instead of clamping.
inline int StopCents(int Id,double Fraction,bool Snap=false) noexcept
{
    const auto* C=Reference(Id,0);
    if(!C||!(Fraction>=0.&&Fraction<=1.))return -1;
    if(Fraction<=.007)return 0;
    if(Fraction>=.75)return C->TopCents;
    const double N=-12.*std::log2(1.-Fraction);
    const int K=Id==3?int(std::lround(N*(Snap?1.:100.)))*(Snap?100:1):int(std::ceil(N-1.e-4))*100;
    return K>C->TopCents?C->TopCents:K;
}
struct FPoint
{
    double A{},B{},TensionN{};
    bool Valid() const noexcept {return Positive(A)&&Positive(B)&&Positive(TensionN);}
    double LimitM() const noexcept {return Valid()?LimitSlope*(A<B?A:B):0.;}
};
// Offsets measured from the effective stop, not from the beginning of each mesh half.
inline FPoint FromStop(const FSpan& Span,double DistanceM) noexcept
{
    if(!Span.Valid()||!(DistanceM>0.&&DistanceM<Span.LengthM))return {};
    return {DistanceM,Span.LengthM-DistanceM,Span.TensionN};
}
inline FPoint FromNutFraction(const FSpan& Span,double Fraction) noexcept
{
    if(!Span.Valid()||!(Fraction>0.&&Fraction<1.))return {};
    const double Full=Span.StartM+Span.LengthM;
    // Projection and StartM + LengthM each round independently. A sub-picometre
    // reconstruction error at a rigid end must never become a finite spring.
    constexpr double Guard=1.e-12;
    if(!(Fraction>Span.StartM/Full+Guard&&Fraction<1.-Guard))return {};
    return FromStop(Span,Fraction*Full-Span.StartM);
}
struct FLoad
{
    // Positive HoldN is the magnitude the hand supplies, perpendicular to the initial string.
    // The restoring force is opposite. WorkJ is the reversible potential, not emitted sound.
    double TravelM{},HoldN{},WorkJ{},SlopeNPerM{};
    bool Valid() const noexcept {return Positive(SlopeNPerM);}
    // Area must be the supplied effective projected contact patch, not the screen pick radius.
    // Negative explicitly signals no physical area / pressure unavailable.
    double PressurePa(double AreaM2) const noexcept
    {
        if(!Valid()||!Positive(AreaM2))return -1.;
        const double P=HoldN/AreaM2;
        return std::isfinite(P)?P:-1.;
    }
};
inline FLoad Displace(const FPoint& P,double TravelM) noexcept
{
    if(!P.Valid()||!(TravelM>=0.&&TravelM<=P.LimitM()))return {};
    const double D=TravelM;
    const double L=std::hypot(P.A,D),R=std::hypot(P.B,D);
    if(!Positive(L)||!Positive(R))return {};
    const double X=P.A/L,Y=P.B/R;
    const double K=P.TensionN*(X*X/L+Y*Y/R);
    const double F=P.TensionN*(D/L+D/R);
    // Rationalised excess length avoids catastrophic cancellation near zero travel.
    const double U=P.TensionN*D*(D/(P.A+L)+D/(P.B+R));
    if(!Positive(K)||!std::isfinite(F)||!std::isfinite(U))return {};
    return {D,F,U,K};
}
namespace Detail
{
template<bool Energy>
inline FLoad Inverse(const FPoint& P,double Want) noexcept
{
    if(!P.Valid()||!std::isfinite(Want)||Want<0.)return {};
    if(Want==0.)return Displace(P,0.);
    const double Top=P.LimitM();
    const auto Edge=Displace(P,Top);
    const double Peak=Energy?Edge.WorkJ:Edge.HoldN;
    if(!Edge.Valid()||Want>Peak)return {};
    if(Want==Peak)return Edge;
    // For 0 <= D/a,D/b <= .05 the load is within .13% of its small-D limit.
    // Bracket locally using the tangent at rest, then monotonically bisect.
    const double K0=Displace(P,0.).SlopeNPerM;
    if(!Positive(K0))return {};
    const double Linear=Energy?std::sqrt(2.*Want/K0):Want/K0;
    if(!Positive(Linear))return {};
    double Low=0.,High=Linear*1.002;
    if(High>Top)High=Top;
    for(int J=0;J<54;++J)
    {
        const double Mid=Low+.5*(High-Low);
        if(Mid==Low||Mid==High)break;
        const auto L=Displace(P,Mid);
        if(!L.Valid())return {};
        if((Energy?L.WorkJ:L.HoldN)<Want)Low=Mid;
        else High=Mid;
    }
    return Displace(P,High);
}
}
inline FLoad ForEnergyJ(const FPoint& P,double J) noexcept {return Detail::Inverse<true>(P,J);}
inline FLoad ForForceN(const FPoint& P,double ForceN) noexcept {return Detail::Inverse<false>(P,ForceN);}
inline FLoad ForPressurePa(const FPoint& P,double Pa,double AreaM2) noexcept
{
    if(!Positive(AreaM2)||!std::isfinite(Pa)||Pa<0.)return {};
    return ForForceN(P,Pa*AreaM2);
}
}
