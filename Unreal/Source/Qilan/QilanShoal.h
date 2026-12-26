#pragma once
// Shared by the garden and the standalone trajectory test. Metres, seconds.
// Each fish receives only external disturbances, never its own tail wake.
#include <cmath>
namespace QShoal
{
constexpr int Count=7;
constexpr int Capacity=240;
struct Point{double X=0.,Y=0.,Z=0.;};
struct Track{double Rx,Ry,Speed,Angle,Seed,Z;};
struct Pose
{
    Point P;
    double Heading=0.,Pitch=0.,Bank=0.,Beat=0.,Speed=0.,Effort=0.,Response=0.;
};
inline double Limit(double X,double Lo,double Hi){return X<Lo?Lo:X>Hi?Hi:X;}
struct Response
{
    double Age=0.,Gain=0.,Side=0.,Run=0.;
    // Smooth acceleration, an asymmetric power stroke and a longer glide.
    // Evaluate the curve at event time so a stalled frame cannot add energy.
    static double Stroke(double T,double On,double Off)
    {
        const double A=1.-std::exp(-T/On);
        return A*A*std::exp(-T/Off);
    }
};
struct Fish
{
    Response Pulse[Capacity]{};
    Pose Body{};
    bool Exists=false;
    int Next=0;
    double Recovery=0.;
    bool Receive(Point Hit,double Power)
    {
        if(!Exists || Recovery>0.)return false;
        const auto& S=Body;
        const double X=S.P.X-Hit.X,Y=S.P.Y-Hit.Y;
        const double D=std::hypot(X,Y);
        const double Radius=1.61+1.05*Power;
        if(D>=Radius)return false;
        const double U=1.-D/Radius;
        const double Depth=Limit(1.-(-.35-S.P.Z)*1.33,.55,1.);
        double Gain=Power*U*U*(3.-2.*U)*Depth;
        if(Gain<.015)return false;
        // A fish can initiate one strongest stroke at a time. A rush of
        // repeated nearby impacts prolongs the dive without stacking kicks.
        double Recent=0.;
        for(const auto& R:Pulse)if(R.Gain>0. && R.Age<1.4)
            Recent+=R.Gain*Limit(1.-R.Age/1.4,0.,1.);
        Gain/=1.+2.36*Recent;
        const double RX=S.P.X-33.187,RY=S.P.Y-29.282;
        const double Facing=(X*std::cos(S.Heading)+Y*std::sin(S.Heading))/(D+.054);
        double Across=(X*RX+Y*RY)/((D+.06)*std::hypot(RX,RY));
        if(std::abs(Across)<.11)Across=RX>0.?-.22:.22;
        Pulse[Next]={-.045-D/2.58,Gain,std::tanh(3.1*Across),.69+.35*Facing};
        Next=(Next+1)%Capacity;
        // 140 ms refractory period, so even a continuous stream of requests
        // cannot displace a live response from the fixed history.
        Recovery=.14;
        return true;
    }
    void Age(double Dt)
    {
        Recovery=Limit(Recovery-Dt,0.,.14);
        for(auto& R:Pulse)if(R.Gain>0.)
        {
            R.Age+=Dt;
            if(R.Age>32.)R.Gain=0.;
        }
    }
    Pose Sample(const Track& Route,double T,double Rate,double Winter,double Delta)const
    {
        double Slide=0.,Ahead=0.,Sink=0.,Alert=0.;
        for(const auto& R:Pulse)if(R.Gain>0. && R.Age+Delta>0.)
        {
            const double S=R.Age+Delta;
            Slide+=R.Side*R.Gain*Response::Stroke(S,.187,1.28);
            Ahead+=R.Run*R.Gain*Response::Stroke(S,.25,3.6);
            Sink+=R.Gain*Response::Stroke(S,.22,1.8);
            Alert+=R.Gain*Response::Stroke(S,.134,.81);
        }
        Pose P;
        P.Response=std::tanh(Alert*2.05);
        const double Bend=.092*std::tanh(2.14*Slide);
        const double Dive=.124*std::tanh(2.32*Sink);
        const double Surge=.303*std::tanh(1.78*Ahead)*(.6+.4*Rate);
        const double Seed=Route.Seed,Time=T+Delta*Rate;
        const double Theta=Route.Angle+Time*Route.Speed+.057*std::sin(.47*Time+Seed)+.018*std::sin(Time*1.11+Seed*2.3)
                +std::copysign(Surge/Route.Rx,Route.Speed);
        const double R=.0804*std::sin(Seed+2.*Theta+.34*Time)+Bend;
        P.P={33.187+(Route.Rx+R)*std::cos(Theta),29.282+(Route.Ry+R)*std::sin(Theta),
            Route.Z+.0147*std::sin(Time*.68+Seed)+.0132*std::cos(Time*.31+Seed*3.13)-.14*Winter-Dive};
        P.Beat=Time*(5.45+.49*std::sin(Seed))+Seed+.53*std::sin(Time*1.126+Seed)+
            (1.7+.9*Rate)*std::tanh(3.2*Ahead);
        P.Bank=-.0576*std::sin(Time*.83+Seed)-Bend*.86;
        return P;
    }
    Pose Move(const Track& Route,double T,double Rate,double Winter,double Dt)
    {
        const auto A=Sample(Route,T,Rate,Winter,-.008).P;
        const auto B=Sample(Route,T,Rate,Winter,.008).P;
        const auto Before=Body;
        Body=Sample(Route,T,Rate,Winter,0.);
        const double Course=std::atan2(B.Y-A.Y,B.X-A.X);
        const double Radial=std::atan2((Body.P.Y-29.282)/Route.Ry,(Body.P.X-33.187)/Route.Rx);
        const double Forward=std::atan2(Route.Speed*Route.Ry*std::cos(Radial),-Route.Speed*Route.Rx*std::sin(Radial));
        constexpr double Circle=6.283185307179586;
        const double Goal=Forward+Limit(std::remainder(Course-Forward,Circle),-.49,.49)+
            (.0199+Body.Response*.029)*std::sin(Body.Beat);
        // The head leads a bending fish instead of snapping to a new tangent.
        const double Turn=std::remainder(Goal-Before.Heading,Circle)*(1.-std::exp(-Dt*13.4));
        Body.Heading=Exists?std::remainder(Before.Heading+Limit(Turn,-3.8*Dt,3.8*Dt),Circle):Goal;
        const double Dist=std::hypot(B.Y-A.Y,B.X-A.X);
        Body.Speed=Dist/.016;
        const double Pitch=Limit(std::atan2(B.Z-A.Z,Dist+.00084),-.201,.101);
        Body.Pitch=Exists?Before.Pitch+(Pitch-Before.Pitch)*(1.-std::exp(-Dt*10.6)):Pitch;
        Body.Effort=Limit((.28-(-.205-Body.P.Z))/.16,0.,1.);
        Body.Effort*=Body.Effort*Limit(Body.Speed/.25,.15,1.32)*(.753*(1.-Winter));
        Exists=true;
        return Body;
    }
};
struct Pond
{
    Fish School[Count]{};
    double Winter=0.,Rate=1.,Time=0.,Interval=0.;
    bool Started=false;
    int Events=0,Responders=0;
    void Begin(double Dt,int Season)
    {
        Dt=Limit(Dt,0.,.5);Interval=Dt;
        const double Target=Season==3?1.:0.;
        const double TargetRate=Season==3?.38:Season==2?.87:Season==1?1.:.86;
        if(!Started){Winter=Target;Rate=TargetRate;Started=true;}
        Winter+=(Target-Winter)*(1.-std::exp(-Dt/1.55));
        const double OldRate=Rate;
        Rate+=(TargetRate-Rate)*(1.-std::exp(-Dt/1.17));
        Time+=Dt*TargetRate+(OldRate-Rate)*1.17;
        for(auto& F:School)F.Age(Dt);
    }
    Pose Step(int Index,const Track& Spec)
    {
        return School[Index].Move(Spec,Time,Rate,Winter,Interval);
    }
    void Touch(double X,double Y,double Power)
    {
        if(!std::isfinite(X)||!std::isfinite(Y)||!std::isfinite(Power))return;
        ++Events;Responders=0;
        for(auto& F:School)if(F.Receive({X,Y,-.205},Limit(Power,.05,1.25)))++Responders;
    }
    double Peak()const
    {
        double M=0.;
        for(const auto& F:School)if(F.Body.Response>M)M=F.Body.Response;
        return M;
    }
    void ClearRipples()
    {
        Responders=0;
        // Keep the fish in motion on reset. Existing turns coast to rest.
        for(auto& F:School)for(auto& R:F.Pulse)if(R.Age<0.)R.Gain=0.;
    }
};
}

