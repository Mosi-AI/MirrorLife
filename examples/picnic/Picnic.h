#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "Picnic.generated.h"

class UCameraComponent;

UCLASS()
class QILAN_API APicnicMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    APicnicMode();
};

UCLASS()
class QILAN_API APicnicHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
};

UCLASS()
class QILAN_API APicnicPawn : public APawn
{
    GENERATED_BODY()
public:
    APicnicPawn();
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    bool bShowKeys = true, bManual = false, bPlaying = true;
    float Clock = 0, DX = 0, DY = 0;

private:
    UPROPERTY() TObjectPtr<UCameraComponent> Lens;
    UPROPERTY() TObjectPtr<class UAudioComponent> Ambience;
    UPROPERTY() TArray<TObjectPtr<class UMaterialInstanceDynamic>> Wind;
    TArray<FVector4f> Solids;
    TArray<FVector3f> YawKeys;
    FVector Eye = FVector::ZeroVector;
    FRotator Aim = FRotator::ZeroRotator;
    float Focus = 30, Breeze = 0;
    bool bTake = false, bStill = false, bReview = false, bPerf = false;
    double StartSeconds = 0;
    int32 Step = 0, Warmup = 45, Frames = 900;
    FString Folder;

    bool LoadScene();
    void Lighting();
    void Follow(float Time);
    void Fly(APlayerController* PC, float Delta);
    void ApplyLens();
};
