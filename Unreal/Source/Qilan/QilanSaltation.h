#pragma once
#include "QilanStorm.h"
#include "QilanSpindrift.h"

// Sparse bands of wind-lifted grains. This is displacement along the bed,
// not fresh precipitation. Neither column mass nor footfall audio is changed.
// Everything here lives in metres, in the garden frame, on the storm clock.
namespace QSnow
{
    struct Saltation
    {
        static constexpr int Count=512;
        struct Grain
        {
            double X=0.,Y=0.,Z=0.,U=0.,V=0.,W=0.;
            double Life=0.,Age=0.,Seed=0.,Span=0.,Alpha=0.;
            bool Rebounded=false;
            bool Alive()const{return Life>Age;}
        };
        struct Patch
        {
            double X=0.,Y=0.,Age=0.,Period=0.,Flux=0.,Width=0.,Length=0.;
        };
        std::array<Grain,Count> Grains{};
        std::array<Patch,10> Swirls{};
        std::uint32_t Bits=0x689F2A14u;
        int Next=0,Live=0,Started=0,Bounced=0;
        double Rand()
        {
            Bits^=Bits<<13;Bits^=Bits>>17;Bits^=Bits<<5;
            return double(Bits>>8)*(1./16777216.);
        }
        static double Height(const QStorm::Field& Sky,double X,double Y)
        {
            const auto T=Sky.Read(float(X),float(Y));
            if(T.Type!=QStorm::Surface::Turf || std::abs(double(T.Z)+.075)>.011)return -50.;
            const double Side=Spindrift::Edge(X,Y);
            // Do not skim up the rocks or over the lip of a pond.
            return Side>.174?Spindrift::Crust(X,Y,Side):-50.;
        }
        static bool Sheltered(const QStorm::Field& Sky,double X,double Y,double A,double B)
        {
            for(int i=1;i<=9;++i)
            {
                const double d=.32*i;
                if(Sky.Read(float(X-d*A),float(Y-d*B)).Z>.091+.18*d)return true;
            }
            return false;
        }
        void Reset()
        {
            for(auto& Q:Swirls)Q={};
            for(auto& G:Grains)G.Life=0.;
            Next=Live=0;
        }
        void Lift(const QStorm::Field& Sky,const Patch& Q,double A,double B,double Gain,double Speed)
        {
            // Triangular footprint, stretched cross-wind. The front passes
            // over the surface while the fragments lag behind in the air.
            const double u=Q.Length*(Rand()-Rand());
            const double v=Q.Width*(Rand()-Rand());
            const double X=Q.X+A*u-B*v,Y=Q.Y+B*u+A*v;
            const double Floor=Height(Sky,X,Y);
            if(Floor<-.25 || Sheltered(Sky,X,Y,A,B))return;
            auto& G=Grains[Next];
            if(G.Alive())return;
            Next=(Next+1)%Count;
            const double Twist=(Rand()-.5)*.46;
            const double Reach=(.073+.117*Rand())*Speed;
            const double LiftOff=.527+1.38*Rand()*std::sqrt(Gain);
            G={X,Y,Floor+.0047,A*Reach-B*Twist,B*Reach+A*Twist,LiftOff,
                .318+.384*Rand(),0.,Rand(),.0047+.0096*Rand(),(.27+.43*Rand())*Gain,false};
            ++Started;
        }
        void Tick(const QStorm::Field& Sky,bool Winter,double WX,double WY)
        {
            constexpr double Dt=QStorm::Step;
            if(!Winter || !Sky.Data)
            {
                if(Live || Next || Swirls.front().Period>0.)Reset();
                return;
            }
            const double V=std::sqrt(WX*WX+WY*WY);
            const double Gain=Ramp((V-4.52)/6.81);
            if(Gain>.001)
            {
                const double A=WX/V,B=WY/V;
                for(auto& Q:Swirls)
                {
                    if(Q.Age>=Q.Period)
                    {
                        Q={13.84+10.69*Rand(),18.76+13.84*Rand(),0.,.47+1.24*Rand(),
                            0.,.42+1.17*Rand(),.19+.44*Rand()};
                    }
                    const double Travel=V*Dt*.314;
                    Q.X+=A*Travel;Q.Y+=B*Travel;Q.Age+=Dt;
                    const double T=Q.Age/Q.Period;
                    const double Wave=Ramp(6.*T)*Ramp(1.72-1.91*T);
                    Q.Flux+=Dt*Gain*(52.+128.*Q.Width)*Wave;
                    while(Q.Flux>=1.)
                    {
                        Q.Flux-=1.;
                        Lift(Sky,Q,A,B,Gain,V);
                    }
                }
            }
            else if(Swirls.front().Period>0.)for(auto& Q:Swirls)Q={};
            if(!Live && Gain<=.001)return;
            Live=0;
            for(auto& G:Grains)
            {
                if(!G.Alive())continue;
                G.Age+=Dt;
                if(!G.Alive())continue;
                // A light grain accelerates towards the local boundary-layer
                // flow faster than a compacted fragment. Semi-implicit drag.
                const double k=Dt*(2.3+3.8*G.Seed);
                const double Grip=.261+.195*G.Seed;
                G.U=(G.U+WX*Grip*k)/(1.+k);
                G.V=(G.V+WY*Grip*k)/(1.+k);
                G.W=(G.W-9.81*Dt)/(1.+k*.54);
                G.X+=G.U*Dt;G.Y+=G.V*Dt;G.Z+=G.W*Dt;
                const double Floor=Height(Sky,G.X,G.Y);
                if(Floor<-.25){G.Life=0.;continue;}
                if(G.Z<Floor+.0031)
                {
                    if(G.Rebounded || G.W>-.31 || G.Seed<.35 || V<3.2){G.Life=0.;continue;}
                    G.Z=Floor+.0031;G.W*=-.384;G.U*=.723;G.V*=.723;
                    G.Alpha*=.714;G.Rebounded=true;
                    ++Bounced;
                }
                ++Live;
            }
        }
    };
}
