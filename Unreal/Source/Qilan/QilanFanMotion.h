#pragma once

#include <cmath>

// Independent of Unreal types so the coast and cadence limits can be checked
// at the same sample rates as a Pixel Streaming session.
namespace QilanFanMotion
{
    constexpr double Turn = 6.28318530717958647692;

    struct FStep
    {
        double Speed;
        double Mean;
        double Seconds;
    };

    inline FStep Ramp(double Prior, bool bSupplied, double DeltaSeconds)
    {
        const double Target = bSupplied ? 1.0 : 0.0;
        const double Speed = Prior < 0.0 ? Target : Prior;
        if (!(DeltaSeconds > 0.0) || !std::isfinite(DeltaSeconds))
            return {Speed, 0.0, 0.0};

        // The rotor rests at its original angle. A loaded scene starts at
        // its initial operating state. Subsequent power changes have inertia.
        const double Tau = bSupplied ? 0.315 : 0.729;
        const double Blend = -std::expm1(-DeltaSeconds / Tau);
        const double Mean = Target + (Speed - Target) * (Tau / DeltaSeconds) * Blend;
        double Next = Speed + (Target - Speed) * Blend;
        if (std::abs(Next - Target) < 0.0015) Next = Target;
        return {Next, std::fmax(0.0, std::fmin(1.0, Mean)), DeltaSeconds};
    }

    inline double Present(double Phase, double Rpm, int Blades, const FStep& Step, double StreamHz)
    {
        if (Blades <= 0 || !(Step.Seconds > 0.0) || !(Step.Mean > 0.0)) return Phase;

        // The house deliberately disables camera motion blur. Directly
        // sampling a 9-blade rotor at 900 rpm would alias at 135 Hz. Preserve
        // the sign and relative rates, limiting apparent travel to below a
        // fifth of the blade interval per presented frame, including a hitch.
        const double Rated = std::abs(Rpm);
        const double Refresh = std::fmin(1.0 / Step.Seconds,
            StreamHz > 0.0 ? std::fmin(StreamHz, 48.0) : 48.0);
        const double Fraction = std::fmin(0.196, 0.092 + Rated * 0.000079);
        const double Apparent = std::fmin(Rated / 60.0, Refresh * Fraction / Blades);
        const double StepAngle = Turn * Step.Seconds * Step.Mean * Apparent;
        return std::fmod(Phase + std::copysign(StepAngle, Rpm), Turn);
    }
}

