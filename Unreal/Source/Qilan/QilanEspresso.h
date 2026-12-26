#pragma once
#include "CoreMinimal.h"
#include "QilanEspressoModel.h"
class UProceduralMeshComponent;
class UStaticMeshComponent;
class UBoxComponent;
class UPointLightComponent;
class AQilanPawn;
class FQilanDrinks;

class FQilanEspresso
{
public:
    explicit FQilanEspresso(AQilanPawn& Pawn):Owner(Pawn){}
    bool Attach(const FString& Key,UStaticMeshComponent* Piece);
    bool Setup();
    void Reset();
    static bool IsKey(int32 Code){return Code>=QCima::Start && Code<QCima::Start+QCima::Count;}
    int32 Select(const FVector& Eye,const FVector& Dir,double& Distance)const;
    void Press(int32 Code,FVector2D Pointer);
    void Release(bool Abort,FVector2D Pointer);
    void Tick(double WallTime);
    FString Label(int32 Code)const;
    FString Hint(int32 Code)const;
    FString Status()const;
    bool Accept(const FVector& From,const FVector& To,double Grams,double& Taken);
    double Aperture()const{return Active?QCima::Ease(Model.Cover):0.;}
private:
    enum EPart {Lever,Rocker,Tap,Button,Lid,Doser,Handle,Manometer,Steam,Flag,ReadyLamp,
                Heater,Motor,Lamp,SeedCone,SeedDrum,SeedPile,SeedBelt,Powder,Parts};
    struct FPiece
    {
        TWeakObjectPtr<UStaticMeshComponent> Mesh;
        FTransform Rest=FTransform::Identity;
        TWeakObjectPtr<UBoxComponent> Guard;
        FTransform Socket=FTransform::Identity;
    };
    AQilanPawn& Owner;
    QCima::Machine Model;
    QCima::Probe Sensors;
    FPiece Part[Parts];
    int32 Objects[3]{-1,-1,-1};
    FVector2D Down=FVector2D::ZeroVector;
    TWeakObjectPtr<UPointLightComponent> Light;
    TWeakObjectPtr<UProceduralMeshComponent> Threads;
    double Survey=0.,Tone=-1.,HoldSec=0.;
    bool Active=false,Visible=false;
    int32 LastBeans=-1;
    static FVector Outlet(int32 I);
    void Probe();
    void Render();
    void Receive(const QCima::Credits& Amount);
    void Draw(bool Enabled);
    bool Guarded(EPart Key)const;
    void Pose(EPart PartId,FTransform World,bool Shown=true);
    void Rotate(EPart PartId,FVector Axis,double Angle);
    void Slide(EPart PartId,FVector Offset,FVector Scale=FVector::OneVector,bool Shown=true);
};
