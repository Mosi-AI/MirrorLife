#pragma once
#include <algorithm>
#include <cmath>

// Horizontal coordinates and elevations are in centimetres. Water levels and
// treads match the actual chamfered stone profiles, not the fluid grid cells.
namespace QLane
{
    // Outdoor water mesh in Studio/grounds.py. The walkable clearance starts
    // slightly inside this footprint to follow the bevel of the first step.
    inline constexpr double IceZ=-17.2, IceThickness=2.;
    inline constexpr double IceX0=823.5,IceX1=1216.5,IceY0=2104.,IceY1=3396.;
    inline bool OverPool(double X,double Y){return X>=IceX0 && X<=IceX1 && Y>=IceY0 && Y<=IceY1;}
    struct IceCycle
    {
        double Amount=0.,Lift=0.;
        bool Winter=false;
        bool Solid()const{return Amount>=1.;}
        float Cover()const{return Solid()?1.f:std::min(.999999f,float(Amount));}
        double Stand()const{return Lift*Lift*Lift*(10.+Lift*(-15.+6.*Lift));}
        bool Advance(double Seconds,bool Cold)
        {
            const bool Before=Solid();
            const double Dt=std::isfinite(Seconds)?std::clamp(Seconds,0.,.25):0.;
            if(Cold)
            {
                Amount=Winter?Amount+.6*Dt/40.:.4;
                if(Amount>=1.-1.e-9)Amount=1.;
            }
            else
            {
                // Take the weight off immediately, then dissolve the visible
                // margin. The returning swimmer settles independently.
                Amount=std::max(0.,std::min(.999999,Amount-Dt/.6));
            }
            Winter=Cold;
            const double Rising=Cold?std::clamp((Amount-.955)/.045,0.,1.):0.;
            Lift=std::max(Rising,Lift-Dt/1.5);
            return Before!=Solid();
        }
        // The outdoor floor rises gently for a low free lens during closure.
        // Cameras outside the basin, including downstairs, keep their height.
        double LensZ(double X,double Y,double Z)const
        {
            if(!Winter || !Lift || Z< -190. || !OverPool(X,Y))return Z;
            return std::max(Z,-190.+(IceZ+11.+190.)*Stand());
        }
    };
    // One-time separation at the change of topology. Anything already below
    // the underside stays in the water. A floating hull clears only the new
    // surface. Keep its XY, orientation and momentum.
    inline double IceClearance(double Bottom,double Top,double BedZ)
    {
        if(Bottom>=IceZ || Top<=IceZ-IceThickness)return 0.;
        const double Under=IceZ-IceThickness-Top-.04;
        if(Top<=IceZ && Bottom+Under>=BedZ)return Under;
        return IceZ-Bottom+.04;
    }
    struct Floor
    {
        int Lane=0;
        double Z=0.,Level=0.;
        int Tread=0;
        bool Swim() const {return Lane && Level-Z>92.;}
    };
    inline bool Between(double X,double A,double B){return X>=A && X<=B;}
    inline bool Outdoor(double X,double Y){return Between(X,823.6,1216.4) && Between(Y,2104.7,3396.);}
    inline bool Indoor(double X,double Y){return Between(X,2070.,3270.) && Between(Y,1190.,1590.);}
    inline Floor Bed(double X,double Y,double Z,bool Frozen=false)
    {
        if(Between(Z,-190.,26.) && Outdoor(X,Y))
        {
            if(Frozen)return {1,IceZ,IceZ,0};
            const int T=std::min(7,int((Y-2104.7)/31.2));
            return {1,T==7 ? -148. : -22.9-18.4*T,IceZ,T+1};
        }
        if(Between(Z,-875.,-665.) && Indoor(X,Y))
        {
            const int T=Y<=1315.2?std::min(7,int((X-2070.)/31.6)):7;
            return {3,T==7 ? -845. : -703.-17.75*(T+1),-715.7,T+1};
        }
        return {};
    }
    inline bool Railing(double X,double Y,double Z)
    {
        if(Between(Z,-190.,26.) && Between(Y,2055.,2144.))
            for(double Post:{891.,951.})
            {
                double U=X-Post,V=Y-std::clamp(Y,2075.,2123.);
                if(U*U+V*V<19.5*19.5)return true;
            }
        return false;
    }
    // Only expose the physical stair openings. Keep the actual tubular rails,
    // coping, pond shore and all other walker and rigid-body obstacles.
    inline bool Entrance(double X,double Y,double Z)
    {
        if(Between(Z,-190.,26.))return Between(Y,2076.,2126.) && Between(X,841.,1199.);
        if(Between(Z,-875.,-665.))return Between(X,2044.,2096.) && Between(Y,1211.,1296.);
        return false;
    }
    inline bool Side(double X,double Y,const Floor& D)
    {
        if(D.Lane==3)
        {
            if(Y<1207.2 || Y>1572.8 || X>3252.8)return true;
            if(X<2087.2 && Y>1296.)return true;
            // The short side of the entry flight is a real vertical return.
            if(D.Tread==8 && Y<1332.4 && X<2245.5)return true;
        }
        if(D.Lane==1 && (X<840.8 || X>1199.2 || Y>3378.8))return true;
        return false;
    }
    inline double Immersion(double D)
    {
        const double T=std::clamp((D-75.)/48.,0.,1.);
        return T*T*(3.-2.*T);
    }
}

