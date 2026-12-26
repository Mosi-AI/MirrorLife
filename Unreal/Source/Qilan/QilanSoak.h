// Positive-displacement dispenser. Mechanical units are cm, seconds and mL.
// Pure numeric code shared by the runtime and the offline low-rate regression.
#pragma once
#include <cmath>

namespace QSoak
{
    inline constexpr double Step=1./120.;
    inline constexpr int PressTicks=26,BottomTicks=4,SpringTicks=32;
    inline constexpr double Tau=6.283185307179586;
    inline double Min(double A,double B){return A<B?A:B;}
    inline double Clamp01(double X){return X<0.?0.:X>1.?1.:X;}
    inline double Ramp(double X){X=Clamp01(X);return X*X*(3.-2.*X);}
    inline double Radius(double Ml){return std::cbrt(Ml*(1.5/Tau));}
    // 1 = tipped beyond the pickup tube, 2 = empty, 3 = blocked nozzle.
    struct Cylinder
    {
        double Initial=0.,Left=0.,Dose=0.,Bore=0.,Stroke=0.,Spent=0.,Back=1.;
        int Age=-1,Refusal=0;
        void Reset(){
            Left=Initial;Stroke=Spent=0.;Age=-1;Refusal=0;
        }
        bool Busy()const{return Age>=0;}
        int Obstacle(double Up,bool Block)const{
            return Left<1.e-8?2:Up<.61?1:Block?3:0;
        }
        bool Start(double Up,bool Block){
            if(Busy())return false;
            Refusal=Obstacle(Up,Block);
            if(Refusal)return false;
            Age=0;Back=1.;
            return true;
        }
        // No second dose on rebound. Releasing an obstructed or inverted
        // dispenser aborts just the unspent stroke, including while carried.
        double Next(double Up,bool Block){
            if(!Busy())return 0.;
            if(Age<PressTicks){
                const int Stop=Obstacle(Up,Block);
                if(Stop){
                    Refusal=Stop;
                    Back=Stroke;
                    Age=PressTicks+BottomTicks;
                }else{
                    const double Before=Stroke;
                    Stroke=Ramp(double(++Age)/PressTicks);
                    const double Out=Min(Left,(Stroke-Before)*Dose);
                    Left-=Out;Spent+=Out;
                    if(Left<1.e-8)Refusal=2;
                    return Out;
                }
            }
            if(++Age>PressTicks+BottomTicks){
                const int D=Age-PressTicks-BottomTicks;
                // Preloaded spring with an air damper. Never rebound past zero.
                Stroke=Back*(1.-Ramp(double(D)/SpringTicks));
                if(D>=SpringTicks || Stroke<=1.e-9){Age=-1;Stroke=0.;}
            }
            return 0.;
        }
        // Acceleration through the orifice is limited by viscous losses.
        // Empirically a laminar core necks down after ~1 cm of free flight.
        double ExitSpeed(double Ml)const{
            const double Area=.5*Tau*Bore*Bore;
            const double Mean=Dose/(Step*PressTicks*Area);
            // The short outlet smooths the initial acceleration. Faster
            // parcels must not run through the ones ahead in a steady jet.
            return Min(154.,.735*Mean+.316*Ml/(Step*Area));
        }
    };
    struct Foam
    {
        double Ml=0.,Bubbles=0.,Dryness=0.;
        double Take(double Demand){
            const double Got=Demand>0.?Min(Ml,Demand):0.;
            Ml-=Got;
            if(Ml<1.e-10)Bubbles=Dryness=0.;
            return Got;
        }
        double Store(double Volume,double Max){
            const double Retained=Min(Volume,Max>Ml?Max-Ml:0.);
            if(Retained<=0.)return Volume;
            Ml+=Retained;Dryness*=1.-Retained/Ml;
            return Volume-Retained;
        }
        // The gel ledger is separate from the potable liquid solver. Only
        // actual water delivered to this surface can carry gel away.
        double Rinse(double Water,double Hold){
            if(Ml<=0. || Water<=0.)return 0.;
            const double W=Water/Hold;
            Bubbles=1.-(1.-Bubbles)*std::exp(-4.*W);
            Dryness*=std::exp(-W*2.);
            const double Washed=Ml*(1.-std::exp(-W));
            return Take(Ml-Washed<.00005?Ml:Washed);
        }
        void Rest(double Dt,double Wet,double Strain){
            if(Ml<=0.)return;
            Bubbles=1.-(1.-Bubbles)*std::exp(-Dt*Strain*Wet*7.);
            Bubbles*=std::exp(-Dt*.098);
            Dryness=Clamp01(Dryness+Dt*((1.-Wet)*.005-Wet*.07));
        }
        double Shade()const{
            return Clamp01(Ml*.85)*(.46+.54*Bubbles)*(1.-.33*Dryness);
        }
    };
    inline double Loft(double Wet,double Compression){
        return 1.+.062*Wet-(.44+.10*Wet)*Compression;
    }
}
