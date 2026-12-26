#pragma once
#include "QilanMist.h"

// Copper-kettle condensate only. Existing grill smoke and pan vapour keep
// their own cheaper solver. cm, real seconds, world-space detached wisps.
namespace QCondense
{
using QMist::FPoint;
using QMist::FDrop;
using QMist::FSource;
using QBoil::Bound;
using QBoil::Smooth;

constexpr int Slots=112;
inline double Alpha(const FDrop& D)
{
    const double P=Bound(D.Opacity,0.,1.);
    // A laminated cloud of overlapping lobes must still transmit the
    // wall grain. Thicken the condensation zone near the nozzle, then
    // dilute individual droplets as ambient air mixes into the cloud.
    const double A=D.Age/D.Life,Young=1.-Smooth((A-.126)/.345);
    const double Thickness=(.264+.144*Young)*(.87+.26*D.Seed);
    return Thickness*Bound(.39*P+.67*std::sqrt(P),0.,.955);
}

struct FTrain
{
    struct FFog
    {
        FPoint Origin;
        double Speed=0.;
        bool Mouth=false;
    };
    FDrop Drop[Slots];
    FFog Track[Slots];
    int Next=0,Serial=0,Count=0;
    double Clock=0.,Budget=0.;
    bool Valid=false;
    FPoint Last;

    static double Noise(double T){return QMist::FCloud::Rand(T);}
    void Spawn(const FSource& S)
    {
        const int Slot=Next;
        Next=(Next+1)%Slots;
        FDrop& D=Drop[Slot];FFog& H=Track[Slot];
        const double J=double(++Serial),Q=Bound(S.Strength,0.,1.);
        const bool Rim=S.Vent==QBoil::EVent::Rim;
        const double Seed=Noise(J+15.614),R=std::sqrt(Noise(J*1.0781+.471));
        const double T=J*2.3999632297+Noise(J*1.57+.223)*.9;
        // Emit across the true circular section, perpendicular to the spout
        // even when someone lifts the kettle. No positions through the lip.
        const double XY=std::sqrt(S.Out.X*S.Out.X+S.Out.Y*S.Out.Y);
        const FPoint Side=XY>1.e-8?FPoint{-S.Out.Y/XY,S.Out.X/XY,0.}:FPoint{1.,0.,0.};
        const FPoint Up={-S.Out.Z*Side.Y,S.Out.Z*Side.X,S.Out.X*Side.Y-S.Out.Y*Side.X};
        const FPoint Radial=Side*std::cos(T)+Up*std::sin(T);
        H.Mouth=Rim;H.Origin=S.P;H.Speed=Q;
        D.P=S.P+Radial*(S.Width*R*(Rim?.665:.636));
        const double Beat=.951+.093*std::sin(8.236*Clock)+.058*std::cos(3.907*Clock);
        const double V=Rim?(7.+15.2*Q):(13.8+31.*Q);
        D.V=S.Out*(V*Beat)+Radial*(Rim?.43:1.89)+FPoint{0.,0.,1.6+2.2*Q};
        D.Age=0.;D.Seed=Seed;
        D.Life=(.805+.332*Q+.327*Seed+.212*Bound(S.Humidity,.15,.92))*(1.-.136*S.Extractor);
        D.Density=(.47+.53*Q)*std::sqrt(Q)*(.543+.45*Noise(2.71*J+1.77));
        D.Size=(Rim?1.12:.85)+(.542+1.083*Q)*R+.379*Seed;
        D.Aspect=(Rim?1.33:1.21)+.46*Seed;
        D.Opacity=D.Scale=0.;
    }

