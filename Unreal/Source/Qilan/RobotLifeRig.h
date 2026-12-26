#pragma once
#include "CoreMinimal.h"
#include "QilanFootfalls56.h"
#include "ResidentMotion56.h"
#include "VisitorMotion58.h"
class AQilanPawn;
class AActor;
class UStaticMeshComponent;
class UBoxComponent;
class FJsonObject;

// Per-link UE static meshes are shared by both court robots. No actors are
// spawned while playing. Transforms use UE centimetres and XYZW unit quaternions.
class FRobotRig final {
    friend class FRobotResidents;
    friend class FQilanGalley;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Parts;
    TArray<TWeakObjectPtr<UBoxComponent>> Solids;
    TArray<float> Samples;
    int32 Frames=0,Rate=0;
    double Time=0.;
    bool Shown=false;
    // Each rig submits all links together, including procedural poses.
    uint64 LastPoseFrame=MAX_uint64,CutFrame=MAX_uint64;
    double LastPoseTime=0.;
    FTransform Frame(int32 Index,int32 Link)const;
    FTransform Sample(double At,int32 Link)const;
    void PlaceAt(double At,const FTransform& Offset);
public:
    bool Mount(AActor* Site,const TSharedPtr<FJsonObject>& Info,const FString& Label,bool Animated);
    void Apply(int32 Part,const FTransform& World);
    void Show(bool Visible);
    void Pose(double Delta);
    FVector Anchor(int32 Part=0)const;
    bool Visible()const{return Shown;}
    int32 Links()const{return Parts.Num();}
    double Playhead()const{return Time;}
};
class FRobotResidents final {
    AQilanPawn& Owner;
    FRobotRig Hound,Flight,Kettle,Floor,Players[2];
    FVector FollowEye=FVector::ZeroVector;
    bool Follow=false,Lock=false;
    QFootfalls56::FTrack ContactTrack;
    QJoint56::FTrack Drives[4];
    QVisit58::Meadow Walk;
    FTransform LawnOffset=FTransform::Identity;
    double GaitDelta=0.;
    void Stroll(double Dt);
    bool Piloting=false,Returning=false;
    FVector AirPos=FVector::ZeroVector,AirVelocity=FVector::ZeroVector;
    double AirYaw=0.,AirRoll=0.,AirPitch=0.;
    void Copter(double Dt);
    FVector ClearSky(FVector Desired)const;
    void ReturnHome();
    void MeasureDrives(double Dt);
    void QuietDrives();
public:
    explicit FRobotResidents(AQilanPawn& In):Owner(In){}
    bool Load();
    FRobotRig* Court(int32 Side){return Side==0?&Players[0]:Side==1?&Players[1]:nullptr;}
    void Step(float Dt);
    bool Pilot(bool Enable);
    bool Cockpit()const{return Piloting;}
    void Fly(const FVector& Input,const FRotator& View,double Dt);
    // Standing footprint against the last visible pose. Units are centimetres.
    bool CanWalk(const FVector& From,const FVector& To,double Low,double High)const;
    void Attend(const FString& Key);
    void FreeCamera(){Follow=false;}
    FString Status()const;
};
