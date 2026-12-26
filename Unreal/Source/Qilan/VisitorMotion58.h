#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// Local ground-plane navigation, centimetres. Input distance comes from the
// measured Go2 clip. Turning and stopping therefore do not speed up the feet.
namespace QVisit58
{
    struct Meadow
    {
        double X=1986.,Y=2033.,Yaw=0.,GoalX=2240.,GoalY=2420.;
        double Pace=1.,Rest=0.,NextStop=8.;
        std::uint32_t Seed=1,Choices=0;
        bool Braking=false;
        double Sample(){
            Seed^=Seed<<13; Seed^=Seed>>17; Seed^=Seed<<5;
            return double(Seed)/4294967296.;
        }
        void Next(){
            // All target points lie inside the open grass inset. Leave room
            // on either end for the turning circle and the front toes.
            for(int I=0;I<12;++I){
                GoalX=1735.+Sample()*505.;GoalY=2155.+Sample()*840.;
                if(std::hypot(GoalX-X,GoalY-Y)>365.)break;
            }
            Pace=.72+.43*Sample();++Choices;
        }
        double Interval(double Dt){
            if(Rest>0.){Rest=(std::max)(0.,Rest-Dt);return 0.;}
            NextStop-=Dt;
            Braking=NextStop<=0.;
            return Dt*Pace;
        }
        void Stand(){
            Rest=1.2+2.8*Sample();NextStop=6.+12.*Sample();Braking=false;
        }
        void Step(double Ds,double PersonX,double PersonY){
            if(!(Ds>0.))return;
            if(!Choices || std::hypot(GoalX-X,GoalY-Y)<115.)Next();
            double U=std::cos(Yaw),V=std::sin(Yaw);
            // Begin curving in from a boundary rather than clamping a moving
            // foot to it. A visitor walking into range changes the next arc.
            const bool Rim=(X<1732. && U<0.) || (X>2240. && U>0.) ||
                           (Y<2151. && V<0.) || (Y>3009. && V>0.);
            const double DX=PersonX-X,DY=PersonY-Y,Along=DX*U+DY*V,Side=DY*U-DX*V;
            const bool Yield=Along>=0. && Along<150. && std::abs(Side)<74.;
            double Aim=std::atan2(GoalY-Y,GoalX-X);
            if(Rim)Aim=std::atan2(2580.-Y,1986.-X);
            if(Yield){
                Aim=Yaw+(Side>0.?-1.45:1.45);
                if(Along<68.)Ds*=.35;
            }
            const double Rate=(Yield?.023:Rim?.017:.0105)*Ds;
            const double Turn=std::clamp(std::remainder(Aim-Yaw,6.283185307179586),-Rate,Rate);
            Yaw=std::remainder(Yaw+Turn,6.283185307179586);
            X=std::clamp(X+std::cos(Yaw-.5*Turn)*Ds,1614.,2358.);
            Y=std::clamp(Y+std::sin(Yaw-.5*Turn)*Ds,2033.,3127.);
        }
    };
}
