#pragma once
// Metric, deterministic at 60 Hz. A single unscaled clock accounts for water
// leaving the nozzles, packets in flight, deposition, infiltration and drying.
// Flow references are recorded in the project catalogue. This is a small
// garden simulation, not a pressure or hydraulic design tool.
#include <array>
#include <cmath>
#include <cstdint>

namespace QOrchard
{
    constexpr int Heads=12, Streams=12, Zones=3, PerZone=4, Span=88;
    constexpr int W=160,H=200;
    constexpr double Dt=1./60., Cell=.10, X0=12.,Y0=16., Grade=-.075;
    constexpr double Deg=.01745329251994329577,Gravity=9.80665;
    constexpr double Period=45.;
    inline double Clamp(double a,double lo=0.,double hi=1.){return a<lo?lo:a>hi?hi:a;}
    inline double Wrap(double a){return a-std::floor(a);}
    struct Plan
    {
        double X=0.,Y=0.,Start=0.,Arc=0.,Range=0.;
        double Lpm()const{return (Range<4.2?1.59:3.22)*Arc/180.;}
    };
    struct Nozzle
    {
        double K=0.,VH=0.,VZ=0.,Decay=0.,Step=0.,Lag=0.;
        void Fit(const Plan& S,int Index,int Number)
        {
            // Each of the twelve moving slots wets a slightly different annulus.
            // The last slot follows the specified full throw from a raised riser.
            const double Fraction=std::sqrt((Index+.29)/(Streams-.71));
            const double Reach=S.Range*Fraction-.009;
            const double Slope=std::tan((S.Range<4.2?20.:26.)*Deg*(.44+.56*Fraction));
            K=(.57+.87*(1.-Fraction))*(1.+.021*std::sin(.713*Number));
            const double Fall=(.102+Reach*Slope)/Gravity;
            double T=std::sqrt(2.*Fall)+.025;
            for(int N=0;N<6;++N)
            {
                const double E=1.-std::exp(-K*T);
                T-=(T-E/K-K*Fall)/E;
            }
            VH=Reach*K/(1.-std::exp(-K*T));
            VZ=Slope*VH;
            Decay=std::exp(-K*Dt);
            Step=(1.-Decay)/K;
            Lag=Dt-Step;
        }
    };
    struct Packet
    {
        double X=0.,Y=0.,Z=0.,U=0.,V=0.,D=0.,AirX=0.,AirY=0.,Ml=0.;
        double Opacity=0.;
        int Slot=0;
        void Move(const Nozzle& N)
        {
            const double UZ=-Gravity/N.K;
            X+=U*N.Step+AirX*N.Lag;
            Y+=V*N.Step+AirY*N.Lag;
            Z+=D*N.Step+UZ*N.Lag;
            U=(U-AirX)*N.Decay+AirX;
            V=(V-AirY)*N.Decay+AirY;
            D=(D-UZ)*N.Decay+UZ;
        }
    };
    struct Rotary
    {
        Plan Spec;
        std::array<Nozzle,Streams> Slots{};
        double Angle=0.,Valve=0.,Lift=0.,Lpm=0.;
        int Live=0;
        std::array<std::array<Packet,Span>,Streams> Flight{};
    };
    enum class Lockout : int { Ready, Ice, Breaker, Dry, Shower };
    struct Reservoir
    {
        double Issued=0.,Airborne=0.,Landed=0.,Evaporated=0.,Absorbed=0.,Overflow=0.;
        // The map contains actual millilitres on each 10 cm square of grass.
        std::array<float,W*H> Ml{};
        std::array<float,W*H> Ripple{};
        bool Changed=false;
        int Drops=0;
        void Impact(double X,double Y,double Vol)
        {
            Airborne-=Vol;Landed+=Vol;Changed=true;
            ++Drops;
            const double I=(X-X0)/Cell-.5,J=(Y-Y0)/Cell-.5;
            const int A=int(std::floor(I)),B=int(std::floor(J));
            const double Xf=I-A,Yf=J-B;
            const double Wx[4]={.135*(1.-Xf),.73*(1.-Xf)+.135*Xf,.135*(1.-Xf)+.73*Xf,.135*Xf};
            const double Wy[4]={.135*(1.-Yf),.73*(1.-Yf)+.135*Yf,.135*(1.-Yf)+.73*Yf,.135*Yf};
            for(int v=0;v<4;++v)for(int u=0;u<4;++u)
            {
                const int ix=A+u-1,iy=B+v-1;
                const double Amount=Vol*Wx[u]*Wy[v];
                if(ix<0 || ix>=W || iy<0 || iy>=H){Overflow+=Amount;continue;}
                const int L=iy*W+ix;
                Ml[L]+=float(Amount);
                Ripple[L]=float(Clamp(Ripple[L]+Amount*14.));
            }
        }

