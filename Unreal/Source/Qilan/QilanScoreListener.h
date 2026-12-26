#pragma once
#include <cmath>
#include <cstdint>

// Direct branch only. World metres: +X east, +Y south, +Z up.
// Keep the existing Hear6 early paths and late return independent.
namespace QScore
{
struct FSeatMix
{
    int Pan[7]{};   // Signed 1/10000, positive right
    int Level[7]{}; // Linear pressure, 10000 = Hear6
};

namespace SeatDetail
{
struct FEmitter
{
    double X,Y,Z,RadiusSquared,Energy,FrontX,FrontY;
};
// Plan F equivalent radiators. Radius^2 = mean squared aperture offset
// + 0.22^2 metres. Energy sets the reference listener to unity after
// source directivity. Positions for the electric strings are the cabinets.
inline constexpr FEmitter Emitters[7]={
    {41.11264301,16.50045994,-6.00600033,0.149040741921,20.151740742224, 0.,0.}, // Piano
    {39.02183006,21.23266930,-6.33614594,0.345797324678,67.047584843162, 0.,0.}, // Kit
    {36.11265764,13.63928255,-6.45650005,0.057906499924, 7.975798032403, 0.79493993,-0.60668815},
    {41.04045651,14.40790680,-5.87654086,0.049792499993, 8.545854399029, 0.,0.}, // Violin
    {37.12740227,17.64711386,-6.08562021,0.180469162597,27.010302871085, 0.,0.}, // Xylo
    {37.83864730,14.60048996,-6.27438127,0.073898563538, 6.015302278512, 0.,0.}, // Zheng
    {42.12852380,13.63188130,-6.42849994,0.057906499850,11.487860194397,-0.79238572,-0.61002039}
};

inline int Fixed(double Value) noexcept
{
    return static_cast<int>(Value*10000.+(Value<0.?-.5:.5));
}
}

inline FSeatMix SeatMix(double X,double Y,double Z,double ForwardX,double ForwardY) noexcept
{
    FSeatMix Mix{};
    if (!(std::abs(X)<=1.e6 && std::abs(Y)<=1.e6 && std::abs(Z)<=1.e6 &&
          std::abs(ForwardX)<=1.e6 && std::abs(ForwardY)<=1.e6))
    {
        X=38.757; Y=12.047; Z=-5.836; ForwardX=.368; ForwardY=5.144;
    }
    // A vertical gaze has no defined horizontal right vector. Narrow the
    // stereo image continuously for the last degree instead of flipping it.
    const double F2=ForwardX*ForwardX+ForwardY*ForwardY;
    const double T=F2<1./4096.?1.-4096.*F2:0.;
    const double H=1./std::sqrt(F2+T*T/8192.);
    const double RightX=-ForwardY*H,RightY=ForwardX*H;
    for (int I=0;I<7;++I)
    {
        const SeatDetail::FEmitter& S=SeatDetail::Emitters[I];
        const double DX=S.X-X,DY=S.Y-Y,DZ=S.Z-Z;
        const double D2=DX*DX+DY*DY+DZ*DZ;
        // Unit 3-D direction except inside a source aperture. C2 join.
        const double A=1.-D2/(3.24*S.RadiusSquared);
        const double Blur=A>0.?S.RadiusSquared*A*A*A:0.;
        Mix.Pan[I]=SeatDetail::Fixed((DX*RightX+DY*RightY)/std::sqrt(D2+Blur));
        const double R2=D2+S.RadiusSquared;
        double Lobe=1.;
        if (S.FrontX!=0. || S.FrontY!=0.)
        {
            // Soft version of the two cabinets' 1 kHz forward lobe.
            const double C=-(DX*S.FrontX+DY*S.FrontY)/std::sqrt(R2);
            Lobe=.72+.14*(C+std::sqrt(C*C+.01));
        }
        // Finite-source inverse-square energy with a bounded room bed.
        // The soft knee has unit slope at unity and approaches +8%.
        const double Pressure=std::sqrt(.46*.46+S.Energy*Lobe*Lobe/R2);
        const double Over=Pressure-1.;
        Mix.Level[I]=SeatDetail::Fixed(Over>0.?1.+.08*Over/(.08+Over):Pressure);
    }
    return Mix;
}
}

