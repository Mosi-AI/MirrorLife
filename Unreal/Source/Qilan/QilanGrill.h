#pragma once
#include "CoreMinimal.h"
#include "QilanTurner.h"
class FQilanHands;
class AActor;
class FJsonObject;

// Bridges the kitchen clock, rigid picking and per-primitive colour. The
// existing hands remain the sole physics handle and collision authority.
class FQilanGrill
{
public:
    explicit FQilanGrill(FQilanHands& Source);
    void Setup(const TSharedPtr<FJsonObject>& World);
    void Reset();
    void Sample();
    void Cook(double Step,double& PlateC,double& GrateC,double Cover);
    void Present(double Dt,AActor* Site,const AActor& Eye,double Breeze);
    void Grab(int32 Index,const FVector& RawTarget,double Reach);
    void Release();
    bool Flip();
    bool Turning()const;
    void Guide(FVector& Grip,FRotator& Wrist,double Dt);
    FString HandStatus(int32 Index)const;
    FString Status()const;
    FString Hint(int32 Index)const;
private:
    struct FTable;
    FQilanHands& Hands;
    TSharedPtr<FTable> Table;
    QTurner::Motion WristMotion;
    int32 Carried=INDEX_NONE;
    int32 Find(int32 Body)const;
    FString One(int32 Slot)const;
    void Paint();
};
