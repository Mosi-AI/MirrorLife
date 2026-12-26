#pragma once
#include "QilanMeniscus.h"

// Coupling between an open vessel and one free surface. Coordinates are cm
// along world up, relative to the authored cup axis. Volumes are mL. There
// is no saved time debt and no second copy of a cup's liquid inventory.
namespace QImmerse
{
    constexpr double Atmosphere=101325./(998.2*9.80665)*100.;
    constexpr double FreshKgPerMl=.0009982;
    // Chaos integrates gravity separately. Without this correction the same
    // implicit drag divisor would also dilute the supporting force at zero
    // velocity and produce spurious sinking that increases on long frames.
    inline double GravityCorrection(double G,double Dt,double Drag)
    {
        const double W=Dt*Drag;
        return G*Dt*W/(1.+W);
    }

    struct Bath
    {
        double Nz=1.,Level=0.,Inside=0.,Displaced=0.,Wet=0.;
        double Low=0.,High=0.,Arc=0.;
        bool Open()const{return Wet>0. && Arc>0.;}
    };
    struct Air
    {
        // Equivalent volume of the trapped gas at one atmosphere. Negative
        // means vented. Zero means completely flooded, with no air to expand.
        double AtSurface=-1.;
    };
    struct Flow
    {
        double In=0.;
        QPour::Mix Out;
    };
    struct Total
    {
        // Compensate many small exchanges at a moving waterline.
        double Ml=0.,Carry=0.;
        void Add(double Delta)
        {
            const double Change=Delta-Carry,Sum=Ml+Change;
            Carry=(Sum-Ml)-Change;Ml=Sum;
        }
    };
    struct Ledger
    {
        Total In,Out,Dye,Net,Tea;
        void Post(const Flow& Q)
        {
            if(Q.In>0.){In.Add(Q.In);Net.Add(Q.In);}
            if(Q.Out.Ml>0.){Out.Add(Q.Out.Ml);Dye.Add(Q.Out.Dye);Tea.Add(Q.Out.Infusion);Net.Add(-Q.Out.Ml);}
        }
    };

    inline Bath Sample(const QPour::Form& Bowl,double ShellMl,double Wet,double Nz,double Plane)
    {
        Bath B;
        if(Bowl.N<2 || Bowl.Orifice>0. || !(Bowl.Capacity>0.) || !(Wet>0.) ||
           !(ShellMl>0.) || !std::isfinite(Nz) || !std::isfinite(Plane) ||
           !std::isfinite(Wet) || !std::isfinite(ShellMl))return B;
        B.Nz=QPour::Bound(Nz,-1.,1.);B.Level=Plane;B.Wet=QPour::Sat(Wet);
        const auto Rim=Bowl.Rim();
        const double Mid=Rim.H*B.Nz,Swing=Rim.R*QPour::RadiusFactor(B.Nz);
        B.Low=Mid-Swing;B.High=Mid+Swing;
        // One waterline, not the cup's own internal sloshing surface.
        // Use the actual frusta for the bore, the rigid field's projected
        // coverage only for the dry shell, handle and any attached saucer.
        B.Inside=Bowl.Below(B.Nz,B.Level);
        B.Displaced=ShellMl*B.Wet+B.Inside;
        if(Plane>B.Low)
            B.Arc=Plane>=B.High || Swing<1.e-9?1.:
                 std::acos(QPour::Bound((Mid-Plane)/Swing,-1.,1.))/QPour::Circle;
        return B;
    }

    inline double Equilibrium(const QPour::Form& Bowl,const Bath& B,double Ml,Air& Gas)
    {
        // A partly exposed rim communicates with the atmosphere. A tilted,
        // fully submerged mouth vents all air below its highest edge.
        if(B.Level<B.High || B.Nz>=0.){Gas={};return B.Inside;}
        const double MaxPocket=(Bowl.Capacity-Bowl.Below(B.Nz,B.High))*
                               (1.+(B.Level-B.High)/Atmosphere);
        if(Gas.AtSurface<0.)Gas.AtSurface=(std::max)(0.,Bowl.Capacity-Ml);
        Gas.AtSurface=(std::min)(Gas.AtSurface,MaxPocket);
        if(Gas.AtSurface<=1.e-10)return Bowl.Capacity;
        // Boyle's law, evaluated at the internal interface rather than at
        // the rim. The interface may be above the lake when a full inverted
        // glass is lifted with its mouth still sealed by water.
        const double S=QPour::RadiusFactor(B.Nz);
        double Lo=B.High,Hi=Lo;
        for(int I=0;I<Bowl.N;++I)
            Hi=(std::max)(Hi,Bowl.P[I].H*B.Nz+Bowl.P[I].R*S);
        for(int I=0;I<23;++I)
        {
            const double Mid=.5*(Lo+Hi);
            const double AirMl=Bowl.Capacity-Bowl.Below(B.Nz,Mid);
            if(AirMl*(1.+(B.Level-Mid)/Atmosphere)>Gas.AtSurface)Lo=Mid;
            else Hi=Mid;
        }
        // Compute from pressure to avoid residual pump noise from bisection.
        const double Pressure=(std::max)(.5,1.+(B.Level-.5*(Lo+Hi))/Atmosphere);
        return QPour::Bound(Bowl.Capacity-Gas.AtSurface/Pressure,0.,Bowl.Capacity);
    }

    inline Flow Step(const QPour::Form& Bowl,const Bath& B,Air& Gas,QPour::Mix& Drink,double Dt)
    {
        Flow Q;
        if(!std::isfinite(Dt) || Dt<=0. || Dt>.5)return Q;
        if(!B.Open() || Bowl.Orifice>0. || Bowl.N<2){Gas={};return Q;}
        const double Target=Equilibrium(Bowl,B,Drink.Ml,Gas);
        const double R=Bowl.Rim().R,Area=QPour::Circle*R*R;
        const double Span=(std::min)(Dt,1./24.);
        const int N=(std::max)(1,int(std::ceil(Span*120.-1.e-10)));
        const double Sub=Span/N;
        for(int J=0;J<N;++J)
        {
            const double Gap=Target-Drink.Ml;
            if(std::abs(Gap)<1.e-7)break;
            // Flow over a short arc is limited by wetted perimeter times
            // head. A fully submerged mouth is limited by the opening area.
            // Limit the jet when air and water share the opening.
            const double Depth=(std::max)(0.,B.Level-B.Low);
            const double Head=std::abs(Gap)/Area;
            const double JetHead=Gap>0.?(std::min)(Head,Depth):Head;
            const double Weir=2.*QPour::Circle*R*B.Arc*(Gap>0.?Depth:Depth+Head)*(2./3.);
            const double Opening=(std::min)(Area,Weir);
            const double Jet=.62*Opening*std::sqrt(2.*QPour::Gravity*JetHead);
            const double Rate=(std::min)(Jet,5.*Bowl.Capacity);
            const double Qty=(std::min)(std::abs(Gap),Rate*Sub);
            if(!(Qty>0.))break;
            if(Gap>0.)
            {
                const double Before=Drink.Ml;
                Drink.Ml=(std::min)(Target,Drink.Ml+Qty);
                Q.In+=Drink.Ml-Before;
            }
            else
            {
                const auto Part=Drink.Take(Qty);
                Q.Out.Add(Part);
            }
        }
        return Q;
    }
}
