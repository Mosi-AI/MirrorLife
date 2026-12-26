#pragma once
// Fixed step, conservative free surface. No rendering or UE types in this file:
// the same implementation is also exercised in Studio/hydraulics.cpp.
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <cstdint>

namespace QLiquid
{
constexpr float Dt=1.f/120.f, Gravity=9.81f;
template<typename T> inline T Bound(T X,T A,T B){return X<A?A:X>B?B:X;}
struct Readout
{
    float Height=0.f,DX=0.f,DY=0.f,Velocity=0.f,Depth=0.f,Curve=0.f;
};
struct Field
{
    int W=0,H=0,Active=0;
    float X0=0,Y0=0,Level=0,Dx=1,InvDx=1,Time=0,LastPeak=0;
    std::vector<float> Surface,Old,Depth,East,South,Keep;
    std::vector<int> Wet;
    bool Setup(int Width,int Height,float X,float Y,float Z,float Spacing,const float* Bed)
    {
        W=Width;H=Height;X0=X;Y0=Y;Level=Z;Dx=Spacing;
        if(W<5||H<5||W>1024||H>1024||Dx<.005f||!Bed)return false;
        InvDx=1.f/Dx;
        const int Count=W*H;
        Wet.clear();Wet.reserve(Count);
        Surface.assign(Count,0);Old.assign(Count,0);Depth.resize(Count);
        East.assign(Count,0);South.assign(Count,0);Keep.assign(Count,0);
        const float Gain=Gravity*Dt*Dt*InvDx*InvDx;
        for(int I=0;I<Count;++I)
        {
            float D=Bed[2*I];
            if(!std::isfinite(D)||D<0.f || D*Gain>=.46f)return false;
            Depth[I]=D;
            if(D<=0)continue;
            if(I<W || I>=Count-W || I%W==0 || I%W==W-1)return false;
            Keep[I]=std::exp(-Bound(Bed[I*2+1],.05f,30.f)*Dt);
            Wet.push_back(I);
        }
        Active=int(Wet.size());
        if(!Active)return false;
        // Shared face transmissivity. Zero flux at a closed wall. A shelf or a
        // shallow lip slows the front before the reflected wave returns.
        for(const int I:Wet)
        {
            East[I]=2*Gain*Depth[I]*Depth[I+1]/(Depth[I]+Depth[I+1]);
            South[I]=2*Gain*Depth[I]*Depth[I+W]/(Depth[I]+Depth[I+W]);
        }
        Time=LastPeak=0;
        return true;
    }
    void Clear()
    {
        std::fill(Surface.begin(),Surface.end(),0.f);
        std::fill(Old.begin(),Old.end(),0.f);
        Time=LastPeak=0;
    }
    int Node(float X,float Y) const
    {
        float U=(X-X0)*InvDx,V=(Y-Y0)*InvDx;
        if(U<.5f||V<.5f||U>W-1.5f||V>H-1.5f)return -1;
        int I=int(U+.5f)+int(V+.5f)*W;
        return Depth[I]>.0001f?I:-1;
    }
    Readout Query(float X,float Y) const
    {
        Readout Out;
        const float U=(X-X0)*InvDx,V=(Y-Y0)*InvDx;
        if(U<.5f||V<.5f||U>W-1.5f||V>H-1.5f)return Out;
        const int J=int(U)+int(V)*W;
        float Total=0;
        const float X1=U-int(U),Y1=V-int(V);
        for(int B=0;B<2;++B)
        for(int A=0;A<2;++A)
        {
            const int I=J+B*W+A;
            if(Depth[I]<=0.f)continue;
            const float T=(B?Y1:1-Y1)*(A?X1:1-X1);
            const float C=Surface[I];
            const float E=Depth[I+1]>0?Surface[I+1]:C;
            const float L=Depth[I-1]>0?Surface[I-1]:C;
            const float S=Depth[I+W]>0?Surface[I+W]:C;
            const float N=Depth[I-W]>0?Surface[I-W]:C;
            Out.Height+=C*T;Out.Depth+=Depth[I]*T;
            Out.DX+=(E-L)*T;Out.DY+=(S-N)*T;
            Out.Velocity+=(C-Old[I])*T;
            Out.Curve+=(L+E+S+N-4*C)*T;
            Total+=T;
        }
        if(Total>.0001f)
        {
            Out.Height/=Total;Out.Depth/=Total;
            Out.DX*=.5f*InvDx/Total;Out.DY*=.5f*InvDx/Total;
            Out.Velocity/=Dt*Total;
            Out.Curve*=InvDx*InvDx/Total;
        }
        return Out;
    }
    // Volume-neutral impulse. Project pressure over the wet region only, also
    // when the impact footprint straddles a pier or the edge of the basin.
    bool Push(float X,float Y,float Radius,float Speed)
    {
        if(Node(X,Y)<0 || std::abs(Speed)<1.e-7f)return false;
        const float U=(X-X0)*InvDx,V=(Y-Y0)*InvDx;
        const float R=Bound(Radius*InvDx,1.54f,9.f);
        const int Span=int(2.4f*R)+1;
        const int X1=Bound(int(U)-Span,1,W-2),X2=Bound(int(U)+Span,1,W-2);
        const int Y1=Bound(int(V)-Span,1,H-2),Y2=Bound(int(V)+Span,1,H-2);
        float A=0.f,B=0.f;
        for(int J=Y1;J<=Y2;++J)
        for(int I=X1;I<=X2;++I)
        {
            if(Depth[J*W+I]<=0)continue;
            const float S=((I-U)*(I-U)+(J-V)*(J-V))/(R*R*5.76f);
            if(S>=1.f)continue;
            const float Weight=(1-S)*(1-S)*(1-S);
            A+=Weight;B+=Weight*S;
        }
        if(B<1.e-6f)return false;
        const float K=A/B;
        const float Change=Bound(Speed,-2.3f,2.3f)*Dt;
        for(int J=Y1;J<=Y2;++J)
        for(int I=X1;I<=X2;++I)
        {
            const int P=J*W+I;
            if(Depth[P]<=0)continue;
            const float S=((I-U)*(I-U)+(J-V)*(J-V))/(R*R*5.76f);
            if(S>=1.f)continue;
            Old[P]-=Change*(1-S)*(1-S)*(1-S)*(1.f-K*S);
        }
        return true;
    }
    void Step()
    {
        // Second order time update of eta_tt = div(g d grad eta) - gamma eta_t.
        // All face products use the previous complete surface. Old is reused for
        // the new state to avoid allocation and to retain the physical velocity.
        float Sum=0.f,Peak=0.f;
        for(const int I:Wet)
        {
            const float C=Surface[I];
            float Lap=East[I]*(Surface[I+1]-C)+East[I-1]*(Surface[I-1]-C)
                    +South[I]*(Surface[I+W]-C)+South[I-W]*(Surface[I-W]-C);
            float StepSize=(C-Old[I])*Keep[I]+Lap;
            const float Next=Bound(C+StepSize,-.052f,.052f);
            Old[I]=Next;
            Sum+=Next;
            Peak=std::max(Peak,std::abs(Next));
        }
        // Compensate for volume lost by spatially varying bank drag.
        const float Bias=Sum/Active;
        for(const int I:Wet)Old[I]-=Bias;
        Surface.swap(Old);LastPeak=Peak;Time+=Dt;
    }
};
}

