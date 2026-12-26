#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

// Narrow fallback for falling liquids only. Ground courses already fitted
// around voids and wet basins are physics-only in the rigid-body scene.
// Do not turn the walk proxies into generic scene-query blockers.
namespace QGrade
{
    struct Patch{double X,Y,C,S,HalfX,HalfY,Top;int Kind;};
    struct Hit{int Kind=-1;double Time=1.;};
    struct Plan
    {
        std::vector<Patch> Deck;
        static int Material(double Top,double Thickness)
        {
            // floorFit v1 dimensions in centimetres. Only dry grade finishes.
            // Neither the pond catch plate nor the low pool drain is a finish.
            const auto matches=[](double a,double b){return std::abs(a-b)<.011;};
            if(matches(Top,-7.5) && matches(Thickness,10.6))return 8; // sod
            if((matches(Top,-4.718)||matches(Top,-3.375)) && matches(Thickness,10.9))return 0; // stone
            if((matches(Top,-15.) && matches(Thickness,19.1)) ||
               (matches(Top,-12.1) && (matches(Thickness,18.8)||matches(Thickness,18.3))) ||
               (matches(Top,-11.3353) && matches(Thickness,6.4)))return 5; // loam
            return -1;
        }
        void Add(double X,double Y,double Z,double HalfX,double HalfY,double HalfZ,double C,double S)
        {
            const int Kind=Material(Z+HalfZ,2.*HalfZ);
            if(Kind>=0)Deck.push_back({X,Y,C,S,HalfX,HalfY,Z+HalfZ,Kind});
        }
        void Prepare()
        {
            std::sort(Deck.begin(),Deck.end(),[](const Patch& a,const Patch& b){return a.Top>b.Top;});
        }
        Hit Trace(double X,double Y,double Z,double EndX,double EndY,double EndZ,double ActualZ)const
        {
            if(Z<=EndZ || Z< -15.02 || EndZ> -3.35 || ActualZ>= -3.53)return {};
            for(const auto& P:Deck)
            {
                if(Z<P.Top)continue;
                // A genuine surface over the grade or within 1.8 mm of it
                // owns the contact, even if its triangle mesh was simplified.
                if(EndZ>P.Top || ActualZ>=P.Top-.18)break;
                const double T=(Z-P.Top)/(Z-EndZ);
                const double DX=X+(EndX-X)*T-P.X,DY=Y+(EndY-Y)*T-P.Y;
                if(std::abs(DX*P.C+DY*P.S)<=P.HalfX && std::abs(DY*P.C-DX*P.S)<=P.HalfY)return {P.Kind,T};
            }
            return {};
        }
    };
}
