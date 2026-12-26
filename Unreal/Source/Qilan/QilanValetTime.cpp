// Mechanical indicators follow the villa's hours, including a paused clock.
// Rotation stays relative to the moving watch body, never to the cabinet.
#include "QilanHandling.h"
#include "QilanPawn.h"
#include "Components/BoxComponent.h"
#include "Components/PrimitiveComponent.h"

void FQilanHands::AttachDials()
{
    for(auto& H:DialHands)
    {
        auto* Part=H.Blade.Get();
        const int32 I=Items.IndexOfByPredicate([&](const FRigid& V){return V.ID==H.Body;});
        if(!Part || I==INDEX_NONE || !Items[I].Shape.IsValid() || H.Slot<0 ||
           H.Slot>2 || H.Axis.IsNearlyZero())
        {
            UE_LOG(LogTemp,Error,TEXT("QILAN_DIAL invalid spindle %s"),*H.Body);
            H.Blade.Reset();
            continue;
        }
        Part->AttachToComponent(Items[I].Shape.Get(),FAttachmentTransformRules::KeepWorldTransform);
        Items[I].Coatings.Add(Part);
    }
    LastDialHour=-1.;
    SetDials(Owner.Hour);
    if(DialHands.Num())UE_LOG(LogTemp,Display,TEXT("QILAN_DIAL attached %d sections"),DialHands.Num());
}

void FQilanHands::SetDials(double Hours)
{
    if(DialHands.IsEmpty() || Hours==LastDialHour)return;
    LastDialHour=Hours;
    // Twelve points away from the observer. Local +X is three o'clock.
    static constexpr double Turns[]={1./12.,1.,60.};
    for(const auto& H:DialHands)
    {
        auto* Part=H.Blade.Get();
        if(!Part)continue;
        const double Phase=FMath::Fmod(Hours*Turns[H.Slot],1.);
        const FQuat Rotation(H.Axis,2.*UE_PI*Phase);
        const FVector Offset=H.Pin-Rotation.RotateVector(H.Pin);
        Part->SetRelativeTransform(FTransform(Rotation,Offset));
    }
}

FString FQilanHands::DialReading(int32 Index) const
{
    // Only when pointing at the watch or carrying it. Report the transforms of
    // the three attached sections, not a second reading of the input clock.
    if(!Mode || (Index!=Picked && Index!=Holding) || !Items.IsValidIndex(Index) ||
       DialHands.IsEmpty() || Items[Index].ID!=DialHands[0].Body)return {};
    const auto* Case=Items[Index].Shape.Get();
    if(!Case)return {};
    double Degrees[3]={-1.,-1.,-1.};
    double DriftMM=0.;
    int32 Mask=0;
    for(const auto& H:DialHands)
    {
        const auto* Part=H.Blade.Get();
        if(!Part || Part->GetAttachParent()!=Case || H.Slot<0 || H.Slot>2)continue;
        const FVector Ref=FVector::CrossProduct(H.Axis,FVector::ForwardVector).GetSafeNormal();
        const FVector Moved=Part->GetRelativeTransform().GetRotation().RotateVector(Ref);
        const double S=FVector::DotProduct(H.Axis,FVector::CrossProduct(Ref,Moved));
        const double C=FVector::DotProduct(Ref,Moved);
        const double Sweep=FMath::RadiansToDegrees(FMath::Atan2(S,C));
        Degrees[H.Slot]=Sweep<0.?Sweep+360.:Sweep;
        Mask|=1<<H.Slot;
        const FVector Hole=Part->GetComponentTransform().TransformPosition(H.Pin);
        const FVector Arbor=Case->GetComponentTransform().TransformPosition(H.Pin);
        DriftMM=FMath::Max(DriftMM,10.*FVector::Dist(Hole,Arbor));
    }
    return FString::Printf(TEXT(",\"dial\":[%.7f,%.4f,%.4f,%.4f,%.5f,%d]"),
        LastDialHour,Degrees[0],Degrees[1],Degrees[2],DriftMM,Mask);
}
