#pragma once
#include <cmath>

// Small finite heat balances for one pressed steel sheet and four portions.
// Temperatures in C, heat in joules, capacities in J/K. No engine dependency.
namespace QBaking
{
constexpr int Rolls=4;
constexpr double SheetCapacity=475.,CavityCapacity=4770.,Ambient=21.;
constexpr double GramSteam=2257.;
constexpr double Limit(double X,double A=0.,double B=1.){return X<A?A:X>B?B:X;}
constexpr double Positive(double X){return X<0.?0.:X;}
inline double Ramp(double A,double B,double X){const double U=Limit((X-A)/(B-A));return U*U*(3.-2.*U);}
inline double Bigger(double X,double Y){return X>Y?X:Y;}
struct Place
{
    double Inside=0.;          // volume fraction in the hot box
    double Contact=0.;         // 0 on the rack/counter, 1 on the enamel pan
    double Orientation=1.;     // authored top dot plate normal
    double End=0.;             // signed offset along the fan path
};
struct Face
{
    double C=Ambient,Water=0.,Initial=0.,Dose=0.;
    void Reset(double Grams){C=Ambient;Water=Initial=Grams;Dose=0.;}
    double Dry()const{return Limit(1.-Water/Initial);}
    double Gold()const{return Limit(1.-std::exp(-1.44*Dose));}
    double Toast()const{return Ramp(2.06,4.85,Dose);}
    double Evolve(double J,double Capacity,double Dt,double Sugar)
    {
        C+=J/Capacity;
        // Evaporation slows the rise before browning. Only latent heat
        // actually available in the skin can leave this node.
        const double Vapour=Limit(Positive((C-69.)*.00118)*Dt,0.,
                                 Limit((C-63.)*Capacity/GramSteam,0.,Water));
        Water-=Vapour;C-=Vapour*GramSteam/Capacity;
        const double Reaction=Limit((C-108.)/56.,0.,3.35);
        Dose=Limit(Dose+Dt*.00091*Reaction*Reaction*Sugar*(.16+.84*Dry()),0.,12.);
        return Vapour*GramSteam;
    }
};
struct Portion
{
    Face Top,Base;
    double Core=Ambient,Mass=.07,Water=0.,Original=0.,Sugar=1.,Set=0.,Latent=0.;
    void Reset(int I)
    {
        constexpr double M[Rolls]={.069,.077,.082,.091};
        constexpr double S[Rolls]={1.,1.06,.887,1.21};
        Mass=M[I];Sugar=S[I];Core=Ambient;Set=Latent=0.;
        Top.Reset(Mass*23.);Base.Reset(Mass*12.);
        Water=Original=Mass*(I<2?168.:192.);
    }
    double Capacity()const{return Mass*2740.;}
    double Stored()const{return Capacity()*(.127*(Top.C-Ambient)+.094*(Base.C-Ambient)+.779*(Core-Ambient));}
    double Hot()const{return Bigger(Top.C,Base.C);}
    double Colour()const{return Top.Gold()*.69+Base.Gold()*.31;}
    double Char()const{return Bigger(Top.Toast(),Base.Toast());}
    int Stage()const
    {
        if(Char()>.172)return 4;  // scorched
        if(Set>.934 && Colour()>.43)return 3;
        if(Set>.51)return 2;
        return (Set>.005 || Hot()>49.)?1:0;
    }
};
struct Rack
{
    Portion Bread[Rolls];
    Place Where[Rolls];
    double Sheet=Ambient,Inside=0.;
    Rack(){Reset();}
    void Reset()
    {
        Sheet=Ambient;
        for(int I=0;I<Rolls;++I)Bread[I].Reset(I);
    }
    double Stored()const
    {
        double J=SheetCapacity*(Sheet-Ambient);
        for(const auto& A:Bread)J+=A.Stored()+A.Latent;
        return J;
    }
    // Return the net energy supplied by the room, for conservation tests.
    // The appliance's own controller already handles exhaust, venting, standby
    // cooling and the circuit. Deduct *only* the live load from the cavity.
    double Step(double Dt,double& Air,int Program,double Fan,double Relay,double Door)
    {
        if(!(Dt>0. && Dt<=1.00001))return 0.;
        const double Open=Limit(Door);
        const double Radiation=Limit(Relay)*(1.-Open);
        const double Convection=Limit(Fan);
        const double Exposure=Limit(Inside)*(1.-.19*Open);
        const double PlateAir=(Air-Sheet+Radiation*(Program<2?3.:6.))*
                              Exposure*(3.96+Convection*1.72);
        const double PlateRoom=(Ambient-Sheet)*(1.-Exposure)*2.25;
        double PlateW=PlateAir+PlateRoom,OvenW=PlateAir,RoomW=PlateRoom;
        for(int I=0;I<Rolls;++I)
        {
            Portion& Loaf=Bread[I];
            const Place& L=Where[I];
            const double Upright=Ramp(-.43,.43,L.Orientation);
            const double Support=Limit(L.Contact);
            const double Exposed=Limit(L.Inside)*(1.-.19*Open);
            const double EndGain=1.+.061*Limit(-L.End,-1.,1.);
            const double Area=(I==0?.947:I==1?.978:I==2?1.018:1.064);
            const double Conduct=(I<2?.091:.093)*Area;
            double Through[2]={0.,0.};
            Face* Parts[2]={&Loaf.Top,&Loaf.Base};
            for(int K=0;K<2;++K)
            {
                Face& Skin=*Parts[K];
                const double Above=(K==0?Upright:1.-Upright);
                const double Press=Support*(1.-Above);
                const double Free=1.-Press*.88;
                const double Rate=(.164+Above*.088+Convection*.127)*Area*Free*EndGain;
                const double Heater=(Program==3?79.:Program==2?45.:Program==1?14.:7.)*Radiation;
                const double FromOven=Rate*Exposed*(Air-Skin.C+Heater*(.18+.82*Above));
                const double FromRoom=(Ambient-Skin.C)*(.091+Above*.056)*Area*Free*(1.-Exposed);
                const double FromSheet=(Sheet-Skin.C)*Press*.231*Area;
                Through[K]=(Skin.C-Loaf.Core)*Conduct*(K==0?1.069:.944);
                OvenW+=FromOven;RoomW+=FromRoom;PlateW-=FromSheet;
                const double Gain=(FromOven+FromRoom+FromSheet-Through[K])*Dt;
                Loaf.Latent+=Skin.Evolve(Gain,Loaf.Capacity()*(K==0?.127:.094),Dt,Loaf.Sugar);
            }
            const double Heat=Loaf.Capacity()*.779;
            Loaf.Core+=(Through[0]+Through[1])*Dt/Heat;
            const double Steam=Limit((Loaf.Core-98.7)*Heat/GramSteam,0.,Loaf.Water);
            Loaf.Water-=Steam;Loaf.Core-=Steam*GramSteam/Heat;Loaf.Latent+=Steam*GramSteam;
            Loaf.Set=Bigger(Loaf.Set,.88*Ramp(52.,94.,Loaf.Core)+.12*(Loaf.Top.Dry()+Loaf.Base.Dry())*.5);
        }
        Air-=OvenW*Dt/CavityCapacity;
        Sheet+=PlateW*Dt/SheetCapacity;
        return RoomW*Dt;
    }
};
} // namespace QBaking
