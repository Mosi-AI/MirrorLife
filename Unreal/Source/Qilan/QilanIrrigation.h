#pragma once
#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"
#include "QilanOrchard.h"
#include "QilanSnowtrack.h"
#include "QilanSpindrift.h"
#include "QilanSward.h"
#include "QilanGait.h"

class AQilanPawn;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class UPrimitiveComponent;
class UTexture2D;
class FJsonObject;

// Outdoor controls and the two seasonal surface fields live with the house.
// No GPU readbacks. A head, camera, or menu can disappear without stopping
// the hydraulic clock, which supplies all three views of the same lawn.
class FQilanIrrigation
{
    struct FMount
    {
        FTransform Base;
        TWeakObjectPtr<UPrimitiveComponent> Part;
        int32 Slot=INDEX_NONE;
        void Set(UPrimitiveComponent* Item);
        void Shift(FVector Delta,double Radians=0.);
    };
    struct FKey
    {
        FMount Cap;
        FVector At=FVector::ZeroVector;
        FVector Pilot=FVector::ZeroVector;
        double Depress=0.;
        TWeakObjectPtr<UMaterialInstanceDynamic> Lamp;
        int32 Was=-1;
    };
    struct FUnit
    {
        FMount Stem,Wheel;
        TWeakObjectPtr<UProceduralMeshComponent> Jet;
        bool Shown=false;
        double LastImage=-1.;
    };
    struct FDrawer;
    AQilanPawn& Owner;
    QOrchard::Controller Pump;
    QSnow::Field Tracks;
    QSnow::Spindrift Loose;
    struct FChipMesh;
    TSharedPtr<FChipMesh> Chips;
    void ShowChips();
    QSnow::Bed SnowBelow=QSnow::Bed::None;
    TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> SnowSurfaces;
    double FirstFall=0.;
    double SealedAt=-1.;
    float IcePowder=0.f,LastIceDraw=-1.f;
    TWeakObjectPtr<UMaterialInstanceDynamic> IcePool;
    float PreviousDepth=-1.f;
    QTread::Field Lawn;
    QFoot::Count Foot;
    int32 TextureBelow=-1;
    double Damp=0.,Loudness=0.;
    bool LastImpact=false;
    FUnit Stations[QOrchard::Heads];
    FKey Keys[5];
    FVector Normal=FVector::UpVector;
    TStrongObjectPtr<UTexture2D> WetTile,SnowTile,TreadTile;
    TArray<FVector2f> Sleeves;
    TSharedPtr<FDrawer> Drawer;
    double LastMap=-1.,LastPress=-1.;
    bool DrawSteps=false;
    int32 LastSeason=-1;
    bool Configured=false,DrawWet=false;
    void WaterMap(bool Initial);
    void WinterMap(double Accumulated);
    void GrassMap(bool Initial);
    void ShowJets();
    void DetectSupply();
public:
    explicit FQilanIrrigation(AQilanPawn& InOwner);
    bool Setup(const TSharedPtr<FJsonObject>& Site);
    void Bind(UMaterialInstanceDynamic* Material,bool Snow);
    void BindWinter(UMaterialInstanceDynamic* Material);
    void BindIce(UMaterialInstanceDynamic* Material);
    float PoolSnowFraction() const {return IcePowder;}
    bool Attach(const FString& Label,UPrimitiveComponent* Mesh);
    void Installed();
    void Tick(double Dt);
    void ResetWalk();
    FString Pressure()const;
    static bool IsKey(int32 Key){return Key>=830 && Key<=834;}
    bool OwnGuard(int32 Code,const FVector& Center,const FVector& Half)const;
    int32 Select(const FVector& Eye,const FVector& Aim,double& Distance) const;
    bool Command(const FString& Op);
    bool Press(int32 Key);
    FString Label(int32 Key) const;
    FString Status() const;
};
