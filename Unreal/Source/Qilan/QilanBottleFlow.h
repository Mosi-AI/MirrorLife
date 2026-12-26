#pragma once
#include "QilanMeniscus.h"

// Separate from the open cup weir. The constriction and shoulder of a
// bottle trap a finite pool at shallow tip angles. Flow is limited by the
// flooded part of the neck and the return path for air through that neck.
// Units are centimetres, seconds and mL. No independent liquid inventory.
namespace QBore
{
    struct Cut
    {
        double Retained=0.,Radius=0.,Sill=0.;
    };

    inline Cut Section(const QPour::Form& Bowl,double Nz)
    {
        using namespace QPour;
        const double S=RadiusFactor(Nz);
        Cut Result{0.,Bowl.Rim().R,Bowl.LowLip(Nz)};
        // A downstream sill retains upstream liquid. It does not retain
        // liquid in the part of the neck already below the sill. Integrate
        // just the upstream frustum, then step back to the next one.
        Form Span;
        Span.N=2;Span.Capacity=Bowl.Capacity;
        double Edge=Result.Sill;
        bool Neck=true;
        for(int I=Bowl.N-1;I>0;--I){
            const auto A=Bowl.P[I-1],B=Bowl.P[I];
            Span.P[0]=A;Span.P[1]=B;
            Result.Retained+=Span.Below(Nz,Edge);
            const double Low=A.H*Nz-A.R*S;
            Edge=(std::max)(Edge,Low);
            if(A.R>Bowl.Radius*.79)Neck=false;
            if(Neck){
                Result.Radius=(std::min)(Result.Radius,A.R);
                if(A.R<=Bowl.Rim().R+.025)Result.Sill=(std::max)(Result.Sill,Low);
            }
        }
        Result.Retained=Bound(Result.Retained,0.,Bowl.Capacity);
        return Result;
    }

    inline QPour::Discharge Outlet(const QPour::Form& Bowl,double Nz,double Volume,double Dt)
    {
        using namespace QPour;
        if(Volume<1.e-8 || !(Dt>0.) || Bowl.N<2)return {};
        Nz=Bound(Nz,-1.,1.);
        const auto Throat=Section(Bowl,Nz);
        const double Left=Throat.Retained;
        double Excess=Volume-Left;
        if(Excess<=.000001)return {0.,0.,0.,Left};
        const double R=Throat.Radius,S=RadiusFactor(Nz);
        const double Area=Circle*R*R;
        const double Diameter=2.*R;
        const double AirLimit=.405*Area*std::sqrt(Gravity*Diameter);
        // Integrating only the amount avoids advancing the cup clock twice.
        // All simultaneous dyes and density corrections are still handled
        // once by the common Take() call, including on a low-rate stream.
        const int Count=(std::max)(1,(std::min)(24,int(std::ceil(120.*Dt))));
        const double Step=Dt/Count;
        double Released=0.,Momentum=0.,FirstHead=0.;
        for(int I=0;I<Count && Excess>.000001;++I){
            const double Plane=Bowl.PlaneFor(Nz,Volume-Released);
            const double Head=(std::max)(0.,Plane-Bowl.LowLip(Nz));
            if(I==0)FirstHead=Head;
            const double Width=Diameter*(std::max)(S,.025);
            const double Wetted=Form::Slice(R,Diameter*Sat(Head/Width)-R);
            const double Effective=(std::max)(.43*Head,Head-.52*Width);
            const double Jet=std::sqrt(2.*Gravity*Effective);
            // At full bore liquid and air must share the same aperture.
            // Counterflow limits sustained flow even at strong inversion.
            const double Free=.64*Wetted*Jet;
            const double T=Sat((Wetted/Area-.55)/.42);
            const double Rate=Free+T*T*(3.-2.*T)*((std::min)(Free,AirLimit)-Free);
            double Take=(std::min)(Rate*Step,Excess);
            if(Excess<.012 && Nz<0.)Take=Excess;
            if(!(Take>0.))break;
            Released+=Take;Excess=Volume-Left-Released;Momentum+=Take*.817*Jet;
        }
        return {Released,Released>0.?Momentum/Released:0.,FirstHead,Left};
    }
}
