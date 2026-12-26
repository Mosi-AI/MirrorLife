#pragma once
// F49 electric strings only. Keep QScore::Pick responsible for the string
// and QScore::Fingering responsible for the base note and all other instruments.
#include "QilanScoreCore.h"
#include "QilanScorePick.h"

namespace QScore::Crown
{
struct FCourse
{
    double AxisMM,NutYMM,NutZMM,RadiusMM,RelCos,RelSin;
};
// String anchor measurements relative to scoreluthier.Board. These remain
// valid if the instrument is translated or yawed. Units inside this file: mm.
inline constexpr FCourse Courses[]={
    {647.635933,-17.500006,10.277981,.53340,.9999779540,-.0066401416},
    {647.672246,-10.500002,10.487842,.40640,.9999970151,-.0024433023},
    {647.690688,-3.500007,10.519413,.30480,.9999989196,.0014699558},
    {647.691363,3.499992,10.347812,.20320,.9999869841,.0051021167},
    {647.674113,10.500000,10.011144,.13970,.9999642703,.0084532871},
    {647.638426,17.499996,9.508879,.11430,.9999336284,.0115212296},
    {863.479300,-14.749998,11.262273,1.33350,.9999721100,-.0074685543},
    {863.573077,-4.916658,11.292744,1.07950,.9999998635,.0005224498},
    {863.575630,4.916672,10.922085,.82550,.9999710933,.0076034510},
    {863.485192,14.750010,10.150274,.57150,.9999051145,.0137754118}
};
// Positive half of the actual nine-vertex crown profile, including the rolled edge.
// (1.03 sin(theta), 1.146 cos(theta)), theta = n * .135 pi.
inline constexpr double Half[]={0.,.42385979,.77261440,.98446681,1.02187814};
inline constexpr double Height[]={1.146,1.04446816,.75786340,.33697021,-.14363189};

inline int Resolve(const Region& R,const Result& Hit,V3 Eye,V3 Ray,
                   double HalfCellAngle=0.,int Previous=-1) noexcept
{
    const int Prior=Fingering(R.id,Hit.fraction);
    if(!Amplified(R.id)||!Valid(R.id,R.slot)||!Prior||R.role!=Role::String||
       Hit.instrument!=R.id||R.slot!=Hit.slot||Hit.toLeft||Hit.fraction>=.75)return Prior;
    using namespace PickDetail;
    const bool Low=R.id==Bass;
    const auto& C=Courses[(Low?6:0)+R.slot];
    const double Length=Low?863.6:647.7;
    const auto Axis=Sub(R.end,R.start);
    const double Measured=1000.*std::sqrt(Dot(Axis,Axis));
    if(!(std::abs(Measured-Length)<.05)||!Unit(Ray)||!(Hit.distance>0.))return Prior;
    const int N=Prior/100,Limit=Low?20:22;
    const double WireX=C.AxisMM*Hit.fraction;
    // A projected half-cell is the uncertainty in the existing 0..10000
    // input coordinates. Passing zero tests exact, unquantised geometry.
    const double Cell=1000.*Hit.distance*HalfCellAngle;
    const double Cosine=1000.*Dot(Axis,Ray)/Measured;
    const double Pad=Cell/std::sqrt(1.0000001-Cosine*Cosine);
    if(!(Pad>=0.&&Pad<.35))return Prior;
    const double Gap=Hit.offset*1000.-C.RadiusMM-Pad;
    const double CellWidth=2.1*Pad;
    const bool Visible=Gap>0.||(Previous>0&&Gap> -CellWidth);
    double Ax=0.,Ay=0.,Az=0.,Ux=0.,Uy=0.;
    bool Ready=false;
    if(Visible)
    {
        // Face normal and lateral axis from the actual wire azimuth and
        // the neck's common +9 degree pitch and -46 degree roll.
        const double Norm=std::hypot(Axis.x,Axis.y);
        if(!(Norm>.1))return Prior;
        const double Co=(Axis.x*C.RelCos+Axis.y*C.RelSin)/Norm;
        const double Si=(Axis.y*C.RelCos-Axis.x*C.RelSin)/Norm;
        constexpr double Cp=.9876883405951378,Sp=.1564344650402309;
        constexpr double Cr=.6946583704589973,Sr=-.7193398003386512;
        const V3 X{Co*Cp,Si*Cp,-Sp};
        const V3 Y{Co*Sp*Sr-Si*Cr,Si*Sp*Sr+Co*Cr,Cp*Sr};
        const V3 Z{Co*Sp*Cr+Si*Sr,Si*Sp*Cr-Co*Sr,Cp*Cr};
        const double Dz=Dot(Ray,Z);
        if(Dz<-.62&&Finite(Eye))
        {
            const V3 Close=Sub(Add(Eye,PickDetail::Scale(Ray,Hit.distance)),R.start);
            Ax=1000.*Dot(Close,X);Ay=C.NutYMM+1000.*Dot(Close,Y);Az=C.NutZMM+1000.*Dot(Close,Z);
            Ux=Dot(Ray,X)/Dz;Uy=Dot(Ray,Y)/Dz;
            // Outside the projected wire, enter the visible metal smoothly.
            Ready=true;
        }
    }
    auto OnNutSide=[&](int J)
    {
        const double Centre=Length*(1.-std::exp2(-J/12.));
        const double Edge=Centre+Half[4];
        double Delta=WireX-Edge;
        // Releasing one fret for the next takes one extra command cell.
        // Include the neighbouring projection only at a wire/metal transition.
        const double Hold=Previous==100*J?CellWidth:0.;
        if(Ready&&std::abs(Delta)<8.)
        {
            // Project the bridge-side silhouette at the player's viewing
            // angle. The crown curves across the local 241.3 mm board.
            const double End=Length*(1.-std::exp2(-Limit/12.))+9.;
            const double Base=8.4-.21*std::sin(3.141592653589793*Centre/End);
            double Right=-100.;
            for(int K=0;K<5;++K)
            {
                double Y=Ay,Z=0.;
                for(int It=0;It<3;++It)
                {
                    if(std::abs(Y)>44.)return Delta<=Pad;
                    Z=Base+Height[K]+std::sqrt(241.3*241.3-Y*Y)-241.3;
                    Y=Ay+Uy*(Z-Az);
                }
                const double Projected=Half[K]-Ux*(Z-Az);
                if(Projected>Right)Right=Projected;
            }
            const double Difference=(Ax-Centre-Right)-Delta;
            const double Margin=Gap+(Difference>0.?-Hold:Hold);
            const double Blend=Margin<0.?0.:Margin>.38?1.:Margin/.38;
            Delta+=Blend*Difference;
        }
        // The static world mesh stores metre coordinates in float32. Five
        // micrometres cover the measured crown fit and board interpolation.
        return Delta<=Pad+Hold+.005;
    };
    if(N>1&&OnNutSide(N-1))return (N-1)*100;
    if(N<Limit&&!OnNutSide(N))return (N+1)*100;
    return Prior;
}
}
