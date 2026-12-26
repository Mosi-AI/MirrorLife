#pragma once
#include "CoreMinimal.h"
#include "QilanPace.h"

class AQilanPawn;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;

class FQilanStride
{
    AQilanPawn& Owner;
    QPace::Drive Drive;
    TWeakObjectPtr<UStaticMeshComponent> Cap[6],Clip;
    FTransform CapHome[6];
    TWeakObjectPtr<UInstancedStaticMeshComponent> Lugs,Drums,Line;
    TWeakObjectPtr<UMaterialInstanceDynamic> Display,Rubber,Pilot;
    TArray<FTransform> Treads,Laces,Rollers;
    TArray<FTransform> PreviousTreads,PreviousLaces,PreviousRollers;
    double GearTravel=0.,IdleCheck=0.;
    int32 Station=INDEX_NONE;
    double ClipOut=0.,DisplayAge=0.;
    bool Ready=false,Dirty=true,Media=false,Watched=false;
    bool Held() const;
    int32 Side=-1;
    bool Loaded(int32 Path) const;
    bool ExitFree(int32 Path) const;
    void UseSide(int32 Path);
    void Track();
    void Console();
    void Draw();
    void Tell(int32 Why);
    void Sense();
    void Enter();
public:
    explicit FQilanStride(AQilanPawn& Site):Owner(Site){}
    static bool Key(int32 Id){return Id>=QPace::Mains && Id<QPace::Limit;}
    static FString Action(int32 Id);
    static FString Help(int32 Id);
    bool Add(const FString& Name,UStaticMeshComponent* Part,const TArray<FTransform>& Home);
    void Bind(const FString& Name,UMaterialInstanceDynamic* MID);
    bool Setup();
    bool Own(int32 Id) const{return Ready && Id==Station;}
    bool Near() const;
    bool Aboard() const;
    bool IdleMap() const{return !Ready || (!Aboard() && Drive.powered() && !Drive.blocked);}
    bool Able() const;
    bool MayBoard();
    bool MayLeave();
    void Change(int32 Target);
    void Tick(double Dt);
    int32 Select(const FVector& Eye,const FVector& Dir,double& Distance) const;
    void Press(int32 Id);
    bool Input(const FString& Op);
    FString Status() const;
};
