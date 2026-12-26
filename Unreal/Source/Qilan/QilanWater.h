#pragma once
#include "CoreMinimal.h"
#include "Templates/Function.h"
#include "UObject/StrongObjectPtr.h"
#include "QilanWaves.h"
#include "QilanShoal.h"
#include "QilanBasin.h"

class UMaterialInstanceDynamic;
class UTexture2D;
class FJsonObject;
class UBoxComponent;

struct FWaterPick
{
    int32 Index=-1;
    bool Ring=false;
    FVector Impact;
    FString Label;
    double Distance=0.;
};

// All geometry is in cm at the UE boundary. Interior quantities are metric.
// Only CPU fields own state. Shader lookups are snapshots shared by the
// surface vertices, the water BRDF, and submerged caustic receivers.
class FQilanWater
{
    friend class FQilanPlumbing;
    friend class FQilanFeeder;
    FVector MixerBase=FVector::ZeroVector;
    double MixerPower=0.;
    struct FDomain
    {
        FString Label;
        QLiquid::Field Lake;
        TStrongObjectPtr<UTexture2D> Snapshot;
        uint32 Touches=0;
        float Recent=.0f;
        void Present();
    };
    struct FStroke
    {
        float X,Y,U,V,Beat,Power;
    };
    TArray<FDomain> Map;
    TArray<FStroke,TInlineAllocator<8>> School;
    QLiquid::FloatRing Tube;
    QLane::IceCycle PoolCycle;
    TWeakObjectPtr<UMaterialInstanceDynamic> PoolSurface;
    double Clock=0,Remaining=0;
    int32 Impacts=0,LastSeason=1;
    float LastHeave=0;
    void Force(float Wind);
public:
    QShoal::Pond Garden;
    float Circulation=1.f;
    TWeakObjectPtr<UBoxComponent> IceDeck;
    bool AdvanceIce(double Seconds,int32 Season);
    float IceCover() const {return PoolCycle.Cover();}
    bool Frozen() const {return PoolCycle.Solid();}
    double IceStand() const {return PoolCycle.Stand();}
    double IceLensZ(const FVector& P) const {return PoolCycle.LensZ(P.X,P.Y,P.Z);}
    double SurfaceCm(int32 K,const FVector& P) const;
    void Stroke(int32 K,const FVector& P,const FVector& Delta,double Seconds,bool Enter);
    bool Setup(const TSharedPtr<FJsonObject>& W);
    void Bind(UMaterialInstanceDynamic* Item,const FString& Name);
    void Swim(const FVector& P,const FVector& Course,double Beat,float Coupling);
    void Step(double Delta,float Wind,int32 Season);
    void Pose(FVector& P,FRotator& R) const;
    FWaterPick Select(const FVector& Eye,const FVector& Ray) const;
    void Tap(const FWaterPick& Pick,const FVector& Ray);
    void FloatBody(UBoxComponent* Body,const FVector& Half,double Kg,double Fraction,double& Wet,double Dt,
                   TFunctionRef<double(double,double)> Displace);
    void Reset();
    FString Status() const;
};
