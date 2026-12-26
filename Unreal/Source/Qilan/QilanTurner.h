#pragma once
// A command generator for the existing acceleration handle, never a pose
// setter. It advances only as fast as the rigid follows, including low FPS.
#include <algorithm>
#include <cmath>

namespace QTurner
{
constexpr double Pi=3.14159265358979323846;
inline double Smooth(double x)
{
    const double t=std::clamp(x,0.,1.);
    return t*t*(3.-2.*t);
}
struct Motion
{
    enum class Stage : unsigned char { Idle, Lift, Turn, Settle, Lower };
    Stage Phase=Stage::Idle;
    double Time=0.,Angle=0.,From=0.,Goal=0.,Lift=0.,Delay=0.;
    double ParkX=0.,ParkY=0.,ParkZ=0.,MaxHeight=0.,Base=0.;
    double ArmX=0.,ArmY=0.,ArmZ=0.,Gate=0.,Elapsed=0.;
    bool Park=false;
    bool Busy()const{return Phase!=Stage::Idle;}
    bool Blocked()const{return Busy() && Delay>.35;}
    void Grab(double x,double y,double z,double hx,double hz,double reach,
              double u,double v,double w,bool grill)
    {
        *this={};
        Park=grill;
        ArmX=u;ArmY=v;ArmZ=w;
        ParkX=x;ParkY=y;ParkZ=z+1.23;
        Gate=std::clamp(.0118*reach,.71,1.9);
        // Clearance is the diagonal swept by a roll around the long axis,
        // plus the weight-dependent hold sag and a gap above nearby rims.
        MaxHeight=std::sqrt(hx*hx+hz*hz)+1.69;
        Base=std::max(.6,MaxHeight-hz-.54);
    }
    void Start()
    {
        if(Busy())return;
        Phase=Stage::Lift;From=Angle;Goal=Angle<Pi*.5?Pi:0.;
        Delay=Time=0.;
    }
    void Next(Stage next)
    {
        Time=Delay=0.;
        Phase=next;
    }
    void Aim(double dt,double z,double lag,double& x,double& y,double& h)
    {
        dt=std::clamp(dt,0.,.25);
        Elapsed+=dt;
        const double d=(x-ArmX)*(x-ArmX)+(y-ArmY)*(y-ArmY)+(h-ArmZ)*(h-ArmZ);
        if(Park && d>Gate*Gate && Elapsed>.113)Park=false;
        if(Park){x=ParkX;y=ParkY;h=ParkZ;}
        const bool above=x>1465.5 && x<1538.6 && y>468.4 && y<520.2;
        const double floor=x<1502.?837.7:837.8;
        const double amount=above ? std::max(0.,floor+MaxHeight-h) : Base;
        const double wanted=h+amount;
        const bool clear=(z>=wanted-.71 && lag<.48);
        if(Phase==Stage::Lift)
        {
            Time+=dt;
            Lift=Smooth(Time/.19);
            if(Time>=.19)
            {
                if(clear)Next(Stage::Turn);
                else Delay+=dt;
            }
        }
        else if(Phase==Stage::Turn)
        {
            if(clear)
            {
                // Bound a single angular command even after a half-second
                // frame. There is no 180-degree interpolation singularity.
                Delay=0.;
                Time+=std::min(dt,.146);
                Angle=From+(Goal-From)*Smooth(Time/.91);
                if(Time>=.91){Angle=Goal;Next(Stage::Settle);}
            }
            else Delay+=dt;
        }
        else if(Phase==Stage::Settle)
        {
            // The grasp is off the true centre of mass. Leave room for
            // steady gravitational sag instead of demanding a level tray.
            if(lag<.201 && clear)
            {
                Time+=dt;
                if(Time>=.107)Next(Stage::Lower);
            }
            else Delay+=dt;
        }
        else if(Phase==Stage::Lower)
        {
            Time+=dt;Lift=1.-Smooth(Time/.224);
            if(Time>=.224){Lift=0.;Next(Stage::Idle);}
        }
        h+=amount*Lift;
    }
};
} // namespace QTurner