    void Evolve(const FSource& S,double Dt,double Attenuation)
    {
        Clock+=Dt;
        const double Draft=Bound(S.Extractor,0.,1.);
        if(S.Enable && S.Strength>.001)
        {
            const double Flux=std::sqrt(Bound(S.Strength,0.,1.));
            const double Drift=.986+.065*std::cos(Clock*6.118)+.054*std::sin(Clock*2.67);
            Budget+=Dt*(12.8+41.7*Flux)*Drift;
            while(Budget>=1.){Budget-=1.;Spawn(S);}
        }
        else Budget=0.;
        Count=0;
        for(int I=0;I<Slots;++I)
        {
            FDrop& D=Drop[I];
            if(!D.Live())continue;
            D.Age+=Dt;
            if(!D.Live())continue;
            const FFog& H=Track[I];
            const double A=D.Age/D.Life,Z=D.P.Z-H.Origin.Z;
            // Coherent rolls driven by buoyancy and entrained room air,
            // with a smaller seed-dependent curl at the edges. Constrain
            // fresh aperture mist until it has cleared the raised cover.
            const double Lift=H.Mouth?Smooth((Z-9.6)/5.7):Smooth((Z-.7)/7.);
            const double Eddy=Clock*3.71-Z*.235+H.Origin.X*.071;
            const double Ribbon=Clock*5.51+D.Seed*7.91+Z*.22;
            const double Fringe=Smooth((A-.128)/.322);
            const double Swing=(4.366+6.51*H.Speed)*Lift*(1.+.236*Fringe);
            const double DriftAngle=6.283185307*D.Seed+.84*std::sin(Eddy*.68+Z*.155);
            const double Flare=Fringe*(.219+.796*D.Seed);
            const FPoint Curl={Swing*(std::cos(Eddy)+.57*std::sin(Ribbon)+Flare*std::sin(DriftAngle)),
                Swing*(.87*std::sin(Eddy*.91)+.54*std::cos(Ribbon*1.25)+Flare*std::cos(DriftAngle)),
                1.62*std::cos(Eddy*1.5)+Fringe*3.13*std::sin(Ribbon-.42*Z)};
            const FPoint Toward=S.Intake-D.P;
            const FPoint Pull=Toward*(Draft*18.63*Lift/std::sqrt(Toward.Norm2()+89.));
            const double Buoyancy=13.9+13.85*H.Speed+2.98*D.Seed;
            const FPoint Goal=S.Air*Lift+Curl+Pull+FPoint{0.,0.,Buoyancy};
            const double Drag=H.Mouth?3.44:3.82+1.38*A;
            const FPoint V0=D.V;
            D.V=D.V+(Goal-D.V)*(1.-std::exp(-Dt*Drag));
            D.P=D.P+(V0+D.V)*(.5*Dt);
            // Dim before the hood, faster under active extraction.
            const double Above=S.Intake.Z-D.P.Z;
            // Do not impose an invisible ceiling when someone carries the
            // kettle out from under the 97 x 34 cm concealed extractor.
            const double Cover=(1.-Smooth((std::abs(Toward.X)-46.6)/6.))*
                (1.-Smooth((std::abs(Toward.Y+3.1)-15.4)/4.4));
            const double Captured=1.-Cover*(1.-Smooth(Above/(5.7+Draft*11.4)));
            const double FadeIn=Smooth((A-.012)/.125);
            const double FadeOut=1.-Smooth((A-.19)/.808);
            D.Opacity=Bound(D.Density*FadeIn*FadeOut*Attenuation*Captured,0.,1.);
            D.Scale=D.Size*(.496+1.94*A)+(1.106+1.04*D.Seed)*A;
            if(H.Mouth)D.Scale*=.78+.22*Lift;
            ++Count;
        }
    }

    void Step(const FSource& S,double Dt)
    {
        if(S.Range>=590. || (Valid && (S.P-Last).Norm2()>55.*55.))
        {
            if(Valid)*this=FTrain{};
            if(S.Range>=590.)return;
        }
        if(!S.Enable && !Count)return;
        Last=S.P;Valid=true;
        const double Delta=Bound(Dt,0.,1.);
        const double Near=1.-Smooth((S.Range-367.)/222.);
        // Individual birth times remain separated at e.g. 8 fps. Time does
        // not scale with the oven clock, even at sixtyfold forced boiling.
        const int N=1+int(Delta*86.);
        for(int I=0;I<N;++I)Evolve(S,Delta/N,Near);
    }
};
}
