#pragma once
// Include after QilanPawn.h. All distances here are centimetres.
// Flat switch surfaces use the front half-space, not a large box behind glass.
namespace QSeatAV
{
    inline int32 Device(const FString& Zone)
    {
        if(Zone==TEXT("Salon"))return 0;
        if(Zone==TEXT("Suite"))return 1;
        if(Zone==TEXT("Cinema"))return 2;
        if(Zone==TEXT("Ktv") || Zone==TEXT("Karaoke"))return 3;
        if(Zone==TEXT("Gym"))return 4;
        return INDEX_NONE;
    }
    constexpr double Miss=1.e6;
    inline double Face(const FVector& Eye,const FVector& Ray,const FVector& Center,
                       const FVector& U,const FVector& V,double A,double B)
    {
        const FVector N=FVector::CrossProduct(U,V);
        const double Den=FVector::DotProduct(N,Ray);
        if(Den>=-1.e-5)return Miss;
        const FVector Delta=Center-Eye;
        const double T=FVector::DotProduct(N,Delta)/Den;
        if(T<=1.)return Miss;
        const FVector P=Ray*T-Delta;
        if(FMath::Abs(FVector::DotProduct(P,U))>A ||
           FMath::Abs(FVector::DotProduct(P,V))>B)return Miss;
        return T;
    }
    inline double SongPad(const FVector& Eye,const FVector& Ray)
    {
        // ClubKtvTouch (268 x 105.04 mm) on its rotated, tilted desk stand.
        // Leave 2.5 mm of edge tolerance for compressed cursor coordinates.
        return Face(Eye,Ray,{892.0203,526.8416,-651.1897},
                    {.309017,-.951057,0.},{.887888,.288491,-.358368},13.65,5.502);
    }
    inline double PowerKey(const FVector& EyeLocal,const FVector& RayLocal)
    {
        // SalonRemote is rebased to the centre of the pickup box by operable.
        // The 6.8 mm cap gets a 15 mm target. Body and ring remain grabbable.
        return Face(EyeLocal,RayLocal,{.96827,-6.00432,.58552},
                    {1.,0.,0.},{0.,1.,0.},.75,.75);
    }
    inline double Arm(const FVector& Eye,const FVector& Ray,const FVector& Base,
                      const FVector& Half,double C,double S)
    {
        // This requires the actor's own recliner base, not a nearby backrest,
        // footrest or aisle proxy. Use the measured arm position in seat axes.
        const bool Rear=FMath::Abs(Half.Z-56.8)<.03;
        if(FMath::Abs(Half.X-55.8)>.03 || FMath::Abs(Half.Y-57.05)>.03 ||
           (!Rear && FMath::Abs(Half.Z-32.8)>.03 && FMath::Abs(Half.Z-49.85)>.03))
            return Miss;
        const FVector U(C,S,0.),V(-S,C,0.);
        const FVector Target=Base-U*47.8+V*34.6+FVector(0.,0.,(Rear?63.594:59.564)-Half.Z);
        const double T=Face(Eye,Ray,Target,U,V,5.1,1.488);
        return T<105. ? T : Miss;
    }
    inline double RailHeight(double Extension)
    {
        // Follow the same eased displacement used by TickSystems.
        return 660.8-213.*Extension*Extension*(3.-2.*Extension);
    }
}
