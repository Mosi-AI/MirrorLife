#pragma once
#include "QilanGridModel.h"

namespace QSupply
{
    struct Cistern
    {
        double Volume=6.,Left=0.,FlushRate=0.,FillRate=0.,Push[2]={},WasteMl=0.,UsedMl=0.;
        bool Press(bool Full)
        {
            // A mechanical release: an isolated supply still permits one flush.
            if(Left>0.||Volume<.55)return false;
            Left=Limit(Volume,0.,Full?6.:3.);
            Push[Full?1:0]=.365;return true;
        }
        double Stroke(bool Full)const
        {
            const double Time=Push[Full?1:0];
            return Unit(Time/.182)*Unit((.365-Time)/.071);
        }
        void Tick(double Dt,double Head,Tally& Totals)
        {
            if(Dt<=0.)return;
            for(double& Pulse:Push)Pulse=Limit(Pulse-Dt,0.,.365);
            const double Supplied=Volume;
            // Head-dependent emptying followed by a float valve. No refill credit
            // is applied to the discharge still in progress, even at low FPS.
            if(Left>0.)
            {
                const double Down=Limit((.561+1.073*std::sqrt(Unit(Volume/6.)))*Dt,0.,Left);
                Volume=Limit(Volume-Down,0.,6.);Left-=Down;
                WasteMl+=Down*1000.;Totals.Drain(Down*1000.);
            }
            else if(Volume<6.)
            {
                const double Ml=Limit(145.*std::sqrt(Unit(Head))*(.21+.79*Unit((6.-Volume)*3.))*Dt,0.,(6.-Volume)*1000.);
                Volume=Limit(Volume+Ml*.001,0.,6.);UsedMl+=Ml;
                Totals.Use(Ml);
            }
            FlushRate=Limit((Supplied-Volume)/Dt,0.,2.);
            FillRate=Limit((Volume-Supplied)/Dt,0.,1.);
        }
    };
}
