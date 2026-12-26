#pragma once
#include "CoreMinimal.h"
#include "QilanCueView.h"
class AQilanPawn;
class UStaticMeshComponent;
class USphereComponent;
class APlayerController;

class FQilanCue {
public:
    explicit FQilanCue(AQilanPawn& InOwner):Owner(InOwner){}
    bool Attach(const FString& Name,UStaticMeshComponent* Mesh);
    bool Setup();
    static bool IsKey(int32 Code){return Code>=1180&&Code<=1197;}
    int32 Select(const FVector& Eye,const FVector& Direction,double& Distance)const;
    bool Press(int32 Key);
    bool StartAtMark();
    const QSlate::Console& DesktopGame()const{return Screen;}
    bool Input(const FString& Op);
    void Tick(double Dt);
    void Native(APlayerController* PC);
    void Leave();
    void Reset();
    bool Playing()const{return Ready&&Screen.Open;}
    bool Reporting()const{return Playing()||Screen.Game.Locked();}
    FString Status()const;
    FString Line()const;
private:
    enum Slot:int32 {Shaft=16,Axis,ObjectRay,Rebound,Disk,Target,Slots};
    struct FPart {
        TWeakObjectPtr<UStaticMeshComponent> Mesh;
        FTransform Dock;
        bool Visible=true;
    };
    AQilanPawn& Owner;
    QSlate::Console Screen;
    FPart Parts[Slots];
    TWeakObjectPtr<USphereComponent> Guards[16];
    FTransform ReturnLens=FTransform::Identity;
    float OriginalFov=70.f;
    int32 StartStation=-1;
    bool Ready=false,Dirty=true,NativeClick=false;
    double CheckDelay=0.;
    bool Close()const;
    bool Clear()const;
    bool BeginGame();
    double Aspect()const;
    void Camera();
    void Show(int32 Id,bool Visible);
    void Place(int32 Id,const FTransform& Transform);
    void LineMesh(int32 Id,QSlate::V A,QSlate::V D,double Len);
    void AimGeometry();
    void Present();
};
