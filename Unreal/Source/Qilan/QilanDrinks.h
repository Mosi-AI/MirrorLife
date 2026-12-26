#pragma once
#include "CoreMinimal.h"
#include "QilanFilm.h"
#include "QilanImmersion.h"
#include "QilanIceModel.h"
#include "QilanRunoff.h"
#include "QilanVapour.h"
#include "QilanDishContact.h"

class FQilanHands;
class FQilanLids;
class AQilanPawn;
class FJsonObject;
class UPrimitiveComponent;
class UProceduralMeshComponent;
class UPhysicalMaterial;
class UMaterialInstanceDynamic;

// Runtime-length unit: cm. Mass: kg. Volumes: mL.
class FQilanDrinks
{
    friend class FQilanHands;
    friend class FQilanFracture;
    void BreakVessel(int32 Index,const FVector& Point,const FVector& Normal,const FVector& Velocity);
    void ReturnVessel(int32 Index);
    friend class FQilanPlumbing;
    friend class FQilanRain;
    friend class FQilanGalley;
    friend class FQilanIce;
    friend class FQilanTartine;
    friend class FQilanEspresso;
    FQilanHands& Hands;
    AQilanPawn& Owner;
    struct FCup
    {
        int32 Body=-1,Type=0,Original=0;
        QPour::Form Shape;
        QPour::Slosh Oscillation;
        QPour::Mix Drink;
        QImmerse::Bath Waterline;
        QIce::Bath Bath;
        QImmerse::Air Pocket;
        double PeakWet=0.,Crema=0.,CremaShown=0.;
        bool bSampled=false;
        double Dry=.18,Start=0.,LastKg=0.,Angle=0.,Head=0.,Strong=0.,Incoming=0.,Still=0.;
        QBoil::FRecord Boil;
        struct FHeatView
        {
            double Excess=0.,Power=0.,Clock=0.,Last=-1.,Next=0.;
            int32 Domes=0;
            uint32 Draws=0;
            bool Firing=false,Active=false;
        } HeatView;
        double LastLevel=-1.,LastDye=-1.;
        int32 TeaSlot=INDEX_NONE;
        double TeaLast=-1.,TeaExit=0.;
        TWeakObjectPtr<UMaterialInstanceDynamic> TeaSkin;
        double SolidMl=0.,TrimMl=-1.,NextBalance=0.;
        FVector EmptyCentre=FVector::ZeroVector,TrimN=FVector::UpVector;
        FVector Pivot=FVector::ZeroVector,Spout=FVector::ZeroVector,Handle=FVector::ZeroVector;
        FVector LastPos=FVector::ZeroVector,LastSpeed=FVector::ZeroVector,Acceleration=FVector::ZeroVector;
        FVector LastN=FVector::UpVector,Lip=FVector::ZeroVector,Flow=FVector::ZeroVector;
        TSharedPtr<FQilanLids> Lid;
        TWeakObjectPtr<UProceduralMeshComponent> Surface;
        TArray<TWeakObjectPtr<UPrimitiveComponent>> Artwork;
        bool Ready=false,Live=false,Pouring=false,Prepared=false;
        uint32 Stream=0;
    };
    struct FTeaPass;
    TSharedPtr<FTeaPass> TeaPass;
    void ResetTea();
    void TeaImpact(const FCup& C,FVector At,FVector Speed,double Admitted,double Degrees);
    void BreakTea(FCup& C,const FTransform& Placement,FVector Velocity);
    void TickTea(double Dt);
    struct FSurfaceBuffer;
    TSharedPtr<FSurfaceBuffer> FillWork;
    struct FParcel
    {
        FVector P,V;
        QPour::Mix Drink;
        int32 From=-1,Type=0;
        double Age=0.,Radius=.12,Degrees=18.;
        uint32 Thread=0;
        int32 Bounces=0;
    };
    struct FBead
    {
        FVector P,V;
        double R=0.,Time=0.,Life=0.,Tint=.19;
        int32 Type=0;
    };
    struct FSpill
    {
        FVector P,V;
        QPour::Mix Amount;
        int32 Type=0;
        double Time=0.;
    };
    struct FSpot
    {
        FVector Local=FVector::ZeroVector,LastP=FVector::ZeroVector;
        double Wet=0.,Radius=0.,LastWet=-1.,LastRadius=-1.;
    };
    TMap<int32,FSpot> Spots;
    void Dampen(int32 Index,const FVector& Point,double Ml);
    void Dry(double Dt,bool Reset=false);
    void DeflectTap(const FVector& ImpactCm,int32 BodyIndex,double Ml);
    struct FGrip
    {
        TWeakObjectPtr<UPhysicalMaterial> Base,Current;
        int32 Kind=-1;
        double Amount=0.,Applied=-1.;
    };
    struct FRing
    {
        double Param=2.;
        int32 Index=-1;
        FVector Position=FVector::ZeroVector;
    };
    struct FTableItem
    {
        int32 Kind=0,CupIndex=INDEX_NONE,Rack=0;
        double RackUntil=-1.;
        FTransform Previous=FTransform::Identity;
        QCare::Film Film;
        TArray<QCare::Span> Inner;
        bool bSeed=false,bSuiteTea=false,bStarted=false,bSent=false;
        float Last[27]{};
    };
    struct FTableFood
    {
        int32 Item=INDEX_NONE,Kind=0;
        TArray<QDishContact::Cloud> Surface;
    };
    TMap<int32,FTableItem> Table;
    TArray<FTableFood> Ingredients;
    TArray<QDishContact::Cloud> DishSurface;
    double CareClock=0.;
    int32 WipeTarget=INDEX_NONE;
    void BindTable(const TSharedPtr<FJsonObject>& World);
    void ResetTable();
    void TickTable(double Dt);
    void TableArtwork(int32 Index,FTableItem& Row);
    void TableContact(int32 Index,const FTransform& Tray,double Dt);
    void RinseInside(const FCup& Cup,double FreshMl);
    void RinseOuter(int32 Index,FVector Point,double Ml,double Dye=0.,int32 Hue=0);
    void WashTable(int32 Index,int32 Rack,double Up,double Wash,double Warm,double Rinse,double Dry);
    bool WipeTable(int32 Pad,const FTransform& Pose,const FVector& Half,FVector Shift,double Dt,double Press,double Water);
    double SpendGel(int32 Pad,double Amount);
    void FlushGel(double Amount);
    double WareGel()const;
    FString TableStatus(int32 Index)const;
    TArray<FCup> Cups;
    TArray<FParcel> Air,Queue;
    struct FContactSample
    {
        uint32 Key=0;
        FVector Point=FVector::ZeroVector,Normal=FVector::ZeroVector,Velocity=FVector::ZeroVector;
        double Time=0.,Radius=0.;
        bool Vessel=false;
    };
    // Display-only, never part of a water ledger or saved state.
    TArray<FContactSample,TInlineAllocator<6>> Spouts;
    TArray<FBead> Splash;
    TMap<int32,FGrip> Grips;
    TMap<int32,TWeakObjectPtr<UPhysicalMaterial>> DampMaterials;
    TMap<FIntVector,FSpill> Edges;
    TMultiMap<FString,TWeakObjectPtr<UPrimitiveComponent>> Art;
    TWeakObjectPtr<UProceduralMeshComponent> Rain,Sheen;
    FRandomStream Random{0x79389};
    QFilm::Grid Film;
    QGrade::Plan GroundFit;
    QPour::Mix Drain;
    QPour::Mix Sipped;
    QImmerse::Ledger Reservoir;
    double Initial=0.,Added=0.,OnFloor=0.,InAir=0.,InCups=0.,Error=0.,Dumped=0.,Received=0.;
    double Tilt=0.,StepTime=0.,DrawTime=0.,Now=0.,LogTime=0.,Aligned=0.;
    double VesselVapourMl=0.;
    double RetiredTea=0.; // replaced dry ceramics and terminal sub-nl drops
    double Recently=0.;
    bool Tip=false,HasWater=false,Ready=false;
    FVector GripDelta=FVector::ZeroVector;
    double TakeTime=1.,TakeSpan=.5;
    uint32 Thread=0;
    int32 Moving=-1;
    size_t Metered=0;
    void Climate();
    struct FPad;
    TArray<TSharedPtr<FPad>> Pads;
    FPad* PadFor(int32 Index)const;
    bool TickCore(FPad& Pad,double Dt);
    void ResetOne(FPad& Pad);
    struct FSoap;
    TSharedPtr<FSoap> Soap;
    void BindPumps();
    void ResetPumps();
    void StepPumps(double Dt);
    void DrawPumps();
    int32 PumpIndex(int32 Body)const;
    bool NozzleBlocked(int32 Index)const;
    FString PumpStatus(int32 Index)const;
    bool HasGelWork(int32 Index)const;
    double SoapOn(int32 Body,double* Shade=nullptr)const;
    void BlotSoap(int32 Index,const FTransform& T,const FVector& Half,double Dt,double Press,double Expelled);
    void RinseSoap(int32 Index,const FVector& At,double Water);
    double LastStep=.016;
    double Stored()const;
    void ResetPad();
    void Press(bool Down);
    double Moisture(int32 Index)const;
    bool TickPad(double Dt);
    QPour::Mix Sponge(int32 Body,FVector At,QPour::Mix Q,int32 Color,double Dt);
    FString PadStatus(int32 Index)const;
    FCup* Cup(int32 Body);
    FTransform Frame(const FCup& C)const;
    UProceduralMeshComponent* Drawable(bool Wet,UPrimitiveComponent* Parent=nullptr);
    void Fill(FCup& C,QPour::Mix Q,int32 Type,double Degrees=18.);
    FRing Intercept(const FVector& Start,const FVector& End,int32 Skip)const;
    void Balance(FCup& C,const FVector& N,bool bInitialize);
    void Exchange(FCup& C,double Dt);
    void StepCup(FCup& C,double Dt);
    void StepCovers(FCup& C,double Dt);
    double CoverHit(int32 Body,const FVector& From,const FVector& To,double DefaultCm);
    void Shoot(int32 Skip,int32 Type,FVector P,FVector V,QPour::Mix Q,double Radius,uint32 Trail,int32 Hop=0,double Degrees=18.);
    void Fall(double Dt);
    void Contact(const FHitResult& Hit,FParcel& D);
    void Spread(double Dt);
    void Grip(double Dt,bool Restore=false);
    bool Trace(const FVector& A,const FVector& B,FHitResult& Result,int32 Ignore=-1,bool Ground=false)const;
    int32 Kind(const FHitResult& Hit)const;
    double IceShade(const FCup& C)const;
    void DrawFill(FCup& C,const FVector& Normal,double H);
    void DrawDrops();
    void DrawFilm();
    void Measure();
public:
    explicit FQilanDrinks(FQilanHands& H);
    struct FSteamPort
    {
        FVector P=FVector::ZeroVector,Direction=FVector::UpVector;
        QBoil::EVent Vent=QBoil::EVent::Pan;
        double Dry=0.,Ml=0.,Gross=0.,Cap=0.,Width=0.,Debit=0.,Total=0.;
        bool Submerged=false,Show=false;
    };
    // Zero request reads the port. Positive requests debit the live cup.
    bool ExchangeHeat(int32 Body,double RequestMl,FSteamPort& Port);
    void Add(int32 Body,const TSharedPtr<FJsonObject>& Data,const FVector& Correction);
    void AddPad(int32 Body,const TSharedPtr<FJsonObject>& Data);
    bool IsPad(int32 Index)const;
    void AddPump(int32 Index,const TSharedPtr<FJsonObject>& Data,const FVector& Correction);
    bool IsDispenser(int32 Index)const {return !IsPad(Index) && PumpIndex(Index)>=0;}
    bool Pump(int32 Index);
    FString PumpHint(int32 Index)const;
    FVector WipeAim(FVector Dest,FRotator& Wrist,double Dt);
    void AddArt(UPrimitiveComponent* Object,const FString& ID);
    void Setup(const TSharedPtr<FJsonObject>& World);
    void Reset();
    void SetTilt(bool Down);
    void TakeSlack(const FVector& Offset);
    void GuideLift(FVector& Grip,double Seconds);
    void Release();
    int32 CarryCheck(int32 Index)const;
    bool Contains(int32 Body)const;
    bool Sample(int32 Body,FTransform& Base,double& DryKg,double& Ml,double& CapacityMl)const;
    bool ToggleLid(int32 Body);
    FRotator Wrist(const FRotator& Target,double Dt);
    bool CatchWater(const FVector& RimSource,const FVector& BowlImpact,double RateMlPerSec,double Seconds,FVector& HitPoint);
    double Displace(int32 Body,double LevelCm,double Covered);
    double DampUnder(const FVector& Sole,const FVector& Along)const
    {
        if(Film.P.empty())return 0.;
        const FVector Across(-Along.Y,Along.X,0.);
        double Amount=0.;
        for(int I=-3;I<=3;++I)for(int J=-1;J<=1;++J)
        {
            const FVector At=Sole+Along*(3.61*I)+Across*(3.98*J);
            const int Id=Film.Find(QFilm::Grid::Index(At.X),QFilm::Grid::Index(At.Y),At.Z,1.18);
            if(Id>=0)Amount+=Film.P[Id].Soak();
        }
        return Amount/21.;
    }
    void Tick(double Dt);
    FString Status(int32 Body)const;
    FString Hint(int32 Body)const;
};
