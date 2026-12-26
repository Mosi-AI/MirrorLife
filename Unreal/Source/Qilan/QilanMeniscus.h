#pragma once
// Axisymmetric open vessels and lidded pots. All lengths are cm, time in
// seconds, volume in mL.  No engine dependency: the CPU verification and
// the live renderer use exactly the same hydrostatic and outlet equations.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace QPour
{
    constexpr double Circle=3.14159265358979323846;
    constexpr double Gravity=980.665;
    inline double Bound(double T,double A,double B){return T<A?A:T>B?B:T;}
    inline double Sat(double T){return Bound(T,0.,1.);}
    inline double RadiusFactor(double Z){return std::sqrt((std::max)(0.,1.-Z*Z));}
    struct Ring{double R=0.,H=0.;};
    struct Form
    {
        static constexpr int Limit=24;
        Ring P[Limit]{};
        int N=0;
        double Capacity=0.,Radius=0.;
        // Outlet area of a closed spout, zero for a rim.
        double Orifice=0.;
        bool Add(double R,double H)
        {
            if(N>=Limit || !(R>0.) || !std::isfinite(H) || !std::isfinite(R) || (N && H<=P[N-1].H))return false;
            if(N)Capacity+=Frustum(P[N-1].R,R,H-P[N-1].H);
            Radius=(std::max)(Radius,R);
            P[N++]={R,H};return true;
        }
        const Ring& Rim()const{return P[N-1];}
        static double Frustum(double A,double B,double Dh){return (Circle/3.)*Dh*(A*A+A*B+B*B);}
        static double Slice(double R,double X)
        {
            if(X>=R)return Circle*R*R;
            if(X<=-R)return 0.;
            const double U=X/R;
            return R*R*(std::acos(-U)+U*RadiusFactor(U));
        }
        // D is measured along the local unit normal to the free surface.
        // Nz is the signed cosine of that normal with the cup's axis. The
        // circular segments are integrated exactly on fully flooded spans.
        // Split at both silhouette tangencies before Gaussian quadrature.
        double Below(double Nz,double Plane)const
        {
            const double S=RadiusFactor(Nz);
            double V=0.;
            for(int J=1;J<N;++J)
            {
                const auto A=P[J-1],B=P[J];
                const double Dh=B.H-A.H,Dr=B.R-A.R;
                if(S<1.e-7)
                {
                    const double U=Sat((Plane/Nz-A.H)/Dh);
                    if(Nz>0.)V+=Frustum(A.R,A.R+Dr*U,Dh*U);
                    else V+=Frustum(A.R+Dr*U,B.R,Dh*(1.-U));
                    continue;
                }
                const double X=(Plane-Nz*A.H)/S,DX=-Nz*Dh/S;
                if(X>=A.R && X+DX>=B.R){V+=Frustum(A.R,B.R,Dh);continue;}
                if(X<=-A.R && X+DX<=-B.R)continue;
                double T[4]={0.,0.,0.,1.};
                int K=1;
                for(double Sign : {-1.,1.})
                {
                    const double Div=DX-Sign*Dr;
                    if(std::abs(Div)<1.e-11)continue;
                    const double U=(Sign*A.R-X)/Div;
                    if(U>.00000001&&U<.99999999)T[K++]=U;
                }
                if(K==3 && T[1]>T[2])std::swap(T[1],T[2]);
                T[K]=1.;
                for(int I=0;I<K;++I)
                {
                    const double M=.5*(T[I]+T[I+1]),W=.5*(T[I+1]-T[I]);
                    const double R=A.R+M*Dr,Y=X+M*DX;
                    if(Y<=-R)continue;
                    if(Y>=R){V+=Frustum(R-W*Dr,R+W*Dr,Dh*2.*W);continue;}
                    constexpr double U[4]={.1834346424956498,.525532409916329,.7966664774136267,.9602898564975363};
                    constexpr double Weights[4]={.362683783378362,.3137066458778873,.2223810344533745,.1012285362903763};
                    double Area=0.;
                    for(int G=0;G<4;++G)
                    {
                        const double D=W*U[G];
                        Area+=Weights[G]*(Slice(R+D*Dr,Y+D*DX)+Slice(R-D*Dr,Y-D*DX));
                    }
                    V+=W*Dh*Area;
                }
            }
            return Bound(V,0.,Capacity);
        }
        double PlaneFor(double Nz,double Volume)const
        {
            double Low=1.e6,High=-1.e6;
            const double S=RadiusFactor(Nz);
            for(int I=0;I<N;++I)
            {
                Low=(std::min)(Low,P[I].H*Nz-P[I].R*S);
                High=(std::max)(High,P[I].H*Nz+P[I].R*S);
            }
            if(Volume<=0)return Low;
            if(Volume>=Capacity)return High;
            for(int I=0;I<22;++I)
            {
                const double Mid=(Low+High)*.5;
                if(Below(Nz,Mid)<Volume)Low=Mid;else High=Mid;
            }
            return (Low+High)*.5;
        }
        // The visible column ends at the first wet surface or inside wall.
        // Every pair of successive rings bounds a convex frustum. If its two
        // endpoints are inside the bore, the whole segment is inside too.
        // Distances and coordinates in cm, U is local world-up (unit).
        double ThreadDepth(double X,double Y,double Z,double Ux,double Uy,double Uz,double ToPool)const
        {
            if(N<2 || Uz<1.e-5 || !(ToPool>0.))return 0.;
            const double Top=Bound(Z,P[0].H,Rim().H);
            double From=0.;
            for(int J=N-1;J>0;--J){
                const auto& A=P[J-1];const auto& B=P[J];
                if(Top<=A.H)continue;
                double To=(std::min)(ToPool,(Top-A.H)/Uz);
                const auto Inside=[&](double Depth){
                    const double F=Sat((Top-Uz*Depth-A.H)/(B.H-A.H));
                    const double R=A.R+(B.R-A.R)*F;
                    const double Dx=X-Depth*Ux,Dy=Y-Depth*Uy;
                    return Dx*Dx+Dy*Dy<=R*R;
                };
                if(!Inside(To)){
                    for(int I=0;I<22;++I){
                        const double M=.5*(From+To);
                        if(Inside(M))From=M;
                        else To=M;
                    }
                    return From;
                }
                if(To>=ToPool)return To;
                From=To;
            }
            return From;
        }
        double LowLip(double Nz)const{return Rim().H*Nz-Rim().R*RadiusFactor(Nz);}
    };
    struct Discharge
    {
        double Amount=0.,Speed=0.,Head=0.,Left=0.;
    };
    inline Discharge Outlet(const Form& Bowl,double Nz,double Volume,double OutletPlane,double Dt)
    {
        if(Volume<1.e-7 || Dt<=0.)return {};
        const double S=RadiusFactor(Nz);
        // Inversion cannot retain liquid in an open cup, even once the rim
        // becomes horizontal. A narrow neck throttles the emptying of a pot.
        const double Left=(Bowl.Orifice<=0. && Nz<-.08)?0.:Bowl.Below(Nz,OutletPlane);
        const double Excess=Volume-Left;
        if(Excess<=.000001)return {0.,0.,0.,Left};
        const double H=(std::max)(0.,Bowl.PlaneFor(Nz,Volume)-OutletPlane);
        const double Jet=std::sqrt(2.*Gravity*H);
        double Rate=0.;
        if(Bowl.Orifice>0.)Rate=.646*Bowl.Orifice*Jet;
        else
        {
            const double R=Bowl.Rim().R;
            const double Arc=Bound(H/((std::max)(S,.055)*R),0.,1.);
            // Integrate over the wetted chord of an inclined brim. Correct
            // the wide-weir limit to account for taper towards the sides.
            const double W=2.*R*std::sqrt(Arc*(2.-Arc));
            Rate=.631*(2./3.)*.708*Jet*W*H;
            if(Nz<-.05)Rate=(std::max)(Rate,Volume*(2.+9.*Sat((-Nz-.05)*3.)));
        }
        // Snap only sub-drop tails. Never lose a fractional mL, and never
        // debit more liquid than the rim can release in this substep.
        double Qty=(std::min)(Rate*Dt,Excess);
        if(Excess<.022 && (Nz<.0 || Bowl.Orifice>0.))Qty=Excess;
        return {Qty,.817*Jet,H,Left};
    }
    // Solute entries are mL-equivalents of tea, coffee, orange juice,
    // milk, pear and plum. Water fills the remaining volume. Legacy color
    // samples can carry an unspecified equivalent in Dye.
    struct Mix
    {
        static constexpr int Count=6;
        double Ml=0.,Dye=0.;
        double Portion[Count]{};
        // Tea equivalent, in ml. Passive scalar: never enters mass, heat, Extra,
        // Ratio, drink type, soap, or ice. Pending film flux can be negative.
        double Infusion=0.;
        double TeaDose()const
        {
            return (std::min)((std::max)(0.,Infusion),(std::max)(0.,Ml-Dye));
        }
        Mix Optical()const
        {
            Mix View=*this;
            const double T=TeaDose();
            View.Portion[0]+=T; View.Dye+=T; View.Infusion=0.;
            return View; // for appearance only; never add this back to a reservoir
        }
        void SaturateTea(double& Dry)
        {
            if(Infusion<=0.)return;
            const double Wet=TeaDose();
            Dry+=Infusion-Wet; Infusion=Wet;
        }
        void Add(double Amount,double Pigment,int Type=0)
        {
            const double Volume=(std::max)(Amount,0.);
            const double Color=Bound(Pigment,0.,Volume);
            Ml+=Volume;Dye+=Color;
            if(Type>0 && Type<=Count)Portion[Type-1]+=Color;
        }
        void Accumulate(const Mix& Q,double Scale)
        {
            Ml+=Q.Ml*Scale;Dye+=Q.Dye*Scale;
            Infusion+=Q.Infusion*Scale;
            for(int J=0;J<Count;++J)Portion[J]+=Q.Portion[J]*Scale;
        }
        void Add(const Mix& Q){Accumulate(Q,1.);}
        double Ratio()const{return Ml>1.e-8?Sat(Dye/Ml):0.;}
        int Dominant(int Fallback=0)const
        {
            if(Dye<=1.e-8)return 0;
            double Largest=0.;
            for(int J=0;J<Count;++J)if(Portion[J]>Largest){Fallback=J+1;Largest=Portion[J];}
            return Fallback;
        }
        // Relative density increment at full strength. Linear partial
        // volumes make splitting or mixing a sample mass-conserving.
        double Extra(int Fallback=0)const
        {
            if(Dye<=1.e-12)return 0.;
            constexpr double Gain[Count]={.004,.013,.045,.029,.048,.055};
            double Sum=0.,Left=Dye;
            for(int J=0;J<Count;++J){Sum+=Gain[J]*Portion[J];Left-=Portion[J];}
            if(Fallback>0 && Fallback<=Count && Left>0.)Sum+=Gain[Fallback-1]*Left;
            return Sum/Dye;
        }
        Mix Sample(double Amount)const
        {
            if(Ml<=0. || Amount<=0.)return {};
            if(Amount>=Ml)return *this;
            Mix Result;
            Result.Accumulate(*this,Amount/Ml);
            return Result;
        }
        Mix Take(double Amount)
        {
            Mix Result=Sample(Amount);
            if(Result.Ml>=Ml)*this={};
            else Accumulate(Result,-1.);
            return Result;
        }
        void Retain(double DyeLeft)
        {
            const double Fraction=Dye>0.?Sat(DyeLeft/Dye):0.;
            for(double& P:Portion)P*=Fraction;
            Dye*=Fraction;
        }
    };
    // One damped lateral mode. Signed angular displacement follows the
    // effective gravity in the accelerating frame. f^2=g k tanh(k h).
    struct Slosh
    {
        double X=0.,Y=0.,U=0.,V=0.;
        void Step(double Ax,double Ay,double Radius,double H,double Dt)
        {
            const double K=1.84118/(std::max)(Radius,1.);
            const double W2=Gravity*K*std::tanh(K*(std::max)(.22,H));
            const double Drag=.496*std::sqrt(W2);
            const double Span=Bound(Dt,0.,.25);
            const int Steps=1+int(Span*150.);
            const double Sub=Span/Steps;
            for(int I=0;I<Steps;++I)
            {
                U+=Sub*(W2*(Bound(Ax/Gravity,-.47,.47)-X)-Drag*U);
                V+=Sub*(W2*(Bound(Ay/Gravity,-.47,.47)-Y)-Drag*V);
                X=Bound(X+Sub*U,-.59,.59);
                Y=Bound(Y+Sub*V,-.59,.59);
            }
        }
    };
}

