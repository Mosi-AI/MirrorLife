#pragma once
#include "QilanVapour.h"
// Free-surface evaporation at serving scale. Centimetres, millilitres,
// seconds, degrees Celsius. No dependency on visibility, quality or time of day.
namespace QTeaHeat56
{
    constexpr double LatentPerMl=QBoil::Latent*QBoil::WaterG;
    constexpr double FirstTea=73.,FirstWall=53.;
    inline double Plume(double Ml,double Degrees,double RH)
    {
        return QBoil::Bound(.69*QBoil::Smooth((Ml-1.4)/26.)*
            QBoil::Smooth((Degrees-54.)/36.)*(.87+.28*RH),0.,.74);
    }
    template<class THeat,class TVolume,class TWithdraw>
    inline double Evaporate(double Dt,double Radius,double& Owed,
            const QBoil::FPhase& Phase,THeat& Heat,const TVolume& Fill,TWithdraw Withdraw)
    {
        if(!(Dt>0. && Dt<=.5) || !std::isfinite(Radius) || !(Radius>0.))return 0.;
        const double Degrees=Heat.Celsius;
        if(!(Degrees>54.) || !(Fill.Ml>.05) || Phase.Submerged){Owed=0.;return 0.;}
        const double Area=QBoil::Bound(Radius*Radius/81.,.02,1.);
        Owed+=Phase.SurfaceW(Degrees,Fill.Ml)*Dt*Area/LatentPerMl;
        if(Owed<.0006)return 0.;
        // Accumulate tiny losses, without waking a sleeping rigid body every tick.
        const double Available=(Degrees-54.)*Heat.Capacity(Fill.Ml)*.9/LatentPerMl;
        const double Amount=QBoil::Bound(Owed,0.,QBoil::Bound(Available,0.,Fill.Ml*.05));
        if(!(Amount>0.))return 0.;
        const double Debit=Withdraw(Amount);
        if(!(Debit>0.))return 0.;
        Owed=QBoil::Bound(Owed-Debit,0.,Owed);
        Heat.Celsius=QBoil::Bound(Degrees-Debit*LatentPerMl/Heat.Capacity(Fill.Ml),54.,Degrees);
        return Debit;
    }
}
