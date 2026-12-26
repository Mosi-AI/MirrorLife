#pragma once
// Mobile soil water above the dry retention point. cm, mL and weather seconds.
// This layer has no renderer or world dependencies. It runs unchanged in QA.
#include "QilanMeniscus.h"
#include <array>
#include <algorithm>
#include <cmath>

namespace QSprig
{
    constexpr int Count=8, Side=14, Pixels=Side*Side, Pitch=16;
    constexpr int Width=4*Pitch,Height=2*Pitch;
    using QPour::Sat;
    using QPour::Mix;
    inline double Min(double A,double B){return A<B?A:B;}
    inline double Max(double A,double B){return A>B?A:B;}
    inline double Dissipate(double T){return 1.-std::exp(-T);}
    struct Plan
    {
        double X=0.,Y=0.,Z=0.,R=0.,Base=0.,SpillX=0.,SpillY=0.;
        double Capacity=1.,Pan=0.,HeightCM=0.,Dome=0.,Lip=0.;
        double Area()const{return QPour::Circle*R*R;}
        // Keep the actual overhanging leaves out of the capture area.
        // A drop reaching a leaf above pavement is still a ground spill.
        bool Inside(double U,double V)const{return U*U+V*V<=R*R;}
        bool Accept(double PX,double PY,double PZ,bool& OnLeaf)const
        {
            OnLeaf=false;
            if(PZ<Z-.635 || PZ>Z+HeightCM || !Inside(PX-X,PY-Y))return false;
            // Near the opening, exclude the inner edge of the raised lip.
            const double D=std::hypot(PX-X,PY-Y);
            if(D>R*.933 && PZ>Base+Lip-.26 && PZ<Base+Lip+.29)return false;
            OnLeaf=PZ>Z+Dome+.93;
            return true;
        }
        // A segment may thread a numerical crack between a pebble and its
        // bedding. Stop on the material surface, never on the enclosing box.
        double Plane(double AX,double AY,double AZ,double BX,double BY,double BZ)const
        {
            if(BZ>=AZ || AZ<Z || BZ>Z || Min(AX,BX)>X+R || Max(AX,BX)<X-R ||
               Min(AY,BY)>Y+R || Max(AY,BY)<Y-R)return 2.;
            const double T=(AZ-Z)/(AZ-BZ);
            return Inside(AX+(BX-AX)*T-X,AY+(BY-AY)*T-Y)?T:2.;
        }
    };
    struct Bed
    {
        Plan P;
        Mix Liquid;
        double DryTea=0.,StormTea=0.;
        // Water is tracked once in spatial storage and independently in
        // the composition ledger. Splits and outflows debit both exactly.
        double Initial=0.,In=0.,Rain=0.,Snow=0.,Evap=0.,Export=0.,Fallen=0.,Solute=0.;
        double Root=0.,Tray=0.,Canopy=0.,Perched=0.,Frost=0.,Powder=0.;
        double Cloud=0.,Catch=1.,Calm=0.,U=0.,V=0.,Pulse=0.,Leaf=0.,ActiveDebt=0.;
        double SkinMax=1.,Ease=.263;
        int Cells=0;
        std::array<double,Pixels> Surface{};
        std::array<bool,Pixels> Inset{};
        static double Axis(int I){return (2.*I+1.-Side)/Side;}
        void Reset(Plan Shape)
        {
            *this=Bed{};
            P=Shape;
            Root=Initial=.263*P.Capacity;
            Liquid.Add(Initial,0.);
            for(int I=0;I<Pixels;++I)
            {
                const double X=Axis(I%Side),Y=Axis(I/Side);
                Inset[I]=(X*X+Y*Y<=1.);
                Cells+=int(Inset[I]);
            }
            SkinMax=.114*P.Area()/Cells;
        }
        double Top()const{double Q=0.;for(double V0:Surface)Q+=V0;return Q;}
        double Store()const{return Root+Tray+Canopy+Top()+Perched+Frost+Powder;}
        double Error()const{return Initial+In+Rain+Snow-Evap-Export-Store();}
        double Fullness()const{return Sat(Root/P.Capacity);}
        double Frosted()const{return Sat((Frost+Powder)/(P.Area()*.075));}
        double Colour(int I)const
        {
            const double Q=Surface[I]/SkinMax;
            return Sat(.73*std::sqrt(Q)+.62*Sat((Fullness()-.235)/.765)+.19*Sat(Perched/(P.Area()*.12)));
        }
        void Soil(double Ml,double X,double Y)
        {
            if(Ml<=0.)return;
            // The stream wets a disc. A contiguous pulse first saturates
            // local pores and then infiltrates rather than painting the pot.
            const double L=Max(.235,Min(.71,2.95/P.R));
            const double M=1./(L*L);
            double Weight=0.;
            std::array<double,Pixels> W{};
            for(int I=0;I<Pixels;++I)if(Inset[I])
            {
                const double DX=Axis(I%Side)-X,DY=Axis(I/Side)-Y;
                const double T=Max(0.,1.-M*(DX*DX+DY*DY));
                Weight+=(W[I]=T*T);
            }
            if(Weight<=0.){Perched+=Ml;return;}
            for(int I=0;I<Pixels;++I)if(W[I]>0.)Surface[I]+=Ml*W[I]/Weight;
        }
        void Dose(double PX,double PY,const Mix& Q,bool OnLeaf)
        {
            if(Q.Ml<=0.)return;
            const double X=(PX-P.X)/P.R,Y=(PY-P.Y)/P.R;
            const double Held=Min(Q.Ml*(OnLeaf?.74:.071),Max(0.,.054*P.Area()-Canopy));
            const double Bias=Held/Max(Canopy+Held,1.e-12);
            U+=(X-U)*Bias;V+=(Y-V)*Bias;
            In+=Q.Ml;Liquid.Add(Q);Canopy+=Held;
            ActiveDebt+=Q.Ml;Calm=0.;
            Pulse=Sat(Pulse+Q.Ml/(.08*P.Area()));
            Soil(Q.Ml-Held,X,Y);
        }
        void Dry(double& Pool,double Amount)
        {
            const double Loss=Min(Pool,Max(0.,Amount));
            Pool-=Loss;Evap+=Loss;
            Liquid.Ml=Max(0.,Liquid.Ml-Loss);
            Liquid.SaturateTea(DryTea);
            if(Liquid.Dye>Liquid.Ml)
            {
                Solute+=Liquid.Dye-Liquid.Ml;Liquid.Retain(Liquid.Ml);
            }
        }
        void Push(double Ml,Mix& Returned)
        {
            if(Ml<=0.)return;
            const auto Q=Liquid.Take(Ml);
            Export+=Q.Ml;Returned.Add(Q);
        }
        // Weather integration uses cumulative fluxes, never differences of
        // wall clock hours. A camera jump must not generate days of rainfall.
        void Step(double Dt,double MM,double PowderMM,double Sun,double Wind,bool Cold,Mix& Returned)
        {
            const double A=P.Area();
            const double RainMl=MM*A*.1*Catch;
            const double SnowMl=PowderMM*A*.1*Catch;
            Rain+=RainMl;Snow+=SnowMl;
            Liquid.Add(RainMl+SnowMl,0.);Powder+=SnowMl;
            // Powder beyond 48 mm physical depth sloughs off the crown.
            if(Powder>A*.48){Push(Powder-A*.48,Returned);Powder=A*.48;}
            Cloud=MM>0.?Sat(3600.*MM/(Dt*11.)):0.;
            const double Melt=Cold?0.:Min(Powder+Frost,Dt*A*(.000188+.000483*Sun));
            const double Rem=Min(Powder,Melt);
            Powder-=Rem;Frost-=Min(Frost,Melt-Rem);
            const double Air=(.0000043+.0000121*Sun+.0000035*Min(2.,Wind))*
                (1.-.87*Cloud)*(Cold?.11:1.);
            // Damp cuticles lose film more rapidly than the soil reservoir.
            const double CrownLoss=Canopy*Dissipate(Dt*.029);
            Dry(Canopy,CrownLoss);
            const double Drip=Canopy*Dissipate(Dt*2.32);
            Canopy-=Drip;
            Soil(Drip,U,V);
            const double Fill=(RainMl+Melt)/Cells;
            if(Cold)
            {
                const double Set=Min(Perched,Dt*A*.00033);
                Frost+=Set;Perched-=Set;
            }
            const double Absorb=Dissipate(Dt*(Cold?.00041:.0036));
            const double Freeze=Cold?Dissipate(Dt*.017):0.;
            const double Spread=.239*Dissipate(Dt*.34);
            // Simultaneous four-neighbour diffusion. No flux through the rim.
            std::array<double,Pixels> Swap{};
            for(int J=0;J<Pixels;++J)if(Inset[J])
            {
                double& T=Surface[J];
                T+=Fill;
                if(T>SkinMax){Perched+=T-SkinMax;T=SkinMax;}
                const double Set=Freeze*T;
                Frost+=Set;T-=Set;
                const double Seep=Min(T*Absorb,Max(0.,P.Capacity-Root));
                Root+=Seep;T-=Seep;
                Dry(T,Air*A/Cells*Dt*1.92);
            }
            for(int J=0;J<Pixels;++J)if(Inset[J])
            {
                if(J%Side+1<Side && Inset[J+1])
                {
                    const double Q=Spread*(Surface[J+1]-Surface[J]);Swap[J]+=Q;Swap[J+1]-=Q;
                }
                if(J+Side<Pixels && Inset[J+Side])
                {
                    const double Q=Spread*(Surface[J+Side]-Surface[J]);Swap[J]+=Q;Swap[J+Side]-=Q;
                }
            }
            for(int J=0;J<Pixels;++J)Surface[J]+=Swap[J];
            // Drainage is gravity-limited in real seconds, faster than
            // capillary uptake. Frozen substrate accepts very little.
            const double Into=Min(Perched,Min(Max(0.,P.Capacity-Root),Dt*A*(Cold?.004:.548)));
            Root+=Into;Perched-=Into;
            const bool BackedUp=Root>=P.Capacity-.00001;
            Dry(Root,Air*A*Dt*(.21+.61*Fullness()));
            const double Drain=(Cold||BackedUp)?Min(Perched,Dt*A*(Cold?.129:.344)):0.;
            Perched-=Drain;Tray+=Drain;
            if(Tray>P.Pan){const double Extra=Tray-P.Pan;Tray=P.Pan;Push(Extra,Returned);}
            Dry(Tray,Dt*Air*A*.51);
            // Extremely fast second pours are allowed to overflow the rim.
            const double Limit=A*Max(.3,Min(2.,P.Base+P.Lip-P.Z-P.Dome));
            if(Perched>Limit){Push(Perched-Limit,Returned);Perched=Limit;}
            Ease+=(Fullness()-Ease)*Dissipate(Dt*.042);
            Leaf=Sat(Max(Cloud*.89*Catch,Max(Leaf*std::exp(-Dt*.026),Canopy/(A*.022))));
            Pulse*=std::exp(-Dt*.53);Calm+=Dt;
        }
        // Split releases once only. Rain exits the outdoor drain
        // ledger; water delivered by the hand can actually reach the stone.
        void Advance(double Seconds,double MM,double SnowMM,double Sun,double Wind,bool Cold,
                     Mix& Visible,Mix& Runoff)
        {
            if(Seconds<=0.)return;
            const int N=(std::max)(1,(std::min)(64,int(std::ceil(Seconds/10.))));
            Mix Flow;
            for(int I=0;I<N;++I)
                Step(Seconds/N,MM/N,SnowMM/N,Sun,Wind,Cold,Flow);
            Mix Around=Flow.Take(ActiveDebt);
            Visible.Add(Around);Fallen+=Around.Ml;
            Runoff.Add(Flow);
            ActiveDebt=Max(0.,ActiveDebt-Around.Ml);
            if(Calm>5.5 && Perched<1.e-7 && Canopy<.0001)ActiveDebt=0.;
        }
        // The room solver owns escaped water as soon as it becomes a
        // falling parcel or a storm drain entry. Subtract only the net
        // amount still kept in this planter plus planter evaporation.
        double Charge()const{return Store()+Evap-Initial-Rain-Snow;}
    };
}