// Acoustical route of the two decoupled felt leaves in the B2 score suite.
// Metres. Gain and clarity are linear, pan is positive to listener right.
// Pressure is applied after the entire room return, including its late tail.
namespace QScore
{
struct FPassage
{
    int Gain=10000,Clear=10000,Focus=0,Pan=0,Zone=0,Inner=0,Outer=0;
    // The audio thread consumes one coherent word; zoning is game-thread only.
    std::uint64_t Pack()const noexcept
    {
        return std::uint64_t(Gain)|(std::uint64_t(Clear)<<14)|
            (std::uint64_t(Focus)<<28)|(std::uint64_t(Pan+10000)<<42);
    }
};
struct FAcoustics : FSeatMix { FPassage Air; };

inline FAcoustics HallMix(double X,double Y,double Z,double FX,double FY,double Recital,double Prelude) noexcept
{
    using SeatDetail::Fixed;
    auto Unit=[](double V){return V>0.?(V<1.?V:1.):0.;};
    auto Smooth=[&](double V){V=Unit(V);return V*V*(3.-2.*V);};
    auto Sq=[](double V){return V*V;};
    auto Blend=[](double A,double B,double T){return A+T*(B-A);};
    // Sliding travel includes the trim overlap. State is the *accepted*
    // displacement after collision, not the operator's request to close.
    const double In=Unit((1.401*Recital-.00545)/1.39555);
    const double Out=Unit((1.377*Prelude-.00545)/1.37155);
    FAcoustics Mix{};
    auto& P=Mix.Air;
    // No through path within the seal overlap. A positive free width, even
    // below half a telemetry unit, must not masquerade as a fully shut leaf.
    auto Opening=[](double A){const int N=SeatDetail::Fixed(A);return A>0.&&N==0?1:N;};
    P.Inner=Opening(In);P.Outer=Opening(Out);
    constexpr double Y1=9.208,X2=35.;
    const double X1=42.2375-.5*1.39555*In,Y2=8.9035-.5*1.37155*Out;
    const bool Deck=Z> -7.09&&Z< -2.79;
    const bool Hall=Deck&&X>35.44&&X<42.81&&Y>=Y1&&Y<23.07;
    // Only the auditorium extends above the suspended vestibule ceiling.
    const bool Foyer=Deck&&Z< -3.74&&X>=X2&&X<42.81&&Y>5.89&&Y<Y1;
    const bool Passage=Deck&&Z< -3.74&&X>25.38&&X<X2&&Y>7.18&&Y<9.12;
    if(!(Hall||Foyer||Passage)||!(std::abs(FX)<=2.&&std::abs(FY)<=2.))
    {
        P.Zone=3;P.Gain=0;P.Clear=0;
        static_cast<FSeatMix&>(Mix)=SeatMix(41.54,Y1,-5.5,0.,1.);
        return Mix;
    }
    P.Zone=Hall?0:Foyer?1:2;
    // Outside, listen to the mix reaching the inner opening. No emitter can
    // become louder by approaching it from behind a wall. Keep the returns.
    // Range starts at the nearest point of the clear slot, not its centre.
    // For any valid crossing (including the jamb side of a partly open leaf)
    // this is zero on the plane. Beyond the reveal use the full path length.
    auto Near=[&](double Depth,double Across,double Half)
    {
        const double Edge=std::abs(Across)-Half;
        return std::sqrt(Sq(Depth)+(Edge>0.?Sq(Edge):0.));
    };
    const double R1=Near(Y1-Y,X1-X,.5*1.39555*In);
    const double U=Hall?0.:Smooth(R1/.92);
    const double AX=Blend(X,X1,U),AY=Blend(Y,Y1,U),AZ=Blend(Z,-5.64,U);
    const double H=1./std::sqrt(FX*FX+FY*FY+1.e-8);
    FX*=H;FY*=H;
    static_cast<FSeatMix&>(Mix)=SeatMix(AX,AY,AZ,FX,FY);
    for(int I=0;I<7;++I)
    {
        const auto& E=SeatDetail::Emitters[I];
        const double DX=E.X-AX,DY=E.Y-AY;
        const double Dist=std::sqrt(DX*DX+DY*DY+Sq(E.Z-AZ)+E.RadiusSquared);
        const double Front=Unit((DX*FX+DY*FY)/Dist*.5+.5);
        const double Shadow=1.-.19*Sq(1.-Front)*(1.-U);
        // Preserve the calibrated pressure bounds and the unmodified room bus.
        // The extra distance knee opens up the contrast between bench and aisle.
        const double Far=Dist>1.6?Dist-1.6:0.;
        const double Att=Shadow/(1.+.095*Far+.016*Far*Far);
        Mix.Level[I]=4600+int(.5+double(Mix.Level[I]-4600)*Att);
    }
    if(Hall)return Mix;
    // At the sill a listener within the opening sees both edges at grazing
    // incidence. Use projected angular coverage there, tapering to the free
    // area in the far field. Pressure is proportional to sqrt(energy).
    auto Flux=[&](double Depth,double Across,double Half,double A,double R)
    {
        if(A<=0. || A>=1. || R>=1.40)return A;
        auto Edge=[&](double T){return T/std::sqrt(Sq(T)+Sq(Depth));};
        const double View=Unit(.5*(Edge(Half-Across)+Edge(Half+Across)));
        return A+(1.-A)*View*(1.-Smooth(R/1.40));
    };
    const double Rise=Sq(.34*(Z+5.64));
    const double D1=Blend(R1,std::sqrt(Sq(X1-X)+Sq(Y1-Y)+Rise),Smooth(R1/1.40));
    const double K=Smooth(R1/1.06);
    double Power=Flux(Y1-Y,X1-X,.5*1.39555*In,In,R1);
    double Loss=1.+.295*D1;
    double Range=D1,V=0.;
    // Blend bounded directions, never positions. Moving the source point
    // through the listener reverses left/right near the outer threshold.
    const double Spread=.31+Sq(.5*(Z+5.64));
    const double Norm=1./std::sqrt(Sq(X1-X)+Sq(Y1-Y)+Spread);
    double AimX=(X1-X)*Norm,AimY=(Y1-Y)*Norm;
    if(Passage)
    {
        const double Depth=X2-X;
        const double R2=Near(Depth,Y2-Y,.5*1.37155*Out);
        const double D2=Blend(R2,std::sqrt(Sq(Depth)+Sq(Y2-Y)+Rise),Smooth(R2/1.40));
        const double D12=std::sqrt(Sq(X1-X2)+Sq(Y1-Y2));
        Power*=Flux(Depth,Y2-Y,.5*1.37155*Out,Out,R2);
        // Match the foyer and its derivative at the outer sill, then
        // transition into the second spreading field over a walking pace.
        V=Smooth(Depth/1.18);
        Range=Blend(D1,D12,V);
        Loss=Blend(Loss,(1.+.295*D12)*(1.+.30*D2),V);
        const double Back=Depth+.32; // virtual source behind the reveal
        const double Inv=1./std::sqrt(Sq(Back)+Sq(Y2-Y)+Spread);
        AimX=Blend(AimX,Back*Inv,V);
        AimY=Blend(AimY,(Y2-Y)*Inv,V);
    }
    const double Side=-FY*AimX+FX*AimY;
    const double Facing=Unit(.5+.5*(FX*AimX+FY*AimY));
    const double Transfer=std::sqrt(Power)*(1.-K*.14*Sq(1.-Facing))/Loss;
    const double Boundary=Passage?Smooth((X-25.38)/2.2):1.;
    P.Gain=Opening(Unit(Transfer*Boundary));
    P.Clear=Fixed(Unit(Blend(1.,(.16+.48*In)*(.72+.28*Facing)/(1.+Range*.08),K)*
                           Blend(1.,.32+.25*Out,V)));
    P.Focus=Fixed(K*Blend(.947,.986,V));
    P.Pan=Fixed(.94*Side*Smooth(R1/.66));
    return Mix;
}

// Transfer of the entire stereo room through the two apertures. Per-channel
// 1-pole at 1.15 kHz in parallel with a clear path. The common gain matrix
// slews with 11 ms time constant; changing direction cannot restart a note.
struct FPassageDSP
{
    double Coef[5]{1.,0.,0.,1.,1.},Target[5]{1.,0.,0.,1.,1.};
    double Low[2]{};
    std::uint64_t Last=~std::uint64_t(0);
    int Quiet=0;
    void Aim(std::uint64_t Bits) noexcept
    {
        if(Last==Bits)return;
        const bool First=Last==~std::uint64_t(0);
        const double G=double(Bits&16383)*.0001;
        const double F=double((Bits>>28)&16383)*.0001;
        const double A=double((Bits>>42)&32767)*.0001*.78539816339744831;
        const double L=F*std::cos(A)*.70710678118654752;
        const double R=F*std::sin(A)*.70710678118654752;
        Target[0]=G*(1.-F+L);Target[1]=G*L;Target[2]=G*R;Target[3]=G*(1.-F+R);
        Target[4]=double((Bits>>14)&16383)*.0001;
        if(First)for(int J=0;J<5;++J)Coef[J]=Target[J];
        if(G>0.)Quiet=0;
        Last=Bits;
    }
    void Apply(std::int16_t* Data,int Frames,std::uint64_t Bits) noexcept
    {
        Aim(Bits);
        constexpr double Rate=44100.;
        const double K=1.-std::exp(-1./(.011*Rate));
        const double B=1.-std::exp(-6.283185307179586*1150./Rate);
        auto Short=[](double A)->std::int16_t{return std::int16_t(A<=-32768.?-32768:A>=32767.?32767:std::lround(A));};
        for(int I=0;I<Frames;++I,Data+=2)
        {
            for(int J=0;J<5;++J)
            {
                const double Delta=Target[J]-Coef[J];
                Coef[J]=std::abs(Delta)<1.e-12?Target[J]:Coef[J]+K*Delta;
            }
            for(int J=0;J<2;++J)
            {
                Low[J]+=B*(double(Data[J])-Low[J]);
                if(std::abs(Low[J])<1.e-20)Low[J]=0.;
            }
            if((Bits&16383)==0)
            {
                if(Quiet<6615)++Quiet;
                if(Quiet>=6615)
                {
                    Data[0]=Data[1]=0;
                    for(int J=0;J<4;++J)Coef[J]=0.;
                    continue;
                }
            }
            const double L=Low[0]+Coef[4]*(double(Data[0])-Low[0]);
            const double R=Low[1]+Coef[4]*(double(Data[1])-Low[1]);
            Data[0]=Short(Coef[0]*L+Coef[1]*R);
            Data[1]=Short(Coef[2]*L+Coef[3]*R);
        }
    }
};
}
