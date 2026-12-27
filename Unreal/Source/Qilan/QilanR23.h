#pragma once
#include "CoreMinimal.h"

class AActor;
struct FR23State;

// Original R23 performance. Nothing here owns the score, camera, exposure or audio.
class FQilanR23
{
public:
    static TSharedPtr<FQilanR23> TryLoad(AActor* Site,const FTransform& Piano,int32 DurationMs);
    void Show(int32 Millis,bool Visible,bool Close);
private:
    TSharedPtr<FR23State> State;
};
