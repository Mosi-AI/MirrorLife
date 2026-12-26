#pragma once
#include "QilanMeniscus.h"

// Local first moments of the filled part of a vessel. All distances are cm,
// volumes mL. The radial coordinate is positive along the horizontal part of
// the upward surface normal, so a leaning fill shifts to the negative side.
namespace QFirstMoment
{
    struct Centre
    {
        double Ml=0.,Radial=0.,Z=0.;
    };

    inline Centre Below(const QPour::Form& Form,double Nz,double Plane)
    {
        Centre C;
        const double S=QPour::RadiusFactor(Nz);
        for(int J=1;J<Form.N;++J)
        {
            const auto A=Form.P[J-1],B=Form.P[J];
            const double Dh=B.H-A.H,Dr=B.R-A.R;
            double T[4]={0.,0.,0.,1.};
            int K=1;
            if(S<1.e-7)
            {
                const double Fill=QPour::Sat((Plane/Nz-A.H)/Dh);
                if(Nz>0.)T[1]=Fill;
                else {T[0]=Fill;T[1]=1.;}
            }
            else
            {
                // Split at tangencies of the liquid plane with the wall.
                const double X=(Plane-Nz*A.H)/S,Dx=-Nz*Dh/S;
                for(double Side:{-1.,1.})
                {
                    const double Den=Dx-Side*Dr;
                    if(std::abs(Den)<1.e-11)continue;
                    const double U=(Side*A.R-X)/Den;
                    if(U>1.e-8 && U<1.-1.e-8)T[K++]=U;
                }
                if(K==3 && T[1]>T[2])std::swap(T[1],T[2]);
                T[K]=1.;
            }
            for(int I=0;I<K;++I)
            {
                const double M=.5*(T[I]+T[I+1]),W=.5*(T[I+1]-T[I]);
                if(W<1.e-14)continue;
                // Full frusta have cubic axial moment, hence the two-point
                // Gauss rule is exact. Use eight points on partial sections.
                const double H=A.H+M*Dh,R=A.R+M*Dr;
                const double Offset=Plane-Nz*H;
                if(S>=1.e-7 && Offset+S*R+W*std::abs(S*Dr-Nz*Dh)<=0.)continue;
                const bool Full=S<1.e-7 || Offset-S*R-W*std::abs(S*Dr+Nz*Dh)>=0.;
                constexpr double X8[]={.1834346424956498,.525532409916329,.7966664774136267,.9602898564975363};
                constexpr double W8[]={.362683783378362,.3137066458778873,.2223810344533745,.1012285362903763};
                for(int Q=0;Q<(Full?1:4);++Q)
                {
                    const double U=W*(Full?.5773502691896257645:X8[Q]);
                    const double Weight=W*Dh*(Full?1.:W8[Q]);
                    for(double Sign:{-1.,1.})
                    {
                        const double Z=H+Sign*U*Dh,Radius=R+Sign*U*Dr;
                        const double X=Full?Radius:(Plane-Nz*Z)/S;
                        const double Dv=Weight*QPour::Form::Slice(Radius,X);
                        C.Ml+=Dv;C.Z+=Z*Dv;
                        if(std::abs(X)<Radius)
                        {
                            const double R2=Radius*Radius-X*X;
                            C.Radial-=(2./3.)*Weight*R2*std::sqrt(R2);
                        }
                    }
                }
            }
        }
        if(C.Ml>1.e-9){C.Radial/=C.Ml;C.Z/=C.Ml;}
        else C={};
        return C;
    }
}
