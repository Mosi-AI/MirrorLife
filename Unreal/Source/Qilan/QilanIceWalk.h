#pragma once

#include "QilanBasin.h"

// Pedestrian controller for a load-bearing outdoor sheet only.
// World cm, s. These are short first-person stopping targets, not coefficients
// for the Chaos material on the ice box or for any carried object.
namespace QIceWalk
{
    struct XY { double X=0.,Y=0.; };
    struct Step { XY Distance,Velocity; };

    inline bool Contact(double X,double Y,double Feet,double Jump,double Vertical)
    {
        return Jump==0. && Vertical==0. && std::abs(Feet-QLane::IceZ)<.01 && QLane::Outdoor(X,Y);
    }

    inline Step Travel(XY V,XY Goal,double Dt,double Powder)
    {
        if(!(Dt>0.) || Dt>.101)return {};
        const double Snow=std::clamp(Powder,0.,1.);
        const double Grip=Snow*Snow*(3.-2.*Snow);
        constexpr double WalkSpeed=151.;
        if(Goal.X*Goal.X+Goal.Y*Goal.Y>1.e-8)
        {
            // Turn the *target* with the camera. Resolve the velocity error
            // in world space, integrating even the frame that reaches Goal.
            const XY Error{Goal.X-V.X,Goal.Y-V.Y};
            const double Change=std::sqrt(Error.X*Error.X+Error.Y*Error.Y);
            const double Time=Change/(1810.+810.*Grip);
            const double T=std::min(Time,Dt);
            const double F=Time>Dt?Dt/Time:1.;
            const XY End=Time>Dt?XY{V.X+F*Error.X,V.Y+F*Error.Y}:Goal;
            return {{.5*(V.X+End.X)*T+Goal.X*(Dt-T),.5*(V.Y+End.Y)*T+Goal.Y*(Dt-T)},End};
        }

        // Release: fast strides brake more strongly until walking speed.
        // Split exactly at that speed and at rest, independent of frame rate.
        const double Speed=std::sqrt(V.X*V.X+V.Y*V.Y);
        if(Speed<1.e-5)return {};
        double Remaining=Speed,Distance=0.;
        auto Brake=[&](double Limit,double Rate)
        {
            if(Remaining<=Limit || Dt<=0.)return;
            const double A=Rate*(1.+.63*Grip);
            const double Time=(Remaining-Limit)/A,T=std::min(Time,Dt);
            const double End=Time>Dt?Remaining-A*T:Limit;
            Distance+=.5*(Remaining+End)*T;
            Remaining=End;
            Dt-=T;
        };
        Brake(WalkSpeed,1780.);
        Brake(0.,600.);
        const double D=Distance/Speed,F=Remaining/Speed;
        return {{V.X*D,V.Y*D},{V.X*F,V.Y*F}};
    }

    // On a turn there can still be drift toward a bank even when the
    // along-bank input is strong. Compare each axis to that frame's demand.
    inline bool Drifting(double Distance,double Drive)
    {
        return Distance>std::max(Drive,0.)+.0001 || Distance<std::min(Drive,0.)-.0001;
    }

    // Walk may have rejected one axis, or completed only some of its
    // substeps. Cancel the blocked component, never a turn already away.
    inline double Accepted(double Velocity,double Wanted,double Moved)
    {
        if((Wanted>Moved+.0001 && Wanted>0. && Velocity>0.) ||
           (Wanted<Moved-.0001 && Wanted<0. && Velocity<0.))return 0.;
        return Velocity;
    }
}
