#pragma once
#include "CoreMinimal.h"
#include "QilanGalleyModel.h"
#include "QilanRackMotion.h"
#include "QilanRackReport.h"
class FJsonObject;

class AQilanPawn;
class FRobotRig;
class UStaticMeshComponent;
class UProceduralMeshComponent;
class UPointLightComponent;
class URectLightComponent;

// All interaction rays and fixture anchors are in the site's world centimetres.
// The thermostat and timing model remains independent from actor components.
class FQilanGalley
{
    friend class FQilanIce;
public:
    explicit FQilanGalley(AQilanPawn& Pawn);
    void Bind(const FString& Key,UStaticMeshComponent* Part);
    void LoadRack(const TSharedPtr<FJsonObject>& World);
    void RackGrab(int32 Index);
    bool RackAim(FVector& Point,FRotator& Wrist,double Dt);
    FString RackHint()const;
    void Setup();
    void Reset();
    void Tick(float DeltaSeconds);
    void StepBrewer(FRobotRig& Rig,double Dt);
    bool Input(const FString& Op);
    int32 Select(const FVector& Eye,const FVector& Direction,double& Distance)const;
    bool Press(int32 Code);
    FString Hint(int32 Code)const;
    FString Action(int32 Code)const;
    FString Status()const;
    bool Lit(const FString& Material)const;
    float Dimmer(const FString& Material,float Day)const;
    float LampScale(const FVector& PositionCm)const;
    void View(const FString& Name);
    bool MayOpen(const FString& Joint)const;
private:
    struct FBrew;
    TSharedPtr<FBrew> Brew;
    bool DrinkTea();
    void ManualRange();
    FString BrewStatus()const;
    struct FRange;
    TSharedPtr<FRange> Range;
    void BindRange(const FString& Part,UStaticMeshComponent* Piece);
    void SetupRange();
    void ResetRange();
    void RangeSensors();
    void TickRange(double Dt);
    bool IceRange(int32 Body,double& Deg,double NetJ=0.,double AddedGrams=0.);
    bool ViewRange(const FString& Name);
    bool RangeCommand(const FString& Area,const FString& Op);
    int32 SelectRange(const FVector& Eye,const FVector& Dir,double& Distance)const;
    FString RangeHint(int32 Code)const;
    FString RangeAction(int32 Code)const;
    bool RangeLit(const FString& Name)const;
    FString RangeStatus()const;
    struct FSegment
    {
        TWeakObjectPtr<UStaticMeshComponent> Original;
        TWeakObjectPtr<UProceduralMeshComponent> Display;
        FString Text;
        int32 Bars=-1;
        double LastU=-1.;
    };
    struct FControl
    {
        TWeakObjectPtr<UStaticMeshComponent> Model;
        double Angle=0.,Goal=0.,PressTime=0.,Previous=-1.e8;
    };
    struct FInterior
    {
        TWeakObjectPtr<UPointLightComponent> Point;
        int32 Which=-1;
    };
    AQilanPawn& Owner;
    QKitchen::FControls Sim;
    TArray<FSegment> Screens;
    TArray<FControl> Mechanisms;
    TArray<FInterior> Lights;
    int32 Pivots[QKitchen::Count];
    int32 ColdEast=-1,Freezer=-1;
    bool Ready=false;
    double DisplayClock=0.;
    uint64 LastMask=0;
    void SpawnLight(int32 Which,const FVector& Location,float Radius,float Lumens,float Kelvin);
    bool InteriorOn(int32 Which)const;
    void Sensors();
    void Illuminate();
    TWeakObjectPtr<URectLightComponent> ColdEmitters[4];
    float CabinetGain=-1.f,BinGain=-1.f,DoorAdapt=-1.f;
    void InstallCaseLights();
    void UpdateCaseLights();
    void Display();
    struct FBasin;
    TSharedPtr<FBasin> Basins[2];
    void WashFaces(double Dt);
    void WashContents(double Seconds);
    FVector RackSeats[3]{};
    FString RackGlass;
    QRack::Guide RackGuide;
    int32 RackSlot=INDEX_NONE;
    bool bRackReady=false;
    QRack::Report TrayLog[2];
    FString RackStatus()const;
    void Move(double Dt);
    bool Key(int32 Which,QKitchen::EKey Operation,int32 Part=-1);
    bool Door(int32 Which,QKitchen::EKey Operation);
    bool CommandDoor(int32 Index,bool Open);
    double Progress(int32 Index,bool IncludeTarget=false)const;
    FTransform Turn(int32 Which)const;
};

