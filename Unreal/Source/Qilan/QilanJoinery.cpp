#include "QilanHandling.h"
#include "QilanBakery.h"
#include "QilanGalley.h"
#include "QilanPawn.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "UnrealClient.h"

QPull::Rail FQilanHands::PanelGuide(const FJoinery& J,double& Ratio)const
{
    const auto* Client=Owner.GetWorld()->GetGameViewport();
    const auto Sz=Client && Client->Viewport?Client->Viewport->GetSizeXY():FIntPoint(16,9);
    Ratio=FMath::Max(1,Sz.Y)/double(FMath::Max(1,Sz.X));
    const auto Eye=Owner.Lens->GetComponentLocation();
    const auto Lens=Owner.Lens->GetComponentQuat();
    const double Scale=2.*FMath::Tan(FMath::DegreesToRadians(Owner.Lens->FieldOfView*.5));
    auto Project=[&](const FVector& Point)
    {
        const double F=Scale*FMath::Max(13.,Point.X);
        return QPull::V{Point.Y/F,-Point.Z/F};
    };
    FVector Handle=J.Turn(J.U).InverseTransformPosition(Eye+Direction*Distance);
    if(!FMath::IsNearlyZero(J.Angle))
    {
        // Pressing near the pivot still turns the leaf by its outer edge.
        const auto Radius=J.Center-J.Pivot;
        const auto Arm=Radius-J.Axis*FVector::DotProduct(Radius,J.Axis);
        const auto R=Handle-J.Pivot;
        const auto Along=J.Axis*FVector::DotProduct(R,J.Axis);
        const auto Start=Project(Lens.UnrotateVector(Handle-Eye));
        const auto End=Project(Lens.UnrotateVector(J.Turn(1.).TransformPosition(Handle)-Eye));
        if((R-Along).SizeSquared()<Arm.SizeSquared()*.68 &&
           ((End-Start).Norm()<=.0095 || FVector::DotProduct(Arm,R)<0.))
            Handle=J.Pivot+Along+Arm*1.74;
    }
    QPull::Path Arc{};
    FVector Ray=FVector::ZeroVector;
    for(int32 I=0;I<=QPull::Segments;++I)
    {
        const auto Pose=J.Turn(QPull::TimeAt(double(I)/QPull::Segments));
        const auto Point=Lens.UnrotateVector(Pose.TransformPosition(Handle)-Eye);
        Arc[I]=Project(Point);
        if(!I)Ray=Point;
        else if(I==QPull::Segments)Ray=Point-Ray;
    }
    // A rail perpendicular to the picture has no resolvable 2D tangent.
    // Drawing it towards oneself means down the frame, pushing means up.
    QPull::V Escape{Ray.Y,-Ray.Z};
    if(std::abs(Ray.X)>2.1*Escape.Norm())Escape={0.,Ray.X<0.?1.:-1.};
    QPull::Rail Route;
    Route.Fit(Arc,Escape);
    return Route;
}

void FQilanHands::StartPanel()
{
    if(!Joints.IsValidIndex(Panel) || Pull.Active())return;
    const auto& J=Joints[Panel];
    double Ratio=1.;
    const auto Route=PanelGuide(J,Ratio);
    Pull.Begin(Panel,J.U,J.Target,{Pointer.X,Pointer.Y*Ratio},Ratio,Route);
    PullEye=Owner.Lens->GetComponentLocation();
    PullForward=Owner.Lens->GetForwardVector();
    Recent=Panel;
    Owner.NextSignal=0.f;
}

bool FQilanHands::AimPanel()
{
    if(!Pull.Active())return false;
    const auto& J=Joints[Pull.Index];
    if(J.Target!=Pull.Expected || FVector::DistSquared(PullEye,Owner.Lens->GetComponentLocation())>22.*22. ||
       FVector::DotProduct(PullForward,Owner.Lens->GetForwardVector())<.963)
    {
        FinishPanel(true);
        return false;
    }
    Panel=Pull.Index;Button=-4;Picked=-1;Liquid=FWaterPick();
    const bool Was=Pull.Moved;
    const QPull::V Cursor{QPull::Limit(Pointer.X,0.,1.),QPull::Limit(Pointer.Y,0.,1.)*Pull.Aspect};
    if(Pull.Point(Cursor) || Was!=Pull.Moved)RequestPanel();
    return true;
}

void FQilanHands::ClearRail(FJoinery& J)
{
    if(J.Track.IsEmpty())return;
    for(auto& K:Joints)if(&K!=&J && K.Track==J.Track)
    {
        K.Glide={};
        K.Target=0.;
    }
}

