#pragma once
#include "CoreMinimal.h"

class AQilanPawn;
class UMaterialInstanceDynamic;

class FQilanDew
{
    struct FState;
    TSharedPtr<FState> State;
    AQilanPawn& Owner;
    bool Line(int32 Room)const;
    void Paint(bool Force);
public:
    explicit FQilanDew(AQilanPawn& InOwner);
    static bool Key(int32 Code){return Code>=1060 && Code<1072;}
    bool Bind(UMaterialInstanceDynamic* Material);
    void Reset();
    int32 Select(const FVector& Eye,const FVector& Direction,double& ReachCM);
    void Press(int32 Code);
    void Continue(int32 Code);
    void Release();
    void Charge(int32 Room,double Ml);
    void Tick(double Dt);
    FString Status()const;
    FString Hint(int32 Code)const;
};
