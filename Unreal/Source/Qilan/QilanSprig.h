#pragma once
#include "CoreMinimal.h"
#include "Engine/Texture2D.h"
#include "UObject/StrongObjectPtr.h"
#include "QilanSprigModel.h"

class AQilanPawn;
class FJsonObject;
class UMaterialInstanceDynamic;
struct FHitResult;

class FQilanSprig
{
    struct FSection{double Ml,Z,Inner,Outer;};
    AQilanPawn& Owner;
    QSprig::Bed Beds[QSprig::Count];
    TArray<FSection> Rings[QSprig::Count];
    TStrongObjectPtr<UTexture2D> Map;
    double RainBase=0.,SnowBase=0.,Delay=0.,Refresh=0.,Recent=100.;
    int32 Last=INDEX_NONE;
    bool Ready=false,Calibrated=false,PanDirty=false;
    void Paint();
public:
    explicit FQilanSprig(AQilanPawn& InOwner):Owner(InOwner){}
    bool Setup(const TSharedPtr<FJsonObject>& World);
    void Bind(UMaterialInstanceDynamic* Material);
    void Reset();
    bool Trace(const FVector& A,const FVector& B,bool Existing,FHitResult& R)const;
    bool Receive(const FVector& P,const QPour::Mix& Flow);
    bool Advance(double Seconds,
        TFunctionRef<void(FVector,FVector,const QPour::Mix&)> Emit);
    bool Ring(int32 Slot,FVector& Centre,double& Inner,double& Outer)const;
    double Charge()const;
    FString Reading()const;
};
