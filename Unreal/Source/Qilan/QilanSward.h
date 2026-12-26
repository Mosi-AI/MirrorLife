#pragma once

// A transient contact field for the lawn. Positions in metres. The root of
// each individual blade stays put, even when the shoe pushes the tip aside.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace QTread
{
    constexpr int Pitch=40, W=Pitch*16, H=Pitch*20;
    constexpr double X0=12.,Y0=16.;
    inline double Clip(double U){return std::clamp(U,0.,1.);}
    inline double Curve(double U){U=Clip(U);return U*U*(3.-2.*U);}
    inline double Sq(double U){return U*U;}
    struct Pixel {std::uint8_t R=128,G=128,B=0,A=0;};
    struct Region
    {
        int X=W,Y=H,EndX=0,EndY=0;
        void Include(int I,int J)
        {
            X=std::min(X,I);Y=std::min(Y,J);
            EndX=std::max(EndX,I+1);EndY=std::max(EndY,J+1);
        }
        bool Empty()const{return EndX<=X || EndY<=Y;}
    };
    struct Spring
    {
        float X=0,Y=0,Fast=0,Slow=0,Hold=0,Water=0;
        static std::uint8_t Pack(float U){return std::uint8_t(std::clamp(128+int(std::round(U*126.f)),0,255));}
        void Decay(double Dt)
        {
            const double Age=std::max(0.,Dt-double(Hold));
            Hold=std::max(0.f,Hold-float(Dt));
            if(Age<=0.)return;
            // The spring of the stem acts first. Damp leaves disentangle more slowly.
            if(Age>128.){Fast=Slow=Water=0.f;return;}
            // Integrate the rate over continuously evaporating water. Treating
            // the starting wetness as constant for a frame changes recovery at 5 Hz.
            const double Delta=Water>0.f?std::expm1(Age/12.2):0.;
            const auto Loss=[&](double A,double B){
                const double E=Water>0.f?(12.2/A)*std::log1p(A*Delta/(A+B*Water)):Age/A;
                return float(std::exp(-E));
            };
            Fast*=Loss(.293,.198);
            Slow*=Loss(2.83,3.94);
            Water=float(Water/(1.+Delta));
        }
        Pixel Bits()const
        {
            float N=std::min(1.f,Fast+Slow);
            return {Pack(X*N),Pack(Y*N),std::uint8_t(std::round(255.f*N)),std::uint8_t(std::round(255.f*Water*N))};
        }
    };
    struct Field
    {
        int Steps=0;
        bool LastRight=false,Air=false,Contact=false;
        double X=0.,Y=0.,DX=1.,DY=0.,Carry=0.,Pause=0.,Standing=0.,Time=0.;
        float MaxDepth=0.f;
        std::vector<Spring> Soil;
        std::vector<int> Active;
        Region Change;
        void Release(){Contact=Air=false;Pause=Standing=Carry=0.;}
        void Reset()
        {
            if(!Active.empty())Change={0,0,W,H};
            for(int Key:Active)Soil[Key]={};
            Active.clear();Release();MaxDepth=0.f;Steps=0;LastRight=false;
        }
        Pixel Read(int I,int J)const{return Soil.empty()?Pixel{}:Soil[J*W+I].Bits();}
        template<typename Wet>
        void Load(double U,double V,double ForwardX,double ForwardY,int Side,double Pressure,Wet& Moist,double Since=0.)
        {
            if(U<X0-.22 || V<Y0-.22 || U>X0+16.22 || V>Y0+20.22)return;
            if(Soil.empty())Soil.resize(W*H);
            const double Angle=.093*Side;
            const double C=std::cos(Angle),S=std::sin(Angle);
            const double D=ForwardX*C-ForwardY*S,E=ForwardY*C+ForwardX*S;
            const int I=int(std::floor((U-X0)*Pitch)),J=int(std::floor((V-Y0)*Pitch));
            for(int B=std::max(0,J-9);B<=std::min(H-1,J+9);++B)
            for(int A=std::max(0,I-9);A<=std::min(W-1,I+9);++A)
            {
                const double P=X0+(A+.5)/Pitch,Q=Y0+(B+.5)/Pitch;
                const double X1=P-U,Y1=Q-V;
                const double Along=D*X1+E*Y1,Cross=(D*Y1-E*X1)*Side;
                // A softer half-blade radius around the heel, instep and toes.
                const double Heel=Sq((Along+.084)/.086)+Sq(Cross/.074);
                const double Tip=Sq((Along-.061)/.119)+Sq((Cross+.003)/.091);
                const double Arch=Sq((Along+.018)/.097)+Sq((Cross-.011)/.066);
                const double Radius=std::sqrt(std::min({Heel,Tip,Arch}));
                if(Radius>=1.24)continue;
                const double Pellicle=Clip(Moist(P,Q));
                const double Weight=Curve((1.24-Radius)/.79)*Pressure;
                if(Weight<.009)continue;
                const float Magnitude=float(std::min(.995,Weight*(.845+.15*Pellicle)));
                const int Key=B*W+A;
                Spring& Cell=Soil[Key];
                if(Cell.Fast+Cell.Slow<=0.f)Active.push_back(Key);
                const float Old=Cell.Fast+Cell.Slow;
                if(Magnitude>.76f*Old)
                {
                    const double Sideways=Side*std::clamp(Cross*11.,-.88,.88);
                    const double Toe=.57+.87*Along;
                    const double Inv=1./std::sqrt(Sq(Toe)+Sq(Sideways));
                    const float DirX=float((D*Toe-E*Sideways)*Inv);
                    const float DirY=float((E*Toe+D*Sideways)*Inv);
                    const float Blend=Magnitude/(Magnitude+.45f*Old);
                    Cell.X+=Blend*(DirX-Cell.X);Cell.Y+=Blend*(DirY-Cell.Y);
                }
                Cell.Water=std::max(Cell.Water,float(Pellicle));
                const float SlowRatio=.34f+.235f*Cell.Water;
                Cell.Slow=std::max(Cell.Slow,Magnitude*SlowRatio);
                Cell.Fast=std::max(Cell.Fast,std::max(0.f,Magnitude-Cell.Slow));
                Cell.Hold=std::max(Cell.Hold,.101f);
                if(Since>0.)Cell.Decay(Since);
                MaxDepth=std::max(MaxDepth,Cell.Fast+Cell.Slow);
                Change.Include(A,B);
            }
        }
        void Relax(double Dt)
        {
            Time+=Dt;
            int Write=0;
            MaxDepth=0.f;
            for(int Key:Active)
            {
                Spring& Cell=Soil[Key];
                const auto Old=Cell.Bits();
                Cell.Decay(Dt);
                if(Cell.Fast+Cell.Slow<.0021f)Cell={};
                else
                {
                    Active[Write++]=Key;
                    MaxDepth=std::max(MaxDepth,Cell.Fast+Cell.Slow);
                }
                const auto New=Cell.Bits();
                if(Old.B!=New.B || Old.R!=New.R || Old.G!=New.G || Old.A!=New.A)Change.Include(Key%W,Key/W);
            }
            Active.resize(Write);
        }
        template<typename Wet>
        void Follow(double Dt,double U,double V,bool Grounded,bool Walking,double Facing,Wet Moist)
        {
            Relax(std::max(0.,Dt));
            const double VX=U-X,VY=V-Y,Dist=std::sqrt(VX*VX+VY*VY);
            X=U;Y=V;
            if(!Walking || !Contact || Dist>1.17)
            {
                Release();Contact=Walking;
                DX=std::cos(Facing);DY=std::sin(Facing);
                return;
            }
            if(!Grounded){Air=true;Pause=Standing=0.;return;}
            if(Dist>1.e-4){DX=VX/Dist;DY=VY/Dist;}
            if(Air)
            {
                Air=false;Carry=Pause=Standing=0.;
                for(int Side:{-1,1})Load(U-DY*.119*Side,V+DX*.119*Side,DX,DY,Side,1.29,Moist);
                Steps+=2;
            }
            else if(Dist>.00012)
            {
                Pause=Standing=0.;Carry+=Dist;
                double Stride=.571+.014*std::sin(2.367*Steps);
                while(Carry>=Stride)
                {
                    Carry-=Stride;
                    const int Side=LastRight?1:-1;
                    const double Offset=Side*(.087+.009*std::cos(Steps*.85));
                    // Place AND age every footfall from the crossing time.
                    Load(U-DX*Carry-DY*Offset,V-DY*Carry+DX*Offset,DX,DY,Side,1.,Moist,Dt*Carry/Dist);
                    LastRight=!LastRight;++Steps;
                    Stride=.571+.014*std::sin(2.367*Steps);
                }
            }
            else
            {
                Pause+=Dt;Standing-=Dt;
                if(Pause>.13 && Standing<=0.)
                {
                    Standing=.074;
                    for(int Side:{-1,1})Load(U-DY*.094*Side,V+DX*.094*Side,DX,DY,Side,.78,Moist);
                }
            }
        }
    };
}
