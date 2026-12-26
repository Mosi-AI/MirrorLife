#pragma once

#include "CoreMinimal.h"
#include "QilanChairPath.h"

class AQilanPawn;
class UBoxComponent;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class FJsonObject;

class FQilanStudySeat
{
    AQilanPawn& Owner;
    QOffice::Rig Rail;
    QOffice::TravelState Path;
    TWeakObjectPtr<UStaticMeshComponent> Shell;
    TWeakObjectPtr<UInstancedStaticMeshComponent> Casters[3];
    TArray<TWeakObjectPtr<UBoxComponent>> Bodies;
    TArray<FTransform> Updates;
    TArray<int32> Levels;
    TArray<QClear::OBB> Stops;
    int32 Desk=-1;
    int32 Index=-1, Walk[2]={-1,-1};
    int32 GrabKey=-1, Side=0;
    FVector EyeHome{}, AimHome{}, FootHome[2]{};
    FTransform ChairHome;
    bool LoadInHand() const;
    bool Occupied() const;
    bool Operating() const;
    bool Nearby() const;
    bool PlaceToStand(FVector& Where,int32& Exit) const;
    bool Mounted() const{return Index>=0;}
    int32 Permitted() const;
    void Pose();
    void Respond(int32 Why);
    void SitHere();
    void Obstacles(TArray<QClear::OBB>& Local) const;
    bool Loaded() const;
    FTransform CasterPose(int32 Bank,int32 Slot) const;
public:
    explicit FQilanStudySeat(AQilanPawn& Client):Owner(Client){}
    bool Add(UStaticMeshComponent* Part,const TArray<FTransform>& Homes,const TSharedPtr<FJsonObject>& Spec);
    bool Setup();
    bool Own(int32 Id) const{return Mounted() && Id==Index;}
    bool HasSeat() const;
    bool MaySit();
    bool MayRise();
    bool Active() const{return Mounted() && (Path.captured || Path.rolling());}
    int32 Captured() const{return Path.captured?GrabKey:-1;}
    static bool Key(int32 Id){return Id>=QOffice::Pull && Id<=QOffice::Sit;}
    static FString Label(int32 Id);
    static FString Hint(int32 Id);
    int32 Select(const FVector& Eye,const FVector& Aim,double& Range) const;
    void Follow(const FVector& Eye,const FVector& Aim);
    void Press(int32 Id,const FVector& Eye,const FVector& Aim,double Range);
    void Release(bool Cancel);
    void Cancel();
    bool Input(const FString& Op);
    void Tick(double Dt);
    bool Pass(const FVector& From,const FVector& To,double Z) const;
    FString Status() const;
};
