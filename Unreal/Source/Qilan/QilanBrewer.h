#pragma once
// Closed-loop kettle controller. The caller samples the home's water, vessel
// and range and applies edge-triggered requests after each step. This code
// never fills a vessel, sets a temperature or credits a successful pour.
#include "QilanMeniscus.h"

namespace QBrewer
{
inline double Ease(double T)
{
    T=QPour::Sat(T);
    return T*T*(3.-2.*T);
}

// Hold a small pressure head at the spout while the water level falls.
// Outlet() in the vessel solver remains the sole source of the actual flux.
inline double Angle(const QPour::Form& Pot,double Ml,double Forward,double Height)
{
    double Lo=0.,Hi=1.06;
    for(int I=0;I<16;++I)
    {
        const double Mid=(Lo+Hi)*.5,Nz=std::cos(Mid);
        if(Pot.Below(Nz,Height*Nz-Forward*std::sin(Mid)+.23)>Ml)Lo=Mid;
        else Hi=Mid;
    }
    return (Lo+Hi)*.5;
}

constexpr double Empty=.02,ToSink=7.25,ToCup=2.28,ToTap=.69;
// Root path in the kitchen aisle. The service counter extends to x=2926
// on the west side, so both feet turn the corner before stepping north.
struct Route
{
    double X=2947.5,Y=939.,Yaw=0.,Lift=0.,Reach=0.,Lower=0.;
};
inline Route Path(bool Serve,double T)
{
    Route P;
    P.Lift=Ease(T/.64);
    if(Serve)
    {
        P.Reach=Ease((T-.57)/1.38);
        P.X+=55.5*P.Reach;
        P.Y+=1.6*P.Reach;
        P.Lower=Ease((T-1.86)/.42);
        return P;
    }
    const double Side=Ease((T-.63)/1.62);
    const double Turn=Ease((T-2.25)/1.1);
    const double Walk=Ease((T-3.35)/2.04);
    P.Reach=Ease((T-5.39)/1.03);
    P.Lower=Ease((T-6.42)/.83);
    P.X+=-51.5*Side-8.*Turn+23.8*P.Reach;
    P.Y+=17.*Side+25.*Turn+105.*Walk;
    P.Yaw=90.*Turn;
    return P;
}
enum class Stage
{
    Idle,Reach,Fetch,Open,Insert,Fill,Runoff,Extract,Close,Return,Ignite,Heat,
    Lift,Serve,Pour,Upright,Replace,Release,Rest,Sip,Manual,Blocked
};
inline const char* Label(Stage S)
{
    switch(S)
    {
    case Stage::Idle:return "idle";
    case Stage::Reach:case Stage::Fetch:return "fetch";
    case Stage::Open:case Stage::Insert:case Stage::Fill:case Stage::Runoff:return "fill";
    case Stage::Extract:case Stage::Close:case Stage::Return:return "return";
    case Stage::Ignite:return "ignite";
    case Stage::Heat:return "heat";
    case Stage::Lift:case Stage::Serve:case Stage::Replace:case Stage::Release:return "serve";
    case Stage::Pour:case Stage::Upright:return "pour";
    case Stage::Rest:return "rest";
    case Stage::Sip:return "sip";
    case Stage::Manual:return "manual";
    case Stage::Blocked:return "blocked";
    }
    return "blocked";
}
struct Reading
{
    double Ml=0.,Capacity=0.,Cup=0.,CupCapacity=0.,Celsius=0.,Rate=12.;
    bool Present=false,Supply=false,Pressure=false,Valve=false;
    bool AtHob=false,On=false,Boiled=false,Shut=false,Open=false;
    bool PotBusy=false,CupBusy=false;
};
struct Request
{
    bool OpenLid=false,CloseLid=false,OpenTap=false,CloseTap=false,Light=false,Stop=false;
    double SipMl=0.;
};
struct Program
{
    Stage S=Stage::Idle;
    double Age=0.,Walk=0.,Slide=0.,Tilt=0.,Delay=0.,Still=0.,Before=0.,Goal=0.;
    double SipLeft=0.,CoolDown=0.,RestTime=0.;
    bool Tap=false,Fire=false,Abort=false,Fetched=false,Hot=false;
    int Cups=0;

