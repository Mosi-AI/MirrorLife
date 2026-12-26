#pragma once
#include <cmath>

// Rigid-link transforms in centimetres and XYZW. The deposited Go2 fit uses
// both the leg's moulded rubber collar and the separate toe. No stride clock.
namespace QFootfalls56 {
struct FPawPoint { double X,Y,Z; };
#include "QilanSupport56.inl"
inline constexpr double MeadowCm=-7.;
struct FMark {
    unsigned int Serial;
    int Foot;
    double X,Y,Z,Strength,At;
};
struct FTrack {
    struct FToe {
        bool Lifted=false;
        double Prior=0.,Peak=0.;
    };
    FToe Toes[4]{};
    FMark Ring[6]{};
    int Cursor=0,Previous=-1,Batch=0;
    unsigned int Serial=0;
    double LastTick=0.,FirstOfBatch=0.,Sent=-1.,BrushSpeed=0.;
    static constexpr int Size=6;
    void Reset(){
        Previous=-1;Batch=0;Cursor=0;Sent=-1.;
        for(auto& T:Toes)T=FToe{};
        for(auto& H:Ring)H=FMark{};
    }
    void Suspend(){
        if(Previous>=0)Reset();
        BrushSpeed=0.;
    }
    bool Brush(double Speed){
        const bool Was=BrushSpeed>.05;
        BrushSpeed=Speed>0. && Speed<=27.81?Speed:0.;
        return Was!=(BrushSpeed>.05);
    }
    template<int N>
    static void Lowest(FPawPoint& Floor,const float* P,const FPawPoint(&Vertices)[N]){
        const double X=P[3],Y=P[4],Z=P[5],W=P[6];
        const double K=2./(X*X+Y*Y+Z*Z+W*W);
        const double A=K*(X*Z-W*Y),B=K*(Y*Z+W*X),C=1.-K*(X*X+Y*Y);
        for(const FPawPoint& V:Vertices){
            const double H=P[2]+A*V.X+B*V.Y+C*V.Z;
            if(H<Floor.Z){
                Floor.Z=H;
                Floor.X=P[0]+(1.-K*(Y*Y+Z*Z))*V.X+K*(X*Y-Z*W)*V.Y+K*(X*Z+Y*W)*V.Z;
                Floor.Y=P[1]+K*(X*Y+Z*W)*V.X+(1.-K*(X*X+Z*Z))*V.Y+K*(Y*Z-X*W)*V.Z;
            }
        }
    }
    void Sample(const float* Frame,double At,bool Prime){
        for(int I=0;I<4;++I){
            const float* Pad=Frame+(I+1)*4*7;
            FPawPoint Sole={0.,0.,1.e7};
            Lowest(Sole,Pad,Rubber);
            if(I%2==0)Lowest(Sole,Pad-7,CollarA);
            else Lowest(Sole,Pad-7,CollarB);
            auto& Toe=Toes[I];
            const double Gap=Sole.Z-MeadowCm;
            if(Gap>.45)Toe.Lifted=true;
            if(!Prime && Toe.Lifted){
                // The IK rests at zero vertical speed. Use the preceding fall
                // speed as a mix estimate, not a measured force.
                const double Approach=(Toe.Prior-Gap)*60.;
                if(Approach>Toe.Peak)Toe.Peak=Approach;
                if(Gap<=0. && Approach>0.){
                    const double Level=.16+.84*(Toe.Peak>155.?1.:Toe.Peak/155.);
                    if(++Serial==0)++Serial;
                    Ring[Cursor]=FMark{Serial,I,Sole.X,Sole.Y,MeadowCm,Level,At};
                    Cursor=(Cursor+1)%Size;
                    if(!Batch)FirstOfBatch=At;
                    ++Batch;
                    Toe.Lifted=false;Toe.Peak=0.;
                }
            }
            Toe.Prior=Gap;
        }
    }
    // Consume every sampled pose crossed by FRobotRig::Pose, even when
    // rendering at lower frame rates. The public rig clamps each step to .12s.
    bool Advance(const float* Motion,int Count,int Parts,int Hz,double Seconds,double Now){
        if(!Motion || Count!=2353 || Parts!=17 || Hz!=60 || !(Seconds>=0. && Seconds*Hz<Count)){
            Reset();return false;
        }
        constexpr int Stride=17*7;
        const double U=Seconds*Hz;
        const int Here=int(U);
        const int Steps=(Here-Previous+Count)%Count;
        if(Previous<0 || Steps>8 || Now<LastTick || Now-LastTick>.28){
            Reset();
            Sample(Motion+Here*Stride,Now,true);
        }else{
            for(int N=1;N<=Steps;++N){
                const double Age=(Steps-N+(U-Here))/Hz;
                Sample(Motion+((Previous+N)%Count)*Stride,Now-Age,false);
            }
        }
        Previous=Here;LastTick=Now;
        // Pair diagonal contacts for transport only. Each foot retains its
        // distinct position, timestamp and id in the ring.
        if(Batch && (Batch>=2 || Now-FirstOfBatch>=.020) && Now-Sent>=.086){
            Batch=0;Sent=Now;return true;
        }
        return false;
    }
    template<class Sink>
    void Read(double Now,Sink Append)const{
        for(int I=0;I<Size;++I){
            const auto& H=Ring[(Cursor+I)%Size];
            const double Age=Now-H.At;
            if(H.Serial && Age>=0. && Age<=.28)Append(H,int(Age*1000.+.5));
        }
    }
};
}
