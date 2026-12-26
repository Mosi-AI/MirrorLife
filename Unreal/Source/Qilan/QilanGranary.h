#pragma once
#include "CoreMinimal.h"
#include "QilanRoast.h"
#include "QilanClearance.h"

class FQilanHands;
class UPrimitiveComponent;
class UQilanEnvelope;
class UInstancedStaticMeshComponent;
class FJsonObject;

// Metered steel-bail canister. The moving keeper and cap are child meshes and
// cells of the original rigid. Released beans have independent world positions.
class FQilanGranary
{
    enum { KeeperButton=870,LidButton=871 };
    FQilanHands& Hands;
    int32 Index=INDEX_NONE,FirstLid=0,FirstJaw=0;
    TWeakObjectPtr<UQilanEnvelope> Shell;
    TArray<TWeakObjectPtr<UPrimitiveComponent>> Cap,Lever;
    TWeakObjectPtr<UPrimitiveComponent> Seeds[3];
    TWeakObjectPtr<UInstancedStaticMeshComponent> Inside[3],Outside[3];
    FVector Pin=FVector::ZeroVector,Pin2=FVector::ZeroVector,Base=FVector::ZeroVector;
    FVector OriginalMass=FVector::ZeroVector,DryMoment=FVector::ZeroVector;
    double CapArc=0.,JawArc=0.,Scale=.1032,Dry=1.12,Grams=.16;
    double Lid=0.,Jaw=0.,WantLid=0.,WantJaw=0.,Accumulator=0.,Motion=0.,Settle=0.;
    bool LastWasClose=false,Busy=false,Obstructed=false,Tip=false,Assisted=false,Ready=false;
    bool InsideDirty=true,OutsideDirty=true;
    int32 Note=0,Received=0,Falling=0,Resting=0;
    double Notice=0.,Progress=0.,ReturnAngle=0.,EntryDistance=0.;
    FVector Entry=FVector::ZeroVector;
    FQuat EntryQ=FQuat::Identity;
    QRoast::Batch Stock;
    struct FLoose
    {
        FVector P=FVector::ZeroVector,U=FVector::ZeroVector;
        double Roll=0.,Quiet=0.;
        bool Landed=false,Accepted=false;
    };
    FLoose Loose[QRoast::Batch::Count];
    FTransform Bend(bool IsLid,double Fraction)const;
    FVector At(double X,double Y,double Z)const;
    bool Allowed(const FTransform& Body,bool IsLid,double Fraction)const;
    bool Move(bool IsLid,double Fraction);
    void MotionStep(double Delta);
    void Leave(int32 K,const QRoast::Grain& B,const FTransform& Pose);
    void Travel(double Dt);
    void Draw();
    void Weight(bool Moved);
    void Notify(int32 Value);
public:
    explicit FQilanGranary(FQilanHands& In);
    static bool Key(int32 Button){return Button==KeeperButton || Button==LidButton;}
    static FString Identifier(int32 Button);
    bool Add(UPrimitiveComponent* Part,const TSharedPtr<FJsonObject>& Data);
    void Setup();
    void Reset();
    void Release();
    bool Owns(int32 Body)const{return Ready && Body>=0 && Body==Index;}
    int32 Subject()const{return Index;}
    bool Sealed()const;
    bool Extended(int32 Body)const{return Owns(Body) && (Lid>0. || Jaw>0.);}
    void Select(const FVector& Eye,const FVector& Ray);
    bool Toggle(int32 Button=0);
    bool Tilt(bool Down);
    void Tick(double Dt);
    void Guide(FVector& Position,FRotator& Wrist,double Dt);
    void Extra(const FTransform& Pose,TArray<QClear::OBB>& Result)const;
    bool Clear(const FTransform& Pose)const;
    FString Status()const;
    FString Hint()const;
};
