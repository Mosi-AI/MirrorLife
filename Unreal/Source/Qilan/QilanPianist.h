#pragma once

#include "CoreMinimal.h"

class AActor;
class UProceduralMeshComponent;

// Optional render rig. The score, keys and sampler run on their own even if the
// lightweight character file is omitted from a particular distribution.
class FQilanPianist
{
public:
    bool Load(AActor* Site,const FTransform& Piano,int32 DurationMs);
    void Show(int32 Millis,bool Visible,bool Close);
private:
    struct FVertex
    {
        float Pos[3];
        int16 Normal[3];
        uint8 Tint[4],Bone[4],Weight[4];
        uint16 Reserved;
    };
    struct FSample
    {
        int16 Rotation[4],Translation[3];
    };
    struct FSurface
    {
        TArray<FVertex> Vertices;
        TArray<int32> Indices;
        TWeakObjectPtr<UProceduralMeshComponent> Component;
    };
    static constexpr int32 Bones=38, Rate=50;
    FTransform Anchor=FTransform::Identity;
    TArray<FSample> Motion;
    FVector SkinCenters[Bones];
    FSurface Surface[3];
    TArray<FVector> Points,Normals;
    TArray<FVector2D> UV;
    TArray<FColor> Colors;
    int32 LastDraw=-1;
    bool Shown=true;
    void Pose(int32 Millis,bool Initial);
};
