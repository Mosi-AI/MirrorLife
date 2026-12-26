#pragma once
#include "CoreMinimal.h"
#include "QilanCavalry.h"
#include "QilanRiverFlight.h"

class AQilanPawn;
class UBoxComponent;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;

class FQilanRiver
{
public:
    explicit FQilanRiver(AQilanPawn& In):Owner(In){}
    bool Attach(const FString& Tag,UStaticMeshComponent* Component);
    bool Setup();
    static bool Key(int32 Code){return Code>=1220 && Code<=1262;}
    int32 Select(const FVector& Eye,const FVector& Direction,double& Best);
    FString Label(int32 Code)const;
    FString Hint(int32 Code)const;
    bool Action(const FString& Op);
    bool Press(int32 Code);
    void Reset();
    void Tick(double Seconds);
    FString Status()const;
    bool PanelHere(const FString& View) const
    {
        return NearStudies() ||
            (View!=TEXT("HeronKey") && View!=TEXT("RiverLight") && NearBoard());
    }
private:
    struct FCarving
    {
        TWeakObjectPtr<UStaticMeshComponent> Model;
        TWeakObjectPtr<UBoxComponent> Body;
        FTransform Home=FTransform::Identity;
        FVector Start=FVector::ZeroVector;
        FVector End=FVector::ZeroVector;
        FVector Display=FVector::ZeroVector;
        double Rise=0.,Lead=0.,Span=0.;
    };
    AQilanPawn& Owner;
    QCavalry::Match Game;
    QRiverFlight::Plan ResetPath;
    TUniquePtr<QCavalry::Match> SavedGame;
    int32 Candidate=0;
    FCarving Part[35];
    TWeakObjectPtr<UInstancedStaticMeshComponent> Marker[2];
    int32 Aim=-1,Advice=-1,Pressing=-1,Changed=-1;
    double Age=0.,Duration=0.,Delay=0.,Armed=0.,Pulse=0.;
    bool Ready=false,Show=true,Hints=false,Watching=false;
    bool NearBoard()const;
    bool NearStudies()const;
    bool CanPlay()const;
    FVector Place(int32 I)const;
    void Begin(bool Returning=false);
    void Move(int32 I,const FVector& X);
    void Illuminate();
    void KeyDown(int32 I);
};

