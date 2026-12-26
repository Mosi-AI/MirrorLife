#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "QilanFabricsMechanics.h"

namespace QVent {struct Network;struct Patch;}
class FJsonObject;
class UMaterialInstanceDynamic;
class FQilanClothSystem
{
public:
    bool Load(AActor* Site,const TSharedPtr<FJsonObject>& World);
    void Tick(float Dt,const FVector& Eye,float Now,const QVent::Network& Airflow,int32 Circuits,const FVector& Forward,bool bWalking);
    // Semantic controls and direct ray contact use the same motor state.
    bool Command(const FString& Op);
    int32 Select(const FVector& Eye,const FVector& Direction,double& Distance,int32* Leaf=nullptr,
                 QFiber::Hit* Contact=nullptr,bool bRailsOnly=false)const;
    int32 Clasped()const{return Grip.Leaf<0?INDEX_NONE:Grip.Rail<0?FabricStart+Grip.Leaf:600+Grip.Rail;}
    // Audio follows the material point in world cm; both gains are [0,1].
    bool GripSignal(FVector& PosCm,float& Intensity,float& Wet)const;
    void Take(int32 Button,const FVector& Eye,const FVector& Direction,double Reach);
    void Pull(const FVector& Eye,const FVector& Direction);
    void LetGo(bool Confirm);
    bool Press(int32 Button);
    FString Action(int32 Button)const;
    FString Status()const;
    FString WindReport()const;
    bool InMotion()const;
    double DriveWatts()const;
    bool Brush(const FVector& From,FVector& To)const;
    void Obstacle(const FVector& Position,const FVector& Extent);
    void Restore();
    static constexpr int32 FabricStart=30000,FabricCount=1000;
    static bool IsFabric(int32 Button){return Button>=FabricStart&&Button<FabricStart+FabricCount;}
    // Shared hands dispatcher, including button-up and focus cancellation.
    static bool IsShade(int32 Button){return (Button>=600&&Button<624)||IsFabric(Button);}
    void UpdateDaylight(const FLinearColor& Flux);
    int32 Active=0;
    float TravelMM=0,PinError=0;
private:
    struct FStitch
    {
        int32 A,B;
        float Rest,Softness,Lambda;
    };
    struct FPanel
    {
        int32 Rows,Cols;
        bool bReverse=false;
        float Mass,Compliance,Damping,Response,Range;
        FVector3f Center,Front,MinP,MaxP;
        TArray<FVector2f> RowZ;
        TArray<uint8> Catchable;
        QFiber::Pinch<FVector3f> Touch;
        QFiber::Cut Pattern=QFiber::Cut::Linen;
        int32 Outward=0;
        QFiber::Sheet<FVector3f> State();
        void Layout();
        FVector3f PocketMin=FVector3f::ZeroVector,PocketMax=FVector3f::ZeroVector;
        bool bGuided=false;
        TArray<FVector3f> P,Previous,Rest;
        TArray<FVector> Render,Normals;
        TArray<FVector2D> UV;
        TArray<FProcMeshTangent> Tangents;
        TArray<FLinearColor> Hemispheres;
        TArray<float> Free,InvMass;
        TArray<FStitch> Stitches;
        TWeakObjectPtr<UProceduralMeshComponent> Surface;
        FString Kind,MeterKey;
        float LastAdvance=-1.f;
        void Join(int32 A,int32 B,float Strength);
        void Step(float Dt,float Now,float Gain,const QVent::Patch& Patch,const FVector3f* Walker);
        void Present(bool bFirst);
        int32 Rail=-1,TravelAxis=0,Period=0,Frames=0;
        float Here=0;
        TArray<FVector3f> Dressed;
        TArray<FVector2f> Paths;
        void PresentHooks(bool First);
        void Slide(float S);
        FVector3f Sample(int32 Index,float S)const;
        bool bMoving=false;
    };
    TMap<FString,TWeakObjectPtr<UMaterialInstanceDynamic>> Weaves;
    TArray<FPanel> Cloth;
    struct FMeter
    {
        int32 Panel=INDEX_NONE,Room=-2;
        float JetX=0.f,JetY=0.f,SumX=0.f,SumY=0.f,PeakMPS=0.f,SumSquare=0.f,PeakMM=0.f;
    };
    TArray<FMeter,TInlineAllocator<10>> VisibleAir;
    struct FClasp
    {
        int32 Rail=INDEX_NONE,Axis=-1,Leaf=INDEX_NONE;
        FVector Start=FVector::ZeroVector,Observer=FVector::ZeroVector;
        FVector Look=FVector::ZeroVector;
        double Travel=0.,At=0.,Depth=0.;
        bool Moved=false,Braking=false;
    } Grip;
    struct FDrive
    {
        FString ID;
        int32 Line=0;
        float Stroke=.15f,Current=0,Target=0,Speed=0;
        bool bPowered=true,bObstructed=false,bManual=false;
    };
    struct FObstacle{FVector3f Min,Max;};
    TArray<FObstacle> Obstacles;
    TArray<QFiber::Guard<FVector3f>> Structure;
    int32 Foreground=INDEX_NONE,Settling=INDEX_NONE;
    void LoadGuards(const FJsonObject& World);
    void StartContact(int32 Index,const QFiber::Hit& Hit,const FVector& Direction);
    void PrepareContact(FPanel& A);
    FString GripStatus()const;
    TArray<FDrive> Drives;
    bool Rig(FPanel& A,const FJsonObject& Record,const TArray<uint8>& Stream);
    void DriveTick(float Dt,const FVector& Eye,int32 Circuits);
    bool Intercept(int32 Index,float To)const;
    float Accum=0;
};
