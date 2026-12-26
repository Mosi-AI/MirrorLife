#pragma once
// Condensation on six silvered surfaces in five rooms. SI except water
// (mL) and energy (J). The air state represents the upper return plume
// near each washstand, not a well-mixed whole house. Not building HVAC.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
namespace QDew
{
    constexpr int Rooms=5,PanCount=6,Width=192,Height=112,Size=Width*Height;
    struct Spec
    {
        int Zone,Axis,Sign;
        double Plane,Center,Bottom,W,H,KeyU,KeyV;
        bool Ellipse;
        constexpr bool Inside(double U,double V,double Margin=0.) const
        {
            const double X=(U-W*.5)/(W*.5-Margin),Y=(V-H*.5)/(H*.5-Margin);
            return Ellipse?X*X+Y*Y<=1.:(X>=-1.&&X<=1.&&Y>=-1.&&Y<=1.);
        }
        constexpr double Front(double X,double Y)const{return Sign*((Axis?Y:X)-Plane);}
        constexpr double U(double X,double Y)const{return (Axis?X:Y)-Center+W*.5;}
        constexpr double Key2(double A,double B)const{return (A-KeyU)*(A-KeyU)+(B-KeyV)*(B-KeyV);}
    };
    // Measured on the polished face. The tall gym wall on the other side
    // of the locker room is dry even when the downstairs shower is running.
    inline constexpr Spec Layout[PanCount]={
        {0,0,1,12.2275,5.472,4.59830,2.358,1.36220,1.179,.258,false},
        {1,0,1,21.17015,5.150705,4.70213,.60275,1.22974,.301375,.192,true},
        {1,0,1,21.17015,6.153045,4.70213,.60275,1.22974,.301375,.192,true},
        {2,0,1,32.17250,4.991,1.02750,.881,1.283,.4405,.212,false},
        {3,0,-1,13.81850,6.356,1.08050,.725,1.175,.3625,.196,false},
        {4,1,1,3.166,30.647,-5.94750,1.953,1.271,.9765,.221,false}
    };
    inline double Limit(double X){return std::clamp(X,0.,1.);}
    inline double Ramp(double X){X=Limit(X);return X*X*(3.-2.*X);}
    inline double StepToward(double T,double Target,double Step,double Tau)
    {return T+(Target-T)*(-std::expm1(-Step/Tau));}
    inline double Saturation(double C)
    {return 216.7*6.112*std::exp((17.62*C)/(243.12+C))/(273.15+C);}
    // A part of the spray evaporates on its flight. The heat required is
    // bounded by the sensible heat of the mixed supply above room temperature.
    inline double Fraction(double C)
    {return std::min(.0054,std::max(0.,C-22.)*.00028);}
    inline double Noise(uint32_t X)
    {
        X^=X>>16;X*=0x7feb352du;X^=X>>15;X*=0x846ca68bu;X^=X>>16;
        return double(X&0x00ffffffu)/16777216.;
    }
    struct Plume
    {
        double Warm=0.,Debt=0.,Received=0.,Cloud=0.,Air=0.,Vent=0.,Runoff=0.,Wiped=0.,Wh=0.;
        double Ambient=23.,RH=.53;
        static constexpr double BoundaryVolume=.786; // near-wall transport band, m3
        double GramPerM3()const{return Saturation(Ambient)*RH+Air/BoundaryVolume;}
        double Density()const{return GramPerM3()/Saturation(Ambient+Warm);}
        void Supply(double Ml)
        {
            if(Ml>0.){Received+=Ml;Cloud+=Ml;}
        }
        void Step(double Dt,bool Extract)
        {
            const double ToGlass=Cloud*(-std::expm1(-Dt/3.1));
            Cloud-=ToGlass;
            Air+=ToGlass;
            Warm=StepToward(Warm,Limit(ToGlass/Dt/.435)*3.4,Dt,7.3);
            const double Out=Air*(-std::expm1(-Dt/(Extract?34.:62.)));
            Air-=Out;Vent+=Out;
            const double Drop=std::max(0.,(GramPerM3()-Saturation(Ambient+Warm))*BoundaryVolume);
            Air-=Drop;Runoff+=Drop;
        }
    };
    struct Cell
    {
        float Film=0.f,Heater=0.f,Cool=0.f,Area=0.f;
    };
    struct Pane
    {
        std::array<Cell,Size> Mesh{};
        int Index=0;
        double Area=0.,HeatedArea=0.,Glass=0.,Seconds=0.,Wet=0.,Cloudiness=0.,Total=0.,Press=0.;
        bool On=false;
        const Spec& Data()const{return Layout[Index];}
        void Init(int Number)
        {
            Index=Number;
            Area=HeatedArea=Glass=Seconds=Wet=Cloudiness=Total=Press=0.;
            On=false;
            const auto& S=Data();
            for(int J=0;J<Height;++J)for(int I=0;I<Width;++I)
            {
                const double X=(I+.5)/Width,Y=(J+.5)/Height;
                const int K=J*Width+I;
                auto& P=Mesh[K];
                P={};
                if(!S.Inside(X*S.W,Y*S.H))continue;
                const double U=std::abs(X-.5)*S.W,V=std::abs(Y-.555)*S.H;
                const double A=Ramp((.422*S.W-U)/.053)*Ramp((.373*S.H-V)/.083);
                const double Edge=1.-Ramp((.5-std::max(std::abs(X-.5),std::abs(Y-.5)))*9.);
                P.Cool=float(.24*X-.43*Y+.53*Edge+.203*Noise(uint32_t(K+Size*Index))+.67);
                P.Area=float(S.W*S.H/Size);
                P.Heater=float(A);
                Area+=P.Area;HeatedArea+=P.Area*A;
            }
        }
        void Toggle(bool Powered)
        {
            Press=.33;
            On=Powered && !On;Seconds=0.;
        }
        void Flow(double Dt,Plume& P,bool Powered)
        {
            Press=std::max(0.,Press-Dt);
            if(!Powered)On=false;
            // Thin-film heated center. Falloff immediately around the edges
            // and thermal memory after clearing. Latch opens on power loss.
            if(On){Seconds+=Dt;if(Seconds>=180.)On=false;}
            const double Watts=On?HeatedArea*101.:0.;
            P.Wh+=Watts*Dt/3600.;
            Glass=StepToward(Glass,On?10.1:0.,Dt,On?32.:70.);
            if(Glass<.0001&&!On)Glass=0.;
            if(Wet<=0.&&P.Air<2.)return;
            const double Base=P.Ambient+.34*P.Warm;
            const double D=P.GramPerM3();
            // Interpolate saturation density across a small temperature
            // interval rather than evaluating an exponential for each sample.
            const double L=Saturation(Base-1.75),M=Saturation(Base+1.15),H=Saturation(Base+11.5);
            const double DL=(M-L)/2.9,DH=(H-M)/10.35;
            double Sum=0.,Visual=0.,Blocked=0.,Condensed=0.,Bleed=0.;
            for(auto& C:Mesh)
            {
                if(C.Area<=0.f)continue;
                const double T=C.Heater*Glass-C.Cool-1.15;
                const double Moist=D-(M+T*(T<=0.?DL:DH));
                const double Change=std::max(-double(C.Film),Dt*Moist*(Moist>0.?.0112:.0079));
                const double Film=C.Film+Change;
                const double Excess=std::max(0.,Film-.531)*std::min(1.,Dt*.22);
                C.Film=float(Film-Excess);
                Sum+=double(C.Film)*C.Area;
                Condensed+=Change*C.Area;
                Bleed+=Excess*C.Area;
                const double V=Ramp((C.Film-.002)/.181);
                Visual+=V*C.Area;
                Blocked+=(V>.16?C.Area:0.);
            }
            P.Air-=Condensed;
            P.Runoff+=Bleed;
            Wet=Sum;Cloudiness=Visual/Area;Total=Blocked/Area;
        }
        double Stroke(double AX,double AY,double BX,double BY,Plume& P)
        {
            const Spec& S=Data();
            if(!S.Inside(AX,AY)||!S.Inside(BX,BY)||Wet<=0.)return 0.;
            // A rounded damp hand passes across the actual plane. Evaluate the
            // swept path, so a slow video stream cannot leave dashed gaps.
            constexpr double Rad=.042;
            const int L=std::max(0,int((std::min(AX,BX)-Rad)*Width/S.W));
            const int R=std::min(Width-1,int((std::max(AX,BX)+Rad)*Width/S.W));
            const int B=std::max(0,int((std::min(AY,BY)-Rad)*Height/S.H));
            const int T=std::min(Height-1,int((std::max(AY,BY)+Rad)*Height/S.H));
            const double DX=BX-AX,DY=BY-AY,F=std::max(1.e-12,DX*DX+DY*DY);
            double Mass=0.;
            for(int J=B;J<=T;++J)for(int I=L;I<=R;++I)
            {
                const int K=J*Width+I;
                Cell& C=Mesh[K];
                if(C.Film<=0.f)continue;
                const double X=(I+.5)*S.W/Width-AX,Y=(J+.5)*S.H/Height-AY;
                const double A=Limit((X*DX+Y*DY)/F);
                const double D=std::hypot(X-DX*A,Y-DY*A);
                const double Bristle=Noise(uint32_t(K+Index*Size));
                const double Weight=Ramp((Rad-.003*Bristle-D)/.012);
                const float Remain=float(C.Film*(1.-(.996-.011*Bristle)*Weight));
                Mass+=double(C.Film-Remain)*C.Area;
                C.Film=Remain;
            }
            Wet=std::max(0.,Wet-Mass);P.Wiped+=Mass;
            return Mass;
        }
    };
    struct Set
    {
        std::array<Pane,PanCount> Panels;
        std::array<Plume,Rooms> Baths{};
        double Time=0.,Pending=0.;
        void Reset()
        {
            for(int I=0;I<PanCount;++I)Panels[I].Init(I);
            for(auto& P:Baths)P={};
            Time=Pending=0.;
        }
        void Charge(int Room,double Ml)
        {
            if(Room>=0&&Room<Rooms)Baths[Room].Supply(Ml);
        }
        double Balance(int Room)const
        {
            const auto& P=Baths[Room];
            double Total=P.Cloud+P.Air+P.Vent+P.Wiped+P.Runoff;
            for(auto& Panel:Panels)if(Panel.Data().Zone==Room)Total+=Panel.Wet;
            return P.Received-Total;
        }
        template<class Line> bool Step(double Dt,Line Powered,bool Extract)
        {
            constexpr double Part=1./18.;
            Pending+=Dt;
            bool Advanced=false;
            while(Pending+1.e-10>=Part)
            {
                Pending-=Part;Time+=Part;Advanced=true;
                for(auto& P:Baths)P.Step(Part,Extract);
                for(auto& S:Panels)
                {
                    const int R=S.Data().Zone;
                    S.Flow(Part,Baths[R],Powered(R));
                }
            }
            return Advanced;
        }
    };
}

