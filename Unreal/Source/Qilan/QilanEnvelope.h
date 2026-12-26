#pragma once
#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "QilanEnvelope.generated.h"

// The enclosing oriented box remains the interaction broad phase. Chaos
// receives the local compound hulls in its place, with their gaps intact.
UCLASS(Transient,NotBlueprintable)
class UQilanEnvelope final : public UBoxComponent
{
    GENERATED_BODY()
public:
    void Install(const TArray<TArray<FVector>>& Cells);
    virtual void UpdateBodySetup() override;
    double LowerExtent() const;
    // Weighted centre of the exposed low points in world space, in cm.
    FVector Sole()const;
    int32 CellCount() const;
    bool SetCellPose(int32 First,int32 Stop,const FTransform& Pose);
    const FTransform& CellPose(int32 I)const
    {
        return PiecePoses.IsValidIndex(I)?PiecePoses[I]:FTransform::Identity;
    }
private:
    bool bFitted=false;
    TArray<FTransform> PiecePoses;
};
