#pragma once
#include "QilanVapour.h"

// Motion of small, non-luminous condensation particles after they leave
// the spout. Their apparent size and airspeed use real seconds, not the
// demonstration thermal clock. Particles detach into the room frame.
namespace QMist
{
constexpr int Limit=52;
struct FPoint
{
    double X=0.,Y=0.,Z=0.;
    FPoint operator+(FPoint V)const{return {X+V.X,Y+V.Y,Z+V.Z};}
    FPoint operator-(FPoint V)const{return {X-V.X,Y-V.Y,Z-V.Z};}
    FPoint operator*(double T)const{return {X*T,Y*T,Z*T};}
    double Norm2()const{return X*X+Y*Y+Z*Z;}
};
struct FSource
{
    FPoint P,Out,Air,Intake;
    double Strength=0.,Width=0.,Extractor=0.,Humidity=.47,Range=0.;
    QBoil::EVent Vent=QBoil::EVent::Pan;
    bool Enable=false;
};
struct FDrop
{
    FPoint P,V;
    double Age=2.,Life=1.,Seed=0.,Opacity=0.,Scale=0.,Aspect=1.,Density=0.,Size=0.;
    bool Live()const{return Age<Life;}
};
struct FCloud
{
    FDrop Drop[Limit];
    FPoint Last;
    int Wheel=0,Emitted=0,Count=0;
    double Budget=0.,Clock=0.;
    bool Valid=false;
    static double Rand(double I)
    {
        const double T=std::sin(I*12.7193+.885)*6597.481;
        return T-std::floor(T);
    }
    void Spawn(const FSource& S,int PanIndex)
    {
        const double J=double(++Emitted)+91.*PanIndex;
        auto& D=Drop[Wheel];
        Wheel=(Wheel+1)%Limit;
        const bool Quill=S.Vent==QBoil::EVent::Spout;
        const double R=Rand(J+1.21),Theta=6.283185307*Rand(J+3.163);
        const FPoint Radial={std::cos(Theta),std::sin(Theta),0.};
        const double Tr=QBoil::Bound(S.Strength,0.,1.);
        const double Humid=QBoil::Bound(S.Humidity,.2,.9);
        D.Age=0.;D.Seed=Rand(J*1.433);
        D.P=S.P+Radial*(std::sqrt(R)*S.Width*(Quill?.34:.90));
        D.V=S.Out*(Quill?12.4+Tr*9.1:3.2)+Radial*(Quill?.71:1.8)+FPoint{0.,0.,4.7+Tr*9.18};
        D.Life=(.83+.41*D.Seed+.211*Humid)*(1.-.14*S.Extractor);
        D.Density=(.42+.53*Tr)*std::sqrt(Tr)*(.713+.266*Rand(J+1.77));
        D.Size=(Quill?1.013:1.85)+(1.017+Tr*.98)*R;
        D.Aspect=(Quill?1.35:1.12)+.18*D.Seed;
        D.Opacity=0.;
        D.Scale=0.;
    }
    void Step(const FSource& S,double Dt,int PanIndex)
    {
        const double Delta=QBoil::Bound(Dt,0.,.2);
        if(!S.Enable || S.Strength<=.001 || S.Range>=590. || Dt>.5 || (Valid && (S.P-Last).Norm2()>55.*55.))
        {
            if(Valid || Count>0)*this=FCloud{};
            return;
        }
        Valid=true;
        Last=S.P;
        Clock+=Delta;
        const double Thrust=QBoil::Bound(S.Extractor,0.,1.);
        const double Near=1.-QBoil::Smooth((S.Range-367.)/222.);
        const double Strength=QBoil::Bound(S.Strength,0.,1.);
        const double Frequency=S.Vent==QBoil::EVent::Pan?30.6:33.8;
        Budget+=Delta*Frequency*(.35+.65*std::sqrt(Strength));
        while(Budget>=1.){Budget-=1.;Spawn(S,PanIndex);}
        Count=0;
        for(auto& D:Drop)
        {
            if(!D.Live())continue;
            D.Age+=Delta;
            if(!D.Live())continue;
            const double A=D.Age/D.Life;
            const double Twist=Clock*3.73+D.Seed*24.+A*2.24;
            const FPoint Drift={std::cos(Twist)*2.75,std::sin(Twist*1.013)*2.34,0.};
            const FPoint Airborne=S.Air+Drift+FPoint{0.,0.,14.4+D.Density*10.37};
            const FPoint Towards=S.Intake-D.P;
            const FPoint Flush=Towards*(Thrust*17.4/std::sqrt(Towards.Norm2()+144.));
            const FPoint Goal=Airborne+Flush;
            D.V=D.V+(Goal-D.V)*(1.-std::exp(-Delta*(2.6+A*1.8)));
            D.P=D.P+D.V*Delta;
            D.Scale=D.Size*(.53+1.48*A)+(.49+1.55*D.Seed)*A;
            const double In=QBoil::Smooth((A-.025)/.169);
            const double Out=1.-QBoil::Smooth((A-.221)/.778);
            const double Catch=1.-Thrust*(1.-QBoil::Smooth((S.Intake.Z-D.P.Z)/15.));
            D.Opacity=QBoil::Bound(D.Density*In*Out*Near*Catch,0.,1.);
            ++Count;
        }
    }
};
} // namespace QMist
