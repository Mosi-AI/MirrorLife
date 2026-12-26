#pragma once
// SI boundary. Only the player's electric guitar and bass have these fitted wires.
// The bridge to Chaos supplies a rest-space contact position (m), integrated impulse
// (N s), and effective striker mass (kg). No device, clocks, allocator or pitch events.
#include "QilanScoreLoad.h"
#include "QilanScoreScaleObserve.h"

namespace QScore::Pluck
{
struct FResponse
{
    // -1 leaves FMotion::Strike untouched. No change to a manual note's playback.
    double Peak=-1.;
    double PeakM{}, WorkJ{}, HoldN{}, Projection{};
    bool SlopeLimit{}, RigLimit{};
};
struct FImpact
{
    Load::FAttack Attack{};
    FResponse Motion{};
    double TransverseNs{},MovingKg{},AvailableJ{};
};
inline double CapM(const Scale::FObservation& O,double AngleRad) noexcept
{
    return O.Valid()&&std::isfinite(AngleRad)&&std::abs(AngleRad)<.1?
        .5*(O.Span.StartM+O.Span.LengthM)*std::abs(std::sin(AngleRad)):0.;
}

// L2 projection on the two existing rigid halves. Integrate the product of two
// linear functions on each overlap; integral of the squared unit rig is 1/3.
inline double Project(const Scale::FObservation& O) noexcept
{
    if(!O.Valid())return 0.;
    const double S=O.Span.StartM/(O.Span.StartM+O.Span.LengthM),P=O.Fraction;
    if(!(S>=0.&&S<P&&P<1.))return 0.;
    const auto Product=[](double L,double R,double A,double B,double C,double D)
    {
        const double Lo=L>A?L:A,Hi=R<B?R:B;
        if(!(Lo<Hi))return 0.;
        const double F=C+(D-C)*(Lo-A)/(B-A),G=C+(D-C)*(Hi-A)/(B-A);
        const double X=1.-std::abs(2.*Lo-1.),Y=1.-std::abs(2.*Hi-1.);
        return .5*(Hi-Lo)*(F*(2.*X+Y)+G*(X+2.*Y));
    };
    const double Fit=Product(0.,.5,S,P,0.,1.)+Product(.5,1.,S,P,0.,1.)+
                     Product(0.,.5,P,1.,1.,0.)+Product(.5,1.,P,1.,1.,0.);
    return Fit>1.?1.:Fit;
}
inline FResponse Envelope(const Scale::FObservation& O,double Cap,double EnergyJ) noexcept
{
    if(!O.Valid()||!Scale::Positive(Cap)||!Scale::Positive(EnergyJ))return {};
    const auto Edge=Scale::Displace(O.Point,O.Point.LimitM());
    if(!Edge.Valid())return {};
    const bool Bound=EnergyJ>Edge.WorkJ;
    const auto LoadAtPeak=Bound?Edge:Scale::ForEnergyJ(O.Point,EnergyJ);
    const double Fit=Project(O);
    if(!LoadAtPeak.Valid()||!Scale::Positive(Fit))return {};
    const double Peak=Fit*LoadAtPeak.TravelM/Cap;
    return {Peak>1.?1.:Peak,LoadAtPeak.TravelM,LoadAtPeak.WorkJ,LoadAtPeak.HoldN,Fit,Bound,Peak>1.};
}

// Inputs must be finite. A lost scale record, rest mapping or hull radius retains
// the previous contact path. An actual rigid stop or axial impulse is not a pluck.
// RawNs is the existing magnitude BEFORE vector conversion, preserving threshold
// decisions under roundoff. The impulse vector must be in the same rest frame as R.
inline FImpact Resolve(const Region* R,V3 PointM,V3 ImpulseNs,double RawNs,double Kg,
                       double NeedJ,double AngleRad,double RadiusM,int Cents=0,double EndInsetM=0.) noexcept
{
    if(!Scale::Positive(Kg)||!Scale::Positive(RawNs)||!Scale::Positive(NeedJ)||
       !std::isfinite(RawNs*(RawNs/Kg)))return {};
    FImpact Out{};
    Out.Attack=Load::Excite(Kg,RawNs,NeedJ);
    if(!Out.Attack.V||!R||!Amplified(R->id)||!Scale::Positive(RadiusM))return Out;
    const auto* Wire=Scale::Reference(R->id,R->slot);
    if(!Wire||R->role!=Role::String||R->hasLeft)return Out;
    const auto Axis=PickDetail::Sub(R->end,R->start);
    const double Len2=PickDetail::Dot(Axis,Axis);
    if(!Scale::Positive(Len2)||std::abs(std::sqrt(Len2)-Wire->LengthM)>.00005)return Out;
    const auto Delta=PickDetail::Sub(PointM,R->start);
    const double F=PickDetail::Dot(Delta,Axis)/Len2;
    const auto Gap=PickDetail::Sub(Delta,PickDetail::Scale(Axis,F));
    // Ring vertices give the true circumscribed radius, not the UI's broad pick zone.
    // 1 um covers quantisation of the rest anchors, not a second contact shape.
    const double Edge=RadiusM+.000001;
    if(!(PickDetail::Dot(Gap,Gap)<=Edge*Edge&&F>=-Edge/Wire->LengthM&&F<=1.+Edge/Wire->LengthM))return Out;
    const auto Span=Scale::Note(R->id,R->slot,Cents);
    if(!Span.Valid())return Out;
    // The two end rings may round a couple of micrometres inside the span.
    // A strike directly on their fixed cap must not become an audible voice.
    if(!(EndInsetM>=0.&&EndInsetM<RadiusM))return Out;
    const double Guard=EndInsetM/Wire->LengthM+1.e-12;
    if(!(F>Span.StartM/Wire->LengthM+Guard&&F<1.-Guard))return {};
    const auto O=Scale::ObservePoint(*R,Cents,PointM);
    if(!O.Valid())return Out;
    const double Ratio=PickDetail::Dot(ImpulseNs,ImpulseNs)/(RawNs*RawNs);
    if(!(Ratio>.999999&&Ratio<1.000001))return Out;
    // Use a normalised projection, stable at near-axial impact. Keep exactly
    // the incoming scalar for a perpendicular hit at the old velocity gate.
    const double Cos=PickDetail::Dot(ImpulseNs,Axis)/(RawNs*std::sqrt(Len2));
    if(!std::isfinite(Cos))return Out;
    const double Portion=1.-Cos*Cos/Ratio;
    if(!(Portion>1.e-15))return {};
    Out.TransverseNs=RawNs*std::sqrt(Portion);
    Out.Attack=Load::Excite(Kg,Out.TransverseNs,NeedJ);
    if(!Out.Attack.V)return Out;

    // Triangular displacement basis phi, 1 at the contact and 0 at the two
    // active ends. Integral(mu * phi^2) = mu * speaking length / 3.
    // Treat J_perp/Kg as the incoming effective speed proxy used by Load::Excite.
    // Capture the mode's share at a common speed, without inferring restitution
    // or counting the striker's residual kinetic energy as string energy.
    Out.MovingKg=Scale::Nominal(R->id,R->slot).MassKgPerM*O.Span.LengthM/3.;
    const double Speed=Out.TransverseNs/(Kg+Out.MovingKg);
    Out.AvailableJ=.5*Out.MovingKg*Speed*Speed;
    Out.Motion=Envelope(O,CapM(O,AngleRad),Out.AvailableJ);
    return Out;
}

// OPTIONAL direct right-hand picks. Velocity01 is not force. Equal energy to
// this wire's old open midpoint animation, clipped at the existing peak. No
// offset inference from the right hand. Keyboard/score have no known position.
inline double PickPeak(const Region& R,const Result& Hit,const FConcert& Concert,
                       double AngleRad,float Velocity01) noexcept
{
    if(!Amplified(R.id)||!(Velocity01>0.f&&Velocity01<=1.f))return -1.;
    const auto O=Scale::ObservePick(R,Hit,Concert);
    if(!O.Valid())return -1.;
    const double Cap=CapM(O,AngleRad),Old=std::sqrt(double(Velocity01));
    const double Half=.5*(O.Span.StartM+O.Span.LengthM);
    const auto Reference=Scale::Displace({Half,Half,O.Span.TensionN},Cap*Old);
    const auto New=Envelope(O,Cap,Reference.WorkJ);
    return New.Peak>Old?Old:New.Peak;
}
}
