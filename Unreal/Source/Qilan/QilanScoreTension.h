#pragma once
// Geometry-only target for the two fixed-pivot left spans. No audio state.
#include <cmath>

namespace QScore::ZhengTension
{
// Set false and recompile to compare the previous linear target on the same rig.
inline constexpr bool Enabled = true;
inline constexpr double LogTwoOver600 = 0.0011552453009332421823620535357636;
inline constexpr double FullIncrease = 0.25992104989487316476721060727823; // 2^(200/600)-1

// FullAngle is the signed travel in radians from an existing bend part.
// Relative compliance is constrained by that string's authored full stroke.
// This estimates a dimensionless angle, never an absolute force.
[[nodiscard]] inline double Fraction(double Cents, double FullAngle) noexcept
{
    if (!std::isfinite(Cents) || Cents <= 0.0) return 0.0;
    if (Cents >= 200.0) return 1.0;
    const double A = std::fabs(FullAngle);
    if (!(A > 0.0 && A < 1.5707963267948966)) return Cents / 200.0;
    const double Ratio = std::expm1(LogTwoOver600 * Cents) / FullIncrease;
    // Limit of the normalized angle as A tends to zero.
    if (A < 1.e-7) return std::sqrt(Ratio);
    // Stable sec(A)-1, then invert sec(theta)-1 = Extra with atan(tan(theta)).
    const double S = std::sin(0.5 * A);
    const double Extra = Ratio * (2.0 * S * S / std::cos(A));
    const double Target = std::atan(std::sqrt(Extra * (2.0 + Extra))) / A;
    return Target < 1.0 ? Target : 1.0;
}

// Preserve the entire legacy path when disabled, including float rounding.
// Apply only to the event goal, before the existing critically damped solver.
template<bool UseGeometry = Enabled>
[[nodiscard]] inline float Goal(int Cents, float FullAngle) noexcept
{
    if constexpr (!UseGeometry) return Cents / 200.f;
    else return static_cast<float>(Fraction(static_cast<double>(Cents), static_cast<double>(FullAngle)));
}
}
