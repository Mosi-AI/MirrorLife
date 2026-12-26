#pragma once
#include <algorithm>
#include <cmath>

// Centimetres. The output is a goal for the normal swept physics handle,
// never an actor transform. A fresh grab clears the tines before righting.
// Return assistance is enabled only near an open, empty station.
namespace QRack
{
    enum class Mode : unsigned char { Fresh,Hand,Lift,Right,Depart,Approach,Turn,Lower,Seat };
    enum class Goal : unsigned char { Free,Raise,TurnUp,Travel,TurnDown,Settle };
    struct Input
    {
        bool Open=false,Busy=false,Pour=false;
        double Ml=0.,AimRadius=0.,AimHeight=0.,Radius=0.,Height=0.,Clear=0.;
        double Upright=0.,Stowed=0.;
    };
    // The lifted vessel is held nearer to the eye. Permit a deliberate
    // return by aiming at the opening again without re-dialling that distance.
    // Only the aim point changes. The hand still has to approach physically.
    inline double Project(double Reach,double Down,double Overhead)
    {
        if(Down<.38 || Overhead<20.)return 0.;
        const double Station=Overhead/Down;
        if(Station>180. || Reach>Station+10.5 || Reach<Station-49.)return 0.;
        return Station;
    }
    struct Guide
    {
        Mode Stage=Mode::Fresh;
        double Age=0.;
        void To(Mode Next){Stage=Next;Age=0.;}
        Goal Step(const Input& I,double Dt)
        {
            using S=Mode;using G=Goal;
            if(!I.Open){To(S::Hand);return G::Free;}
            if(std::isfinite(Dt) && Dt>0.)Age+=(std::min)(Dt,.1);
            if(Age>4. && Stage!=S::Seat && Stage!=S::Depart && Stage!=S::Hand)
            {
                To(S::Depart);return G::Free;
            }
            const bool Nearby=I.Radius<2.85 && I.Height>-.65 && I.Height<4.7;
            const bool Away=I.AimRadius>13. || I.AimHeight>19. || I.AimHeight< -17.;
            const bool Reject=I.Pour || I.Busy || I.Ml>.015;
            if(Stage==S::Fresh)To(Nearby && !I.Busy?S::Lift:S::Hand);
            if(Stage==S::Depart)
            {
                if(Away)To(S::Hand);
                return G::Free;
            }
            if(Stage==S::Hand)
            {
                if(Reject || I.AimRadius>5.85 || I.AimHeight< -8. || I.AimHeight>10.5 ||
                   I.Radius>30.5 || I.Height>60.)return G::Free;
                To(S::Approach);
            }
            if(Stage==S::Approach || Stage==S::Turn || Stage==S::Lower || Stage==S::Seat)
            {
                if(Away || Reject)
                {
                    if(I.Height<I.Clear-2. && I.Radius<4.8)To(S::Lift);
                    else{To(S::Depart);return G::Free;}
                }
            }
            if(Stage==S::Lift)
            {
                if(I.Height<I.Clear-.65 || I.Radius>1.)return G::Raise;
                To(S::Right);
            }
            if(Stage==S::Right)
            {
                if(I.Upright<1.45)To(S::Depart);
                return G::TurnUp;
            }
            if(Stage==S::Approach)
            {
                if(I.Height<I.Clear-.65 || I.Radius>.75)return G::Travel;
                To(S::Turn);
            }
            if(Stage==S::Turn)
            {
                if(I.Stowed>1.1 || I.Radius>.125 || I.Height<I.Clear-.75)return G::TurnDown;
                To(S::Lower);
            }
            if(Stage==S::Lower && I.Height<.38 && I.Radius<.15 && I.Stowed<1.4)To(S::Seat);
            return G::Settle;
        }
    };

    inline bool Inside(double X,double Y,double Z,double HX,double HY,double HZ,double Height)
    {
        // Position measured from the shell's floor datum, not its face pivot.
        return std::abs(X)+HX<=26.42 && Y-HY>=-22.22 && Y+HY<=25.63 &&
               Z-HZ>3.76 && Z+HZ<=Height-2.56;
    }
}
