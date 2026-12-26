#pragma once
#include "CoreMinimal.h"
#include "QilanBrittle.h"

class FQilanHands;
class AQilanPawn;
class UPrimitiveComponent;
class USceneComponent;
class UMaterialInterface;
class UBoxComponent;
class UProceduralMeshComponent;
class FJsonObject;
struct FHitResult;

// Recorded hit callbacks only collect a witness. Collision bodies and their
// render components are replaced on the game thread at the next hands tick.
class FQilanFracture
{
    FQilanHands& Hands;
    AQilanPawn& Owner;
    struct FPattern
    {
        int32 Offset=0,Bytes=0,Count=0,Grade=0;
        FVector Witness=FVector::ZeroVector;
    };
    struct FImpact
    {
        FVector Point=FVector::ZeroVector,Normal=FVector::UpVector;
        FVector Incoming=FVector::ZeroVector;
        QBrittle::Outcome Response;
        int32 Floor=0;
        // Exact top of a level static support, when the contact exposes it.
        double SupportZ=0.;
        bool OnSlab=false;
        TWeakObjectPtr<UBoxComponent> Support;
    };
    struct FSource
    {
        int32 Index=INDEX_NONE,Kind=0;
        TArray<FPattern> Modes;
        TArray<FString> Finish;
        TArray<TWeakObjectPtr<USceneComponent>> Covered;
        FVector Velocity=FVector::ZeroVector,Spin=FVector::ZeroVector;
        FVector Center=FVector::ZeroVector;
        double SoundAt=-1.,Gather=0.,Tolerance=1.;
        bool Sampled=false;
        FImpact Next;
    };
    struct FChip
    {
        TWeakObjectPtr<UBoxComponent> Body;
        TWeakObjectPtr<UProceduralMeshComponent> Mesh;
        TWeakObjectPtr<UBoxComponent> Support;
        double LastBase=0.;
        int32 Parent=INDEX_NONE;
        double Age=0.,Quiet=0.;
    };
    struct FRing
    {
        int32 Serial=0,Kind=0;
        FVector At=FVector::ZeroVector;
        double Time=0.,Pitch=1.,Weight=0.;
        bool Shatter=false;
    };
    TArray<FRing> Events;
    TArray<FSource> Sources;
    TArray<FChip> Chips;
    TMap<UPrimitiveComponent*,int32> Rigid;
    TMap<FString,TWeakObjectPtr<UMaterialInterface>> Finishes;
    int32 Packet=0,No=0,Set=0,MostRecent=INDEX_NONE;
    double Time=0.;
    int32 Report=0,Conflict=INDEX_NONE;
#if !UE_BUILD_SHIPPING
    struct FSample
    {
        FString Object;
        int32 Frame=0,Row=0,Fail=0,Start=0,Floor=-1,Hits=0;
        double SoleDepth=0.,SoleEnd=0.;
        double T=0.,Depth=0.,Ratio=0.,Joules=0.,Free=0.,Mass=0.,Ml=0.,Lost=0.;
        bool Enabled=false,Finished=false,Running=false;
    } Probe;
    void Measure(double Dt);
#endif
    bool Read(FSource& Entry,const FPattern& P);
    bool Shatter(FSource& Entry);
    UMaterialInterface* Material(const FString& ID);
    void Clear(int32 Index);
    void Restore(int32 Index);
    void Audio(FSource& S,bool Failure);
    void Wear(double Dt);
public:
    explicit FQilanFracture(FQilanHands& Controller);
    bool Setup(const TSharedPtr<FJsonObject>& Scene);
    void Hit(UPrimitiveComponent* C,UPrimitiveComponent* Other,FVector Impulse,const FHitResult& Hit);
    void Begin(double Dt);
    void Observe(double Dt);
    void Reset();
    bool Input(const FString& Op);
    FString Status(int32 Tracking)const;
};
