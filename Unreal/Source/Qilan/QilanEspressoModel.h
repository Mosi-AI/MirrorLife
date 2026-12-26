#pragma once
// Physics-only countertop hydraulics. No engine types or wall-clock calls.
// v in cm/s, volumes in mL, dry dose in complete roasted beans.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace QCima
{
    constexpr int Start=860;
    enum EControl { Paddle=0,Power,Water,Drain,Hatch,Grind,Filter,Count };
    enum EPhase { Idle,Wet,Rise,Extract,Coast,Flush,Gun };
    enum EFault { Good,Blackout,Closed,Heating,Supply,NoCup,Limit,Empty,Spend,Full,Open,Busy,Obstruct,Removed,Finish,Manual,NoDose,Cancel };
    enum EBasket { Vacant=0,Dosed,Used };
    constexpr double BeanG=.16;
    constexpr int Portion=113,Stock=1356;
    constexpr double TrayCap=94.,Target=36.,Dribble=.202;
    constexpr double Height=8.455;  // underside of outlets down to top of grate
    constexpr double Warm=92.6;
    inline double Clamp(double X,double A=0.,double B=1.){return (std::max)(A,(std::min)(X,B));}
    inline double Approach(double X,double Y,double D){return X+Clamp(Y-X,-D,D);}
    inline double Follow(double X,double Y,double TimeScale,double Delta)
    {
        const double V=Y+(X-Y)*std::exp(-Delta/TimeScale);
        return std::abs(V-Y)<.000035?Y:V;
    }
    inline double Ease(double V){V=Clamp(V);return V*V*(3.-2.*V);}
    inline double Landing(double Speed,double Age){return Age*(Speed+490.*Age);}
    inline double SpeedAt(double Speed,double Travel){return std::sqrt(Speed*Speed+1960.*Travel);}
    inline double TimeTo(double Speed,double Travel){return (SpeedAt(Speed,Travel)-Speed)/980.;}

    // The tinted solids inscribe a truncated cone, then a parallel barrel.
    // Retain 5.5 mm of vertical clearance for loose whole beans at full charge.
    inline double Level(int Seeds)
    {
        double Lo=0.,Hi=6.62;
        const double Ml=Clamp(Seeds/double(Stock))*653.;
        for(int N=0;N<18;++N)
        {
            const double H=(Lo+Hi)*.5,A=(std::min)(H,2.8);
            const double R=3.65+A*(6.1-3.65)/2.8;
            const double V=3.14159265359*(A*(R*R+R*3.65+3.65*3.65)/3.+(H-A)*6.1*6.1);
            if(V<Ml)Lo=H;else Hi=H;
        }
        return Seeds>0?(Hi+Lo)*.5:0.;
    }

    struct Receiver
    {
        int Body=-1;
        double Travel=Height; // height from exit to rim, physical blocker or grate
        double Depth=Height;  // from exit to surface along gravity
        double Volume=0.,Capacity=0.;
        bool Upright=false;
        double Space()const{return Capacity-Volume;}
    };
    struct Probe
    {
        bool Mains=true,Grinder=true;
        double Water=1.;
        Receiver End[3]; // left group jet, right group jet, separate water wand
        bool Aligned()const{return End[0].Body>=0 && End[0].Body==End[1].Body && End[0].Upright && End[1].Upright;}
    };
    struct Parcel
    {
        int Spout=0;
        double Began=0.,Launch=0.,Ml=0.;
        bool Dark=false,Drop=false;
    };
    struct Credits
    {
        double Ml[3]{},Dark[3]{},Impact[3]{};
    };

    struct Machine
    {
        static constexpr int Slots=72;
        Parcel Air[Slots]{};
        int Phase=Idle,Fault=Good,Basket=Dosed,Locked=-1;
        int Beans=Portion,Ground=0,Accepted=0,DumpedSeeds=0;
        int Touch=-1,Cycle=0,Cursor=0,Peak=0;
        bool On=true,Opened=false,Grinding=false,Loading=false,Loaded=false;
        double Clock=0.,ShotTime=0.,LastShot=0.,Delivered=0.,InCup=0.,WaterMl=0.;
        double Fill=0.,Pause=0.,Charge=0.,Load=0.,RinseMl=0.;
        double Brew=Warm,Boiler=1.18,Pressure=0.,Rate=0.,Valve=0.,Wheel=0.,Cover=0.;
        double DrainStroke=0.,GrindStroke=0.,PowerStroke=1.,Drained=0.,Discharge=0.;
        double LiquidIn=0.,LiquidOut=0.,Retained=0.,Waste=0.,LiquidAir=0.,Tray=0.;
        int Drips=0;
        bool Jet=false;
        bool Running()const{return Phase==Wet || Phase==Rise || Phase==Extract || Phase==Flush;}
        bool Free()const{return Phase==Idle && LiquidAir<1.e-9 && !Loading && Fill<=0.;}
        bool Hot()const{return Brew>=88.;}
        double Error()const{return LiquidIn-(LiquidAir+LiquidOut+Tray+Drained+Retained+Waste);}
        int StockError()const{return 2*Portion+Accepted-(Beans+Ground+(Basket!=Vacant?Portion:0)+DumpedSeeds);}

        bool Add(double Weight)
        {
            if(!Opened || Ease(Cover)<.997 || Beans>=Stock || std::abs(Weight-BeanG)>.00032)return false;
            ++Accepted;++Beans;
            if(Fault==Empty)Fault=Good;
            return true;
        }
        void End(int Reason)
        {
            if(!Running() && Phase!=Gun)return;
            const bool HadShot=Running() && Phase!=Flush;
            const bool WaterWand=Phase==Gun;
            Jet=WaterWand;
            const bool WetGroup=HadShot && Retained>.05;
            LastShot=ShotTime;
            if(WetGroup)Basket=Used;
            // Pressure vents through the three-way valve. Only the small film
            // on each beak continues to drip after a cut, never another pump.
            Drips=(HadShot?Delivered>.035:(WaterWand?RinseMl:Delivered)>.035)?3:0;
            if(Drips)
            {
                Discharge=Dribble;
                LiquidIn+=Discharge;LiquidAir+=Discharge;
            }
            if(HadShot && WetGroup)
            {
                const double Back=Clamp(.212*Retained,0.,2.4);
                Tray+=Back;Retained-=Back;
            }
            Phase=Coast;Pause=0.;Rate=0.;Fault=Reason;
        }
        int Validate(const Probe& P)const
        {
            if(!P.Mains)return Blackout;
            if(!On)return Closed;
            if(P.Water<.34)return Supply;
            if(!Hot())return Heating;
            if(Tray>TrayCap-4.25)return Full;
            return Good;
        }
        void Press(int Which,const Probe& P)
        {
            if(Touch!=-1 || Which<0 || Which>=Count)return;
            Touch=Which;
            if(Which==Water)
            {
                if(!Free()){Fault=Busy;return;}
                Fault=Validate(P);if(Fault!=Good)return;
                Phase=Gun;Jet=true;ShotTime=RinseMl=0.;Locked=-1;
            }
        }
        void Release(bool Abort,const Probe& P)
        {
            const int Key=Touch;Touch=-1;
            if(Key<0)return;
            if(Key==Water)
            {
                if(Phase==Gun)End(Manual);
                return;
            }
            if(Abort)return;
            Operate(Key,P);
        }
        void Operate(int Key,const Probe& P)
        {
            Fault=Good;
            if(Key==Power)
            {
                if(!P.Mains){Fault=Blackout;return;}
                On=!On;
                if(!On)End(Closed);
                return;
            }
            if(Key==Hatch)
            {
                if(Grinding){Fault=Busy;return;}
                Opened=!Opened;return;
            }
            if(Key==Grind)
            {
                if(Grinding){Grinding=false;return;}
                if(!P.Grinder){Fault=Blackout;return;}
                if(Opened || Cover>.001){Fault=Open;return;}
                if(Loading || Ground>=Portion){Fault=Busy;return;}
                if(Beans<Portion-Ground){Fault=Empty;return;}
                Grinding=true;Charge=0.;return;
            }
            if(Key==Paddle && Running()){End(Manual);return;}
            if(!Free()){Fault=Busy;return;}
            if(Key==Drain)
            {
                Fill=Tray>0.?.125:0.;
                return;
            }
            if(Key==Filter)
            {
                if(Basket==Dosed || Grinding){Fault=Busy;return;}
                if(Basket==Vacant && Ground<Portion){Fault=NoDose;return;}
                Load=0.;Loading=true;Loaded=false;return;
            }
            if(Key!=Paddle)return;
            Fault=Validate(P);if(Fault!=Good)return;
            if(Basket==Used){Fault=Spend;return;}
            if(Basket==Dosed && !P.Aligned()){Fault=NoCup;return;}
            if(Basket==Dosed && P.End[0].Space()<3.8){Fault=Limit;return;}
            Phase=Basket==Dosed?Wet:Flush;
            Jet=false;ShotTime=Delivered=InCup=0.;Locked=P.Aligned()?P.End[0].Body:-1;
            ++Cycle;
        }

        void Conveyor(double Dt,const Probe& P,bool Blocked)
        {
            if(!P.Mains)
            {
                if(On)Fault=Blackout;
                On=false;
            }
            if(Grinding)
            {
                Charge+=26.27*Dt;
                while(Charge>=1. && Ground<Portion && Beans>0){Charge-=1.;--Beans;++Ground;}
                if(Ground==Portion || Beans==0)Grinding=false;
            }
            if(Loading)
            {
                Load+=Dt;
                if(Load>=.725 && !Loaded)
                {
                    Loaded=true;
                    if(Basket==Used)
                    {
                        Basket=Vacant;DumpedSeeds+=Portion;Waste+=Retained;Retained=0.;
                    }
                    if(Ground>=Portion){Ground-=Portion;Basket=Dosed;}
                }
                if(Load>=1.385){Loading=false;Load=0.;}
            }
            if(Fill>0.)
            {
                const double PortionMl=(std::min)(Tray,Dt*38.);
                Tray-=PortionMl;Drained+=PortionMl;
                if(Tray<1.e-6)Fill=0.;
            }
            // The latch re-opens if a wrist, jar or held article crosses the
            // lid path. Do not push a held object through its original pivot.
            if(Blocked && Cover!=(Opened?1.:0.))
            {
                if(!Opened)Opened=true;
                Fault=Obstruct;
            }
            else Cover=Approach(Cover,Opened?1.:0.,Dt*1.65);
            PowerStroke=Follow(PowerStroke,On?1.:0.,.057,Dt);
            DrainStroke=Follow(DrainStroke,Touch==Drain||Fill>0.?1.:0.,.048,Dt);
            GrindStroke=Follow(GrindStroke,Touch==Grind||Grinding?1.:0.,.045,Dt);
            Wheel=Follow(Wheel,Phase==Gun?1.:0.,.073,Dt);
            Valve=Follow(Valve,Running() ? 1. : Touch==Paddle?.22:0.,.058,Dt);
            const bool Fed=On && P.Water>.33;
            const double Shell=Fed?(Running()?91.8:Warm):21.;
            Brew=Follow(Brew,Shell,Fed?22.:372.,Dt);
            Boiler=Follow(Boiler,Fed?Clamp((Brew-81.)/9.83,0.,1.196):0.,Fed?6.4:83.,Dt);
        }
        void Emit(int I,double Ml,double Speed,bool Dark,bool Drop)
        {
            if(Ml<=0.)return;
            if(!Drop){LiquidIn+=Ml;LiquidAir+=Ml;}
            auto& V=Air[Cursor];Cursor=(Cursor+1)%Slots;
            if(V.Ml>0.) // conservative overflow if a custom step is smaller than budget
            {
                Tray+=V.Ml;LiquidAir-=V.Ml;++Peak;
            }
            V={I,Clock,Speed,Ml,Dark,Drop};
            if(!Jet)Delivered+=Ml;else RinseMl+=Ml;
        }
        void Fly(double Dt,const Probe& P,Credits& Out)
        {
            for(auto& A:Air)if(A.Ml>0.)
            {
                const int I=A.Spout;
                const auto& B=P.End[I];
                const double D=Landing(A.Launch,Clock-A.Began);
                const double To=(std::max)(0.,B.Travel);
                if(D<To)continue;
                const double Ml=A.Ml;
                if(B.Body>=0 && Landing(A.Launch,Clamp(Clock-A.Began-Dt,0.,.35))<=To+.035)
                {
                    Out.Ml[I]+=Ml;Out.Dark[I]+=A.Dark?Ml:0.;
                    LiquidOut+=Ml;if(!Jet)InCup+=Ml;
                }
                else
                {
                    Tray+=Ml;
                    if(B.Body==-2)Out.Impact[I]+=Ml;
                }
                LiquidAir-=Ml;A.Ml=0.;
            }
        }
        void Advance(double Dt,const Probe& P,bool Blocked,Credits& Output)
        {
            // Permanent substep clock bounds hydraulic transients even if
            // a viewer chooses 4K and renders at only a few frames per second.
            // A breaker edge or removed receiver is observable even on a
            // sub-8 ms frame that cannot yet fund a hydraulic integration.
            if(!P.Grinder&&Grinding){Grinding=false;Fault=Blackout;}
            if(!P.Mains){On=false;End(Blackout);}
            else if(P.Water<.34)End(Supply);
            else if(Running() && Phase!=Flush && (!P.Aligned() || P.End[0].Body!=Locked))End(Removed);
            ChargeTime+=Clamp(Dt,0.,1.);
            constexpr double Step=1./120.;
            while(ChargeTime>=Step-1.e-12)
            {
                ChargeTime-=Step;Clock+=Step;
                Conveyor(Step,P,Blocked);
                if(Running() || Phase==Gun)
                {
                    if(!P.Mains)End(Blackout);
                    else if(!On)End(Closed);
                    else if(P.Water<.34)End(Supply);
                    else if(Tray>=TrayCap-3.)End(Full);
                    else if(Running() && Phase!=Flush)
                    {
                        if(!P.Aligned() || P.End[0].Body!=Locked)End(Removed);
                        else if(P.End[0].Space()<LiquidAir+Output.Ml[0]+Output.Ml[1]+.66)End(Limit);
                    }
                }
                if(Running() || Phase==Gun)
                {
                    ShotTime+=Step;
                    const bool Shot=Running() && Phase!=Flush;
                    if(Shot)
                    {
                        Phase=ShotTime<3.?Wet:ShotTime<5.3?Rise:Extract;
                        // Saturate the puck at low pressure before a ramp to
                        // 9 bar. The late pour blonds and loses resistance.
                        const double U=Ease((ShotTime-2.92)/2.21),B=Ease((ShotTime-19.)/8.9);
                        const double Head=1.96*Ease(ShotTime/1.31)+7.16*U-B*.96+.081*std::sin(Clock*8.32);
                        Pressure=Follow(Pressure,(std::max)(0.,Head)*(.78+.22*P.Water),.139,Step);
                        const double Dose=Clamp(ShotTime/3.34)*12.55;
                        if(Retained<Dose){LiquidIn+=Dose-Retained;Retained=Dose;}
                        Rate=Clamp((.32+1.275*U+.166*B)*Ease((ShotTime-2.71)/.79)*
                                   std::sqrt(Pressure/9.)*(.725+.275*P.Water),0.,1.94);
                    }
                    else
                    {
                        Pressure=Follow(Pressure,Phase==Gun?.22:1.32,.16,Step);
                        Rate=(Phase==Gun?7.7:6.48)*P.Water*Ease(ShotTime/.21);
                    }
                    if(Phase==Gun)
                    {
                        Emit(2,Rate*Step,24.,false,false);
                        if(RinseMl>=47.5)End(Finish);
                    }
                    else
                    {
                        const double Ml=(std::min)(Rate*Step,(Shot?Target:18.1)-Dribble-Delivered);
                        const double L=.498+.032*std::sin(Clock*5.41);
                        const double Speed=Shot?6.4+Rate*12.3:43.;
                        Emit(0,Ml*L,Speed,Shot,false);Emit(1,Ml*(1.-L),Speed,Shot,false);
                        if(Delivered>=(Shot?Target:18.1)-Dribble-1.e-8 || ShotTime>38.)End(Finish);
                    }
                }
                else
                {
                    Pressure=Follow(Pressure,0.,.125,Step);
                    if(Phase==Coast)
                    {
                        Pause+=Step;
                        if(Drips>0 && Pause>=(Drips==3?.093:Drips==2?.267:.511))
                        {
                            const double Amount=Discharge/Drips;
                            Emit(Jet?2:(Drips%2),Amount,3.72,!Jet && Basket==Used,true);
                            Discharge-=Amount;--Drips;
                        }
                        if(Pause>.74 && Drips==0 && LiquidAir<1.e-7)
                        {
                            Phase=Idle;Locked=-1;Jet=false;ShotTime=LastShot;
                        }
                    }
                }
                Fly(Step,P,Output);
            }
        }
        double ChargeTime=0.;
    };
}
