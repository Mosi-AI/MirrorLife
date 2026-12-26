#include "QilanReader.h"
#include "QilanHandling.h"
#include "QilanPawn.h"
#include "QilanClearance.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Math/RotationMatrix.h"

namespace QPageHand
{
    FVector Vector(QQuire::Mark A){return {A.X,A.Y,A.Z};}
    QClear::V Vec(const FVector& A){return {A.X,A.Y,A.Z};}
    QClear::OBB Shape(const FVector& P,const FQuat& R,const FVector& H)
    {
        return {Vec(P),Vec(H),{Vec(R.GetAxisX()),Vec(R.GetAxisY()),Vec(R.GetAxisZ())}};
    }
    double Ratio(const UWorld* World)
    {
        const auto* View=World->GetGameViewport();
        const FIntPoint Size=View && View->Viewport?View->Viewport->GetSizeXY():FIntPoint(16,9);
        return FMath::Max(1,Size.Y)/double(FMath::Max(1,Size.X));
    }
    bool Intersects(const UBoxComponent* C,const FVector& A,const FVector& B)
    {
        const FQuat Q=C->GetComponentQuat();
        const FVector P=Q.UnrotateVector(A-C->GetComponentLocation()),D=Q.UnrotateVector(B-A);
        const FVector H=C->GetScaledBoxExtent();
        double L=.0001,R=.997;
        for(int32 I=0;I<3;++I)
        {
            if(FMath::Abs(D[I])<1.e-7)
            {
                if(FMath::Abs(P[I])>H[I])return false;
                continue;
            }
            const double T0=(-H[I]-P[I])/D[I],T1=(H[I]-P[I])/D[I];
            L=FMath::Max(L,FMath::Min(T0,T1));R=FMath::Min(R,FMath::Max(T0,T1));
            if(R<L)return false;
        }
        return R>=L;
    }
}
int32 FQilanReader::Volume()const
{
    if(!Hands.Mode || Hands.TestingDrops || Hands.Lower.Run || !Hands.Items.IsValidIndex(Hands.Holding))
        return INDEX_NONE;
    const auto& ID=Hands.Items[Hands.Holding].ID;
    return ID==TEXT("SalonMonograph")?0:ID==TEXT("GuestBook")?1:INDEX_NONE;
}
UBoxComponent* FQilanReader::Body()const
{
    return Hands.Items.IsValidIndex(Hands.Holding)?Hands.Items[Hands.Holding].Shape.Get():nullptr;
}
FTransform FQilanReader::Target(double Retreat)const
{
    auto* Lens=Hands.Owner.Lens.Get();
    const QQuire::Size D(Volume());
    const auto Frame=Lens->GetComponentQuat();
    const FVector F=Frame.GetAxisX(),R=Frame.GetAxisY(),Up=Frame.GetAxisZ();
    const auto Rot=(D.Book?FRotationMatrix::MakeFromXY(R,-Up):FRotationMatrix::MakeFromXY(-Up,-R)).ToQuat();
    const double T=FMath::Tan(FMath::DegreesToRadians(.5*Lens->FieldOfView));
    const double Vertical=QPageHand::Ratio(Hands.Owner.GetWorld());
    const double Distance=D.Depth(T,Vertical)+D.Travel(T,Vertical)*(Retreat<0.?Book.Setback():Retreat);
    // Centre the binding, retaining the original body pivot and trim offsets.
    const auto Offset=Rot.RotateVector(QPageHand::Vector(D.Local({0.,0.,0.})));
    return FTransform(Rot,Lens->GetComponentLocation()+F*Distance-Offset);
}
bool FQilanReader::Sight()const
{
    auto* Self=Body();
    if(!Self || !Hands.Hand.IsValid() || !Self->IsSimulatingPhysics() || !Hands.Owner.Lens)return false;
    auto* Lens=Hands.Owner.Lens.Get();
    auto* World=Hands.Owner.GetWorld();
    const FVector Eye=Lens->GetComponentLocation(),P=Self->GetComponentLocation(),Delta=P-Eye;
    if(Delta.SizeSquared()>FMath::Square(245.) || Delta.SizeSquared()<FMath::Square(13.))return false;
    const auto Local=Lens->GetComponentQuat().UnrotateVector(Delta);
    const double View=Local.X*FMath::Tan(FMath::DegreesToRadians(.5*Lens->FieldOfView));
    if(Local.X<=0. || FMath::Abs(Local.Y)>View || FMath::Abs(Local.Z)>View*QPageHand::Ratio(World))return false;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(QilanReaderSight),true);
    Params.AddIgnoredComponent(Self);
    for(const auto& M:Hands.Items[Hands.Holding].Coatings)if(M.IsValid())Params.AddIgnoredComponent(M.Get());
    if(World->LineTraceTestByChannel(Eye,P,ECC_Visibility,Params))return false;
    // Some rails are physics-only. Check those as well as queryable walls.
    const double Half=.5*Delta.Size();
    const FVector Mid=(Eye+P)*.5;
    for(const auto& Weak:Hands.Colliders)
    {
        const auto* C=Weak.Get();
        if(!C || C==Self || FVector::DistSquared(Mid,C->GetComponentLocation())>
            FMath::Square(Half+C->GetScaledBoxExtent().Size()))continue;
        if(QPageHand::Intersects(C,Eye,P))return false;
    }
    return true;
}
bool FQilanReader::Room(const FTransform& Pose,const FTransform& Destination)const
{
    auto* Self=Body();
    if(!Self)return false;
    const QQuire::Size D(Volume());
    const auto Offset=QPageHand::Vector(D.Local(D.Axis()));
    const auto Start=Pose.TransformPositionNoScale(Offset);
    const auto Finish=Destination.TransformPositionNoScale(Offset);
    const auto Rotator=Pose.GetRotation();
    const double Angle=Rotator.AngularDistance(Destination.GetRotation());
    // Never sweep a book from the opposite side of a camera cut. Let the
    // closed-body hand constraint resolve the discontinuity instead.
    if(Angle>.24 || FVector::DistSquared(Finish,Start)>FMath::Square(27.))return false;
    const auto RawHalf=QPageHand::Vector(D.Oriented(D.Space())).GetAbs();
    const double Pad=.016+.5*Angle*(RawHalf.Size()+Offset.Size());
    const FVector Half=RawHalf+FVector(Pad);
    const auto R=FQuat::Slerp(Rotator,Destination.GetRotation(),.5).GetNormalized();
    const auto Bound=QPageHand::Shape(Start,R,Half);
    const FVector Mid=.5*(Start+Finish);
    const double Range=Half.Size()+.5*FVector::Dist(Start,Finish);
    for(const auto& Weak:Hands.Colliders)
    {
        const auto* C=Weak.Get();
        if(!C || C==Self || FVector::DistSquared(Mid,C->GetComponentLocation())>
            FMath::Square(Range+C->GetScaledBoxExtent().Size()))continue;
        const auto Test=QPageHand::Shape(C->GetComponentLocation(),C->GetComponentQuat(),C->GetScaledBoxExtent());
        if(QClear::clearance(Bound,Test)<=0.)return false;
        QClear::Hit Hit;
        QClear::sweep(Bound,QPageHand::Vec(Finish-Start),Test,0.,Hit);
        if(Hit.blocked)return false;
    }
    auto* World=Hands.Owner.GetWorld();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(QilanReaderSpace),true);
    Params.AddIgnoredComponent(Self);
    for(const auto& M:Hands.Items[Hands.Holding].Coatings)if(M.IsValid())Params.AddIgnoredComponent(M.Get());
    const auto Extent=FCollisionShape::MakeBox(Half);
    if(World->OverlapBlockingTestByChannel(Start,R,ECC_Visibility,Extent,Params))return false;
    return FVector::DistSquared(Finish,Start)<.0001 ||
        !World->SweepTestByChannel(Start,Finish,R,ECC_Visibility,Extent,Params);
}
void FQilanReader::Deny(QQuire::Notice Reason)
{
    if(Book.InUse()){Book.Obstructed(Reason);Hide();}
    else Book.Reject(Reason);
    Hands.Owner.NextSignal=0.f;
}
bool FQilanReader::Request(int32 Button)
{
    const int32 Id=Volume();
    if(Button<980 || Button>982 || Id<0)return false;
    Hands.Owner.NextSignal=0.f;
    if(Book.WhenClosed!=QQuire::None || Book.State==QQuire::Lowering)return true;
    if(Button==980 && Book.InUse()){Book.Close();return true;}
    if(Button!=980 && Book.State!=QQuire::Reading)return true;
    if(!Sight()){Deny(QQuire::Behind);return true;}
    const FTransform Read=Target(0.);
    if(!Room(Read,Target(1.))){Deny(QQuire::Tight);return true;}
    if(Button==980)
    {
        if(!Prepare()){Deny(QQuire::Absent);return true;}
        Book.Start(Id);
        LastPose=Body()->GetComponentTransform();
        Arrived=Issued=false;
    }
    else Book.Change(Button==981?-1:1);
    return true;
}
bool FQilanReader::Defer(QQuire::Event Action)
{
    if(!Book.Queue(Action))return false;
    Hands.Owner.NextSignal=0.f;
    return true;
}
void FQilanReader::Guide(FVector& Aim,FRotator& Wrist)
{
    if(!Book.InUse())return;
    if(Volume()!=Book.Volume || !Body()){Release();return;}
    const auto Now=Body()->GetComponentTransform();
    const auto Read=Target();
    if(Book.Extended() && !Room(Now,Read))Deny(QQuire::Tight);
    // Along the opening path, lift the case away from the table before turning
    // the wrist. Reverse the order on return so the fore-edge cannot dig in.
    const auto Home=FTransform(Wrist,Aim);
    const double Axis=QQuire::Smooth(Book.Lift/.84),Tilt=QQuire::Smooth((Book.Lift-.32)/.68);
    const auto Rotation=FQuat::Slerp(Home.GetRotation(),Read.GetRotation(),Tilt).GetNormalized();
    Aim=FMath::Lerp(Home.GetLocation(),Read.GetLocation(),Axis);
    Wrist=Rotation.Rotator();
    const auto& Goal=Book.State==QQuire::Lowering?Home:Read;
    const double Speed=Body()->GetPhysicsLinearVelocity().Size();
    Arrived=FVector::DistSquared(Now.GetLocation(),Goal.GetLocation())<FMath::Square(2.1) &&
        Now.GetRotation().AngularDistance(Goal.GetRotation())<.081 && Speed<23. &&
        Body()->GetPhysicsAngularVelocityInDegrees().Size()<43.;
    Issued=true;
}
void FQilanReader::Return()
{
    const auto Action=Book.WhenClosed;
    const bool Detached=Book.Unlatched;
    const auto Notice=Book.Message;
    Hide();
    Book.ShutNow();
    if(Notice!=QQuire::First && Notice!=QQuire::Last)Book.Message=Notice;
    if(Action==QQuire::Stow)Hands.CarryAction();
    else if(Action==QQuire::Gently)Hands.AskSetDown();
    else if(Action==QQuire::Throw)Hands.Release(true);
    if(Detached && Hands.Holding>=0)Hands.Unclasp();
    Hands.Owner.NextSignal=0.f;
}
void FQilanReader::Tick(double Dt)
{
    if(!Book.InUse())return;
    if(Volume()!=Book.Volume || !Body() || !Hands.Hand.IsValid()){Release();return;}
    const auto Now=Body()->GetComponentTransform();
    const bool WasOpen=Book.Extended();
    const auto Stage=Book.State;
    if(Book.Advance(Dt,Issued && Arrived)){Return();return;}
    Issued=false;
    if(Book.Extended())
    {
        if(!Sight())Deny(QQuire::Behind);
        else if(!Room(WasOpen?LastPose:Now,Now))Deny(QQuire::Tight);
        else{Show();Draw();}
    }
    else Hide();
    LastPose=Now;
    if(Book.State!=Stage)Hands.Owner.NextSignal=0.f;
}
void FQilanReader::Release()
{
    if(!Book.InUse() && Book.Message==QQuire::NoNotice && Visible<0)return;
    Hide();Book.ShutNow();Arrived=Issued=false;
}
void FQilanReader::Reset()
{
    Release();Book=QQuire::Motion();
}
FString FQilanReader::Status()const
{
    const int32 Id=Volume();
    if(Id<0)return FString();
    const double Phase=Book.State==QQuire::Turning?Book.Progress():Book.Extended()?Book.Angle():Book.Lift;
    return FString::Printf(TEXT(",\"book\":[%d,%d,%d,%d,%.3f,%d,%d,%d]"),Id+1,int32(Book.State),Book.Index[Id]+1,
        QQuire::SpreadCount,Phase,int32(Book.Message),Book.Sequence,int32(Book.WhenClosed));
}
FString FQilanReader::Hint()const
{
    if(!Held())return FString();
    if(Book.State==QQuire::Reading)return FString::Printf(TEXT("Album %d / %d   ·   Page Up / Page Down   ·   L to close"),
        Book.Spread()+1,QQuire::SpreadCount);
    if(Book.InUse())return Book.State==QQuire::Turning?TEXT("Turning page"):TEXT("Hold the book steady");
    if(Book.Message!=QQuire::NoNotice)return TEXT("Make room in front of you, then L to read");
    return TEXT("L to open album   ·   Page Up / Page Down to turn");
}
