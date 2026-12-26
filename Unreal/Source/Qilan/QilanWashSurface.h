#pragma once

// Water surface of a loaded pull-out tub. All lengths in cm, doses in mL.
// The wet cross-sections are horizontal slices of galley_counter._dish_drawer.
// Header-only so the exact shape and response can be tested without an engine.
#include <cmath>
namespace QDrawerWater
{
inline double Cap(double X,double Lo,double Hi){return X<Lo?Lo:X>Hi?Hi:X;}
inline double Abs(double X){return X<0.?-X:X;}
constexpr double Pi=3.14159265358979323846;
constexpr double XCore=21.9,YCore=24.3;
constexpr double CornerFactor=3.1214451522580524; // 16*sin(pi/16): 8 segments per quarter
constexpr int Edge=4,XInner=32,YInner=34;
constexpr int NX=XInner+2*Edge+1,NY=YInner+2*Edge+1;
constexpr int Vertices=NX*NY,Triangles=2*(NX-1)*(NY-1);
inline double Radius(double Z)
{
    if(Z<.1)return .3+5.*Z;
    if(Z<.3)return .8+2.5*(Z-.1);
    if(Z<.7)return 1.3+1.25*(Z-.3);
    return 1.8+(.2/1.1)*(Z-.7);
}
inline double Dose(double H)
{
    // Integrate the swept rounded rectangle exactly between its profile
    // knots, subtracting the raised drain and motor/filter covers. No
    // centimetres-to-litres multiplier: a cubic centimetre is one mL.
    constexpr double Knots[]={0.,.1,.3,.7,.75,.9,1.02};
    double Sum=0.;
    for(int K=0;K<6 && Knots[K]<H;++K)
    {
        const double Low=Knots[K],High=Cap(H,Low,Knots[K+1]);
        const double A=Radius(Low),B=Radius(High);
        const double Basin=4.*XCore*YCore+2.*(XCore+YCore)*(A+B)+CornerFactor*(A*A+A*B+B*B)/3.;
        const double Filter=Low<.75?8.3:Low<.9?7.6:2.1;
        const double Drain=Low<.9?3.4:2.9;
        Sum+=(High-Low)*(Basin-Pi*(Filter*Filter+Drain*Drain));
    }
    return Sum;
}
inline double Level(double Ml)
{
    // The metered drawer tops out at 1800 mL. Keep the free surface below
    // the arm hub even if a future program exceeds its intended capacity.
    if(Ml<=0.)return 0.;
    double A=0.,B=.848;
    for(int K=0;K<21;++K)
    {
        const double Mid=.5*(A+B);
        if(Dose(Mid)<Ml)A=Mid;
        else B=Mid;
    }
    return .5*(A+B);
}

struct FSlosh
{
    double Last=0.,Speed=0.,Tilt=0.,Drift=0.,Wave=0.,Time=0.;
    bool Idle()const{return Tilt==0. && Drift==0. && Speed==0. && Wave==0.;}
    void Wake(double U,bool Rinsed)
    {
        Last=U;Speed=0.;Tilt=0.;Drift=0.;Wave=Rinsed?.85:.36;Time=0.;
    }
    void Move(double U,double Dt,double H)
    {
        if(!(Dt>0.))return;
        // Reversal of the drawer starts a damped longitudinal mode. Its
        // frequency follows shallow-water k*tanh(kh), independent of the
        // program timer. A loaded rack limits the impulse at each reversal.
        const double V=Cap((U-Last)*.527/Dt,-1.63,1.63);
        const double Delta=V-Speed;
        Speed=V;Last=U;
        if(Abs(Delta)>.00001)
        {
            Drift=Cap(Drift-.68*Delta,-.485,.485);
            Wave=Cap(Wave+.52*Abs(Delta),0.,1.);
        }
        if(Idle())return;
        constexpr double K=Pi/.468;
        const double W2=9.81*K*std::tanh(K*.01*Cap(H,.24,.848));
        const double Damp=1.17*std::sqrt(W2);
        double R=Cap(Dt,0.,1.);
        Time+=R;
        while(R>1.e-7)
        {
            const double T=Cap(R,0.,.028);
            Drift-=T*(W2*Tilt+Damp*Drift);
            Tilt=Cap(Tilt+Drift*T,-.111,.111);
            R-=T;
        }
        Wave*=std::exp(-1.68*Dt);
        if(Wave<.001)Wave=0.;
        if(Abs(Drift)<.0019 && Abs(Tilt)<.0013){Drift=0.;Tilt=0.;}
    }
};

struct FSample
{
    double X,Y,Z;
    float Alpha,Foam;
};
struct FCoord{double Core,EdgeU;};
inline FCoord Axis(int I,int N,double Size)
{
    // Tighter intervals at the meniscus. A square-to-disc mapping joins
    // the two straight flanks into a quarter round at each corner.
    constexpr double R[]={0.,.38,.72,.90,1.};
    if(I<Edge)return {-Size,-R[Edge-I]};
    if(I>Edge+N)return {Size,R[I-Edge-N]};
    return {Size*((2.*(I-Edge))/N-1.),0.};
}
inline FSample Sample(int I,int J,double H,const FSlosh& S,bool Detergent)
{
    const FCoord A=Axis(I,XInner,XCore),B=Axis(J,YInner,YCore);
    const double P=A.EdgeU*std::sqrt(1.-.5*B.EdgeU*B.EdgeU);
    const double Q=B.EdgeU*std::sqrt(1.-.5*A.EdgeU*A.EdgeU);
    const double Rim=P*P+Q*Q;
    const double X=A.Core+P*1.44,Y=B.Core+Q*1.44;
    const double Deep=Cap(H/.4,0.,1.);
    double Pulse=0.,Scum=0.;
    if(S.Wave>.0)
    {
        const double R=std::sqrt((X+1.7)*(X+1.7)+(Y-3.3)*(Y-3.3));
        const double A0=std::sin(.492*R-4.32*S.Time);
        const double A1=std::sin(.627*X-.218*Y-5.17*S.Time);
        const double A2=std::cos(.326*X+.792*Y+4.42*S.Time);
        Pulse=(.026*A0+.015*A1+.011*A2)*S.Wave;
        Scum=Cap((A1+A2+.31*A0-1.16)*.147,0.,.119)*S.Wave;
    }
    const double Tilt=S.Tilt*Cap(X/23.34,-1.,1.);
    // Smooth capillary lift on the sub-centimetre wall transition only.
    const double Bank=Rim*Rim*Rim*Rim;
    const double Rise=Deep*(.018*Bank+Tilt+Pulse);
    const double Z=Cap(H+Rise,.001,1.009);
    // A 0.5% margin for the faceted 32-sided profile, plus 0.19 mm
    // running clearance for both floating-point transforms. The radius
    // law is concave, hence triangle interiors stay inside the tub too.
    const double Safe=Radius(Z)*.994-.019;
    const double Glass=Cap(H/.11,0.,1.)*(Detergent?.169:.124);
    const double Foam=(Scum+Bank*.029)*(Detergent?1.:.208)*Deep;
    return {A.Core+P*Safe,B.Core+Q*Safe,Z,float(Glass),float(Foam)};
}
} // namespace QDrawerWater