    bool AtSink()const{return S>=Stage::Fetch && S<=Stage::Return;}
    bool AtCup()const{return S>=Stage::Serve && S<=Stage::Replace;}
    bool Carrying()const{return AtSink() || AtCup();}
    bool CanSip(const Reading& I)const
    {
        return S==Stage::Rest && Age>=.35 && I.Present && !I.CupBusy && I.Cup>Empty;
    }
    void To(Stage Next)
    {
        if(S==Next)return;
        S=Next;Age=0.;
    }
    bool Sip(const Reading& I)
    {
        if(!CanSip(I))return false;
        SipLeft=I.Cup<36.+Empty?I.Cup:36.;
        To(Stage::Sip);
        return true;
    }
    // A person changing the hob takes ownership of its current setting.
    void ManualRange(){Fire=false;Delay=12.;}
    void ReleaseTap(Request& Out)
    {
        if(Tap){Out.CloseTap=true;Tap=false;}
    }
    void ReleaseHob(Request& Out)
    {
        if(Fire){Out.Stop=true;Fire=false;}
    }
    void Cancel(Request& Out,bool Grabbed)
    {
        Abort=true;
        ReleaseTap(Out);ReleaseHob(Out);
        if(Grabbed)
        {
            Walk=Slide=Tilt=0.;
            Hot=Fetched=false;
            To(Stage::Manual);
            return;
        }
        // Retrace the part of the route already travelled. Never drop or
        // teleport the kettle if the water/power/viewer disappears mid-trip.
        if(S==Stage::Fetch)To(Stage::Return);
        else if(S==Stage::Open){Out.CloseLid=true;To(Stage::Close);}
        else if(S==Stage::Insert || S==Stage::Fill)To(Stage::Runoff);
        else if(S==Stage::Serve)To(Stage::Replace);
        else if(S==Stage::Pour)To(Stage::Upright);
        else if(!Carrying() && S!=Stage::Release)To(Stage::Blocked);
    }
    Request Advance(const Reading& I,double Seconds)
    {
        Request Out;
        const double Dt=QPour::Bound(Seconds,0.,.12);
        Age+=Dt;
        Delay=(std::max)(0.,Delay-Dt);
        CoolDown=(std::max)(0.,CoolDown-Dt);
        RestTime+=Dt;
        if(S==Stage::Rest || S==Stage::Sip)
        {
            if(I.CupBusy || !I.Present){To(Stage::Rest);return Out;}
            if(I.Cup<=Empty){To(Stage::Idle);return Out;}
            if(S==Stage::Sip)
            {
                Out.SipMl=(std::min)({I.Cup,SipLeft,Dt*42.});
                if(I.Cup-Out.SipMl<=Empty)Out.SipMl=I.Cup;
                SipLeft-=Out.SipMl;
                if(SipLeft<1.e-6 || I.Cup-Out.SipMl<=Empty)To(Stage::Rest);
            }
            return Out;
        }
        if(I.PotBusy)
        {
            Cancel(Out,true);Delay=(std::max)(Delay,2.);
            return Out;
        }
        const bool Fault=!I.Present || !I.Supply || Delay>0. || I.CupBusy ||
             (I.On && !Fire) || (I.Valve && !Tap) || (Tap && !I.Valve) ||
             (AtSink() && !I.Pressure) || (I.Cup>Empty && S<=Stage::Serve);
        if(S==Stage::Idle || S==Stage::Manual || S==Stage::Blocked)
        {
            if(I.Cup>Empty && !I.CupBusy){To(Stage::Rest);return Out;}
            if(Delay>0. || I.CupBusy || I.On || I.Valve){To(Stage::Manual);return Out;}
            if(!I.Present){To(Stage::Idle);Age=0.;return Out;}
            if(Fault || !I.AtHob || !I.Shut || CoolDown>0. || (!Fetched && !I.Pressure))
            {To(Stage::Blocked);return Out;}
            if(S!=Stage::Idle){To(Stage::Idle);return Out;}
            if(Age<1.3)return Out;
            Abort=false;
            Walk=Slide=Tilt=0.;
            // A nearly full vessel needs no topping up. Preserve water
            // already collected if a session ended during heating.
            if(I.Ml>=I.Capacity*.74)Fetched=true;
            if(Fetched && I.Ml<230.)Fetched=false;
            To(Fetched && Hot && I.Celsius>87.?Stage::Lift:Stage::Reach);
            return Out;
        }
        if(Fault && !Abort)Cancel(Out,false);
        switch(S)
        {
        case Stage::Reach:
            if(!I.AtHob || !I.Shut)Cancel(Out,false);
            else if(Age>=2.44)To(Fetched?Stage::Ignite:Stage::Fetch);
            break;
        case Stage::Fetch:
            Walk=(std::min)(ToSink,Walk+Dt);
            if(Walk>=ToSink){if(I.Shut)Out.OpenLid=true;To(Stage::Open);}
            break;
        case Stage::Open:
            if(I.Open)To(Stage::Insert);
            else if(Age>2.4){CoolDown=9.;Cancel(Out,false);}
            break;
        case Stage::Insert:
            Slide=(std::min)(ToTap,Slide+Dt);
            if(Slide>=ToTap && Age>ToTap+.12)
            {
                if(!I.Open || I.Valve || !I.Pressure){Cancel(Out,false);break;}
                Goal=(std::min)(I.Capacity*.75,(std::max)(615.,I.Ml+70.));
                Before=I.Ml;Still=0.;
                Tap=Out.OpenTap=true;To(Stage::Fill);
            }
            break;
        case Stage::Fill:
            Still+=Dt;
            if(I.Ml>Before+.5){Before=I.Ml;Still=0.;}
            if(I.Ml>=Goal)
            {
                Fetched=true;Hot=false;
                ReleaseTap(Out);To(Stage::Runoff);
            }
            else if(!I.Open || Still>1.6 || Age>24.){CoolDown=9.;Cancel(Out,false);}
            break;
        case Stage::Runoff:
            if(Age>=.49)To(Stage::Extract);
            break;
        case Stage::Extract:
            Slide=(std::max)(0.,Slide-Dt);
            if(Slide<=0.){Out.CloseLid=true;To(Stage::Close);}
            break;
        case Stage::Close:
            if(I.Shut)To(Stage::Return);
            else if(Age>2.4){Abort=true;To(Stage::Return);}
            break;
        case Stage::Return:
            Walk=(std::max)(0.,Walk-Dt);
            if(Walk<=0.)To(Abort?Stage::Release:Stage::Ignite);
            break;
        case Stage::Ignite:
            if(Age>=3.32)
            {
                if(!I.AtHob || I.On || I.Ml<230. || !I.Shut){Cancel(Out,false);break;}
                Fire=Out.Light=true;Hot=false;To(Stage::Heat);
            }
            break;
        case Stage::Heat:
            // The house also supports 1x thermal time. Give a cold, full pot
            // the same heating budget there while retaining a stall watchdog.
            if(!I.AtHob || !I.Shut || Age>(std::max)(90.,1050./QPour::Bound(I.Rate,1.,60.)))
            {CoolDown=5.;Cancel(Out,false);}
            else if(!I.On && I.Boiled && I.Celsius>=96.)
            {
                Fire=false;Hot=true;
                if(Age>=3.42)To(Stage::Lift);
            }
            else if(!I.On){CoolDown=5.;Cancel(Out,false);}
            break;
        case Stage::Lift:
            if(!I.AtHob || !I.Shut || I.Celsius<84.){Hot=false;Cancel(Out,false);}
            else if(Age>=2.44)To(Stage::Serve);
            break;
        case Stage::Serve:
            Walk=(std::min)(ToCup,Walk+Dt);
            if(Walk>=ToCup && Age>ToCup+.2)
            {
                Before=I.Ml;Goal=(std::min)(97.,.625*I.CupCapacity);
                To(Stage::Pour);
            }
            break;
        case Stage::Pour:
            Tilt=(std::min)(1.,Tilt+Dt/.98);
            if(Before-I.Ml>=Goal || I.Cup>=Goal || I.Ml<=100. || Age>5.5)To(Stage::Upright);
            break;
        case Stage::Upright:
            Tilt=(std::max)(0.,Tilt-Dt/.84);
            if(Tilt<=0. && Age>=.36)To(Stage::Replace);
            break;
        case Stage::Replace:
            Walk=(std::max)(0.,Walk-Dt);
            if(Walk<=0.)
            {
                if(!Abort && I.Cup>10.)++Cups;
                if(I.Cup<=Empty)CoolDown=12.;
                Hot=Fetched=false;
                To(Stage::Release);
            }
            break;
        case Stage::Release:
            if(Age>=1.98)To(I.Cup>Empty?Stage::Rest:Stage::Idle);
            break;
        default:break;
        }
        return Out;
    }
    // Source contact times (seconds) of the 60 Hz 46-link kettle capture.
    double SampleTime()const
    {
        switch(S)
        {
        case Stage::Reach:case Stage::Lift:return 4.1*QPour::Sat(Age/2.44);
        case Stage::Ignite:return (284.+352.*QPour::Sat(Age/3.32))/60.;
        case Stage::Heat:
            if(Age<3.42)return (665.+355.*Age/3.42)/60.;
            break;
        case Stage::Release:return (284.+206.*QPour::Sat(Age/1.98))/60.;
        default:if(Carrying())return 4.1;
        }
        // Reverse the quiet end of the shot for a breathing idle. Never
        // replay a knob press or reach until its condition becomes true.
        return 17.-2.84*Ease(.5-.5*std::cos(RestTime*1.07));
    }
};
}
