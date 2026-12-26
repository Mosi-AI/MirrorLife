#pragma once
#include "CoreMinimal.h"
#include "PhysicsEngine/PhysicsHandleComponent.h"

// UPhysicsHandleComponent in this target uses Chaos acceleration drives.
// Their gains have units 1/s^2 and 1/s. Multiplying by kg again allowed
// light objects to slip under gravity even while the hand tried to lift.
// Use one response law for the initial hold and every change of contents.
// Contacts, free motion, impacts, impulse and displaced volume still use
// the true mass and inertia. Heavier loads follow more slowly.
namespace QGrip
{
    inline float Response(double Kg)
    {
        return FMath::InvSqrt(1.f+.472f*FMath::Clamp(float(Kg),.006f,15.f));
    }
    // cm of spring travel needed to support this mass against gravity at
    // rest, plus clearance for finite-step damping and the seat's lip.
    inline double LiftAllowance(double Kg,double Gravity)
    {
        const double Omega=57.5*double(Response(Kg));
        return FMath::Clamp(FMath::Abs(Gravity)/(Omega*Omega)+.58,.85,3.4);
    }
    inline void Tune(UPhysicsHandleComponent& Hand,double Kg)
    {
        const float Rate=Response(Kg);
        const float Omega=57.5f*Rate;
        const float Spin=34.2f*Rate;
        Hand.SetLinearStiffness(Omega*Omega);
        Hand.SetLinearDamping(1.87f*Omega);
        Hand.SetAngularStiffness(Spin*Spin);
        Hand.SetAngularDamping(1.91f*Spin);
    }
}