        double Stored()const
        {
            double Sum=0.;
            for(float V:Ml)Sum+=V;
            return Sum;
        }
        void Dry(double Light,double Wind)
        {
            // A quarter-second exposure, independent of rendering frames.
            const double Climate=.37+.96*Clamp(Light)+.28*Clamp(Wind,0.,2.);
            const double Loss=.25*.0031*Climate;
            const double Into=.25*.0029,Ratio=Loss/(Loss+Into);
            if(!Changed && Landed<=0.)return;
            for(int I=0;I<W*H;++I)
            {
                const double V=Ml[I];
                if(V<1.e-12 && Ripple[I]<.00001f)continue;
                const double Sink=V>.58?.036*(V-.58):0.;
                const double LossMl=(Loss+Into)*V;
                const double Next=V-LossMl-Sink;
                const float Left=Next>1.e-6?float(Next):0.f;
                const double Vapour=LossMl*Ratio;
                Evaporated+=Vapour;Absorbed+=V-double(Left)-Vapour;
                Ml[I]=Left;
                Ripple[I]*=.321f;
                Changed=true;
            }
        }
    };
    struct Controller
    {
        std::array<Rotary,Heads> Beds{};
        Reservoir Water;
        double Clock=0.,Remainder=0.,Left=0.,Throughput=0.;
        Lockout Fault=Lockout::Ready;
        bool Cycle=false;
        int Zone=0,Row=0,Tick=0,Live=0;
        bool Setup(const std::array<Plan,Heads>& Config)
        {
            for(int I=0;I<Heads;++I)
            {
                const auto& S=Config[I];
                if(!(S.X>13. && S.X<28. && S.Y>17. && S.Y<35. &&
                    S.Arc>=60. && S.Arc<=360. && S.Range>=3. && S.Range<=6.2 &&
                    std::abs(S.Start)<=360.))return false;
                Rotary& Head=Beds[I];Head.Spec=S;
                Head.Angle=Wrap(I*.42613+.1077);
                for(int J=0;J<Streams;++J)Head.Slots[J].Fit(S,J,I);
            }
            return true;
        }
        void Stop(){Cycle=false;Zone=0;Left=0.;}
        bool Select(int Request)
        {
            if(Request<0 || Request>Zones+1)return false;
            if(Request==0 || Fault!=Lockout::Ready || (Cycle?Request==4:Request==Zone)){Stop();return true;}
            Cycle=Request==4;
            Zone=Cycle?1:Request;Left=Period;
            return true;
        }
        void Sense(bool Powered,bool Supply,int Season,bool Raining=false)
        {
            Fault=Season==3?Lockout::Ice:!Powered?Lockout::Breaker:!Supply?Lockout::Dry:Raining?Lockout::Shower:Lockout::Ready;
            if(Fault!=Lockout::Ready)Stop();
        }
        void Pulse(double Feed,double Breeze,double Light)
        {
            Clock+=Dt;
            Throughput=0.;Live=0;Row=(Row+1)%Span;
            const double Wind=Clamp(Breeze,0.,1.8)*(.52+.14*std::sin(.94*Clock)+.081*std::sin(2.58*Clock));
            const double WX=Wind*.32,WY=Wind*.96;
            for(int I=0;I<Heads;++I)
            {
                Rotary& Bed=Beds[I];const auto& S=Bed.Spec;
                const double Target=(Zone==I/PerZone+1)?Clamp(Feed):0.;
                if(Bed.Valve==0. && Bed.Lift==0. && Bed.Live==0 && Target==0.)continue;
                Bed.Valve+=Clamp(Target-Bed.Valve,-Dt*3.8,Dt*2.4);
                Bed.Lift+=Clamp(Clamp(Bed.Valve*2.1)-Bed.Lift,-Dt*1.74,Dt*3.36);
                const double Open=Clamp((Bed.Lift-.88)/.12)*Clamp((Bed.Valve-.37)/.63);
                const double Speed=std::sqrt(Open);
                Bed.Lpm=S.Lpm()*Speed;
                Throughput+=Bed.Lpm;
                Bed.Angle=Wrap(Bed.Angle+Dt*Speed*(.081+.00256*(I%5)));
                Bed.Live=0;
                for(int J=0;J<Streams;++J)
                {
                    const Nozzle& N=Bed.Slots[J];
                    auto& Track=Bed.Flight[J];
                    for(auto& Drop:Track)
                    {
                        if(Drop.Ml<=0.)continue;
                        const double A=Drop.X,B=Drop.Y,C=Drop.Z;
                        Drop.Move(N);
                        if(Drop.Z<=.023)
                        {
                            const double Hit=Clamp((C-.023)/(C-Drop.Z));
                            Water.Impact(A+Hit*(Drop.X-A),B+Hit*(Drop.Y-B),Drop.Ml);
                            Drop.Ml=0.;
                        }
                        else ++Bed.Live;
                    }
                    if(Speed<=0.)continue;
                    // The outlet advances only while pressure is available.
                    const double Sweep=Wrap(Bed.Angle+J*.381966011250105);
                    const double A=(S.Start+S.Arc*Sweep)*Deg;
                    const double C=std::cos(A),D=std::sin(A);
                    // Small deflections in a moving jet cover the gaps between
                    // adjacent annuli. Retain the measured outer limit, total
                    // mass flux and speed of each parcel at the nozzle exit.
                    const double Phase=Wrap(Clock*(.94+.0071*J)+.341*I+.74*J);
                    const double Edge=2.*std::abs(Phase-.5);
                    const double Lobe=1.+(Edge-.46)*(.522/(J+.79));
                    const double VZ=N.VZ*(J==Streams-1?1.-.031*Edge:Lobe);
                    const double VH=std::sqrt(N.VH*N.VH+N.VZ*N.VZ-VZ*VZ);
                    const double Ml=Bed.Lpm*(Dt*1000./60./Streams);
                    Packet& P=Track[Row];
                    if(P.Ml>0.){Water.Impact(P.X,P.Y,P.Ml);--Bed.Live;}
                    P={S.X+.009*C,S.Y+.009*D,.102*Bed.Lift,
                       Speed*VH*C,Speed*VH*D,Speed*VZ,WX,WY,Ml,Speed,J};
                    Water.Issued+=Ml;Water.Airborne+=Ml;
                    ++Bed.Live;
                }
                Live+=Bed.Live;
            }
            if(Zone)
            {
                Left-=Dt;
                if(Left<1.e-8)
                {
                    if(Cycle && Zone<Zones){++Zone;Left=Period;}
                    else Stop();
                }
            }
            if(++Tick>=15){Tick=0;Water.Dry(Light,Breeze);}
        }
        void Advance(double Elapsed,double Feed,double Breeze,double Light)
        {
            Remainder+=Clamp(Elapsed,0.,.5);
            while(Remainder+1.e-10>=Dt)
            {
                Pulse(Feed,Breeze,Light);
                Remainder-=Dt;
            }
        }
    };
}

