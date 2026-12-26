#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>

// Local coordinates are the metres and axes of the rendered bed. +Y points
// from the head spot to the rack. QilanCue.cpp is the only cm conversion.
namespace QSlate {
constexpr double Circle=6.283185307179586476925287;
constexpr double Deg=Circle/360.;
constexpr double HalfX=.635,HalfY=1.270,Radius=.028575,Diameter=2.*Radius,Kg=.169;
constexpr double Bed=-6.25,OriginX=15.5,OriginY=21.69;
constexpr double Length=1.47,HalfCap=.168,Shoulder=.0465;
// The leading edges are measured at the tangent breaks, before the fillets.
// Keep the cut angles, jaw backing and vertical slate cuts in billiards.py.
constexpr double NoseHeight=Diameter*.635,CushionWidth=.050,JawDepth=.056;
// The ball touches a raised cushion below its own full horizontal radius.
inline const double CushionReach=std::sqrt(Radius*Radius-(NoseHeight-Radius)*(NoseHeight-Radius));
constexpr double CornerStart=.08265,SideStart=.0649,CornerRound=.0032,SideRound=.0012;
constexpr double CornerAngle=38.*Deg,SideAngle=76.*Deg,CornerOffset=.0225,SideOffset=.0575;
constexpr double Spot=.635,StepTime=1./360.,HeadLine=-.635;
constexpr int Sides=6,Count=16,Cuts=12,JawN=Cuts+1,Edges=Sides*(2*JawN+1);
constexpr double Epsilon=1.e-9;
inline double Square(double S){return S*S;}
inline double Clamp(double X,double Lo,double Hi){return std::clamp(X,Lo,Hi);}
inline double Unit(double X){return Clamp(X,0.,1.);}
inline double Ease(double X){const double U=Unit(X);return U*U*(3.-2.*U);}
inline double TowardZero(double X,double Amount){return std::copysign(std::max(0.,std::abs(X)-Amount),X);}
struct V {
    double X=0.,Y=0.;
    double Dot(V Other)const{return X*Other.X+Y*Other.Y;}
    double Cross(V Other)const{return X*Other.Y-Y*Other.X;}
    double Len2()const{return X*X+Y*Y;}
    double Len()const{return std::sqrt(Len2());}
    V Turn()const{return {-Y,X};}
    V operator+(V T)const{return {X+T.X,Y+T.Y};}
    V operator-(V T)const{return {X-T.X,Y-T.Y};}
    V operator-()const{return {-X,-Y};}
    V operator*(double S)const{return {X*S,Y*S};}
    V operator/(double S)const{return {X/S,Y/S};}
    V& operator+=(V T){*this=*this+T;return *this;}
    V& operator-=(V T){*this=*this-T;return *this;}
    V& operator*=(double S){*this=*this*S;return *this;}
    V Normalize()const{const double L=Len();return L>1.e-12?*this/L:V{};}
    V Limit(double R)const{return Len2()>R*R?Normalize()*R:*this;}
    V Rotated(double Angle)const{return *this*std::cos(Angle)+Turn()*std::sin(Angle);}
    bool Finite()const{return std::isfinite(X)&&std::isfinite(Y);}
};
inline V Dir(double Angle){return {std::cos(Angle),std::sin(Angle)};}
struct Q {
    double X=0.,Y=0.,Z=0.,W=1.;
    Q Then(const Q& B)const {
        return {B.W*X+B.X*W+B.Y*Z-B.Z*Y,B.W*Y-B.X*Z+B.Y*W+B.Z*X,
                B.W*Z+B.X*Y-B.Y*X+B.Z*W,B.W*W-B.X*X-B.Y*Y-B.Z*Z};
    }
    void Step(V Rolling,double Spin,double Dt){
        // The contact patch sees V-Rolling. For no slip, angular velocity
        // about a world horizontal axis is (-vy,vx,0) / R.
        const double A2=Rolling.Len2()+Square(Spin);
        if(A2<1.e-16)return;
        const double A=std::sqrt(A2),Half=.5*Dt*A/Radius;
        const double K=std::sin(Half)/A;
        *this=Then({-Rolling.Y*K,Rolling.X*K,Spin*K,std::cos(Half)});
    }
    void Normalize(){
        const double S=1./std::sqrt(X*X+Y*Y+Z*Z+W*W);X*=S;Y*=S;Z*=S;W*=S;
    }
};
struct Pocket {
    V P;
    double Mouth=0.,Commit=0.;
    bool Side=false;
    V Stack(int Index)const{
        // The crossing points of the braided basket are 162 mm apart.
        // Four centres on each course leave 4.3 mm between neighbours.
        const double Angle=(Index%4)*Circle*.25+(Index/4)*Circle*.125;
        return P+Dir(Angle)*.0435;
    }
    double Height(int Index)const{
        const double Interlock=std::sqrt(Square(Diameter)-Square(.087*std::sin(Circle/16.)));
        return -.366+double(Index/4)*Interlock;
    }
};
struct Edge {
    V A,B,D,Near,Far;
    double Inv=0.;
    int Face=-1;
    V Nearest(V P)const{return A+D*Unit((P-A).Dot(D)*Inv);}
    bool Around(V P)const{return P.X>=Near.X&&P.X<=Far.X&&P.Y>=Near.Y&&P.Y<=Far.Y;}
};
struct Hit {
    double T=9.;
    int Ball=-1,EdgeID=-1,Drop=-1;
    V Normal;
    bool Struck()const{return Ball>=0||EdgeID>=0||Drop>=0;}
};
inline double RayTo(V P,V D,V Center,double R){
    const V A=Center-P;
    const double U=A.Dot(D);
    if(U<=0.)return 99.;
    const double H=R*R-Square(A.Cross(D));
    return H>0.?std::max(0.,U-std::sqrt(H)):99.;
}
struct Table {
    std::array<Pocket,Sides> Wells{};
    std::array<Edge,Edges> Rubber{};
    int Number=0;
    Table(){
        for(int I=0;I<6;++I){
            const double SX=I<3?-1.:1.;
            const double SY=I%3-1.;
            const bool Side=I%3==1;
            const double Offset=Side?SideOffset:CornerOffset;
            const double Angle=Side?SideAngle:CornerAngle;
            // Each facing ends exactly on the circular cut at the rail backing.
            const double Reach=(Side?SideStart:CornerStart)-(Side?SideRound:CornerRound)
                *std::tan(.5*Angle)-JawDepth/std::tan(Angle);
            const double Bore=std::hypot(Reach+(Side?0.:Offset),JawDepth-Offset);
            Wells[I]={{SX*(HalfX+Offset),SY*(HalfY+CornerOffset)},Bore,Bore-.0155,Side};
        }
        // Six independent cushion sections. Each end is a circular nose
        // followed by a straight throat. Identical profile in billiards.py.
        for(int S:{-1,1}){
            const double F=double(S);
            Side({-HalfX+CornerStart,F*HalfY},{HalfX-CornerStart,F*HalfY},{0.,-F},false,false);
            Side({F*HalfX,-HalfY+CornerStart},{F*HalfX,-SideStart},{-F,0.},false,true);
            Side({F*HalfX,SideStart},{F*HalfX,HalfY-CornerStart},{-F,0.},true,false);
        }
    }
    void Line(V A,V B,int Face){
        const V D=B-A;
        Rubber[Number++]={A,B,D,{std::min(A.X,B.X)-Radius,std::min(A.Y,B.Y)-Radius},
            {std::max(A.X,B.X)+Radius,std::max(A.Y,B.Y)+Radius},1./D.Len2(),Face};
    }
    void Roll(V P,V Into,V End,bool SideJaw,int Face){
        const double Round=SideJaw?SideRound:CornerRound;
        const double Angle=SideJaw?SideAngle:CornerAngle;
        const V Root=P-Into*Round;
        V Prev=P;
        for(int J=1;J<=Cuts;++J){
            const double A=Angle*double(J)/double(Cuts);
            const V Next=Root+(Into*std::cos(A)+End*std::sin(A))*Round;
            Line(Prev,Next,Face);
            Prev=Next;
        }
        const V Along=End*std::cos(Angle)-Into*std::sin(Angle);
        const double Run=(JawDepth+(Prev-P).Dot(Into))/std::sin(Angle);
        Line(Prev,Prev+Along*Run,Face);
    }
    void Side(V A,V B,V Into,bool FirstSide,bool LastSide){
        const int I=Number/(JawN*2+1);
        const V Tangent=(B-A).Normalize();
        Line(A,B,I);Roll(A,Into,-Tangent,FirstSide,I);Roll(B,Into,Tangent,LastSide,I);
    }
    bool NearEdge(V P)const{
        return std::abs(P.X)>=HalfX-Radius || std::abs(P.Y)>=HalfY-Radius;
    }
    int Well(V P)const{
        const int I=(P.X>0.?3:0)+(P.Y<-.5*HalfY?0:P.Y>.5*HalfY?2:1);
        return (P-Wells[I].P).Len2()<Square(.103)?I:-1;
    }
    void Cast(Hit& H,V From,V Direction)const{
        for(int I=0;I<Number;++I){
            const auto& E=Rubber[I];
            const double A=RayTo(From,Direction,E.A,CushionReach);
            const double B=RayTo(From,Direction,E.B,CushionReach);
            double U=std::min(A,B);
            const V Normal=E.D.Turn()*std::sqrt(E.Inv);
            const double Dot=Normal.Dot(Direction);
            if(std::abs(Dot)>1.e-9){
                const double Z=(From-E.A).Dot(Normal);
                if(Dot*Z<0.){
                    const double T=std::max(0.,(std::copysign(CushionReach,Z)-Z)/Dot);
                    const double W=(From+Direction*T-E.A).Dot(E.D)*E.Inv;
                    if(W>=0.&&W<=1.)U=std::min(U,T);
                }
            }
            if(U<H.T){
                const V P=From+Direction*U;
                H={U,-1,I,-1,(P-E.Nearest(P)).Normalize()};
            }
        }
        for(int I=0;I<Sides;++I){
            const double T=RayTo(From,Direction,Wells[I].P,Wells[I].Commit);
            if(T<H.T)H={T,-1,-1,I,{}};
        }
    }
};
inline const Table& Shape(){static const Table Board;return Board;}
struct Ball {
    V P,Speed,Roll;
    double Side=0.,Z=Radius;
    Q Rotation;
    int Hole=-1,Layer=-1;
    V Entry;
    double Age=0.,Fall0=0.;
    bool Live()const{return Hole<0;}
    bool Falling()const{return Hole>=0&&Age<.485;}
    bool Busy()const{return Live()?(Speed.Len2()+Roll.Len2()+Side*Side>1.e-10):Falling();}
    double Energy()const{return .5*Kg*(Speed.Len2()+.4*(Roll.Len2()+Side*Side));}
    void Stop(){Speed=Roll={};Side=0.;}
    void Finish(){Stop();Z=Radius;Hole=Layer=-1;Age=0.;}
    void Slide(double Dt){
        if(!Busy())return;
        // Coulomb slip uses I=2/5 mr². Cancelling contact speed requires
        // 1/(1+5/2) of its linear magnitude, independent of the step size.
        const V Slip=Speed-Roll;
        const double Diff=Slip.Len();
        const double SlipTime=Diff/(3.5*1.901);
        if(Diff>1.e-9){
            const V J=Slip*(-std::min(1./3.5,1.901*Dt/Diff));
            Speed+=J;
            Roll-=J*2.5;
        }
        if(SlipTime<=Dt){
            const double Magnitude=Speed.Len();
            const double Slowing=(Dt-SlipTime)*(.154+.041*Magnitude);
            // On the sloping lip, don't discard a fresh gravity impulse as
            // cloth jitter. Static friction at the rim is handled in Ledge.
            if(Magnitude<=Slowing+(Z<Radius?0.:.0016))Speed={};
            else Speed*=1.-Slowing/Magnitude;
            Roll=Speed;
        }
        Side=TowardZero(Side,Dt*(Speed.Len2()<.0008?1.75:.415));
        if(Speed.Len2()+Roll.Len2()+Square(Side)<1.e-9)Stop();
        Rotation.Step(Roll,Side,Dt);
    }
    void Fall(double Dt){
        const auto& Basket=Shape().Wells[Hole];
        Age=std::min(.485,Age+Dt);
        const double End=Basket.Height(Layer);
        double U=Ease(Age/.080),Vary=Ease((Age-.118)/.067);
        P=(Entry*(1.-U)+Basket.P*U)*(1.-Vary)+Basket.Stack(Layer)*Vary;
        const double Elapsed=Age-.008;
        Z=std::max(End,Fall0-std::max(0.,Elapsed)*(.145+4.915*std::max(0.,Elapsed)));
        if(Z<=End){
            const double Touch=std::max(0.,Age-.008-(-.145+std::sqrt(.145*.145+19.66*(Fall0-End)))/9.83);
            Z+=.012*std::abs(std::sin(Touch*39.))*std::exp(-Touch*21.)*Unit((.485-Age)*10.);
        }
        Roll*=std::exp(-12.4*Dt);Side*=std::exp(-10.3*Dt);
        Rotation.Step(Roll,Side,Dt);
        if(!Falling()){Stop();Z=End;Rotation.Normalize();}
    }
};
struct Contact {
    // Accumulated per shot, not per render frame. Count one rail event
    // only after first ball contact, even when the event occurs in a rack.
    int First=-1,FirstDown=-1,Sunk=0,Rails=0,BallPairs=0,Events=0,BlackAt=-1;
    bool After=false,Scratch=false;
    void Rail(int I){
        if(First>=0){After=true;Rails|=1<<I;}
    }
    void Drop(int I,int Hole){
        Sunk|=1<<I;
        if(I==0)Scratch=true;
        else if(I==8)BlackAt=Hole;
        else if(FirstDown==-1)FirstDown=I;
        if(I!=0&&First>=0)After=true;
    }
    int RailObjects()const{
        int N=0;
        for(int I=1;I<Count;++I)N+=(Rails>>I)&1;
        return N;
    }
};
struct Pulse {
    int Kind=0,Index=-1;
    double Force=0.;
    V At;
};
// Small, fixed-size acoustic history. Physics runs much faster than the
// player status channel. Strikes that land in one video frame still have
// distinct times, positions and strengths. This never feeds back into contact.
struct CueTaps {
    struct Tap {
        Pulse Peak;
        uint32_t Tick=0;
        int Cluster=0;
    };
    std::array<Tap,4> Data{};
    uint32_t Ticks=0;
    int Used=0,Serial=0;
    static int Quantize(double Fraction,int MaxCode){
        return int(.5+Unit(Fraction)*MaxCode);
    }
    void Emit(const Pulse& Event){
        if(!(Event.Force>.012)||!std::isfinite(Event.Force)||!Event.At.Finite())return;
        if(Event.Kind==1||Event.Kind==2){
            for(int I=Used-1;I>=0;--I){
                auto& Prior=Data[I];
                const uint32_t Age=Ticks-Prior.Tick;
                if(Age>(Event.Kind==1?8u:13u))break;
                if(Prior.Peak.Kind!=Event.Kind||(Prior.Peak.At-Event.At).Len2()>.83)continue;
                Prior.Cluster=std::min(3,Prior.Cluster+1);
                if(Prior.Peak.Force<Event.Force)Prior.Peak=Event;
                return;
            }
        }
        if(Used==4){
            for(int I=0;I<3;++I)Data[I]=Data[I+1];
            --Used;
        }
        Data[Used++]={Event,Ticks,0};
        Serial=(Serial+1)&1048575;
    }
    int Pack(int I)const{
        const auto& A=Data[I];const auto& P=A.Peak;
        const uint32_t Age=Ticks-A.Tick;
        if(Age>=63u)return -1;
        // [cluster 2][age 6][kind 3][root energy 6][x 7][y 7].
        // Highest bit remains zero for transport through signed 32-bit JSON.
        const int X=Quantize(.5+P.At.X/1.42,127);
        const int Y=Quantize(.5+P.At.Y/2.70,127);
        const int Level=Quantize(std::sqrt(P.Force/9.),63);
        return (A.Cluster<<29)|(int(Age)<<23)|(P.Kind<<20)|(Level<<14)|(X<<7)|Y;
    }
    void Step(){
        ++Ticks;
        // Expire the samples themselves, including across the tick wrap.
        while(Used&&Ticks-Data[0].Tick>=63u){
            --Used;
            for(int I=0;I<Used;++I)Data[I]=Data[I+1];
        }
    }
};
// The preview and the solver use the same normal restitution and bounded
// tangential impulse. Spin is the sum of the two side surface speeds.
inline V BallImpulse(V Relative,V N,double Spin,double& JT){
    const double Approach=Relative.Dot(N);
    if(Approach>=0.){JT=0.;return {};}
    const double JN=-.5*(1.+.965-.003*std::min(-Approach,6.))*Approach;
    JT=Clamp(-(Relative.Dot(N.Turn())-Spin)/7.,-.047*JN,.047*JN);
    return N*JN+N.Turn()*JT;
}
#include "QilanRubber.inl"
struct Dynamics {
    CueTaps Taps;
    std::array<Ball,Count> Balls{};
    Contact Shot;
    std::array<int,Sides> Fill{};
    Pulse Sound;
    int Ticks=0,Frames=0;
    double Time=0.;
    void Effect(int Kind,int I,double Force,V P){
        ++Shot.Events;
        Taps.Emit({Kind,I,Force,P});
        if(Force>=Sound.Force)Sound={Kind,I,Force,P};
    }
    bool Busy()const{
        for(const auto& A:Balls)if(A.Busy())return true;
        return false;
    }
    int LiveMask()const{
        int M=0;
        for(int I=0;I<Count;++I)if(Balls[I].Live())M|=1<<I;
        return M;
    }
    Hit Cast(V P,V D,int Ignore,int AlsoIgnore=-1)const{
        Hit H;
        Shape().Cast(H,P,D);
        for(int I=0;I<Count;++I){
            const auto& A=Balls[I];
            if(I==Ignore||I==AlsoIgnore||!A.Live())continue;
            const double T=RayTo(P,D,A.P,Diameter);
            if(T<H.T)H={T,I,-1,-1,(P+D*T-A.P).Normalize()};
        }
        return H;
    }
    bool Legal(V P,int Ignore)const{
        if(!P.Finite()||std::abs(P.X)>HalfX-CushionReach-.0002||std::abs(P.Y)>HalfY-CushionReach-.0002)return false;
        for(int I=0;I<Count;++I)if(I!=Ignore&&Balls[I].Live()&&(P-Balls[I].P).Len2()<Square(Diameter+.00025))return false;
        return true;
    }
    void Pocket(int I,int N){
        auto& A=Balls[I];
        A.Hole=N;A.Layer=Fill[N]++;A.Age=0.;
        A.Entry=A.P;A.Fall0=A.Z;
        Shot.Drop(I,N);
        Effect(3,I,1.75+std::min(3.,A.Speed.Len()),A.P);
        A.Speed={};
    }
    void Lift(int I){
        auto& A=Balls[I];
        if(A.Live())return;
        const int Slot=A.Layer,N=A.Hole;
        --Fill[N];A.Finish();
        for(auto& B:Balls)if(B.Hole==N&&B.Layer>Slot){
            --B.Layer;
            B.P=Shape().Wells[N].Stack(B.Layer);B.Z=Shape().Wells[N].Height(B.Layer);
        }
    }
    // Gather the contact normals before applying any impulses. In a split
    // hit the two object balls must see the same incoming cue velocity.
    struct Batch {
        struct Pair {
            int I,J;
            double X,Y,Pad,Rest,Jx,Jy,Spin;
            int Bits;
        };
        Pair Hits[Count*(Count-1)/2];
        double Earliest[Count]{};
        int Used=0;
    };
    bool Gather(Batch& Set,int I,int J,const V* Travel,double Dt){
        auto& A=Balls[I];auto& B=Balls[J];
        const V D=B.P-A.P;
        const V Delta=Travel?Travel[J]-Travel[I]:V{};
        if(std::abs(D.X)>=Diameter+std::abs(Delta.X)||std::abs(D.Y)>=Diameter+std::abs(Delta.Y))return false;
        const double H=B.Z-A.Z;
        const double Len2=D.Len2(),Dist2=Len2+H*H;
        if(Dist2>=Square(Diameter)&&(!Travel||!A.Live()||!B.Live()))return false;
        const double Dist=std::sqrt(Len2);
        V N=Dist>1.e-10?D/Dist:V{.82,.57236352085};
        const double Pad=std::sqrt(std::max(0.,Square(Diameter)-H*H))-Dist;
        const bool Both=A.Live()&&B.Live();
        if(!Both){
            if(A.Live()==B.Live())return false;
            auto& C=A.Live()?A:B;
            const V Normal=A.Live()?-N:N;
            C.P+=Normal*Pad;
            const double Approach=C.Speed.Dot(Normal);
            if(Approach<0.)C.Speed-=Normal*(1.075*Approach);
            return true;
        }
        const V Relative=B.Speed-A.Speed;
        // Intersect the actual free-flight segment with the contact circle.
        // A late, already-overlapping normal can deflect a cut by >2 degrees.
        // Once either ball has hit something this substep, its straight
        // segment is no longer valid and the local overlap solver takes over.
        double Rest=0.;
        if(Travel){
            const double B0=D.Dot(Delta),C0=Dist2-Square(Diameter),A0=Delta.Len2();
            // A thin cut may pass the closest point, or even leave the
            // circle, in this step. Select the entry root in both cases.
            if((C0<0.||B0>0.)&&B0<A0&&(D-Delta).Len2()+H*H>=Square(Diameter)){
                const double Disc=B0*B0-A0*C0;
                if(Disc>A0*Square(Diameter)*1.e-12){
                    const double Root=std::sqrt(Disc);
                    const double Back=B0<0.?-C0/(Root-B0):(B0+Root)/A0;
                    const V At=(D-Delta*Back).Normalize();
                    if(Relative.Dot(At)<-1.e-8){N=At;Rest=Dt*Back;}
                }
            }
            if(Rest==0.&&C0>=0.)return false;
        }
        const bool Hit=Relative.Dot(N)<-1.e-8;
        Set.Hits[Set.Used++]={I,J,N.X,N.Y,Rest==0.?.5*Pad:0.,Rest,0.,0.,0.,(1<<I)|(1<<J)};
        if(Hit){
            Set.Earliest[I]=std::max(Set.Earliest[I],Rest);
            Set.Earliest[J]=std::max(Set.Earliest[J],Rest);
        }
        return Hit||Pad>.000002;
    }
    void Apply(Batch& Set,double Dt){
        if(!Set.Used)return;
        struct Change {
            V Shift,Delta,Extra;
            double Spin=0.,Factor=1.;
            int Links=0;
        };
        Change C[Count];
        // Numerical contact envelope, not an extra collision radius.
        constexpr double Window=.00012;
        if(Dt>Window&&Set.Used==1&&Set.Hits[0].Rest>0.&&Set.Hits[0].Rest<Window){
            // A split against two stationary balls can straddle a substep.
            // Stop at the first surface for the short remainder; process both
            // on the next pass, never giving an impulse across an open gap.
            const auto& P=Set.Hits[0];
            const bool First=Balls[P.I].Busy();
            auto& A=Balls[First?P.I:P.J];
            const auto& B=Balls[First?P.J:P.I];
            if(!B.Busy()&&A.Z==Radius&&B.Z==Radius&&A.Speed.Len2()>.01
                &&!Shape().NearEdge(A.P)&&Shape().Well(A.P)<0){
                const V Away=V{P.X,P.Y}*(First?-1.:1.);
                const V At=B.P+Away*Diameter;
                const V Path=A.Speed.Normalize();
                for(const auto& Q:Balls){
                    if(&Q==&A||&Q==&B||!Q.Live()||Q.Busy()||Q.Z!=Radius)continue;
                    const double T=RayTo(At,Path,Q.P,Diameter);
                    if(T>0.&&T<A.Speed.Len()*Window){
                        A.P=At+Away*1.e-10;
                        return;
                    }
                }
            }
        }
        int Active=0,Many=0,Mask=0;
        for(int K=0;K<Set.Used;++K){
            auto P=Set.Hits[K];
            const int I=P.I,J=P.J;
            const V N{P.X,P.Y};
            C[I].Shift-=N*P.Pad;C[J].Shift+=N*P.Pad;
            const auto& A=Balls[I];const auto& B=Balls[J];
            const V Relative=B.Speed-A.Speed;
            if(Relative.Dot(N)>=-1.e-8)continue;
            const double Lag=std::max(Set.Earliest[I],Set.Earliest[J])-P.Rest;
            if(Lag>=Window)continue;
            double JT;
            const V Impulse=BallImpulse(Relative,N,A.Side+B.Side,JT);
            P.Jx=Impulse.X;P.Jy=Impulse.Y;P.Spin=JT;
            C[I].Links|=1<<J;C[J].Links|=1<<I;
            Many|=Mask&P.Bits;Mask|=P.Bits;
            Set.Hits[Active++]=P;
        }
        // Simultaneous contacts see half the other impulses. Offset contacts
        // see more of the earlier one. Complementary weights count each cross
        // term exactly once when summing the work done by the impulses.
        if(Many){
            struct Trial {double X,Y,S;};
            Trial Next[Count*(Count-1)/2];
            for(int Iter=0;Iter<14;++Iter){
                double Error=0.;
                for(int K=0;K<Active;++K){
                    const auto& P=Set.Hits[K];
                    if(!(P.Bits&Many))continue;
                    const auto& A=Balls[P.I];const auto& B=Balls[P.J];
                    V R=B.Speed-A.Speed;
                    double S=A.Side+B.Side;
                    for(int L=0;L<Active;++L){
                        const auto& Q=Set.Hits[L];
                        if(K==L||!(Q.Bits&P.Bits))continue;
                        const double W=Ease(.5+.5*(Q.Rest-P.Rest)/Window);
                        const double Sign=(P.I==Q.I||P.J==Q.J)?1.:-1.;
                        R+=V{Q.Jx,Q.Jy}*(W*Sign);
                        S-=2.5*W*Q.Spin;
                    }
                    double T;
                    const V Impulse=BallImpulse(R,{P.X,P.Y},S,T);
                    Error=std::max(Error,Square(Impulse.X-P.Jx)+Square(Impulse.Y-P.Jy)+Square(T-P.Spin));
                    Next[K]={Impulse.X,Impulse.Y,T};
                }
                if(Error<1.e-20)break;
                for(int K=0;K<Active;++K){
                    auto& P=Set.Hits[K];
                    if(!(P.Bits&Many))continue;
                    P.Jx+=.75*(Next[K].X-P.Jx);
                    P.Jy+=.75*(Next[K].Y-P.Jy);
                    P.Spin+=.75*(Next[K].S-P.Spin);
                }
            }
        }
        for(int K=0;K<Active;++K){
            const auto& P=Set.Hits[K];
            auto& U=C[P.I];auto& W=C[P.J];
            const V Jv{P.Jx,P.Jy};
            U.Delta-=Jv;W.Delta+=Jv;
            U.Extra-=Jv*P.Rest;W.Extra+=Jv*P.Rest;
            U.Spin-=2.5*P.Spin;W.Spin-=2.5*P.Spin;
        }
        // Guard against unconverged tightly coupled contacts. Limit only
        // that connected set, in the mass metric, preserving net momentum.
        int Done=0;
        for(int I=0;I<Count;++I)if(((1<<I)&Many)&&!(Done&(1<<I))){
            int Group=1<<I,Prev;
            do{
                Prev=Group;
                for(int J=0;J<Count;++J)if(Group&(1<<J))Group|=C[J].Links;
            }while(Prev!=Group);
            Done|=Group;
            double Work=0.,Norm=0.;
            for(int J=0;J<Count;++J)if(Group&(1<<J)){
                const auto& D=C[J];const auto& A=Balls[J];
                Work+=A.Speed.Dot(D.Delta)+.4*A.Side*D.Spin;
                Norm+=D.Delta.Len2()+.4*Square(D.Spin);
            }
            if(Norm>1.e-20&&2.*Work+Norm>0.){
                const double Scale=Unit(-2.*Work/Norm);
                for(int J=0;J<Count;++J)if(Group&(1<<J))C[J].Factor=Scale;
            }
        }
        for(int I=0;I<Count;++I){
            auto& A=Balls[I];const auto& D=C[I];
            A.P+=D.Shift+D.Extra*D.Factor;
            A.Speed+=D.Delta*D.Factor;
            A.Side+=D.Spin*D.Factor;
        }
        double FirstRest=-1.;
        int Candidate=-1;
        for(int K=0;K<Active;++K){
            const auto& P=Set.Hits[K];
            const double F=(P.X*P.Jx+P.Y*P.Jy)*C[P.I].Factor;
            if(F>0.&&(P.I==0||P.J==0)&&P.Rest>FirstRest+1.e-9){
                FirstRest=P.Rest;Candidate=P.I==0?P.J:P.I;
            }
            if(F>.009){++Shot.BallPairs;Effect(1,P.I,F,Balls[P.I].P);}
        }
        if(Shot.First<0&&Candidate>=0)Shot.First=Candidate;
    }
    bool ResolvePair(int I,int J,const V* Travel=nullptr,double Dt=0.){
        Batch Set;
        const bool Hit=Gather(Set,I,J,Travel,Dt);
        Apply(Set,Dt);
        return Hit;
    }
    bool Cushion(int I,const V* Travel=nullptr,double Dt=0.){
        auto& A=Balls[I];const auto& Board=Shape();
        if(!Board.NearEdge(A.P))return false;
        // In an unimpeded step, find the exact impact point. The original
        // speed can be gone after a squeeze or a kinematic correction. In
        // that case use only the measured overlap, with no second advance.
        const V M=Travel?Travel[I]:V{};
        const double Walk2=M.Len2();
        const double Range2=Square(CushionReach);
        double Best=Range2+.251*Walk2;V Gap;
        bool Found=false;
        for(const auto& E:Board.Rubber){
            if(!E.Around(A.P))continue;
            const V D=A.P-E.Nearest(A.P);
            if(D.Len2()<Best){Best=D.Len2();Gap=D;Found=true;}
        }
        if(!Found||Best<1.e-20)return false;
        const double Dist=std::sqrt(Best);
        V N=Gap/Dist;
        double Rest=0.;
        bool Crossed=false;
        if(Walk2>1.e-18){
            const double Span=std::sqrt(Walk2);
            const V From=A.P-M,Direction=M/Span;
            Hit HitAt;HitAt.T=Span+1.e-11;
            Board.Cast(HitAt,From,Direction);
            if(HitAt.EdgeID>=0&&HitAt.Normal.Dot(A.Speed)<-.000001){
                const auto& EdgeAt=Board.Rubber[HitAt.EdgeID];
                if((From-EdgeAt.Nearest(From)).Len2()+1.e-12>=Range2){
                    const double Delay=Unit(HitAt.T/Span);
                    N=HitAt.Normal;A.P=From+M*Delay;Rest=Dt*(1.-Delay);
                    Crossed=true;
                }
            }
        }
        if(!Crossed){
            if(Best>=Range2)return false;
            A.P+=N*(CushionReach-Dist);
        }
        const double Speed=A.Speed.Dot(N);
        if(Speed<-.000001){
            const auto Bounce=Rebound::Solve(A.Speed,N,A.Roll,A.Side);
            const double JN=Bounce.Speed.Dot(N)-Speed;
            A.Speed=Bounce.Speed;A.Side=Bounce.Side;A.Roll=Bounce.Roll;
            // A quiet rebound still satisfies the rail rule.
            Shot.Rail(I);
            if(JN>.01)Effect(2,I,JN*.57,A.P);
            A.P+=A.Speed*Rest;
            return true;
        }
        return CushionReach-Dist>.000002;
    }
    // A pair can bridge a narrow throat. Admit rest only when both jaws
    // actually touch, each jaw and the shared ball contact can support the
    // local slope, and the two required mutual loads agree within the bed's
    // rolling resistance. No persistent lock: re-check every substep.
    bool HasSupport(int I)const{
        const auto& A=Balls[I];
        const auto Quiet=[](const Ball& Q){
            return Q.Live()&&Q.Speed.Len2()+Q.Roll.Len2()+Square(Q.Side)<=Square(.004);
        };
        if(!Quiet(A))return false;
        const auto& Board=Shape();
        const int N=Board.Well(A.P);
        if(N<0)return false;
        const auto& W=Board.Wells[N];
        constexpr double ContactSlop=.00002;
        const double Width=W.Mouth-W.Commit;
        const auto Reaction=[&](V P,V Pair,double& Load,double& Margin){
            const V Out=P-W.P;const double L=Out.Len();
            if(L<=W.Commit||L>=W.Mouth)return false;
            V Jaw;double Best=Square(CushionReach+ContactSlop);
            for(const auto& E:Board.Rubber)if(E.Around(P)){
                const V D=P-E.Nearest(P);
                if(D.Len2()<Best){Best=D.Len2();Jaw=D;}
            }
            if(Best<Square(CushionReach-ContactSlop)||Best>=Square(CushionReach+ContactSlop))return false;
            Jaw=Jaw.Normalize();
            const double Span=Jaw.Cross(Pair);
            if(std::abs(Span)<1.e-5||Out.Cross(Pair)*Span<=0.)return false;
            const V Gravity=Out*(2.*.0035*9.81*(W.Mouth-L)/(L*Width*Width));
            Load=Jaw.Cross(Gravity)/Span;
            Margin=1.4*.154/std::abs(Span);
            return Load>0.;
        };
        for(const auto& B:Balls)if(&A!=&B&&Quiet(B)){
            const V Gap=A.P-B.P;
            if(std::abs(Gap.Len2()+Square(A.Z-B.Z)-Square(Diameter))>2.*Diameter*ContactSlop)continue;
            const V Pair=Gap.Normalize();
            double LoadA,LoadB,MarginA,MarginB;
            if(Reaction(A.P,Pair,LoadA,MarginA)&&Reaction(B.P,-Pair,LoadB,MarginB)
                &&std::abs(LoadA-LoadB)<=MarginA+MarginB)return true;
        }
        return false;
    }
    void Ledge(int I,double Dt){AdvanceLip(I,Dt,HasSupport(I));}
    void AdvanceLip(int I,double Dt,bool Supported){
        auto& A=Balls[I];
        constexpr double Depth=.0035;
        const double PriorZ=A.Z;
        A.Z=Radius;
        const int N=Shape().Well(A.P);
        if(N<0)return;
        const auto& B=Shape().Wells[N];
        const V D=B.P-A.P;const double L=D.Len();
        if(L<B.Commit){
            // A ball entering a busy throat waits on its lip until one
            // diameter of drop is available. Preserve the tangential motion.
            for(const auto& Leader:Balls)if(Leader.Hole==N&&Leader.Age<.115){
                const V Out=-D.Normalize();
                A.P=B.P+Out*(B.Commit+.0001);
                A.Speed-=Out*std::min(0.,A.Speed.Dot(Out));
                A.Z=Radius-.00337;
                return;
            }
            A.Z=Radius-Depth;
            Pocket(I,N);
        }else if(L<B.Mouth||PriorZ<Radius){
            // Tipping over the leather-lined drop. A grazing shot may
            // still cut out, a stationary ball protruding far enough falls.
            const double Width=B.Mouth-B.Commit;
            const double Sag=Unit((B.Mouth-L)/Width);
            A.Z=Radius-Depth*Sag*Sag;
            if(Supported){A.Stop();return;}
            // Match the potential of the rendered lip. Average its gradient
            // over the last step, including the final step out of the well.
            const double Prior=std::sqrt(Unit((Radius-PriorZ)/Depth));
            const double Slope=2.*Depth*9.81/Width;
            // A sphere rolling without slip has effective mass 1.4 m.
            // A resting ball just brushing the lip stays put if the slope
            // cannot overcome rolling resistance. A deeper ball tips in.
            if(Slope*Sag<=1.4*.154&&A.Speed.Len2()+A.Roll.Len2()<1.e-10){
                A.Speed=A.Roll={};return;
            }
            A.Speed+=D*(.5*Slope*(Prior+Sag)*Dt/L);
        }
    }
    // Height changes after the main impulses: a trailing ball can descend
    // onto the previous one. Solve just the remaining geometric constraints
    // around that throat, with no extra bounce, gravity or scoring event.
    void SeatMouth(){
        const auto& TableAt=Shape();
        int Near=0,Present=0;
        for(int I=0;I<Count;++I){
            const auto& A=Balls[I];
            if(A.Live()||A.Falling())Present|=1<<I;
            if(A.Live()&&TableAt.Well(A.P)>=0)Near|=1<<I;
        }
        if(!Near||(Present&(Present-1))==0)return;
        constexpr double Slop=.00000015;
        for(int Iter=0;Iter<112;++Iter){
            V Displace[Count]{};
            int Active=0;
            for(int I=0;I<Count;++I){
                if(!(Present&(1<<I)))continue;
                for(int J=I+1;J<Count;++J){
                    const int Pair=(1<<I)|(1<<J);
                    if(!(Near&Pair)||!(Present&(1<<J)))continue;
                    const auto& A=Balls[I];const auto& B=Balls[J];
                    const V D=B.P-A.P;
                    if(std::abs(D.X)>=Diameter||std::abs(D.Y)>=Diameter)continue;
                    const double H=B.Z-A.Z,L2=D.Len2();
                    if(L2+H*H>=Square(Diameter-Slop)||L2<1.e-16)continue;
                    const double R=std::sqrt(Square(Diameter)-H*H);
                    const V Offset=D*((R/std::sqrt(L2)-1.)*(A.Live()&&B.Live()?.5:1.));
                    // Falling balls are already inside a constrained chute.
                    if(A.Live()){Displace[I]-=Offset;Active|=1<<I;}
                    if(B.Live()){Displace[J]+=Offset;Active|=1<<J;}
                }
            }
            if(!Active)break;
            Near|=Active;
            for(int I=0;I<Count;++I)if(Active&(1<<I)){
                auto& A=Balls[I];A.P+=Displace[I];
                double Best=Square(CushionReach);V Sep;
                for(const auto& E:TableAt.Rubber)if(E.Around(A.P)){
                    const V Gap=A.P-E.Nearest(A.P);
                    if(Gap.Len2()<Best){Best=Gap.Len2();Sep=Gap;}
                }
                if(Best<Square(CushionReach)&&Best>1.e-14)
                    A.P+=Sep*(CushionReach/std::sqrt(Best)-1.);
                const int SideAt=TableAt.Well(A.P);
                if(SideAt<0){A.Z=Radius;continue;}
                const auto& WellAt=TableAt.Wells[SideAt];
                const V To=A.P-WellAt.P;
                double L=To.Len();
                if(L<WellAt.Commit){
                    // Commit any new entry in the regular next step. Respect
                    // the existing one-ball-at-a-time clearance meanwhile.
                    for(const auto& Prior:Balls)if(Prior.Hole==SideAt&&Prior.Age<.115){
                        L=WellAt.Commit+.0001;
                        A.P=WellAt.P+To.Normalize()*L;break;
                    }
                }
                const double U=Unit((WellAt.Mouth-L)/(WellAt.Mouth-WellAt.Commit));
                A.Z=Radius-.0035*U*U;
            }
        }
    }
    void Step(double Dt){
        // Bound each displacement to < 0.093 ball radii. This keeps fast
        // cut shots from tunnelling and tightly packed racks in contact.
        double Peak=0.;
        for(const auto& A:Balls)if(A.Live())Peak=std::max(Peak,A.Speed.Len2());
        const int Sub=std::clamp(int(std::ceil(std::sqrt(Peak)*Dt/.00262)),1,14);
        const double Ds=Dt/Sub;
        for(int Pass=0;Pass<Sub;++Pass){
            V Travel[Count]{};
            int Changed=0;
            for(int I=0;I<Count;++I){
                auto& A=Balls[I];
                if(!A.Live()){if(A.Falling())A.Fall(Ds);continue;}
                if(!A.Busy())continue;
                Travel[I]=A.Speed*Ds;
                A.P+=Travel[I];
                A.Slide(Ds);
            }
            for(int Iter=0;Iter<10;++Iter){
                bool Again=false;
                const int Prior=Changed;
                Batch Set;
                for(int I=0;I<Count;++I){
                    if(!Balls[I].Live()&&!Balls[I].Falling())continue;
                    for(int J=I+1;J<Count;++J){
                        if(!Balls[J].Live()&&!Balls[J].Falling())continue;
                        const int Pair=(1<<I)|(1<<J);
                        if(Gather(Set,I,J,(Prior&Pair)?nullptr:Travel,Ds)){Changed|=Pair;Again=true;}
                    }
                }
                Apply(Set,Ds);
                for(int I=0;I<Count;++I)if(Balls[I].Live()&&Cushion(I,(Changed&(1<<I))?nullptr:Travel,Ds)){Changed|=1<<I;Again=true;}
                if(!Again)break;
            }
            // All support queries see the same post-contact velocities.
            int Supported=0;
            for(int I=0;I<Count;++I)if(Balls[I].Z<Radius&&Balls[I].Live()&&HasSupport(I))Supported|=1<<I;
            for(int I=0;I<Count;++I)if(Balls[I].Live())AdvanceLip(I,Ds,(Supported&(1<<I))!=0);
            SeatMouth();
        }
        Time+=Dt;
        if((++Ticks&63)==0)for(auto& A:Balls)A.Rotation.Normalize();
        ++Frames;
    }
};
} // QSlate
