#pragma once
#include "QilanStrike.h"

// House eight-ball. No jump shots and no pocket nomination. The break
// stays open. A separate stroke must clear the group before the black.
namespace QSlate {
constexpr int Solids=0x00fe,Stripes=0xfe00,Black=1<<8,Colors=Solids|Stripes;
inline int Suit(int ID){return ID>=1&&ID<8?1:ID>=9&&ID<16?2:0;}
inline int Mask(int Group){return Group==1?Solids:Group==2?Stripes:Colors;}
inline int NumberOf(int Bits){
    int N=0;
    for(int I=0;I<Count;++I)N+=(Bits>>I)&1;
    return N;
}
inline V Heading(double Angle){return Dir(.25*Circle+Angle);}
inline double AngleOf(V N){
    const double Value=std::atan2(-N.X,N.Y);
    return Value<0.?Value+Circle:Value;
}
struct Pose {
    static constexpr double Crown=.0072;
    V Tip,Rear,English;
    double Z=0.,Lift=0.,Slope=0.,Tilt=0.;
    bool Valid=false;
    static double Width(double Travel){
        return .0051+Unit(Travel/Length)*.00965;
    }
    bool Clear(const Dynamics& State)const{
        // Check the whole backswing envelope. Clearance outside the rail
        // follows from the measured walls and the length of this particular cue.
        auto ToNose=[](double P,double D,double H){
            if(std::abs(P)>=H)return 0.;
            if(std::abs(D)<1.e-9)return 10.;
            return (std::copysign(H,D)-P)/D;
        };
        const double T=std::min(ToNose(Tip.X,Rear.X,HalfX-.006),ToNose(Tip.Y,Rear.Y,HalfY-.006));
        if(T<Length+.242&&Z+T*Slope<Shoulder+Width(T)+.0011)return false;
        for(int I=1;I<16;++I){
            const auto& A=State.Balls[I];if(!A.Live())continue;
            const auto D=A.P-Tip;
            const double Dz=A.Z-Z;
            if(D.Len2()>Square(Length+.29))continue;
            const double Along=Clamp(D.Dot(Rear)+Dz*Slope,0.,Length+.242);
            const double D2=(D-Rear*Along).Len2()+Square(Dz-Slope*Along);
            if(D2<Square(Radius+Width(Along)+.00125))return false;
        }
        return true;
    }
    void Solve(const Dynamics& State,V Aim,V TipBias){
        Valid=false;
        const V Center=State.Balls[0].P,Right=Aim.Turn();
        for(int I=0;I<=70;++I){
            Tilt=(2.45+double(I))*Deg;
            Slope=std::sin(Tilt);
            const double CS=std::cos(Tilt);
            Rear=-Aim*CS;
            English=TipBias.Limit(1.)*std::min(1.,CS*1.33);
            const double F=English.X*TipImpact::MaxOffset,U=English.Y*TipImpact::MaxOffset;
            const double D=std::sqrt(Square(Radius)-F*F-U*U);
            // The upward offset (Aim * sin, cos) is perpendicular to
            // the shaft (-Aim * cos, sin), including on elevated shots.
            // Offset the rounded leather face. Its surface, rather than
            // the vertex on the shaft axis, touches at (F,U).
            const double Scale=(Radius+Crown)/Radius;
            Tip=Center+(Right*F+Aim*(U*Slope))*Scale+Rear*(D*Scale-Crown);
            Z=Radius+(D*Scale-Crown)*Slope+U*CS*Scale;
            if(Clear(State)){Valid=true;break;}
        }
    }
};
enum class Phase : int {Aim,Draw,Swing,Run,Place,End};
enum class Result : int {Opening,Scratch,Miss,WrongBall,NoRail,SoftBreak,EarlyBlack,BlackFoul,BlackWin,
    More,Pass,Clear,Blocked,CueTilt,Wait,Practice,Free,Same,Respotted};
struct Scoring {
    int Mode=0,Turn=0,FirstGroup=0,Winner=-1;
    bool Opening=true,Behind=false,Free=false;
    Result Outcome=Result::Opening;
    int Group()const{return Turn==0?FirstGroup:FirstGroup==0?0:3-FirstGroup;}
    int Goals(int Live)const{
        if(Mode==0)return Live&~1;
        const int Legal=Live&Mask(Group());
        return Legal?Legal:Live&Black;
    }
    void Judge(const Contact& Shot,int Before){
        Free=Behind=false;
        const int Legal=Goals(Before);
        const int After=Before&~Shot.Sunk;
        if(Mode==0){
            if(!(After&~1)){Winner=0;Outcome=Result::Clear;}
            else if(Shot.Scratch){Free=true;Outcome=Result::Scratch;}
            else Outcome=(Shot.Sunk&~1)?Result::More:Result::Practice;
            Opening=false;return;
        }
        const bool WasOpen=Opening;
        Opening=false;
        const bool BadBall=Shot.First<1||Shot.First>=Count||!(Legal&(1<<Shot.First));
        const bool Weak=WasOpen&&!(Shot.Sunk&~1)&&Shot.RailObjects()<4;
        const bool Foul=Shot.Scratch||BadBall||!Shot.After||Weak;
        if(!WasOpen&&(Shot.Sunk&Black)){
            if(Foul||Legal!=Black){
                Winner=1-Turn;
                Outcome=Shot.Scratch||Legal==Black?Result::BlackFoul:Result::EarlyBlack;
            }else{Winner=Turn;Outcome=Result::BlackWin;}
            return;
        }
        if(Foul){
            Outcome=Shot.Scratch?Result::Scratch:Shot.First<1?Result::Miss:BadBall?Result::WrongBall:
                Weak?Result::SoftBreak:Result::NoRail;
            Free=true;Behind=WasOpen;
            Turn=1-Turn;return;
        }
        if(!WasOpen&&Group()==0&&Shot.FirstDown>0){
            const int Made=Suit(Shot.FirstDown);
            if(Made)FirstGroup=Turn?3-Made:Made;
        }
        if(Shot.Sunk&Mask(Group()))Outcome=Result::More;
        else {Turn=1-Turn;Outcome=Result::Pass;}
        if(WasOpen&&(Shot.Sunk&Black))Outcome=Result::Respotted;
    }
};
struct Suggestion {
    V Direction;
    int Target=-1,Well=-1;
    double Force=.31,Score=-1.e9;
};
struct AimPath {
    Hit Cue,Object;
    V Ghost,After,To,Axis;
};
struct Play {
    Dynamics D;
    Scoring Rule;
    Phase State=Phase::Aim;
    Pose Shaft;
    V Look{0.,1.},Offset;
    double Elapsed=0.,Remainder=0.,Charge=0.,Power=0.,Speed=0.,Pull=0.,Pause=0.;
    int Round=0,Shots=0,LiveBefore=0,Opener=0,Placed=0;
    int Wins[2]{};
    int Stamp=0,Rejected=0,SoundID=0;
    Pulse LastSound;
    uint32_t Salt=123321701u;
    Result Hint=Result::Opening;
    Play(){NewRack(0);}
    double Random(){
        Salt^=Salt<<13;Salt^=Salt>>17;Salt^=Salt<<5;
        return double(Salt)/4294967296.;
    }
    bool Waiting()const{return State==Phase::Aim||State==Phase::Place||State==Phase::End;}
    bool Locked()const{return State==Phase::Swing||State==Phase::Run;}
    bool Robot()const{return Rule.Mode==2&&Rule.Turn==1&&Rule.Winner<0;}
    bool CueVisible()const{return State==Phase::Aim||State==Phase::Draw||State==Phase::Swing;}
    void Indicate(Result Reason){
        Hint=Reason;Pause=1.55;++Rejected;++Stamp;
    }
    void Refresh(){
        Shaft.Solve(D,Look,Offset);
        ++Stamp;
    }
    void Effect(const Pulse& E){
        LastSound=E;++SoundID;
        // Dynamics reports object and rail impacts at each substep.
        if(E.Kind==0||E.Kind>=4)D.Taps.Emit(E);
    }
    bool NewRack(int Mode){
        if(Mode<0||Mode>2||Locked()||State==Phase::Draw)return false;
        if(Mode!=Rule.Mode){Wins[0]=Wins[1]=Opener=0;}
        else if(State==Phase::End&&Mode)Opener=1-Opener;
        Rule={};Rule.Mode=Mode;Rule.Turn=Mode?Opener:0;D={};
        ++Round;Shots=Placed=0;
        State=Phase::Aim;Look={0.,1.};Offset={};
        Remainder=Elapsed=Pause=Charge=Pull=Power=Speed=0.;
        std::array<int,15> Order={{1,11,4,6,8,13,14,3,9,2,5,12,7,10,15}};
        if(Round>1){
            // Keep the black in the middle and opposite suits at the base.
            for(int I=1;I<14;++I)if(I!=4&&I!=10){
                const int J=1+int(Random()*13.);
                if(J!=4&&J!=10)std::swap(Order[I],Order[J]);
            }
            if(Random()<.5)std::swap(Order[10],Order[14]);
        }
        D.Balls[0].P={0.,HeadLine};
        static constexpr double Pitch=Diameter+.000074;
        int I=0;
        for(int Row=0;Row<5;++Row)for(int Col=0;Col<=Row;++Col){
            const int ID=Order[I++];
            auto& A=D.Balls[ID];
            A.P={(Col-.5*Row)*Pitch,Spot+Row*Pitch*.8660254037844386};
            // A fresh rack changes the roll of every ball independently
            // without using a draw from the rules or planning RNG. Keep at
            // least one number visible to a player looking down at the bed.
            const int Seed=ID*137+(Round%73)*79;
            const double HalfTilt=Deg*.5*(6.+Seed%31);
            const double HalfYaw=Deg*.5*((Seed*41)%125-62);
            const V Axis=Dir(Deg*((Seed*23)%360))*std::sin(HalfTilt);
            A.Rotation=Q{Axis.X,Axis.Y,0.,std::cos(HalfTilt)}
                .Then({0.,0.,std::sin(HalfYaw),std::cos(HalfYaw)});
        }
        LiveBefore=D.LiveMask();
        Refresh();Effect({5,0,1.,D.Balls[0].P});return true;
    }
    bool CanPut(V P,int I)const{
        return D.Legal(P,I)&&(I!=0||!Rule.Behind||P.Y<=HeadLine+1.e-7);
    }
    bool AutoSpot(int I){
        D.Lift(I);D.Balls[I].Finish();
        V Ideal={0.,I==0?HeadLine:Spot};
        if(CanPut(Ideal,I)){D.Balls[I].P=Ideal;return true;}
        // First look along the centre line toward the foot cushion.
        for(int J=1;J<590;++J){
            const double R=J*.001;
            const V P=Ideal+V{0.,I==0?-R:R};
            if(CanPut(P,I)){D.Balls[I].P=P;return true;}
        }
        for(int J=1;J<120;++J)for(int K=-12;K<=12;++K){
            const V P=Ideal+V{K*.044,I==0?-J*.0048:J*.0048};
            if(CanPut(P,I)){D.Balls[I].P=P;return true;}
        }
        return false;
    }
    bool RequestPlace(){
        if(State!=Phase::Aim||Rule.Mode!=0)return false;
        State=Phase::Place;Rule.Free=true;Rule.Behind=false;Elapsed=0.;++Stamp;return true;
    }
    bool Place(V P,bool Confirm){
        if(State!=Phase::Place)return false;
        if(!CanPut(P,0)){Indicate(Result::Blocked);return false;}
        auto& B=D.Balls[0];B.Finish();B.P=P;
        Pause=0.;
        if(Confirm){
            ++Placed;Elapsed=0.;State=Phase::Aim;
            Rule.Free=Rule.Behind=false;
            Effect({4,0,.33,B.P});
        }
        Refresh();return true;
    }
    bool Aim(V Direction,V English){
        if(State!=Phase::Aim||!Direction.Finite()||!English.Finite()||
           Direction.Len2()<1.e-6||Direction.Len2()>16.||English.Len2()>2.01)return false;
        Look=Direction.Normalize();Offset=English.Limit(1.);
        Pause=0.;Refresh();return true;
    }
    AimPath Path()const{
        AimPath P;
        // The line represents a reference stroke at 2 m/s. Integrate the
        // sliding part first. Linear interpolation from the launch tangent
        // alone is misleading on an elevated sidespin shot.
        const auto Blow=TipImpact::Solve(Look,Shaft.English,Shaft.Tilt,TipImpact::Hand(2.));
        const V Origin=D.Balls[0].P;
        Ball Trace=D.Balls[0];Blow.Apply(Trace);
        const bool Axial=std::abs(Shaft.English.X)<=.0001;
        for(int Segment=0;Segment<=12;++Segment){
            const V Direction=Trace.Speed.Normalize();
            if(Direction.Len2()<.95)break;
            const bool Linear=Axial||(Trace.Speed-Trace.Roll).Len2()<1.e-12||Segment==12;
            const double Dt=Linear?0.:.0625;
            const auto Intercept=D.Cast(Trace.P,Direction,0);
            const double LengthM=Trace.Speed.Len()*Dt;
            if(Linear || Intercept.T<=LengthM){
                P.Cue=Intercept;
                P.Ghost=Trace.P+Direction*Intercept.T;
                P.Cue.T=(P.Ghost-Origin).Len();
                P.Axis=P.Cue.T<1.e-7?Direction:(P.Ghost-Origin).Normalize();
                Trace.Slide(std::min(.9,Intercept.T/std::max(.01,Trace.Speed.Len())));
                break;
            }
            const V Begin=Trace.Speed;
            Trace.Slide(Dt);
            Trace.P+=(Begin+Trace.Speed)*(.5*Dt);
        }
        // This only predicts the first contact. The full simulation handles
        // the later follow/draw and subsequent rebounds without steering.
        const V Incoming=Trace.Speed;
        const double Side=Trace.Side;
        double JT;
        if(P.Cue.Ball>0){
            const V Launch=BallImpulse(-Incoming,-P.Cue.Normal,Side,JT);
            P.To=Launch.Normalize();
            const auto& Object=D.Balls[P.Cue.Ball];
            P.Object=D.Cast(Object.P,P.To,P.Cue.Ball,0);
            if((Incoming-Launch).Len2()>Square(.075))P.After=(Incoming-Launch).Normalize();
        }else if(P.Cue.EdgeID>=0)
            P.After=Rebound::Solve(Incoming,P.Cue.Normal,Trace.Roll,Side).Speed.Normalize();
        return P;
    }
    bool Draw(){
        if(State!=Phase::Aim)return false;
        if(!Shaft.Valid){Indicate(Result::CueTilt);return false;}
        State=Phase::Draw;Charge=Elapsed=0.;++Stamp;return true;
    }
    void Cancel(){
        if(State==Phase::Draw){
            State=Phase::Aim;Charge=Pause=Elapsed=0.;++Stamp;
        }
    }
    static double Ramp(double T){return .062+.938*Unit(T/1.29);}
    static double ReleaseSpeed(double Force){return .163+8.24*std::pow(Unit(Force),1.43);}
    static double ForceFor(double TargetSpeed){return std::pow(Unit((TargetSpeed-.163)/8.24),1./1.43);}
    bool Stroke(double U){
        if(State!=Phase::Draw||!std::isfinite(U)||U<0.||U>1.)return false;
        // The client may report the two edges of the hold in one frame.
        // Duration is untrusted. It can never exceed a normal full stroke.
        Power=U;Pull=.014+.207*Power;
        State=Phase::Swing;Elapsed=0.;Pause=0.;++Stamp;return true;
    }
    // The follow-through follows the outgoing shaft, with no second hit.
    // Stop its travel at the nearest obstacle, also on a bank returning
    // towards the player. If a ball gets behind the tip, withdraw it.
    double Leave=0.,AdvanceLimit=0.;
    static constexpr double FollowTime=.091,WithdrawTime=.179;
    bool Following()const{
        return State==Phase::Run&&Elapsed<FollowTime+WithdrawTime&&AdvanceLimit>-.216;
    }
    double FollowGap()const{
        const double Time=std::min(FollowTime,.284/std::max(.1,Leave));
        const double A=Unit(Elapsed/Time),B=Unit((Elapsed-Time)/WithdrawTime);
        const double StrokeM=Time*Leave*(A-.5*A*A);
        return -std::min(AdvanceLimit,StrokeM-(StrokeM+.227)*B*B*(3.-2.*B));
    }
    void AllowFollow(){
        if(!Following())return;
        AdvanceLimit=.145;
        const auto& A=Shaft;
        // The forward tip is hemispherical. Include the raised cushion cap
        // and the bed in the available through stroke.
        const double Height=A.Z+Pose::Crown*A.Slope;
        if(A.Slope>.000001)AdvanceLimit=std::min(AdvanceLimit,(Height-Pose::Crown-.00025)/A.Slope);
        const auto StopAtRail=[this,&A,Height](double Base,double Component,double Half){
            if(std::abs(Component)<1.e-9)return;
            const double Near=std::max(0.,(Half-Pose::Crown-std::copysign(1.,Component)*Base)/std::abs(Component));
            if(Height-A.Slope*AdvanceLimit<Shoulder+Pose::Crown)
                AdvanceLimit=std::min(AdvanceLimit,Near);
        };
        StopAtRail(A.Tip.X,-A.Rear.X,HalfX);
        StopAtRail(A.Tip.Y,-A.Rear.Y,HalfY);
        for(const auto& Object:D.Balls){
            if(!Object.Live())continue;
            const V From=Object.P-A.Tip;
            const double DZ=Object.Z-A.Z;
            const double Along=-From.Dot(A.Rear)-DZ*A.Slope;
            const double Across2=std::max(0.,From.Len2()+DZ*DZ-Along*Along);
            const double Reach=Square(Radius+Pose::Crown)-Across2;
            if(Reach>0.)AdvanceLimit=std::min(AdvanceLimit,Along+Pose::Crown-std::sqrt(Reach));
        }
    }
    double HandSpeed()const{return TipImpact::Hand(ReleaseSpeed(Power));}
    double SwingTime()const{
        // Reach the contact plane on a fixed step. The Hermite end slope
        // is exactly the tip velocity used in the impact, even at low force.
        return StepTime*std::ceil(2.*Pull/(HandSpeed()*StepTime));
    }
    double Gap()const{
        if(Following())return FollowGap();
        if(State==Phase::Draw)return .014+.207*Charge;
        if(State==Phase::Swing){
            const double T=SwingTime(),U=Unit(Elapsed/T);
            const double S=T*HandSpeed()/Pull;
            return Pull*(1.-U*U*((3.-S)+(S-2.)*U));
        }
        return .012;
    }
    void ContactCue(){
        ++Shots;State=Phase::Run;Elapsed=0.;D.Shot={};
        LiveBefore=D.LiveMask();
        auto& A=D.Balls[0];
        const auto Blow=TipImpact::Solve(Look,Shaft.English,Shaft.Tilt,HandSpeed());
        Blow.Apply(A);
        Leave=Blow.StickOut;AdvanceLimit=.145;
        Speed=A.Speed.Len();
        Effect({0,0,Speed,A.P});++Stamp;
    }
    void Finish(){
        const bool BreakBlack=Rule.Mode!=0&&Rule.Opening&&(D.Shot.Sunk&Black);
        Rule.Judge(D.Shot,LiveBefore);
        if(BreakBlack)AutoSpot(8);
        if(Rule.Winner>=0){
            State=Phase::End;++Wins[Rule.Winner];
            Effect({6,Rule.Winner,1.,D.Balls[0].P});
        }else if(Rule.Free){
            AutoSpot(0);State=Phase::Place;
        }else State=Phase::Aim;
        Charge=Elapsed=0.;Offset={};
        Refresh();
    }
    void Slice(){
        D.Taps.Step();
        Elapsed+=StepTime;Pause=std::max(0.,Pause-StepTime);
        if(State==Phase::Draw){
            Charge=Ramp(Elapsed);
            if(Elapsed>18.)Cancel();
        }else if(State==Phase::Swing){
            if(Elapsed+1.e-11>=SwingTime())ContactCue();
        }else if(State==Phase::Run){
            D.Step(StepTime);
            AllowFollow();
            if(!D.Busy())Finish();
        }
    }
    void Advance(double Dt){
        if(!(Dt>0.)||!std::isfinite(Dt))return;
        Remainder+=std::min(Locked()?1.:.24,Dt);D.Sound={};
        while(Remainder+1.e-11>=StepTime){
            Slice();
            Remainder-=StepTime;
        }
        if(D.Sound.Force>0.&&State!=Phase::End)Effect(D.Sound);
    }
};
} // QSlate
