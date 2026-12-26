#pragma once

#include <cmath>

// Pure state and drive model. The programme durations are shortened for the
// interactive walkthrough. These are not firmware or appliance instructions.
namespace QRinse
{
    constexpr double Tau = 6.28318530717958647692528677;
    constexpr double Rad = Tau / 360.0;
    constexpr double Limit = 90.0 * Rad;
    constexpr int ControlCount = 5;
    constexpr int ProgramCount = 6;
    enum class Mode : int
    {
        Blackout, Off, Ready, Latching, Running, Braking, Paused, Waiting, Done
    };
    enum class Phase : int
    {
        Idle, Fill, Wash, Rinse, Drain, Spin, Heat, Dry, Air, Crease
    };
    enum class Notice : int
    {
        Clear, Close, Locked, Obstruction, NoGrid, SwitchOn, Busy, Water
    };
    enum class Action : int
    {
        Door, Dial, Start, Cancel, Power
    };
    inline double Clamp(double X,double Low=0.0,double High=1.0)
    {
        return std::fmax(Low,std::fmin(High,X));
    }
    inline double Smooth(double X)
    {
        const double U=Clamp(X);
        return U*U*(3.0-2.0*U);
    }
    inline double To(double X,double Target,double Distance)
    {
        return X + Clamp(Target-X,-Distance,Distance);
    }
    inline double Damp(double X,double Target,double TauSeconds,double Seconds)
    {
        return Target+(X-Target)*std::exp(-Seconds/TauSeconds);
    }
    inline int Duration(bool bDry,int Program)
    {
        constexpr int Wash[6]={112,88,72,82,45,52};
        constexpr int Dry[6]={102,90,63,55,82,40};
        return bDry?Dry[Program]:Wash[Program];
    }
    inline int LabelRPM(int Program)
    {
        constexpr int Table[6]={1400,1000,800,600,1000,900};
        return Table[Program];
    }
    inline Phase StepAt(bool bDry,int Program,double U)
    {
        if(bDry)
        {
            if(Program==5)return U<.88?Phase::Air:Phase::Crease;
            return U<.105?Phase::Heat:U<.787?Phase::Dry:U<.934?Phase::Air:Phase::Crease;
        }
        if(Program==5)return U<.12?Phase::Fill:U<.60?Phase::Rinse:U<.732?Phase::Drain:Phase::Spin;
        return U<.073?Phase::Fill:U<.548?Phase::Wash:U<.755?Phase::Rinse:U<.827?Phase::Drain:Phase::Spin;
    }
    inline double Demand(Phase Kind,int Program,double Seconds,double Progress)
    {
        if(Kind==Phase::Spin)
        {
            const double A=Program==5?.732:.827;
            const double Ramp=Smooth((Progress-A)/.067);
            return (74.+(LabelRPM(Program)-74.)*Ramp)*(1.-.93*Smooth((Progress-.967)/.033));
        }
        if(Kind==Phase::Drain)return 24.;
        double Half=5.42,Target=45.0,Pause=.69;
        switch(Kind)
        {
            case Phase::Fill: Half=3.43;Target=28.;Pause=.98;break;
            case Phase::Rinse: Half=4.61;Target=38.5;break;
            case Phase::Wash:
                Target=Program==3?26.5:Program==2?32.:Program==4?49.:43.;
                Pause=Program==3?1.88:Program==2?1.31:.77;break;
            case Phase::Heat: Half=7.94;Target=39.;break;
            case Phase::Dry: Half=11.63;Target=Program==3?36.:48.;Pause=.88;break;
            case Phase::Air: Half=9.29;Target=42.;break;
            case Phase::Crease: Half=3.41;Target=28.5;Pause=1.76;break;
            default: return 0.0;
        }
        const double Cycle=std::fmod(Seconds,2.0*Half);
        const double T=std::fmod(Cycle,Half);
        return (Cycle<Half?1.0:-1.0)*Target*Smooth(T/.41)*(1.-Smooth((T-Half+Pause+.4)/.4));
    }
    // Horizontal paddle arc. The design model uses millimetres. Its underside
    // is a parabola z = -254 + .0030*x*x. Pick the highest support over the
    // paddle's real crest at the cloth's current angle. Side folds finish
    // inside this envelope. +Z is toward the hub in the garment's frame.
    inline double LiftMM(double Rider,double Shaft,bool bDry,int J)
    {
        const double D=std::abs(std::remainder(Shaft-Rider+Tau/6.,Tau/3.));
        const double Beta=bDry?.207:.182;
        const double Rise=bDry?31.5:26.5;
        if(D>Beta+.75)return 0.0;
        constexpr double Width[3]={169.,159.,154.};
        double Lift=0.;
        for(int K=-16;K<=16;++K)
        {
            const double T=K/16.;
            const double S=1.-T*T;
            const double R=254.-Rise*S*S;
            const double P=D+Beta*T;
            const double X=R*std::sin(P);
            const double Side=X/Width[J];
            if(std::abs(Side)>1.)continue;
            const double Fourth=Side*Side*Side*Side;
            Lift=std::fmax(Lift,254.-.0030*X*X-22.*Fourth*Fourth-R*std::cos(P));
        }
        return Lift;
    }
    inline double RestAngle(bool bDry,int J)
    {
        constexpr double Wash[3]={.24,-.375,.236};
        constexpr double Dry[3]={-.354,.229,-.319};
        return bDry?Dry[J]:Wash[J];
    }
    inline int SegmentBits(int Digit)
    {
        // Top, upper-right, lower-right, base, lower-left, upper-left, centre.
        constexpr int Bits[]={63,6,91,79,102,109,125,7,127,111};
        return Digit>=0&&Digit<10?Bits[Digit]:0;
    }
    inline int ClockMask(int Remaining)
    {
        const int S=Remaining%60;
        const int M=Remaining/60;
        return SegmentBits(M/10)|(SegmentBits(M%10)<<7)|(SegmentBits(S/10)<<14)|(SegmentBits(S%10)<<21);
    }
    struct Unit
    {
        bool bDry=false;
        bool bGrid=true;
        bool bOn=true;
        bool bWater=true;
        // Finite sump in the abbreviated demonstration programme. The latch
        // can lose power or pause without refilling or clearing the drum.
        double SupplyRatio=1.,SumpMl=0.,Intake=0.,Discharged=0.;
        bool Purge=false;
        bool WantsFeed() const
        {
            const Phase P=StepAt(bDry,Program,Progress());
            return !bDry&&!Purge&&(P==Phase::Fill||P==Phase::Rinse);
        }
        void Transfer(double T)
        {
            if(bDry)return;
            const Phase P=Stage();
            const double Inlet=(P==Phase::Fill?177.:P==Phase::Rinse?133.:0.)*T;
            const double Drain=P==Phase::Drain||P==Phase::Spin?T*361.:P==Phase::Rinse?Inlet:0.;
            const double Out=std::fmin(SumpMl,Drain);
            const double Added=std::fmin(Inlet,std::fmax(0.,2140.-SumpMl+Out));
            SumpMl+=Added-Out;Intake+=Added;Discharged+=Out;
        }
        bool bLocked=false;
        bool bWantOpen=false;
        bool bDoorBlocked=false;
        Mode State=Mode::Ready;
        Mode Destination=Mode::Ready;
        Notice Message=Notice::Clear;
        int Program=0;
        double Seconds=0.0;
        double DoorU=0.0;
        double BoltU=0.0;
        double NoticeLeft=0.0;
        double LockTime=0.0;
        double ResumeDelay=0.0;
        double DialTurn=0.0;
        double Speed=0.0;
        double Angle=0.0;
        double Plunger[3]={};
        double Load[3]={};
        double RockTime=0.0;
        explicit Unit(bool bIsDry=false):bDry(bIsDry)
        {
            Program=bDry?1:2;
            DialTurn=Program*54.0*Rad;
            for(int J=0;J<3;++J)Load[J]=RestAngle(bDry,J);
        }
        double Progress() const {return Clamp(Seconds/Duration(bDry,Program));}
        int Remaining() const {return static_cast<int>(std::ceil(std::fmax(0.0,Duration(bDry,Program)-Seconds-1.e-7)));}
        bool Lit() const {return bGrid&&bOn;}
        Mode VisibleState() const {return !bGrid?Mode::Blackout:!bOn?Mode::Off:State;}
        int Motion() const {return bDoorBlocked?0:bWantOpen?(DoorU<1.0?1:0):(DoorU>0.0?-1:0);}
        double DoorAngle() const {return (bDry?-1.0:1.0)*Limit*Smooth(DoorU);}
        Phase Stage() const
        {
            return !Lit()||State==Mode::Ready||State==Mode::Done?Phase::Idle:StepAt(bDry,Program,Progress());
        }
        Notice Feedback() const
        {
            if(NoticeLeft>.0)return Message;
            if(bDoorBlocked)return Notice::Obstruction;
            return State==Mode::Waiting&&Lit()?Notice::Water:Notice::Clear;
        }
        void Tell(Notice What)
        {
            Message=What;
            NoticeLeft=What==Notice::Clear?0.0:2.32;
        }
        void Exit(Mode Next)
        {
            State=Next;
            bLocked=false;
            if(Next==Mode::Ready)Seconds=0.0;
        }
        void Stop(Mode Next)
        {
            if(bLocked||std::abs(Speed)>.001)
            {
                if(State!=Mode::Braking)LockTime=.38;
                Destination=Next;
                State=Mode::Braking;
                bLocked=true;
            }
            else Exit(Next);
        }
        void Supply(bool bAvailable,double Flow)
        {
            if(bGrid&&!bAvailable)
            {
                bOn=false;
                Stop(Mode::Ready);
                Tell(Notice::Clear);
            }
            bGrid=bAvailable;
            if(!bDry)
            {
                bWater=bWater?Flow>.16:Flow>.48;
                SupplyRatio=bWater?std::sqrt(Clamp(Flow)):0.;
                if(!bWater&&State==Mode::Running&&WantsFeed())
                {
                    State=Mode::Waiting;
                    ResumeDelay=.45;
                }
            }
        }
        void Press(Action Key,bool bClear=true)
        {
            Tell(Notice::Clear);
            const int K=static_cast<int>(Key)-2;
            if(K>=0&&K<3)Plunger[K]=.195;
            if(Key==Action::Door)
            {
                if(bLocked||std::abs(Speed)>.001){Tell(Notice::Locked);return;}
                bDoorBlocked=false;
                bWantOpen=!bWantOpen;
                return;
            }
            if(!bGrid){Tell(Notice::NoGrid);return;}
            if(Key==Action::Power)
            {
                bOn=!bOn;
                if(!bOn)Stop(Mode::Ready);
                return;
            }
            if(!bOn){Tell(Notice::SwitchOn);return;}
            if(Key==Action::Cancel){Stop(Mode::Ready);return;}
            if(Key==Action::Dial)
            {
                if(State!=Mode::Ready&&State!=Mode::Done){Tell(Notice::Busy);return;}
                Program=(Program+1)%ProgramCount;
                Exit(Mode::Ready);
                return;
            }
            if(Key!=Action::Start)return;
            if(State==Mode::Braking){Tell(Notice::Busy);return;}
            if(State==Mode::Running||State==Mode::Waiting||State==Mode::Latching)
            {
                Stop(Mode::Paused);
                return;
            }
            if(DoorU>0.0||bWantOpen){Tell(Notice::Close);return;}
            if(!bClear){Tell(Notice::Obstruction);return;}
            if(State!=Mode::Paused){Seconds=0.0;Purge=!bDry&&SumpMl>0.;}
            bLocked=true;
            State=Mode::Latching;
            LockTime=.38;
        }
        double NextDoor(double Dt) const
        {
            return bDoorBlocked?DoorU:To(DoorU,bWantOpen?1.:0.,Dt/.91);
        }
        void Strike()
        {
            // Keep the door on the last collision-free fraction. On the next
            // deliberate press the direction reverses instead of forcing it.
            bDoorBlocked=true;
            Tell(Notice::Obstruction);
        }
        void Advance(double Dt)
        {
            if(!(Dt>0.0))return;
            NoticeLeft=std::fmax(0.,NoticeLeft-Dt);
            for(double& T:Plunger)T=std::fmax(0.,T-Dt);
            const double Target=Program*54.*Rad;
            const double Delta=std::remainder(Target-DialTurn,Tau);
            DialTurn=std::remainder(DialTurn+Clamp(Delta,-5.33*Dt,5.33*Dt),Tau);
            if(State==Mode::Latching)
            {
                LockTime-=Dt;
                if(LockTime<=0.)
                {
                    State=bWater||!WantsFeed()?Mode::Running:Mode::Waiting;
                    ResumeDelay=.45;
                }
            }
            else if(State==Mode::Waiting)
            {
                ResumeDelay=bWater?ResumeDelay-Dt:.45;
                if(ResumeDelay<=0.)State=Mode::Running;
            }
            else if(State==Mode::Running)
            {
                // A dry cold line stops a fill or rinse. An in-progress
                // spin or pump-out can still finish with its valve closed.
                if(Purge)
                {
                    const double Out=std::fmin(SumpMl,Dt*361.);
                    SumpMl-=Out;Discharged+=Out;Purge=SumpMl>0.;
                }
                else if(WantsFeed()&&!bWater){State=Mode::Waiting;ResumeDelay=.45;}
                else
                {
                    const double Funded=Dt*(WantsFeed()?SupplyRatio:1.);
                    Transfer(Funded);
                    Seconds+=Funded;
                }
                if(Seconds>=Duration(bDry,Program))
                {
                    Seconds=Duration(bDry,Program);
                    Stop(Mode::Done);
                }
            }
            const double Goal=State==Mode::Running&&!Purge?Demand(Stage(),Program,Seconds,Progress()):0.;
            const double MotorTime=State==Mode::Braking?.261:std::abs(Goal)>75.?.48:.244;
            Speed=Damp(Speed,Goal,MotorTime,Dt);
            if(std::abs(Speed)<.34&&Goal==0.)Speed=0.;
            // The latch has to engage before motor torque. It starts to
            // withdraw only when the drive has stopped, prior to unlock.
            const bool NeedBolt=bLocked&&(State!=Mode::Braking||Speed!=0.||LockTime>.28);
            BoltU=To(BoltU,NeedBolt?1.0:0.0,Dt/.206);
            if(State==Mode::Braking&&Speed==0.)
            {
                LockTime-=Dt;
                if(LockTime<=0.&&BoltU==0.)Exit(Destination);
            }
        }
        void Present(double Dt,double StreamHz)
        {
            if(!(Dt>0.0))return;
            const double Hz=std::fmin(1./Dt,StreamHz>0.?StreamHz:60.);
            // Tumble is 1:1 at normal frame rates. Keep the three paddles in
            // order during high-speed spin without a temporal reversal.
            const double Rate=std::fmin(2.35,Hz*.092);
            Angle=std::remainder(Angle+Tau*Dt*Clamp(Speed/60.,-Rate,Rate),Tau);
            RockTime=std::fmod(RockTime+std::abs(Speed)*Dt*Tau/60.,Tau*1000.);
            for(int J=0;J<3;++J)
            {
                const double PhaseOffset=J*1.974+(bDry?.61:0.);
                const double F=std::fmod(std::abs(RockTime)*(.489+J*.038)+PhaseOffset,Tau)/Tau;
                const double Climb=F<.73?Smooth(F/.73):1.-Smooth((F-.73)/.27);
                const double Active=Smooth(std::abs(Speed)/28.);
                const double Throw=Active*std::copysign((.22+Climb*.84),Speed);
                const double Drag=std::remainder(Angle-.19+Tau/3.*(J-1)-Load[J],Tau);
                const double Spin=Smooth((std::abs(Speed)-80.)/170.);
                const double Balance=std::remainder(RestAngle(bDry,J)+Throw-Load[J],Tau);
                // Limit angular catch-up into spin. At low frame rates the
                // trousers cannot jump through half a turn in one frame.
                const double Travel=(1.-Spin)*Balance*(1.-std::exp(-Dt/.117))+Spin*Drag;
                const double LimitStep=Tau*std::fmin(.124,3.42*Dt);
                Load[J]=std::remainder(Load[J]+Clamp(Travel,-LimitStep,LimitStep),Tau);
            }
        }
        static double ButtonDepth(double T)
        {
            return Smooth((.195-T)/.046)*Smooth(T/.086);
        }
    };
}
