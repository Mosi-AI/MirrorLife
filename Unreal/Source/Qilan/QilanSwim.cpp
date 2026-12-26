#include "QilanPawn.h"
#include "QilanBasin.h"
#include "QilanWater.h"
#include "QilanHandling.h"
#include "QilanEnvelope.h"
#include "Camera/CameraComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/Scene.h"

void AQilanPawn::PoolSeason(float DeltaSeconds)
{
    if(!Water)return;
    const bool Changed=Water->AdvanceIce(DeltaSeconds,Season);
    FVector P=GetActorLocation();
    if(bFly && Water->IceLensZ(P)>P.Z)
    {
        P.Z=Water->IceLensZ(P);
        SetActorLocation(P);
    }
    if(!Changed)return;
    const bool Solid=Water->Frozen();
    const FVector Center((QLane::IceX1+QLane::IceX0)*.5,(QLane::IceY1+QLane::IceY0)*.5,
                         QLane::IceZ-.5*QLane::IceThickness);
    const FVector Half((QLane::IceX1-QLane::IceX0)*.5,(QLane::IceY1-QLane::IceY0)*.5,
                       .5*QLane::IceThickness);
    const FFootprint Patch{Center,Half,1.,0.};
    auto& Deck=Water->IceDeck;
    if(!Solid && Deck.IsValid())
    {
        // The targeting and hand-sweep lists are independent of Chaos.
        Deck->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Hands->Colliders.RemoveSingle(Deck);
        BathSupports.RemoveAll([&](const FFootprint& B){return B.Center==Center && B.Half==Half;});
    }
    int32 Adjusted=0;
    for(const auto& Item:Hands->Items)
    {
        auto* Body=Item.Shape.Get();
        if(!Item.Active || !Body)continue;
        const FVector Pos=Body->GetComponentLocation();
        const auto& Bounds=Body->Bounds;
        if(FMath::Abs(Bounds.Origin.X-Center.X)>Half.X+Bounds.BoxExtent.X ||
           FMath::Abs(Bounds.Origin.Y-Center.Y)>Half.Y+Bounds.BoxExtent.Y)continue;
        const double Top=Bounds.Origin.Z+Bounds.BoxExtent.Z;
        if(Top< -190. || Bounds.Origin.Z-Bounds.BoxExtent.Z>QLane::IceZ+1.)continue;
        const auto* Hull=Cast<UQilanEnvelope>(Body);
        const double Bottom=Hull?Pos.Z-Hull->LowerExtent():Bounds.Origin.Z-Bounds.BoxExtent.Z;
        if(!Solid)
        {
            if(Bottom<QLane::IceZ+1. && Top>QLane::IceZ-QLane::IceThickness-1.)Body->WakeAllRigidBodies();
            continue;
        }
        // A hand above the ice cannot pull a fully submerged body through it.
        if(Top<=QLane::IceZ && Hands->Holding==int32(&Item-Hands->Items.GetData()))Hands->Release(false);
        const auto Floor=QLane::Bed(Pos.X,Pos.Y,QLane::IceZ);
        const double Shift=QLane::IceClearance(Bottom,Top,Floor.Z);
        if(Shift!=0.)
        {
            Body->SetWorldLocation(Pos+FVector(0.,0.,Shift),false,nullptr,ETeleportType::TeleportPhysics);
            Body->WakeAllRigidBodies();
            ++Adjusted;
        }
    }
    if(Solid)
    {
        if(!Deck.IsValid())
        {
            Deck=Hands->Box(Half,FTransform(Center),false);
            Deck->SetPhysMaterialOverride(Hands->Finish(8));
        }
        else Hands->Colliders.AddUnique(Deck);
        Deck->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        BathSupports.Add(Patch);
    }
    const auto Floor=QLane::Bed(P.X,P.Y,FootZ,Solid);
    if(!bFly && Floor.Lane==1)
    {
        // Establish the new tread BEFORE the next movement query. Keeping an
        // old deep-water foot height for one frame would reject every step.
        FootZ=Floor.Z;WalkEye=152.f;WetLane=Solid?0:1;
        LaneDepth=Floor.Level-Floor.Z;SurfaceDepth=Solid?0.:Floor.Level-P.Z;
        bMoved=true;bDiving=false;Leap=LeapSpeed=0.;WakeOrigin=P;
        Underwater=Submerge=0.f;
    }
    NextSignal=0.f;
    UE_LOG(LogTemp,Display,TEXT("QILAN_POOL_ICE solid=%d z=%.2f adjusted=%d"),int32(Solid),QLane::IceZ,Adjusted);
}

