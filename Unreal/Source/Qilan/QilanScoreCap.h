#pragma once
#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "QilanScoreCap.generated.h"

// Each playable key has a front, tail and (white notes) a separate
// undersole. Preserve the shoulders between black notes. The parent
// transform is still the balance rail, never the centre of the front.
UCLASS(Transient, NotBlueprintable)
class UQilanScoreCap final : public UBoxComponent
{
    GENERATED_BODY()
public:
    bool FitPlayingSurfaces(const TArray<TArray<FVector>>& Cells,const FVector& Axis);
    virtual void UpdateBodySetup() override;
private:
    bool bMeasured=false;
};
