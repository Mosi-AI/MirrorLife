#pragma once

#include "CoreMinimal.h"
#include "QilanGTDrive.h"

class AQilanPawn;
class UPrimitiveComponent;
class UBoxComponent;
class ULocalLightComponent;

class FQilanGT
{
    AQilanPawn& Owner;
    QGT::Drive Unit;
    QGT::Pose Current{0.};
    struct FPart
    {
        TWeakObjectPtr<UPrimitiveComponent> Mesh;
        int32 Role=-1;
        FTransform Last;
    };
    TArray<FPart> Moving;
    TWeakObjectPtr<UBoxComponent> Guard[QGT::BodyCount];
    TWeakObjectPtr<ULocalLightComponent> FootLight;
    int32 DriverSeat=INDEX_NONE;
    bool HasLoad() const;
    bool ClearExit() const;
    bool Observe() const;
    void Pose();
    void Response(int Reason);
    bool Aim(const FString& Op);
public:
    explicit FQilanGT(AQilanPawn& InOwner):Owner(InOwner){}
    static bool Key(int32 K){return QGT::Key(K);}
    bool Mounted() const{return DriverSeat>=0;}
    bool OwnSeat(int32 Seat)const{return Mounted() && DriverSeat==Seat;}
    bool Active() const{return Mounted()&&Unit.active();}
    bool Pilot() const;
    bool MapSupply() const;
    bool MayBoard() const;
    bool MayLeave();
    void ChangedView(int32 Next);
    int32 Select(const FVector& Eye,const FVector& Direction,double& Distance) const;
    bool Pass(const FVector& A,const FVector& B,double Ground) const;
    bool PassThrough(int32 Button,const FVector& Center,const FVector& Half) const;
    void Press(int32 K);
    FString Action(int32 K) const;
    FString Hint(int32 K) const;
    FString Status() const;
    bool Input(const FString& Op);
    bool Add(const FString& Role,UPrimitiveComponent* Component,const FTransform& Home);
    bool Setup();
    void Tick(float Seconds);
    void Bind(int32 Slot,ULocalLightComponent* Light);
    float Flux(int32 Slot,float Distance) const;
    float Footwell(FLinearColor& Color) const;
    float Face(const FString& Name,FLinearColor& Color) const;
};
