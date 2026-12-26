#pragma once
// Small, deterministic optical and surfactant model for glazed tableware.
// cm, real seconds, mL of retained dispenser gel. Soil is coverage, not a
// second inventory of beverage. No renderer, Chaos, or frame-time globals.
#include "QilanSoak.h"

namespace QCare
{
inline double Sat(double X){return QSoak::Clamp01(X);}
inline double Hi(double A,double B){return A>B?A:B;}
inline double Lo(double A,double B){return A<B?A:B;}
inline double Reach(double Current,double Target,double Rate){
    return Target>Current?Target-(Target-Current)*std::exp(-Rate):Current;
}
inline double Clear(double Current,double Dose){
    if(Dose<=0.)return Current;
    const double V=Current*std::exp(-Dose);
    return V<.0012?0.:V;
}
struct Point
{
    double X=0.,Y=0.,Z=0.;
    double Sq(Point Q)const{
        const double A=X-Q.X,B=Y-Q.Y,C=Z-Q.Z;
        return A*A+B*B+C*C;
    }
    double Radius()const{return std::sqrt(X*X+Y*Y);}
};
struct Span{double R,H;};
inline double At(const Span* P,int N,double X,bool Height=false)
{
    auto Axis=[Height](const Span& A){return Height?A.R:A.H;};
    auto Value=[Height](const Span& A){return Height?A.H:A.R;};
    for(int I=1;I<N;++I)if(X<=Axis(P[I])){
        const double Alpha=Sat((X-Axis(P[I-1]))/Hi(1.e-5,Axis(P[I])-Axis(P[I-1])));
        return Value(P[I-1])+(Value(P[I])-Value(P[I-1]))*Alpha;
    }
    return N>0?Value(P[N-1]):0.;
}
// Revolved interior of CaddyPlate measured from its imported, centred mesh.
// The raised celadon stripe sits on a 2 mm wide section near r=10.1.
inline double Plate(double R)
{
    constexpr Span P[]={{0.,-.25},{4.9,-.25},{5.97,-.23},{7.09,-.12},
                         {8.,.30},{9.58,1.},{10.30,1.20},{10.7,1.15},{10.88,1.01}};
    return At(P,9,R,true);
}
// Upper support of the separate, imported 13-cell collision plate. Its rim
// is lightly asymmetric about X. The measured support planes were checked
// against 8190 rays (0.062 mm maximum error). Do not increase the sensor
// tolerance to span the difference between this and the optical surface.
inline double Bearing(Point P)
{
    const double X=P.X,Y=std::abs(P.Y);
    double H=Hi(-.12116,.36683*X-2.29958);
    H=Hi(H,.31711*X+.17161*Y-2.29999);
    H=Hi(H,.18028*X+.31226*Y-2.30112);
    H=Hi(H,-.00993*X+.36043*Y-2.30269);
    H=Hi(H,-.18342*X+.31769*Y-2.30413);
    H=Hi(H,-.30717*X+.18882*Y-2.30515);
    H=Hi(H,-.36056*X-2.3056);
    const double R=P.Radius();
    return Lo(H,R>10.30?Plate(R):1.20);
}
// A lowered pad is not a cleaning stroke. Count only its tangential travel
// while the lower face actually covers an exposed mark. Limits are in cm.
inline double Footprint(Point Q,double X,double Y,double Z)
{
    const double H=std::abs(Q.Z+Z);
    if(H>=.265 || std::abs(Q.X)>=X || std::abs(Q.Y)>=Y)return 0.;
    return QSoak::Ramp((.265-H)/.149)*
           QSoak::Ramp((X-std::abs(Q.X))/.29)*QSoak::Ramp((Y-std::abs(Q.Y))/.29);
}
inline double Stroke(bool Down,bool Touched,double Centimetres,double Seconds,double Pressure)
{
    if(!Down || !Touched || Seconds<=0. || Pressure<=.022 || Centimetres<=Seconds*.70)return 0.;
    return Lo(141.*Seconds,Centimetres)*QSoak::Ramp((Pressure-.022)/.135);
}
// Lasting tea/coffee tide plus two resolved local deposits. Foam never
// appears from mechanical wiping alone. Retained gel stays in the non-
// potable ledger on evaporation until actual rinse water can take it away.
struct Stamp
{
    Point P{};
    double R=0.,Pigment=0.,Fat=0.;
    int Tone=0;
    QSoak::Foam Gel{};
    double Dirt()const{return Hi(Pigment,Fat);}
    double Soap()const{return Sat(Gel.Ml/.033);}
    bool Empty()const{return !Pigment && !Fat && Gel.Ml<1.e-9;}
    double Lather(double Wet)const{
        if(Gel.Ml<1.e-9)return 0.;
        const double Foam=QSoak::Ramp(Wet*3.2)*QSoak::Ramp((Gel.Ml-.002)/.020)*Gel.Bubbles;
        // A negative value identifies a dry, unfoamed trace to the shader.
        return Foam>.01?Foam:-Soap();
    }
    double Wipe(double Travel,double WaterMl,double GelMl)
    {
        if(Travel<=.000001 || (Empty() && (GelMl<.002 || WaterMl<.45)))return 0.;
        const double Damp=QSoak::Ramp((WaterMl-.45)/4.45);
        const double Amount=Lo(GelMl,.00265*Damp*Travel*QSoak::Ramp(GelMl/.032));
        const double Kept=Amount>0.?Amount-Gel.Store(Amount,.048):0.;
        const double Detergent=QSoak::Ramp((Gel.Ml-.002)/.014)*Damp;
        Pigment=Clear(Pigment,Travel*(.002+.056*Damp+.121*Detergent));
        Fat=Clear(Fat,Travel*(.001+.006*Damp+.181*Detergent));
        if(Detergent>0.){
            Gel.Bubbles=Reach(Gel.Bubbles,.97,Travel*Detergent*.72);
            Gel.Dryness*=std::exp(-.4*Travel*Damp);
        }
        return Kept;
    }
    double Flush(double WaterMl)
    {
        if(WaterMl<=0. || Empty())return 0.;
        const double A=Soap();
        Pigment=Clear(Pigment,WaterMl*(.027+.031*A));
        Fat=Clear(Fat,WaterMl*(.0012+.021*A));
        return Gel.Rinse(WaterMl,6.3);
    }
    void Pack(float* D,double Wet)const{
        D[0]=float(P.X);D[1]=float(P.Y);D[2]=float(P.Z);D[3]=Empty()?0.f:float(R);
        D[4]=float(Pigment);D[5]=float(Fat);D[6]=float(Tone);D[7]=float(Lather(Wet));
    }
};

struct Film
{
    Stamp Dot[2]{};
    double Line=0.,Level=0.,Radius=0.,Idle=0.;
    double Pending=0.,AtLevel=0.,AtRadius=0.;
    int Hue=0,Waiting=0;
    double Smear()const{return Hi(Line,Hi(Dot[0].Pigment,Dot[1].Pigment));}
    double Oil()const{return Hi(Dot[0].Fat,Dot[1].Fat);}
    double Stock()const{return Dot[0].Gel.Ml+Dot[1].Gel.Ml;}
    double Clean()const{return Sat((1.-Smear())*(1.-Oil())*(1.-.78*Sat(Stock()/.052)));}
    void Forget(){Pending=0.;Idle=0.;Waiting=0;}
    void Steep(double Dt,double H,double R,double Strength,int Color)
    {
        if(Dt<=0. || R<.1 || Color<1 || Strength<.025){Forget();return;}
        if(Waiting!=Color || std::abs(AtLevel-H)>.118){
            Forget();AtLevel=H;AtRadius=R;Waiting=Color;
        }
        const double Previous=Idle;Idle+=Dt;
        const double Active=Hi(0.,Idle-.77)-Hi(0.,Previous-.77);
        const double Shade=Color==2?.83:Color==6?.76:Color==1?.66:Color==4?.37:.41;
        if(Active<=0.)return;
        Pending=Reach(Pending,Shade*std::sqrt(Sat(Strength)),Active*.106);
        if(Pending>Line){Level=AtLevel;Radius=AtRadius;Line=Pending;Hue=Color;}
    }
    Stamp* Target(Point P,double R)
    {
        int Slot=-1;
        double Best=1.e12;
        for(int I=0;I<2;++I)if(!Dot[I].Empty()){
            const double D=P.Sq(Dot[I].P);
            const double Nearby=Hi(.87,.81*(R+Dot[I].R));
            if(D<Nearby*Nearby && D<Best){Slot=I;Best=D;}
        }
        if(Slot<0){
            for(int I=0;I<2;++I)if(Dot[I].Empty()){
                Dot[I]=Stamp{};Dot[I].P=P;Dot[I].R=R;return &Dot[I];
            }
            // Never move a live detergent parcel to a distant, later spill.
            return nullptr;
        }
        return &Dot[Slot];
    }
    void Drop(Point P,double Ml,double Dye,int Tone)
    {
        if(Ml<=0. || Dye<=.0001 || Tone<=0)return;
        const double R=Lo(2.61,.62+.63*std::sqrt(Ml));
        if(auto* S=Target(P,R)){
            const double Gain=Sat(Dye/Ml);
            S->R=Lo(2.85,std::sqrt(S->R*S->R+Lo(.72,Ml)*.32));
            S->Pigment=Reach(S->Pigment,Gain*(Tone==2?.79:.61),.86*Dye);
            if(Tone==4)S->Fat=Reach(S->Fat,.23*Gain,.9*Dye);
            if(!S->Tone || Gain>S->Pigment)S->Tone=Tone;
        }
    }
    void Food(Point P,double Duration,int Type)
    {
        if(Duration<=0. || !Type)return;
        const bool Citrus=Type==1;
        if(auto* S=Target(P,Citrus?1.2:Type==2?1.84:2.19)){
            S->Pigment=Reach(S->Pigment,Citrus?.19:Type==2?.34:.43,Duration*.55);
            S->Fat=Reach(S->Fat,Citrus?.049:Type==2?.41:.76,Duration*.79);
            if(!S->Tone)S->Tone=Citrus?3:7;
        }
    }
    // Water through the mouth mixes above the old level. A little clear
    // water poured into dark coffee cannot strip a ring higher up the cup.
    void Inside(double WaterMl,double Depth,double Concentration)
    {
        if(WaterMl<=0. || Concentration>.08)return;
        const double Access=QSoak::Ramp((Depth-Level+.38)/.52);
        if(Access>0.){Line=Clear(Line,WaterMl*.022*Access);Forget();}
    }
    double Rinse(Point P,double WaterMl)
    {
        double Total=0.,W[2]={};
        for(int I=0;I<2;++I)if(!Dot[I].Empty()){
            const double ReachCm=Dot[I].R+1.29;
            W[I]=QSoak::Ramp(1.-P.Sq(Dot[I].P)/(ReachCm*ReachCm));
            Total+=W[I];
        }
        double Taken=0.;
        for(int I=0;I<2;++I)if(W[I]>0.)Taken+=Dot[I].Flush(WaterMl*W[I]/Hi(1.,Total));
        return Taken;
    }
    // Integrated spray exposure, not time since the start button. The
    // machine only recirculates during enabled wash and rinse stages.
    double Machine(double Wash,double Warm,double RinseSec,double Facing,bool OpenMouth=true)
    {
        const double Access=.15+.85*Sat(Facing);
        const double Agitation=Access*(.0027*Wash+.00465*Warm+.00125*RinseSec);
        const double Grease=Access*(.00105*Wash+.0054*Warm+.00024*RinseSec);
        if(Agitation<=0.)return 0.;
        if(OpenMouth){Forget();Line=Clear(Line,Agitation);}
        double Removed=0.;
        for(auto& S:Dot){
            S.Pigment=Clear(S.Pigment,Agitation);
            S.Fat=Clear(S.Fat,Grease);
            Removed+=S.Gel.Rinse(Access*(Wash+RinseSec)*.36,6.3);
        }
        return Removed;
    }
};
}
