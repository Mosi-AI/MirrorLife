#pragma once
#include <array>
#include <cmath>

// Replacement of a whole position only. Coordinates are centimetres from
// the top centre of the board. Each piece remains the same physical actor.
namespace QRiverFlight
{
struct Point {double X=0.,Y=0.,Z=0.;};
struct Path
{
    Point Start,Pause,End;
    int Gather=-1,Place=-1;
};
struct Plan
{
    std::array<Path,32> Paths{};
    static constexpr int Batch=4;
    static constexpr double Span=.323;
    double Split=0.,Duration=0.;
    static bool Apart(Point A,Point B)
    {
        const double X=A.X-B.X,Y=A.Y-B.Y;
        return X*X+Y*Y>5.3*5.3;
    }
    bool Available(int I,Point P)const
    {
        for(int J=0;J<32;++J)
        {
            if(J==I)continue;
            const auto& Other=Paths[J];
            if(!Apart(P,Other.Start)||!Apart(P,Other.End)||(J<I&&!Apart(P,Other.Pause)))return false;
        }
        return true;
    }
    Point Reserve(int I,bool Small)const
    {
        const auto& A=Paths[I];
        if(!Apart(A.Start,A.End) || ((Small||A.End.Z<-1.)&&Available(I,A.End)))return A.End;
        if(A.Start.Z<-1. && Available(I,A.Start))return A.Start;
        // Keep the occupied felt cells free at both ends of the transfer.
        // If captures were reordered, use an empty outside file temporarily.
        const double S=I<16?1.:-1.;
        for(int K=0;K<16;++K)
        {
            const Point P{42.1*S+(K%2?3.2:-3.2),(K/2-3.5)*5.8,-2.22};
            if(Available(I,P))return P;
        }
        for(int J=0;J<9;++J)for(int K=0;K<10;++K)
        {
            const Point P{(4-J)*6.2*S,(K-4.5)*6.2,0.};
            if(Available(I,P))return P;
        }
        // Unreachable: 90 intersections plus 16 wells on this side, fewer
        // than 32 + 32 + 32 exclusions, minimum spacing 5.8 cm.
        return A.Start;
    }
    double Build()
    {
        int Changed=0,First=0,Last=0;
        for(const auto& A:Paths)if(Apart(A.Start,A.End))++Changed;
        for(int I=0;I<32;++I)
        {
            auto& A=Paths[I];
            A.Pause=Reserve(I,Changed<=Batch);
            A.Gather=Apart(A.Start,A.Pause)?First++:-1;
            A.Place=Apart(A.Pause,A.End)?Last++:-1;
        }
        Split=Span*((First+Batch-1)/Batch);
        Duration=Split+Span*((Last+Batch-1)/Batch);
        return Duration;
    }
    static double Ease(double U)
    {
        return U<=0.?0.:U>=1.?1.:U*U*(3.-2.*U);
    }
    static Point Segment(Point A,Point B,int Slot,double Time)
    {
        if(Slot<0)return B;
        const double T=Time/Span-Slot/Batch;
        if(T<=0.)return A;
        if(T>=1.)return B;
        // Everyone lifts before moving sideways, then lowers together.
        // Even at a path crossing there is 4.12 mm air over the 19.68 mm men.
        const double H=3.14+2.38*(Slot%Batch);
        const double L=Ease((T-.227)/.546);
        const double Z=Ease(T/.214)*Ease((1.-T)/.214);
        return {A.X+(B.X-A.X)*L,A.Y+(B.Y-A.Y)*L,(A.Z+(B.Z-A.Z)*L)*(1.-Z)+H*Z};
    }
    Point At(int I,double Time)const
    {
        const auto& A=Paths[I];
        return Time>=Duration?A.End:Time<Split?Segment(A.Start,A.Pause,A.Gather,Time):
            Segment(A.Pause,A.End,A.Place,Time-Split);
    }
};
}
