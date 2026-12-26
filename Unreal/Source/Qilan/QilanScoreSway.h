#pragma once
// Auxiliary slow swing of the three free plates. SI inputs. All masses are
// estimates from the F49 shell mesh at 8607 kg/m^3, not weighed instruments.
#include <cmath>
namespace QScore::Sway
{
struct FPlate
{
    double InertiaKgM2{}, Hz{}, DampingPerS{};
};
inline constexpr double None=2.;
inline constexpr FPlate Plate(int Slot) noexcept
{
    return Slot==7?FPlate{.0178567789829,2.48,4.15}:
           Slot==8?FPlate{.0279347586748,2.14,3.35}:
           (Slot==9||Slot==10)?FPlate{.0556329232559,1.86,3.06}:FPlate{};
}
// Resolve the sign independently of which actor received the hit callback.
// AxisImpulse is dot(axis, (point_m-pivot_m) cross normal_impulse_Ns).
// IntoFace is the cosine from the striker's mass centre toward the impact,
// dotted with that same, possibly reversed normal impulse direction.
// The centre of a non-convex striker may not indicate its contact side.
// Decline highly tangential or incomplete inputs and keep the old gesture.
inline double Drive(int Slot,double AxisImpulse,double IntoFace,
                    double SignedStrokeRad,double WorkJ) noexcept
{
    constexpr double Tau=6.283185307179586476925286766559;
    const auto P=Plate(Slot);
    if(P.InertiaKgM2==0.||!std::isfinite(AxisImpulse)||!std::isfinite(WorkJ)||
       !(WorkJ>0.)||!(std::abs(IntoFace)>.08&&std::abs(IntoFace)<1.00001)||
       !(std::abs(SignedStrokeRad)>.001&&std::abs(SignedStrokeRad)<.25))return None;
    const double Rate=SignedStrokeRad*Tau*P.Hz;
    const double Full=.5*P.InertiaKgM2*Rate*Rate;
    const double Max=WorkJ>=Full?1.:std::sqrt(WorkJ/Full);
    const double Kick=(IntoFace<0.?-AxisImpulse:AxisImpulse)/(Rate*P.InertiaKgM2);
    if(!std::isfinite(Kick))return None;
    return Kick>Max?Max:Kick< -Max?-Max:Kick;
}
} // namespace QScore::Sway
