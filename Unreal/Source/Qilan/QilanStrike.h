#pragma once
#include "QilanSlate.h"

namespace QSlate {
// SI. Presentation and solver use the very same contact coordinates.
// The 19 oz playing cue, leather restitution and lateral effective mass
// describe this virtual instrument. They are not a measured equipment fit.
struct TipImpact {
    static constexpr double StickKg=.539,TipKg=.00338,Restitution=.73;
    static constexpr double MaxRadius=.5,MaxOffset=MaxRadius*Radius;
    V Speed{},Roll{};
    double Side=0.,Axial=0.,StickIn=0.,StickOut=0.,TipSide=0.,Vertical=0.;
    double BallEnergy()const{
        return .5*Kg*(Speed.Len2()+.4*(Roll.Len2()+Side*Side));
    }
    double InEnergy()const{return .5*StickKg*StickIn*StickIn;}
    double OutEnergy()const{
        return BallEnergy()+.5*StickKg*Square(StickOut)+.5*TipKg*Square(TipSide);
    }
    void Apply(Ball& White)const{
        White.Speed=Speed;White.Roll=Roll;White.Side=Side;
    }
    // Preserve the measured-in-game centre-ball control curve. Express the
    // input as cue speed before solving for the coupled ball and shaft.
    static double Hand(double Reference){
        return Reference*.994*(1.+Kg/StickKg)/(1.+Restitution);
    }
    static TipImpact Solve(V Aim,V Bias,double Elevation,double StickSpeed){
        TipImpact S;
        if(!Aim.Finite()||!Bias.Finite()||!std::isfinite(Elevation)||!std::isfinite(StickSpeed)||
            StickSpeed<=0.||Elevation<0.||Elevation>Circle*.25||Aim.Len2()<1.e-10)return S;
        Aim=Aim.Normalize();
        const V F=Bias.Limit(1.)*MaxRadius;
        const double B2=F.Len2(),D=std::sqrt(1.-B2);
        // In the plane transverse to the cue, tip and ball surface leave
        // with the same velocity while chalk holds. A compliant end has a
        // separate effective transverse mass. Lever arm and inertia both
        // contribute to the axial velocity at the contact, I=2mR²/5.
        const double K=2.5*D/(1.+Kg/TipKg+2.5*D*D);
        const double Arm=1.-K*D;
        const double U=(1.+Restitution)*StickSpeed/(1.+Kg/StickKg+2.5*Arm*B2);
        const double W=2.5*U*Arm;
        const double C=std::cos(Elevation),Z=std::sin(Elevation);
        S.StickIn=StickSpeed;S.Axial=U*Kg;
        S.StickOut=StickSpeed-S.Axial/StickKg;
        S.TipSide=S.Axial*K*std::sqrt(B2)/TipKg;
        // Contact r/R = -D*axis + Fx*side + Fy*up. Compute r cross
        // impulse before the bed absorbs vertical travel. No jump mode.
        S.Speed=(Aim*(C-K*F.Y*Z)-Aim.Turn()*(K*F.X))*U;
        S.Vertical=-U*(Z+K*F.Y*C);
        S.Roll=(Aim*F.Y+Aim.Turn()*(F.X*Z))*W;
        S.Side=-W*F.X*C;
        return S;
    }
};
} // namespace QSlate
