#pragma once
#include "CoreMinimal.h"
#include "QilanDrinks.h"

class AQilanPawn;
class UStaticMeshComponent;
class URectLightComponent;

class FQilanIce
{
    AQilanPawn& Owner;
    static constexpr int32 MaxBlocks=QIce::Cells;
    static constexpr int32 PartCount=4+MaxBlocks;
    enum EPart { PaddlePart,DoorPart,ReelPart,EyePart,Prism };
    struct FMount
    {
        // The opaque trapped-air inclusions and clear body export separately.
        TArray<TWeakObjectPtr<UStaticMeshComponent>> Links;
        FTransform Rest;
        bool Shown=false;
        float Surface[5]={0.f,0.f,0.f,-42.f,0.f};
        void Waterline(FVector Axis=FVector::ZeroVector,double Head=-42.,double Dye=0.);
        void Move(const FTransform& Transform,bool Show=true);
    };
    FMount Art[PartCount];
    bool Active=false;
    QIce::Piece Block[MaxBlocks];
    QIce::Feed Feeder;
    QIce::Sensor Sense;
    int32 Down=INDEX_NONE,Joined=0;
    FVector2D Pressed=FVector2D::ZeroVector;
    FVector Last=FVector::ZeroVector;
    double Stamp=0.,Loss=0.,InStep=0.;
    double Onset[MaxBlocks]{},Dew[MaxBlocks]{};
    TWeakObjectPtr<URectLightComponent> Task;
    bool Lit=false;
    FQilanDrinks& Drinks()const;
    void Probe(double Dt);
    void Stage(double Dt);
    void Advance(int32 Index,double Dt);
    bool Catch(int32 Index,FVector From,FVector To);
    void Melt(int32 Index,double Ml);
    void Draw();
    void DrawPiece(int32 Index,const FTransform& T);
    bool Reclaim(int32 Key);
public:
    explicit FQilanIce(AQilanPawn& P):Owner(P){}
    bool Attach(const FString& Key,UStaticMeshComponent* Mesh);
    bool Setup();
    void Reset();
    void Tick(double Seconds);
    void Unseat(int32 Body,const FTransform& Vessel,const FVector& Velocity,const FVector& Normal);
    void Incoming(FQilanDrinks::FCup& C,const QPour::Mix& Amount,int32 Type,double Celsius);
    void InCup(FQilanDrinks::FCup& C,const FTransform& T,const FVector& N,double Dt);
    void Guide(FVector& Destination,const FRotator& Wrist);
    static bool Key(int32 Value){return Value>=960 && Value<960+MaxBlocks;}
    int32 Select(const FVector& Eye,const FVector& Dir,double& Distance)const;
    void Press(int32 Code,FVector2D Pointer);
    void Release(bool Cancel,FVector2D Pointer);
    bool Control(const FString& Op);
    FString Status()const;
};
