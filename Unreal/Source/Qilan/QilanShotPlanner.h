#pragma once
#include "QilanCuePlay.h"

// This adviser only sees the same balls and cushions as the player. It
// does not steer moving balls, suppress scratches, or force a pot.
namespace QSlate {
struct Planner {
    static bool Sight(const Dynamics& D,V P,V N,double L,int Skip,int AlsoIgnore){
        for(int I=0;I<16;++I){
            if(I==Skip||I==AlsoIgnore||!D.Balls[I].Live())continue;
            const auto V0=D.Balls[I].P-P;
            if((V0-N*Clamp(N.Dot(V0),0.,L)).Len2()<Square(Diameter+.0004))return false;
        }
        return true;
    }
    // Centre-tip kick. Account for the roll built up on the way to the
    // cushion and the short curved skid immediately after the rebound.
    static void Kick(const Dynamics& D,V Cue,V N,const Hit& H,const Pose& Q,int Choices,Suggestion& Plan){
        constexpr double Slip=1.901;
        const double CS=std::cos(Q.Tilt);
        // Compensate for an elevated shaft at a frozen rail, preserving
        // normal horizontal pace within the same force limit as a player.
        const double Force=.001*std::round(1000.*Play::ForceFor(Play::ReleaseSpeed(.556)/CS));
        const double Start=Play::ReleaseSpeed(Force)*CS*.994;
        const double Time=Start/(3.5*Slip);
        const double Run=Time*(Start-.5*Slip*Time);
        double Speed=0.,Roll=0.;
        if(H.T<=Run){
            Speed=std::sqrt(Square(Start)-2.*Slip*H.T);
            Roll=2.5*(Start-Speed);
        }else{
            const double Rolling=Start*5./7.;
            const double Left=Square(Rolling)-2.*(.154+.041*Rolling)*(H.T-Run);
            if(Left<=0.)return;
            Speed=Roll=std::sqrt(Left);
        }
        const auto Bank=Rebound::Solve(N*Speed,H.Normal,N*Roll,0.);
        V Velocity=Bank.Speed;
        const V Skid=Velocity-Bank.Roll;
        constexpr int Pieces=4;
        const V Change=Skid*(-1./(3.5*Pieces));
        const double Dt=Skid.Len()/(3.5*Slip*Pieces);
        V P=Cue+N*H.T+H.Normal*.0001;
        double Distance=H.T;
        for(int I=0;I<=Pieces;++I){
            const bool Rolling=I==Pieces;
            const V Leg=Rolling?Velocity:(Velocity+Change*.5)*Dt;
            const double Range=Rolling?Leg.Len2()/(2.*(.154+.041*Leg.Len())):Leg.Len();
            if(Range<=1.e-9)continue;
            // Short chords wholly inside the cushion rectangle and out of
            // reach of every ball need no full ray test against the jaws.
            bool Check=Rolling||Shape().NearEdge(P)||Shape().NearEdge(P+Leg);
            for(int J=1;!Check&&J<Count;++J)
                Check=D.Balls[J].Live()&&(D.Balls[J].P-P).Len2()<=Square(Range+Diameter);
            if(Check){
                const V Ray=Leg.Normalize();
                const auto Next=D.Cast(P,Ray,0);
                if(Next.T<=Range){
                    if(Next.Ball<1||!(Choices&(1<<Next.Ball)))return;
                    // Prefer a generous contact over a fragile grazing line.
                    const double Rating=-15.-Distance-Next.T-.85*(1.+Ray.Dot(Next.Normal));
                    if(Rating>Plan.Score)Plan={N,Next.Ball,-1,Force,Rating};
                    return;
                }
            }
            P+=Leg;Velocity+=Change;Distance+=Range;
        }
    }
    // With the cue already in a pocket jaw, a fraction of a step along the
    // curved nose can change the rebound normal. Check only this short bank
    // on a copy of the visible layout. Never advance the live shot here.
    static void CheckJaw(const Dynamics& D,Suggestion& Plan){
        const V Cue=D.Balls[0].P;
        if(Plan.Target<1||!Shape().NearEdge(Cue))return;
        const auto H=D.Cast(Cue,Plan.Direction,0);
        if(H.EdgeID<0||H.T>2.*Diameter)return;
        const int Part=H.EdgeID%(2*JawN+1);
        if(Part%JawN==0)return; // Straight rail or throat.
        auto Reaches=[&](V N,double Force){
            Pose Q;Q.Solve(D,N,{});
            if(!Q.Valid)return false;
            Dynamics Probe=D;Probe.Shot={};
            auto& White=Probe.Balls[0];
            White.Stop();
            White.Speed=N*(Play::ReleaseSpeed(Force)*std::cos(Q.Tilt)*.994);
            // Only check the first object, for at most two thirds of a second.
            for(int I=0;I<240;++I){
                Probe.Step(StepTime);
                if(Probe.Shot.First>=0)return Probe.Shot.First==Plan.Target;
                if(!White.Live()||!White.Busy())break;
            }
            return false;
        };
        if(Reaches(Plan.Direction,Plan.Force))return;
        const double Step=std::copysign(Circle/480.,-Plan.Direction.Cross(H.Normal));
        for(double K:{1.,-1.,2.,-2.}){
            const V N=Plan.Direction.Rotated(K*Step);
            if(Reaches(N,Plan.Force)){Plan.Direction=N;return;}
        }
        // The next whole percentage on the player's power gauge reaches
        // the rounded nose at a different point in the physics step.
        const double Alt=.01*(1.+std::round(100.*Plan.Force));
        if(Alt<=1.)for(double K:{.5,-.5}){
            const V N=Plan.Direction.Rotated(K*Step);
            if(Reaches(N,Alt)){Plan.Direction=N;Plan.Force=Alt;return;}
        }
    }
    static Suggestion Best(const Dynamics& D,const Scoring& R){
        Suggestion Plan;
        const V Cue=D.Balls[0].P;
        if(R.Opening){
            Plan={V{0.,Spot}-Cue,1,-1,.88,1.};
            Plan.Direction=Plan.Direction.Normalize();
            return Plan;
        }
        const int Choices=R.Goals(D.LiveMask());
        Pose Q;
        for(int ID=1;ID<16;++ID)if(Choices&(1<<ID)){
            const auto T=D.Balls[ID].P;
            for(int H=0;H<6;++H){
                const auto& Basket=Shape().Wells[H];
                const V Obj=Basket.P-T;
                const double Travel=Obj.Len();
                const V Ray=Obj.Normalize();
                const V Ghost=T-Ray*Diameter;
                if(std::abs(Ghost.X)>HalfX-CushionReach||std::abs(Ghost.Y)>HalfY-CushionReach)continue;
                const auto Path=Ghost-Cue,N=Path.Normalize();
                const double Cos=Ray.Dot(N),Range=Path.Len();
                if(Cos<.235||Range<.0001)continue;
                if(!Sight(D,Cue,N,Range,0,ID)||!Sight(D,T,Ray,Travel,0,ID))continue;
                Hit Target,First;
                Shape().Cast(Target,T,Ray);
                if(Target.Drop!=H)continue;
                Shape().Cast(First,Cue,N);
                if(First.T<Range+.0001)continue;
                Q.Solve(D,N,{});
                if(!Q.Valid)continue;
                const double Required=std::sqrt(.88+.827*Travel);
                const double AtCue=Required/(.949*Cos);
                const double Speed=std::sqrt(Square(AtCue*1.403)+.765*Range)/std::cos(Q.Tilt);
                if(Speed>8.1)continue;
                const double Rating=5.32*Cos-.73*Range-.876*Travel-.44*Q.Tilt-.24*Speed;
                if(Rating>Plan.Score){
                    // Recompute the ghost point after allowing for contact
                    // throw. The adjusted line must still be clear for the shaft.
                    V Comp=Ray,Corrected=N;
                    for(int K=0;K<2;++K){
                        double JT;
                        const V Out=BallImpulse(-Corrected*AtCue,Comp,0.,JT);
                        if(Out.Dot(Ray)<=0.)break;
                        Comp=Comp.Rotated(std::atan2(Out.Cross(Ray),Out.Dot(Ray)));
                        Corrected=(T-Comp*Diameter-Cue).Normalize();
                    }
                    const auto H1=D.Cast(Cue,Corrected,0);
                    Q.Solve(D,Corrected,{});
                    Plan={H1.Ball==ID&&Q.Valid?Corrected:N,ID,H,Play::ForceFor(Speed),Rating};
                }
            }
        }
        if(Plan.Target>=0)return Plan;
        // A defensive contact is preferable to a hopeless cross-table cut.
        for(int ID=1;ID<16;++ID)if(Choices&(1<<ID)){
            const V T=D.Balls[ID].P;
            const V V0=(T-Cue).Normalize();
            for(int K:{0,1,-1,2,-2}){
                const V N=(T+V0.Turn()*(.023*K)-Cue).Normalize();
                const auto H=D.Cast(Cue,N,0);
                if(H.Ball!=ID)continue;
                Q.Solve(D,N,{});
                if(!Q.Valid)continue;
                // A flat hit square to a frozen ball can leave it on the same
                // cushion indefinitely. Prefer a grazing contact to dislodge it.
                const V Launch=-H.Normal;
                const double Side=std::max(0.,1.-(HalfX-Radius-std::abs(T.X))/.100);
                const double End=std::max(0.,1.-(HalfY-Radius-std::abs(T.Y))/.100);
                const double Frozen=Side*std::max(0.,Launch.X*std::copysign(1.,T.X))+
                    End*std::max(0.,Launch.Y*std::copysign(1.,T.Y));
                const double Rating=-6.-H.T-.17*std::abs(K)-.65*Q.Tilt-3.1*Frozen;
                if(Rating>Plan.Score)Plan={N,ID,-1,.47+.053*H.T,Rating};
            }
        }
        if(Plan.Target>=0)return Plan;
        // If snookered, try a legal one-cushion route. All six jaws and
        // adjacent balls are included in each ray cast.
        for(int J=0;J<480;++J){
            // Only fill the gaps in the first pass if no line was found.
            if(J==240&&Plan.Target>=0)break;
            const V N=Dir(Circle*(J%240+(J>=240?.5:0.))/240.);
            const auto H=D.Cast(Cue,N,0);
            if(H.EdgeID<0)continue;
            Q.Solve(D,N,{});
            if(!Q.Valid)continue;
            Kick(D,Cue,N,H,Q,Choices,Plan);
        }
        CheckJaw(D,Plan);
        if(Plan.Target<0){
            // Deliberate escape shot, with normal foul rules still applied.
            for(int J=0;J<18;++J){
                const V N=Dir((J+.37)*Circle/18.);
                Q.Solve(D,N,{});
                if(Q.Valid){Plan={N,0,-1,.54,-24.};break;}
            }
        }
        return Plan;
    }
    static bool PlaceBall(Play& G){
        auto& D=G.D;const auto Original=D.Balls[0].P;
        Suggestion BestPlan;V C=Original;
        const int Choices=G.Rule.Goals(D.LiveMask());
        for(int I=1;I<16;++I)if(Choices&(1<<I)){
            for(const auto& W:Shape().Wells){
                const auto T=D.Balls[I].P;
                const V N=(W.P-T).Normalize();
                for(double Run:{.253,.52}){
                    const auto P=T-N*Run;
                    if(!G.CanPut(P,0))continue;
                    D.Balls[0].P=P;
                    const auto Candidate=Best(D,G.Rule);
                    if(Candidate.Score>BestPlan.Score){BestPlan=Candidate;C=P;}
                    if(BestPlan.Score>3.8)break;
                }
                if(BestPlan.Score>3.8)break;
            }
            if(BestPlan.Score>3.8)break;
        }
        D.Balls[0].P=Original;
        return G.Place(C,true);
    }
    static bool Hint(Play& G){
        if(G.State!=Phase::Aim)return false;
        const auto Choice=Best(G.D,G.Rule);
        if(Choice.Target<0)return false;
        G.Power=Choice.Force;
        return G.Aim(Choice.Direction,{});
    }
    static void Think(Play& G){
        if(!G.Robot())return;
        if(G.State==Phase::Place&&G.Elapsed>.79)PlaceBall(G);
        if(G.State==Phase::Aim&&G.Elapsed>.93){
            if(!Hint(G))return;
            const double Err=(G.Random()-.5)*(G.Rule.Opening?.002:.0065);
            G.Aim(G.Look.Rotated(Err),{});
            if(!G.Shaft.Valid)Hint(G);
            G.Draw();
        }
        if(G.State==Phase::Draw&&G.Charge>=G.Power)G.Stroke(G.Power);
    }
};
} // QSlate
