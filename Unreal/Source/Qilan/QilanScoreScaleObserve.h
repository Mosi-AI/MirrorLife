#pragma once
// Optional adapters for existing QScore data only. The core header does not depend on these.
// No note, contact, sampler, input or scene state is modified.
#include "QilanScoreScale.h"
#include "QilanScoreCore.h"
#include "QilanScorePick.h"
namespace QScore::Scale
{
struct FObservation
{
    FSpan Span{};       // from actual rest anchors and the currently tuned wire
    FPoint Point{};     // requires a hit strictly in the active span
    double Fraction{};  // relative to the full nut-to-bridge distance
    double AxisGapM{};  // separation from rest axis, NOT a transverse string displacement
    bool Valid() const noexcept {return Span.Valid()&&Point.Valid();}
};
inline FObservation ObservePoint(const Region& R,int Cents,V3 WorldM) noexcept
{
    const auto* Spec=Reference(R.id,R.slot);
    if(!Spec||R.role!=Role::String||R.hasLeft)return {};
    const V3 Axis=PickDetail::Sub(R.end,R.start);
    const double Len2=PickDetail::Dot(Axis,Axis);
    if(!Positive(Len2))return {};
    const double L=std::sqrt(Len2);
    // Catch e.g. a cm/m mix-up, a half mesh or a different instrument's touch record.
    if(std::abs(L-Spec->LengthM)>.00005)return {};
    const V3 Offset=PickDetail::Sub(WorldM,R.start);
    const double T=PickDetail::Dot(Offset,Axis)/Len2;
    if(!(T>0.&&T<1.))return {};
    const auto Gap=PickDetail::Sub(Offset,PickDetail::Scale(Axis,T));
    const double D=std::sqrt(PickDetail::Dot(Gap,Gap));
    if(!std::isfinite(D))return {};
    auto W=Nominal(R.id,R.slot);W.LengthM=L;
    const auto Span=AtOffset(W,R.id,Cents);
    return {Span,FromNutFraction(Span,T),T,D};
}
// Caller has already resolved the member from the actual collision. Contact point
// is transformed back to that member's rest pose and converted cm -> m beforehand.
// No violin excitation from falling objects. QilanScoreImpact currently attacks open strings.
inline FObservation ObserveBody(const Region& R,V3 RestPointM) noexcept
{
    if(!Amplified(R.id))return {};
    return ObservePoint(R,0,RestPointM);
}
// Only apply to separately identified right-hand picks. Do not reinterpret a neck
// contact as the pick, nor use Hit.eccentricity or the cursor radius as displacement.
inline FObservation ObservePick(const Region& R,const Result& Hit,const FConcert& Concert) noexcept
{
    if(!Reference(R.id,R.slot)||R.id!=Hit.instrument||R.slot!=Hit.slot||Hit.toLeft)return {};
    return ObservePoint(R,Concert.Nodes[R.id][R.slot].Offset,Hit.point);
}
}