void AQilanPawn::EnterLane()
{
    WakeOrigin=GetActorLocation();Submerge=0.f;Underwater=0.f;
    bDiving=bShore=false;WetLane=0;LaneDepth=SurfaceDepth=0.;
    if(bFly)
    {
        if(Water && Water->IceLensZ(WakeOrigin)>WakeOrigin.Z)
        {
            WakeOrigin.Z=Water->IceLensZ(WakeOrigin);
            SetActorLocation(WakeOrigin);
        }
        return;
    }
    const auto D=QLane::Bed(WakeOrigin.X,WakeOrigin.Y,FootZ,Water && Water->Frozen());
    if(D.Lane==1 && D.Level==D.Z)
    {
        FootZ=D.Z;WalkEye=152.f;WakeOrigin.Z=FootZ+WalkEye;
        SetActorLocation(WakeOrigin);
        return;
    }
    WetLane=D.Lane;
    if(WetLane)
    {
        FootZ=D.Z;LaneDepth=D.Level-D.Z;SurfaceDepth=D.Level-WakeOrigin.Z;
        WalkEye=152.f;
        // A direct jump to the Freestyle mark during closure should already
        // have the current eye level rather than catch up on the next tick.
        if(WetLane==1 && Water && Water->IceStand()>0.)
        {
            WakeOrigin.Z=FMath::Lerp(WakeOrigin.Z,QLane::IceZ+152.,Water->IceStand());
            SurfaceDepth=D.Level-WakeOrigin.Z;
            SetActorLocation(WakeOrigin);
        }
    }
}
FVector AQilanPawn::SwimRoute(FVector Input,float Dt)
{
    if(!bShore || bFly)return Input;
    // Lead a swimmer along the clear centre of the pool to the actual stairs.
    // From deep water approach the short return on its open, east side.
    const FVector P=GetActorLocation();
    const bool Inside=FootZ<-600.;
    FVector Aim=P;
    if(Inside)
    {
        // Approach a high stair return from open water. On a tread near the
        // round ends of the two rails, move clear before turning towards it.
        if(P.Y>1315.2 && P.X<2291.5)Aim.X=2328.;
        else if((P.Y<1237. || P.Y>1284.) && P.X<2141.)Aim.X=2142.;
        else if(FMath::Abs(P.Y-1260.5)>1.)Aim.Y=1260.5;
        else if(P.X>2001.)Aim.X=1999.;
        else bShore=false;
    }
    else
    {
        // A spawn at a post end is valid even if the straight climb is not.
        // Clear the post first. The rest of the stair flight stays walkable.
        if(P.Y>2144. && FMath::Abs(P.X-1048.)>1.)Aim.X=1048.;
        else if(P.Y>=2104.7 && (P.X<841. || P.X>1199. ||
                FMath::Abs(P.X-891.)<19.5 || FMath::Abs(P.X-951.)<19.5))Aim.Y=2152.;
        else if(P.Y>2056.)Aim.Y=2054.;
        else bShore=false;
    }
    const FVector Delta=Aim-P;
    if(!Delta.IsNearlyZero(.02))
    {
        FRotator Look=GetActorRotation();
        Look.Yaw=FRotator::NormalizeAxis(Look.Yaw+FRotator::NormalizeAxis(Delta.Rotation().Yaw-Look.Yaw)*FMath::Min(1.,double(Dt)*4.2));
        Look.Pitch=FMath::FInterpTo(Look.Pitch,-3.7,Dt,3.15f);
        SetActorRotation(Look);
    }
    return Delta.GetClampedToMaxSize(121.*Dt);
}
void AQilanPawn::WetMotion(float Dt)
{
    if(bFly)return;
    FVector P=GetActorLocation();
    const auto D=QLane::Bed(P.X,P.Y,FootZ,Water && Water->Frozen());
    const int32 Before=WetLane;
    WetLane=D.Level>D.Z?D.Lane:0;
    if(Before!=WetLane)
    {
        NextSignal=0.f;
        UE_LOG(LogTemp,Display,TEXT("QILAN_LANE from=%d to=%d x=%.2f y=%.2f feet=%.2f"),Before,WetLane,P.X,P.Y,FootZ);
    }
    if(!WetLane)
    {
        Submerge=0.f;bDiving=false;WakeOrigin=P;LaneDepth=SurfaceDepth=0.;return;
    }
    const double Crest=Water?Water->SurfaceCm(WetLane,P):D.Level;
    LaneDepth=D.Level-D.Z;
    if(Water)Water->Stroke(WetLane,P,P-WakeOrigin,Dt,Before!=WetLane);
    WakeOrigin=P;
    const double Rise=WetLane==1 && Water?Water->IceStand():0.;
    if((!bMoved && Rise<=0.) || Dt<=0.f)return;
    // Step and swim heights share a smooth transition. A submerged camera never
    // intersects the next riser or sits on the mathematical water plane.
    const double Immersion=QLane::Immersion(LaneDepth);
    const double Beat=Phase*4.95;
    const double Pitch=.51*FMath::Sin(Beat)+.38*FMath::Sin(Beat*.378);
    if(LaneDepth<47.)bDiving=false;
    Submerge=FMath::FInterpTo(Submerge,bDiving?1.f:0.f,Dt,4.31f);
    const double Stand=D.Z+FMath::Max(148.f,WalkEye);
    const double Float=FMath::Max(D.Z+34.,Crest+11.1+Pitch-double(Submerge)*91.6);
    const double Swimmer=FMath::Lerp(Stand,Float,Immersion);
    const double Target=FMath::Lerp(Swimmer,QLane::IceZ+152.,Rise);
    const double Z=FMath::Lerp(P.Z,Target,1.-FMath::Exp(-Dt*(bDiving?7.6:10.8)));
    P.Z=FMath::Max(D.Z+26.,Z);
    Leap=LeapSpeed=0.;
    SurfaceDepth=Crest-P.Z;
    SetActorLocation(P);
}
void AQilanPawn::SwimExposure(float Dt,bool Reset)
{
    const FVector P=GetActorLocation();
    // A visible SceneColor reader asks the renderer for a full-screen copy
    // even if every triangle subsequently fails raster back-face culling.
    // Cell amplitudes are bounded to +/-5.2 cm. Pre-arm below +9 cm and
    // release at +17 cm to avoid toggling in bobbing shots or during entry.
    const auto Shell=QLane::Bed(P.X,P.Y,P.Z);
    const bool Sealed=Water && Water->Frozen();
    auto FaceGate=[&](TWeakObjectPtr<UPrimitiveComponent>& Handle,int32 Lane)
    {
        if(auto* Face=Handle.Get())
        {
            const bool Active=Face->IsVisible();
            const bool Wanted=!(Sealed && Lane==1) && Shell.Lane==Lane && P.Z<Shell.Level+(Active?17.:9.);
            if(Active!=Wanted)Face->SetVisibility(Wanted);
        }
    };
    FaceGate(PoolReturnFace,1);
    FaceGate(LaneReturnFace,3);
    const int32 Id=!Sealed && QLane::Outdoor(P.X,P.Y)?1:(QLane::Indoor(P.X,P.Y) && P.Z<-495.)?3:0;
    float Amount=0.f;
    if(Id && Water)
    {
        const float Depth=float(Water->SurfaceCm(Id,P)-P.Z);
        if(Depth>=-1.35f)Amount=FMath::SmoothStep(-1.35f,2.75f,Depth)*(.63f+.37f*FMath::SmoothStep(0.f,98.f,Depth));
    }
    Underwater=(Reset || (Sealed && QLane::OverPool(P.X,P.Y)))?Amount:FMath::FInterpTo(Underwater,Amount,Dt,24.f);
    auto& PP=Lens->PostProcessSettings;
    PP.bOverride_SceneColorTint=true;
    PP.SceneColorTint=FMath::Lerp(FLinearColor::White,FLinearColor(.519f,.907f,.959f),Underwater);
    PP.VignetteIntensity=.216f+.111f*Underwater;
    PP.AutoExposureBias+=.671f*Underwater;
}

