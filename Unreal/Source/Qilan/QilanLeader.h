#pragma once
#include "QilanClimate.h"

// Displaced midpoint leaders, in metres. A stroke has fixed world coordinates
// for the duration of its envelope, including under viewpoint changes.
namespace QLeader
{
    struct V
    {
        float X=0,Y=0,Z=0;
        V operator+(V B)const{return {X+B.X,Y+B.Y,Z+B.Z};}
        V operator-(V B)const{return {X-B.X,Y-B.Y,Z-B.Z};}
        V operator*(float K)const{return {X*K,Y*K,Z*K};}
        float Norm()const{return std::sqrt(X*X+Y*Y+Z*Z);}
    };
    struct Arc
    {
        std::uint32_t Bits=0;
        V Right,Along;
        float R()
        {
            Bits^=Bits<<13;Bits^=Bits>>17;Bits^=Bits<<5;
            return float(Bits>>8)*(1.f/16777216.f);
        }
        float S(){return R()*2.f-1.f;}
        template<class Draw>
        void Form(V A,V B,int Depth,int Order,float Energy,Draw& Put)
        {
            const V D=B-A;
            const float Size=D.Norm();
            if(Depth<1||Size<8.f)
            {
                const float Stratus=QClimate::Soft((1740.f-.5f*(A.Z+B.Z))/269.f);
                const float Heel=QClimate::Soft((A.Z+B.Z)/550.f);
                if(Stratus*Heel>.002f && Size>1.f)
                    Put(A,B,(Order==0?1.f:.65f)*(1.f+.16f*S()),Energy*Stratus*Heel);
                return;
            }
            V M=A+D*(.46f+R()*.08f)+Right*(Size*.218f*S())+Along*(Size*.092f*S());
            M.Z+=.084f*Size*S();
            Form(A,M,Depth-1,Order,Energy,Put);
            if(Order<2 && Depth>=3 && Depth<=6 && R()<(Order?.14f:.34f) && M.Z>240.f)
            {
                const float Extent=Size*(.68f+R()*.83f);
                V End=M+Right*(Extent*(R()>.5f?1.f:-1.f)*(.45f+.66f*R()))+Along*(.33f*Extent*S());
                End.Z=std::max(18.f,M.Z-Extent*(.25f+.79f*R()));
                Form(M,End,Depth-1,Order+1,Energy*(.27f+.29f*R()),Put);
            }
            Form(M,B,Depth-1,Order,Order?Energy*.80f:Energy*.993f,Put);
        }
        static V Root(const QClimate::FState& C)
        {
            return V{22.f,20.f,0.f}+V{std::cos(C.BoltAzimuth),std::sin(C.BoltAzimuth),0.f}*C.BoltDistanceM;
        }
        template<class Draw> void Trace(const QClimate::FState& C,Draw Put)
        {
            Bits=0x1c127473u+std::uint32_t(C.Stroke)*0x9e3779b9u;
            if(!Bits)Bits=0xf71du;
            Along=V{std::cos(C.BoltAzimuth),std::sin(C.BoltAzimuth),0.f};
            Right=V{-Along.Y,Along.X,0.f};
            const auto A=Root(C)+V{0.f,0.f,1730.f};
            const V B=Root(C)+Right*(S()*377.f)+Along*(S()*210.f);
            Form(A,B,7,0,1.f,Put);
        }
    };
}
