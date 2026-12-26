#pragma once
// Visual near-field moisture in a single, surveyed shower. Coordinates are
// metres from the shower floor. No transfer out of the water or mirror ledger.
#include "QilanRainModel.h"

namespace QShowerAir
{
    using QShower::V3;
    using QShower::Rack;
    using QShower::Stream;
    using QShower::Bound;
    using QShower::Ease;
    using QShower::Unit;
    inline double Follow(double Value,double Goal,double Seconds,double Tau)
    {
        return Value + (Goal-Value)*(-std::expm1(-Seconds/Tau));
    }
    // These faces stay inside the glass and the wet side of each wall. The
    // open entry still fades softly. Never flood the rest of the bathroom.
    struct Bounds
    {
        V3 Low,High;
        explicit Bounds(const Rack& B):
            Low{B.Left()+.006,B.Deep()?.014:.195,.103},
            High{B.Right()-.007,B.Depth-.019,B.Deep()?2.422:2.318}{}
        V3 Confine(V3 P,double R)const
        {
            return {Bound(P.X,Low.X+R,High.X-R),Bound(P.Y,Low.Y+R,High.Y-R),Bound(P.Z,Low.Z+R,High.Z-R)};
        }
        bool Inside(V3 P)const
        {
            return Low.X<=P.X && P.X<=High.X && Low.Y<=P.Y && P.Y<=High.Y && Low.Z<=P.Z && P.Z<=High.Z;
        }
    };
    struct Trail
    {
        V3 Tip{},Head{},Tail{};
        bool Known=false;
        void Locate(const Stream& S,const Bounds& Box,int Outlet,double Seconds)
        {
            // Follow actual in-flight emission, including the dock rotation,
            // hand sweep, available line pressure and downward ballistic arc.
            const int First=Outlet?QShower::Top:0,End=Outlet?QShower::Ports:QShower::Top;
            V3 Origin{},Velocity{};
            for(int J=First;J<End;++J)
            {
                const auto& Jet=S.Origins[J];
                Origin=Origin+Jet.P;
                Velocity=Velocity+Jet.V;
            }
            Origin=Origin/double(End-First);Velocity=Velocity/double(End-First);
            // Solve for a short, dense column, ending at the first contacted
            // wall, screen or ledge. Last centimetres disperse within the bay.
            V3 EndPoint=Origin;
            const double Flight=Outlet?.405:.367;
            for(int K=1;K<=9;++K)
            {
                const double Time=Flight*K/9.;
                const V3 P=Origin+Velocity*Time+V3{0.,0.,-.5*QShower::Gravity*Time*Time};
                const auto Contact=QShower::PlaneHit(S.Bay,EndPoint,P);
                if(Contact.Type!=QShower::Surface::Free){EndPoint=Contact.P;break;}
                EndPoint=P;
            }
            Tip=Origin;
            const V3 A=Box.Confine(Origin,.046),B=Box.Confine(EndPoint,.052);
            const double Blend=Known?-std::expm1(-Seconds/.148):1.;
            Head=Head+(A-Head)*Blend;Tail=Tail+(B-Tail)*Blend;
            Known=true;
        }
    };
    // Similar to the mirror's sensible heat limit. Only the fraction liable
    // to condense on mixing into cooler, already humid air becomes visible.
    // Liquid droplets and deposited water remain part of QShower::Stream.
    inline double Visibility(double C,double AirC,double RH)
    {
        const double Room=Bound(AirC,16.,32.);
        const double Moist=Bound(RH,18.,91.);
        const double Threshold=26.+.33*(Room-24.)-.042*(Moist-47.);
        const double Saturable=std::min(.0054,std::max(0.,C-22.)*.00028)/.00476;
        const double Contrast=Ease((C-Threshold)/(40.-Threshold));
        const double Chilled=.32+.68*Ease((C-31.)/6.);
        return Chilled*Saturable*Contrast*std::sqrt(Contrast)*(.956+.0023*(Moist-43.));
    }
    struct Cloud
    {
        Trail Trace[2]{};
        double Core[2]{},Cap=0.,Drive=0.,Fan=0.,Clock=0.,LastTime=0.,LastWater=0.;
        bool Exhaust=false;
        V3 Centre{};
        bool Seeded=false;
        bool Active()const{return Cap+Core[0]+Core[1]>.0018;}
        // Secant of the *measured* drawn volume. The outlet temperature
        // already includes the 264 mL branch, cold slug and pressure changes.
        void Observe(const Stream& S,bool Vent,double AirC,double RH)
        {
            const double Seconds=Bound(S.Now-LastTime,0.,.12);
            const double Ml=std::max(0.,S.Reading.Drawn-LastWater);
            LastTime=S.Now;LastWater=S.Reading.Drawn;
            Exhaust=Vent;
            if(!(Seconds>0.))return;
            Fan=Follow(Fan,Vent?1.:0.,Seconds,.92);
            if(!Active() && !(Ml>0.))return;
            const auto& M=S.Mixer;
            const double Flow=M.Rate[0]+M.Rate[1];
            const double Visible=Flow>1.e-6?Visibility(M.Outlet,AirC,RH)*Ml/(Seconds*134.):0.;
            const Bounds Box(S.Bay);
            const double Old=Core[0]+Core[1];
            V3 Anchor{};double Weight=0.;
            for(int J=0;J<2;++J)
            {
                const double Jet=Flow>1.e-6?M.Rate[J]/Flow*Visible:0.;
                if(Jet>.00001)Trace[J].Locate(S,Box,J,Seconds);
                // Geometric lag, then local entrainment. Residual fog does
                // not move with an unpowered hand shower on its way home.
                const double Strength=1.-std::exp(-1.74*Jet);
                Core[J]=Follow(Core[J],Strength,Seconds,Strength>Core[J]?.49:(.99-.25*Fan));
                const auto& Ray=Trace[J];
                if(!Ray.Known)continue;
                Anchor=Anchor+(Ray.Head*.41+Ray.Tail*.59)*Core[J];
                Weight+=Core[J];
            }
            if(Weight>.0001)
            {
                Anchor=Anchor/Weight;
                Anchor.Z=S.Bay.Plate.Z-.445;
                const double Blend=Seeded?-std::expm1(-Seconds/(1.07+.38*(1.-Fan))):1.;
                Centre=Centre+(Box.Confine(Anchor,.166)-Centre)*Blend;Seeded=true;
            }
            // The visible fraction occupies a short spray column and a
            // longer-lived upper mixed layer. No heat persists in a cold jet.
            const double Sum=.5*(Old+Core[0]+Core[1]);
            const double Rate=(1.-.183*Fan)*(S.Bay.Deep()?.93:1.);
            const double Target=Unit(1.28*Sum/(1.+.124*Sum))*Rate;
            Cap=Follow(Cap,Target,Seconds,Target>Cap?3.38:11.84-7.31*Fan);
            Drive=Follow(Drive,Unit(.62*Cap+.48*Sum),Seconds,.93);
            Clock+=Seconds*(.45+.44*Drive+.19*Fan);
            if(!Active() && Visible<.00001)
            {
                Drive=Cap=Core[0]=Core[1]=0.;Seeded=false;
                Trace[0]=Trail{};Trace[1]=Trail{};
            }
        }
    };
}
