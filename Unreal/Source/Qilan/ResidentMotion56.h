#pragma once
#include <cmath>

// The audio control stream carries no sound. All rates are measured after
// the visible pose, in cm and rad/s. No controller runs when there is no
// listener. Ankle covers, held props and fixed jaws have no independent drive.
namespace QJoint56 {
inline double Sq(double X){return X*X;}
inline double Min(double X,double Y){return X<Y?X:Y;}
inline double Max(double X,double Y){return X>Y?X:Y;}
struct FPart {
    double X=0.,Y=0.,Z=0.,I=0.,J=0.,K=0.,W=1.;
    static FPart Read(const float* T){return {T[0],T[1],T[2],T[3],T[4],T[5],T[6]};}
    FPart Local(const FPart& P)const{
        // Parent conjugate times child. Translation cancels for rotational joints.
        return {X,Y,Z,P.W*I-P.I*W-P.J*K+P.K*J,P.W*J+P.I*K-P.J*W-P.K*I,
            P.W*K-P.I*J+P.J*I-P.K*W,P.W*W+P.I*I+P.J*J+P.K*K};
    }
    double Dot(const FPart& B)const{return I*B.I+J*B.J+K*B.K+W*B.W;}
    double Angle(const FPart& B)const{
        // Stable at q and -q and for nearly identical single-precision keys.
        const double N=Dot(*this)*B.Dot(B);
        if(N<1.e-12)return 0.;
        const double S=1.-Sq(Dot(B))/N;
        return S<1.e-12?0.:2.*std::asin(std::sqrt(Min(S,1.)));
    }
    double Distance(const FPart& B)const{return std::sqrt(Sq(X-B.X)+Sq(Y-B.Y)+Sq(Z-B.Z));}
};
struct FBand {
    double X=0.,Y=0.,Z=0.,Sum=0.,Mass=0.;
    int Gain=0;
    void Add(const FPart& P,double V,double Weight=1.){
        if(!std::isfinite(V) || V<0. || V>120.)return;
        const double E=V*V*Weight;
        X+=P.X*E;Y+=P.Y*E;Z+=P.Z*E;Sum+=E;Mass+=Weight;
    }
    void Set(double Gate,double Limit){
        const double V=Mass>0.?std::sqrt(Sum/Mass):0.;
        if(!(V>Gate) || !(Sum>0.))return;
        X/=Sum;Y/=Sum;Z/=Sum;
        if(!std::isfinite(X+Y+Z))return;
        Gain=int(.5+255.*Min(1.,(V-Gate)/(Limit-Gate)));
    }
};
struct FTrack {
    FBand Channels[8]{};
    FPart Prior[8]{};
    bool Primed=false;
    int Active=0;
    void Clear(){for(auto& C:Channels)C=FBand{};Active=0;}
    void Reset(){Primed=false;Clear();}
    void Seal(){
        for(int I=0;I<8;++I)if(Channels[I].Gain>0)Active|=1<<I;
    }
    void Baked(bool Dog,const float* Rows,int Count,int Links,int Rate,double Time,double Dt){
        Clear();
        if(!Rows || Links!=(Dog?17:46) || Count<12 || (Rate!=30 && Rate!=60) ||
           !(Dt>1.e-5 && Dt<=.121) || !std::isfinite(Time)){Primed=false;return;}
        if(!Primed){Primed=true;return;}
        // Integrate the part of each source key crossed, including the seam.
        // Squared energy captures a reversal even if start and end poses match.
        const double Last=Time*Rate,Start=Last-Dt*Rate;
        for(int N=int(std::floor(Start));double(N)<Last;++N){
            const double Share=Min(Last,N+1.)-Max(Start,N);
            if(Share<1.e-7)continue;
            const float* A=Rows+7*Links*((N+Count)%Count);
            const float* B=Rows+7*Links*((N+1+Count)%Count);
            const auto Measure=[&](int Bus,int Parent,int Child){
                const auto P=FPart::Read(B+7*Child);
                const auto U=FPart::Read(A+7*Child).Local(FPart::Read(A+7*Parent));
                const auto V=P.Local(FPart::Read(B+7*Parent));
                Channels[Bus].Add(P,Rate*U.Angle(V),Share);
            };
            if(Dog){
                for(int Leg=0;Leg<4;++Leg){
                    const int Hip=1+4*Leg,Group=1+Leg/2;
                    Measure(Group,0,Hip);Measure(Group,Hip,Hip+1);Measure(Group,Hip+1,Hip+2);
                }
                const auto A0=FPart::Read(A),B0=FPart::Read(B);
                Channels[0].Add(B0,Rate*(A0.Distance(B0)*.009+.26*A0.Angle(B0)),Share);
            }else{
                Measure(0,1,14);Measure(0,14,15);Measure(0,15,0);
                for(int Side=0;Side<2;++Side){
                    const int First=16+7*Side,Hand=First+6,Tip=Side==0?38:30,Bus=1+3*Side;
                    Measure(Bus,0,First);Measure(Bus,First,First+1);Measure(Bus,First+1,First+2);
                    for(int I=First+3;I<=Hand;++I)Measure(Bus+1,I-1,I);
                    Measure(Bus+2,Hand,Tip);Measure(Bus+2,Tip,Tip+1);
                    Measure(Bus+2,Hand,Tip+2);Measure(Bus+2,Tip+2,Tip+3);
                    Measure(Bus+2,Hand,Tip+4);Measure(Bus+2,Tip+4,Tip+5);Measure(Bus+2,Tip+5,Tip+6);
                }
            }
        }
        if(Dog){
            Channels[0].Set(.09,1.4);
            Channels[1].Set(.2,7.7);Channels[2].Set(.2,7.7);
        }else{
            Channels[0].Set(.039,.122);
            for(int Bus=1;Bus<=4;Bus+=3){
                Channels[Bus].Set(.051,1.36);Channels[Bus+1].Set(.051,1.05);Channels[Bus+2].Set(.020,.275);
            }
        }
        Seal();
    }
    // Both court players are runtime IK, not the kitchen's baked motion.
    // Root, knee, torso, working shoulder, elbow, fixed grip on wrist,
    // spare shoulder and head. A rigid wrist roll never opens the gripper.
    inline static constexpr int CourtIndices[8]={34,32,31,26,24,21,13,28};
    void Court(const FPart (&Now)[8],double Dt){
        Clear();
        if(Primed && Dt>1.e-5 && Dt<=.121 && Now[0].Distance(Prior[0])<65. &&
           Now[5].Distance(Prior[5])<Max(28.,1400.*Dt)){
            const auto Rate=[&](int Parent,int Child){
                return Now[Child].Local(Now[Parent]).Angle(Prior[Child].Local(Prior[Parent]))/Dt;
            };
            const double Base=Now[0].Distance(Prior[0])/Dt;
            Channels[0].Add(Now[2],Max(Rate(0,1),Rate(1,2)));
            Channels[5].Add(Now[0],Min(1.92,Base*.01));Channels[5].Set(.025,1.6);
            Channels[0].Set(.046,2.55);
            Channels[1].Add(Now[3],Rate(2,3));Channels[1].Set(.061,5.);
            Channels[2].Add(Now[4],Rate(3,4));Channels[2].Set(.075,3.5);
            Channels[3].Add(Now[5],Rate(4,5));Channels[3].Set(.09,7.);
            Channels[4].Add(Now[6],Rate(2,6));Channels[4].Set(.066,.76);
            Channels[7].Add(Now[7],Rate(2,7));Channels[7].Set(.18,2.1);
        }
        for(int I=0;I<8;++I)Prior[I]=Now[I];
        Primed=true;Seal();
    }
};
}
