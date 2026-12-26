#pragma once
#include "QilanClearance.h"

// Axis-aligned hardware in centimetres, centred on the shaft X axis.
// Sourced from Studio/hoist.py, leaf(), landing() and car(). Use the eased
// fraction once, for the render parts, fitted bodies, and walking aperture.
namespace QLiftGuard
{
    constexpr double Axis=2017.5;
    constexpr double Radius=17.2;
    constexpr double HalfZ=116.535;
    constexpr double CenterZ=116.665;
    struct Rail
    {
        double X,Y,HalfX,HalfY,Travel;
    };
    inline constexpr Rail FastCab{10.885,499.792,10.915,1.768,42.4};
    inline constexpr Rail SlowCab{31.28,503.4675,11.33,1.7225,21.2};
    // One hall leaf per side. Its folded return and centre seal are
    // included in the swept envelope; no phantom second blocker.
    inline constexpr Rail LandingLeaf{20.82,513.73,20.82,1.59,41.6};
    inline constexpr double Opening(double U)
    {
        // The slow return becomes the leading edge at 94.25% travel.
        const double Fast=FastCab.X-FastCab.HalfX+FastCab.Travel*U;
        const double Slow=SlowCab.X-SlowCab.HalfX+SlowCab.Travel*U;
        const double Hall=LandingLeaf.X-LandingLeaf.HalfX+LandingLeaf.Travel*U;
        const double Car=Fast<Slow?Fast:Slow;
        const double Blade=Car<Hall?Car:Hall;
        return (Blade<40.95?Blade:40.95)-.05-Radius;
    }
    inline bool Stops(double X,double Y,double Inside,double First,double Last)
    {
        const double DX=X>=Inside?0.:Inside-X;
        const double DY=Y<First?First-Y:Y>Last?Y-Last:0.;
        return DX*DX+DY*DY<(Radius+.05)*(Radius+.05);
    }
    inline bool Fits(double X,double Y)
    {
        // The waist-height handrail is 18.4 mm thick on each side of its
        // axis. Leave the existing 17.2 cm body radius around the returns,
        // control keys, satin door pocket and lower fluted side liners.
        return X<=40.1 && Y>=366.6 && !Stops(X,Y,55.55,450.95,473.25)
            && !Stops(X,Y,41.05,488.9,497.9);
    }
    inline QClear::OBB Beam(double Z)
    {
        // Cover the gap between liner and landing as well as all three
        // racing planes. Leave parked objects behind the jambs untouched.
        return {{Axis,508.70,Z+116.0},{41.12,11.06,115.98}};
    }
    inline bool BreaksBeam(const QClear::OBB& Gate,const QClear::OBB& Item)
    {
        const auto D=Item.c-Gate.c;
        // Avoid fifteen-axis tests everywhere else in the house.
        if(D.sq()>2.*(Gate.half.sq()+Item.half.sq())+1.)return false;
        return QClear::clearance(Gate,Item)<=.018;
    }
    inline bool ReachesThrough(const QClear::OBB& Gate,QClear::V Eye,QClear::V Grip)
    {
        QClear::Hit Hit;
        QClear::sweep(QClear::OBB{Eye,{.12,.12,.12}},Grip-Eye,Gate,.05,Hit);
        return Hit.blocked;
    }
}
