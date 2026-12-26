#pragma once
#include "CoreMinimal.h"
#include "QilanJadeClub.h"

class AQilanPawn;
class APlayerController;
class FJsonObject;
class UBoxComponent;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UProceduralMeshComponent;

class FQilanJade
{
public:
    explicit FQilanJade(AQilanPawn& InOwner):Owner(InOwner){}
    bool Attach(const FString& Key,UStaticMeshComponent* Piece);
    bool Setup(const TSharedPtr<FJsonObject>& World);
    bool Locks(int32 Index)const;
    static bool IsKey(int32 Code){return (Code>=1020 && Code<=1039)||(Code>=1140 && Code<=1154)||(Code>=1156 && Code<=1169);}
    int32 Select(const FVector& Eye,const FVector& Ray,double& Distance);
    bool Press(int32 Code,bool PanelKey=true);
    bool Input(const FString& Op);
    bool Shortcuts(APlayerController* PC);
    FString Label(int32 Code)const;
    FString Hint(int32 Code)const;
    FString Status()const;
    void Tick(double Seconds);
    void Reset();
    bool PanelHere(const FString& View) const
    {
        return Table.Ready && Close() &&
            !(View==TEXT("JadeTiles") && !Table.On && Table.Stage==QJade::Phase::Display);
    }
private:
    struct FPart
    {
        TWeakObjectPtr<UStaticMeshComponent> Piece;
        TWeakObjectPtr<UBoxComponent> Guard;
        FTransform Rest=FTransform::Identity;
        FTransform Socket=FTransform::Identity;
    };
    struct FTile
    {
        TWeakObjectPtr<UBoxComponent> Guard;
        FTransform Last=FTransform::Identity;
        int32 Glyph=-1;
    };
    AQilanPawn& Owner;
    QJade::ClubTable Table;
    FVector Centre=FVector::ZeroVector;
    FPart Lift[4],Rod[4],Door[4],Keys[12],Die[2];
    bool HasDice=false,HasGarden=false,LoadedGarden=false;
    int32 LastSpin=-1;
    double LastBeat=-1.;
    int32 Pair[2]={-1,-1};
    FTile Tiles[QJade::Capacity];
    TWeakObjectPtr<UInstancedStaticMeshComponent> Stock;
    TWeakObjectPtr<UProceduralMeshComponent> Glyphs,Diodes,PetalInk;
    double LastLift=-1.,LastCover=-1.,LastKnock=-1.,Pulse=0.,LampTick=0.;
    int32 Previous=-1,Revision=-1,Look=-1,LastEvent=-1,LastBlock=-1;
    bool Latched=false,Lit=false,Wake=true;
    bool Close()const;
    int32 Seat()const;
    bool DeviceLine()const;
    void Sense();
    void Retain(bool Own);
    void Magazine(bool Load);
    void Sync();
    FTransform Transform(int32 Id)const;
    void Move(FPart& Part,const FTransform& Pose);
    bool Build();
    void DrawInk();
    void Readout();
};
