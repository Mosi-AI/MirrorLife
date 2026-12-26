
#pragma once
#include "CoreMinimal.h"

class AQilanPawn;
class FJsonObject;
class UPrimitiveComponent;

// A shower is not a bowl tap. It has two independently closing outlets and
// a captive hand piece. Water transfers through the normal cup and pad ports.
class FQilanRain
{
    struct FUnit;
    struct FPainter;
    AQilanPawn& Owner;
    TArray<TSharedPtr<FUnit>> Units;
    TSharedPtr<FPainter> Painter;
    int32 Held=INDEX_NONE;
    FVector2D Start=FVector2D::ZeroVector;
    void Run(FUnit& Zone,double Dt,double Feed);
    void Paint(FUnit& Zone,bool Distant);
public:
    explicit FQilanRain(AQilanPawn& InOwner);
    bool Add(UPrimitiveComponent* Part,const TSharedPtr<FJsonObject>& Data);
    bool Setup();
    float WetFaceWeight(const FVector& EyeCm,const FVector& Axis)const;
    void Reset();
    void Tick(double Dt);
    int32 Select(const FVector& Eye,const FVector& Dir,double& InOut)const;
    static bool IsButton(int32 Id){return Id>=140 && Id<160;}
    int32 Captured()const{return Held>=0?143+4*Held:INDEX_NONE;}
    void Press(int32 Id,const FVector2D& Pointer);
    void Aim(const FVector2D& Pointer);
    void Release();
    bool Input(const FString& Op);
    FString Status()const;
    FString Hint(int32 Id)const;
};
