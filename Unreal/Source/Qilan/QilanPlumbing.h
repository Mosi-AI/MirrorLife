#pragma once
#include "CoreMinimal.h"

class AQilanPawn;
class FJsonObject;
class UPrimitiveComponent;

// Application-owned equipment. The player's existing trace, occlusion tests,
// input and restoration remain in the hand subsystem. Distances here are cm.
class FQilanPlumbing
{
    struct FValve;
    struct FGeometry;
    AQilanPawn& Owner;
    TArray<TSharedPtr<FValve>> Taps;
    TSharedPtr<FGeometry> Scratch;

    double Clearance(const FValve& Tap,double Target)const;
    void Step(FValve& Tap,double Dt);
    void Draw(FValve& Tap,double End,double Drop,double Dt,bool Intercepted);

public:
    explicit FQilanPlumbing(AQilanPawn& InOwner);
    bool Add(UPrimitiveComponent* Handle,const TSharedPtr<FJsonObject>& Data);
    bool Setup(const TSharedPtr<FJsonObject>& W);
    void Tick(double Dt);
    int32 Select(const FVector& Eye,const FVector& UnitRay,double& InOutCm)const;
    int32 Nearby(const FVector& HeldCm,FVector& Spindle)const;
    void Toggle(int32 Index);
    bool IsOpen(int32 Index)const;
    void Reset();
    bool Captures(const FVector& ImpactCm)const;
    bool OverBowl(const FVector& CenterCm)const;
    FString Status()const;
};
