#pragma once
#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "QilanBuildCommandlet.generated.h"

/** Turns the verified, metric source into normal, editable static-mesh assets. */
UCLASS()
class UQilanBuildCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    UQilanBuildCommandlet();
    virtual int32 Main(const FString& Params) override;
};
