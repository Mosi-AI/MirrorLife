#pragma once
#include <cmath>

// The drawing surface and the projection touch the same cylindrical glass.
// Lengths in centimetres in the pitched axes of the actual panel.
namespace QDrawing
{
    constexpr double Radius=250.,Width=92.928,Height=39.204;
    constexpr double Start=201./1014.,End=818./1014.;
    enum Key { Time=850, Play=851, Month=852, Preview=853,
               Colour=854, Brighter=855, Dimmer=856, Perspective=857,
               Speed=858, Empty=859 };
    inline double Unit(double x){return x<0.?0.:x>1.?1.:x;}
    inline bool Panel(double X,double Y,double Z,double A,double B,double C,
                      double& Distance,double& U,double& V)
    {
        // A seated visitor is inside the cylinder, looking toward -Y.
        // Reject the back of the monitor, tangents and the opposite surface.
        const double yy=Y-Radius;
        const double a=A*A+B*B,b=A*X+B*yy,c=X*X+yy*yy-Radius*Radius;
        const double d=b*b-a*c;
        if(d<1.e-9 || a<1.e-8 || c>=0.)return false;
        const double t=(std::sqrt(d)-b)/a;
        if(t<1. || t>Distance || t>205.)return false;
        const double y=yy+B*t,x=X+A*t;
        if(y>0.)return false;
        const double u=.5+Radius*std::atan2(x,-y)/Width;
        const double v=.5-(Z+C*t)/Height;
        if(u<0. || u>1. || v<0. || v>1.)return false;
        U=u;V=v;Distance=t;
        return true;
    }
    inline int Map(double u,double v)
    {
        if(v>.853 && v<.951 && u>Start-.016 && u<End+.008)return Time;
        if(v>.852 && v<.951 && u>End+.008 && u<.843)return Play;
        if(v>.852 && v<.951 && u>=.843 && u<.866)return Speed;
        if(u>.867 && u<.995 && v>.111 && v<.224)return Month;
        if(u>.12 && u<.867 && v>.094 && v<.851)return Preview;
        if(u>.017 && u<.119 && v>.744 && v<.953)return Perspective;
        return -1;
    }
    inline double Hour(double u){return 4.+18.*Unit((u-Start)/(End-Start));}
    inline double UV(double hour){return Start+(End-Start)*Unit((hour-4.)/18.);}
    // Pump temperature is an illustrative lumped thermal model. Board heat
    // and radiator airflow follow power, not a prerecorded RPM animation.
    struct Loop
    {
        double Coolant=29.,RPM=0.;
        void Step(double dt,bool powered,double speed,double ambient,bool live)
        {
            dt=dt<0.?0.:dt>3.?3.:dt;
            const double k=.68+1.32*Unit(speed);
            double eq=ambient+(powered?(live?31.8:18.2):0.)/k;
            Coolant+=(eq-Coolant)*(1.-std::exp(-dt*k/58.));
            const double target=powered?1090.+19.*(Coolant-24.)+(live?228.:0.):0.;
            RPM+=(target-RPM)*(1.-std::exp(-dt*(powered?3.78:1.21)));
            if(RPM<.34)RPM=0.;
        }
    };
}

