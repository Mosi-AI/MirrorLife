#include "QilanEnvelope.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/ConvexElem.h"
#include "PhysicsEngine/BodyInstance.h"
#include "Chaos/ChaosEngineInterface.h"

void UQilanEnvelope::Install(const TArray<TArray<FVector>>& Cells)
{
    check(IsInGameThread() && !IsRegistered() && !Cells.IsEmpty());
    bUseArchetypeBodySetup=false;
    auto* Setup=NewObject<UBodySetup>(this,NAME_None,RF_Transient);
    ShapeBodySetup=Setup;
    Setup->AddToCluster(this);
    Setup->CollisionTraceFlag=CTF_UseSimpleAsComplex;
    Setup->bGenerateMirroredCollision=false;
    Setup->bNeverNeedsCookedCollisionData=false;
    Setup->bHasCookedCollisionData=true;
    Setup->BodySetupGuid=FGuid::NewGuid();
    for(const TArray<FVector>& Points:Cells)
    {
        check(Points.Num()>=4 && Points.Num()<=256);
        FKConvexElem& Elem=Setup->AggGeom.ConvexElems.AddDefaulted_GetRef();
        Elem.VertexData=Points;
        Elem.UpdateElemBox();
    }
    bFitted=true;
    Setup->InvalidatePhysicsData();
    Setup->CreatePhysicsMeshes();
}

void UQilanEnvelope::UpdateBodySetup()
{
    if(!bFitted)Super::UpdateBodySetup();
}

double UQilanEnvelope::LowerExtent() const
{
    const FVector Z=GetComponentQuat().UnrotateVector(FVector::UpVector);
    if(!bFitted)return FVector::DotProduct(GetScaledBoxExtent(),Z.GetAbs());
    const FVector Axis=GetComponentScale()*Z;
    double Lower=-DBL_MAX;
    int32 I=0;
    for(const FKConvexElem& Elem:ShapeBodySetup->AggGeom.ConvexElems)
    {
        const auto& Pose=CellPose(I++);
        for(const FVector& V:Elem.VertexData)
        {
            const FVector Point=PiecePoses.IsEmpty()?V:Pose.TransformPosition(V);
            Lower=FMath::Max(Lower,-FVector::DotProduct(Axis,Point));
        }
    }
    return Lower;
}

FVector UQilanEnvelope::Sole()const
{
    const FTransform T=GetComponentTransform();
    const double D=LowerExtent();
    const FVector Floor=T.GetLocation()-FVector(0.,0.,D);
    if(!bFitted)return Floor;
    const FVector Vertical=T.InverseTransformVectorNoScale(FVector::UpVector)*T.GetScale3D();
    double Weight=0.;
    FVector Sum=FVector::ZeroVector;
    int32 I=0;
    for(const auto& Elem:ShapeBodySetup->AggGeom.ConvexElems)
    {
        const auto& Pose=CellPose(I++);
        for(const auto& Raw:Elem.VertexData)
        {
            const FVector V=PiecePoses.IsEmpty()?Raw:Pose.TransformPosition(Raw);
            const double Clearance=FVector::DotProduct(V,Vertical)+D;
            if(Clearance>.175)continue;
            const double W=1.-Clearance/.175;
            Weight+=W;Sum+=V*W;
        }
    }
    if(Weight<.0001)return Floor;
    FVector Answer=T.TransformPosition(Sum/Weight);
    Answer.Z=Floor.Z;
    return Answer;
}

int32 UQilanEnvelope::CellCount() const
{
    return bFitted ? ShapeBodySetup->AggGeom.ConvexElems.Num() : 0;
}

// The shape handle is valid only until the union is replaced. Resolve it
// again for each changed hull. Unchanged articles use the stock body setup.
bool UQilanEnvelope::SetCellPose(int32 First,int32 Stop,const FTransform& Pose)
{
    if(First<0 || First>=Stop || Stop>CellCount())return false;
    auto* BI=GetBodyInstance();
    if(!BI || !BI->IsValidBodyInstance())return false;
    bool Done=false;
    FPhysicsCommand::ExecuteWrite(BI->GetPhysicsActor(),[&](const FPhysicsActorHandle&)
    {
        TArray<FPhysicsShapeHandle> Handles;
        for(int32 I=First;I<Stop;++I)
        {
            Handles.Reset();
            BI->GetAllShapes_AssumesLocked(Handles);
            if(Handles.Num()!=CellCount())return;
            FPhysicsInterface::SetLocalTransform(Handles[I],Pose);
        }
        Done=true;
    });
    if(!Done)return false;
    if(PiecePoses.IsEmpty())PiecePoses.Init(FTransform::Identity,CellCount());
    for(int32 I=First;I<Stop;++I)PiecePoses[I]=Pose;
    return true;
}