void FQilanHands::RequestPanel()
{
    if(!Pull.Active() || Pull.Denied)return;
    auto& J=Joints[Pull.Index];
    if(J.Target!=Pull.Expected){FinishPanel(true);return;}
    double Goal=QPull::TimeAt(Pull.Aim());
    if(FMath::Abs(Goal-J.U)<1.e-7)Goal=J.U;
    const int Sign=Goal>J.U?1:(Goal<J.U?-1:0);
    if((Sign>0 && Owner.Galley && !Owner.Galley->MayOpen(J.ID)) ||
       (Sign && Sign!=Pull.LastDirection && Bakery && Bakery->IsRail(Pull.Index) && !Bakery->GuideRail(Sign>0)))
    {
        // Repeated pointer samples must never count as the second hot-pan
        // acknowledgement. A failed stroke needs a fresh deliberate press.
        Pull.Denied=true;
        if(J.Glide.Managed(J.Target))J.Target=J.U;
        J.Glide={};Pull.Expected=J.Target;
        Owner.NextSignal=0.f;
        return;
    }
    if(Sign>0 && Pull.LastDirection!=Sign)ClearRail(J);
    if(Sign)Pull.LastDirection=Sign;
    J.Glide.Set(J.Target,Goal,QPull::Motor::Mode::Pulling);
    Pull.Expected=J.Target;Pull.Fresh=true;Pull.Waiting=false;
    Owner.NextSignal=FMath::Min(Owner.NextSignal,.042f);
}

void FQilanHands::FinishPanel(bool Cancel)
{
    if(!Pull.Active())return;
    const auto Held=Pull;
    Pull={};
    auto& J=Joints[Held.Index];
    Owner.NextSignal=0.f;
    if(Held.Denied || J.Target!=Held.Expected)return;
    if(Held.Moved)
    {
        if(!J.Glide.Managed(J.Target))return;
        if(Cancel || Held.Halted)
        {
            J.Target=J.U;J.Glide={};
            return;
        }
        // Hold the position actually reached. A final short pointer sample
        // or a complete press/drag/up packet within one low-rate frame may
        // still travel through the ordinary bounded, swept motion path.
        if(Held.Stepped && (!Held.Fresh || FMath::Abs(QPull::Phase(J.Target)-QPull::Phase(J.U))>.035))
            J.Glide.Set(J.Target,J.U,QPull::Motor::Mode::Arriving);
        J.Glide.Detach(J.Target,J.U,FMath::Abs(J.Angle),J.Slide.Size(),J.ID==TEXT("EmberHood"));
        UE_LOG(LogTemp,Display,TEXT("QILAN_PULL %s at %.4f to %.4f"),*J.ID,QPull::Phase(J.U),QPull::Phase(J.Target));
        return;
    }
    if(Cancel)return;
    if(!Held.IsTap())
    {
        if(Held.Age>=.54 && !Held.OffAxis && J.Target!=J.U)
        {
            J.Glide.Set(J.Target,J.U,QPull::Motor::Mode::Arriving);
            J.Glide.Detach(J.Target,J.U,FMath::Abs(J.Angle),J.Slide.Size(),J.ID==TEXT("EmberHood"));
        }
        return;
    }
    if(Bakery && Bakery->IsRail(Held.Index)){Bakery->Slide();return;}
    const bool Open=J.Target<.5;
    if(Open && Owner.Galley && !Owner.Galley->MayOpen(J.ID))return;
    J.Glide={};
    J.Target=Open?1.:0.;
    if(Open)ClearRail(J);
    UE_LOG(LogTemp,Display,TEXT("QILAN_JOINERY %s to %.0f"),*J.ID,J.Target);
}

void FQilanHands::StopPanel(FJoinery& J)
{
    // A shelf bearing a tall object must not silently resume later.
    if(!J.Glide.Managed(J.Target))return;
    J.Target=J.U;J.Glide={};
    if(Pull.Active() && &J==&Joints[Pull.Index])
    {
        Pull.Expected=J.U;Pull.Stop(J.U);
    }
    Owner.NextSignal=0.f;
}

FString FQilanHands::PanelReadout()const
{
    const int32 I=Pull.Active()?Pull.Index:(Panel>=0?Panel:Recent);
    if(!Joints.IsValidIndex(I))return {};
    const auto& J=Joints[I];
    const auto& Motor=J.Glide;
    const int Stage=Pull.Active()?
        (Pull.Denied?7:Pull.Halted?4:Pull.Waiting?8:Pull.Dwell>.20?3:Pull.Moved?2:1):
        (Motor.Managed(J.Target)?(Motor.Soft()?6:5):0);
    double Aspect=1.;
    const auto Guide=Pull.Active()?Pull.Guide:(Panel>=0?PanelGuide(J,Aspect):QPull::Rail{});
    const double Degrees=FMath::Abs(J.Angle),LengthCm=J.Slide.Size();
    const double Span=Degrees>.001?Degrees:-10.*LengthCm;
    return FString::Printf(TEXT(",\"pull\":[\"%s\",%d,%.4f,%.4f,%.2f,%.5f,%.5f,%.5f,%.4f,%d]"),
        *J.ID,Stage,Guide.Axis.X,Guide.Axis.Y,Span,Guide.Marks[QPull::Segments],
        QPull::Phase(J.Target),QPull::Phase(J.U),QPull::Motor::Catch(Degrees,LengthCm),Pull.LastDirection);
}
