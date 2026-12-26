#pragma once
#include "QilanFeedModel.h"
// Local metres, relative to the visual pivot. The raised centre travels 8.7 mm.
// Sixteen short wedges leave the full circular clearance around that stroke.
namespace QFeedShell
{
using QFeed::Point;
struct Band { double Radius, Height; };
constexpr double Center[]={-.00955,-.00519,-.0082};
constexpr double Height[]={.00973,.00535,.00887};
constexpr double Radius[]={.03794,.05509,.02265};
constexpr int Sectors=16;
inline int Count(int K){return K==1?Sectors:1;}

template<class Output>
void Build(int K,Output Add)
{
    const auto Radial=[&](int J,double Polar,double R,double Z){
        Add(J,Point{R*std::cos(Polar),R*std::sin(Polar),Z-Center[K]});
    };
    if(K==1)
    {
        for(int J=0;J<Sectors;++J)
        {
            for(int I=0;I<=2;++I)
            {
                const double Polar=(J+I*.5)*QFeed::Circle/Sectors;
                for(const double Z:{-.01038,.00012})
                {
                    Radial(J,Polar,.05485,Z);
                    if(I!=1)Radial(J,Polar,.04264,Z);
                }
            }
        }
        return;
    }
    const Band Key[]={{.03768,-.01910},{.03782,-.0045},{.03546,-.00175},{.03018,.00012}};
    const Band Wheel[]={{.018,-.017},{.02235,-.0138},{.02256,-.00424},{.02021,-.001},{.01513,.00060}};
    auto Lathe=[&](const auto& Rings){
        for(auto B:Rings)for(int I=0;I<24;++I)
            Radial(0,I*QFeed::Circle/24.,B.Radius,B.Height);
    };
    if(K==0)Lathe(Key);
    else Lathe(Wheel);
}
}
