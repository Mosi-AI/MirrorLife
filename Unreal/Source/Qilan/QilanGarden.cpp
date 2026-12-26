#include "QilanPawn.h"
#include "QilanGardenBreeze.h"
#include "QilanWater.h"
#include "QilanFeeder.h"
#include "Components/PrimitiveComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

void AQilanPawn::MoveGarden(float Seconds)
{
    UPrimitiveComponent* Float=nullptr;
    int32 FishIndex=0;
    const bool Fed=Feeder && Feeder->Advance(Seconds);
    if(Water && !Fed)Water->Garden.Begin(Seconds,Season);
    RiverTime+=Seconds;
    const FVector Eye=GetActorLocation();
    for(const FGardenMotion& Item:GardenMotion)
    {
        UPrimitiveComponent* Mesh=Item.Model.Get();
        if(!Mesh)continue;
        const double Seed=Item.Seed;
        const FVector Rest=Item.Rest.GetLocation();
        if(Item.Type<1.5f)
        {
            if(!Water || FishIndex>=QShoal::Count)continue;
            const auto Pose=Fed?Water->Garden.School[FishIndex].Body:
                Water->Garden.Step(FishIndex,{Item.Rx,Item.Ry,Item.Speed,Item.Start,Seed,Rest.Z*.01});
            ++FishIndex;
            if(FVector::DistSquared(Eye,FVector(3319.,2928.,-32.))>FMath::Square(3480.))continue;
            const FVector P=100.*FVector(Pose.P.X,Pose.P.Y,Pose.P.Z);
            const FRotator Face(FMath::RadiansToDegrees(Pose.Pitch),FMath::RadiansToDegrees(Pose.Heading),FMath::RadiansToDegrees(Pose.Bank));
            const double Beat=Pose.Beat;
            Mesh->SetWorldLocationAndRotation(P,Face,false,nullptr,ETeleportType::None);
            Water->Swim(P,Face.Vector(),Beat,float(Pose.Effort));
            if(Item.Scales.IsValid())
            {
                const FVector Lateral=Face.RotateVector(FVector::RightVector)*Item.Rest.GetScale3D().Y;
                Item.Scales->SetVectorParameterValue(TEXT("Stroke"),FLinearColor(Lateral.X,Lateral.Y,
                    FMath::Fmod(Beat,2.*UE_PI),0.f));
            }
        }
        else Float=Mesh;
    }
    if(!Water)return;
    // Only the outdoor gust pushes change; circulation, fish, ice and contact wakes remain live.
    const auto Courtyard=QYardAir::Sample(Phase,WindGain,WindTarget,Climate.Gust,QYardAir::Automatic());
    Water->Step(Seconds,Courtyard.Surface,Season);
    if(Float)
    {
        FVector P=Float->GetComponentLocation();
        FRotator R=Float->GetComponentRotation();
        Water->Pose(P,R);
        Float->SetWorldLocationAndRotation(P,R,false,nullptr,ETeleportType::None);
    }
}
