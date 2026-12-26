// Standalone treadmill dynamics. SI units except controls marked in km/h.
// This training model never talks to a physical machine.
#pragma once
#include <cmath>
#include <algorithm>

namespace QPace
{
    constexpr double Pi=3.14159265358979323846,Tau=2.*Pi;
    constexpr double CentreX=24.097,CentreY=4.833,Slab=-7.030;
    constexpr double DrumY=-.693,Run=1.611,Hub=.132,Radius=.0482,End=DrumY+Run;
    constexpr double Loop=2.*Run+Tau*Radius,Pitch=Loop/205.;
    constexpr int Cleats=205,Links=27;
    constexpr double ConsoleY=-.506,ConsoleZ=1.148,Incline=27.*Pi/180.;
    constexpr double RampUp=.435,RampDown=.71,RampStop=1.12,RampCut=2.32,PowerLoss=1.64;
    constexpr double ConsoleX[]={-.222,-.147,-.081,0.,.081,.147};
    enum Touch { Mains=1040,Start,Stop,Tether,Lower,Raise,Walk,RunFast,Board,
                 Pause,Off,Reset,Leave,Limit };
    enum State { Idle,Starting,Running,Pausing,Paused,Finishing,Done,Tripped,Dark };
    enum Block { Good,Far,Occupied,Hands,Feed,Switch,Clip,Brake,Loose,Aisle,BoardFirst,InUse,Watch };
    inline double sat(double x){return std::max(0.,std::min(1.,x));}
    inline double smooth(double x){x=sat(x);return x*x*(3.-2.*x);}
    inline double positive(double x,double length){return x-length*std::floor(x/length);}
    struct Span {double y,z,roll;};
    inline Span belt(double p)
    {
        const double a=positive(p,Loop);
        if(a<Run)return {DrumY+a,Hub+Radius,0.};
        if(a<Loop*.5)
        {
            const double b=(a-Run)/Radius;
            return {End+Radius*std::sin(b),Hub+Radius*std::cos(b),-b};
        }
        if(a<Loop*.5+Run)return {End-(a-Loop*.5),Hub-Radius,-Pi};
        const double b=(a-Loop*.5-Run)/Radius;
        return {DrumY-Radius*std::sin(b),Hub-Radius*std::cos(b),-Pi-b};
    }
    struct Drive
    {
        bool branch=true,rocker=true,pin=true,rider=false,held=false,blocked=false;
        bool leaving=false;
        int state=Idle,why=Good;
        int preset=25; // Tenths of km/h. 2.5 km/h on first walk-up.
        double v=0.,travel=0.,distance=0.,clock=0.,remain=0.,cadence=0.,steps=0.,work=0.;
        double cord=0.,depress[6]={};
        bool powered()const{return branch && rocker;}
        bool moving()const{return v>1.e-9;}
        bool driving()const{return state==Starting || state==Running;}
        bool easing()const{return state==Pausing || state==Finishing || (moving() && !driving());}
        bool active()const{return moving() || driving();}
        bool controlMotion()const
        {
            if(cord!=(pin?0.:1.))return true;
            for(double t:depress)if(t>0.)return true;
            return false;
        }
        bool changing()const{return active() || controlMotion();}
        double target()const{return driving()?preset/36.:0.;}
        int standby()const{return !powered()?Dark:!pin?Tripped:distance>0.?Paused:Idle;}
        bool deny(int reason){why=reason;return false;}
        void cut(int reason)
        {
            remain=0.;
            state=powered()?Tripped:Dark;
            why=reason;
        }
        void supply(bool on)
        {
            if(branch==on)return;
            branch=on;
            if(!on)cut(Feed);
            else if(!moving()){state=standby();why=Good;}
        }
        void sense(bool cargo,bool inHand)
        {
            held=inHand;blocked=cargo;
            if((cargo || inHand || !rider) && driving())cut(cargo?Loose:inHand?Hands:BoardFirst);
        }
        void occupy(bool on)
        {
            if(!on && active())cut(Watch);
            leaving=false;
            rider=on;
        }
        void clear()
        {
            clock=distance=steps=work=remain=0.;
            preset=25;
            state=Idle;
        }
        int inhibit()const
        {
            if(!branch)return Feed;
            if(!rocker)return Switch;
            if(!pin || cord>0.)return Clip;
            if(!rider)return BoardFirst;
            if(held)return Hands;
            if(blocked)return Loose;
            if(easing() || leaving)return Brake;
            return Good;
        }
        bool command(int key)
        {
            why=Good;
            if(key>=Mains && key<=Raise)depress[key-Mains]=.225;
            if(key==Tether)
            {
                // Pulling the key is mechanical, independent of all supplies.
                if(!pin && moving())return deny(Brake);
                pin=!pin;
                if(!pin)cut(Clip);
                else state=standby();
                return true;
            }
            if(key==Mains || key==Off)
            {
                rocker=key==Mains && !rocker;
                if(!rocker)cut(Switch);
                else if(!moving())state=standby();
                return true;
            }
            if(key==Stop || key==Leave)
            {
                if(key==Leave)leaving=true;
                remain=0.;
                if(state==Tripped || state==Dark)return true;
                if(moving()){state=Finishing;return true;}
                if(key==Stop && state==Done && pin){clear();return true;}
                state=distance>0.?Done:Idle;
                return true;
            }
            if(key==Pause || (key==Start && driving()))
            {
                remain=0.;
                if(driving())state=moving()?Pausing:Paused;
                return true;
            }
            const int reason=inhibit();
            if(reason)return deny(reason);
            if(key==Reset)
            {
                if(active())return deny(Brake);
                clear();return true;
            }
            if(key==Start)
            {
                if(state==Done)distance=clock=steps=work=0.;
                state=Starting;
                remain=3.;
                return true;
            }
            if(key==Lower || key==Raise || key==Walk || key==RunFast)
            {
                if(key==Walk || key==RunFast)preset=key==Walk?40:75;
                else preset=std::max(10,std::min(120,preset+(key==Raise?5:-5)));
                return true;
            }
            return deny(Far);
        }
        // Approximate simulation only: console, motor/friction at actual
        // speed and accelerating load. Explicit power loss removes load.
        double power(double speed,double accel)const
        {
            if(!powered())return 0.;
            return 5.4+(speed>0.?38.+131.*speed+19.*speed*speed+
                              81.*speed*std::max(0.,accel):0.);
        }
        double watts()const
        {
            if(state==Tripped || state==Dark)return powered()?5.4:0.;
            return power(v,target()>v+1.e-6?RampUp:0.);
        }
        double decel()const
        {
            if(state==Dark)return PowerLoss;
            if(state==Tripped)return RampCut;
            if(state==Finishing)return RampStop;
            return RampDown;
        }
        void tick(double dt)
        {
            if(!(dt>0.) || !std::isfinite(dt))return;
            for(double& t:depress)t=std::max(0.,t-dt);
            cord=sat(cord+(pin?-dt:dt)/.205);
            if(state==Starting)
            {
                const double h=std::min(remain,dt);
                remain-=h;dt-=h;
                if(remain>1.e-10)return;
                state=Running;remain=0.;
            }
            // Integrate acceleration to its exact end, then the remaining
            // constant-speed part. Never count wall time after coasting to zero.
            for(int n=0;n<2 && dt>1.e-10 && (moving() || state==Running);++n)
            {
                const double end=target();
                const double sign=end>v?RampUp:end<v?-decel():0.;
                const double interval=sign!=0.?(end-v)/sign:dt;
                const double h=std::min(interval,dt);
                const double next=h>=interval?end:v+sign*h;
                const double avg=(next+v)*.5;
                const double delta=avg*h;
                travel+=delta;
                if(rider)
                {
                    distance+=delta;clock+=h;
                    // Cadence in steps per second, approaching zero with speed.
                    constexpr double heel=1.21;
                    steps+=3.95*(std::abs(next-v)>1.e-8 ?
                        h-heel*std::log((next+heel)/(v+heel))/sign :
                        h*avg/(avg+heel));
                    if(powered() && (state==Tripped || state==Dark))work+=h*5.4/3600.;
                    else if(powered())work+=h*(43.4+131.*avg+19.*(v*v+v*next+next*next)/3.+
                                         81.*avg*std::max(0.,sign))/3600.;
                }
                v=next;dt-=h;
            }
            cadence=moving() && rider?3.95*v/(v+1.21):0.;
            if(!moving() && state!=Running && state!=Starting)
            {
                v=0.;
                if(state==Pausing)state=Paused;
                if(state==Finishing)state=distance>0.?Done:Idle;
                if(state==Dark && powered())state=standby();
            }
        }
    };
}
