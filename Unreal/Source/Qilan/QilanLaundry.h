#pragma once

#include "CoreMinimal.h"
#include "QilanRinseGeometry.h"

class AQilanPawn;
class UBoxComponent;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class FJsonObject;

// No tickable actors or independent timers. The pawn owns both devices and
// updates their mechanical poses in the same frame as the utility circuits.
class FQilanLaundry
{
    friend class FQilanTaskOptics;
    enum EPart : int32
    {
        Hatch, Selector, StartKey, StopKey, PowerKey, Cylinder,
        FirstLoad, MiddleLoad, FrontLoad, Timer, Indicator, Caution, PhaseBar,
        Bolt, PartCount
    };
    struct FBody
    {
        int32 Kind=-1;
        FTransform Home=FTransform::Identity;
        TWeakObjectPtr<UStaticMeshComponent> Mesh;
        double Last=1.e10,Previous=1.e10;
    };
    struct FSegment
    {
        int32 Kind=-1;
        int32 Last=-1;
        TWeakObjectPtr<UInstancedStaticMeshComponent> Lights;
        TArray<FTransform> Home,Current;
    };
    struct FSupport
    {
        FTransform Local=FTransform::Identity;
        TWeakObjectPtr<UBoxComponent> Shape;
        int32 Load=-1;
    };
    struct FMachine
    {
        explicit FMachine(bool bDry):Unit(bDry){}
        QRinse::Unit Unit;
        TArray<FBody> Parts;
        TArray<FSegment> Displays;
        TArray<FSupport> Cells;
        FVector Hub=FVector::ZeroVector;
        FVector Pivot=FVector::ZeroVector;
        uint32 Seen=0;
        double LastHatch=1.e10;
    };
    AQilanPawn& Owner;
    FMachine Pair[2]={FMachine(false),FMachine(true)};
    bool bReady=false;
    void Colliders(FMachine& M);
    bool Unobstructed(const FMachine& M) const;
    bool Swing(const FMachine& M,double Target) const;
    void Present(FMachine& M,bool bNear);
    void Illuminate(FMachine& M);
public:
    explicit FQilanLaundry(AQilanPawn& InPawn):Owner(InPawn){}
    bool Add(UStaticMeshComponent* Mesh,UInstancedStaticMeshComponent* Instances,
             const TArray<FTransform>& Transforms,const TSharedPtr<FJsonObject>& Data);
    bool Setup();
    void Tick(float DeltaSeconds);
    bool CanPass(const FVector& From,const FVector& To,double Base) const;
    int32 Hit(const FVector& Eye,const FVector& Direction,double& Distance) const;
    bool Press(int32 Id);
    FString Hint(int32 Id) const;
    FString Status() const;
};
