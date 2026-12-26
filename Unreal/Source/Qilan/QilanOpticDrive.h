#pragma once

#include "QilanRinseGeometry.h"

// The same small circuit and picking model is exercised by the bench test and
// UE. Geometry follows Studio/taskoptics.py. Lengths are in centimetres.
namespace QOptic
{
    using QClear::V;
    enum Setting:int { Dark=0, Auto=1, Lit=2 };
    constexpr int Count=3, FirstKey=810;
    inline bool Valid(int I){return I>=0 && I<Count;}
    inline bool IsKey(int Key){return Key>=FirstKey && Key<FirstKey+Count;}
    inline int Feed(int I){return I==0?6:1;}
    inline V Axis(int I){return I==0?V{0.,0.,-1.}:V{0.,1.,0.};}
    inline V Centre(int I)
    {
        return I==0?V{677.6,671.7,-203.236}:V{I==1?1547.4:1562.3,382.236,53.98};
    }
    inline int Pick(int I,const V& Eye,const V& Direction,double& Distance)
    {
        // No remote activation through a roof, the back of a cabinet or the
        // glazing of the closed car. Other objects retain the shorter hit.
        const V N=Axis(I),P=Eye-Centre(I);
        if(I==0 && (std::abs(P.x)>69. || std::abs(P.y)>64. || P.z< -88.))return -1;
        const double A=N.dot(P),B=N.dot(Direction);
        if(A<1. || B>-.145)return -1;
        const double T=-A/B;
        if(T>=Distance || T>(I==0?99.:250.))return -1;
        const V R=P+Direction*T;
        if(I==0)
        {
            if(std::abs(R.x)>1.58 || std::abs(R.y)>1.64)return -1;
        }
        else if(R.sq()>1.30*1.30)return -1;
        Distance=T;
        return FirstKey+I;
    }

    struct Channel
    {
        int Mode=Auto;
        bool Fitted=false;
        double Level=0.,Opening=0.;
        explicit Channel(int Initial=Auto):Mode(Initial){}
        bool Select(int I,int Request,bool Supply)
        {
            if(!Fitted || !Supply || Request<Dark || Request>Lit || (I==0 && Request==Auto))return false;
            Mode=Request;
            return true;
        }
        int Next(int I) const {return I==0?(Mode==Lit?Dark:Lit):(Mode+1)%3;}
        double Demand(bool Supply,const QRinse::Unit* Unit) const
        {
            if(!Fitted || !Supply || Mode==Dark)return 0.;
            if(Mode==Lit)return 1.;
            if(!Unit)return 0.;
            // A separately fed courtesy circuit can light an unpowered
            // machine as soon as the door actually swings. A blocked or
            // rejected request alone cannot illuminate a closed hatch.
            const double Door=QRinse::Smooth(Opening*5.2);
            double Closed=0.;
            if(Unit->Lit())
            {
                if(Unit->bLocked)Closed=.185;
                else if(Unit->State==QRinse::Mode::Done)Closed=.842;
                else Closed=.624;
            }
            return Closed+(1.-Closed)*Door;
        }
        bool Advance(double Seconds,bool Reset,bool Supply,const QRinse::Unit* Unit)
        {
            const double Last=Level;
            Opening=Unit?QRinse::Smooth(Unit->DoorU):0.;
            const double Aim=Demand(Supply,Unit);
            if(Reset || !Supply || !Fitted)Level=Aim;
            else if(Last!=Aim)
            {
                const double Tau=Aim>Last?.071:.125;
                Level=Aim+(Last-Aim)*std::exp(-std::fmax(0.,Seconds)/Tau);
                if(std::abs(Level-Aim)<.001)Level=Aim;
            }
            return Last!=Level;
        }
    };

    // Tiny, enclosed sources stop consuming pages outside the immediate
    // area. This only affects illumination in the renderer. The switch
    // position and courtesy logic never depend on a particular camera.
    inline double Proximity(int I,double Separation)
    {
        return 1.-QRinse::Smooth((Separation-(I==0?305.:339.))/(I==0?138.:194.));
    }
}
