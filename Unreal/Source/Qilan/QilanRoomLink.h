#pragma once
#include "CoreMinimal.h"

class AQilanPawn;
class APlayerController;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class FJsonObject;
struct FRoomState;

class FQilanRoomLink final {
    AQilanPawn& Owner;
    TUniquePtr<FRoomState> Data;
    explicit FQilanRoomLink(AQilanPawn& In);
    bool Ray(double X,double Y,int& Jack,int& PX,int& PY)const;
    void Pointer(double X,double Y,int Action);
    void Keyboard(int Key,int Action,int Detail=0);
public:
    ~FQilanRoomLink();
    static TSharedPtr<FQilanRoomLink> Start(AQilanPawn& Pawn);
    void Bind(const FString& Name,UMaterialInstanceDynamic* Source,UStaticMeshComponent* Body,int32 Slot);
    void Advance(float Delta);
    bool Desktop()const;
    void Select(uint32 Mask);
    bool Here()const;
    void Blur();
    bool Native(APlayerController* Controller);
    void Browser(const TSharedPtr<FJsonObject>& Message);
    FString Report()const;

    static bool CameraAllowed(const FString& Name);
#include "ResidenceKitAPI.inl"
};