namespace QLiquid
{
// Pneumatic tube. Integrate the circular cross-section below the local
// waterline at 16 azimuths. The submerged areas set the buoyant force and
// both torques. Only inertia includes entrained water, never the weight.
struct FloatRing
{
    static constexpr float Radius=.346f,Tube=.118f,Mass=1.32f,Tau=6.28318530718f;
    static constexpr int Samples=16;
    float X=10.886f,Y=30.981f,Z=.108f,VX=0,VY=0,VZ=0;
    float SlopeX=0,SlopeY=0,SpinX=0,SpinY=0,Yaw=-.43633f,Spin=0;
    float Lift=0,Net=0;
    static float Area(float H)
    {
        H=Bound(H,-Tube,Tube);
        return Tube*Tube*std::acos(-H/Tube)+H*std::sqrt(Tube*Tube-H*H);
    }
    void Tap(float DX,float DY,float U,float V)
    {
        VX+=.53f*U;VY+=.53f*V;
        VZ=Bound(VZ-.36f,-.8f,.3f);
        SpinX=Bound(SpinX-3.12f*DX,-2.1f,2.1f);
        SpinY=Bound(SpinY-3.12f*DY,-2.1f,2.1f);
        Spin=Bound(Spin+1.34f*(DX*V-DY*U),-1.51f,1.51f);
    }
    static void KeepIn(float& Pos,float& Speed,float A,float B)
    {
        if(Pos<A){Pos=A;Speed=std::abs(Speed)*.31f;}
        if(Pos>B){Pos=B;Speed=-std::abs(Speed)*.31f;}
    }
    void Step(Field& Pool,float CurrentX,float CurrentY)
    {
        constexpr float Arc=Tau*Radius/Samples;
        constexpr float Heave=Mass+5.6f,Inertia=Heave*.0628f;
        float Sum=0,TX=0,TY=0,AX=0,AY=0;
        Lift=0;
        for(int I=0;I<Samples;++I)
        {
            const float A=Tau*I/Samples;
            const float U=Radius*std::cos(A),V=Radius*std::sin(A);
            const float WX=X+U,WY=Y+V;
            const Readout Q=Pool.Query(WX,WY);
            if(Q.Depth<=0)continue;
            const float Offset=Q.Height-(Z+SlopeX*U+SlopeY*V);
            if(Offset<=-Tube)continue;
            const float Buoyancy=1000.f*Gravity*Arc*Area(Offset);
            const float Relative=VZ+SpinX*U+SpinY*V-Q.Velocity;
            const float Chord=2*std::sqrt(Tube*Tube-Bound(Offset,-Tube,Tube)*Bound(Offset,-Tube,Tube));
            const float Resistance=Arc*Chord*(603.f+545.f*std::abs(Relative))*Relative;
            const float F=Buoyancy-Resistance;
            Lift+=Buoyancy;Sum+=F;TX+=F*U;TY+=F*V;
            AX-=Buoyancy*Q.DX;AY-=Buoyancy*Q.DY;
            // Restore radial momentum at the wetted patches. Opposing dipoles
            // cancel volume exactly even next to the coping.
            if((I&1)==0)
            {
                const float Wake=(VX*U+VY*V)*.012f;
                const float Down=(Mass*Gravity/Samples-F)*.0032f;
                Pool.Push(WX,WY,.082f,Bound(Down-Wake,-.096f,.096f));
            }
        }
        Net=Sum-Gravity*Mass;
        VZ=Bound(VZ+Dt*(Net/Heave-.75f*VZ),-.93f,.93f);
        SpinX=Bound(SpinX+Dt*(TX/Inertia-1.45f*SpinX),-2.45f,2.45f);
        SpinY=Bound(SpinY+Dt*(TY/Inertia-1.45f*SpinY),-2.45f,2.45f);
        SlopeX=Bound(SlopeX+SpinX*Dt,-.322f,.322f);
        SlopeY=Bound(SlopeY+SpinY*Dt,-.322f,.322f);
        Z+=Dt*VZ;
        const float RX=VX-CurrentX,RY=VY-CurrentY;
        const float Drag=.491f+3.1f*std::sqrt(RX*RX+RY*RY);
        VX=Bound(VX+Dt*(AX/4.61f-Drag*RX),-.946f,.946f);
        VY=Bound(VY+Dt*(AY/4.61f-Drag*RY),-.946f,.946f);
        X+=Dt*VX;Y+=Dt*VY;
        Spin*=.9943f;Yaw+=Spin*Dt;
        constexpr float Outer=Radius+Tube+.016f;
        KeepIn(X,VX,8.235f+Outer,12.165f-Outer);
        KeepIn(Y,VY,21.04f+Outer+(X<10.02f?.24f:0.f),33.96f-Outer);
    }
};
}

