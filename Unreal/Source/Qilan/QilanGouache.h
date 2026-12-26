#pragma once
#include "CoreMinimal.h"
#include "QilanClearance.h"
#include "QilanGouacheSurface.h"

class AQilanPawn;
class FQilanHands;
class UQilanEnvelope;
class UPrimitiveComponent;
class UMaterialInstanceDynamic;
class UBoxComponent;
class FJsonObject;

// One instance for the physical breakfast table. The three implements are
// existing Chaos rigids. The only painting substrate is the measured leaf.
class FQilanGouache
{
    enum { Catch=1000, Tab=1001 };
    enum ENote { Quiet=0, Obstructed, LiftFirst, NeedsWater, Fresh, Original, Replace,
                 NeedsOpen, NoContact, Far, PickupFailed };
    enum EStage { Free=0, Raise, Transit, Approach, Writing, Return };
    struct FAim
    {
        QWash::Contact Area=QWash::Air;
        int32 Index=INDEX_NONE;
        FVector Point=FVector::ZeroVector;
        FVector Normal=FVector::UpVector;
        bool Same(const FAim& Other)const{return Area==Other.Area && Index==Other.Index;}
        bool Live()const{return Area!=QWash::Air;}
    };
    struct FPaint;
    TUniquePtr<FPaint> Paint;
    FQilanHands& Hands;
    int32 Tin=INDEX_NONE,Tools[3]={INDEX_NONE,INDEX_NONE,INDEX_NONE};
    int32 CapCell=0;
    FVector Tip[3]{};
    TWeakObjectPtr<UQilanEnvelope> Shell;
    TArray<TWeakObjectPtr<UPrimitiveComponent>> Cap,Stock;
    TWeakObjectPtr<UPrimitiveComponent> Sheet,Jar;
    QWash::Leaf Leaf;
    FVector Basin=FVector::ZeroVector,Pin=FVector::ZeroVector,Half=FVector::ZeroVector;
    FVector LidLocal=FVector::ZeroVector,IdleCOM=FVector::ZeroVector;
    double Lid=0.,Want=0.,Arc=0.,LidShare=0.;
    bool Ready=false,Moving=false,Mounted=false,LastOpen=false;
    EStage Stage=Free;
    ENote Note=Quiet;
    double Notice=0.,Confirm=0.,Parking=0.;
    bool Pressed=false,Lowering=false,WaitMouse=false;
    double LiftZ=0.,Power=0.,Outside=0.,Grad=0.,ApproachTime=0.;
    FVector Hold=FVector::ZeroVector;
    FQuat Command=FQuat::Identity;
    FAim Here,Goal;
    int32 Touch=0,Events=0;
    FVector PointNow=FVector::ZeroVector;
    double LastGap=0.;
    FTransform Bend(double U)const;
    FTransform BoxAt(const FTransform& Pose,double U)const;
    bool Allowed(const FTransform& Pose,double U)const;
    bool SetLid(double U);
    void Swing(double Delta);
    void Mount(bool On);
    void Notify(ENote Value);
    int32 Implement(int32 Body)const;
    bool Visible(const FVector& Eye,const FVector& To,int32 Skip,int32 Skip2=INDEX_NONE,double Skin=.07)const;
    FAim Aim(const FVector& Eye,const FVector& Ray,int32 Pen)const;
    void TouchPaper(int32 Pen,double Dt);
    bool PaintSetup();
    void ShowPaint(double Dt,bool Force=false);
    void SendColour();
    void Upload();
public:
    explicit FQilanGouache(FQilanHands& In);
    ~FQilanGouache();
    static bool Key(int32 Button){return Button==Catch || Button==Tab;}
    static FString Identifier(int32 Button);
    bool Add(UPrimitiveComponent* Part,const TSharedPtr<FJsonObject>& Data);
    void Setup();
    void Reset();
    void Release();
    bool Owns(int32 Index)const{return Ready && Index>=0 && Index==Tin;}
    bool IsTool(int32 Index)const{return Ready && Implement(Index)>=0;}
    bool Packed(int32 Index)const{return !Owns(Index) || (!Moving && Lid==0.);}
    bool Extended(int32 Index)const{return Owns(Index) && Lid>0.;}
    bool Wide(const UBoxComponent* B)const;
    bool Engaged()const{return Stage!=Free;}
    int32 Subject(int32 Button)const{return Button==Catch?Tin:INDEX_NONE;}
    void Select(const FVector& Eye,const FVector& Ray);
    bool Toggle(int32 Button=0);
    bool Pressure(bool Down);
    bool SetDown();
    bool WaitForLevel();
    void Guide(FVector& Position,FRotator& Wrist,double Dt);
    void Extra(const FTransform& Pose,TArray<QClear::OBB>& Result)const;
    bool Clear(const FTransform& Pose)const;
    void Tick(double Dt);
    FString Status()const;
    FString Hint()const;
};
