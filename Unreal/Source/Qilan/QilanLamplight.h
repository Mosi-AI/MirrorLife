#pragma once
#include "CoreMinimal.h"
#include "QilanLampDial.h"

class AQilanPawn;
class FJsonObject;

class FQilanLamplight
{
public:
    explicit FQilanLamplight(AQilanPawn& InOwner):Owner(InOwner){}
    bool Setup(const TSharedPtr<FJsonObject>& Scene);
    int32 Surface(const FString& Material)const;
    int32 Fixture(const TSharedPtr<FJsonObject>& Source)const;
    bool Tick(float Dt,bool Snap);
    void Energize();
    void Supply(int32 Slot,float Blend,float& Demand,float& Temperature);

    float Output(int32 Slot,FLinearColor& Spectrum)const;
    int32 Select(const FVector& Eye,const FVector& Direction,double& Distance)const;
    bool OwnGuard(int32 Button,const FVector& P,const FVector& H)const;
    FString Action(int32 Button)const;
    FString Hint(int32 Button)const;
    bool Press(int32 Button);
    bool Input(const FString& Operation);
    FString Status()const;
    static bool IsButton(int32 Code){return Code>=500 && Code<600;}

private:
    struct FPad
    {
        FVector Point=FVector::ZeroVector;
        FVector Normal=FVector::UpVector;
        FVector U=FVector::ForwardVector;
        FVector V=FVector::RightVector;
        double Width=0.,Height=0.;
        int32 Op=0;
    };
    struct FDriver
    {
        FString ID,View,Room;
        FName Zone;
        int32 Line=0,Layer=0,Socket=-1;
        bool NightOnly=false,Emitting=false;
        float Native=0.f,Target=0.f,Demand=0.f;
        TArray<FPad,TInlineAllocator<4>> Pads;
        FVector Guard=FVector::ZeroVector,Half=FVector::ZeroVector;
        FLinearColor Spectrum=FLinearColor::White;
        QLocalLamp::FDial Dial;
        QLocalLamp::FBallast Ballast;
    };
    bool HasSupply(const FDriver& D) const;
    bool Apply(int32 Slot,QLocalLamp::EControl Control,int32 Value=-1);
    int32 Decode(int32 Button)const;
    AQilanPawn& Owner;
    TArray<FDriver> Drivers;
    TMap<FString,int32> BySurface;
};
